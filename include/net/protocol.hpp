#pragma once
#include <functional>
#include <string>
#include <string_view>

namespace net::protocol {

// Адаптер к доменной модели модуля 1 (DispatchUnit). Заполняется в сервере;
// тесты подменяют заглушками.
struct DomainAdapter {
    std::function<std::string()> getStatus;                  // текст состояния
    std::function<bool(int, const std::string&)> setUnitStatus;  // unitId, статус
};

// Обрабатывает payload кадра и возвращает payload ответа.
std::string handleRequest(std::string_view payload, const DomainAdapter& domain);

}  // namespace net::protocol

