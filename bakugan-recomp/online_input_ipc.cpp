#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <bcrypt.h>
#include <sddl.h>
#include "online_input_ipc.h"
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace online {
namespace {
using Bytes = std::span<const uint8_t>;
template<class T>
void put(uint8_t* p, T value) {
    for (size_t i = 0; i < sizeof(T); ++i)
        p[i] = uint8_t(value >> (8 * i));
}
template<class T>
T get(const uint8_t* p) {
    uint64_t value = 0;
    for (size_t i = 0; i < sizeof(T); ++i)
        value |= uint64_t(p[i]) << (8 * i);
    return T(value);
}
bool valid(const Route& r) {
    return r.session && r.generation && r.slot > 0 && r.slot < 4 && r.port > 0 && r.port < 4;
}
constexpr size_t length(Kind kind) {
    switch (kind) {
    case Kind::Challenge: case Kind::Proof: case Kind::Ready: return 32;
    case Kind::ControllerAttached: return 2;
    case Kind::ControllerState: return 24;
    case Kind::ControllerDetached: return 0;
    case Kind::Rumble: return 4;
    case Kind::InputSettings: return 22;
    case Kind::ActionState: return 112;
    case Kind::MotionSample: return 29;
    default: return SIZE_MAX;
    }
}
bool matches(Bytes bytes, const Route& r, Kind kind, uint64_t seq) {
    if (!valid(r) || !seq || length(kind) > wire::MAX_PAYLOAD ||
        bytes.size() != wire::HEADER + length(kind)) return false;
    const auto p = bytes.data();
    return !memcmp(p, "BKIP", 4) && p[4] == 1 && p[5] == uint8_t(kind) &&
           p[6] == r.slot && p[7] == r.port && get<uint64_t>(p + 8) == r.session &&
           get<uint32_t>(p + 16) == r.generation && get<uint64_t>(p + 20) == seq &&
           get<uint32_t>(p + 28) == length(kind);
}
void pack_controls(uint8_t* p, const ps3_host_pad_report& report) {
    put(p, report.buttons);
    p[2] = report.lx; p[3] = report.ly;
    p[4] = report.rx; p[5] = report.ry;
    p[6] = report.l2; p[7] = report.r2;
}
void unpack_controls(const uint8_t* p, ps3_host_pad_report& report) {
    report.buttons = get<uint16_t>(p);
    report.lx = p[2]; report.ly = p[3];
    report.rx = p[4]; report.ry = p[5];
    report.l2 = p[6]; report.r2 = p[7];
}
} // namespace

size_t wire::encode(Frame& frame, const Route& route, Kind kind, uint64_t sequence, Bytes payload) {
    if (!valid(route) || !sequence || payload.size() > MAX_PAYLOAD || payload.size() != length(kind))
        return 0;
    auto p = frame.data();
    memcpy(p, "BKIP", 4);
    p[4] = 1; p[5] = uint8_t(kind); p[6] = route.slot; p[7] = route.port;
    put(p + 8, route.session);
    put(p + 16, route.generation);
    put(p + 20, sequence);
    put(p + 28, uint32_t(payload.size()));
    if (!payload.empty()) memcpy(p + HEADER, payload.data(), payload.size());
    return HEADER + payload.size();
}

static void put_float(uint8_t* p, float value) {
    put(p, std::bit_cast<uint32_t>(value));
}
static bool read_float(const uint8_t* p, float& out, float lo, float hi) {
    out = std::bit_cast<float>(get<uint32_t>(p));
    return std::isfinite(out) && out >= lo && out <= hi;
}

std::array<uint8_t, 22> wire::pack(const player::InputSettings& s) {
    std::array<uint8_t, 22> data{player::InputSettings::VERSION, player::KEYMAP_VERSION,
        uint8_t(s.motion), uint8_t(s.profile), uint8_t(s.invert_x | s.invert_y << 1 | s.toggle_r2 << 2),
        uint8_t(s.prompts ? int(*s.prompts) + 1 : 0)};
    put_float(data.data() + 6, s.sensitivity);
    put_float(data.data() + 10, s.gyro_deadzone);
    put_float(data.data() + 14, s.curve);
    put_float(data.data() + 18, s.smoothing);
    return data;
}
std::array<uint8_t, 112> wire::pack(const player::ActionState& a) {
    static_assert(player::ACTION_COUNT == 25);
    std::array<uint8_t, 112> data{};
    put(data.data(), a.digital());
    for (int i = 0; i < player::ACTION_COUNT; ++i) put_float(data.data() + 4 + 4*i, a.values[i]);
    put_float(data.data() + 104, a.shake_x);
    put_float(data.data() + 108, a.shake_y);
    return data;
}
std::array<uint8_t, 29> wire::pack(const player::MotionSample& m) {
    std::array<uint8_t, 29> data{};
    put(data.data(), m.elapsed_ms);
    data[4] = m.valid;
    for (int i = 0; i < 3; ++i) {
        put_float(data.data() + 5 + i*4, m.accel[i]);
        put_float(data.data() + 17 + i*4, m.gyro[i]);
    }
    return data;
}

bool wire::receive_input(Bytes bytes, const Route& route, uint64_t& last, InputFrame& state) {
    if (bytes.size() < HEADER) return false;
    const Kind kind = Kind(bytes[5]);
    if (!matches(bytes, route, kind, last + 1)) return false;
    const auto p = bytes.data() + HEADER;
    switch (kind) {
    case Kind::ControllerAttached:
        if (state.attached || p[0] > uint8_t(Family::Generic) || (p[1] & ~3)) return false;
        state = {};
        state.route = route;
        state.family = Family(p[0]);
        state.capabilities = p[1];
        state.attached = true;
        break;
    case Kind::InputSettings: {
        if (!state.attached || state.mode != InputFrame::Mode::New ||
            p[0] != player::InputSettings::VERSION || p[1] != player::KEYMAP_VERSION ||
            p[2] > 2 || p[3] > 3 || (p[4] & ~7) || p[5] > 4) return false;
        player::InputSettings s;
        s.motion = player::MotionMode(p[2]);
        s.profile = player::SixaxisProfile(p[3]);
        s.invert_x = p[4] & 1;
        s.invert_y = p[4] & 2;
        s.toggle_r2 = p[4] & 4;
        if (p[5]) s.prompts = player::ButtonPromptStyle(p[5] - 1);
        if (!read_float(p+6, s.sensitivity, .1f, 5.f) || !read_float(p+10, s.gyro_deadzone, 0, .5f) ||
            !read_float(p+14, s.curve, 0, 1) || !read_float(p+18, s.smoothing, 0, 1)) return false;
        state.profile.settings = s;
        state.mode = InputFrame::Mode::Profile;
        break;
    }
    case Kind::MotionSample: {
        if (state.mode != InputFrame::Mode::Profile || state.motion_pending || p[4] > 1 ||
            (p[4] && !(state.capabilities & Sensors))) return false;
        player::MotionSample m;
        m.elapsed_ms = get<uint32_t>(p);
        if (state.ready && m.elapsed_ms <= state.profile.motion.elapsed_ms) return false;
        m.valid = p[4] != 0;
        for (int i = 0; i < 3; ++i) {
            if (!read_float(p+5+4*i, m.accel[i], -200, 200) ||
                !read_float(p+17+4*i, m.gyro[i], -100, 100)) return false;
        }
        state.profile.motion = m;
        state.motion_pending = true;
        break;
    }
    case Kind::ActionState: {
        if (!state.motion_pending) return false;
        player::ActionState a;
        for (int i = 0; i < player::ACTION_COUNT; ++i)
            if (!read_float(p+4+4*i, a.values[i], 0, 1)) return false;
        if (get<uint32_t>(p) != a.digital() || !read_float(p+104, a.shake_x, -1, 1) ||
            !read_float(p+108, a.shake_y, -1, 1)) return false;
        state.profile.actions = a;
        state.motion_pending = false;
        state.ready = true;
        break;
    }
    case Kind::ControllerState: {
        if (!state.attached || state.mode == InputFrame::Mode::Profile) return false;
        auto report = Snapshot{}.report;
        unpack_controls(p, report);
        for (unsigned i = 0; i < 4; ++i) {
            const float axis = std::bit_cast<float>(get<uint32_t>(p + 8 + i * 4));
            if (!std::isfinite(axis) || axis < 0 || axis > 1023) return false;
            if (state.capabilities & Sensors) report.sensors[i] = uint16_t(std::lround(axis));
        }
        state.report = report;
        state.mode = InputFrame::Mode::Legacy;
        state.ready = true;
        break;
    }
    case Kind::ControllerDetached:
        if (!state.attached) return false;
        state = {};
        break;
    default:
        return false;
    }
    ++last;
    return true;
}

static_assert(std::atomic<uint64_t>::is_always_lock_free);
void PublishedPad::publish(const Snapshot& s) {
    uint8_t data[8], motion[8];
    pack_controls(data, s.report);
    for (int i = 0; i < 4; ++i) put(motion + 2 * i, s.report.sensors[i]);
    ++version;
    controls = get<uint64_t>(data);
    sensors = get<uint64_t>(motion);
    flags = uint64_t(s.attached) | (uint64_t(s.family) << 8) |
            (uint64_t(s.capabilities) << 16) | (uint64_t(s.report.sensors_valid) << 24);
    ++version;
}

Snapshot PublishedPad::read() const {
    for (int attempt = 0; attempt < 3; ++attempt) {
        const auto before = version.load();
        if (before & 1) continue;
        uint8_t data[8], motion[8];
        put(data, controls.load());
        put(motion, sensors.load());
        const auto meta = flags.load();
        if (before != version.load()) continue;
        Snapshot s;
        if (!(meta & 1)) return s;
        unpack_controls(data, s.report);
        for (int i = 0; i < 4; ++i) s.report.sensors[i] = get<uint16_t>(motion + i * 2);
        s.attached = true;
        s.family = Family(uint8_t(meta >> 8));
        s.capabilities = uint8_t(meta >> 16);
        s.report.sensors_valid = uint8_t(meta >> 24);
        return s;
    }
    // A preempted writer must never cause a transient HLE backend fallback.
    Snapshot neutral;
    neutral.attached = (flags.load() & 1) != 0;
    return neutral;
}

namespace {
struct Handle {
    HANDLE h = nullptr;
    ~Handle() { if (h && h != INVALID_HANDLE_VALUE) CloseHandle(h); }
    Handle(const Handle&) = delete;
    Handle& operator=(const Handle&) = delete;
    explicit Handle(HANDLE value = nullptr) : h(value) {}
};
std::wstring pipe_name(const Route& route) {
    return LR"(\\.\pipe\BakuganInput-)" + std::to_wstring(route.session);
}
HANDLE private_pipe(const Route& route) {
    Handle token;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token.h)) return INVALID_HANDLE_VALUE;
    DWORD size = 0;
    GetTokenInformation(token.h, TokenUser, nullptr, 0, &size);
    std::vector<uint8_t> data(size);
    if (!GetTokenInformation(token.h, TokenUser, data.data(), size, &size)) return INVALID_HANDLE_VALUE;
    LPWSTR sid = nullptr;
    if (!ConvertSidToStringSidW(reinterpret_cast<TOKEN_USER*>(data.data())->User.Sid, &sid))
        return INVALID_HANDLE_VALUE;
    std::wstring acl = L"D:P(A;;GA;;;" + std::wstring(sid) + L")";
    LocalFree(sid);
    PSECURITY_DESCRIPTOR descriptor = nullptr;
    if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(acl.c_str(), SDDL_REVISION_1,
                                                              &descriptor, nullptr))
        return INVALID_HANDLE_VALUE;
    SECURITY_ATTRIBUTES sa{sizeof(sa), descriptor, FALSE};
    HANDLE h = CreateNamedPipeW(pipe_name(route).c_str(), PIPE_ACCESS_DUPLEX | FILE_FLAG_FIRST_PIPE_INSTANCE,
        PIPE_TYPE_MESSAGE | PIPE_READMODE_MESSAGE | PIPE_NOWAIT | PIPE_REJECT_REMOTE_CLIENTS,
        1, 4096, 4096, 0, &sa);
    LocalFree(descriptor);
    return h;
}

