#pragma once

#include "dispatcher/visual/VisualDescriptor.hpp"

#include <string>

class ISystemElement {
public:
    virtual ~ISystemElement() = default;

    virtual std::string id() const = 0;
    virtual std::string kind() const = 0;
    virtual std::string status() const = 0;
    virtual std::string summary() const = 0;

    // 👇 добавляем сразу в интерфейс
    virtual VisualDescriptor toVisualDescriptor() const = 0;
};