#include "ComponentInterface.h"
#include "ComponentManager.h"

#include <gtest/gtest.h>

#include <memory>
#include <stdexcept>
#include <vector>

namespace {

// Positive IDs record start attempts. Negative IDs record stops.
class ComponentFake final : public milo::ComponentInterface {
public:
    ComponentFake(int id, std::vector<int>& events, const int& failing_id)
        : id_(id), events_(events), failing_id_(failing_id) {}

    void start(milo::Bus&) override {
        events_.push_back(id_);
        if (id_ == failing_id_) throw std::runtime_error("simulated startup failure");
    }
    void stop() noexcept override { events_.push_back(-id_); }

private:
    int id_;
    std::vector<int>& events_;
    const int& failing_id_;
};

class LifecycleTest : public ::testing::Test {
protected:
    void SetUp() override {
        for (int id : {1, 2, 3}) {
            manager->add(std::make_unique<ComponentFake>(id, events, failing_id));
        }
    }

    std::vector<int> events;
    int failing_id = 0;
    std::unique_ptr<milo::ComponentManager> manager = std::make_unique<milo::ComponentManager>();
};

// Startup follows the order in which components were registered.
TEST_F(LifecycleTest, StartsInRegistrationOrder) {
    manager->start();
    EXPECT_EQ(events, (std::vector<int>{1, 2, 3}));
}

// Explicit shutdown visits the started components in reverse order.
TEST_F(LifecycleTest, StopsInReverseOrder) {
    manager->start();
    events.clear();
    manager->stop();
    EXPECT_EQ(events, (std::vector<int>{-3, -2, -1}));
}

// A second stop produces no additional callbacks.
TEST_F(LifecycleTest, RepeatedStopIsHarmless) {
    manager->start();
    manager->stop();
    events.clear();
    manager->stop();
    EXPECT_TRUE(events.empty());
}

// A component's startup error reaches the caller.
TEST_F(LifecycleTest, PropagatesStartupFailure) {
    failing_id = 2;
    EXPECT_THROW(manager->start(), std::runtime_error);
}

// Rollback completes before start returns to the caller and skips the failed component.
TEST_F(LifecycleTest, RollsBackStartedComponentsInReverseOrder) {
    failing_id = 3;
    ASSERT_THROW(manager->start(), std::runtime_error);
    EXPECT_EQ(events, (std::vector<int>{1, 2, 3, -2, -1}));
}

// Explicit shutdown after rollback has no remaining components to stop.
TEST_F(LifecycleTest, StopAfterRollbackIsHarmless) {
    failing_id = 2;
    ASSERT_THROW(manager->start(), std::runtime_error);
    events.clear();
    manager->stop();
    EXPECT_TRUE(events.empty());
}

// A retry starts again with the first registered component.
TEST_F(LifecycleTest, CanRetryAfterStartupFailure) {
    failing_id = 2;
    ASSERT_THROW(manager->start(), std::runtime_error);
    events.clear();
    failing_id = 0;
    manager->start();
    EXPECT_EQ(events, (std::vector<int>{1, 2, 3}));
}

// Destroying a running manager performs shutdown without an explicit stop.
TEST_F(LifecycleTest, DestructorStopsRunningComponents) {
    manager->start();
    events.clear();
    manager.reset();
    EXPECT_EQ(events, (std::vector<int>{-3, -2, -1}));
}

} // namespace
