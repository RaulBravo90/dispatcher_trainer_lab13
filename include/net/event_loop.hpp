#pragma once

#include "net/protocol.hpp"
#include "net/unique_fd.hpp"

#include <cstddef>
#include <cstdint>
#include <map>
#include <string>
#include <sys/epoll.h>
#include <vector>

namespace net {

// Лимиты event loop (см. docs/network/event_loop_design.md).
// Превышение любого лимита — явный отказ, а не безграничный рост памяти.
struct EventLoopLimits {
    std::size_t maxConnections = 64;        // одновременно открытых соединений
    std::size_t maxOutQueue = 1024 * 1024;  // предел исходящей очереди, байт/соединение
    std::int64_t idleTimeoutMs = 300000;    // максимальный простой соединения
};

// Состояние одного соединения. Каждый клиент владеет своими буферами —
// смешение данных разных клиентов невозможно по построению.
struct Connection {
    int fd = -1;                             // не владеет: закрытие в EventLoop
    std::string inBuf;                       // накопитель неполных кадров
    std::string outQueue;                    // ответы, ожидающие отправки
    std::size_t outOffset = 0;               // сколько байт outQueue уже ушло в сокет
    bool wantWrite = false;                  // включён ли сейчас EPOLLOUT
    bool peerClosed = false;                 // клиент закрыл сторону чтения
    bool closing = false;                    // отложенное закрытие (после пачки epoll_wait)
    std::int64_t lastActiveMs = 0;           // для тайм-аута простоя
};

// Событийный сервер: один поток, epoll в режиме LT, неблокирующие сокеты.
// Протокол v1, идемпотентность и домен — без изменений из ЛР4.
class EventLoop {
public:
    EventLoop(const protocol::DomainAdapter& domain,
              EventLoopLimits limits = EventLoopLimits{});
    ~EventLoop();

    EventLoop(const EventLoop&) = delete;
    EventLoop& operator=(const EventLoop&) = delete;

    // Принимает слушающий сокет от listenTcp(). Блокируется до requestStop().
    void run(UniqueFd listenFd);

    // Безопасно вызывать из обработчика SIGINT: только установка флага,
    // никакой логики закрытия внутри обработчика сигнала.
    void requestStop();

    // Счётчики для демо и отчёта.
    int acceptedTotal() const { return accepted_; }
    int rejectedTotal() const { return rejected_; }
    std::size_t connectionsAlive() const { return connections_.size(); }

    // Указатель активного цикла: обработчик SIGINT в main() дергает
    // EventLoop::activeLoop()->requestStop().
    static EventLoop* activeLoop() { return active_; }

private:
    enum class Extract { Ok, NeedMore, Violation };

    static EventLoop* active_;

    void onListenEvent();
    void onConnectionEvent(Connection& conn, std::uint32_t events);
    void onReadable(Connection& conn);
    void onWritable(Connection& conn);
    void processInput(Connection& conn);
    Extract extractFrame(Connection& conn, std::string& payload);
    void enqueueReply(Connection& conn, const std::string& payload);
    void flushOut(Connection& conn);
    void updateInterest(Connection& conn);
    void requestClose(Connection& conn);
    void finishClosed();
    void sweepIdle();

    protocol::DomainAdapter domain_;
    EventLoopLimits limits_;
    // Шаг 4: дедупликация на уровне сервера, а не соединения —
    // повтор запроса после переподключения клиента получает прежний ответ.
    // Граница (в матрице отказов): кэш в памяти процесса, при рестарте
    // сервера теряется; exactly-once при краху не заявляется.
    protocol::IdempotencyCache idempotency_;
    UniqueFd epoll_;
    int listenFd_ = -1;
    bool stopRequested_ = false;
    int accepted_ = 0;
    int rejected_ = 0;
    std::map<int, Connection> connections_;
    std::vector<int> closedNow_;      // fd, физически закрываемые после пачки событий
    std::vector<epoll_event> events_;
};

}  // namespace net
