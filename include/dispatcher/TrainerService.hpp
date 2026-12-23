#pragma once

#include "dispatcher/DomainService.hpp"

#include <mutex>
#include <string>

namespace dispatcher {

// Потокобезопасная обёртка над DomainService для многопоточного сервера.
// Контракт: мьютекс охватывает только операцию «проверить – применить –
// зафиксировать ревизию». Сетевой ввод-вывод (recv/send) выполняется
// вне мьютекса — медленный клиент не блокирует обработку чужих команд.
class TrainerService {
public:
    TrainerService();

    using ParamResult = DomainService::ParamResult;
    using AlertResult = DomainService::AlertResult;

    // --- чтение (ревизию не меняют) ---
    int revision() const;
    std::string statusText() const;
    
    // Текущее значение параметра линии (под тем же мьютексом).
    double lineSpeed() const;

    // --- мутации: успех увеличивает ревизию ровно на 1 ---
    ParamResult setParam(const std::string& parameter, double value);
    bool setUnitStatus(int unitId, const std::string& status);
    AlertResult ackAlert(int alertId);

private:
    DomainService domain_;
    mutable std::mutex mutex_;
};

}  // namespace dispatcher
