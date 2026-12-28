#include "Bus.h"
#include "LidarScan.h"
#include "UdpLidarReceiver.h"
#include <cmath>
#include <condition_variable>
#include <gtest/gtest.h>
#include <optional>

namespace milo {
using namespace std::chrono_literals;

class UdpLidarReceiverTest : public ::testing::Test {
protected:
    Bus bus;
    std::mutex mutex;
    std::condition_variable changed;
    std::optional<LidarScan> received;
    Subscription subscription = bus.subscribe(lidar_scan, [this](const LidarScan& scan) {
        std::lock_guard<std::mutex> lock(mutex);
        received = scan;
        changed.notify_all();
    });
    LoopbackSocket sender{0, [](auto) {}};
    UdpLidarReceiver receiver{0};

    void SetUp() override { receiver.start(bus); }
    void send(std::string_view packet) { sender.send(receiver.port(), packet); }
    bool read(std::chrono::milliseconds timeout = 1s) {
        std::unique_lock<std::mutex> lock(mutex);
        return changed.wait_for(lock, timeout, [this] { return received.has_value(); });
    }
};

TEST_F(UdpLidarReceiverTest, FullScanPreservesForwardRayAndMissingReturns) {
    std::string packet = "LS1 11 18 1.8 lidar_link -3.14159265 .01745329252 .10 12 360";
    for (int i = 0; i < 360; ++i) packet += i == 180 ? " 3.005" : " -1";
    send(packet);
    ASSERT_TRUE(read());
    EXPECT_EQ(received->sequence, 18u);
    EXPECT_DOUBLE_EQ(received->simulation_s, 1.8);
    EXPECT_STREQ(received->frame_id, "lidar_link");
    ASSERT_EQ(received->ranges_m.size(), 360u);
    EXPECT_NEAR(received->angle_min_rad + received->angle_increment_rad * 180, 0, 1e-6);
    EXPECT_FLOAT_EQ(received->ranges_m[180], 3.005f);
    EXPECT_TRUE(std::isinf(received->ranges_m[179]));
}

TEST_F(UdpLidarReceiverTest, RejectsInvalidGeometryCountsAndRangesBeforeCommit) {
    send("LS1 11 4 1 lidar_link 0 0 .10 12 1 1");
    send("LS1 11 4 1 lidar_link 0 1 .10 12 2 1");
    send("LS1 11 4 1 lidar_link 0 1 .10 12 1 1 2");
    send("LS1 11 4 1 lidar_link 0 1 .10 12 1 13");
    send("LS1 11 4 1 lidar_link 0 1 .10 12 1 -2");
    send("LS1 11 4 1 lidar_link 0 1 .10 12 9999999");
    EXPECT_FALSE(read(100ms));
    send("LS1 11 1 1 lidar_link 0 1 .10 12 1 1");
    ASSERT_TRUE(read());
    EXPECT_EQ(received->sequence, 1u);
}

TEST_F(UdpLidarReceiverTest, StopReleasesPortAndRestartResetsSequence) {
    send("LS1 11 8 1 lidar_link 0 1 .10 12 1 1");
    ASSERT_TRUE(read());
    receiver.stop();
    receiver.stop();
    {
        std::lock_guard<std::mutex> lock(mutex);
        received.reset();
    }
    receiver.start(bus);
    send("LS1 11 1 0 lidar_link 0 1 .10 12 1 1");
    ASSERT_TRUE(read());
    EXPECT_EQ(received->sequence, 1u);
}
} // namespace milo
