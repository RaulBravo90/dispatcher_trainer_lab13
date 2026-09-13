#pragma once

#include "dispatcher/model/ISystemElement.hpp"
#include <string>

class Train : public ISystemElement {
private:
    std::string m_id;
    std::string m_route;
    std::string m_status;

public:
    Train(const std::string& id, const std::string& route);

    std::string id() const override;
    std::string kind() const override;
    std::string status() const override;
    std::string summary() const override;

    VisualDescriptor toVisualDescriptor() const override;
};