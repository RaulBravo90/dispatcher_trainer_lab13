#include "net/protocol.hpp"

#include <cerrno>
#include <charconv>
#include <cmath>
#include <cstdlib>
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

// Строгое конечное число: только цифры, знак, точка и экспонента;
// "nan"/"inf" отсекаются набором символов, переполнение — isfinite.
bool parseDouble(const std::string& s, double& out) {
    if (s.empty() || s.size() > 32) return false;
    for (const char c : s) {
        const bool ok = (c >= '0' && c <= '9') || c == '+' || c == '-' ||
                        c == '.' || c == 'e' || c == 'E';
        if (!ok) return false;
    }
    errno = 0;
    char* end = nullptr;
    const double value = std::strtod(s.c_str(), &end);
    if (end != s.c_str() + s.size()) return false;
    if (!std::isfinite(value)) return false;
    out = value;
    return true;
}

// Разбор и исполнение одного запроса без учёта идемпотентности.
std::string dispatch(std::string_view payload, const DomainAdapter& domain) {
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

    if (command == "SET_PARAM") {
        if (parts.size() != 5)
            return err(requestId, "BAD_REQUEST", "SET_PARAM needs name and value");
        const std::string& name = parts[3];
        if (name != "line_speed")
            return err(requestId, "BAD_REQUEST", "unknown parameter " + name);
        double value = 0.0;
        if (!parseDouble(parts[4], value))
            return err(requestId, "BAD_REQUEST", "value must be a finite number");
        // Диапазон — предметная проверка, выполненная до вызова домена.
        if (value < 0.0 || value > 100.0)
            return err(requestId, "OUT_OF_RANGE", "line_speed must be 0..100");
        if (!domain.setParam)
            return err(requestId, "INTERNAL_ERROR", "no domain");
        if (domain.setParam(name, value) != ParamOutcome::Ok)
            return err(requestId, "INTERNAL_ERROR", "domain rejected param");
        const int revision = domain.getRevision ? domain.getRevision() : 0;
        return "v1|" + requestId + "|OK|line_speed=" + parts[4] +
               "|revision=" + std::to_string(revision);
    }

    if (command == "ACK_ALERT") {
        if (parts.size() != 4)
            return err(requestId, "BAD_REQUEST", "ACK_ALERT needs alert_id");
        int alertId = 0;
        if (!parseInt(parts[3], alertId))
            return err(requestId, "BAD_REQUEST", "alert_id must be an integer");
        if (alertId <= 0)
            return err(requestId, "OUT_OF_RANGE", "alert_id must be positive");
        if (!domain.ackAlert)
            return err(requestId, "INTERNAL_ERROR", "no domain");
        switch (domain.ackAlert(alertId)) {
            case AlertOutcome::Ok: {
                const int revision = domain.getRevision ? domain.getRevision() : 0;
                return "v1|" + requestId + "|OK|alert " + parts[3] +
                       " acked|revision=" + std::to_string(revision);
            }
            case AlertOutcome::AlreadyAcked:
                return err(requestId, "ALREADY_ACKED", "alert already acknowledged");
            case AlertOutcome::NotFound:
                return err(requestId, "NOT_FOUND", "alert not found");
        }
        return err(requestId, "INTERNAL_ERROR", "unreachable");
    }

    return err(requestId, "BAD_REQUEST", "unknown command " + command);
}

}  // namespace

std::string handleRequest(std::string_view payload, const DomainAdapter& domain,
                          IdempotencyCache* cache) {
    const auto parts = split(payload, '|');
    if (parts.size() < 3)
        return err("unknown", "BAD_REQUEST", "malformed message");
    if (!validRequestId(parts[1]))
        return err("unknown", "BAD_REQUEST", "invalid request_id");

    // Идемпотентность: повтор того же id с тем же телом — кэшированный ответ,
    // с другим телом — конфликт. Проверяется до любых мутаций домена.
    if (cache != nullptr) {
        const CacheLookup hit = cache->lookup(parts[1], payload);
        if (hit == CacheLookup::Replay)
            return cache->cachedResponse(parts[1]);
        if (hit == CacheLookup::Conflict)
            return err(parts[1], "CONFLICT", "request_id reused with different body");
    }

    const std::string response = dispatch(payload, domain);

    // Кэшируем только успешные ответы: повтор успешной операции не выполняет её заново.
    if (cache != nullptr && response.find("|OK|") != std::string::npos)
        cache->store(parts[1], payload, response);
    return response;
}

}  // namespace net::protocol

