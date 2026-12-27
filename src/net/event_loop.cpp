#include "net/event_loop.hpp"

#include "net/frame.hpp"  // net::encodeFrame — кадр отказа SERVER_BUSY
#include "net/payload_codec.hpp"
#include "net/server.hpp"  // net::diagnose
#include "net/session_codec.hpp"

#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include <cerrno>
#include <chrono>
#include <cstring>
#include <iostream>
#include <stdexcept>
#include <string>
#include <system_error>

namespace net {
namespace {

constexpr int kEpollBatch = 64;      // событий за один epoll_wait
constexpr int kSweepIntervalMs = 1000;

std::int64_t nowMs() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
               std::chrono::steady_clock::now().time_since_epoch())
        .count();
}

void setNonBlocking(int fd) {
    const int flags = ::fcntl(fd, F_GETFL, 0);
    ::fcntl(fd, F_SETFL, flags | O_NONBLOCK);
}

// Отказ переполнившему лимит клиенту: кадр SERVER_BUSY и закрытие.
// Кодек сессии ещё неизвестен (клиент ничего не слал) — шлём канонический текст.
void rejectBusy(int fd) {
    const std::string frame = encodeFrame("v1|server|ERR|SERVER_BUSY");
    ::send(fd, frame.data(), frame.size(), MSG_NOSIGNAL | MSG_DONTWAIT);
    ::close(fd);
}

}  // namespace

EventLoop* EventLoop::active_ = nullptr;

EventLoop::EventLoop(const protocol::DomainAdapter& domain, EventLoopLimits limits)
    : domain_(domain),
      limits_(limits),
      epoll_(::epoll_create1(0)) {
    if (epoll_.get() < 0)
        throw std::system_error(errno, std::generic_category(), "epoll_create1");
}

EventLoop::~EventLoop() = default;

void EventLoop::run(UniqueFd listenFd) {
    listenFd_ = listenFd.get();
    setNonBlocking(listenFd_);
    active_ = this;

    epoll_event ev{};
    ev.events = EPOLLIN;
    ev.data.fd = listenFd_;
    if (::epoll_ctl(epoll_.get(), EPOLL_CTL_ADD, listenFd_, &ev) != 0) {
        diagnose("epoll_ctl ADD(listen)", errno);
        active_ = nullptr;
        return;
    }

    std::cout << "event loop: epoll LT, listen fd=" << listenFd_
              << ", limits: connections=" << limits_.maxConnections
              << ", out_queue=" << limits_.maxOutQueue
              << ", idle_ms=" << limits_.idleTimeoutMs << "\n";

    events_.resize(kEpollBatch);
    while (!stopRequested_) {
        const int n = ::epoll_wait(epoll_.get(), events_.data(),
                                   static_cast<int>(events_.size()), kSweepIntervalMs);
        if (n < 0) {
            if (errno == EINTR) continue;  // сигнал до входа в epoll_wait — норма
            diagnose("epoll_wait", errno);
            break;
        }
        for (int i = 0; i < n; ++i) {
            const int fd = events_[i].data.fd;
            if (fd == listenFd_) {
                onListenEvent();
                continue;
            }
            // Соединение могло быть закрыто в этой же пачке: map — истина.
            auto it = connections_.find(fd);
            if (it == connections_.end() || it->second.closing) continue;
            onConnectionEvent(it->second, events_[i].events);
        }
        // Отложенное закрытие: fd не переиспользуется, пока пачка не разобрана.
        finishClosed();
        sweepIdle();
    }

    for (auto& kv : connections_) ::close(kv.first);
    connections_.clear();
    active_ = nullptr;
    std::cout << "event loop: done (accepted=" << accepted_
              << " rejected=" << rejected_ << ")\n";
}

void EventLoop::requestStop() {
    stopRequested_ = true;
}

