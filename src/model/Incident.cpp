#include "dispatcher/model/Incident.hpp"

Incident::Incident(const std::string& id, const std::string& description)
    : m_id(id), m_description(description), m_status("Critical") {}

std::string Incident::id() const {
    return m_id;
}

std::string Incident::kind() const {
    return "Incident";
}

std::string Incident::status() const {
    return m_status;
}

std::string Incident::summary() const {
    return "Incident " + m_id + ": " + m_description + " [" + m_status + "]";
}

VisualDescriptor Incident::toVisualDescriptor() const {
    return VisualDescriptor{
        m_id,
        "alarm_badge",
        m_description,
        "red",
        5
    };
}