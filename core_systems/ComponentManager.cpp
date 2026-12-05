#include "ComponentManager.h"
#include <stdexcept>
#include <utility>

namespace milo {

ComponentManager::~ComponentManager() { stop(); }

void ComponentManager::add(std::unique_ptr<ComponentInterface> component) {
    if (started_) throw std::logic_error("cannot register while running");
    if (!component) throw std::invalid_argument("missing component");
    components_.push_back(std::move(component));
}

void ComponentManager::start() {
    if (started_) throw std::logic_error("components already started");
    try {
        while (started_ < components_.size()) {
            components_[started_]->start(bus_);
            ++started_;
        }
    } catch (...) {
        stop();
        throw;
    }
}

void ComponentManager::stop() noexcept {
    while (started_) components_[--started_]->stop();
}

} // namespace milo
