#include "trainer/model.hpp"
#include <iostream>

// Шаг 4. Создать фиксированный набор визуальных/AR-слоев
const std::array<std::string, 5>& visualLayerNames() {
    static const std::array<std::string, 5> layers = {
        "map",        // базовая карта диспетчерской зоны
        "routes",     // маршруты и связи объектов
        "objects",    // контролируемые объекты
        "alarms",     // тревоги, предупреждения и статусы
        "ar_markers"  // будущие элементы дополненной реальности
    };
    return layers;
}

// Шаг 5. Реализовать функцию вывода параметров (передача по const-ссылке)
void printParameters(const ParameterList& parameters) {
    std::cout << "Параметры диспетчерской ситуации:\n";
    for (const ParameterRecord& p : parameters) {
        std::cout << "- " << p.name << " = " << p.value << " " << p.unit
                  << " [" << p.minValue << ".." << p.maxValue << "]\n";
    }
}

// Шаг 5. Реализовать функцию изменения параметров (передача по обычной ссылке)
bool setParameter(ParameterList& parameters, const std::string& name, double newValue) {
    for (ParameterRecord& p : parameters) {
        if (p.name == name) {
            p.value = newValue;
            return true;
        }
    }
    return false;
}

// Шаг 7. Проверять диапазон параметров
bool isInRange(const ParameterRecord& parameter) {
    return parameter.value >= parameter.minValue &&
           parameter.value <= parameter.maxValue;
}