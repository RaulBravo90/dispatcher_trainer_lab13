#include "net/json_codec.hpp"
#include <nlohmann/json.hpp>
#include <cmath>
#include <cctype>

namespace trainer::net {
namespace {

using nlohmann::json;

bool validIdentifier(const std::string& s) {
    if (s.empty() || s.size() > 64) return false;
    for (unsigned char c : s)
        if (!std::isalnum(c) && c != '_' && c != '.' && c != '-') return false;
    return true;
}

bool validRange(const std::string& parameter, double v) {
    if (parameter == "line_speed")     return v >= 0.0 && v <= 1000.0;
    if (parameter == "battery_level")  return v >= 0.0 && v <= 100.0;
    if (parameter == "robot_count")    return v >= 0.0 && v <= 64.0;
    if (parameter == "task_queue")     return v >= 0.0 && v <= 10000.0;
    return false;
}

bool validUnit(const std::string& parameter, const std::string& unit) {
    if (parameter == "line_speed")    return unit == "mm/s";
    if (parameter == "battery_level") return unit == "%";
    return unit == "pcs";
}

struct KnownFields {
    bool source_id = false, sequence = false, parameter = false,
         value = false, unit = false, timestamp_ms = false;
};

} // namespace

std::string encodeMeasurementJson(const Measurement& m) {
    json j;
    j["source_id"] = m.source_id;
    j["sequence"]  = m.sequence;
    j["parameter"] = m.parameter;
    j["value"]     = m.value;
    if (m.unit) j["unit"] = *m.unit;
    return j.dump();
}

std::string encodeResponseJson(const std::string& requestId, bool ok,
                               const std::string& code,
                               const std::string& bodyJson) {
    json j;
    j["request_id"] = requestId;
    j["status"] = ok ? "ok" : "error";
    if (!ok) j["code"] = code;
    if (!bodyJson.empty()) j["data"] = json::parse(bodyJson);
    return j.dump();
}

std::optional<Measurement> parseMeasurementJson(const std::string& wire,
                                                JsonError* out) {
    const auto fail = [&out](std::string f, std::string r) {
        if (out) *out = {std::move(f), std::move(r)};
        return std::nullopt;
    };

    json j;
    try { j = json::parse(wire); }
    catch (const json::parse_error&) { return fail("payload", "not valid JSON"); }

    if (!j.is_object()) return fail("payload", "expected object");

    KnownFields seen;
    for (auto it = j.begin(); it != j.end(); ++it) {
        if (it.key() == "source_id") seen.source_id = true;
        else if (it.key() == "sequence") seen.sequence = true;
        else if (it.key() == "parameter") seen.parameter = true;
        else if (it.key() == "value") seen.value = true;
        else if (it.key() == "unit") seen.unit = true;
        else if (it.key() == "timestamp_ms") seen.timestamp_ms = true;
        else return fail(it.key(), "unknown field (strict mode)");
    }

    for (const char* k : {"source_id", "sequence", "parameter", "value"})
        if (!j.contains(k)) return fail(k, "missing required field");

    const auto& sid = j["source_id"];
    if (!sid.is_string() || !validIdentifier(sid.get<std::string>()))
        return fail("source_id", "must be 1..64 chars of [A-Za-z0-9._-]");

    const auto& seq = j["sequence"];
    if (!seq.is_number_unsigned() || seq.get<unsigned long long>() == 0)
        return fail("sequence", "must be unsigned integer >= 1");

    const auto& par = j["parameter"];
    if (!par.is_string()) return fail("parameter", "must be string");
    const std::string parameter = par.get<std::string>();
    if (parameter != "line_speed" && parameter != "battery_level" &&
        parameter != "robot_count" && parameter != "task_queue")
        return fail("parameter", "unknown parameter");

    const auto& val = j["value"];
    if (!val.is_number()) return fail("value", "must be number");
    const double value = val.get<double>();
    if (!std::isfinite(value)) return fail("value", "must be finite");
    if (!validRange(parameter, value))
        return fail("value", "out of domain range for " + parameter);

    Measurement m;
    m.source_id = sid.get<std::string>();
    m.sequence  = seq.get<unsigned long long>();
    m.parameter = parameter;
    m.value     = value;

    if (j.contains("unit")) {
        if (!j["unit"].is_string()) return fail("unit", "must be string");
        m.unit = j["unit"].get<std::string>();
        if (!validUnit(parameter, *m.unit))
            return fail("unit", "unit does not match parameter");
    }
    if (j.contains("timestamp_ms")) {
        if (!j["timestamp_ms"].is_number_unsigned())
            return fail("timestamp_ms", "must be unsigned integer");
    }
    if (out) out->field.clear();
    return m;
}

std::optional<std::string> parseRequestEchoJson(const std::string& wire,
                                                JsonError* out) {
    // Разбор кадра запроса с проверкой request_id и enum command.
    const auto fail = [&out](std::string f, std::string r) {
        if (out) *out = {std::move(f), std::move(r)};
        return std::nullopt;
    };
    json j;
    try { j = json::parse(wire); }
    catch (const json::parse_error&) { return fail("payload", "not valid JSON"); }
    if (!j.is_object() || !j.contains("request_id") || !j.contains("command"))
        return fail("payload", "request_id and command required");
    const auto& rid = j["request_id"];
    if (!rid.is_string() || !validIdentifier(rid.get<std::string>()))
        return fail("request_id", "must be 1..64 chars of [A-Za-z0-9._-]");
    return rid.get<std::string>() + "|" + j["command"].get<std::string>();
}

} // namespace trainer::net
