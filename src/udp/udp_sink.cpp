// trainer_udp_sink — приёмник телеметрии MEASUREMENT (UDP, порт 19091).
#include "net/udp_telemetry.hpp"

#include <arpa/inet.h>
#include <cerrno>
#include <cstring>
#include <fstream>
#include <iostream>
#include <sys/socket.h>
#include <unistd.h>

namespace {

constexpr std::size_t kRecvBuffer = 4096; // больше лимита 1200: видим реальную длину

void logObservation(const std::string& line) {
    static std::ofstream logFile("logs/udp_observations.log", std::ios::app);
    if (logFile) logFile << line << '\n';
    else std::cerr << "sink: журнал недоступен (создайте каталог logs)\n";
}

}  // namespace

int main(int argc, char** argv) {
    if (argc != 2) {
        std::cerr << "usage: trainer_udp_sink <port>\n";
        return 1;
    }
    const std::uint16_t port = static_cast<std::uint16_t>(std::atoi(argv[1]));

    int fd = ::socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0) {
        std::perror("socket");
        return 1;
    }
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = ::htons(port);
    ::inet_pton(AF_INET, "127.0.0.1", &addr.sin_addr);
    if (::bind(fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0) {
        std::perror("bind");   // занятый порт — ошибка конфигурации
        ::close(fd);
        return 1;
    }
    std::cout << "SINK LISTEN udp://127.0.0.1:" << port << '\n' << std::flush;

    net::ObservationJournal journal;
    char buffer[kRecvBuffer];
    for (;;) {
        ssize_t n = ::recvfrom(fd, buffer, sizeof(buffer), 0, nullptr, nullptr);
        if (n < 0) {
            if (errno == EINTR) continue;  // сигнал: повторить чтение
            std::perror("recvfrom");
            break;
        }
        const std::string payload(buffer, static_cast<std::size_t>(n));

        net::Measurement m;
        const net::TelemetryStatus st = net::parseMeasurement(payload, m);
        if (st == net::TelemetryStatus::Ok) {
            const net::Observation obs = journal.classify(m.sourceId, m.sequence);
            std::string line = "RX seq=" + std::to_string(m.sequence) +
                               " value=" + std::to_string(m.value) + " ";
            if (obs.kind == net::ObservationKind::Duplicate) {
                line += "STALE_OR_DUPLICATE";
            } else {
                line += "OK";
                if (obs.gapBefore)
                    line += " (GAP: пропущены " +
                            std::to_string(obs.prevSequence + 1) + ".." +
                            std::to_string(m.sequence - 1) + ")";
            }
            std::cout << line << '\n' << std::flush;
            logObservation(line);
        } else {
            const std::string line =
                "RX REJECTED " + net::telemetryStatusToText(st) + " (" + payload + ")";
            std::cout << line << '\n' << std::flush;
            logObservation(line);
        }
    }
    ::close(fd);
    return 0;
}
