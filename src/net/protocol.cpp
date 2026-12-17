#include "net/protocol.hpp"

#include <charconv>
#include <vector>

namespace net::protocol {
namespace {

std::vector<std::string> split(std::string_view s, char sep) {
    std::vector<std::string> parts;
    std::size_t pos = 0;
    while (true) {
        const std::size_t next = s.find(sep, pos);
        if (next == std::string_view::npos) {
            parts.emplace_back(s.substr(pos));
            break;
        }
        parts.emplace_back(s.substr(pos, next - pos));
        pos = next + 1;
    }
    return parts;
}

bool validRequestId(std::string_view id) {
    if (id.empty() || id.size() > 32) return false;
    for (const char c : id) {
        if (c == '|' || static_cast<unsigned char>(c) < 0x20 ||
            static_cast<unsigned char>(c) > 0x7E) return false;
    }
    return true;
}

std::string err(std::string_view id, std::string_view code, std::string_view what) {
    return "v1|" + std::string(id) + "|ERR|" + std::string(code) + "|" +
           std::string(what);
}

// Строгое целое: от начала до конца строки, без хвостов.
bool parseInt(const std::string& s, int& out) {
    const char* begin = s.data();
    const char* end = begin + s.size();
    const auto [p, ec] = std::from_chars(begin, end, out);
    return ec == std::errc{} && p == end;
}

}  // namespace

std::string handleRequest(std::string_view payload, const DomainAdapter& domain) {
    const auto parts = split(payload, '|');
    if (parts.size() < 3)
        return err("unknown", "BAD_REQUEST", "malformed message");

    const std::string& version = parts[0];
    const std::string& requestId = parts[1];
    const std::string& command = parts[2];

    if (!validRequestId(requestId))
        return err("unknown", "BAD_REQUEST", "invalid request_id");
    if (version != "v1")
        return err(requestId, "UNSUPPORTED_VERSION", "only v1 is supported");

    if (command == "PING") return "v1|" + requestId + "|OK|PONG";

    if (command == "GET_STATUS") {
        if (!domain.getStatus) return err(requestId, "INTERNAL_ERROR", "no domain");
        return "v1|" + requestId + "|OK|" + domain.getStatus();
    }

    if (command == "SET_UNIT_STATUS") {
        if (parts.size() != 5)
            return err(requestId, "BAD_REQUEST",
                       "SET_UNIT_STATUS needs unit_id and status");
        int unitId = 0;
        if (!parseInt(parts[3], unitId))
            return err(requestId, "BAD_REQUEST", "id must be an integer");
        if (unitId <= 0)
            return err(requestId, "OUT_OF_RANGE", "id must be positive");
        // Допустимые статусы проверяются в протоколе, до мутации домена.
        const std::string& status = parts[4];
        if (status != "available" && status != "maintenance" && status != "offline")
            return err(requestId, "BAD_REQUEST", "unknown status " + status);
        if (!domain.setUnitStatus)
            return err(requestId, "INTERNAL_ERROR", "no domain");
        if (!domain.setUnitStatus(unitId, status))
            return err(requestId, "NOT_FOUND", "unit not found");
        return "v1|" + requestId + "|OK|unit " + parts[3] + " set to " + status;
    }

    return err(requestId, "BAD_REQUEST", "unknown command " + command);
}

}  // namespace net::protocol

