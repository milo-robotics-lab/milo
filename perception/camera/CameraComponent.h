#include "core_systems/ComponentInterface.h"
#include "perception/camera/CameraCapture.h"
#include "core_systems/Bus.h"
#include <atomic>
#include <cstdint>
#include <string>
#include <thread>

namespace milo {

class CameraComponent : public ComponentInterface {
public:
    explicit CameraComponent(std::string source, std::string frame_id, LoggerComponent& logger);
    ~CameraComponent() override;
    void start(Bus& bus) override;
    void stop() noexcept override;
private:
    void capture_loop();

    CameraCapture camera_;
    std::string frame_id_ = "";
    LoggerComponent& logger_;
    Bus* bus_;
    std::thread capture_thread_;
    std::atomic<bool> running_{false};

    std::uint64_t sequence_ = 0;
};

}