
#include <gtest/gtest.h>

#include "core_systems/ComponentManager.h"
#include "common/logging/LoggerComponent.h"

#include <memory>
#include <stdexcept>

TEST(LoggerComponentTest, StartsAndStops) {
    milo::ComponentManager manager;

    auto component =
        std::make_unique<milo::LoggerComponent>();

    auto* logger_component = component.get();

    manager.add(std::move(component));

    EXPECT_THROW(
        logger_component->get_logger(),
        std::logic_error
    );

    ASSERT_NO_THROW(manager.start());

    EXPECT_NO_THROW(
        logger_component->get_logger()
    );

    manager.stop();

    EXPECT_THROW(
        logger_component->get_logger(),
        std::logic_error
    );
}
