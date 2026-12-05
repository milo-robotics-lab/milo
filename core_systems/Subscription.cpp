#include "Subscription.h"

#include "Worker.h"
#include <utility>

namespace milo {

Subscription::Subscription(std::shared_ptr<detail::WorkerInterface> worker) noexcept
    : worker_(std::move(worker)) {}

Subscription& Subscription::operator=(Subscription&& other) noexcept {
    if (this != &other) {
        close();
        worker_ = std::move(other.worker_);
    }
    return *this;
}

Subscription::~Subscription() { close(); }

void Subscription::close() {
    if (worker_) {
        worker_->close();
        worker_.reset();
    }
}

} // namespace milo
