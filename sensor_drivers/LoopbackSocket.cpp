#include "LoopbackSocket.h"
#include <atomic>
#include <stdexcept>
#include <thread>
#ifdef _WIN32
#include <winsock2.h>
#else
#include <arpa/inet.h>
#include <sys/select.h>
#include <unistd.h>
#endif

namespace milo {

struct LoopbackSocket::Listener {
#ifdef _WIN32
    SOCKET handle = INVALID_SOCKET;
    Listener() {
        WSADATA data{};
        if (WSAStartup(MAKEWORD(2, 2), &data)) throw std::runtime_error("Cannot start Winsock");
    }
#else
    int handle = -1;
#endif
    std::atomic<bool> running{true};
    std::thread worker;
    sockaddr_in address{};

    ~Listener() {
        running = false;
        if (worker.joinable()) worker.join();
#ifdef _WIN32
        if (handle != INVALID_SOCKET) closesocket(handle);
        WSACleanup();
#else
        if (handle >= 0) ::close(handle);
#endif
    }

    void open(std::uint16_t port, Handler handler) {
        handle = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
#ifdef _WIN32
        if (handle == INVALID_SOCKET) throw std::runtime_error("Cannot create UDP socket");
#else
        if (handle < 0 || handle >= FD_SETSIZE) throw std::runtime_error("Cannot use UDP socket");
#endif
        int buffer = 4 * 1024 * 1024;
        setsockopt(handle, SOL_SOCKET, SO_RCVBUF, reinterpret_cast<const char*>(&buffer), sizeof(buffer));
        address.sin_family = AF_INET;
        address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        address.sin_port = htons(port);
        auto* addr = reinterpret_cast<sockaddr*>(&address);
        if (::bind(handle, addr, sizeof(address))) throw std::runtime_error("Cannot bind localhost UDP port");
#ifdef _WIN32
        int length = sizeof(address);
#else
        socklen_t length = sizeof(address);
#endif
        if (getsockname(handle, addr, &length)) throw std::runtime_error("Cannot query UDP port");
        worker = std::thread([this, handler = std::move(handler)] { receive(handler); });
    }

    void receive(const Handler& handler) {
        char packet[65536];
        while (running) {
            fd_set readSet;
            FD_ZERO(&readSet);
            FD_SET(handle, &readSet);
            timeval timeout{0, 50000};
            if (select(static_cast<int>(handle + 1), &readSet, nullptr, nullptr, &timeout) <= 0) continue;
            auto size = recv(handle, packet, sizeof(packet), 0);
            if (size <= 0) continue;
            handler(std::string_view(packet, size));
        }
    }
};

LoopbackSocket::LoopbackSocket(std::uint16_t port, Handler handler)
    : listener_(std::make_unique<Listener>()) {
    listener_->open(port, std::move(handler));
}

LoopbackSocket::~LoopbackSocket() = default;

std::uint16_t LoopbackSocket::port() const { return ntohs(listener_->address.sin_port); }

void LoopbackSocket::send(std::uint16_t destination, std::string_view packet) const {
    auto target = listener_->address;
    target.sin_port = htons(destination);
    // UDP delivery is best effort. A missing heartbeat expires at the actuator.
    sendto(listener_->handle, packet.data(), static_cast<int>(packet.size()), 0,
           reinterpret_cast<sockaddr*>(&target), sizeof(target));
}

} // namespace milo
