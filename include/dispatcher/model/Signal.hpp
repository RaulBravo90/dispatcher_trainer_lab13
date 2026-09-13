#pragma once

#include "dispatcher/model/ISystemElement.hpp"
#include <string>

enum class SignalState {
    Red,
    Yellow,
    Green
};

class Signal : public ISystemElement {
private:
    std::string m_id;
    SignalState m_state;

public:
    Signal(const std::string& id, SignalState state);

    std::string id() const override;
    std::string kind() const override;
    std::string status() const override;
    std::string summary() const override;

    VisualDescriptor toVisualDescriptor() const override;
};