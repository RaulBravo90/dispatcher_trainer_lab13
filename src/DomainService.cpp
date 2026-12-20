#include "dispatcher/DomainService.hpp"

#include <cmath>
#include <cstdio>

namespace dispatcher {
namespace {

constexpr double kLineSpeedMin = 0.0;
constexpr double kLineSpeedMax = 100.0;

bool inLineSpeedRange(double v) {
    return std::isfinite(v) && v >= kLineSpeedMin && v <= kLineSpeedMax;
}

std::string statusToString(UnitStatus s) {
    switch (s) {
        case UnitStatus::Available:   return "Available";
        case UnitStatus::Busy:        return "Busy";
        case UnitStatus::Maintenance: return "Maintenance";
        case UnitStatus::Offline:     return "Offline";
    }
    return "Unknown";
}

std::string formatSpeed(double v) {
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%.1f", v);
    return buf;
}

}  // namespace

DomainService::DomainService() {
    units_.emplace_back(1, "RobotLine-1", "zone-A");
    units_.emplace_back(2, "RobotLine-2", "zone-B");
    // Стартовый журнал алертов: один открытый, одно уже подтверждённое —
    // чтобы продемонстрировать все три исхода ACK_ALERT.
    alerts_.push_back(Alert{1, "unit 2 pressure near limit", false});
    alerts_.push_back(Alert{2, "zone-B door sensor flapping", true});
}

std::string DomainService::statusText() const {
    std::string text = "revision=" + std::to_string(revision_);
    for (const auto& u : units_) {
        text += ";unit " + std::to_string(u.id()) + " " + u.name() +
                " zone=" + u.zone() + " status=" + statusToString(u.status());
    }
    text += ";line_speed=" + formatSpeed(lineSpeed_);
    return text;
}

DomainService::ParamResult DomainService::setParam(const std::string& parameter,
                                                   double value) {
    if (parameter != "line_speed") return ParamResult::UnknownParameter;
    if (!inLineSpeedRange(value)) return ParamResult::OutOfRange;
    lineSpeed_ = value;
    ++revision_;
    return ParamResult::Ok;
}

bool DomainService::setUnitStatus(int unitId, const std::string& status) {
    for (auto& u : units_) {
        if (u.id() != unitId) continue;
        if (status == "available")   { u.release();        ++revision_; return true; }
        if (status == "maintenance") { u.setMaintenance(); ++revision_; return true; }
        if (status == "offline")     { u.setOffline();     ++revision_; return true; }
        return false;  // статус уже проверен в протоколе; страховка
    }
    return false;
}

DomainService::AlertResult DomainService::ackAlert(int alertId) {
    for (auto& a : alerts_) {
        if (a.id != alertId) continue;
        if (a.acked) return AlertResult::AlreadyAcked;
        a.acked = true;
        ++revision_;
        return AlertResult::Ok;
    }
    return AlertResult::NotFound;
}

}  // namespace dispatcher
