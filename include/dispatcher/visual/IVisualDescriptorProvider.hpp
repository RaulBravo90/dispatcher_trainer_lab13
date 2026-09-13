#pragma once

#include "VisualDescriptor.hpp"

class IVisualDescriptorProvider {
public:
    virtual ~IVisualDescriptorProvider() = default;

    virtual VisualDescriptor toVisualDescriptor() const = 0;
};