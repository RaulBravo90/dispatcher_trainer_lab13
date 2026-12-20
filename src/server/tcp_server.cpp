#include "net/server.hpp"

#include "dispatcher/DomainService.hpp"

#include <sys/socket.h>

#include <iostream>
#include <memory>
#include <string>

int main(int argc, char** argv) {
    int port = 19090;
    if (argc > 1) port = std::atoi(argv[1]);

    try {
        // Доменный сервис владеет состоянием: единицы, line_speed, алерты.
        dispatcher::DomainService service;

        net::protocol::DomainAdapter adapter;
        adapter.getStatus = [&service]() { return service.statusText(); };
        adapter.getRevision = [&service]() { return service.revision(); };
        adapter.setUnitStatus = [&service](int unitId, const std::string& status) {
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
        std::cout << "LISTEN 127.0.0.1:" << port << '\n' << std::flush;

        net::UniqueFd client{::accept(listener.get(), nullptr, nullptr)};
        if (client.get() < 0) {
            net::diagnose("accept", errno);
            return 1;
        }
        net::serveOneClient(std::move(client), adapter);
        std::cerr << "server: done\n";
    } catch (const std::exception& e) {
        std::cerr << "server: fatal: " << e.what() << '\n';
        return 1;
    }
    return 0;
}

