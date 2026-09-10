#include "dispatcher/EventLog.hpp"
#include "dispatcher/DispatchCenter.hpp"
#include "dispatcher/DispatchUnit.hpp"
#include "dispatcher/Incident.hpp"
#include "dispatcher/DispatchTypes.hpp"

int main() {
 dispatcher::EventLog log{"dispatch.log"};
 dispatcher::DispatchCenter center{log};
 center.addUnit(dispatcher::DispatchUnit{1, "Brigade A", "north"});
 center.addUnit(dispatcher::DispatchUnit{2, "Drone 1", "center"});
 center.addIncident(dispatcher::Incident{
 100,
 "Smoke detected near station",
 "north",
 dispatcher::Severity::High,
 dispatcher::VisualMarker::Alert
 });
 center.printState();
 center.assign(1, 100);
 center.printState();
 center.closeIncident(100);
 center.printState();
}
