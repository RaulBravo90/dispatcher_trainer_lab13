#include "client_state.h"

namespace reliability {

std::string_view to_string(State s) {
    switch (s) {
        case State::DISCONNECTED: return "DISCONNECTED";
        case State::CONNECTING:   return "CONNECTING";
        case State::READY:        return "READY";
        case State::DEGRADED:     return "DEGRADED";
        case State::RECONNECTING: return "RECONNECTING";
        case State::CLOSED:       return "CLOSED";
    }
    return "?";
}

ClientStateMachine::ClientStateMachine(Logger logger)
    : logger_(std::move(logger)) {}

void ClientStateMachine::transit(State to, std::string reason) {
    const auto from = state_;
    state_ = to;
    if (logger_) logger_(to_string(from), to_string(to), reason);
}

void ClientStateMachine::on_connect_attempt() {
    if (state_ == State::DISCONNECTED || state_ == State::RECONNECTING)
        transit(State::CONNECTING, "connect attempt");
}

void ClientStateMachine::on_connect_success() {
    if (state_ != State::CONNECTING) return;
    ever_connected_ = true;
    transit(State::READY, "connected");
}

void ClientStateMachine::on_connect_failure() {
    if (state_ != State::CONNECTING) return;
    // Была ли когда-то живая сессия: первая серия попыток и переподключение
    // обрабатываются по-разному (переподключение продолжается в RECONNECTING).
    if (ever_connected_)
        transit(State::RECONNECTING, "connect failed, scheduling retry");
    else
        transit(State::DISCONNECTED, "connect failed");
}

void ClientStateMachine::on_io_error() {
    if (state_ == State::READY)
        transit(State::DEGRADED, "timeout or IO error");
    else if (state_ == State::DEGRADED)
        transit(State::RECONNECTING, "second error, transport considered lost");
}

void ClientStateMachine::on_recovered() {
    if (state_ == State::DEGRADED)
        transit(State::READY, "liveness confirmed");
}

void ClientStateMachine::on_reconnect_success() {
    if (state_ != State::CONNECTING) return;
    transit(State::READY, "reconnected, flushing pending queue");
}

void ClientStateMachine::close() {
    if (state_ == State::CLOSED) return;
    transit(State::CLOSED, "intentional stop");
}

ClientStateMachine::EnqueueResult
ClientStateMachine::on_enqueue(PendingCommand cmd, std::string& why_rejected) {
    switch (state_) {
        case State::READY:
            return EnqueueResult::SENT_NOW;
        case State::DEGRADED:
            pending_.push_back(std::move(cmd));
            if (pending_.size() > kMaxPending) { // страховка от роста в деградации
                why_rejected = "queue overflow in DEGRADED";
                pending_.pop_back();
                return EnqueueResult::REJECTED;
            }
            return EnqueueResult::BUFFERED;
        case State::RECONNECTING:
            if (pending_.size() >= kMaxPending) {
                why_rejected = "queue overflow in RECONNECTING (limit " +
                               std::to_string(kMaxPending) + ")";
                return EnqueueResult::REJECTED;
            }
            pending_.push_back(std::move(cmd));
            return EnqueueResult::BUFFERED;
        default:
            why_rejected = std::string("cannot enqueue in state ") +
                           std::string(to_string(state_));
            return EnqueueResult::REJECTED;
    }
}

std::deque<PendingCommand> ClientStateMachine::drain_pending() {
    std::deque<PendingCommand> out;
    out.swap(pending_);
    return out;
}

} // namespace reliability
