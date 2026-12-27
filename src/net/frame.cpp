#include "net/frame.hpp"

#include <arpa/inet.h>
#include <cerrno>
#include <stdexcept>
#include <sys/socket.h>

namespace net {

std::array<std::uint8_t, 4> lengthBytes(std::uint32_t n) {
    return {static_cast<std::uint8_t>(n >> 24),
            static_cast<std::uint8_t>(n >> 16),
            static_cast<std::uint8_t>(n >> 8),
            static_cast<std::uint8_t>(n)};
}

namespace {
std::uint32_t readLengthBE(const std::string& buffer) {
    return (static_cast<std::uint32_t>(static_cast<unsigned char>(buffer[0])) << 24) |
           (static_cast<std::uint32_t>(static_cast<unsigned char>(buffer[1])) << 16) |
           (static_cast<std::uint32_t>(static_cast<unsigned char>(buffer[2])) << 8) |
           static_cast<std::uint32_t>(static_cast<unsigned char>(buffer[3]));
}
}  // namespace

std::string encodeFrame(std::string_view payload) {
    if (payload.size() > kMaxPayload) {
        throw std::logic_error("payload exceeds kMaxPayload");
    }
    const auto len = lengthBytes(static_cast<std::uint32_t>(payload.size()));
    std::string out;
    out.reserve(kHeaderSize + payload.size());
    out.append(reinterpret_cast<const char*>(len.data()), len.size());
    out.append(payload);
    return out;
}

bool sendAll(int fd, std::string_view bytes) {
    std::size_t sent = 0;
    while (sent < bytes.size()) {
        const ssize_t n = ::send(fd, bytes.data() + sent, bytes.size() - sent,
                                 MSG_NOSIGNAL);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) return false;
        sent += static_cast<std::size_t>(n);
    }
    return true;
}

bool sendFrame(int fd, std::string_view payload) {
    if (payload.size() > kMaxPayload) return false;
    return sendAll(fd, encodeFrame(payload));
}

DecodeResult tryDecodeFrame(const std::string& buffer) {
    if (buffer.size() < kHeaderSize) return {FrameError::NeedMoreData, false, {}, 0};

    const std::uint32_t n = readLengthBE(buffer);
    if (n == 0) return {FrameError::Empty, false, {}, 0};
    if (n > kMaxPayload) return {FrameError::TooLarge, false, {}, 0};
    if (buffer.size() < kHeaderSize + static_cast<std::size_t>(n))
        return {FrameError::NeedMoreData, false, {}, 0};

    return {FrameError::None, true, buffer.substr(kHeaderSize, n),
            kHeaderSize + static_cast<std::size_t>(n)};
}

ReadStatus recvFrame(int fd, std::string& buffer, std::string& payload) {
    char chunk[1024];
    for (;;) {
        const auto res = tryDecodeFrame(buffer);
        if (res.hasFrame) {
            payload = res.payload;
            buffer.erase(0, res.consumed);
            return ReadStatus::Frame;
        }
        if (res.error == FrameError::TooLarge) return ReadStatus::TooLarge;
        if (res.error == FrameError::Empty) return ReadStatus::ProtocolError;

        const ssize_t n = ::recv(fd, chunk, sizeof(chunk), 0);
        if (n < 0) {
            if (errno == EINTR) continue;
            return ReadStatus::Error;
        }
        if (n == 0) return ReadStatus::Eof;
        buffer.append(chunk, static_cast<std::size_t>(n));
    }
}

}  // namespace net
