#pragma once

#include "Bus.h"
#include "ComponentInterface.h"
#include <cstddef>
#include <memory>
#include <vector>

namespace milo {

// Registration order is startup order. One lifecycle thread owns the manager.
class ComponentManager {
public:
    ~ComponentManager();
    void add(std::unique_ptr<ComponentInterface> component);
    void start();
    void stop() noexcept;

private:
    Bus bus_;
    std::vector<std::unique_ptr<ComponentInterface>> components_;
    std::size_t started_ = 0;
};

} // namespace milo
