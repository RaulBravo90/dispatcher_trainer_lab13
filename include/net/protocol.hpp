#pragma once
#include <functional>
#include <string>
#include <string_view>

namespace net::protocol {

// Итоги предметных мутаций; протокол переводит их в коды ответов.
enum class ParamOutcome { Ok, UnknownParameter, OutOfRange };
enum class AlertOutcome { Ok, NotFound, AlreadyAcked };

// Адаптер к доменной модели модуля 1 (DomainService). Заполняется в сервере;
// тесты подменяют заглушками. Пустые std::function допустимы: старые тесты
// ЛР2 заполняют только getStatus/setUnitStatus.
struct DomainAdapter {
    std::function<std::string()> getStatus;                  // текст состояния
    std::function<int()> getRevision;   // текущая ревизия состояния
    std::function<bool(int, const std::string&)> setUnitStatus;  // unitId, статус
    std::function<ParamOutcome(const std::string&, double)> setParam;
    std::function<AlertOutcome(int)> ackAlert;
};

// Обрабатывает payload кадра и возвращает payload ответа.
std::string handleRequest(std::string_view payload, const DomainAdapter& domain);

}  // namespace net::protocol

