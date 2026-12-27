#include "client_state.h"
#include <iostream>

using reliability::ClientStateMachine;
using reliability::State;
using R = ClientStateMachine::EnqueueResult;

int main() {
    ClientStateMachine sm{[](std::string_view from, std::string_view to,
                             std::string_view reason) {
        std::cout << "STATE " << from << " -> " << to
                  << " (" << reason << ")\n";
    }};

    // 1) первая серия: две неудачи, третья попытка успешна (как в retry.cpp)
    sm.on_connect_attempt();
    sm.on_connect_failure();        // -> DISCONNECTED (первая серия)
    sm.on_connect_attempt();
    sm.on_connect_failure();        // -> DISCONNECTED
    sm.on_connect_attempt();
    sm.on_connect_success();        // -> READY

    // 2) канал деградирует: один таймаут -> DEGRADED, второй -> RECONNECTING
    sm.on_io_error();               // READY -> DEGRADED
    sm.on_recovered();              // DEGRADED -> READY (PING подтвердил живость)
    sm.on_io_error();               // READY -> DEGRADED
    sm.on_io_error();               // DEGRADED -> RECONNECTING

    // 3) ограниченная очередь в RECONNECTING: 8 буферизуются, 9-я отклонена
    std::string why;
    for (int i = 1; i <= 8; ++i) {
        const R r = sm.on_enqueue({"r" + std::to_string(i), "v1|r" + std::to_string(i) + "|GET_STATUS"},
                                  why);
        std::cout << "ENQUEUE r" << i << " -> "
                  << (r == R::BUFFERED ? "BUFFERED" :
                      r == R::SENT_NOW ? "SENT_NOW" : "REJECTED") << "\n";
    }
    const R overflow = sm.on_enqueue({"r9", "v1|r9|GET_STATUS"}, why);
    std::cout << "ENQUEUE r9 -> "
              << (overflow == R::REJECTED ? "REJECTED" : "?") << ": " << why << "\n";

    // 4) переподключение: очередь сливается целиком
    sm.on_connect_attempt();        // RECONNECTING -> CONNECTING
    sm.on_connect_failure();        // -> RECONNECTING (продолжаем ретраи)
    sm.on_connect_attempt();
    sm.on_reconnect_success();      // -> READY
    auto flushed = sm.drain_pending();
    std::cout << "FLUSHED " << flushed.size() << " commands (queue empty: "
              << (sm.pending_count() == 0 ? "yes" : "no") << ")\n";

    // 5) намеренная остановка
    sm.close();                     // READY -> CLOSED
    const R r2 = sm.on_enqueue({"rX", "v1|rX|GET_STATUS"}, why);
    std::cout << "ENQUEUE after close -> "
              << (r2 == R::REJECTED ? "REJECTED" : "?") << ": " << why << "\n";
}
