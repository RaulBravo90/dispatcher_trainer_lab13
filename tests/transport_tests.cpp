// Граничные случаи транспорта на loopback,
// повторы sequence, диапазоны, лимит размера, конфликт bind,
// регрессия TCP-кадрирования через socketpair.
#include "net/frame.hpp"
#include "net/udp_telemetry.hpp"

#include <arpa/inet.h>
#include <cerrno>
#include <cstring>
#include <iostream>
#include <string>
#include <sys/socket.h>
#include <unistd.h>

namespace {

int failures = 0;

void check(bool condition, const std::string& what) {
    if (!condition) {
        std::cerr << "FAIL: " << what << '\n';
        ++failures;
    }
}

int makeUdpSocket(std::uint16_t port, bool& bound) {
    int fd = ::socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0) return -1;
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = ::htons(port);
    ::inet_pton(AF_INET, "127.0.0.1", &addr.sin_addr);
    bound = ::bind(fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == 0;
    return fd;
}

}  // namespace

int main() {
    using net::Measurement;
    using net::TelemetryStatus;

    // 1. Реальная доставка UDP по loopback: bind на эфемерный порт, sendto, recvfrom.
    {
        bool bound = false;
        int rx = makeUdpSocket(0, bound);
        check(rx >= 0 && bound, "udp: socket/bind");
        sockaddr_in addr{};
        socklen_t len = sizeof(addr);
        check(::getsockname(rx, reinterpret_cast<sockaddr*>(&addr), &len) == 0,
              "udp: getsockname");
        const std::uint16_t port = ::ntohs(addr.sin_port);

        int tx = ::socket(AF_INET, SOCK_DGRAM, 0);
        check(tx >= 0, "udp: sender socket");
        sockaddr_in dst{};
        dst.sin_family = AF_INET;
        dst.sin_port = ::htons(port);
        ::inet_pton(AF_INET, "127.0.0.1", &dst.sin_addr);
        const std::string payload = "v1|sensor-A|1|line_speed|72.5";
        check(::sendto(tx, payload.data(), payload.size(), 0,
                       reinterpret_cast<const sockaddr*>(&dst), sizeof(dst)) ==
                  static_cast<ssize_t>(payload.size()),
              "udp: sendto delivered");

        char buffer[4096];
        const ssize_t n = ::recvfrom(rx, buffer, sizeof(buffer), 0, nullptr, nullptr);
        check(n == static_cast<ssize_t>(payload.size()), "udp: one datagram = one read");
        Measurement m;
        check(net::parseMeasurement(std::string(buffer, static_cast<std::size_t>(n)), m) ==
                  TelemetryStatus::Ok,
              "udp: roundtrip parses as Ok");
        ::close(tx);
        ::close(rx);
    }

    // 2. Журнал наблюдений: повтор sequence и наблюдаемый пропуск.
    {
        net::ObservationJournal journal;
        const net::Observation o1 = journal.classify("s", 1);
        check(o1.kind == net::ObservationKind::New && !o1.gapBefore, "journal: first is New");
        const net::Observation o2 = journal.classify("s", 1);
        check(o2.kind == net::ObservationKind::Duplicate, "journal: repeat is Duplicate");
        const net::Observation o3 = journal.classify("s", 0);
        check(o3.kind == net::ObservationKind::Duplicate, "journal: older seq is Duplicate");
        const net::Observation o4 = journal.classify("s", 3);
        check(o4.kind == net::ObservationKind::New && o4.gapBefore,
              "journal: gap flagged, not treated as loss proof");
        const net::Observation o5 = journal.classify("other", 1);
        check(o5.kind == net::ObservationKind::New && !o5.gapBefore,
              "journal: per-source independence");
    }

    // 3. Предметные проверки через реальный сокет: вне диапазона и слишком большой размер.
    {
        bool bound = false;
        int rx = makeUdpSocket(0, bound);
        check(rx >= 0 && bound, "udp2: socket/bind");
        sockaddr_in addr{};
        socklen_t len = sizeof(addr);
        ::getsockname(rx, reinterpret_cast<sockaddr*>(&addr), &len);
        int tx = ::socket(AF_INET, SOCK_DGRAM, 0);
        sockaddr_in dst = addr;

        const std::string bad = "v1|s|1|line_speed|150.0";
        ::sendto(tx, bad.data(), bad.size(), 0,
                 reinterpret_cast<const sockaddr*>(&dst), sizeof(dst));
        char buffer[4096];
        ssize_t n = ::recvfrom(rx, buffer, sizeof(buffer), 0, nullptr, nullptr);
        Measurement m;
        check(net::parseMeasurement(std::string(buffer, static_cast<std::size_t>(n)), m) ==
                  TelemetryStatus::OutOfRange,
              "udp2: out of range detected after delivery");

        const std::string huge(1500, 'x');
        ::sendto(tx, huge.data(), huge.size(), 0,
                 reinterpret_cast<const sockaddr*>(&dst), sizeof(dst));
        n = ::recvfrom(rx, buffer, sizeof(buffer), 0, nullptr, nullptr);
        check(net::parseMeasurement(std::string(buffer, static_cast<std::size_t>(n)), m) ==
                  TelemetryStatus::TooLarge,
              "udp2: oversized datagram rejected");
        ::close(tx);
        ::close(rx);
    }

    // 4. Второй приёмник на том же порту: конфликт bind диагностируется.
    {
        bool bound = false;
        int first = makeUdpSocket(0, bound);
        check(first >= 0 && bound, "bind: first ok");
        sockaddr_in addr{};
        socklen_t len = sizeof(addr);
        ::getsockname(first, reinterpret_cast<sockaddr*>(&addr), &len);

        int second = ::socket(AF_INET, SOCK_DGRAM, 0);
        check(second >= 0, "bind: second socket created");
        const int rc = ::bind(second, reinterpret_cast<sockaddr*>(&addr), sizeof(addr));
        check(rc != 0 && errno == EADDRINUSE, "bind: duplicate port -> EADDRINUSE");
        ::close(second);
        ::close(first);
    }

    // 5. Регрессия TCP-кадрирования: заголовок по частям через socketpair.
    {
        int sv[2] = {-1, -1};
        check(::socketpair(AF_UNIX, SOCK_STREAM, 0, sv) == 0, "tcp: socketpair");
        const std::string body = "v1|t|PING";
        const unsigned char header[4] = {0, 0, 0,
                                         static_cast<unsigned char>(body.size())};
        check(::send(sv[0], header, 2, 0) == 2, "tcp: header part 1");
        check(::send(sv[0], header + 2, 2, 0) == 2, "tcp: header part 2");
        check(::send(sv[0], body.data(), body.size(), 0) ==
                  static_cast<ssize_t>(body.size()),
              "tcp: body");

        std::string acc, payload;
        const net::ReadStatus st = net::recvFrame(sv[1], acc, payload);
        check(st == net::ReadStatus::Frame, "tcp: frame assembled from fragments");
        check(payload == body, "tcp: payload intact");
        ::close(sv[0]);
        ::close(sv[1]);
    }

    if (failures != 0) {
        std::cerr << failures << " check(s) failed\n";
        return 1;
    }
    std::cout << "transport_tests: all checks passed\n";
    return 0;
}
