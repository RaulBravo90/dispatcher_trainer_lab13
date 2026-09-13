#include "dispatcher/model/Signal.hpp"

static std::string toString(SignalState state) {
    switch (state) {
        case SignalState::Red: return "Red";
        case SignalState::Yellow: return "Yellow";
        case SignalState::Green: return "Green";
    }
    return "Unknown";
}

Signal::Signal(const std::string& id, SignalState state)
    : m_id(id), m_state(state) {}

std::string Signal::id() const {
    return m_id;
}

std::string Signal::kind() const {
    return "Signal";
}

std::string Signal::status() const {
    return toString(m_state);
}

std::string Signal::summary() const {
    return "Signal " + m_id + " state: " + toString(m_state);
}

VisualDescriptor Signal::toVisualDescriptor() const {
    std::string color = "green";

    if (m_state == SignalState::Red) color = "red";
    else if (m_state == SignalState::Yellow) color = "yellow";

    return VisualDescriptor{
        m_id,
        "alarm_badge",
        "Signal " + m_id,
        color,
        2
    };
}