using Digest = std::array<uint8_t, 32>;
bool random_bytes(std::span<uint8_t> data) {
    return BCryptGenRandom(nullptr, data.data(), ULONG(data.size()), BCRYPT_USE_SYSTEM_PREFERRED_RNG) == 0;
}
bool mac(const Ticket& ticket, wire::Frame challenge, Kind role, Digest& result) {
    // Bind both proofs to the whole challenge (including session and port).
    challenge[5] = uint8_t(role);
    return BCryptHash(BCRYPT_HMAC_SHA256_ALG_HANDLE, const_cast<PUCHAR>(ticket.key.data()), 32,
                      challenge.data(), ULONG(wire::HEADER + length(Kind::Challenge)), result.data(), 32) == 0;
}
bool verify(Bytes proof, const Digest& expected) {
    if (proof.size() != expected.size()) return false;
    volatile unsigned diff = 0;
    for (size_t i = 0; i < proof.size(); ++i) diff = diff | (proof[i] ^ expected[i]);
    return diff == 0;
}
bool write_frame(HANDLE h, const Route& route, Kind kind, uint64_t sequence, Bytes data) {
    wire::Frame frame;
    DWORD wrote = 0;
    const size_t n = wire::encode(frame, route, kind, sequence, data);
    return n && WriteFile(h, frame.data(), DWORD(n), &wrote, nullptr) && wrote == n;
}
// One read per message. ERROR_MORE_DATA is a protocol violation.
int read_frame(HANDLE h, wire::Frame& frame) {
    DWORD got = 0;
    if (ReadFile(h, frame.data(), DWORD(frame.size()), &got, nullptr)) return got ? int(got) : -1;
    return GetLastError() == ERROR_NO_DATA ? 0 : -1;
}
bool handshake_read(HANDLE h, wire::Frame& frame, const Route& route, Kind kind, uint64_t seq,
                    std::stop_token stop = {}) {
    const auto until = GetTickCount64() + 2000;
    do {
        int n = read_frame(h, frame);
        if (n) return n > 0 && matches(Bytes(frame.data(), size_t(n)), route, kind, seq);
        Sleep(1);
    } while (!stop.stop_requested() && GetTickCount64() < until);
    return false;
}
} // namespace

