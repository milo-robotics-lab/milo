#pragma once

namespace milo {

class Bus;

class ComponentInterface {
public:
    virtual ~ComponentInterface() = default;
    // Return when ready. Release partially acquired resources before throwing.
    virtual void start(Bus& bus) = 0;
    // Called from the lifecycle thread. Safe to repeat.
    virtual void stop() noexcept = 0;
};

} // namespace milo
