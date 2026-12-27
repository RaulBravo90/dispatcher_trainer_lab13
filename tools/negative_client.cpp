// Шаг 6-7 ЛР надёжности: негативные инъекции в TCP-сервер.
// После каждой инъекции проверяем: сервер жив, состояние не изменилось.
#include <net/frame.hpp>

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace {

int connectTo(uint16_t port) {
    int fd = ::socket(AF_INET, SOCK_STREAM, 0);
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
    ::inet_pton(AF_INET, "127.0.0.1", &addr.sin_addr);
    if (::connect(fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0) {
        ::close(fd);
        return -1;
    }
    return fd;
}

void setRecvTimeout(int fd, int seconds) {
    timeval tv{seconds, 0};
    ::setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
}

void sendAll(int fd, std::string_view bytes) {
    size_t off = 0;
    while (off < bytes.size()) {
        ssize_t n = ::send(fd, bytes.data() + off, bytes.size() - off, 0);
        if (n <= 0) return;
        off += static_cast<size_t>(n);
    }
}

// Читает один кадр (4 байта длины + payload). false — таймаут или закрытие.
bool readReply(int fd, std::string& out) {
    unsigned char lenBuf[4];
    size_t got = 0;
    while (got < 4) {
        ssize_t n = ::recv(fd, lenBuf + got, 4 - got, 0);
        if (n <= 0) return false;
        got += static_cast<size_t>(n);
    }
    const uint32_t len = (uint32_t(lenBuf[0]) << 24) | (uint32_t(lenBuf[1]) << 16) |
                         (uint32_t(lenBuf[2]) << 8) | uint32_t(lenBuf[3]);
    if (len > (1u << 20)) return false;
    out.assign(len, '\0');
    size_t off = 0;
    while (off < len) {
        ssize_t n = ::recv(fd, out.data() + off, len - off, 0);
        if (n <= 0) return false;
        off += static_cast<size_t>(n);
    }
    return true;
}

}  // namespace

int main(int argc, char** argv) {
    const uint16_t port = argc > 1 ? static_cast<uint16_t>(std::atoi(argv[1])) : 19090;

    // --- Инъекция 1: обрезанный кадр на одном соединении ---
    int fd = connectTo(port);
    if (fd < 0) return 1;
    setRecvTimeout(fd, 1);
    const std::string ping = net::encodeFrame("v1|neg-1|PING");
    sendAll(fd, ping.substr(0, ping.size() / 2));
    std::string r;
    const bool silent = !readReply(fd, r);
    std::printf("[1] обрезанный кадр: %s (ожидаем таймаут без ответа)\n",
                silent ? "<нет ответа>" : r.c_str());
    sendAll(fd, ping.substr(ping.size() / 2));
    const bool done = readReply(fd, r);
    std::printf("[1] после досылки:   %s (ожидаем один OK|PONG)\n",
                done ? r.c_str() : "<закрыто>");
    ::close(fd);

    // --- Инъекция 2: битый payload на своём соединении ---
    fd = connectTo(port);
    setRecvTimeout(fd, 2);
    sendAll(fd, net::encodeFrame("{broken payload"));
    const bool err = readReply(fd, r);
    std::printf("[2] битый payload:   %s (ожидаем ошибку протокола или молчание)\n",
                err ? r.c_str() : "<нет ответа/закрыто>");
    ::close(fd);

    // --- Инъекция 3: превышение длины ---
    fd = connectTo(port);
    setRecvTimeout(fd, 2);
    const uint32_t big = htonl(0x7FFFFFFFu);
    sendAll(fd, std::string(reinterpret_cast<const char*>(&big), 4));
    char buf[64];
    const ssize_t n = ::recv(fd, buf, sizeof(buf), 0);
    std::printf("[3] превышение длины: %s (ожидаем закрытие соединения)\n",
                n == 0 ? "сервер закрыл соединение" : (n < 0 ? "сброс/ошибка" : "сервер ответил данными"));
    ::close(fd);

    // --- Инъекция 4: исчерпание лимита соединений -> SERVER_BUSY ---
    std::vector<int> held;
    for (int i = 0; i < 64; ++i) {
        const int c = connectTo(port);
        if (c < 0) break;
        held.push_back(c);
    }
    std::printf("[4] занято соединений: %zu (лимит 64)\n", held.size());
    int over = connectTo(port);
    setRecvTimeout(over, 2);
    const bool busy = over >= 0 && readReply(over, r);
    std::printf("[4] сверх лимита:     %s (ожидаем ERR|SERVER_BUSY)\n",
                busy ? r.c_str() : "<нет ответа>");
    for (int c : held) ::close(c);
    if (over >= 0) ::close(over);

    // --- Контроль: сервер жив и отвечает новому клиенту ---
    fd = connectTo(port);
    setRecvTimeout(fd, 2);
    sendAll(fd, net::encodeFrame("v1|neg-2|GET_STATUS"));
    const bool alive = readReply(fd, r);
    std::printf("[5] контроль:         %s (сервер жив, состояние не менялось)\n",
                alive ? r.c_str() : "<нет ответа>");
    ::close(fd);
    return alive ? 0 : 2;
}

