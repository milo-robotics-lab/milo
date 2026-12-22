#pragma once

#include "DriveCommand.h"
#include <optional>

namespace milo {

class DriveCommandArbiter {
public:
    explicit DriveCommandArbiter(bool allowAutonomy = false) : autonomous_(allowAutonomy) {}

    void accept(DriveCommand command, DriveClock::time_point now);
    DriveCommand select(DriveClock::time_point now) const;
    static constexpr std::chrono::milliseconds timeout{200};

private:
    bool autonomous_;
    std::optional<DriveCommand> latest_;
};

} // namespace milo
