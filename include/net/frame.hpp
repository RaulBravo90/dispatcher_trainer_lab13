#pragma once
#include <array>
#include <cstdint>
#include <string>
#include <string_view>

namespace net {

inline constexpr std::uint32_t kMaxPayload = 65536;
inline constexpr std::size_t kHeaderSize = 4;

// 4 байта длины в сетевом (big-endian) порядке.
std::array<std::uint8_t, 4> lengthBytes(std::uint32_t n);

// Готовый кадр: [len:4 BE][payload]. Бросает std::logic_error при превышении предела.
std::string encodeFrame(std::string_view payload);
bool sendFrame(int fd, std::string_view payload);
bool sendAll(int fd, std::string_view bytes);

enum class FrameError { None, NeedMoreData, Empty, TooLarge };

struct DecodeResult {
    FrameError error{FrameError::NeedMoreData};
    bool hasFrame{false};
    std::string payload;
    std::size_t consumed{0};
};

// Проверяет буфер на один полный кадр. Предел проверяется ДО выделения памяти.
DecodeResult tryDecodeFrame(const std::string& buffer);

enum class ReadStatus { Frame, Eof, Error, TooLarge, ProtocolError };

// Читает сокет до полного кадра. Буфер накапливается между вызовами.
ReadStatus recvFrame(int fd, std::string& buffer, std::string& payload);

}  // namespace net
