
#include <gtest/gtest.h>

#include "core_systems/ComponentManager.h"
#include "mobile/MobileBridge.h"

#include <memory>

TEST(MobileBridgeTest, StartsAndStops) {
    milo::ComponentManager manager;

    manager.add(
        std::make_unique<milo::MobileBridge>()
    );

    EXPECT_NO_THROW(manager.start());
    EXPECT_NO_THROW(manager.stop());
    EXPECT_NO_THROW(manager.stop());
}
