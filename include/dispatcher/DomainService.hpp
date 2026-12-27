#pragma once

#include "dispatcher/DispatchUnit.hpp"
#include "dispatcher/DispatchTypes.hpp"

#include <string>
#include <vector>

namespace dispatcher {

// Сервис предметного состояния: единицы линии, параметр line_speed,
// ревизия состояния и журнал алертов. О сети ничего не знает.
class DomainService {
public:
    DomainService();

    // --- чтение (ревизию не меняют) ---
    int revision() const { return revision_; }
    double lineSpeed() const { return lineSpeed_; }

    // Текст состояния для GET_STATUS: ревизия, единицы, параметр линии.
    std::string statusText() const;

    // --- мутации (успех увеличивает ревизию на 1) ---
    enum class ParamResult { Ok, UnknownParameter, OutOfRange };
    ParamResult setParam(const std::string& parameter, double value);

    bool setUnitStatus(int unitId, const std::string& status);

    enum class AlertResult { Ok, NotFound, AlreadyAcked };
    AlertResult ackAlert(int alertId);

private:
    struct Alert {
        int id = 0;
        std::string message;
        bool acked = false;
    };

    std::vector<DispatchUnit> units_;
    std::vector<Alert> alerts_;
    double lineSpeed_ = 50.0;
    int revision_ = 0;
};

}  // namespace dispatcher
