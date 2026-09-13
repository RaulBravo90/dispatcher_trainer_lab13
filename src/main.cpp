#include "dispatcher/model/DispatcherModel.hpp"
#include "dispatcher/model/Train.hpp"
#include "dispatcher/model/Signal.hpp"
#include "dispatcher/model/Route.hpp"
#include "dispatcher/model/Incident.hpp"
#include "dispatcher/model/ARHint.hpp"
#include "dispatcher/visual/ConsoleVisualRenderer.hpp"

#include <memory>
#include <iostream>

int main() {
    DispatcherModel model;

    model.addElement(std::make_unique<Train>("T-17", "North route"));
    model.addElement(std::make_unique<Signal>("S-04", SignalState::Red));
    model.addElement(std::make_unique<Route>("R-02", "Station A", "Station B"));
    model.addElement(std::make_unique<Incident>("I-09", "Delay on section"));
    model.addElement(std::make_unique<ARHint>("AR-01", "Check signal S-04", "S-04"));

    auto summaries = model.collectSummaries();
    for (const auto& s : summaries) {
        std::cout << s << std::endl;
    }

    std::cout << "----- Visuals -----" << std::endl;

    ConsoleVisualRenderer renderer;
    renderer.render(model.collectVisualDescriptors());

    return 0;
}