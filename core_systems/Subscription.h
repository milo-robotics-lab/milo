#pragma once

#include <memory>

namespace milo {

namespace detail {
class WorkerInterface;
}

// Owned and closed by the component's lifecycle thread, outside callbacks.
class Subscription {
public:
    Subscription() = default;
    Subscription(Subscription&&) noexcept = default;
    Subscription& operator=(Subscription&& other) noexcept;
    ~Subscription();

    void close();
private:
    friend class Bus;
    explicit Subscription(std::shared_ptr<detail::WorkerInterface> worker) noexcept;
    std::shared_ptr<detail::WorkerInterface> worker_;
};

} // namespace milo
