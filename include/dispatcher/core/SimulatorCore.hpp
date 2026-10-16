
#pragma once

#include <cstddef>
#include <map>
#include <string>
#include <vector>

namespace dispatcher {

struct ParameterRecord {
    std::string name;
    std::string value;
};

enum class EventType {
    Info,
    OperatorAction,
    Warning,
    Alarm
};

struct Event {
    std::size_t id{};
    EventType type{EventType::Info};
    std::string message;
    int priority{};
};

class SimulatorCore {
public:
    void addParameter(ParameterRecord parameter);
    void addEvent(Event event);

    const ParameterRecord* findParameter(
        const std::string& name
    ) const;

    std::size_t countAlarmEvents() const;
    std::vector<Event> getAlarmEvents() const;
    std::vector<Event> getSortedEvents() const;

    std::map<EventType, std::size_t> getEventStatistics() const;

    std::vector<std::string> getParameterDescriptions() const;

private:
    std::vector<ParameterRecord> parameters_;
    std::vector<Event> events_;
};

std::string eventTypeName(EventType type);

} // namespace dispatcher
