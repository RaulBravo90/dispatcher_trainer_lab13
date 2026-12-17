#include "net/frame.hpp"

#include <cstdint>
#include <iostream>
#include <string>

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
    const std::string frame = net::encodeFrame("PING");
    CHECK(frame.size() == 8);
    CHECK(static_cast<unsigned char>(frame[3]) == 4);
    auto res = net::tryDecodeFrame(frame);
    CHECK(res.hasFrame);
    CHECK(res.payload == "PING");
    CHECK(res.consumed == 8);

    std::string buf(frame.substr(0, 2));
    CHECK(net::tryDecodeFrame(buf).error == net::FrameError::NeedMoreData);
    buf += frame.substr(2, 2);
    CHECK(net::tryDecodeFrame(buf).error == net::FrameError::NeedMoreData);
    buf += frame.substr(4);
    CHECK(net::tryDecodeFrame(buf).hasFrame);

    buf = frame.substr(0, 6);
    CHECK(net::tryDecodeFrame(buf).error == net::FrameError::NeedMoreData);
    buf += frame.substr(6);
    CHECK(net::tryDecodeFrame(buf).hasFrame);

    buf = net::encodeFrame("PING") + net::encodeFrame("GET_STATUS");
    auto first = net::tryDecodeFrame(buf);
    CHECK(first.hasFrame && first.payload == "PING");
    buf.erase(0, first.consumed);
    auto second = net::tryDecodeFrame(buf);
    CHECK(second.hasFrame && second.payload == "GET_STATUS");

    CHECK(net::tryDecodeFrame(std::string{0, 0, 0, 0}).error ==
          net::FrameError::Empty);

    const std::uint32_t tooBig = net::kMaxPayload + 1;
    std::string big{static_cast<char>(tooBig >> 24),
                    static_cast<char>((tooBig >> 16) & 0xFF),
                    static_cast<char>((tooBig >> 8) & 0xFF),
                    static_cast<char>(tooBig & 0xFF)};
    CHECK(net::tryDecodeFrame(big).error == net::FrameError::TooLarge);

    const std::uint32_t maxN = net::kMaxPayload;
    std::string maxHdr{static_cast<char>(maxN >> 24),
                       static_cast<char>((maxN >> 16) & 0xFF),
                       static_cast<char>((maxN >> 8) & 0xFF),
                       static_cast<char>(maxN & 0xFF)};
    CHECK(net::tryDecodeFrame(maxHdr).error == net::FrameError::NeedMoreData);

    if (failures == 0) {
        std::cout << "frame_tests: all passed\n";
        return 0;
    }
    std::cerr << "frame_tests: " << failures << " failures\n";
    return 1;
}
