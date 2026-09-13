#pragma once

#include "dispatcher/model/ISystemElement.hpp"
#include <string>

class Route : public ISystemElement {
private:
    std::string m_id;
    std::string m_from;
    std::string m_to;
    std::string m_status;

public:
    Route(const std::string& id, const std::string& from, const std::string& to);

    std::string id() const override;
    std::string kind() const override;
    std::string status() const override;
    std::string summary() const override;

    VisualDescriptor toVisualDescriptor() const override;
};