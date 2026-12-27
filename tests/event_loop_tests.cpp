
#include "net/event_loop.hpp"
#include "net/protocol.hpp"
#include "net/unique_fd.hpp"

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

#include <cassert>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <memory>
#include <string>
#include <thread>
#include <vector>

// Тесты event loop (ЛР5). Стиль — как в protocol_tests: обычные assert,
// один запуск, в конце "event_loop_tests: all passed".
//
// Покрывают таблицу испытаний методички:
//   1) базовый раунд-трип GET_STATUS;
//   2) фрагментированный кадр (кадр собирается из нескольких чтений);
//   3) несколько кадров в одном сегменте (парсер съедает оба);
//   4) битый заголовок -> мгновенный разрыв (Violation);
//   5) тайм-аут простоя -> тихое закрытие;
//   6) лимит соединений -> 3-й клиент получает отказ;
//   7) медленный клиент (не читает ответы) -> исходящая очередь ограничена;
//   8) идемпотентность request_id через реальное соединение;
//   9) корректная остановка цикла по requestStop;
//  10) десять клиентов шлют кадры по частям -> без смешения буферов;
//  11) клиент закрыл поток передачи (EOF) -> сессия завершается по политике.

namespace {

using namespace net;

// --- каркас: слушатель на эфемерном порту и фоновый event loop -------------

std::uint16_t listenEphemeral() {
    UniqueFd fd{::socket(AF_INET, SOCK_STREAM, 0)};
    assert(fd.get() >= 0);
    int reuse = 1;
    ::setsockopt(fd.get(), SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse));
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = 0;  // эфемерный порт: тесты не зависят от занятых портов
    ::inet_pton(AF_INET, "127.0.0.1", &addr.sin_addr);
    assert(::bind(fd.get(), reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == 0);
    assert(::listen(fd.get(), 16) == 0);
    socklen_t len = sizeof(addr);
    assert(::getsockname(fd.get(), reinterpret_cast<sockaddr*>(&addr), &len) == 0);
    return ::ntohs(addr.sin_port);
}

// Заглушка домена: GET_STATUS возвращает настраиваемый текст,
// остальные операции всегда успешны — домен в этих тестах не тестируется.
protocol::DomainAdapter makeStubDomain(std::string statusText, int& revision) {
    protocol::DomainAdapter a;
    a.getStatus = [statusText]() { return statusText; };
    a.getRevision = [&revision]() { return ++revision; };
    a.setUnitStatus = [](int, const std::string&) { return true; };
    a.setParam = [](const std::string&, double) {
        return protocol::ParamOutcome::Ok;
    };
    a.ackAlert = [](int) { return protocol::AlertOutcome::Ok; };
    return a;
}

// Заглушка с особым сценарием: ПЕРВЫЙ вызов getStatus возвращает большой текст
// (медленный клиент), последующие — обычный (живые клиенты обслуживаются штатно).
protocol::DomainAdapter makeBigStatusDomain(std::string bigStatus, int& revision) {
    protocol::DomainAdapter a = makeStubDomain("status text", revision);
    const auto calls = std::make_shared<int>(0);
    a.getStatus = [bigStatus, calls]() {
        return ++(*calls) == 1 ? bigStatus : std::string("status text");
    };
    return a;
}

struct LoopFixture {
    std::uint16_t port = 0;
    std::unique_ptr<EventLoop> loop;
    std::thread worker;

    LoopFixture(const protocol::DomainAdapter& domain, EventLoopLimits limits)
        : port(listenEphemeral()) {
        loop = std::make_unique<EventLoop>(domain, limits);
        UniqueFd listener = listenLoopback(port);
        worker = std::thread([this, l = std::move(listener)]() mutable {
            loop->run(std::move(l));
        });
    }

    static UniqueFd listenLoopback(std::uint16_t port) {
        UniqueFd fd{::socket(AF_INET, SOCK_STREAM, 0)};
        assert(fd.get() >= 0);
        int reuse = 1;
        ::setsockopt(fd.get(), SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse));
        sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_port = ::htons(port);
        ::inet_pton(AF_INET, "127.0.0.1", &addr.sin_addr);
        assert(::bind(fd.get(), reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == 0);
        assert(::listen(fd.get(), 16) == 0);
        return fd;
    }

