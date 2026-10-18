#include "dispatcher/core/SimulatorCore.hpp"

#include <cassert>
#include <variant>

using namespace dispatcher;

int main()
{
    SimulatorCore core;

    // 1. Добавление и поиск параметров
    core.addParameter({"robot_count", "5"});
    core.addParameter({"battery_level", "85"});

    auto robotCount = core.findParameter("robot_count");

    assert(robotCount.has_value());
    assert(robotCount->name == "robot_count");
    assert(robotCount->value == "5");

    assert(!core.findParameter("unknown_parameter").has_value());

    // 2. Успешное изменение параметра
    CommandResult result =
        core.applyOperatorCommand("robot_count", "7");

    assert(std::holds_alternative<CommandOk>(result));
    assert(core.findParameter("robot_count")->value == "7");

    // 3. Отрицательный сценарий: параметр не существует
    result = core.applyOperatorCommand("unknown_parameter", "10");

    assert(std::holds_alternative<CommandError>(result));
    assert(!core.findParameter("unknown_parameter").has_value());

    // 4. Отрицательный сценарий: пустое значение
    result = core.applyOperatorCommand("battery_level", "");

    assert(std::holds_alternative<CommandWarning>(result));
    assert(core.findParameter("battery_level")->value == "85");

    // 5. Добавление событий разных типов
    core.addEvent({3, EventType::Info, "System started", 1});
    core.addEvent({2, EventType::Warning, "Low battery", 5});
    core.addEvent({4, EventType::Alarm, "Safety zone violation", 5});
    core.addEvent({1, EventType::OperatorAction, "Command accepted", 2});

    // 6. Подсчёт и получение тревожных событий
   assert(core.countAlarmEvents() == 2);

    auto alarmEvents = core.getAlarmEvents();

    assert(alarmEvents.size() == 2);
    assert(alarmEvents[0].type == EventType::Warning);
    assert(alarmEvents[1].type == EventType::Alarm);

    // 7. Сортировка событий:
    // приоритет по убыванию, затем идентификатор по возрастанию
    auto sortedEvents = core.getSortedEvents();

    assert(sortedEvents.size() == 4);
    assert(sortedEvents[0].id == 2);
    assert(sortedEvents[1].id == 4);
    assert(sortedEvents[2].id == 1);
    assert(sortedEvents[3].id == 3);

    // 8. Статистика по типам событий
    auto statistics = core.getEventStatistics();

    assert(statistics.at(EventType::Info) == 1);
    assert(statistics.at(EventType::OperatorAction) == 1);
    assert(statistics.at(EventType::Warning) == 1);
    assert(statistics.at(EventType::Alarm) == 1);

    // 9. Получение описаний параметров
    auto descriptions = core.getParameterDescriptions();

    assert(descriptions.size() == 2);
    assert(descriptions[0] == "robot_count = 7");
    assert(descriptions[1] == "battery_level = 85");

    return 0;
}
