#include "UdpLidarReceiver.h"
#include "Bus.h"
#include "LidarScan.h"
#include "SensorStream.h"
#include <limits>
#include <sstream>

namespace milo {

void UdpLidarReceiver::start(Bus& bus) {
    if (socket_) throw std::logic_error("LiDAR already running");
    socket_ = std::make_unique<LoopbackSocket>(port_,
        [&bus, stream = SensorStream{}](std::string_view packet) mutable {
            std::istringstream in{std::string(packet)};
            LidarScan scan{};
            int count;
            if (!stream.header(in, "LS1", scan) ||
                !(in >> scan.angle_min_rad >> scan.angle_increment_rad >>
                  scan.range_min_m >> scan.range_max_m >> count)) return;
            if (count <= 0 || count > 4096 || !std::isfinite(scan.angle_min_rad) ||
                !(scan.angle_increment_rad > 0 && scan.angle_increment_rad * count <= 6.28319) ||
                !(scan.range_min_m >= 0 && scan.range_max_m > scan.range_min_m &&
                  std::isfinite(scan.range_max_m))) return;
            scan.ranges_m.reserve(count);
            for (int i = 0; i < count; ++i) {
                double distance;
                if (!(in >> distance)) return;
                if (distance == -1) scan.ranges_m.push_back(std::numeric_limits<float>::infinity());
                else if (distance >= scan.range_min_m && distance <= scan.range_max_m &&
                         distance <= std::numeric_limits<float>::max()) scan.ranges_m.push_back(distance);
                else return;
            }
            if (stream.finish(in, scan)) bus.publish(lidar_scan, std::move(scan));
        });
}

} // namespace milo
