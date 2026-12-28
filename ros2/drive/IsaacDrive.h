#pragma once

#include "LoopbackSocket.h"
#include <array>
#include <rclcpp/rclcpp.hpp>
#include <rosgraph_msgs/msg/clock.hpp>

namespace milo {

class IsaacDrive final : public rclcpp::Node {
public:
    explicit IsaacDrive(uint16_t feedbackPort = 49002, uint16_t targetPort = 49001);
    static constexpr std::chrono::milliseconds pollInterval{5};
    uint16_t feedbackPort() const { return socket_.port(); }

    struct Sample {
        int64_t session = 0, sequence = 0;
        double seconds = 0, left = 0, right = 0;
    };
    enum class Status { Waiting, Reset, Ready };
    Status poll(int64_t clockNs, Sample& sample);
    void send(const Sample& sample, uint64_t inputId, const std::array<double, 2>& speeds);
    void stop();

private:
    void receive(std::string_view packet);
    uint16_t targetPort_;
    std::mutex mutex_;
    Sample latest_, origin_, pending_;
    int64_t processed_ = 0;
    std::chrono::steady_clock::time_point sent_;
    rclcpp::Publisher<rosgraph_msgs::msg::Clock>::SharedPtr clock_;
    LoopbackSocket socket_;
};
} // namespace milo