Ticket::~Ticket() { SecureZeroMemory(key.data(), key.size()); }
Server::~Server() { stop(); }
bool Server::start(uint8_t slot, uint8_t port, uint32_t generation, uint32_t peer_pid, Ticket& out,
                   bool require_profile, uint64_t session) {
    if (io.joinable() || !peer_pid) return false;
    uint8_t id[8];
    if (!random_bytes(id) || !random_bytes(out.key)) return false;
    out.route = {session ? session : get<uint64_t>(id), generation, slot, port};
    out.host_pid = GetCurrentProcessId();
    if (!valid(out.route)) return false;
    HANDLE pipe = private_pipe(out.route);
    if (pipe == INVALID_HANDLE_VALUE) return false;
    io = std::jthread([this, pipe, ticket = out, peer_pid, require_profile](std::stop_token stop) {
        Handle owner(pipe);
        serve(stop, pipe, ticket, peer_pid, require_profile);
    });
    return true;
}

void Server::serve(std::stop_token stop, void* pipe, const Ticket& t, uint32_t peer_pid,
                   bool require_profile) {
    auto until = GetTickCount64() + (require_profile ? 90000 : 5000);
    for (;;) {
        if (stop.stop_requested() || GetTickCount64() >= until) return;
        // In NOWAIT mode a successful first call just starts listening.
        if (ConnectNamedPipe(pipe, nullptr)) continue;
        if (GetLastError() == ERROR_PIPE_CONNECTED) break;
        if (GetLastError() != ERROR_PIPE_LISTENING) return;
        Sleep(1);
    }
    ULONG pid = 0;
    if (!GetNamedPipeClientProcessId(pipe, &pid) || pid != peer_pid) return;
    Digest nonce, proof;
    wire::Frame challenge{}, reply{};
    if (!random_bytes(nonce) || !wire::encode(challenge, t.route, Kind::Challenge, 1, nonce) ||
        !write_frame(pipe, t.route, Kind::Challenge, 1, nonce) ||
        !handshake_read(pipe, reply, t.route, Kind::Proof, 1, stop) ||
        !mac(t, challenge, Kind::Proof, proof) || !verify(Bytes(reply).subspan(wire::HEADER, 32), proof) ||
        !mac(t, challenge, Kind::Ready, proof) || !write_frame(pipe, t.route, Kind::Ready, 2, proof)) return;

    uint64_t rx = 1, tx = 2, renewed = 0;
    uint32_t sent = 0;
    uint32_t previous = 0;
    InputFrame current;
    until = GetTickCount64() + TIMEOUT_MS;
    auto feedback = [&](uint32_t levels) {
        uint8_t payload[4];
        put(payload, levels);
        return write_frame(pipe, t.route, Kind::Rumble, ++tx, payload);
    };
    auto window = GetTickCount64();
    unsigned packets = 0;
    while (!stop.stop_requested() && GetTickCount64() < until) {
        int n = read_frame(pipe, reply);
        if (n < 0) break;
        if (n) {
            if (GetTickCount64() - window >= 250) {
                window = GetTickCount64();
                packets = 0;
            }
            if (++packets > 128 || !wire::receive_input(Bytes(reply.data(), size_t(n)), t.route, rx, current) ||
                !current.attached || (require_profile && current.mode == InputFrame::Mode::Legacy)) break;
            if (!current.motion_pending && (current.ready || !require_profile)) {
                const uint32_t buttons = current.mode == InputFrame::Mode::Profile
                    ? current.profile.actions.digital() : current.report.buttons;
                std::lock_guard lock(guard);
                pressed |= buttons & ~previous;
                previous = buttons;
                pad = current;
                live = true;
                until = GetTickCount64() + TIMEOUT_MS;
            }
        }
        const uint32_t next = (current.capabilities & Vibration) ? motors.load() : 0;
        const auto now = GetTickCount64();
        if (current.attached && (next != sent || now - renewed >= 100)) {
            if (!feedback(next)) break;
            sent = next;
            renewed = now;
        }
        if (!n) Sleep(1);
    }
    live = false;
    {
        std::lock_guard lock(guard);
        pressed = 0;
        pad = {};
    }
    motors = 0;
    feedback(0);
}

