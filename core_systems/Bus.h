#pragma once

#include "Worker.h"
#include "Subscription.h"
#include "Topic.h"

#include <algorithm>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace milo {

class Bus {
    struct ChannelBase {
        virtual ~ChannelBase() = default;
    };

    template<class T>
    struct Channel : ChannelBase {
        std::vector<std::weak_ptr<detail::Worker<T>>> subscribers;
    };

    // Called with mutex_ held.
    template<class T>
    Channel<T>& channel(Topic<T> topic) {
        auto& slot = channels_[topic.name];
        if (!slot) slot = std::make_unique<Channel<T>>();
        auto* typed = dynamic_cast<Channel<T>*>(slot.get());
        if (!typed) throw std::logic_error("conflicting message types for " + std::string(topic.name));
        return *typed;
    }

public:
    template<class T, class Handler>
    Subscription subscribe(Topic<T> topic, Handler&& handler) {
        std::lock_guard<std::mutex> lock(mutex_);
        auto& subscribers = channel(topic).subscribers;
        subscribers.erase(std::remove_if(subscribers.begin(), subscribers.end(),
            [](const auto& weak) { return weak.expired(); }), subscribers.end());
        auto worker = std::make_shared<detail::Worker<T>>(std::forward<Handler>(handler));
        subscribers.push_back(worker);
        worker->start();
        return Subscription(std::move(worker));
    }

    template<class T>
    void publish(Topic<T> topic, T value) {
        auto message = std::make_shared<const T>(std::move(value));
        std::lock_guard<std::mutex> lock(mutex_);
        for (auto& weak : channel(topic).subscribers) {
            if (auto worker = weak.lock()) worker->push(message);
        }
    }

private:
    std::mutex mutex_;
    std::unordered_map<std::string, std::unique_ptr<ChannelBase>> channels_;
};

} // namespace milo