void EventLoop::onListenEvent() {
    // Принимаем до EAGAIN: за одну готовность слушателя может стоять
    // несколько клиентов, и LT напомнит о них снова, если мы не успели.
    while (true) {
        sockaddr_in peer{};
        socklen_t len = sizeof(peer);
        const int fd = ::accept4(listenFd_, reinterpret_cast<sockaddr*>(&peer), &len,
                                 SOCK_NONBLOCK | SOCK_CLOEXEC);
        if (fd < 0) {
            if (errno == EAGAIN || errno == EWOULDBLOCK) break;  // очередь приёма пуста
            if (errno == EINTR) continue;
            diagnose("accept", errno);
            break;
        }
        if (connections_.size() >= limits_.maxConnections) {
            rejectBusy(fd);
            ++rejected_;
            std::cerr << "event loop: connection limit reached, rejected\n";
            continue;
        }
        Connection conn;
        conn.fd = fd;
        conn.lastActiveMs = nowMs();
        connections_.emplace(fd, std::move(conn));

        epoll_event ev{};
        ev.events = EPOLLIN;
        ev.data.fd = fd;
        if (::epoll_ctl(epoll_.get(), EPOLL_CTL_ADD, fd, &ev) != 0) {
            diagnose("epoll_ctl ADD", errno);
            connections_.erase(fd);
            ::close(fd);
            continue;
        }
        ++accepted_;
    }
}

void EventLoop::onConnectionEvent(Connection& conn, std::uint32_t events) {
    if (events & (EPOLLERR | EPOLLHUP)) {
        std::cerr << "event loop: connection error/hangup, closing\n";
        requestClose(conn);
        return;
    }
    if (events & EPOLLIN) onReadable(conn);
    if (conn.closing) return;
    if (events & EPOLLOUT) onWritable(conn);
}

void EventLoop::onReadable(Connection& conn) {
    char chunk[16384];
    while (!conn.closing) {
        const ssize_t n = ::recv(conn.fd, chunk, sizeof(chunk), 0);
        if (n > 0) {
            conn.lastActiveMs = nowMs();
            conn.inBuf.append(chunk, static_cast<std::size_t>(n));
            processInput(conn);
            continue;  // LT: вычитываем всё до EAGAIN
        }
        if (n == 0) {
            conn.peerClosed = true;
            if (conn.outQueue.empty()) {
                requestClose(conn);
            } else {
                // Клиент ушёл, но ответы ещё не отправлены: досылаем,
                // закроем, когда очередь опустеет.
                flushOut(conn);
            }
            break;
        }
        if (errno == EAGAIN || errno == EWOULDBLOCK) break;  // данных больше нет — норма
        if (errno == EINTR) continue;
        diagnose("recv", errno);
        requestClose(conn);
        break;
    }
}

void EventLoop::onWritable(Connection& conn) {
    flushOut(conn);
}

void EventLoop::processInput(Connection& conn) {
    std::string payload;
    while (!conn.closing) {
        const Extract st = extractFrame(conn, payload);
        if (st == Extract::NeedMore) break;
        if (st == Extract::Violation) {
            // Битый заголовок: соединение разрывается по спецификации v1.
            std::cerr << "event loop: frame violation, closing connection\n";
            requestClose(conn);
            return;
        }

        // --- Модуль 4, ЛР6: payload кадра "провод -> канонический текст" ---
        const trainer::net::Codec codec = trainer::net::sessionCodec();

        // Легаси-совместимость: канонический текст в json-режиме проходит
        // напрямую (старые клиенты и существующие тесты шлют канон без
        // кодирования), поведение цикла не меняется.
        if (codec == Codec::Json && payload.rfind("v1|", 0) == 0) {
            const std::string response =
                protocol::handleRequest(payload, domain_, &idempotency_);
            enqueueReply(conn, response);
            continue;
        }

        std::string decodeErr;
        const auto canonical =
            trainer::net::decodeRequestPayload(payload, codec, &decodeErr);
        if (!canonical) {
            // Декодер возвращает готовый канонический ERR-ответ; на всякий
            // случай — синтез, если формат сообщения не совпал.
            std::string errReply = decodeErr;
            if (errReply.rfind("v1|", 0) != 0)
                errReply = "v1|0|ERR|BAD_PAYLOAD|payload decode failed";
            std::cerr << "event loop: payload decode failed, replying ERR\n";
            std::string encodeErr;
            const auto wire =
                trainer::net::encodeResponsePayload(errReply, codec, &encodeErr);
            enqueueReply(conn, wire ? *wire : errReply);
            continue;
        }

        const std::string response =
            protocol::handleRequest(*canonical, domain_, &idempotency_);
        std::string encodeErr;
        const auto wire =
            trainer::net::encodeResponsePayload(response, codec, &encodeErr);
        if (!wire) std::cerr << "event loop: response encode failed\n";
        enqueueReply(conn, wire ? *wire : response);
    }
    flushOut(conn);
}

