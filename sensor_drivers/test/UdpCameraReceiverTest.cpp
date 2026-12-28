#include "Bus.h"
#include "CameraFrame.h"
#include "UdpCameraReceiver.h"
#include <gtest/gtest.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <future>

namespace {
using namespace std::chrono_literals;

TEST(UdpCameraReceiverTest, PublishesRgbPixelsThroughBusOnLoopback) {
    milo::Bus bus;
    std::promise<milo::CameraFrame> result;
    auto future = result.get_future();
    auto subscription = bus.subscribe(milo::camera_frames, [&](const milo::CameraFrame& frame) {
        result.set_value(frame);
    });
    milo::UdpCameraReceiver receiver(0);
    receiver.start(bus);
    sockaddr_in destination{};
    destination.sin_family = AF_INET;
    destination.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    destination.sin_port = htons(receiver.port());
    int sender = socket(AF_INET, SOCK_DGRAM, 0);
    ASSERT_GE(sender, 0);
    std::vector<unsigned char> data(57614, 0);
    std::copy_n("ML01", 4, data.begin());
    data[10] = 1;
    for (int i = 0; i < 16; ++i) {
        data[13] = i;
        data.back() = i;
        EXPECT_EQ(sendto(sender, data.data(), data.size(), 0,
                         reinterpret_cast<sockaddr*>(&destination), sizeof(destination)), 57614);
        std::this_thread::sleep_for(2ms);
    }
    close(sender);
    ASSERT_EQ(future.wait_for(2s), std::future_status::ready);
    auto frame = future.get();
    EXPECT_EQ(frame.sequence, 256u);
    EXPECT_EQ(frame.frame_id, "milo/front");
    EXPECT_EQ(frame.row_stride_bytes, 1920u);
    EXPECT_EQ(frame.rgb8->back(), 15);
}

TEST(UdpCameraReceiverTest, StopsWithoutTrafficAndReleasesPort) {
    milo::Bus bus;
    milo::UdpCameraReceiver receiver(0);
    receiver.start(bus);
    milo::UdpCameraReceiver other(receiver.port());
    EXPECT_THROW(other.start(bus), std::runtime_error);
    receiver.stop();
    receiver.stop();
    EXPECT_NO_THROW(other.start(bus));
}
} // namespace
