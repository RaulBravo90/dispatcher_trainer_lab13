#include "net/server.hpp"

#include "net/codec_negotiation.hpp"

#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <string>

int main(int argc, char** argv) {
    int port = 19090;
    if (argc > 1) port = std::atoi(argv[1]);

    // --- Модуль 4, ЛР6: кодек сессии на клиенте (--codec=json|protobuf) ---
    net::Codec codec = net::Codec::Json;
    if (argc > 2) {
        const auto parsed = net::parseCodecArg(argv[2]);
        if (!parsed) {
            std::cerr << "usage: trainer_tcp_client <port> --codec=json|protobuf\n";
            return 1;
        }
        codec = *parsed;
    }

    std::cout << "CLIENT codec=" << net::codecName(codec) << '\n';

    try {
        net::UniqueFd socket = net::connectTcp("127.0.0.1",
                                               static_cast<std::uint16_t>(port));
        std::string line;
        while (std::getline(std::cin, line)) {
            if (line.empty()) break;
            if (!net::sendFrame(socket.get(), line)) {
                std::cerr << "client: send failed\n";
                return 2;
            }
            std::string buffer;
            std::string payload;
            const net::ReadStatus st = net::recvFrame(socket.get(), buffer, payload);
            if (st != net::ReadStatus::Frame) {
                std::cerr << "client: no reply (status "
                          << static_cast<int>(st) << ")\n";
                return 2;
            }
            std::cout << "REPLY " << payload << '\n';
        }
    } catch (const std::system_error& e) {
        std::cerr << "client: " << e.what() << '\n';
        return 1;
    }
    return 0;
}
