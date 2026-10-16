#include "dispatcher/core/parameter.hpp"
#include "dispatcher/core/range.hpp"
#include "dispatcher/core/rules.hpp"
#include "dispatcher/model/DispatcherModel.hpp"
#include "dispatcher/model/Robot.hpp"
#include "dispatcher/model/SafetyZone.hpp"
#include "dispatcher/model/RobotPath.hpp"
#include "dispatcher/model/Alarm.hpp"
#include "dispatcher/model/ARRobotHint.hpp"
#include "dispatcher/visual/ConsoleVisualRenderer.hpp"
#include "dispatcher/core/SimulatorCore.hpp"


#include <iostream>
#include <memory>
#include <vector>
#include <string>

using namespace dispatcher;

int main() {
    DispatcherModel model;

    // Робот роботизированной линии
    model.addElement(std::make_unique<Robot>("R-01", 85, ElementStatus::Normal)
);
       // Зона безопасности
    model.addElement(std::make_unique<SafetyZone>(
            "Z-01",
            SafetyZoneState::Clear
        )
    );

    // Траектория движения робота
   model.addElement(
    std::make_unique<RobotPath>(
        "P-01",
        "Assembly point",
        "Loading station",
        ElementStatus::Normal
    )
);

    // Предупреждение диспетчеру
    model.addElement(
    std::make_unique<Alarm>(
        "A-01",
        "Battery level is low",
        ElementStatus::Warning
    )
);

    // AR-подсказка для робота
   model.addElement(
    std::make_unique<ARRobotHint>(
        "AR-01",
        "Check robot R-01 battery",
        "R-01",
        ElementStatus::Warning
    )
);

    std::cout << "----- Robotic Line -----" << std::endl;

    const auto summaries = model.collectSummaries();

    for (const auto& summary : summaries) {
        std::cout << summary << std::endl;
    }

    std::cout << "----- Visuals -----" << std::endl;

    ConsoleVisualRenderer renderer;
    renderer.render(model.collectVisualDescriptors());

        std::cout << "----- Parameter Checks -----" << std::endl;

    Parameter<int> robotCount(
        "robot_count",
        "Robot count",
        5,
        "robots"
    );

    Parameter<int> taskQueue(
        "task_queue",
        "Task queue",
        12,
        "tasks"
    );

    Parameter<double> batteryLevel(
        "battery_level",
        "Battery level",
        85.0,
        "%"
    );

    std::vector<std::unique_ptr<ICheckRule>> rules;

    rules.push_back(std::make_unique<RangeRule<int>>(
        robotCount,
        Range<int>(1, 10),
        "Robot count is outside the normal range"
    ));

    rules.push_back(std::make_unique<RangeRule<int>>(
        taskQueue,
        Range<int>(0, 20),
        "Task queue is outside the normal range"
    ));

    rules.push_back(std::make_unique<RangeRule<double>>(
        batteryLevel,
        Range<double>(20.0, 100.0),
        "Battery level is outside the normal range"
    ));

    for (const auto& rule : rules) {
        const CheckResult result = rule->check();

        std::cout << result.parameterId
                  << ": " << result.message
                  << std::endl;
    }

        std::cout << "----- Safety Zone Check -----" << std::endl;

    Parameter<std::string> safetyZoneState(
        "safety_zone_state",
        "Safety zone state",
        "Clear",
        ""
    );

    if (safetyZoneState.value() == "Clear") {
        std::cout << safetyZoneState.id() << ": OK" << std::endl;
    } else {
        std::cout << safetyZoneState.id()
                  << ": Safety zone requires attention"
                  << std::endl;
    }

    std::cout << "----- STL Parameters and Events -----" << std::endl;

    SimulatorCore core;

    core.addParameter({"robot_count", "5"});
    core.addParameter({"task_queue", "12"});
    core.addParameter({"safety_zone_state", "Clear"});
    core.addParameter({"battery_level", "85%"});

    core.addEvent({1, EventType::Info, "Robotic line started", 1});
    core.addEvent({2, EventType::Warning, "Robot battery is low", 3});
    core.addEvent({3, EventType::OperatorAction, "Operator checked robot", 2});
    core.addEvent({4, EventType::Alarm, "Safety zone violation", 5});

    // Поиск параметра через std::find_if
    const auto* parameter = core.findParameter("battery_level");

    if (parameter != nullptr) {
        std::cout << "Found parameter: "
                  << parameter->name << " = "
                  << parameter->value << std::endl;
    }

    // Список параметров через std::transform
    std::cout << "Parameter list:" << std::endl;

    for (const auto& description : core.getParameterDescriptions()) {
        std::cout << "  " << description << std::endl;
    }

    // Подсчёт предупреждений и аварий через std::count_if
    std::cout << "Alarm and warning events: "
              << core.countAlarmEvents() << std::endl;

    // Сортировка копии журнала через std::sort
    std::cout << "Events sorted by priority:" << std::endl;

    for (const auto& event : core.getSortedEvents()) {
        std::cout << "  [" << event.priority << "] "
                  << event.id << ": "
                  << event.message << std::endl;
    }

    // Статистика по типам событий через std::map
    std::cout << "Event statistics:" << std::endl;

    for (const auto& [type, count] : core.getEventStatistics()) {
        std::cout << "  " << eventTypeName(type)
                  << ": " << count << std::endl;
    }

    return 0;
}