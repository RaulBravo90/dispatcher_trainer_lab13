#pragma once
#include <cstddef>
#include <deque>
#include <functional>
#include <optional>
#include <string>
#include <string_view>

namespace reliability {

enum class State { DISCONNECTED, CONNECTING, READY, DEGRADED, RECONNECTING, CLOSED };

std::string_view to_string(State s);

struct PendingCommand {
    std::string request_id;
    std::string payload;  // текстовый кадр протокола v1
};

// Ограниченная очередь на время деградации/переподключения.
// Переполнение - явный отказ запроса, а не молчаливое накопление.
inline constexpr std::size_t kMaxPending = 8;

class ClientStateMachine {
public:
    // Логгер получает (from, to, reason) на каждом переходе.
    using Logger = std::function<void(std::string_view from,
                                      std::string_view to,
                                      std::string_view reason)>;

    explicit ClientStateMachine(Logger logger = {});

    State state() const { return state_; }
    std::size_t pending_count() const { return pending_.size(); }

    // События со стороны транспорта.
    void on_connect_attempt();      // DISCONNECTED|RECONNECTING -> CONNECTING
    void on_connect_success();      // CONNECTING -> READY
    void on_connect_failure();      // CONNECTING -> DISCONNECTED|RECONNECTING
    void on_io_error();             // READY -> DEGRADED, DEGRADED -> RECONNECTING
    void on_recovered();            // DEGRADED -> READY (живость подтверждена)
    void on_reconnect_success();    // CONNECTING -> READY, очередь сливается
    void close();                   // любой -> CLOSED

    enum class EnqueueResult { SENT_NOW, BUFFERED, REJECTED };
    // Возврат причины отказа в why_rejected (заполняется только при REJECTED).
    EnqueueResult on_enqueue(PendingCommand cmd, std::string& why_rejected);

    // Слив накопленной очереди после восстановления (RECONNECTING -> READY).
    std::deque<PendingCommand> drain_pending();

private:
    void transit(State to, std::string reason);

    State state_ = State::DISCONNECTED;
    bool ever_connected_ = false;   // различаем первый коннект и переподключение
    std::deque<PendingCommand> pending_;
    Logger logger_;
};

} // namespace reliability
