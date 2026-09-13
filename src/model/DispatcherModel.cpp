#include "dispatcher/model/DispatcherModel.hpp"
#include "dispatcher/visual/IVisualDescriptorProvider.hpp"

void DispatcherModel::addElement(std::unique_ptr<ISystemElement> element) {
    elements.push_back(std::move(element));
}

std::vector<std::string> DispatcherModel::collectSummaries() const {
    std::vector<std::string> result;

    for (const auto& el : elements) {
        result.push_back(el->summary());
    }

    return result;
}

std::vector<VisualDescriptor> DispatcherModel::collectVisualDescriptors() const {
    std::vector<VisualDescriptor> result;

    for (const auto& el : elements) {
        result.push_back(el->toVisualDescriptor());
    }

    return result;
}