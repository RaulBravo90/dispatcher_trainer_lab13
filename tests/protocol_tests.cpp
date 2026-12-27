#include "net/protocol.hpp"

#include <iostream>
#include <string>

namespace {
int failures = 0;
#define CHECK(cond)                                                      \
    do {                                                                 \
        if (!(cond)) {                                                   \
            ++failures;                                                  \
            std::cerr << "FAIL: " #cond " at line " << __LINE__ << '\n'; \
        }                                                                \
    } while (false)
}  // namespace

int main() {
    using net::protocol::DomainAdapter;
    DomainAdapter domain;
    domain.getStatus = []() {
        return "unit 1 RobotLine-1 zone=zone-A status=Available";
    };
    bool mutated = false;
    domain.setUnitStatus = [&mutated](int, const std::string&) {
        mutated = true;
        return true;
    };

    CHECK(net::protocol::handleRequest("v1|req-1|PING", domain) ==
          "v1|req-1|OK|PONG");
    CHECK(net::protocol::handleRequest("v1|req-2|GET_STATUS", domain) ==
          "v1|req-2|OK|unit 1 RobotLine-1 zone=zone-A status=Available");

    // Корректная мутация
    mutated = false;
    CHECK(net::protocol::handleRequest("v1|req-3|SET_UNIT_STATUS|1|maintenance",
                                       domain) ==
          "v1|req-3|OK|unit 1 set to maintenance");
    CHECK(mutated);

    // Некорректный id: нецелое и отрицательное — домен не вызывается
    mutated = false;
    CHECK(net::protocol::handleRequest("v1|req-4|SET_UNIT_STATUS|abc|maintenance",
                                       domain) ==
          "v1|req-4|ERR|BAD_REQUEST|id must be an integer");
    CHECK(net::protocol::handleRequest("v1|req-5|SET_UNIT_STATUS|-1|maintenance",
                                       domain) ==
          "v1|req-5|ERR|OUT_OF_RANGE|id must be positive");
    CHECK(!mutated);

    // Недопустимый статус — BAD_REQUEST, домен не вызывается
    CHECK(net::protocol::handleRequest("v1|req-6|SET_UNIT_STATUS|1|turbo", domain) ==
          "v1|req-6|ERR|BAD_REQUEST|unknown status turbo");
    CHECK(!mutated);

    // Отказ адаптера (юнита нет) — NOT_FOUND
    domain.setUnitStatus = [](int, const std::string&) { return false; };
    CHECK(net::protocol::handleRequest("v1|req-7|SET_UNIT_STATUS|99|maintenance",
                                       domain) ==
          "v1|req-7|ERR|NOT_FOUND|unit not found");
    domain.setUnitStatus = [](int, const std::string&) { return true; };

    // Неполные аргументы
    CHECK(net::protocol::handleRequest("v1|req-8|SET_UNIT_STATUS|1", domain) ==
          "v1|req-8|ERR|BAD_REQUEST|SET_UNIT_STATUS needs unit_id and status");

    // Версия, неизвестная команда, malformed
    CHECK(net::protocol::handleRequest("v9|req-y|PING", domain) ==
          "v1|req-y|ERR|UNSUPPORTED_VERSION|only v1 is supported");
    CHECK(net::protocol::handleRequest("v1|req-x|DELETE_ALL", domain) ==
          "v1|req-x|ERR|BAD_REQUEST|unknown command DELETE_ALL");
    CHECK(net::protocol::handleRequest("PING", domain).find("BAD_REQUEST") !=
          std::string::npos);
    CHECK(net::protocol::handleRequest("v1||PING", domain).find("BAD_REQUEST") !=
          std::string::npos);
   
   // Восстанавливаем лямбду с отслеживанием мутаций для идемпотентных кейсов
    domain.setUnitStatus = [&mutated](int, const std::string&) {
        mutated = true;
        return true;
    };

        // Идемпотентность request_id в рамках соединения
    net::protocol::IdempotencyCache cache;

    // Первое выполнение мутации — обычный ответ
    mutated = false;
    CHECK(net::protocol::handleRequest("v1|req-i1|SET_UNIT_STATUS|1|maintenance",
                                       domain, &cache) ==
          "v1|req-i1|OK|unit 1 set to maintenance");
    CHECK(mutated);

    // Повтор того же id и тела — кэшированный ответ, мутация НЕ выполняется
    mutated = false;
    CHECK(net::protocol::handleRequest("v1|req-i1|SET_UNIT_STATUS|1|maintenance",
                                       domain, &cache) ==
          "v1|req-i1|OK|unit 1 set to maintenance");
    CHECK(!mutated);

    // Тот же id с другим телом — CONFLICT, мутация НЕ выполняется
    CHECK(net::protocol::handleRequest("v1|req-i1|SET_UNIT_STATUS|1|offline",
                                       domain, &cache) ==
          "v1|req-i1|ERR|CONFLICT|request_id reused with different body");
    CHECK(!mutated);

    // Другой id — обычный ответ, мутация выполняется
    CHECK(net::protocol::handleRequest("v1|req-i2|SET_UNIT_STATUS|1|maintenance",
                                       domain, &cache) ==
          "v1|req-i2|OK|unit 1 set to maintenance");
    CHECK(mutated);

    // Изолированность соединений: новый кэш не знает про req-i1
    net::protocol::IdempotencyCache fresh;
    mutated = false;
    CHECK(net::protocol::handleRequest("v1|req-i1|SET_UNIT_STATUS|1|maintenance",
                                       domain, &fresh) ==
          "v1|req-i1|OK|unit 1 set to maintenance");
    CHECK(mutated);

    if (failures == 0) {
        std::cout << "protocol_tests: all passed\n";
        return 0;
    }
    std::cerr << "protocol_tests: " << failures << " failures\n";
    return 1;
}

