#include "net/server.hpp"

#include "net/codec_negotiation.hpp"
#include "net/payload_codec.hpp"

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

            // --- Модуль 4, ЛР6: канонический запрос из stdin -> payload ---
            // выбранного кодека (JSON-объект или protobuf-конверт).
            std::string encodeErr;
            const auto wireRequest =
                trainer::net::encodeRequestPayload(line, codec, &encodeErr);
            if (!wireRequest) {
                std::cerr << "client: encode failed: " << encodeErr << '\n';
                return 2;
            }
            if (!net::sendFrame(socket.get(), *wireRequest)) {
                std::cerr << "client: send failed\n";
                return 2;
            }

            std::string buffer;
            std::string wireReply;
            const net::ReadStatus st = net::recvFrame(socket.get(), buffer, wireReply);
            if (st != net::ReadStatus::Frame) {
                std::cerr << "client: no reply (status "
                          << static_cast<int>(st) << ")\n";
                return 2;
            }

            // --- Модуль 4, ЛР6: payload ответа -> канонический текст ---
            // для вывода в терминал.
            std::string decodeErr;
            const auto reply =
                trainer::net::decodeResponsePayload(wireReply, codec, &decodeErr);
            std::cout << "REPLY " << (reply ? *reply : wireReply) << '\n';
        }
    } catch (const std::system_error& e) {
        std::cerr << "client: " << e.what() << '\n';
        return 1;
    }
    return 0;
}
