#pragma once
#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace lobby {
using Digest = std::array<uint8_t, 32>;
using Address = std::array<uint8_t, 4>;
constexpr uint64_t TTL = 300, PENDING = 60, RESERVE = 30;
constexpr unsigned ATTEMPTS = 5;
enum class HostState { Local, Iniciando, Esperando, Seleccion, Partida, Cerrando };
enum class GuestState { Buscando, Solicitando, Aprobado, Streaming, Reconectando, Cerrado };
inline constexpr Address LOOPBACK{127, 0, 0, 1};
struct Invitation {
    bool desktop = false;
    std::array<Address, 4> addresses{};
    uint8_t count = 0;
    uint16_t port = 0;
    uint64_t expires = 0;
    Digest host{}, secret{};
    std::string encode() const;
    static std::optional<Invitation> parse(std::string_view text, uint64_t now, bool desktop = false);
};
struct Request {
    Digest peer{};
    std::string label;
    uint64_t id = 0, expires = 0;
};
struct Lease {
    Digest peer{};
    uint64_t session = 0;
    uint32_t generation = 0;
    uint8_t port = 0;
    bool operator==(const Lease&) const = default;
};
class Host {
    struct Seat {
        Lease lease;
        uint64_t until = 0;
        bool active = false;
    };
    HostState state_ = HostState::Local;
    Invitation invitation{};
    unsigned attempts = 0;
    Request pending{};
    std::array<Seat, 4> seats{};
    uint32_t next_generation = 0;
    void expire(uint64_t now);
    uint8_t available(const Digest &peer) const;
public:
    HostState state() const { return state_; }
    bool transition(HostState next);
    std::optional<Invitation> invite(Invitation endpoint, uint64_t now);
    std::optional<Request> request(const Digest &secret, const Digest &peer, std::string_view label, uint64_t now);
    std::optional<Lease> decide(uint64_t request_id, bool approve, uint64_t now);
    bool activate(const Lease &lease, uint64_t now);
    bool allowed(const Lease &lease) const;
    bool disconnect(const Lease &lease, uint64_t now);
    bool kick(const Lease &lease);
    void close();
};
class Guest {
    GuestState state_ = GuestState::Buscando;
public:
    GuestState state() const { return state_; }
    bool transition(GuestState next);
};
bool private_address(Address a);
bool routable_address(Address a);
bool valid_label(std::string_view s);
} // namespace lobby
