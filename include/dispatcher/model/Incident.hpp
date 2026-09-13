#pragma once

#include "dispatcher/model/ISystemElement.hpp"
#include <string>

class Incident : public ISystemElement {
private:
    std::string m_id;
    std::string m_description;
    std::string m_status;

public:
    Incident(const std::string& id, const std::string& description);

    std::string id() const override;
    std::string kind() const override;
    std::string status() const override;
    std::string summary() const override;

    VisualDescriptor toVisualDescriptor() const override;
};