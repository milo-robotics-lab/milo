#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <string_view>

namespace milo {

// Owns one receive worker. The packet view is valid only during the callback.
class LoopbackSocket {
public:
    using Handler = std::function<void(std::string_view)>;
    LoopbackSocket(std::uint16_t port, Handler handler);
    ~LoopbackSocket();
    std::uint16_t port() const;
    void send(std::uint16_t destination, std::string_view packet) const;

private:
    struct Listener;
    std::unique_ptr<Listener> listener_;
};

} // namespace milo
