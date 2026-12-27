#include "net/server.hpp"

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include <cerrno>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <stdexcept>
#include <string>
#include <system_error>

namespace net {

void diagnose(const char* op, int err) {
    std::cerr << "net: " << op << ": " << std::strerror(err) << " (errno "
              << err << ")\n";
}

UniqueFd listenTcp(std::uint16_t port) {
    UniqueFd fd{::socket(AF_INET, SOCK_STREAM, 0)};
    if (fd.get() < 0)
        throw std::system_error(errno, std::generic_category(), "socket");

    int reuse = 1;
    ::setsockopt(fd.get(), SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse));

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = ::htons(port);
    ::inet_pton(AF_INET, "127.0.0.1", &addr.sin_addr);

    if (::bind(fd.get(), reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0)
        throw std::system_error(errno, std::generic_category(), "bind");
    if (::listen(fd.get(), 4) != 0)
        throw std::system_error(errno, std::generic_category(), "listen");
    return fd;
}

UniqueFd connectTcp(const std::string& host, std::uint16_t port) {
    UniqueFd fd{::socket(AF_INET, SOCK_STREAM, 0)};
    if (fd.get() < 0)
        throw std::system_error(errno, std::generic_category(), "socket");

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = ::htons(port);
    ::inet_pton(AF_INET, host.c_str(), &addr.sin_addr);

    if (::connect(fd.get(), reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0)
        throw std::system_error(errno, std::generic_category(), "connect");
    return fd;
}

void serveOneClient(UniqueFd&& peer, const protocol::DomainAdapter& domain) {
    UniqueFd client{std::move(peer)};
    std::string buffer;       // накопитель неполных кадров между чтениями
    std::string payload;      // полезная нагрузка текущего кадра
    protocol::IdempotencyCache idempotency;  // кэш живёт в рамках соединения

    while (true) {
        const ReadStatus st = recvFrame(client.get(), buffer, payload);
        if (st == ReadStatus::Eof) {
            // Клиент корректно закрыл соединение между кадрами.
            break;
        }
        if (st == ReadStatus::Error) {
            // Системная ошибка чтения (в том числе тайм-аут): детали — в stderr сервера.
            break;
        }
        if (st == ReadStatus::TooLarge || st == ReadStatus::ProtocolError) {
            // Нарушение кадра: соединение разрывается по спецификации.
            std::cerr << "server: frame violation, closing connection\n";
            break;
        }

        // Кадр собран: обрабатываем запрос и отвечаем тем же кадром.
        const std::string response =
            protocol::handleRequest(payload, domain, &idempotency);
        if (!sendFrame(client.get(), response)) {
            std::cerr << "server: send failed, closing connection\n";
            break;
        }
    }
}


}  // namespace net

