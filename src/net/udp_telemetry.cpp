#include "net/udp_telemetry.hpp"

#include <cerrno>
#include <cmath>
#include <cstdlib>
#include <vector>

namespace net {
namespace {

constexpr std::size_t kMaxPayload = 1200;   // проектный лимит телеметрии
constexpr std::size_t kMaxToken = 32;

bool isSafeToken(const std::string& text) {
    if (text.empty() || text.size() > kMaxToken) return false;
    for (char c : text) {
        const bool ok = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
                        (c >= '0' && c <= '9') || c == '-' || c == '_';
        if (!ok) return false;
    }
    return true;
}

bool parseUnsigned(const std::string& text, std::uint64_t& out) {
    if (text.empty() || text.size() > 20) return false;
    for (char c : text)
        if (c < '0' || c > '9') return false;   // знак и буквы запрещены
    errno = 0;
    char* end = nullptr;
    const unsigned long long value = std::strtoull(text.c_str(), &end, 10);
    if (errno != 0 || end != text.c_str() + text.size()) return false;
    out = value;
    return true;
}

bool parseFiniteDouble(const std::string& text, double& out) {
    if (text.empty() || text.size() > 32) return false;
    for (char c : text) {
        const bool ok = (c >= '0' && c <= '9') || c == '+' || c == '-' ||
                        c == '.' || c == 'e' || c == 'E';
        if (!ok) return false;                  // "nan"/"inf" отсекаются набором
    }
    errno = 0;
    char* end = nullptr;
    const double value = std::strtod(text.c_str(), &end);
    if (end != text.c_str() + text.size()) return false;   // хвост запрещён
    if (!std::isfinite(value)) return false;               // переполнение
    out = value;
    return true;
}

}  // namespace

TelemetryStatus parseMeasurement(const std::string& payload, Measurement& out) {
    if (payload.size() > kMaxPayload) return TelemetryStatus::TooLarge;

    std::vector<std::string> parts;
    std::string current;
    for (char c : payload) {
        if (c == '|') {
            parts.push_back(current);
            current.clear();
        } else if (static_cast<unsigned char>(c) < 0x20 || c == 0x7F) {
            return TelemetryStatus::BadSyntax;          // непечатаемые байты
        } else {
            current += c;
        }
    }
    parts.push_back(current);

    if (parts.size() != 5 || parts[0] != "v1") return TelemetryStatus::BadSyntax;
    if (!isSafeToken(parts[1])) return TelemetryStatus::BadSyntax;
    out.sourceId = parts[1];

    if (!parseUnsigned(parts[2], out.sequence)) return TelemetryStatus::BadSyntax;

    if (!isSafeToken(parts[3]) || parts[3] != "line_speed")
        return TelemetryStatus::BadSyntax;              // неизвестный параметр
    out.parameter = parts[3];

    if (!parseFiniteDouble(parts[4], out.value)) return TelemetryStatus::BadSyntax;
    if (!isParameterInRange(out.parameter, out.value))
        return TelemetryStatus::OutOfRange;

    return TelemetryStatus::Ok;
}

bool isParameterInRange(const std::string& parameter, double value) {
    if (parameter != "line_speed") return false;
    return value >= 0.0 && value <= 100.0;
}

std::string telemetryStatusToText(TelemetryStatus status) {
    switch (status) {
        case TelemetryStatus::Ok:         return "OK";
        case TelemetryStatus::BadSyntax:  return "BAD_SYNTAX";
        case TelemetryStatus::BadSource:  return "BAD_SOURCE";
        case TelemetryStatus::OutOfRange: return "OUT_OF_RANGE";
        case TelemetryStatus::TooLarge:   return "TOO_LARGE";
    }
    return "UNKNOWN";
}
Observation ObservationJournal::classify(const std::string& sourceId,
                                         std::uint64_t sequence) {
    auto it = lastSequence_.find(sourceId);
    if (it != lastSequence_.end()) {
        if (sequence <= it->second) {
            return Observation{ObservationKind::Duplicate, it->second, false};
        }
        const bool gap = sequence > it->second + 1;
        const std::uint64_t prev = it->second;
        it->second = sequence;
        return Observation{ObservationKind::New, prev, gap};
    }
    lastSequence_.emplace(sourceId, sequence);
    return Observation{ObservationKind::New, 0, false};
}

bool ObservationJournal::hasSource(const std::string& sourceId) const {
    return lastSequence_.count(sourceId) != 0;
}

}  // namespace net
