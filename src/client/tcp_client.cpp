#include "net/server.hpp"

#include "net/codec_negotiation.hpp"
#include "net/payload_codec.hpp"

#include "reliability/client_state.h"

#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <random>
#include <string>
#include <thread>

#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

namespace {

using reliability::ClientStateMachine;
using reliability::PendingCommand;
using reliability::State;
using EnqueueResult = ClientStateMachine::EnqueueResult;

constexpr int kMaxConnectAttempts = 5;
constexpr int kRecvTimeoutMs = 2000;

// Повторять можно только идемпотентные команды (PING, GET_STATUS):
// их эффект не зависит от числа применений. Мутирующие (SET_*, ACK_*)
// не повторяются: после потери канала их исход неизвестен.
bool isRetryable(const std::string& line) {
    return line.rfind("SET_", 0) != 0 && line.rfind("ACK_", 0) != 0;
}

int backoffMs(int attempt, std::mt19937& rng) {
    const int capped = std::min(attempt, 6);              // защита от переполнения сдвига
    const int base = std::min(100 * (1 << capped), 8000); // cap 8000 мс
    std::uniform_int_distribution<int> jitter(0, 25);
    return base + jitter(rng);                            // seed не фиксирован: клиенты расходятся
}

// Команда из канонической строки: v1|<id>|<CMD>[|args...]
std::string commandOf(const std::string& canonical) {
    const std::size_t p1 = canonical.find('|');
    if (p1 == std::string::npos) return canonical;
    const std::size_t p2 = canonical.find('|', p1 + 1);
    if (p2 == std::string::npos) return {};
    const std::size_t end = canonical.find(' ', p2 + 1);
    return canonical.substr(p2 + 1,
                            end == std::string::npos
                                ? std::string::npos : end - (p2 + 1));
}

void setRecvTimeout(int fd) {
    timeval tv{};
    tv.tv_sec = kRecvTimeoutMs / 1000;
    tv.tv_usec = (kRecvTimeoutMs % 1000) * 1000;
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
}

enum class SendOutcome { Ok, TransportLost };

struct TcpReliableClient {
    std::uint16_t port = 19090;
    net::Codec codec = net::Codec::Json;
    ClientStateMachine sm{[](std::string_view from, std::string_view to,
                             std::string_view reason) {
        std::cout << "STATE " << from << " -> " << to << " (" << reason << ")\n";
    }};
    net::UniqueFd socket;
    std::string recvBuffer;
    std::mt19937 rng{std::random_device{}()};
    long seq = 0;
    // Тег клиента: request_id уникален между процессами (Шаг 4).
    std::string clientTag;

    bool connectOnce() {
        const State before = sm.state();
        sm.on_connect_attempt();
        try {
            socket = net::connectTcp("127.0.0.1", port);
        } catch (const std::system_error&) {
            sm.on_connect_failure();
            return false;
        }
        if (before == State::RECONNECTING)
            sm.on_reconnect_success();   // переподключение: очередь будет слита
        else
            sm.on_connect_success();     // первый успешный коннект
        setRecvTimeout(socket.get());
        return true;
    }

    // Один раунд: ограниченное число попыток с backoff+jitter.
    // Если раунд исчерпан, остаёмся в RECONNECTING/DISCONNECTED:
    // следующая введённая строка запустит новый раунд.
    bool connectWithRetries() {
        for (int i = 0; i < kMaxConnectAttempts; ++i) {
            if (connectOnce()) return true;
            const int pause = backoffMs(i, rng);
            std::cout << "RETRY connect in " << pause << " ms (attempt "
                      << (i + 1) << '/' << kMaxConnectAttempts << ")\n";
            std::this_thread::sleep_for(std::chrono::milliseconds(pause));
        }
        return false;
    }

    SendOutcome sendOnce(const std::string& payload) {
        if (!net::sendFrame(socket.get(), payload))
            return SendOutcome::TransportLost;
        recvBuffer.clear();
        std::string wireReply;
        const net::ReadStatus st = net::recvFrame(socket.get(), recvBuffer, wireReply);
        if (st != net::ReadStatus::Frame)
            return SendOutcome::TransportLost;
        std::string decodeErr;
        const auto reply =
            trainer::net::decodeResponsePayload(wireReply, codec, &decodeErr);
        std::cout << "REPLY " << (reply ? *reply : wireReply) << '\n';
        return SendOutcome::Ok;
    }

    void flushPending() {
        auto pending = sm.drain_pending();
        if (pending.empty()) return;
        std::cout << "FLUSHING " << pending.size() << " pending command(s)\n";
        for (const auto& cmd : pending) {
            if (sendOnce(cmd.payload) != SendOutcome::Ok) {
                // Слив прерван потерей канала: недоставленные команды теряются
                // (для повторяемых последняя строка может быть введена заново).
                std::cerr << "client: transport lost during flush\n";
                std::exit(3);
            }
        }
        std::cout << "FLUSHED " << pending.size() << " commands\n";
    }

