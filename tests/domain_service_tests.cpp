#include "dispatcher/DomainService.hpp"

#include <cmath>
#include <iostream>
#include <string>

namespace {

int failures = 0;

void check(bool condition, const std::string& what) {
    if (!condition) {
        std::cerr << "FAIL: " << what << '\n';
        ++failures;
    }
}

}  // namespace

int main() {
    using dispatcher::DomainService;

    DomainService svc;

    // 1. Начальное состояние: ревизия 0, line_speed 50, единицы видны.
    check(svc.revision() == 0, "initial revision");
    check(std::abs(svc.lineSpeed() - 50.0) < 1e-9, "initial line_speed");
    check(svc.statusText().find("unit 1") != std::string::npos, "status has unit 1");
    check(svc.statusText().find("line_speed=50.0") != std::string::npos,
          "status has line_speed");

    // 2. Успешная мутация увеличивает ревизию ровно на 1.
    check(svc.setParam("line_speed", 81.5) == DomainService::ParamResult::Ok,
          "setParam ok");
    check(svc.revision() == 1, "revision bumped");
    check(svc.statusText().find("line_speed=81.5") != std::string::npos,
          "status reflects new value");

    // 3. Вне диапазона — состояние не меняется.
    check(svc.setParam("line_speed", 150.0) == DomainService::ParamResult::OutOfRange,
          "setParam above range");
    check(svc.setParam("line_speed", -1.0) == DomainService::ParamResult::OutOfRange,
          "setParam below range");
    check(svc.revision() == 1, "failed setParam keeps revision");
    check(std::abs(svc.lineSpeed() - 81.5) < 1e-9, "failed setParam keeps value");

    // 4. Неизвестный параметр отклоняется.
    check(svc.setParam("temperature", 36.6) ==
              DomainService::ParamResult::UnknownParameter,
          "unknown parameter");

    // 5. ACK_ALERT: три исхода; дубль не двигает ревизию.
    check(svc.ackAlert(1) == DomainService::AlertResult::Ok, "ack open alert");
    check(svc.revision() == 2, "ack bumped revision");
    check(svc.ackAlert(1) == DomainService::AlertResult::AlreadyAcked,
          "double ack detected");
    check(svc.revision() == 2, "double ack keeps revision");
    check(svc.ackAlert(2) == DomainService::AlertResult::AlreadyAcked,
          "pre-acked alert");
    check(svc.ackAlert(9) == DomainService::AlertResult::NotFound,
          "unknown alert");
    check(svc.revision() == 2, "failed acks keep revision");

    // 6. Мутация статуса единицы тоже учитывается в ревизии.
    check(svc.setUnitStatus(2, "maintenance"), "set unit status");
    check(svc.revision() == 3, "unit mutation bumped revision");
    check(!svc.setUnitStatus(7, "available"), "unknown unit rejected");

    if (failures != 0) {
        std::cerr << failures << " check(s) failed\n";
        return 1;
    }
    std::cout << "domain_service_tests: all checks passed\n";
    return 0;
}

