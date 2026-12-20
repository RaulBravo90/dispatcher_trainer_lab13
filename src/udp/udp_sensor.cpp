// trainer_udp_sensor — эмулятор измерителя скорости линии (UDP).
// Воспроизводит контролируемый сценарий: нормальные измерения, повтор
// sequence, значение вне диапазона, некорректный формат.
#include <arpa/inet.h>
#include <charconv>
#include <chrono>
#include <cstring>
#include <iostream>
#include <string>
#include <sys/socket.h>
#include <thread>
#include <unistd.h>
#include <vector>

namespace {

struct SendStep {
    std::uint64_t sequence;
    std::string value;
    const char* note;
};

std::uint16_t parsePort(const char* text, bool& ok) {
    int value = 0;
    const auto res = std::from_chars(text, text + std::strlen(text), value);
    ok = res.ec == std::errc() && value > 0 && value < 65536;
    return static_cast<std::uint16_t>(value);
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        std::cerr << "usage: trainer_udp_sensor <port> [source_id]\n";
        return 1;
    }
    bool portOk = false;
    const std::uint16_t port = parsePort(argv[1], portOk);
    if (!portOk) {
        std::cerr << "sensor: некорректный порт\n";
        return 1;
    }
    const std::string source = (argc > 2) ? argv[2] : "sensor-A";

    const std::vector<SendStep> plan = {
        {1, "72.5", "OK"},
        {2, "73.1", "OK"},
        {2, "73.1", "повтор sequence"},
        {3, "150.0", "вне диапазона 0..100"},
        {4, "bad", "некорректный формат"},
        {5, "74.0", "OK после пропускных попыток"},
    };

    int fd = ::socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0) {
        std::perror("socket");
        return 1;
    }
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = ::htons(port);
    ::inet_pton(AF_INET, "127.0.0.1", &addr.sin_addr);

    for (const SendStep& step : plan) {
        const std::string payload = "v1|" + source + "|" +
                                    std::to_string(step.sequence) +
                                    "|line_speed|" + step.value;
        const ssize_t sent = ::sendto(fd, payload.data(), payload.size(), 0,
                                      reinterpret_cast<const sockaddr*>(&addr),
                                      sizeof(addr));
        if (sent < 0) {
            std::perror("sendto");  // успех sendto не подтверждает доставку
            ::close(fd);
            return 1;
        }
        std::cout << "TX seq=" << step.sequence << " value=" << step.value
                  << " (" << step.note << ")\n" << std::flush;
        std::this_thread::sleep_for(std::chrono::milliseconds(150));
    }
    ::close(fd);
    return 0;
}
