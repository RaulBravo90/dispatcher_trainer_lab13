#pragma once
#include <string>
#include <vector>
#include <array>

// Шаг 3: Записи параметров ситуации
struct ParameterRecord {
    std::string name;
    double value;
    double minValue;
    double maxValue;
    std::string unit;
};

// Шаг 3: Записи журнала в памяти
struct EventRecord {
    std::string severity; // INFO, WARN, ERROR
    std::string source;   // параметр или команда
    std::string message;  // текст события
};

// Шаг 3: Псевдонимы типов
using ParameterList = std::vector<ParameterRecord>;
using EventLog = std::vector<EventRecord>;

// Шаг 5: Функции вывода и изменения параметров
void printParameters(const ParameterList& parameters);
bool setParameter(ParameterList& parameters, const std::string& name, double newValue);

// Шаг 4: Набор визуальных/AR-слоев
const std::array<std::string, 5>& visualLayerNames();

// Шаг 7: Проверка диапазона
bool isInRange(const ParameterRecord& parameter);