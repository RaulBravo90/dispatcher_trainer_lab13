#include "dispatcher/TrainerService.hpp"

namespace dispatcher {

TrainerService::TrainerService() = default;

int TrainerService::revision() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return domain_.revision();
}

std::string TrainerService::statusText() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return domain_.statusText();
}

double TrainerService::lineSpeed() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return domain_.lineSpeed();
}

TrainerService::ParamResult
TrainerService::setParam(const std::string& parameter, double value) {
    std::lock_guard<std::mutex> lock(mutex_);
    return domain_.setParam(parameter, value);
}

bool TrainerService::setUnitStatus(int unitId, const std::string& status) {
    std::lock_guard<std::mutex> lock(mutex_);
    return domain_.setUnitStatus(unitId, status);
}

TrainerService::AlertResult TrainerService::ackAlert(int alertId) {
    std::lock_guard<std::mutex> lock(mutex_);
    return domain_.ackAlert(alertId);
}

}  // namespace dispatcher
