#include "net/server.hpp"

#include "net/event_loop.hpp"

#include "net/codec_negotiation.hpp"
#include "net/session_codec.hpp"

#include "dispatcher/TrainerService.hpp"

#include <cstdint>
#include <csignal>
#include <cstdlib>
#include <iostream>
#include <string>
#include <utility>

namespace {

// Обработчик сигнала: только установка флага остановки через активный
// event loop. Никакой логики закрытия сокетов внутри обработчика —
// epoll_wait просыпается по тайм-ауту и видит флаг.
void handleSignal(int) {
    if (auto* loop = net::EventLoop::activeLoop()) {
        loop->requestStop();
    }
}

}  // namespace

int main(int argc, char** argv) {
    int port = 19092;
    if (argc > 1) port = std::atoi(argv[1]);

    int idleTimeoutSec = 300;
    if (argc > 2) idleTimeoutSec = std::atoi(argv[2]);

    // --- Модуль 4, ЛР6: выбор кодека сессии (--codec=json|protobuf) ---
    net::Codec codec = net::Codec::Json;
    if (argc > 3) {
        const auto parsed = net::parseCodecArg(argv[3]);
        if (!parsed) {
            std::cerr << "usage: trainer_tcp_server <port> <idle_timeout_sec>"
                         " --codec=json|protobuf\n";
            return 1;
        }
        codec = *parsed;
    }
    // Единая точка кодека сессии: event loop читает её на каждом кадре.
    trainer::net::sessionCodec() = codec;

    try {
        // Потокобезопасный сервис: в event loop он работает из одного
        // потока, мьютекс остаётся как защита на случай будущих потоков.
        dispatcher::TrainerService service;

        net::protocol::DomainAdapter adapter;
        adapter.getStatus = [&service]() { return service.statusText(); };
        adapter.getRevision = [&service]() { return service.revision(); };
        adapter.setUnitStatus =
            [&service](int unitId, const std::string& status) {
                return service.setUnitStatus(unitId, status);
            };
        adapter.setParam = [&service](const std::string& name, double value)
            -> net::protocol::ParamOutcome {
            using Result = dispatcher::DomainService::ParamResult;
            switch (service.setParam(name, value)) {
                case Result::Ok:               return net::protocol::ParamOutcome::Ok;
                case Result::UnknownParameter: return net::protocol::ParamOutcome::UnknownParameter;
                case Result::OutOfRange:       return net::protocol::ParamOutcome::OutOfRange;
            }
            return net::protocol::ParamOutcome::Ok;  // недостижимо, страховка -Wreturn
        };
        adapter.ackAlert = [&service](int alertId) -> net::protocol::AlertOutcome {
            using Result = dispatcher::DomainService::AlertResult;
            switch (service.ackAlert(alertId)) {
                case Result::Ok:           return net::protocol::AlertOutcome::Ok;
                case Result::NotFound:     return net::protocol::AlertOutcome::NotFound;
                case Result::AlreadyAcked: return net::protocol::AlertOutcome::AlreadyAcked;
            }
            return net::protocol::AlertOutcome::Ok;  // недостижимо, страховка -Wreturn
        };

        net::UniqueFd listener = net::listenTcp(static_cast<std::uint16_t>(port));
        if (listener.get() < 0) {
            std::cerr << "server: cannot listen on port " << port << '\n';
            return 1;
        }

        // Лимиты event loop: тайм-аут простоя берётся из аргумента запуска,
        // остальные — значения по умолчанию из event_loop_design.md.
        net::EventLoopLimits limits;
        limits.idleTimeoutMs =
            static_cast<std::int64_t>(idleTimeoutSec) * 1000;

        std::signal(SIGINT, handleSignal);
        std::signal(SIGTERM, handleSignal);

        net::EventLoop loop(adapter, limits);

        std::cout << "LOOP epoll-lt CONN " << limits.maxConnections
                  << " OUT-BYTES " << limits.maxOutQueue
                  << " TIMEOUT " << idleTimeoutSec
                  << " CODEC " << net::codecName(codec)
                  << " LISTEN 127.0.0.1:" << port << '\n'
                  << std::flush;

        // Владение слушателем переходит в event loop; run() блокируется
        // до requestStop() из обработчика SIGINT/SIGTERM.
        loop.run(std::move(listener));

        std::cerr << "server: done\n";
    } catch (const std::exception& e) {
        std::cerr << "server: fatal: " << e.what() << '\n';
        return 1;
    }
    return 0;
}
