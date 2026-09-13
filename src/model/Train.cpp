#include "dispatcher/model/Train.hpp"

Train::Train(const std::string& id, const std::string& route)
    : m_id(id), m_route(route), m_status("Normal") {}

std::string Train::id() const {
    return m_id;
}

std::string Train::kind() const {
    return "Train";
}

std::string Train::status() const {
    return m_status;
}

std::string Train::summary() const {
    return "Train " + m_id + " on route: " + m_route + " [" + m_status + "]";
}

VisualDescriptor Train::toVisualDescriptor() const {
    return VisualDescriptor{
        m_id,
        "marker",
        "Train: " + m_route,
        "green",
        1
    };
}