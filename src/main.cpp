#include "dispatcher/model/DispatcherModel.hpp"
#include "dispatcher/model/Robot.hpp"
#include "dispatcher/model/SafetyZone.hpp"
#include "dispatcher/model/RobotPath.hpp"
#include "dispatcher/model/Alarm.hpp"
#include "dispatcher/model/ARRobotHint.hpp"
#include "dispatcher/visual/ConsoleVisualRenderer.hpp"

#include <iostream>
#include <memory>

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

    return 0;
}