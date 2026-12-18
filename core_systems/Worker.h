#pragma once

#include <condition_variable>
#include <functional>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <thread>
#include <utility>

namespace milo::detail {

class WorkerInterface {
public:
    virtual ~WorkerInterface() = default;
    // Lifecycle calls are serialized by the owner. start() launches processing.
    virtual void start() = 0;
    virtual void close() = 0;
};

// Each worker processes one message at a time and keeps only the latest pending message.
template<class T>
class Worker final : public WorkerInterface {
public:
    using Message = std::shared_ptr<const T>;
    explicit Worker(std::function<void(const T&)> handler)
        : handler_(std::move(handler)) {}

    ~Worker() override { close(); }

    void start() override {
        if (closed_ || thread_.joinable()) throw std::logic_error("worker can only start once");
        thread_ = std::thread([this] { run(); });
    }

    void push(const Message& value) {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (closed_) return;
            pending_ = value;
        }
        ready_.notify_one();
    }

    void close() override {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            closed_ = true;
            pending_.reset();
        }
        ready_.notify_one();
        if (thread_.joinable()) thread_.join();
    }

private:
    void run() {
        for (;;) {
            Message next;
            {
                std::unique_lock<std::mutex> lock(mutex_);
                ready_.wait(lock, [this] { return closed_ || pending_; });
                if (closed_) return;
                next = std::move(pending_);
            }
            handler_(*next);
        }
    }

    std::function<void(const T&)> handler_;
    std::mutex mutex_;
    std::condition_variable ready_;
    Message pending_;
    bool closed_ = false;
    std::thread thread_;
};

} // namespace milo::detail
