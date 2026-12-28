#include "Bus.h"
#include "ImuData.h"
#include "UdpImuReceiver.h"
#include <condition_variable>
#include <gtest/gtest.h>
#include <optional>

namespace milo {
using namespace std::chrono_literals;

class UdpImuReceiverTest : public ::testing::Test {
protected:
    Bus bus;
    std::mutex mutex;
    std::condition_variable changed;
    std::optional<ImuData> received;
    Subscription subscription = bus.subscribe(imu_data, [this](const ImuData& sample) {
        std::lock_guard<std::mutex> lock(mutex);
        received = sample;
        changed.notify_all();
    });
    LoopbackSocket sender{0, [](auto) {}};
    UdpImuReceiver receiver{0};

    void SetUp() override { receiver.start(bus); }
    void send(std::string_view packet) { sender.send(receiver.port(), packet); }
    bool read(std::chrono::milliseconds timeout = 1s) {
        std::unique_lock<std::mutex> lock(mutex);
        return changed.wait_for(lock, timeout, [this] { return received.has_value(); });
    }
};

TEST_F(UdpImuReceiverTest, PreservesAxesTimeAndQuaternionOrder) {
    send("MI1 123 8 3.5 imu_link 1 -2 9.81 .2 -.3 .4 0 0 .6 .8");
    ASSERT_TRUE(read());
    EXPECT_STREQ(received->frame_id, "imu_link");
    EXPECT_EQ(received->session, 123u);
    EXPECT_EQ(received->sequence, 8u);
    EXPECT_DOUBLE_EQ(received->simulation_s, 3.5);
    EXPECT_EQ(received->acceleration_mps2, (std::array<double, 3>{1, -2, 9.81}));
    EXPECT_EQ(received->angular_velocity_rad_s, (std::array<double, 3>{.2, -.3, .4}));
    EXPECT_EQ(received->orientation_xyzw, (std::array<double, 4>{0, 0, .6, .8}));
}

TEST_F(UdpImuReceiverTest, InvalidPacketsCannotAdvanceTheSequence) {
    send("MI1 4 9 1 imu_link 0 0 0 0 0 0 0 0 0 0");
    send("MI1 4 9 1 imu_link nan 0 0 0 0 0 0 0 0 1");
    send("MI1 4 9 1 other 0 0 0 0 0 0 0 0 0 1");
    send("MI1 4 9 1 imu_link 0 0 0 0 0 0 0 0 0 1 trailing");
    EXPECT_FALSE(read(100ms));
    send("MI1 4 1 1 imu_link 0 0 9.81 0 0 0 0 0 0 1");
    ASSERT_TRUE(read());
    EXPECT_EQ(received->sequence, 1u);
}

TEST_F(UdpImuReceiverTest, RejectsReplayAndAcceptsNewSessionAfterTimeReset) {
    send("MI1 9 4 5 imu_link 0 0 0 0 0 0 0 0 0 1");
    ASSERT_TRUE(read());
    {
        std::lock_guard<std::mutex> lock(mutex);
        received.reset();
    }
    send("MI1 9 4 5 imu_link 0 0 0 0 0 0 0 0 0 1");
    send("MI1 9 5 4 imu_link 0 0 0 0 0 0 0 0 0 1");
    send("MI1 8 8 6 imu_link 0 0 0 0 0 0 0 0 0 1");
    EXPECT_FALSE(read(100ms));
    send("MI1 10 1 0 imu_link 0 0 0 0 0 0 0 0 0 1");
    ASSERT_TRUE(read());
    EXPECT_EQ(received->session, 10u);
}
} // namespace milo
