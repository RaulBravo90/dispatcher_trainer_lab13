#pragma once

#include "dispatcher/model/ISystemElement.hpp"
#include <string>

class ARHint : public ISystemElement {
private:
    std::string m_id;
    std::string m_text;
    std::string m_targetId;

public:
    ARHint(const std::string& id, const std::string& text, const std::string& targetId);

    std::string id() const override;
    std::string kind() const override;
    std::string status() const override;
    std::string summary() const override;

    VisualDescriptor toVisualDescriptor() const override;
};