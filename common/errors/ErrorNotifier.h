#pragma once

#include "ErrorEvent.h"
#include "core_systems/Bus.h"

namespace milo {

class ErrorNotifier {
public:
    explicit ErrorNotifier(Bus& bus) : bus_(bus) {}
    void notify(const ErrorEvent& event) {
        bus_.publish(ErrorTopic, event);
    }
private:
    Bus& bus_;
};

}