void Server::stop() {
    if (io.joinable()) {
        io.request_stop();
        io.join();
    }
    live = false;
    motors = 0;
}
InputFrame Server::snapshot() const {
    std::lock_guard lock(guard);
    return live ? pad : InputFrame{};
}
InputFrame Server::sample() {
    std::lock_guard lock(guard);
    if (!live) return {};
    auto value = pad;
    if (value.mode == InputFrame::Mode::Profile) {
        for (int i = 0; i <= player::MOTION_THROW; ++i)
            if ((pressed & (1u << i)) && value.profile.actions.values[i] <= .25f)
                value.profile.actions.values[i] = 1.f;
    } else {
        value.report.buttons |= uint16_t(pressed);
    }
    pressed = 0;
    return value;
}
void Server::rumble(uint16_t low, uint16_t high) {
    if (live) motors = uint32_t(low) | (uint32_t(high) << 16);
}

Client::~Client() { if (pipe) CloseHandle(pipe); }
bool Client::connect(const Ticket& ticket) {
    if (pipe || !valid(ticket.route)) return false;
    route = ticket.route;
    Handle owner(CreateFileW(pipe_name(route).c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr,
                             OPEN_EXISTING, SECURITY_SQOS_PRESENT | SECURITY_IDENTIFICATION, nullptr));
    ULONG pid = 0;
    DWORD mode = PIPE_READMODE_MESSAGE | PIPE_NOWAIT;
    wire::Frame challenge{}, ready{};
    Digest proof;
    if (owner.h == INVALID_HANDLE_VALUE || !GetNamedPipeServerProcessId(owner.h, &pid) ||
        pid != ticket.host_pid || !SetNamedPipeHandleState(owner.h, &mode, nullptr, nullptr) ||
        !handshake_read(owner.h, challenge, route, Kind::Challenge, 1) ||
        !mac(ticket, challenge, Kind::Proof, proof) || !write_frame(owner.h, route, Kind::Proof, 1, proof) ||
        !handshake_read(owner.h, ready, route, Kind::Ready, 2) ||
        !mac(ticket, challenge, Kind::Ready, proof) || !verify(Bytes(ready).subspan(wire::HEADER, 32), proof))
        return false;
    pipe = owner.h;
    owner.h = nullptr;
    sent = 1;
    received = 2;
    last_feedback = GetTickCount64();
    return true;
}
bool Client::send(Kind kind, Bytes data) {
    return pipe && write_frame(pipe, route, kind, ++sent, data);
}
bool Client::attach(Family family, uint8_t capabilities) {
    uint8_t data[]{uint8_t(family), capabilities};
    return send(Kind::ControllerAttached, data);
}
bool Client::update(const ps3_host_pad_report& report) {
    uint8_t data[24];
    pack_controls(data, report);
    for (int i = 0; i < 4; ++i)
        put(data + 8 + i * 4, std::bit_cast<uint32_t>(float(report.sensors[i])));
    return send(Kind::ControllerState, data);
}
bool Client::configure(const player::InputSettings& settings) {
    return send(Kind::InputSettings, wire::pack(settings));
}
bool Client::update(const player::ActionState& actions, const player::MotionSample& motion) {
    return send(Kind::MotionSample, wire::pack(motion)) && send(Kind::ActionState, wire::pack(actions));
}
bool Client::forward_profile(Bytes data, bool first) {
    if (data.size() != 165) return false;
    if (first && (!send(Kind::ControllerAttached, data.first(2)) ||
                  !send(Kind::InputSettings, data.subspan(2, 22)))) return false;
    return send(Kind::MotionSample, data.subspan(24, 29)) && send(Kind::ActionState, data.subspan(53));
}
bool Client::detach() { return send(Kind::ControllerDetached, {}); }
bool Client::feedback(Motors& levels) {
    wire::Frame frame;
    if (pipe) {
        for (int i = 0; i < 16; ++i) {
            const int n = read_frame(pipe, frame);
            if (n == 0 && GetTickCount64() - last_feedback < TIMEOUT_MS) return true;
            if (n <= 0 || !matches(Bytes(frame.data(), size_t(n)), route, Kind::Rumble, received + 1))
                break;
            ++received;
            const auto p = frame.data() + wire::HEADER;
            levels = {get<uint16_t>(p), get<uint16_t>(p + 2)};
            last_feedback = GetTickCount64();
            if (levels == Motors{} || i == 15) return true;
        }
    }
    levels = {};
    return false;
}
} // namespace online

