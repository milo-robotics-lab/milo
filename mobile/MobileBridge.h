#include "core_systems/ComponentInterface.h"
#include "core_systems/Subscription.h"
#include "common/errors/ErrorEvent.h"

namespace milo {

class MobileBridge : public ComponentInterface {
public:
    MobileBridge() = default;
    ~MobileBridge() override {
        stop();
    }

    void start(Bus& bus) override;
    void stop() noexcept override;
private:
    Subscription subscription_;
};

}