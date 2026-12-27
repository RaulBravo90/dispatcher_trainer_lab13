#pragma once
// Общая валидация домена (вариант D) для кодеков JSON и Protobuf.
// Правила повторяют docs/network/schema_contract.md.
#include <string>
#include <cctype>

namespace trainer::net::detail {

inline bool validIdentifier(const std::string& s) {
    if (s.empty() || s.size() > 64) return false;
    for (unsigned char c : s)
        if (!std::isalnum(c) && c != '_' && c != '.' && c != '-') return false;
    return true;
}

inline bool validParameter(const std::string& p) {
    return p == "line_speed" || p == "battery_level"
        || p == "robot_count" || p == "task_queue";
}

inline bool validRange(const std::string& parameter, double v) {
    if (parameter == "line_speed")     return v >= 0.0 && v <= 1000.0;
    if (parameter == "battery_level")  return v >= 0.0 && v <= 100.0;
    if (parameter == "robot_count")    return v >= 0.0 && v <= 64.0;
    if (parameter == "task_queue")     return v >= 0.0 && v <= 10000.0;
    return false;
}

inline bool validUnit(const std::string& parameter, const std::string& unit) {
    if (parameter == "line_speed")    return unit == "mm/s";
    if (parameter == "battery_level") return unit == "%";
    return unit == "pcs";
}

inline bool validCommand(const std::string& c) {
    return c == "PING" || c == "GET_STATUS" || c == "SET_UNIT_STATUS"
        || c == "SET_PARAM" || c == "ACK_ALERT";
}

} // namespace trainer::net::detail
