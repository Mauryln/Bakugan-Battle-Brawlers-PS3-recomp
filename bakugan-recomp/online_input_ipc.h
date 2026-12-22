#pragma once
#include "ps3emu/host_input.h"
#include "input_profile.h"
#include <mutex>
#include <array>
#include <atomic>
#include <cstdint>
#include <span>
#include <thread>

namespace online {
constexpr unsigned TIMEOUT_MS = 300;
enum class Family : uint8_t { PlayStation, Xbox, Nintendo, Generic };
enum Capability : uint8_t { Sensors = 1, Vibration = 2 };
enum class Kind : uint8_t { Challenge = 1, Proof, Ready, ControllerAttached,
                            ControllerState, ControllerDetached, Rumble, InputSettings, ActionState, MotionSample };

struct Route {
    uint64_t session;
    uint32_t generation;
    uint8_t slot, port;
};
struct Ticket {
    Route route{};
    uint32_t host_pid{};
    std::array<uint8_t, 32> key{};
    ~Ticket();
};
struct Snapshot {
    ps3_host_pad_report report{0, 128, 128, 128, 128, 0, 0, {512, 399, 512, 512}, 1};
    Family family = Family::Generic;
    uint8_t capabilities = 0;
    bool attached = false;
};
struct InputFrame : Snapshot {
    enum class Mode { New, Legacy, Profile };
    Mode mode = Mode::New;
    Route route{};
    player::InputProfile profile;
    bool motion_pending = false, ready = false;
};
struct Motors {
    uint16_t low{}, high{};
    bool operator==(const Motors&) const = default;
};

// One writer. Readers never wait for the transport or for another reader.
class PublishedPad {
#ifdef BAKUGAN_NO_ONLINE_IPC
    mutable std::mutex guard;
    Snapshot state{};
public:
    void publish(const Snapshot& value) {
        std::scoped_lock lock(guard);
        state = value;
    }
    Snapshot read() const {
        std::scoped_lock lock(guard);
        return state;
    }
#else
    std::atomic<uint64_t> version{}, controls{}, sensors{}, flags{};
public:
    void publish(const Snapshot& value);
    Snapshot read() const;
#endif
};

namespace wire {
constexpr size_t HEADER = 32, MAX_PAYLOAD = 112;
using Frame = std::array<uint8_t, HEADER + MAX_PAYLOAD>;
size_t encode(Frame& frame, const Route& route, Kind kind, uint64_t sequence,
              std::span<const uint8_t> payload);
bool receive_input(std::span<const uint8_t> bytes, const Route& expected,
                   uint64_t& last, InputFrame& state);
std::array<uint8_t, 22> pack(const player::InputSettings& settings);
std::array<uint8_t, 112> pack(const player::ActionState& actions);
std::array<uint8_t, 29> pack(const player::MotionSample& motion);
}

class Server {
    std::atomic<uint32_t> motors{};
    std::atomic<bool> live{};
    // Only the pipe thread and the SDL worker use this mutex, never a guest callback.
    mutable std::mutex guard;
    InputFrame pad;
    uint32_t pressed = 0;
    std::jthread io;
    void serve(std::stop_token stop, void* pipe, const Ticket& ticket, uint32_t peer_pid,
               bool require_profile);
public:
#ifdef BAKUGAN_NO_ONLINE_IPC
    ~Server() = default;
    bool start(uint8_t, uint8_t, uint32_t, uint32_t, Ticket&, bool = false, uint64_t = 0) { return false; }
    void stop() {}
    bool connected() const { return false; }
    InputFrame snapshot() const { return {}; }
    InputFrame sample() { return {}; }
    void rumble(uint16_t, uint16_t) {}
#else
    ~Server();
    bool start(uint8_t slot, uint8_t port, uint32_t generation, uint32_t peer_pid, Ticket& ticket,
               bool require_profile = false, uint64_t session = 0);
    void stop();
    bool connected() const { return live.load(); }
    InputFrame snapshot() const;
    InputFrame sample();
    void rumble(uint16_t low, uint16_t high);
#endif
};

// Reservations are configured by the host before installing the guest callbacks.
struct Room {
    std::array<Server, 4> servers;
    std::atomic<unsigned> reserved{0}; // LAN may release a seat while polling is active.
    bool open(uint8_t slot, uint8_t port, uint32_t generation, uint32_t pid, Ticket &out,
              bool require_profile = false) {
        if (port == 0 || port >= servers.size() || owns(port) ||
            !servers[port].start(slot, port, generation, pid, out, require_profile)) return false;
        reserved |= 1u << port;
        return true;
    }
    bool owns(unsigned p) const { return p > 0 && p < servers.size() && (reserved & (1u << p)); }
    bool actuator_sink(unsigned p, uint16_t low, uint16_t high) {
        if (!owns(p)) return false;
        servers[p].rumble(low, high);
        return true;
    }
    void stop() {
        for (auto &server : servers) server.stop();
        reserved = 0;
    }
};

class Client {
    void* pipe = nullptr;
    Route route{};
    uint64_t sent{}, received{}, last_feedback{};
    bool send(Kind kind, std::span<const uint8_t> data);
public:
    Client() = default;
    Client(const Client&) = delete;
    Client& operator=(const Client&) = delete;
    ~Client();
    bool connect(const Ticket& ticket);
    bool attach(Family family, uint8_t capabilities);
    bool update(const ps3_host_pad_report& report);
    bool configure(const player::InputSettings& settings);
    bool update(const player::ActionState& actions, const player::MotionSample& motion);
    // Already serialized InputProfile from the authenticated GameStream connection.
    bool forward_profile(std::span<const uint8_t> bytes, bool first);
    bool detach();
    // False means the transport is gone. Always stop the physical motors then.
    bool feedback(Motors& motors);
};

// The lab child receives its ticket once via an inherited anonymous pipe.
enum class Source { Keyboard, Probe, SwitchPro, SwitchCheck };
#ifdef BAKUGAN_NO_ONLINE_IPC
inline bool start_simulator(Room&, Family, Source = Source::Keyboard) { return false; }
#else
bool start_simulator(Room& room, Family family, Source source = Source::Keyboard);
#endif
bool read_ticket(uintptr_t handle, Ticket& ticket);
bool write_ticket(uintptr_t handle, const Ticket& ticket);
int run_simulator(uintptr_t handle, Family family, bool probe);
} // namespace online