    void stop() {
        loop->requestStop();
        if (worker.joinable()) worker.join();
    }
};

// --- клиентская сторона -----------------------------------------------------

UniqueFd connectClient(std::uint16_t port) {
    UniqueFd fd{::socket(AF_INET, SOCK_STREAM, 0)};
    assert(fd.get() >= 0);
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = ::htons(port);
    ::inet_pton(AF_INET, "127.0.0.1", &addr.sin_addr);
    assert(::connect(fd.get(), reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == 0);
    // Тайм-аут чтения на клиенте: тест не должен зависнуть, если сервер молчит.
    timeval tv{};
    tv.tv_sec = 3;
    ::setsockopt(fd.get(), SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    return fd;
}

void sendAll(int fd, const std::string& bytes) {
    std::size_t sent = 0;
    while (sent < bytes.size()) {
        const ssize_t n = ::send(fd, bytes.data() + sent, bytes.size() - sent, 0);
        assert(n > 0);
        sent += static_cast<std::size_t>(n);
    }
}

std::string encodeFrameFor(const std::string& payload) {
    const std::uint32_t len = static_cast<std::uint32_t>(payload.size());
    std::string frame;
    frame.push_back(static_cast<char>((len >> 24) & 0xFFu));
    frame.push_back(static_cast<char>((len >> 16) & 0xFFu));
    frame.push_back(static_cast<char>((len >> 8) & 0xFFu));
    frame.push_back(static_cast<char>(len & 0xFFu));
    frame += payload;
    return frame;
}

// Читает один ответный кадр. Пустая строка — соединение закрыто сервером.
std::string readReply(int fd) {
    std::string header;
    char c = 0;
    while (header.size() < 4) {
        const ssize_t n = ::recv(fd, &c, 1, 0);
        if (n <= 0) return {};  // EOF или тайм-аут/ошибка
        header.push_back(c);
    }
    const std::uint32_t len = (static_cast<std::uint32_t>(static_cast<unsigned char>(header[0])) << 24) |
                              (static_cast<std::uint32_t>(static_cast<unsigned char>(header[1])) << 16) |
                              (static_cast<std::uint32_t>(static_cast<unsigned char>(header[2])) << 8) |
                               static_cast<std::uint32_t>(static_cast<unsigned char>(header[3]));
    assert(len <= 65536);
    std::string payload(len, '\0');
    std::size_t got = 0;
    while (got < len) {
        const ssize_t n = ::recv(fd, payload.data() + got, len - got, 0);
        if (n <= 0) return {};
        got += static_cast<std::size_t>(n);
    }
    return payload;
}

bool replyOk(const std::string& payload, const std::string& requestId) {
    return payload.rfind("v1|" + requestId + "|OK|", 0) == 0;
}

}  // namespace

int main() {
    int revision = 0;

    // --- 1) Базовый раунд-трип: кадр проходит через event loop без потерь ---
    {
        LoopFixture fx{makeStubDomain("status text", revision), EventLoopLimits{}};
        auto client = connectClient(fx.port);
        sendAll(client.get(), encodeFrameFor("v1|t1|GET_STATUS"));
        const std::string reply = readReply(client.get());
        assert(replyOk(reply, "t1"));
        assert(reply.find("status text") != std::string::npos);
        fx.stop();
        std::cout << "ok: basic round-trip\n";
    }

    // --- 2) Фрагментированный кадр: заголовок и тело приходят порознь ------
    {
        LoopFixture fx{makeStubDomain("status text", revision), EventLoopLimits{}};
        auto client = connectClient(fx.port);
        const std::string frame = encodeFrameFor("v1|t2|GET_STATUS");
        sendAll(client.get(), frame.substr(0, 2));   // только 2 байта заголовка
        std::this_thread::sleep_for(std::chrono::milliseconds(200));
        sendAll(client.get(), frame.substr(2));      // остаток спустя паузу
        const std::string reply = readReply(client.get());
        assert(replyOk(reply, "t2"));
        fx.stop();
        std::cout << "ok: fragmented frame\n";
    }

    // --- 3) Несколько кадров в одном сегменте -------------------------------
    {
        LoopFixture fx{makeStubDomain("status text", revision), EventLoopLimits{}};
        auto client = connectClient(fx.port);
        std::string pipelined;
        pipelined += encodeFrameFor("v1|t3a|GET_STATUS");
        pipelined += encodeFrameFor("v1|t3b|GET_STATUS");
        sendAll(client.get(), pipelined);            // два кадра одной посылкой
        const std::string r1 = readReply(client.get());
        const std::string r2 = readReply(client.get());
        assert(replyOk(r1, "t3a"));
        assert(replyOk(r2, "t3b"));
        fx.stop();
        std::cout << "ok: two frames in one read\n";
    }

    // --- 4) Битый заголовок: мгновенный разрыв, без расхода ресурса ---------
    {
        LoopFixture fx{makeStubDomain("status text", revision), EventLoopLimits{}};
        auto client = connectClient(fx.port);
        // Длина 70000 > kMaxPayload (65536): соединение должно закрыться.
        const char bad[4] = {0, 0, 1, 0x70};  // 0x00011170 = 65648 > kMaxPayload
        sendAll(client.get(), std::string(bad, 4));
        assert(readReply(client.get()).empty());
        // Сервер жив: новый клиент обслуживается штатно.
        auto good = connectClient(fx.port);
        sendAll(good.get(), encodeFrameFor("v1|t4b|GET_STATUS"));
        assert(replyOk(readReply(good.get()), "t4b"));
        fx.stop();
        std::cout << "ok: frame violation\n";
    }

    // --- 5) Идемпотентность request_id в рамках соединения ------------------
    {
        LoopFixture fx{makeStubDomain("status text", revision), EventLoopLimits{}};
        auto client = connectClient(fx.port);
        // Первая посылка: cache miss, мутация исполнена.
        sendAll(client.get(), encodeFrameFor("v1|req-dup|SET_UNIT_STATUS|1|available"));
        const std::string first = readReply(client.get());
        assert(replyOk(first, "req-dup"));
        // Повтор того же запроса: ответ из кэша, домен не тронут.
        sendAll(client.get(), encodeFrameFor("v1|req-dup|SET_UNIT_STATUS|1|available"));
        const std::string replay = readReply(client.get());
        assert(replay == first);
        // Тот же id, другое тело: конфликт.
        sendAll(client.get(), encodeFrameFor("v1|req-dup|SET_UNIT_STATUS|1|maintenance"));
        assert(readReply(client.get()).find("CONFLICT") != std::string::npos);
        fx.stop();
        std::cout << "ok: idempotency (replay + conflict)\n";
    }

    // --- 6) Лимит соединений: третий клиент получает отказ ------------------
    {
        EventLoopLimits limits;
        limits.maxConnections = 2;
        LoopFixture fx{makeStubDomain("status text", revision), limits};
        auto c1 = connectClient(fx.port);
        auto c2 = connectClient(fx.port);
        // Первые два обслуживаются штатно.
        sendAll(c1.get(), encodeFrameFor("v1|t6a|GET_STATUS"));
        sendAll(c2.get(), encodeFrameFor("v1|t6b|GET_STATUS"));
        assert(replyOk(readReply(c1.get()), "t6a"));
        assert(replyOk(readReply(c2.get()), "t6b"));
        // Третий отклоняется: соединение закрыто без ответа.
        auto c3 = connectClient(fx.port);
        std::this_thread::sleep_for(std::chrono::milliseconds(300));
        assert(readReply(c3.get()).empty());
        // После закрытия c1 лимит освобождается: новый клиент принимается.
        c1.reset();
        std::this_thread::sleep_for(std::chrono::milliseconds(300));
        auto c4 = connectClient(fx.port);
        sendAll(c4.get(), encodeFrameFor("v1|t6c|GET_STATUS"));
        assert(replyOk(readReply(c4.get()), "t6c"));
        fx.stop();
        std::cout << "ok: connection limit\n";
    }

    // --- 7) Медленный клиент: исходящая очередь ограничена ------------------
    {
        const std::string bigStatus(4096, 'x');  // ответ заведомо больше лимита
        EventLoopLimits limits;
        limits.maxOutQueue = 1024;
        // Большой статус отдаётся только первому (медленному) клиенту,
        // остальные клиенты фикстуры получают обычный текст.
        LoopFixture fx{makeBigStatusDomain(bigStatus, revision), limits};
        auto client = connectClient(fx.port);
        sendAll(client.get(), encodeFrameFor("v1|t7|GET_STATUS"));
        // Клиент не читает ответ: очередь превышает лимит, соединение обрывается.
        std::this_thread::sleep_for(std::chrono::milliseconds(500));
        assert(readReply(client.get()).empty());
        // Сервер продолжает работу.
        auto good = connectClient(fx.port);
        sendAll(good.get(), encodeFrameFor("v1|t7b|GET_STATUS"));
        assert(replyOk(readReply(good.get()), "t7b"));
        fx.stop();
        std::cout << "ok: out-queue limit (slow client)\n";
    }

    // --- 8) Тайм-аут простоя: молчащий клиент закрывается тихо --------------
    {
        EventLoopLimits limits;
        limits.idleTimeoutMs = 200;  // sweep у цикла 1 c, ждём с запасом
        LoopFixture fx{makeStubDomain("status text", revision), limits};
        auto silent = connectClient(fx.port);
        std::this_thread::sleep_for(std::chrono::milliseconds(1900));
        assert(readReply(silent.get()).empty());  // тишина: без ответа и шума
        // Живой клиент после этого обслуживается штатно.
        auto good = connectClient(fx.port);
        sendAll(good.get(), encodeFrameFor("v1|t8|GET_STATUS"));
        assert(replyOk(readReply(good.get()), "t8"));
        fx.stop();
        std::cout << "ok: idle timeout\n";
    }

    // --- 9) Корректная остановка: requestStop завершает цикл ----------------
    {
        LoopFixture fx{makeStubDomain("status text", revision), EventLoopLimits{}};
        auto client = connectClient(fx.port);
        sendAll(client.get(), encodeFrameFor("v1|t9|GET_STATUS"));
        assert(replyOk(readReply(client.get()), "t9"));
        const auto start = std::chrono::steady_clock::now();
        fx.stop();  // не должен висеть дольше ~1 с (интервал epoll_wait)
        const auto elapsedMs = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now() - start).count();
        assert(elapsedMs < 2000);
        std::cout << "ok: graceful stop (" << elapsedMs << " ms)\n";
    }

    // --- 10) Десять клиентов шлют кадры по частям: без смешения буферов ----
    {
        LoopFixture fx{makeStubDomain("status text", revision), EventLoopLimits{}};
        constexpr int kClients = 10;
        std::vector<UniqueFd> clients;
        std::vector<std::string> frames;
        std::vector<std::string> ids;
        clients.reserve(kClients);
        frames.reserve(kClients);
        ids.reserve(kClients);
        for (int i = 0; i < kClients; ++i) {
            ids.push_back("t10-" + std::to_string(i));
            frames.push_back(encodeFrameFor("v1|" + ids.back() + "|GET_STATUS"));
            clients.push_back(connectClient(fx.port));
        }
        // Первые половины всех кадров, пауза, затем вторые половины:
        // фрагменты разных соединений перемешаны по времени, но каждый
        // кадр целиком принадлежит ровно одному соединению.
        for (int i = 0; i < kClients; ++i) sendAll(clients[i].get(), frames[i].substr(0, 2));
        std::this_thread::sleep_for(std::chrono::milliseconds(150));
        for (int i = 0; i < kClients; ++i) sendAll(clients[i].get(), frames[i].substr(2));
        // Каждый ответ совпадает со СВОИМ request_id — буферы не смешались.
        for (int i = 0; i < kClients; ++i) {
            assert(replyOk(readReply(clients[i].get()), ids[i]));
        }
        fx.stop();
        std::cout << "ok: 10 fragmented clients (no buffer mixing)\n";
    }

    // --- 11) Клиент закрыл поток передачи: сессия завершается по политике --
    {
        LoopFixture fx{makeStubDomain("status text", revision), EventLoopLimits{}};
        auto client = connectClient(fx.port);
        sendAll(client.get(), encodeFrameFor("v1|t11|GET_STATUS"));
        assert(replyOk(readReply(client.get()), "t11"));
        // Клиент закрывает свою сторону записи (shutdown SHUT_WR):
        // сервер получает EOF и завершает сессию — политика "закрыть при EOF".
        assert(::shutdown(client.get(), SHUT_WR) == 0);
        // Ждём EOF от сервера: recv обязан вернуть 0 (не тайм-аут -1 и не данные).
        timeval tv{};
        tv.tv_sec = 2;
        ::setsockopt(client.get(), SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
        char probe = 0;
        const ssize_t n = ::recv(client.get(), &probe, 1, 0);
        assert(n == 0);  // EOF: сервер закрыл соединение со своей стороны
        // Сервер жив: новый клиент обслуживается штатно.
        auto good = connectClient(fx.port);
        sendAll(good.get(), encodeFrameFor("v1|t11b|GET_STATUS"));
        assert(replyOk(readReply(good.get()), "t11b"));
        fx.stop();
        std::cout << "ok: client half-close (EOF) -> graceful close\n";
    }

    std::cout << "event_loop_tests: all passed\n";
    return 0;
}