    // Пока RECONNECTING - каждая новая строка запускает новый раунд ретраев.
    void ensureConnected() {
        if (sm.state() == State::RECONNECTING && connectWithRetries())
            flushPending();
    }

    void onTransportLost(const std::string& line, const std::string& payload,
                         const std::string& id) {
        sm.on_io_error(); // READY -> DEGRADED
        // Таймаут/разрыв оставляет фазу кадра неизвестной: каналу нельзя
        // доверять (ответ может прийти позже), считаем транспорт потерянным.
        sm.on_io_error(); // DEGRADED -> RECONNECTING

        if (isRetryable(line)) {
            std::string why;
            const EnqueueResult r =
                sm.on_enqueue(PendingCommand{id, payload}, why);
            if (r == EnqueueResult::BUFFERED)
                std::cout << "BUFFERED " << id << " (retry after reconnect)\n";
            else if (r == EnqueueResult::REJECTED)
                std::cout << "REJECTED " << id << ": " << why << '\n';
        } else {
            const std::string cmdOnly =
                line.substr(0, line.find('|'));   // без аргументов
            std::cout << "UNKNOWN_RESULT " << id << " '" << cmdOnly
                      << "' - повтор запрещён; сверка состояния через GET_STATUS\n";
        }

        if (!connectWithRetries())
            return; // очередь дожмёт на следующих строках
        flushPending();
    }

    void handleLine(const std::string& line) {
        // Ввод допускает короткую форму (PING, SET_PARAM 42) и полную
        // каноническую (v1|<id>|CMD|args...): канонизируем перед кодированием.
        std::string canonical;
        std::string id;
        if (line.rfind("v1|", 0) == 0) {
            canonical = line;
            const std::size_t p1 = canonical.find('|');
            const std::size_t p2 = canonical.find('|', p1 + 1);
            id = (p2 == std::string::npos)
                     ? "r" + std::to_string(++seq)
                     : canonical.substr(p1 + 1, p2 - p1 - 1);
        } else {
            id = clientTag + std::to_string(++seq);
            canonical = "v1|" + id + "|";
            bool first = true;
            std::size_t pos = 0;
            while (pos < line.size()) {
                const std::size_t sp = line.find(' ', pos);
                const std::string tok =
                    line.substr(pos, (sp == std::string::npos ? line.size() : sp) - pos);
                if (!tok.empty()) {
                    if (!first) canonical += '|';
                    canonical += tok;
                    first = false;
                }
                pos = (sp == std::string::npos) ? line.size() : sp + 1;
            }
        }

        std::string encodeErr;
        const auto wireRequest =
            trainer::net::encodeRequestPayload(canonical, codec, &encodeErr);
        if (!wireRequest) {
            std::cerr << "client: encode failed: " << encodeErr << '\n';
            std::exit(2);
        }

        ensureConnected();

        std::string why;
        switch (sm.on_enqueue(PendingCommand{id, *wireRequest}, why)) {
            case EnqueueResult::SENT_NOW:
                if (sendOnce(*wireRequest) == SendOutcome::Ok) return;
                onTransportLost(commandOf(canonical), *wireRequest, id);
                return;
            case EnqueueResult::BUFFERED:
                std::cout << "BUFFERED " << id << '\n';
                return;
            case EnqueueResult::REJECTED:
                std::cout << "REJECTED " << id << ": " << why << '\n';
                return;
        }
    }
};

} // namespace

int main(int argc, char** argv) {
    TcpReliableClient client;
    if (argc > 1) client.port = static_cast<std::uint16_t>(std::atoi(argv[1]));
    client.clientTag = "c" + std::to_string(static_cast<long>(getpid())) + "-";

    // --- Модуль 4, ЛР6: кодек сессии на клиенте (--codec=json|protobuf) ---
    if (argc > 2) {
        const auto parsed = net::parseCodecArg(argv[2]);
        if (!parsed) {
            std::cerr << "usage: trainer_tcp_client <port> --codec=json|protobuf\n";
            return 1;
        }
        client.codec = *parsed;
    }

    std::cout << "CLIENT codec=" << net::codecName(client.codec) << '\n';

    if (!client.connectWithRetries()) {
        std::cerr << "client: TRANSPORT_UNAVAILABLE after "
                  << kMaxConnectAttempts << " attempts\n";
        return 1;
    }

    try {
        std::string line;
        while (std::getline(std::cin, line)) {
            if (line.empty()) break;
            client.handleLine(line);
        }
    } catch (const std::system_error& e) {
        std::cerr << "client: " << e.what() << '\n';
        return 1;
    }
    return 0;
}
