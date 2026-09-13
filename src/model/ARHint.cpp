#include "dispatcher/model/ARHint.hpp"

ARHint::ARHint(const std::string& id, const std::string& text, const std::string& targetId)
    : m_id(id), m_text(text), m_targetId(targetId) {}

std::string ARHint::id() const {
    return m_id;
}

std::string ARHint::kind() const {
    return "ARHint";
}

std::string ARHint::status() const {
    return "Info";
}

std::string ARHint::summary() const {
    return "ARHint " + m_id + ": " + m_text + " -> target: " + m_targetId;
}

VisualDescriptor ARHint::toVisualDescriptor() const {
    return VisualDescriptor{
        m_id,
        "ar_hint",
        m_text,
        "blue",
        3
    };
}