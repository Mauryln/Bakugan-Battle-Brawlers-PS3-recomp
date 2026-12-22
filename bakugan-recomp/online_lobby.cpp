#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <bcrypt.h>
#include "online_lobby.h"
#include <algorithm>
#include <cstring>

namespace lobby {
namespace {
constexpr std::string_view alphabet = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
constexpr size_t SIZE = 92;
bool equal(const Digest &a, const Digest &b) {
    volatile unsigned v = 0;
    for (size_t i = 0; i < a.size(); ++i) v = v | (a[i] ^ b[i]);
    return !v;
}
bool randomize(auto &object) {
    return BCryptGenRandom(nullptr, reinterpret_cast<PUCHAR>(&object), sizeof(object),
                           BCRYPT_USE_SYSTEM_PREFERRED_RNG) == 0;
}
bool valid(const Invitation &i) {
    if (!i.count || i.count > 4 || i.port < 1024 || !i.expires ||
        i.host == Digest{} || i.secret == Digest{}) return false;
    for (int j = 0; j < 4; ++j) {
        if (j >= i.count) {
            if (i.addresses[j] != Address{}) return false;
        } else {
            if (i.desktop) {
                if (i.count != 1 || i.addresses[j] != LOOPBACK || i.port != 49040) return false;
            } else if (!routable_address(i.addresses[j])) return false;
            for (int k = 0; k < j; ++k) if (i.addresses[k] == i.addresses[j]) return false;
        }
    }
    return true;
}
}
bool private_address(Address a) {
    return a[0] == 10 || (a[0] == 192 && a[1] == 168) ||
           (a[0] == 172 && a[1] >= 16 && a[1] <= 31);
}
bool routable_address(Address a) {
    if (a[0] == 0 || a[0] == 127 || a[0] >= 224) return false;
    if (a[0] == 169 && a[1] == 254) return false;
    return true;
}
bool valid_label(std::string_view s) {
    if (s.empty() || s.size() > 24 || s.front() == ' ' || s.back() == ' ') return false;
    return std::all_of(s.begin(), s.end(), [](char c) {
        return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') ||
               (c >= 'A' && c <= 'Z') || c == '-' || c == '_' || c == ' ';
    });
}
std::string Invitation::encode() const {
    if (!valid(*this)) return {};
    uint8_t bytes[SIZE]{1, count, uint8_t(port >> 8), uint8_t(port)};
    for (int i = 0; i < 8; ++i) bytes[4+i] = uint8_t(expires >> (56-8*i));
    for (int i = 0; i < 4; ++i) memcpy(bytes+12+i*4, addresses[i].data(), 4);
    memcpy(bytes+28, host.data(), 32);
    memcpy(bytes+60, secret.data(), 32);
    std::string result = "BKL1-";
    uint32_t acc = 0;
    int bits = 0;
    for (auto byte : bytes) {
        acc = (acc << 8) | byte;
        bits += 8;
        while (bits >= 6) result += alphabet[(acc >> (bits -= 6)) & 63];
    }
    if (bits) result += alphabet[(acc << (6-bits)) & 63];
    SecureZeroMemory(bytes, sizeof(bytes));
    return result;
}
std::optional<Invitation> Invitation::parse(std::string_view text, uint64_t now, bool desktop) {
    if (text.size() != 5+(SIZE*8+5)/6 || !text.starts_with("BKL1-")) return {};
    uint8_t bytes[SIZE]{};
    uint32_t acc = 0;
    int bits = 0, n = 0;
    for (char c : text.substr(5)) {
        auto digit = alphabet.find(c);
        if (digit == alphabet.npos) return {};
        acc = (acc << 6) | uint32_t(digit);
        bits += 6;
        if (bits >= 8) bytes[n++] = uint8_t(acc >> (bits -= 8));
    }
    if (n != SIZE || (acc & ((1u << bits)-1)) || bytes[0] != 1) return {};
    Invitation i;
    i.desktop = desktop;
    i.count = bytes[1];
    i.port = uint16_t((bytes[2] << 8) | bytes[3]);
    for (int j = 0; j < 8; ++j) i.expires = (i.expires << 8) | bytes[4+j];
    for (int j = 0; j < 4; ++j) memcpy(i.addresses[j].data(), bytes+12+j*4, 4);
    memcpy(i.host.data(), bytes+28, 32);
    memcpy(i.secret.data(), bytes+60, 32);
    SecureZeroMemory(bytes, sizeof(bytes));
    if (!valid(i) || i.expires <= now || i.expires-now > TTL) return {};
    return i;
}

bool Host::transition(HostState next) {
    using enum HostState;
    if (next == Cerrando && state_ != Local) {
        pending = {};
        invitation = {};
        seats = {};
        attempts = 0;
    } else if (!((state_ == Local && next == Iniciando) ||
                 (state_ == Iniciando && (next == Esperando || next == Local)) ||
                 (state_ == Esperando && next == Seleccion) ||
                 (state_ == Seleccion && next == Partida) ||
                 (state_ == Partida && next == Seleccion) ||
                 (state_ == Cerrando && next == Local))) return false;
    state_ = next;
    return true;
}
void Host::expire(uint64_t now) {
    if (pending.expires <= now) pending = {};
    for (auto &s : seats) if (!s.active && s.until <= now) s = {};
}
uint8_t Host::available(const Digest &peer) const {
    uint8_t free = 0;
    for (uint8_t p = 1; p <= 3; ++p) {
        const auto &s = seats[p];
        if (s.lease.port && s.lease.peer == peer) return s.active || s.lease.session ? 0 : p;
        if (!s.lease.port && !free) free = p;
    }
    return state_ == HostState::Partida ? 0 : free;
}
std::optional<Invitation> Host::invite(Invitation endpoint, uint64_t now) {
    expire(now);
    if (pending.id || (state_ != HostState::Esperando && state_ != HostState::Seleccion &&
                       state_ != HostState::Partida)) return {};
    if (std::all_of(seats.begin()+1, seats.end(), [](const Seat &s){return s.active;})) return {};
    endpoint.expires = now + TTL;
    if (!randomize(endpoint.secret) || !valid(endpoint)) return {};
    attempts = ATTEMPTS;
    invitation = endpoint;
    return endpoint;
}
std::optional<Request> Host::request(const Digest &secret, const Digest &peer, std::string_view label, uint64_t now) {
    expire(now);
    if (pending.id || !attempts || now >= invitation.expires) return {};
    --attempts;
    if (!equal(secret, invitation.secret) || peer == Digest{} || !valid_label(label) || !available(peer)) return {};
    attempts = 0;
    invitation = {};
    uint64_t nonce{};
    if (!randomize(nonce) || !nonce) return {};
    auto deadline = now + PENDING;
    for (const auto &seat : seats)
        if (seat.lease.peer == peer && !seat.active) deadline = std::min(deadline, seat.until);
    pending = {peer, std::string(label), nonce, deadline};
    return pending;
}
std::optional<Lease> Host::decide(uint64_t id, bool approve, uint64_t now) {
    expire(now);
    if (!id || id != pending.id) return {};
    auto peer = pending.peer;
    pending = {};
    const auto port = available(peer);
    uint64_t session{};
    if (!approve || !port || !randomize(session) || !session || next_generation == UINT32_MAX) return {};
    Lease lease{peer, session, ++next_generation, port};
    seats[port] = {lease, now + PENDING, false};
    return lease;
}
bool Host::activate(const Lease &lease, uint64_t now) {
    expire(now);
    if (!lease.session || !lease.generation || !lease.port || lease.port > 3) return false;
    auto &s = seats[lease.port];
    if (s.active || s.lease != lease) return false;
    s.active = true;
    return true;
}
bool Host::allowed(const Lease &lease) const {
    return lease.port && lease.port <= 3 && seats[lease.port].active && seats[lease.port].lease == lease;
}
bool Host::disconnect(const Lease &lease, uint64_t now) {
    if (!allowed(lease)) return false;
    seats[lease.port] = {Lease{lease.peer, 0, 0, lease.port}, now + RESERVE, false};
    return true;
}
bool Host::kick(const Lease &lease) {
    if (!lease.port || lease.port > 3 || seats[lease.port].lease != lease) return false;
    seats[lease.port] = {};
    return true;
}
void Host::close() {
    if (state_ != HostState::Local) {
        transition(HostState::Cerrando);
        transition(HostState::Local);
    }
}
bool Guest::transition(GuestState next) {
    using enum GuestState;
    if (state_ == Cerrado) return false;
    if (next != Cerrado && !((state_ == Buscando && next == Solicitando) ||
        (state_ == Solicitando && next == Aprobado) || (state_ == Aprobado && next == Streaming) ||
        (state_ == Streaming && next == Reconectando) ||
        (state_ == Reconectando && next == Solicitando))) return false;
    state_ = next;
    return true;
}
} // namespace lobby
