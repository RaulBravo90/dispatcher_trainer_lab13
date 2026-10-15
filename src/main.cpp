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

#include <iostream>
#include <memory>
#include <vector>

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

    return 0;
}