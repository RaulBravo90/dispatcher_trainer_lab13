#include "dispatcher/model/Route.hpp"

Route::Route(const std::string& id, const std::string& from, const std::string& to)
    : m_id(id), m_from(from), m_to(to), m_status("Normal") {}

std::string Route::id() const {
    return m_id;
}

std::string Route::kind() const {
    return "Route";
}

std::string Route::status() const {
    return m_status;
}

std::string Route::summary() const {
    return "Route " + m_id + ": " + m_from + " -> " + m_to + " [" + m_status + "]";
}

VisualDescriptor Route::toVisualDescriptor() const {
    return VisualDescriptor{
        m_id,
        "route_line",
        m_from + " -> " + m_to,
        "blue",
        1
    };
}