EventLoop::Extract EventLoop::extractFrame(Connection& conn, std::string& payload) {
    const std::string& buf = conn.inBuf;
    if (buf.size() < 4) return Extract::NeedMore;
    const std::uint32_t len = (static_cast<std::uint32_t>(static_cast<unsigned char>(buf[0])) << 24) |
                              (static_cast<std::uint32_t>(static_cast<unsigned char>(buf[1])) << 16) |
                              (static_cast<std::uint32_t>(static_cast<unsigned char>(buf[2])) << 8) |
                               static_cast<std::uint32_t>(static_cast<unsigned char>(buf[3]));
    if (len > kMaxPayload) return Extract::Violation;
    if (buf.size() < 4 + len) return Extract::NeedMore;
    payload.assign(buf, 4, len);
    conn.inBuf.erase(0, 4 + len);
    return Extract::Ok;
}

void EventLoop::enqueueReply(Connection& conn, const std::string& payload) {
    const std::uint32_t len = static_cast<std::uint32_t>(payload.size());
    std::string frame;
    frame.reserve(4 + payload.size());
    frame.push_back(static_cast<char>((len >> 24) & 0xFFu));
    frame.push_back(static_cast<char>((len >> 16) & 0xFFu));
    frame.push_back(static_cast<char>((len >> 8) & 0xFFu));
    frame.push_back(static_cast<char>(len & 0xFFu));
    frame += payload;

    if (conn.outQueue.size() - conn.outOffset + frame.size() > limits_.maxOutQueue) {
        // Клиент не читает ответы: обрываем соединение, чтобы очередь
        // росла безгранично (защита от медленного клиента).
        std::cerr << "event loop: out queue limit exceeded, closing connection\n";
        requestClose(conn);
        return;
    }
    conn.outQueue += frame;
}

void EventLoop::flushOut(Connection& conn) {
    if (conn.closing) return;
    while (conn.outOffset < conn.outQueue.size()) {
        const ssize_t n = ::send(conn.fd, conn.outQueue.data() + conn.outOffset,
                                 conn.outQueue.size() - conn.outOffset, MSG_NOSIGNAL);
        if (n > 0) {
            conn.outOffset += static_cast<std::size_t>(n);
            conn.lastActiveMs = nowMs();
            continue;
        }
        if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
            // Сокет-буфер полон: включаем EPOLLOUT и ждём готовности.
            // EAGAIN — нормальное состояние, а не ошибка.
            conn.wantWrite = true;
            updateInterest(conn);
            return;
        }
        if (n < 0 && errno == EINTR) continue;
        diagnose("send", errno);
        requestClose(conn);
        return;
    }
    // Очередь опустела: EPOLLOUT выключается — инвариант «EPOLLOUT
    // включён только при непустой очереди».
    conn.outQueue.clear();
    conn.outOffset = 0;
    if (conn.wantWrite) {
        conn.wantWrite = false;
        updateInterest(conn);
    }
    if (conn.peerClosed) requestClose(conn);
}

void EventLoop::updateInterest(Connection& conn) {
    epoll_event ev{};
    ev.events = EPOLLIN | (conn.wantWrite ? EPOLLOUT : 0u);
    ev.data.fd = conn.fd;
    if (::epoll_ctl(epoll_.get(), EPOLL_CTL_MOD, conn.fd, &ev) != 0) {
        diagnose("epoll_ctl MOD", errno);
        requestClose(conn);
    }
}

void EventLoop::requestClose(Connection& conn) {
    if (conn.closing) return;
    conn.closing = true;
    conn.wantWrite = false;
    ::epoll_ctl(epoll_.get(), EPOLL_CTL_DEL, conn.fd, nullptr);
    closedNow_.push_back(conn.fd);
}

void EventLoop::finishClosed() {
    for (const int fd : closedNow_) {
        connections_.erase(fd);
        ::close(fd);  // физическое закрытие — после разбора всей пачки epoll_wait
    }
    closedNow_.clear();
}

void EventLoop::sweepIdle() {
    const std::int64_t now = nowMs();
    for (auto& kv : connections_) {
        Connection& conn = kv.second;
        if (conn.closing) continue;
        if (now - conn.lastActiveMs <= limits_.idleTimeoutMs) continue;
        std::cerr << "event loop: idle timeout, closing connection\n";
        requestClose(conn);
    }
    if (!closedNow_.empty()) finishClosed();
}

}  // namespace net

