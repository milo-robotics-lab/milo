
#include "mobile/MobileBridge.h"
#include "core_systems/Bus.h"

#include <iostream>
#include <exception>

namespace milo {

void MobileBridge::start(Bus& bus) {
    subscription_ = bus.subscribe(
        ErrorTopic,
        [](const ErrorEvent& event) {
            std::cout
                << "[MobileBridge] "
                << event.source
                << ": "
                << event.message
                << std::endl;
        }
    );
}

void MobileBridge::stop() noexcept {
    try {
        subscription_.close();
    } catch (const std::exception& e) {
        std::cerr << "MobileBridge stop failed: "
                  << e.what() << '\n';
    } catch (...) {
        std::cerr << "MobileBridge stop failed\n";
    }
}

}
