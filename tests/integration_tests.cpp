#include "net/frame.hpp"
#include "net/protocol.hpp"
#include "net/server.hpp"
#include "net/unique_fd.hpp"

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <cstdint>
#include <iostream>
#include <string>
#include <thread>

namespace {
int failures = 0;
#define CHECK(cond)                                                      \
    do {                                                                 \
        if (!(cond)) {                                                   \
            ++failures;                                                  \
            std::cerr << "FAIL: " #cond " at line " << __LINE__ << '\n'; \
        }                                                                \
    } while (false)
}  // namespace

int main() {
    using namespace net;
    protocol::DomainAdapter domain;
    domain.getStatus = []() { return "unit 1 RobotLine-1 status=Available"; };
    domain.setUnitStatus = [](int, const std::string&) { return true; };

    // Слушающий сокет с эфемерным портом: bind к 0, порт узнаём через getsockname
    UniqueFd listener{::socket(AF_INET, SOCK_STREAM, 0)};
    CHECK(listener.get() >= 0);
    int reuse = 1;
    ::setsockopt(listener.get(), SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse));
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = 0;
    ::inet_pton(AF_INET, "127.0.0.1", &addr.sin_addr);
    CHECK(::bind(listener.get(), reinterpret_cast<sockaddr*>(&addr),
                 sizeof(addr)) == 0);
    CHECK(::listen(listener.get(), 4) == 0);
    socklen_t alen = sizeof(addr);
    CHECK(::getsockname(listener.get(), reinterpret_cast<sockaddr*>(&addr),
                        &alen) == 0);
    const std::uint16_t port = ::ntohs(addr.sin_port);

    std::thread serverThread([&] {
        for (int i = 0; i < 4; ++i) {
            UniqueFd client{::accept(listener.get(), nullptr, nullptr)};
            if (client.get() < 0) return;
            serveOneClient(std::move(client), domain);
        }
    });

    // Сценарий 1: два запроса подряд по одному соединению
    {
        UniqueFd client = connectTcp("127.0.0.1", port);
        CHECK(sendFrame(client.get(), "v1|req-1|PING"));
        std::string buf, payload;
        CHECK(recvFrame(client.get(), buf, payload) == ReadStatus::Frame);
        CHECK(payload == "v1|req-1|OK|PONG");
        CHECK(sendFrame(client.get(), "v1|req-2|GET_STATUS"));
        CHECK(recvFrame(client.get(), buf, payload) == ReadStatus::Frame);
        CHECK(payload == "v1|req-2|OK|unit 1 RobotLine-1 status=Available");
    }

    // Сценарий 2: фрагментированная отправка по 2 байта
    {
        UniqueFd client = connectTcp("127.0.0.1", port);
        const std::string frame = encodeFrame("v1|req-3|PING");
        for (std::size_t i = 0; i < frame.size(); i += 2)
            sendAll(client.get(), std::string_view(frame).substr(i, 2));
        std::string buf, payload;
        CHECK(recvFrame(client.get(), buf, payload) == ReadStatus::Frame);
        CHECK(payload == "v1|req-3|OK|PONG");
    }

    // Сценарий 3: два кадра одной посылкой
    {
        UniqueFd client = connectTcp("127.0.0.1", port);
        const std::string two = encodeFrame("v1|req-4|PING") +
                                encodeFrame("v1|req-5|GET_STATUS");
        CHECK(sendAll(client.get(), two));
        std::string buf, payload;
        CHECK(recvFrame(client.get(), buf, payload) == ReadStatus::Frame);
        CHECK(payload.find("req-4") != std::string::npos);
        CHECK(recvFrame(client.get(), buf, payload) == ReadStatus::Frame);
        CHECK(payload.find("req-5") != std::string::npos);
    }

    // Сценарий 4: обрыв в середине кадра — сервер корректно завершает соединение
    {
        UniqueFd client = connectTcp("127.0.0.1", port);
        const std::string partial = std::string{0, 0, 0, 10, 'A', 'B', 'C'};
        CHECK(sendAll(client.get(), partial));
    }

    serverThread.join();

    if (failures == 0) {
        std::cout << "integration_tests: all passed\n";
        return 0;
    }
    std::cerr << "integration_tests: " << failures << " failures\n";
    return 1;
}

