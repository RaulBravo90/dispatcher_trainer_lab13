#include "net/server.hpp"

#include "dispatcher/DispatchUnit.hpp"
#include "dispatcher/DispatchTypes.hpp"
#include "dispatcher/EventLog.hpp"

#include <sys/socket.h>

#include <cerrno>
#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>

namespace {

using dispatcher::DispatchUnit;
using dispatcher::UnitStatus;

std::string statusToString(UnitStatus s) {
    switch (s) {
        case UnitStatus::Available:   return "Available";
        case UnitStatus::Busy:        return "Busy";
        case UnitStatus::Maintenance: return "Maintenance";
        case UnitStatus::Offline:     return "Offline";
    }
    return "Unknown";
}

// === Адаптер к доменной модели модуля 1 (DispatchUnit) ===
net::protocol::DomainAdapter
makeDomainAdapter(std::vector<DispatchUnit>& units) {
    net::protocol::DomainAdapter adapter;
    adapter.getStatus = [&units]() {
        std::string text;
        for (const auto& u : units) {
            if (!text.empty()) text += ';';
            text += "unit " + std::to_string(u.id()) + " " + u.name() +
                    " zone=" + u.zone() +
                    " status=" + statusToString(u.status());
        }
        return text;
    };
    adapter.setUnitStatus = [&units](int unitId, const std::string& status) {
        for (auto& u : units) {
            if (u.id() != unitId) continue;
            if (status == "available")   { u.release();      return true; }
            if (status == "maintenance") { u.setMaintenance(); return true; }
            if (status == "offline")     { u.setOffline();     return true; }
            return false;  // статус уже проверен в протоколе; страховка
        }
        return false;  // юнит не найден -> NOT_FOUND
    };
    return adapter;
}

}  // namespace

int main(int argc, char** argv) {
    int port = 19090;
    if (argc > 1) port = std::atoi(argv[1]);

    try {
        dispatcher::EventLog log{"logs/server_events.log"};

        // Начальное состояние доменной модели: две единицы линии.
        std::vector<DispatchUnit> units;
        units.emplace_back(1, "RobotLine-1", "zone-A");
        units.emplace_back(2, "RobotLine-2", "zone-B");

        net::UniqueFd listener = net::listenTcp(static_cast<std::uint16_t>(port));
        std::cout << "LISTEN 127.0.0.1:" << port << '\n' << std::flush;

        net::UniqueFd client{::accept(listener.get(), nullptr, nullptr)};
        if (client.get() < 0) {
            net::diagnose("accept", errno);
            return 1;
        }
        net::serveOneClient(std::move(client), makeDomainAdapter(units));
        std::cerr << "server: done\n";
    } catch (const std::exception& e) {
        std::cerr << "server: fatal: " << e.what() << '\n';
        return 1;
    }
    return 0;
}

