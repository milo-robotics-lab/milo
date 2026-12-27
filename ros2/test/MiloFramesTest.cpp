#include <gtest/gtest.h>
#include <rclcpp/rclcpp.hpp>
#include <tf2/LinearMath/Quaternion.hpp>
#include <tf2_ros/buffer.hpp>
#include <tf2_ros/transform_listener.hpp>
#include <tf2_msgs/msg/tf_message.hpp>
#include <cmath>
#include <set>
#include <rclcpp/wait_for_message.hpp>

namespace {
using namespace std::chrono_literals;

// Independent late-joining listener for the default Isaac Sim geometry.
class MiloFramesTest : public ::testing::Test {
protected:
    static void SetUpTestSuite() { rclcpp::init(0, nullptr); }
    static void TearDownTestSuite() { rclcpp::shutdown(); }
    tf2_ros::Buffer buffer{std::make_shared<rclcpp::Clock>(RCL_SYSTEM_TIME)};
    tf2_ros::TransformListener listener{buffer};

    tf2::Quaternion check(const char* frame, double x, double y, double z) {
        const auto pose = buffer.lookupTransform("base_link", frame, tf2::TimePointZero, 4s).transform;
        EXPECT_NEAR(pose.translation.x, x, 1e-6) << frame;
        EXPECT_NEAR(pose.translation.y, y, 1e-6) << frame;
        EXPECT_NEAR(pose.translation.z, z, 1e-6) << frame;
        const auto& q = pose.rotation;
        return {q.x, q.y, q.z, q.w};
    }
};

TEST_F(MiloFramesTest, LateSubscriberReceivesAllSixFramesInOneMessage) {
    auto node = std::make_shared<rclcpp::Node>("milo_frames_test");
    tf2_msgs::msg::TFMessage batch;
    ASSERT_TRUE(rclcpp::wait_for_message(batch, node, "/tf_static", 5s,
                                         rclcpp::QoS(1).transient_local()));
    ASSERT_EQ(batch.transforms.size(), 6u);
    std::set<std::string> children;
    for (const auto& frame : batch.transforms) children.insert(frame.child_frame_id);
    EXPECT_EQ(children, (std::set<std::string>{"chassis_link", "front_bumper_link", "imu_link",
                                              "lidar_link", "camera_link", "camera_optical_frame"}));
}

TEST_F(MiloFramesTest, AxleIsBehindChassisCenterAndFrontFace) {
    EXPECT_NEAR(std::abs(check("chassis_link", .125, 0, .0675).w()), 1, 1e-6);
    EXPECT_NEAR(std::abs(check("front_bumper_link", .325, 0, .0675).w()), 1, 1e-6);
}

TEST_F(MiloFramesTest, ImuAtChassisCenterUsesBodyAxes) {
    EXPECT_NEAR(std::abs(check("imu_link", .125, 0, .0675).w()), 1, 1e-6);
}

TEST_F(MiloFramesTest, LidarForwardBeamIsMeasuredFromSensorOrigin) {
    EXPECT_NEAR(std::abs(check("lidar_link", .125, 0, .2325).w()), 1, 1e-6);
    const auto pose = buffer.lookupTransform("base_link", "lidar_link",
                                            tf2::TimePoint(std::chrono::seconds(300)));
    EXPECT_NEAR(pose.transform.translation.x + 2., 2.125, 1e-6);
}

TEST_F(MiloFramesTest, OpticalDepthFollowsTenDegreeDownwardViewAndRightIsNegativeY) {
    const auto camera = check("camera_link", .331, 0, .175);
    const auto optical = check("camera_optical_frame", .331, 0, .175);
    const auto forward = tf2::quatRotate(camera, {1, 0, 0});
    const auto depth = tf2::quatRotate(optical, {0, 0, 1});
    const auto right = tf2::quatRotate(optical, {1, 0, 0});
    EXPECT_NEAR(depth.distance(forward), 0, 1e-6);
    EXPECT_NEAR(depth.x(), .984807753, 1e-6);
    EXPECT_NEAR(depth.z(), -.173648178, 1e-6);
    EXPECT_NEAR(right.y(), -1., 1e-6);
}
} // namespace
