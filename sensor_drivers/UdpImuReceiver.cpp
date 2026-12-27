#include "UdpImuReceiver.h"
#include "Bus.h"
#include "ImuData.h"
#include "SensorStream.h"
#include <sstream>

namespace milo {

void UdpImuReceiver::start(Bus& bus) {
    if (socket_) throw std::logic_error("IMU already running");
    socket_ = std::make_unique<LoopbackSocket>(port_,
        [&bus, stream = SensorStream{}](std::string_view packet) mutable {
            std::istringstream in{std::string(packet)};
            ImuData data{};
            if (!stream.header(in, "MI1", data)) return;
            auto read = [&](auto& fields) {
                for (auto& value : fields)
                    if (!(in >> value) || !std::isfinite(value)) return false;
                return true;
            };
            if (!read(data.acceleration_mps2) || !read(data.angular_velocity_rad_s) ||
                !read(data.orientation_xyzw)) return;
            double norm2 = 0;
            for (double v : data.orientation_xyzw) norm2 += v * v;
            if (std::abs(norm2 - 1) > .01 || !stream.finish(in, data)) return;
            bus.publish(imu_data, data);
        });
}

} // namespace milo