namespace online {
bool start_simulator(Room& room, Family family, Source source) {
    const bool console_test = source == Source::Probe || source == Source::SwitchCheck;
    wchar_t path[32768];
    DWORD size = GetModuleFileNameW(nullptr, path, 32768);
    if (!size || size >= 32768) return false;
    std::wstring exe(path, size);
    exe.resize(exe.find_last_of(L'\\') + 1);
    exe += L"OnlinePadSim.exe";
    Handle reader, writer;
    SECURITY_ATTRIBUTES sa{sizeof(sa), nullptr, TRUE};
    if (!CreatePipe(&reader.h, &writer.h, &sa, 0) ||
        !SetHandleInformation(writer.h, HANDLE_FLAG_INHERIT, 0)) return false;
    STARTUPINFOEXW startup{};
    startup.StartupInfo.cb = sizeof(startup);
    if (!console_test) {
        startup.StartupInfo.dwFlags = STARTF_USESHOWWINDOW;
        startup.StartupInfo.wShowWindow = SW_SHOWNOACTIVATE;
    }
    SIZE_T bytes = 0;
    InitializeProcThreadAttributeList(nullptr, 1, 0, &bytes);
    std::vector<uint8_t> storage(bytes);
    startup.lpAttributeList = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(storage.data());
    if (!InitializeProcThreadAttributeList(startup.lpAttributeList, 1, 0, &bytes)) return false;
    PROCESS_INFORMATION pi{};
    std::wstring args = L"\"" + exe + L"\" " + std::to_wstring(uintptr_t(reader.h)) +
                        L" " + std::to_wstring(unsigned(family));
    if (source == Source::Probe) args += L" probe";
    const bool physical = source == Source::SwitchPro || source == Source::SwitchCheck;
    if (physical) args += L" switch";
    const bool created = UpdateProcThreadAttribute(startup.lpAttributeList, 0,
        PROC_THREAD_ATTRIBUTE_HANDLE_LIST, &reader.h, sizeof(HANDLE), nullptr, nullptr) &&
        CreateProcessW(exe.c_str(), args.data(), nullptr, nullptr, TRUE,
                       EXTENDED_STARTUPINFO_PRESENT | (console_test ? 0 : CREATE_NEW_CONSOLE), nullptr, nullptr,
                       &startup.StartupInfo, &pi);
    DeleteProcThreadAttributeList(startup.lpAttributeList);
    if (!created) return false;
    Handle process(pi.hProcess), thread(pi.hThread);
    Ticket ticket;
    if (!room.open(1, 1, 1, pi.dwProcessId, ticket, physical)) return false;
    if (write_ticket(uintptr_t(writer.h), ticket)) return true;
    room.stop();
    return false;
}

bool write_ticket(uintptr_t handle, const Ticket& ticket) {
    uint8_t data[50];
    put(data, ticket.route.session);
    put(data + 8, ticket.route.generation);
    data[12] = ticket.route.slot;
    data[13] = ticket.route.port;
    put(data + 14, ticket.host_pid);
    memcpy(data + 18, ticket.key.data(), 32);
    DWORD n = 0;
    bool ok = WriteFile(reinterpret_cast<HANDLE>(handle), data, sizeof(data), &n, nullptr) && n == sizeof(data);
    SecureZeroMemory(data, sizeof(data));
    return ok;
}

bool read_ticket(uintptr_t handle, Ticket& ticket) {
    Handle source(reinterpret_cast<HANDLE>(handle));
    uint8_t data[50]{};
    DWORD n = 0;
    bool ok = GetFileType(source.h) == FILE_TYPE_PIPE &&
              ReadFile(source.h, data, sizeof(data), &n, nullptr) && n == sizeof(data);
    ticket.route = {get<uint64_t>(data), get<uint32_t>(data + 8), data[12], data[13]};
    ticket.host_pid = get<uint32_t>(data + 14);
    memcpy(ticket.key.data(), data + 18, 32);
    SecureZeroMemory(data, sizeof(data));
    return ok;
}

int run_simulator(uintptr_t handle, Family family, bool probe) {
    Ticket ticket;
    if (!read_ticket(handle, ticket)) return 2;
    Client client;
    if (!client.connect(ticket) || !client.attach(family, Sensors | Vibration)) return 3;
    SecureZeroMemory(ticket.key.data(), ticket.key.size());
    Motors levels{};
    if (probe) {
        // Console fixture only. A second button acknowledges the exact feedback pair.
        const auto until = GetTickCount64() + 3000;
        while (GetTickCount64() < until && client.feedback(levels)) {
            auto r = Snapshot{}.report;
            r.buttons = levels == Motors{123, 456} ? 0x6000 : 0x4000;
            if (!client.update(r)) break;
            Sleep(8);
        }
        return 0;
    }
    printf("J2 IPC family=%u (0 PS, 1 Xbox, 2 Nintendo, 3 generic)\n", unsigned(family));
    puts("J2 IPC - Num Lock ON. Focus game. 8456 D-pad, 1230 faces, numpad + Start, F10 detach.");
    for (;;) {
        DWORD foreground = 0;
        GetWindowThreadProcessId(GetForegroundWindow(), &foreground);
        auto r = Snapshot{}.report;
        if (foreground == ticket.host_pid) {
            auto down = [](int key) { return (GetAsyncKeyState(key) & 0x8000) != 0; };
            if (down(VK_F10)) {
                if (client.detach()) {
                    const auto deadline = GetTickCount64() + TIMEOUT_MS;
                    while (GetTickCount64() < deadline && client.feedback(levels)) Sleep(2);
                }
                break;
            }
            // PS3 digital bits in wire order. No desktop input injection.
            constexpr int keys[] = {VK_DECIMAL, 0, 0, VK_ADD, VK_NUMPAD8, VK_NUMPAD6,
                VK_NUMPAD5, VK_NUMPAD4, VK_DIVIDE, VK_MULTIPLY, VK_NUMPAD7, VK_NUMPAD9,
                VK_NUMPAD0, VK_NUMPAD2, VK_NUMPAD1, VK_NUMPAD3};
            for (int i = 0; i < 16; ++i)
                if (keys[i] && down(keys[i])) r.buttons |= uint16_t(1u << i);
            r.l2 = down(VK_DIVIDE) ? 255 : 0;
            r.r2 = down(VK_MULTIPLY) ? 255 : 0;
            r.lx = down(VK_NUMPAD4) ? 0 : down(VK_NUMPAD6) ? 255 : 128;
            r.ly = down(VK_NUMPAD8) ? 0 : down(VK_NUMPAD5) ? 255 : 128;
            if (down(VK_SUBTRACT)) r.sensors[0] = (GetTickCount64() / 60) % 2 ? 900 : 124;
        }
        const auto old = levels;
        if (!client.update(r) || !client.feedback(levels)) break;
        if (old != levels) printf("J2 rumble %u %u\n", unsigned(levels.low), unsigned(levels.high));
        Sleep(9);
    }
    puts("J2 disconnected - rumble 0 0");
    return 0;
}
} // namespace online
