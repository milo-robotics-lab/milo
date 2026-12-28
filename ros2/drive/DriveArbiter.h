#pragma once

#include "DriveCommand.h"
#include <optional>

namespace milo {

class DriveArbiter {
public:
    explicit DriveArbiter(bool allowAutonomy = false) : autonomous_(allowAutonomy) {}

    void accept(DriveCommand command, DriveClock::time_point now);
    bool requestNavigation(DriveClock::time_point now);
    bool navigating() const { return autonomous_; }
    void revokeNavigation();
    DriveCommand select(DriveClock::time_point now) const;
    static constexpr std::chrono::milliseconds timeout{200};

private:
    bool autonomous_;
    std::optional<DriveCommand> idle_;
    std::optional<DriveCommand> latest_;
};

} // namespace milo
