#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <process.h>
#include "input_bridge.h"
#include "online_input_ipc.h"
#ifdef BAKUGAN_LAN_BUILD
#include "online_lan.h"
#include "online_mod.h"
#include "online_overlay.h"
#include <filesystem>
#endif
#include "input_profile_client.h"
#include "gamepad_devices.h"
#include "input_context.h"
#include "input_model.h"
#include "ppu_recomp.h"
#include <array>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <vector>
bool bakugan_exit_overlay_ready();
namespace {
// Exported by the toolkit's cellGcmSys.c; the port links against it.
extern "C" unsigned cellGcm_flip_request_count(void);
extern "C" bool bakugan_savedata_overlay_active();
extern "C" void rsx_d3d12_backend_set_button_prompts(int style);
extern "C" void rsx_d3d12_backend_set_duel_button_prompts(int left, int right);
extern "C" int rsx_d3d12_backend_take_mouse_wheel(void);
extern "C" int rsx_d3d12_backend_content_rect(int *, int *, int *, int *);
extern "C" void rsx_d3d12_backend_set_cursor_visible(int visible);
extern "C" int rsx_d3d12_backend_video_active(void);
extern "C" void ppu_register_function(uint64_t, void (*)(ppu_context*));
SRWLOCK lock = SRWLOCK_INIT;
HANDLE worker = nullptr, stop_event = nullptr;
player::Config config;
player::Gamepads pads;
std::atomic<int> active_prompt_style{static_cast<int>(player::ButtonPromptStyle::PlayStation)};
int last_published_prompt_style = -1;
std::optional<player::ButtonPromptStyle> player_one_prompt_override;
std::optional<std::array<player::ButtonPromptStyle, 2>> last_duel_prompt_styles;
player::ButtonPromptTurn prompt_turn;
player::PortPromptStyles port_prompt_styles;
// Expire the observation if the guest leaves the title task.
constexpr ULONGLONG TITLE_SCREEN_HEARTBEAT_MS = 150;
std::atomic<ULONGLONG> title_screen_seen{0};
std::atomic<player::ExitDialog::Selection> exit_selection{player::ExitDialog::Closed};

// Called under lock by both the input worker and the guest turn hooks.
void publish_prompt_style(player::ButtonPromptStyle style) {
    const int next = static_cast<int>(style);
    active_prompt_style.store(next, std::memory_order_relaxed);
    if (next != last_published_prompt_style) {
        last_published_prompt_style = next;
        rsx_d3d12_backend_set_button_prompts(next);
        fprintf(stderr, "[input] button prompts -> %s\n", player::prompt_style_name(style));
    }
}

void refresh_prompt_style(unsigned flip) {
    const bool menu_open = bakugan_savedata_overlay_active();
    const auto styles = player::resolve_port_prompt_styles(port_prompt_styles, player_one_prompt_override);
    publish_prompt_style(prompt_turn.detected_style(flip, styles, menu_open));
    const auto duel = prompt_turn.duel_styles(flip, styles, menu_open);
    if (duel == last_duel_prompt_styles)
        return;
    last_duel_prompt_styles = duel;
    if (duel) {
        rsx_d3d12_backend_set_duel_button_prompts(static_cast<int>((*duel)[0]), static_cast<int>((*duel)[1]));
        static const bool trace = getenv("BAKUGAN_INPUT_TRACE") != nullptr;
        if (trace)
            fprintf(stderr, "[input] duel prompts: left=%s right=%s flip=%u\n",
                    player::prompt_style_name((*duel)[0]), player::prompt_style_name((*duel)[1]), flip);
    } else {
        rsx_d3d12_backend_set_duel_button_prompts(-1, -1);
    }
}

void log_gamepad_assignment(int port, const player::Device &device, player::GamepadProfile profile,
                            player::ButtonPromptStyle prompt_style) {
    const auto raw = player::gamepad_raw_face_buttons(device);
    const auto source = [&](int position) { return raw[device.face_sources[position] - SDL_GAMEPAD_BUTTON_SOUTH]; };
    const auto sdl_type = SDL_GetGamepadType(device.handle);
    const char *type_name = SDL_GetGamepadStringForType(sdl_type);
    fprintf(stderr,
            "[input] P%d \"%s\" VID:PID=%04x:%04x SDL_GamepadType=%s(%d) profile=%s icons=%s "
            "raw S/E/W/N=%d/%d/%d/%d effective=%d/%d/%d/%d (gyro=%d accel=%d sensors=%d rumble=%d)\n",
            port + 1, device.name.c_str(), static_cast<unsigned>(device.vendor), static_cast<unsigned>(device.product),
            type_name ? type_name : "unknown", static_cast<int>(sdl_type), player::gamepad_profile_name(profile),
            player::prompt_style_name(prompt_style), raw[0], raw[1], raw[2], raw[3],
            source(0), source(1), source(2), source(3),
            device.gyro, device.accel, device.sensors_enabled, device.rumble);
    fflush(stderr);
}

constexpr int MAX_PORTS = 7; // matches CELL_PAD_MAX_PORT_NUM
constexpr Uint32 RUMBLE_HOLD_MS = 1000;
constexpr ULONGLONG RUMBLE_RENEW_MS = 400;
struct RumbleTarget {
    uint16_t lo = 0;
    uint16_t hi = 0;
    bool dirty = false;
};
std::array<std::atomic<uint32_t>, MAX_PORTS> rumble_targets{};
std::array<online::PublishedPad, MAX_PORTS> published;
online::Room room;
bool keyboard_host = true;
bool physical_pair = false;
bool lan_host = false;
bool live_port(unsigned port) {
#ifdef BAKUGAN_LAN_BUILD
    if ((lan_host || lobby::hosting()) && port == 1 && room.owns(port)) return lobby::admitted();
#endif
    return true;
}
struct PortState {
    bool connected = false;
    bool is_gamepad = false;
    SDL_JoystickID device_id = 0;
    ps3_host_pad_report report{};
    player::MotionPulse pulse{};
    player::SixaxisState sixaxis{};
    player::RollingAssistState rolling_assist{};
};
std::array<PortState, MAX_PORTS> ports{};
std::array<std::atomic<uint64_t>, MAX_PORTS> shake_read_until{};
/* BLES00758/BLUS30356 keep the module TOC at this address in both regions. */
constexpr uint32_t kModuleToc = 0x006BF858u;
struct ShakeTraceSample {
    std::atomic<int> dx{0}, dy{0}, axis{0}, active{0};
};
ShakeTraceSample shake_trace;
/* Per-port right-stick shake sample: raw position in hundredths, classified
 * axis and motion source (0 stick, 1 hybrid, 2 gyro only). */
std::array<std::atomic<int>, MAX_PORTS> pad_shake_dx{};
std::array<std::atomic<int>, MAX_PORTS> pad_shake_dy{};
std::array<std::atomic<int>, MAX_PORTS> pad_shake_axis{};
std::array<std::atomic<int>, MAX_PORTS> pad_shake_mode{};
std::array<std::atomic<int>, MAX_PORTS> pad_shake_active{};

/* BAKUGAN_SHAKE_TRACE=1 logs the XYZ the title decodes from our sensor report
 * next to the three sensor counts we sent, plus the classified shake axis. */
void log_shake_sample(int port, uint64_t now) {
    static const bool trace = std::getenv("BAKUGAN_SHAKE_TRACE") != nullptr;
    if (!trace || port < 0 || port >= MAX_PORTS)
        return;
    static uint64_t last_ms[MAX_PORTS]{};
    if (last_ms[port] != 0 && now - last_ms[port] < 40)
        return;
    last_ms[port] = now;

    /* func_002A74E0 stores the decoded XYZ at [TOC+0x2228] + 0x70/0x74/0x78. */
    float xyz[3] = {0.0f, 0.0f, 0.0f};
    const uint32_t holder = vm_read32(kModuleToc + 0x2228);
    if (holder) {
        for (int i = 0; i < 3; ++i) {
            const uint32_t bits = vm_read32(holder + 0x70 + static_cast<uint32_t>(i) * 4);
            std::memcpy(&xyz[i], &bits, sizeof bits);
        }
    }
    std::array<uint16_t, 3> sent{512, 399, 512};
    AcquireSRWLockShared(&lock);
    if (ports[port].connected) {
        sent[0] = ports[port].report.sensors[0];
        sent[1] = ports[port].report.sensors[1];
        sent[2] = ports[port].report.sensors[2];
    }
    ReleaseSRWLockShared(&lock);
    const player::GameInputContext context = player::current_context(cellGcm_flip_request_count());
    fprintf(stderr,
            "[shake] P%d ctx=%s xyz=%.2f,%.2f,%.2f sent=%u,%u,%u mouse=%+d,%+d axis=%d active=%d "
            "stick=%+d,%+d pad_axis=%d mode=%d pad_active=%d\n",
            port + 1, player::context_name(context), xyz[0], xyz[1], xyz[2],
            sent[0], sent[1], sent[2], shake_trace.dx.load(std::memory_order_relaxed),
            shake_trace.dy.load(std::memory_order_relaxed),
            shake_trace.axis.load(std::memory_order_relaxed),
            shake_trace.active.load(std::memory_order_relaxed),
            pad_shake_dx[port].load(std::memory_order_relaxed),
            pad_shake_dy[port].load(std::memory_order_relaxed),
            pad_shake_axis[port].load(std::memory_order_relaxed),
            pad_shake_mode[port].load(std::memory_order_relaxed),
            pad_shake_active[port].load(std::memory_order_relaxed));
}

void observe_shake_sensor_read(ppu_context* ctx) {
    // BLES00758: the power battle task reads CHidManager's XYZ getter at
    // 0017B874; the sync/rhythm battle reads the same getter at 00186EF4.
    const uint64_t port = ctx->gpr[4];
    const uint64_t now = GetTickCount64();
    const bool minigame_read = ctx->gpr[2] == kModuleToc &&
                               (ctx->lr == 0x0017B878 || ctx->lr == 0x00186EF4);
    if (minigame_read && port < MAX_PORTS) {
        const uint64_t previous = shake_read_until[port].exchange(now + 120, std::memory_order_relaxed);
        static const bool trace = getenv("BAKUGAN_INPUT_TRACE") != nullptr;
        if (trace && now >= previous)
            fprintf(stderr, "[input] Shake Battle reading XYZ on P%u lr=%llx\n",
                    static_cast<unsigned>(port + 1), static_cast<unsigned long long>(ctx->lr));
    }
    func_002A74E0(ctx);
    if (minigame_read)
        log_shake_sample(static_cast<int>(port), now);
    static const bool gyro_audit = std::getenv("BAKUGAN_GYRO_AUDIT") != nullptr;
    if (gyro_audit && port < MAX_PORTS) {
        static uint64_t last_audit_ms = 0;
        static uint64_t last_audit_lr = 0;
        if (ctx->lr != last_audit_lr || now - last_audit_ms >= 100) {
            last_audit_lr = ctx->lr;
            last_audit_ms = now;
            float xyz[3]{};
            const uint32_t holder = vm_read32(kModuleToc + 0x2228);
            if (holder >= 0x10000u && holder < 0xF0000000u) {
                for (int i = 0; i < 3; ++i) {
                    const uint32_t bits = vm_read32(holder + 0x70u + static_cast<uint32_t>(i) * 4u);
                    std::memcpy(&xyz[i], &bits, sizeof bits);
                }
            }
            std::array<uint16_t, 4> sent{512, 399, 512, 512};
            AcquireSRWLockShared(&lock);
            if (ports[port].connected) {
                for (int i = 0; i < 4; ++i)
                    sent[i] = ports[port].report.sensors[i];
            }
            ReleaseSRWLockShared(&lock);
            fprintf(stderr,
                    "[GYRO_AUDIT][002A74E0] t=%llu flip=%u P%u lr=0x%08llX holder=0x%08X "
                    "xyz=(%+.3f,%+.3f,%+.3f) sent=(%u,%u,%u,%u) ctx=%s\n",
                    static_cast<unsigned long long>(now), cellGcm_flip_request_count(),
                    static_cast<unsigned>(port + 1), static_cast<unsigned long long>(ctx->lr),
                    holder, xyz[0], xyz[1], xyz[2], sent[0], sent[1], sent[2], sent[3],
                    player::context_name(player::current_context(cellGcm_flip_request_count())));
        }
    }
}
/* Mirrors the active keyboard/mouse port (0..3) when PcControls=1, or -1. */
std::atomic<int> pc_mouse_port{-1};
std::atomic<bool> installed{false};
struct WorkerInit {
    HANDLE ready = nullptr;
    bool ok = false;
};
int actuator_sink(u32 port, u16 low_freq, u16 high_freq, void *) {
    if (port >= MAX_PORTS)
        return 0;
    if (!live_port(port)) return 1;
    if (!room.actuator_sink(port, low_freq, high_freq))
        rumble_targets[port] = uint32_t(low_freq) | (uint32_t(high_freq) << 16);
    return 1;
}
ps3_host_pad_report neutral_report() {
    ps3_host_pad_report r{};
    r.lx = r.ly = r.rx = r.ry = 128;
    r.sensors[0] = 512;
    r.sensors[1] = 399;
    r.sensors[2] = r.sensors[3] = 512;
    r.sensors_valid = 1;
    return r;
}
int provider(u32 port, ps3_host_pad_report *out, void *) {
    if (port >= MAX_PORTS)
        return 0;
    if (!live_port(port)) return 0;
    const auto value = published[port].read();
    const bool reserved = room.owns(port);
    if (!value.attached && !reserved) return 0;
    const bool muted = bakugan_savedata_overlay_active() ||
                       (reserved && !room.servers[port].connected());
    *out = muted ? neutral_report() : value.report;
    return 1;
}
unsigned exit_buttons(const ps3_host_pad_report& report) {
    using Dialog = player::ExitDialog;
    unsigned buttons = 0;
    if (report.buttons & (1u << player::CIRCLE)) buttons |= Dialog::Back;
    if (report.buttons & (1u << player::CROSS)) buttons |= Dialog::Accept;
    if ((report.buttons & (1u << player::LEFT)) || report.lx < 64) buttons |= Dialog::Left;
    if ((report.buttons & (1u << player::RIGHT)) || report.lx > 192) buttons |= Dialog::Right;
    return buttons;
}

bool focused(HWND &hwnd) {
    hwnd = GetForegroundWindow();
    DWORD pid = 0;
    if (!hwnd || IsIconic(hwnd) || !GetWindowThreadProcessId(hwnd, &pid)) return false;
#ifdef BAKUGAN_LAN_BUILD
    if (lan_host && pid != GetCurrentProcessId()) {
        hwnd = reinterpret_cast<HWND>(lobby::focused_game(pid));
        return hwnd != nullptr;
    }
#endif
    if (pid != GetCurrentProcessId()) return false;
    char cls[32]{};
    return GetClassNameA(hwnd, cls, sizeof cls) > 0 && std::strcmp(cls, "ps3recomp_d3d12") == 0;
}

/* MOUSE_SCRIPT=<path>: autonomous gameplay input. The thread polls for the
 * file and, once it appears, replays it on the flip clock so a run is as
 * deterministic as PAD_REPLAY. Each segment holds its delta/buttons until the
 * next one; flips are relative to the moment the script is loaded.
 *
 *   # flip dx dy mouseButtons padMask
 *   flip   frames from script start (cellGcm_flip_request_count)
 *   dx,dy  mouse delta per input tick (pixels)
 *   mouseButtons  1=left, 2=right
 *   padMask       CELL_PAD_CTRL_* bits, OR-ed into the report
 *
 * The virtual deltas feed the same mouse->stick conversion as the real
 * cursor, so a scripted run drives the character exactly like a hand. */
struct VirtualMouse {
    bool loaded = false, active = false;
    unsigned flip0 = 0;
    struct Seg { unsigned flip; int dx, dy; int buttons; unsigned pad; };
    std::vector<Seg> segs;
    size_t cur = 0;
};

static bool load_mouse_script(VirtualMouse &vm) {
    if (vm.loaded) return vm.active;
    const char *path = getenv("MOUSE_SCRIPT");
    if (!path || !*path) return false;
    FILE *f = fopen(path, "rb");
    if (!f) return false;
    char line[256];
    while (fgets(line, sizeof line, f)) {
        if (line[0] == '#' || line[0] == '\n' || line[0] == '\r') continue;
        unsigned flip; int dx, dy, buttons; unsigned pad = 0;
        int n = sscanf(line, "%u %d %d %d %x", &flip, &dx, &dy, &buttons, &pad);
        if (n >= 4) vm.segs.push_back({flip, dx, dy, buttons, pad});
    }
    fclose(f);
    vm.loaded = true;
    if (vm.segs.empty()) return false;
    vm.active = true;
    vm.flip0 = cellGcm_flip_request_count();
    fprintf(stderr, "[input] MOUSE_SCRIPT: %zu segment(s) from %s\n", vm.segs.size(), path);
    return true;
}

static void tick_mouse_script(VirtualMouse &vm) {
    if (!vm.active) return;
    unsigned key = cellGcm_flip_request_count() - vm.flip0;
    while (vm.cur + 1 < vm.segs.size() && vm.segs[vm.cur + 1].flip <= key)
        vm.cur++;
}

struct MouseCapture {
    HWND window = nullptr;
    POINT cursor{};
    RECT bounds{};
    bool borderless = false;
    bool clipped = false;
};

/* Only the input worker thread touches these. */
player::PointerTracker tracker;
player::PointerNavSwitch nav_switch;
player::WheelPulse wheel_pulse;
player::MouseShakeDetector shake_detector;

void release_cursor_clip(bool &cursor_clipped) {
    if (cursor_clipped) {
        ClipCursor(nullptr);
        cursor_clipped = false;
    }
}

void update_mouse(HWND hwnd, std::array<float, player::ACTION_COUNT> &v,
                  MouseCapture &capture,
                  float &mouse_virt_x, float &mouse_virt_y,
                  float &mouse_look_x, float &mouse_look_y,
                  int mouse_buttons, bool &out_in_client,
                  int &out_raw_dx, int &out_raw_dy,
                  const VirtualMouse &vm, float dt_sec, bool free_look, bool keep_in_client) {
    int raw_dx = 0, raw_dy = 0;
    out_raw_dx = 0;
    out_raw_dy = 0;
    float sens = (config.mouse_sensitivity > 0.01f ? config.mouse_sensitivity : 0.5f);

    RECT client{};
    POINT tl{0, 0}, br{0, 0};
    bool have_rect = hwnd && GetClientRect(hwnd, &client) &&
                     client.right > client.left && client.bottom > client.top;
    RECT screen_rect{};
    if (have_rect) {
        tl = {client.left, client.top};
        br = {client.right, client.bottom};
        have_rect = ClientToScreen(hwnd, &tl) && ClientToScreen(hwnd, &br);
        screen_rect = {tl.x, tl.y, br.x, br.y};
    }

    POINT cursor{};
    bool cursor_ok = GetCursorPos(&cursor) != FALSE;
    bool in_client = have_rect && cursor_ok && PtInRect(&screen_rect, cursor);
    out_in_client = in_client;

    if (vm.active) {
        release_cursor_clip(capture.clipped);
        raw_dx = vm.segs[vm.cur].dx;
        raw_dy = vm.segs[vm.cur].dy;
        capture.window = nullptr;
        tracker.reset();
    } else {
        bool overlay_open = bakugan_savedata_overlay_active();
        bool alt_held = (GetAsyncKeyState(VK_MENU) & 0x8000) != 0;
        bool is_borderless = have_rect && ((GetWindowLongPtrW(hwnd, GWL_STYLE) & WS_CAPTION) == 0);

        if (!have_rect || !cursor_ok || overlay_open || alt_held) {
            release_cursor_clip(capture.clipped);
            capture.window = nullptr;
            tracker.reset();
            player::publish_pointer(0.0f, 0.0f, false, true);
            player::step_mouse_virtual_stick(mouse_virt_x, mouse_virt_y, 0, 0, sens, dt_sec);
            player::step_mouse_virtual_stick(mouse_look_x, mouse_look_y, 0, 0, sens, dt_sec);
            return;
        }

        const bool changed = capture.window != hwnd || capture.borderless != is_borderless ||
                             !EqualRect(&capture.bounds, &screen_rect);
        if (changed) {
            release_cursor_clip(capture.clipped);
            capture.bounds = screen_rect;
            capture.borderless = is_borderless;
        }

        /* The host cursor is the pointer in every phase: it stays free so the
         * game's own cursor sprite can follow it while the same movement feeds
         * mouse-look. Shake battles are the exception and keep it near the
         * middle, because those phases read movement only. */
        release_cursor_clip(capture.clipped);
        int rx = 0, ry = 0, rw = 0, rh = 0;
        if (rsx_d3d12_backend_content_rect(&rx, &ry, &rw, &rh) && rw > 0 && rh > 0) {
            float px = 0.0f, py = 0.0f;
            bool inside = false;
            player::content_to_pointer(cursor.x, cursor.y, rx, ry, rw, rh, &px, &py, &inside);
            player::publish_pointer(px, py, inside && in_client, true);
        } else {
            player::publish_pointer(0.0f, 0.0f, false, true);
        }

        tracker.sample(cursor.x, cursor.y, changed, raw_dx, raw_dy);
        capture.cursor = cursor;
        capture.window = hwnd;
        if (!in_client) {
            raw_dx = 0;
            raw_dy = 0;
        }
        if (keep_in_client) {
            /* Shake battles read movement only, so the cursor is not a pointer
             * there. Pull it back to the middle near (or past) a border to keep
             * an unlimited travel budget instead of losing deltas at the edge. */
            constexpr LONG kEdgePx = 96;
            if (!in_client || cursor.x - screen_rect.left < kEdgePx ||
                screen_rect.right - cursor.x < kEdgePx ||
                cursor.y - screen_rect.top < kEdgePx || screen_rect.bottom - cursor.y < kEdgePx) {
                const POINT center{(screen_rect.left + screen_rect.right) / 2,
                                   (screen_rect.top + screen_rect.bottom) / 2};
                if (SetCursorPos(center.x, center.y)) {
                    capture.cursor = center;
                    tracker.reset();
                }
            }
        }
    }

    out_raw_dx = raw_dx;
    out_raw_dy = raw_dy;

    const bool drive_lstick = free_look || (!config.pc_controls && config.mouse_look && (mouse_buttons & 2));
    if (drive_lstick) {
        /* Double the L-stick mouse gain so camera/aim sweeps feel responsive. */
        player::step_mouse_virtual_stick(mouse_look_x, mouse_look_y, raw_dx, raw_dy, sens * 2.2f, dt_sec);
        v[player::L_LEFT] = std::max(v[player::L_LEFT], std::max(0.f, -mouse_look_x));
        v[player::L_RIGHT] = std::max(v[player::L_RIGHT], std::max(0.f, mouse_look_x));
        v[player::L_UP] = std::max(v[player::L_UP], std::max(0.f, -mouse_look_y));
        v[player::L_DOWN] = std::max(v[player::L_DOWN], std::max(0.f, mouse_look_y));
    } else {
        player::step_mouse_virtual_stick(mouse_look_x, mouse_look_y, 0, 0, sens, dt_sec);
    }
    /* Always feed raw movement to Sixaxis virtual tilt so motion steering and
     * gestures work alongside L-stick aiming instead of being zeroed out. */
    player::step_mouse_virtual_stick(mouse_virt_x, mouse_virt_y, raw_dx, raw_dy, sens, dt_sec);
}
ps3_host_pad_report to_host_report(const player::Report &r) {
    ps3_host_pad_report out{};
    out.buttons = r.buttons;
    out.lx = r.lx;
    out.ly = r.ly;
    out.rx = r.rx;
    out.ry = r.ry;
    out.l2 = r.l2;
    out.r2 = r.r2;
    out.sensors_valid = 1;
    for (int i = 0; i < 4; ++i)
        out.sensors[i] = r.sensors[i];
    return out;
}
ps3_host_pad_report sample_gamepad(const player::Config &config, player::Device *device,
                                   int port, bool foreground, ULONGLONG now,
                                   float dt_sec, PortState &state, bool shake_battle,
                                   bool rolling_active = false,
                                   player::HostMotion *out_motion = nullptr) {
    std::array<float, player::ACTION_COUNT> gp_values{};
    std::array<float, 3> a{0.0f, 9.80665f, 0.0f}, g{};
    SDL_Gamepad *pad = device ? device->handle : nullptr;
    bool real = foreground && pad && config.motion != player::MotionMode::RightStick &&
                pads.motion(device, a, g);
    if (out_motion) {
        out_motion->valid = real;
        out_motion->accel = a;
        out_motion->gyro = g;
    }
    if (foreground && pad) {
        player::read_gamepad_actions(config, *device, port, gp_values);
    } else {
        state.pulse = {};
        state.sixaxis = {};
        state.rolling_assist = {};
    }
    float shake_x = std::numeric_limits<float>::quiet_NaN();
    float shake_y = std::numeric_limits<float>::quiet_NaN();
    if (foreground && pad)
        player::read_shake_stick(config, *device, port, shake_x, shake_y);
    const ps3_host_pad_report report = to_host_report(player::make_gamepad_report(
        gp_values, config, real, a, g, dt_sec, now, state.sixaxis, state.pulse,
        shake_battle, shake_x, shake_y, rolling_active, &state.rolling_assist));
    const int mode = !real ? 0 : (config.motion == player::MotionMode::Auto ? 1 : 2);
    pad_shake_dx[port].store(std::isfinite(shake_x) ? std::lround(shake_x * 100.0f) : 0,
                             std::memory_order_relaxed);
    pad_shake_dy[port].store(std::isfinite(shake_y) ? std::lround(shake_y * 100.0f) : 0,
                             std::memory_order_relaxed);
    pad_shake_axis[port].store(state.sixaxis.shake.axis, std::memory_order_relaxed);
    pad_shake_mode[port].store(mode, std::memory_order_relaxed);
    pad_shake_active[port].store(shake_battle ? 1 : 0, std::memory_order_relaxed);
    static const bool gyro_audit = std::getenv("BAKUGAN_GYRO_AUDIT") != nullptr;
    if (gyro_audit && port == 0) {
        static ULONGLONG last_host_audit_ms = 0;
        static bool last_real = false;
        static bool last_shake = false;
        static bool last_rolling = false;
        if (last_host_audit_ms == 0 || now - last_host_audit_ms >= 200 ||
            real != last_real || shake_battle != last_shake || rolling_active != last_rolling) {
            last_host_audit_ms = now;
            last_real = real;
            last_shake = shake_battle;
            last_rolling = rolling_active;
            fprintf(stderr,
                    "[GYRO_AUDIT][HOST] t=%llu flip=%u P1 dev=\"%s\" fg=%d motion_cfg=%d "
                    "gyro=%d accel=%d en=%d healthy=%d corrupt=%d bad=%u good=%u real=%d "
                    "raw_a=(%+.2f,%+.2f,%+.2f) raw_g=(%+.2f,%+.2f,%+.2f) "
                    "out_s=(%u,%u,%u,%u) sv=%u btn=0x%04X rx=%u ry=%u "
                    "shake=%d roll=%d ctx=%s\n",
                    static_cast<unsigned long long>(now), cellGcm_flip_request_count(),
                    device ? device->name.c_str() : "<null>", foreground ? 1 : 0,
                    static_cast<int>(config.motion),
                    device ? (device->gyro ? 1 : 0) : 0,
                    device ? (device->accel ? 1 : 0) : 0,
                    device ? (device->sensors_enabled ? 1 : 0) : 0,
                    device ? (device->sensor_verified_healthy ? 1 : 0) : 0,
                    device ? (device->sensor_corrupt ? 1 : 0) : 0,
                    device ? device->sensor_bad_samples : 0u,
                    device ? device->sensor_good_samples : 0u,
                    real ? 1 : 0,
                    a[0], a[1], a[2], g[0], g[1], g[2],
                    report.sensors[0], report.sensors[1], report.sensors[2], report.sensors[3],
                    static_cast<unsigned>(report.sensors_valid),
                    static_cast<unsigned>(report.buttons),
                    static_cast<unsigned>(report.rx), static_cast<unsigned>(report.ry),
                    shake_battle ? 1 : 0, rolling_active ? 1 : 0,
                    player::context_name(player::current_context(cellGcm_flip_request_count())));
        }
    }
    return report;
}
void reset_keyboard_state(MouseCapture &capture,
                          float &mouse_virt_x, float &mouse_virt_y,
                          float &mouse_look_x, float &mouse_look_y,
                          player::SixaxisState &kb_sixaxis,
                          player::MotionPulse &pulse,
                          player::RollingAssistState &rolling_assist) {
    release_cursor_clip(capture.clipped);
    capture.window = nullptr;
    rsx_d3d12_backend_take_mouse_wheel(); /* drop notches while unfocused or unassigned */
    wheel_pulse.reset();
    nav_switch.reset();
    shake_detector.reset();
    tracker.reset();
    player::publish_pointer_nav(true);
    player::publish_pointer(0.0f, 0.0f, false, false);
    mouse_virt_x = 0.0f;
    mouse_virt_y = 0.0f;
    mouse_look_x = 0.0f;
    mouse_look_y = 0.0f;
    kb_sixaxis = {};
    pulse = {};
    rolling_assist = {};
}

ps3_host_pad_report sample_keyboard(bool foreground, HWND hwnd, MouseCapture &capture,
                                    float &mouse_virt_x, float &mouse_virt_y,
                                    float &mouse_look_x, float &mouse_look_y,
                                    player::SixaxisState &kb_sixaxis,
                                    const VirtualMouse &vm, ULONGLONG now, float dt_sec,
                                    player::MotionPulse &pulse,
                                    const player::HostMotion &mirrored_motion, bool shake_battle,
                                    bool rolling_active,
                                    player::RollingAssistState &rolling_assist) {
    std::array<float, player::ACTION_COUNT> kb_values{};
    const bool overlay_open = bakugan_savedata_overlay_active();
    int raw_dx = 0, raw_dy = 0;
    if (foreground && !overlay_open) {
        const int mouse_buttons = vm.active ? vm.segs[vm.cur].buttons :
            (((GetAsyncKeyState(VK_LBUTTON) & 0x8000) ? 1 : 0) |
             ((GetAsyncKeyState(VK_RBUTTON) & 0x8000) ? 2 : 0));

        bool in_client = false;

        if (config.pc_controls) {
            const player::GameInputContext context =
                player::current_context(cellGcm_flip_request_count());
            const bool want_lstick =
                (player::pointer_mode_for(context) == player::PointerMode::Relative);
            update_mouse(hwnd, kb_values, capture,
                         mouse_virt_x, mouse_virt_y, mouse_look_x, mouse_look_y,
                         mouse_buttons, in_client, raw_dx, raw_dy,
                         vm, dt_sec, want_lstick, shake_battle);
            const int active_buttons = (vm.active || in_client) ? mouse_buttons : 0;

            player::PcRawInput raw;
            raw.lmb = (active_buttons & 1) != 0;
            raw.rmb = (active_buttons & 2) != 0;
            raw.space = (GetAsyncKeyState(VK_SPACE) & 0x8000) != 0;
            raw.enter = (GetAsyncKeyState(VK_RETURN) & 0x8000) != 0;
            raw.esc = (GetAsyncKeyState(VK_ESCAPE) & 0x8000) != 0;
            raw.backspace = (GetAsyncKeyState(VK_BACK) & 0x8000) != 0;
            raw.tab = (GetAsyncKeyState(VK_TAB) & 0x8000) != 0;
            raw.shift = (GetAsyncKeyState(VK_LSHIFT) & 0x8000) != 0;
            raw.q = (GetAsyncKeyState('Q') & 0x8000) != 0;
            raw.e = (GetAsyncKeyState('E') & 0x8000) != 0;
            raw.key1 = (GetAsyncKeyState(player::KEY_PREVIOUS) & 0x8000) != 0;
            raw.key2 = (GetAsyncKeyState(player::KEY_NEXT) & 0x8000) != 0;
            raw.key3 = (GetAsyncKeyState('3') & 0x8000) != 0;
            raw.up = ((GetAsyncKeyState(VK_UP) | GetAsyncKeyState('W')) & 0x8000) != 0;
            raw.down = ((GetAsyncKeyState(VK_DOWN) | GetAsyncKeyState('S')) & 0x8000) != 0;
            raw.left = ((GetAsyncKeyState(VK_LEFT) | GetAsyncKeyState('A')) & 0x8000) != 0;
            raw.right = ((GetAsyncKeyState(VK_RIGHT) | GetAsyncKeyState('D')) & 0x8000) != 0;
            /* Wheel notches become L3 pulses with a short gap between notches. */
            const int notches = wheel_pulse.ready(now) ? rsx_d3d12_backend_take_mouse_wheel() : 0;
            raw.wheel = wheel_pulse.step(notches, now);
            raw.pointer_valid = vm.active || in_client;
            if (shake_battle)
                shake_detector.reset();
            else
                raw.shake_throw = shake_detector.step(raw_dx, raw_dy, dt_sec, now);

            const bool dpad_any = raw.up || raw.down || raw.left || raw.right;
            player::publish_pointer_nav(nav_switch.step(dpad_any, raw_dx, raw_dy));

            player::PcSchemeOutput scheme;
            player::apply_pc_scheme(context, raw, scheme);
            for (int i = 0; i < player::ACTION_COUNT; ++i)
                kb_values[i] = std::max(kb_values[i], scheme.values[i]);
        } else if (vm.active) {
            rsx_d3d12_backend_take_mouse_wheel();
            update_mouse(hwnd, kb_values, capture,
                         mouse_virt_x, mouse_virt_y, mouse_look_x, mouse_look_y,
                         mouse_buttons, in_client, raw_dx, raw_dy,
                         vm, dt_sec, false, false);
            player::publish_pointer_nav(true);
            if (config.mouse_left_cross && (mouse_buttons & 1))
                kb_values[player::CROSS] = 1.0f;
        }
    } else {
        reset_keyboard_state(capture, mouse_virt_x, mouse_virt_y, mouse_look_x, mouse_look_y,
                             kb_sixaxis, pulse, rolling_assist);
    }
    ps3_host_pad_report result = to_host_report(player::make_keyboard_mouse_report(
        kb_values, mouse_virt_x, mouse_virt_y, config, dt_sec, now, kb_sixaxis, pulse,
        foreground && !overlay_open, mirrored_motion, shake_battle, raw_dx, raw_dy,
        rolling_active && foreground && !overlay_open, &rolling_assist));
    if (foreground && !overlay_open && vm.active)
        result.buttons |= (uint16_t)vm.segs[vm.cur].pad;
    if (foreground && !overlay_open && config.pc_controls) {
        shake_trace.dx.store(raw_dx, std::memory_order_relaxed);
        shake_trace.dy.store(raw_dy, std::memory_order_relaxed);
        shake_trace.axis.store(kb_sixaxis.shake.axis, std::memory_order_relaxed);
        shake_trace.active.store(shake_battle ? 1 : 0, std::memory_order_relaxed);
    }
    return result;
}
unsigned __stdcall run(void *arg) {
    SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    auto *init = static_cast<WorkerInit *>(arg);
    std::string sdl_error;
    if (!pads.init(sdl_error, physical_pair ? player::GamepadProfile::PlayStation
                                             : player::GamepadProfile::Count)) {
        fprintf(stderr, "[input] SDL3 init failed: %s\n", sdl_error.c_str());
        if (init) {
            init->ok = false;
            SetEvent(init->ready);
        }
        return 1;
    }
    player::MotionPulse kb_pulse;
    player::SixaxisState kb_sixaxis;
    player::RollingAssistState kb_rolling_assist;
    MouseCapture capture;
    float mouse_virt_x = 0.0f;
    float mouse_virt_y = 0.0f;
    float mouse_look_x = 0.0f;
    float mouse_look_y = 0.0f;
    ULONGLONG refresh = GetTickCount64() + 250;
    ULONGLONG script_poll = 0;
    auto prev_tick = std::chrono::steady_clock::now();
    VirtualMouse vm;
    struct AppliedRumble {
        SDL_JoystickID device_id = 0;
        uint16_t lo = 0;
        uint16_t hi = 0;
        ULONGLONG last_sent_ms = 0;
    };
    std::array<AppliedRumble, MAX_PORTS> applied_rumble{};
    player::ExitDialog exit_dialog;
    player::RoomSeats seats;
    std::array<player::Config, player::kMaxPlayerPorts> local_configs;
    local_configs.fill(config);
    std::array<player::ProfilePad, player::kMaxPlayerPorts> guest_pads{};
    std::vector<uint32_t> ids;
    std::array<RumbleTarget, MAX_PORTS> targets{};
    bool test_motors = getenv("BAKUGAN_RUMBLE_TEST") != nullptr;
    bool rumble_test = test_motors && !physical_pair;
    ULONGLONG pair_test_start = 0;
    bool first_tick = true;
    while (first_tick || WaitForSingleObject(stop_event, 4) == WAIT_TIMEOUT) {
        auto tick_now = std::chrono::steady_clock::now();
        float dt_sec = first_tick
                           ? 0.004f
                           : std::clamp(std::chrono::duration<float>(tick_now - prev_tick).count(),
                                        0.001f, 0.05f);
        prev_tick = tick_now;
        ULONGLONG now = GetTickCount64();
        if (first_tick || now >= refresh) {
            pads.refresh();
            refresh = now + (pads.devices().empty() ? 50 : 250);
        } else {
            SDL_UpdateJoysticks();
            SDL_UpdateGamepads();
        }
        /* BAKUGAN_RUMBLE_TEST=1 proves the SDL/host chain on this machine
         * without waiting for a title event: every pad buzzes once for 1.5 s. */
        if (rumble_test) {
            rumble_test = false;
            for (const auto &d : pads.devices()) {
                const bool ok = d.handle && SDL_RumbleGamepad(d.handle, 0xFFFF, 0xFFFF, 1500);
                fprintf(stderr, "[input] rumble test dev=%s cap=%d ok=%d\n", d.name.c_str(),
                        d.rumble ? 1 : 0, ok ? 1 : 0);
            }
        }
        // The script file is written by the launcher once the route replay is
        // spent; polling keeps the guest timeline anchored to that moment.
        if (now >= script_poll) {
            load_mouse_script(vm);
            script_poll = now + 120;
        }
        tick_mouse_script(vm);
        std::vector<player::Device *> ordered;
        if (config.input == player::InputMode::Auto || config.input == player::InputMode::Gamepad) {
            player::Device *preferred = pads.selected(config);
            if (preferred)
                ordered.push_back(preferred);
            for (size_t i = 0; i < pads.devices().size(); ++i) {
                player::Device *d = pads.at(i);
                if (d && d != preferred)
                    ordered.push_back(d);
            }
        }
        HWND hwnd = nullptr;
        bool foreground = focused(hwnd);
        player::PortAssignment assignment;
        if (const unsigned reserved = room.reserved.load()) {
            ids.clear();
            for (auto *d : ordered) ids.push_back(d->id);
            assignment = seats.assign(ids, keyboard_host, reserved);
        } else {
            assignment = player::assign_player_ports(config.input, static_cast<int>(ordered.size()),
                                                     config.pc_controls, vm.active);
        }
        if (physical_pair && test_motors && !pair_test_start && foreground &&
            assignment.gamepad_index[0] >= 0 && room.servers[1].connected())
            pair_test_start = now;
        if (assignment.keyboard_port < 0 || !foreground) {
            release_cursor_clip(capture.clipped);
            capture.window = nullptr;
        }
        std::array<PortState, MAX_PORTS> next_ports{};
        player::PortPromptStyles next_prompt_styles{};
        player::HostMotion primary_motion;
        unsigned dialog_buttons = 0;
        /* The title reads the Sixaxis XYZ getter every frame inside its
         * minigames. Only the power battle used to open the shake window, so
         * the sync/rhythm battle fell back to the weak virtual tilt. Keep the
         * window open while the published context is a minigame. */
        static const int shake_context = [] {
            const char *value = getenv("SIXAXIS_SHAKE_CONTEXT");
            return (value && *value) ? atoi(value) : 1;
        }();
        const unsigned current_flip = cellGcm_flip_request_count();
        const bool rolling_overlay_open = bakugan_savedata_overlay_active();
        const player::GameInputContext active_context =
            player::current_context(current_flip);
        const bool motion_minigame = shake_context != 0 &&
            (active_context == player::GameInputContext::PowerBattle ||
             active_context == player::GameInputContext::SyncBattle);
        for (int p = 0; p < player::kMaxPlayerPorts; ++p) {
            if (assignment.gamepad_index[p] < 0) continue;
            player::Device *dev = ordered[static_cast<size_t>(assignment.gamepad_index[p])];
            for (int old_p = 0; old_p < player::kMaxPlayerPorts; ++old_p) {
                if (ports[old_p].connected && ports[old_p].is_gamepad &&
                    ports[old_p].device_id == dev->id) {
                    next_ports[p] = ports[old_p];
                    break;
                }
            }
            next_ports[p].connected = true;
            next_ports[p].is_gamepad = true;
            next_ports[p].device_id = dev->id;
            const auto profile = player::gamepad_profile_for_device(*dev);
            const auto prompt_style = player::prompt_style_for_gamepad_profile(profile);
            next_prompt_styles[p] = prompt_style;
            player::HostMotion sampled_motion;
            const bool shake_battle = motion_minigame ||
                now < shake_read_until[p].load(std::memory_order_relaxed);
            const bool rolling_active = foreground && !rolling_overlay_open &&
                player::is_rolling_port(p, current_flip);
            next_ports[p].report =
                sample_gamepad(local_configs[p], dev, p, foreground, now, dt_sec, next_ports[p], shake_battle,
                               rolling_active, &sampled_motion);
            dialog_buttons |= exit_buttons(next_ports[p].report);
            if (p == 0)
                primary_motion = sampled_motion;
            if (ports[p].device_id != dev->id) {
                const auto active_style = p == 0 ? player_one_prompt_override.value_or(prompt_style) : prompt_style;
                log_gamepad_assignment(p, *dev, profile, active_style);
            }
        }
        if (assignment.keyboard_port >= 0) {
            const int kb_p = assignment.keyboard_port;
            next_ports[kb_p].connected = true;
            next_ports[kb_p].is_gamepad = false;
            next_ports[kb_p].device_id = 0;
            next_prompt_styles[kb_p] = config.pc_controls ? player::ButtonPromptStyle::KeyboardMouse
                                                         : player::ButtonPromptStyle::PlayStation;
            const bool shake_battle = motion_minigame ||
                now < shake_read_until[kb_p].load(std::memory_order_relaxed);
            const bool rolling_active = foreground && !rolling_overlay_open &&
                player::is_rolling_port(kb_p, current_flip);
            next_ports[kb_p].report = sample_keyboard(foreground, hwnd, capture, mouse_virt_x, mouse_virt_y,
                mouse_look_x, mouse_look_y, kb_sixaxis, vm, now, dt_sec, kb_pulse, primary_motion, shake_battle,
                rolling_active, kb_rolling_assist);
            if (!ports[kb_p].connected || ports[kb_p].is_gamepad)
                fprintf(stderr, "[input] P%d: keyboard/mouse%s\n", kb_p + 1, vm.active ? " (script)" : "");
        } else {
            reset_keyboard_state(capture, mouse_virt_x, mouse_virt_y, mouse_look_x, mouse_look_y,
                                 kb_sixaxis, kb_pulse, kb_rolling_assist);
            if (assignment.gamepad_count == 0 && (first_tick || ports[0].connected))
                fprintf(stderr, "[input] no input ports assigned\n");
        }
        for (int i = 0; i < MAX_PORTS; ++i) {
            if (!next_ports[i].connected) {
                next_ports[i] = {};
                next_ports[i].report = neutral_report();
            }
        }
#ifdef BAKUGAN_LAN_BUILD
        // Forward J1's unmuted semantic gamepad directly to the online overlay BEFORE
        // guest-input muting (bakugan_savedata_overlay_active) suppresses cellPad reports.
        if (foreground && bakugan::online_mod::is_active() &&
            bakugan::online_ui::overlay_is_visible() &&
            exit_dialog.selection() == player::ExitDialog::Closed) {
            const ps3_host_pad_report *j1_src = nullptr;
            for (int p = 0; p < player::kMaxPlayerPorts; ++p) {
                if (next_ports[p].connected && next_ports[p].is_gamepad) {
                    j1_src = &next_ports[p].report;
                    break;
                }
            }
            if (!j1_src && next_ports[0].connected) j1_src = &next_ports[0].report;
            if (j1_src) {
                bakugan::online_ui::overlay_feed_j1_pad(j1_src->buttons, j1_src->lx, j1_src->ly, now);
            }
        }
#endif
        player::PortPromptStyles remote_styles{}, guest_overrides{};
        for (int p = 1; p < player::kMaxPlayerPorts; ++p) {
            if (!room.owns(p) || !live_port(p)) continue;
            const auto remote = room.servers[p].sample();
            next_ports[p].connected = true; // claim even while neutral to prevent HLE fallback
            auto &model = guest_pads[p];
            if (!remote.attached) {
                model.reset();
                continue;
            }
            remote_styles[p] = player::prompt_style_for_gamepad_profile(
                static_cast<player::GamepadProfile>(remote.family));
            guest_overrides[p] = remote.profile.settings.prompts;
            if (!foreground || rolling_overlay_open) {
                model.reset();
            } else if (remote.mode == online::InputFrame::Mode::Profile) {
                const bool shake = motion_minigame ||
                    now < shake_read_until[p].load(std::memory_order_relaxed);
                next_ports[p].report = to_host_report(model.evaluate(
                    remote.profile, remote.route.session, remote.route.generation, dt_sec, now,
                    shake, player::is_rolling_port(p, current_flip)));
            } else {
                next_ports[p].report = remote.report;
            }
        }
        next_prompt_styles = player::resolve_port_prompt_styles(next_prompt_styles, std::nullopt,
                                                                 remote_styles, guest_overrides);
        const bool exit_overlay_open = bakugan_savedata_overlay_active();
        const bool exit_video_active = rsx_d3d12_backend_video_active() != 0;
        const auto title_seen = title_screen_seen.load(std::memory_order_relaxed);
        const bool title_screen = title_seen && GetTickCount64() - title_seen <= TITLE_SCREEN_HEARTBEAT_MS;
        if (foreground && config.pc_controls && config.input != player::InputMode::Gamepad) {
            using Dialog = player::ExitDialog;
            const auto down = [](int key) { return (GetAsyncKeyState(key) & 0x8000) != 0; };
            if (down(VK_ESCAPE)) dialog_buttons |= Dialog::Escape;
            if (down(VK_RETURN) || down(VK_SPACE)) dialog_buttons |= Dialog::Accept;
            if (down(VK_LEFT)) dialog_buttons |= Dialog::Left;
            if (down(VK_RIGHT)) dialog_buttons |= Dialog::Right;
        }
        bool close_window = false;
        const bool consume_exit_input = exit_dialog.step(
            foreground, title_screen && !exit_overlay_open && !exit_video_active && bakugan_exit_overlay_ready(),
            config.pc_controls, dialog_buttons, close_window);
        if (consume_exit_input) {
            reset_keyboard_state(capture, mouse_virt_x, mouse_virt_y, mouse_look_x, mouse_look_y,
                                 kb_sixaxis, kb_pulse, kb_rolling_assist);
            for (auto& port : next_ports)
                port.report = neutral_report();
        }
        for (int i = 0; i < MAX_PORTS; ++i) {
            online::Snapshot sample;
            sample.attached = next_ports[i].connected;
            sample.report = next_ports[i].report;
            published[i].publish(sample);
        }
        AcquireSRWLockExclusive(&lock);
        for (int i = 0; i < MAX_PORTS; ++i)
            ports[i] = next_ports[i];
        port_prompt_styles = next_prompt_styles;
        refresh_prompt_style(cellGcm_flip_request_count());
        ReleaseSRWLockExclusive(&lock);
        exit_selection.store(exit_dialog.selection(), std::memory_order_relaxed);
        if (close_window && GetForegroundWindow() == hwnd)
            PostMessageW(hwnd, WM_CLOSE, 0, 0);
        const int active_mouse_port =
            (config.pc_controls && assignment.keyboard_port >= 0) ? assignment.keyboard_port : -1;
        pc_mouse_port.store(active_mouse_port, std::memory_order_relaxed);

        const bool overlay_open = bakugan_savedata_overlay_active();
        static const char *const os_cursor = getenv("BAKUGAN_PC_OS_CURSOR");
        const bool mouse_controls = active_mouse_port >= 0 && foreground && !overlay_open && !consume_exit_input &&
                                    !vm.active && player::pointer_snapshot(nullptr, nullptr, nullptr);
        const bool j1_drawn = player::pointer_drawn(cellGcm_flip_request_count());
        const bool video_active = rsx_d3d12_backend_video_active() != 0;
        const bool gamepad_only = !config.pc_controls && assignment.gamepad_count > 0 &&
                                  assignment.keyboard_port < 0;
        const bool cursor_visible =
            !(gamepad_only && foreground && !overlay_open) &&
            player::should_show_os_cursor(mouse_controls, j1_drawn, video_active, os_cursor);
        rsx_d3d12_backend_set_cursor_visible(cursor_visible);

        // Exercise both normal actuator routes once, in an unmistakable order.
        if (pair_test_start) {
            const auto elapsed = now - pair_test_start;
            actuator_sink(0, elapsed < 450 ? 42000 : 0, elapsed < 450 ? 22000 : 0, nullptr);
            actuator_sink(1, elapsed >= 900 && elapsed < 1350 ? 42000 : 0,
                         elapsed >= 900 && elapsed < 1350 ? 22000 : 0, nullptr);
            if (elapsed >= 1350) {
                test_motors = false;
                pair_test_start = 0;
            }
        }
        static const bool rumble_trace = getenv("BAKUGAN_INPUT_TRACE") != nullptr;
        for (int i = 0; i < MAX_PORTS; ++i) {
            const auto packed = rumble_targets[i].load();
            const uint16_t lo = uint16_t(packed), hi = uint16_t(packed >> 16);
            targets[i] = {lo, hi, targets[i].lo != lo || targets[i].hi != hi};
            if (rumble_trace && targets[i].dirty)
                fprintf(stderr, "[input] actuator port=%d lo=%u hi=%u changed=1\n", i, unsigned(lo), unsigned(hi));
        }

        for (int p = 0; p < MAX_PORTS; ++p) {
            const SDL_JoystickID cur_id = next_ports[p].is_gamepad ? next_ports[p].device_id : 0;
            const SDL_JoystickID old_id = applied_rumble[p].device_id;
            if (old_id != cur_id) {
                if (old_id && (applied_rumble[p].lo || applied_rumble[p].hi)) {
                    bool still_assigned = false;
                    for (int q = 0; q < MAX_PORTS; ++q) {
                        if (next_ports[q].is_gamepad && next_ports[q].device_id == old_id) {
                            still_assigned = true;
                            break;
                        }
                    }
                    if (!still_assigned) {
                        if (SDL_Gamepad *old_pad = pads.handle_by_id(old_id))
                            SDL_RumbleGamepad(old_pad, 0, 0, 0);
                    }
                }
                applied_rumble[p] = {cur_id, 0, 0, 0};
            }
        }
        /* A title derives rumble from the pad object bound to the active player.
         * When keyboard/mouse owns a port, that binding can point at the
         * keyboard port, which has no host motor: mirror that request onto every
         * connected gamepad instead of dropping it. Only connected non-pad ports
         * contribute, so a stale request on an unplugged port cannot buzz. */
        uint16_t orphan_lo = 0, orphan_hi = 0;
        for (int p = 0; p < MAX_PORTS; ++p) {
            if (next_ports[p].connected && !next_ports[p].is_gamepad && !room.owns(p)) {
                orphan_lo = std::max(orphan_lo, targets[p].lo);
                orphan_hi = std::max(orphan_hi, targets[p].hi);
            }
        }
        for (int p = 0; p < MAX_PORTS; ++p) {
            const SDL_JoystickID cur_id = next_ports[p].is_gamepad ? next_ports[p].device_id : 0;
            SDL_Gamepad *cur_pad = cur_id ? pads.handle_by_id(cur_id) : nullptr;
            uint16_t src_lo = targets[p].lo, src_hi = targets[p].hi;
            uint16_t resolved_lo = 0, resolved_hi = 0;
            player::resolve_rumble_source(src_lo, src_hi, orphan_lo, orphan_hi,
                                          resolved_lo, resolved_hi);
            const bool mirrored = resolved_lo != src_lo || resolved_hi != src_hi;
            src_lo = resolved_lo;
            src_hi = resolved_hi;
            uint16_t eff_lo = 0, eff_hi = 0;
            if (cur_pad && foreground && !overlay_open) {
                player::scale_rumble_motors(src_lo, src_hi, 100, eff_lo, eff_hi);
            }
            const bool active = (eff_lo != 0 || eff_hi != 0);
            const bool changed = (eff_lo != applied_rumble[p].lo ||
                                  eff_hi != applied_rumble[p].hi ||
                                  (targets[p].dirty && active));
            const bool renew = active && (applied_rumble[p].last_sent_ms == 0 ||
                                          now - applied_rumble[p].last_sent_ms >= RUMBLE_RENEW_MS);
            if (cur_pad && (changed || renew)) {
                if (active) {
                    const bool ok = SDL_RumbleGamepad(cur_pad, eff_lo, eff_hi, RUMBLE_HOLD_MS);
                    if (rumble_trace && changed)
                        fprintf(stderr, "[input] rumble port=%d dev=%u lo=%u hi=%u mirrored=%d ok=%d\n",
                                p, (unsigned)cur_id, eff_lo, eff_hi, mirrored ? 1 : 0, ok ? 1 : 0);
                    applied_rumble[p].last_sent_ms = now;
                } else {
                    SDL_RumbleGamepad(cur_pad, 0, 0, 0);
                    if (rumble_trace && changed)
                        fprintf(stderr, "[input] rumble port=%d dev=%u stop\n", p, (unsigned)cur_id);
                    applied_rumble[p].last_sent_ms = 0;
                }
                applied_rumble[p].lo = eff_lo;
                applied_rumble[p].hi = eff_hi;
                applied_rumble[p].device_id = cur_id;
            } else if (!cur_pad) {
                applied_rumble[p] = {0, 0, 0, 0};
            }
        }

        if (first_tick) {
            first_tick = false;
            if (init) {
                init->ok = true;
                SetEvent(init->ready);
            }
        }
    }
    exit_selection.store(player::ExitDialog::Closed, std::memory_order_relaxed);
    release_cursor_clip(capture.clipped);
    pads.stop_all_rumble();
    pads.close(true);
    return 0;
}
} // namespace
void bakugan_input_observe_title_screen(bool interactive) {
    title_screen_seen.store(interactive ? GetTickCount64() : 0, std::memory_order_relaxed);
}

player::ExitDialog::Selection bakugan_input_exit_selection() {
    return exit_selection.load(std::memory_order_relaxed);
}

bool bakugan_input_install() {
    wchar_t path[32768];
    DWORD n = GetEnvironmentVariableW(L"PS3_PLAYER_CONFIG", path, 32768);
    if (!n) {
        // Keep deterministic PAD_REPLAY runs isolated from physical pads on the host.
        const char *replay = getenv("PAD_REPLAY");
        const char *legacy = getenv("PS3_LEGACY_INPUT");
        if (replay && *replay && !getenv("MOUSE_SCRIPT")) {
            _putenv_s("PAD_NO_KEYBOARD", "1");
            return true;
        }
        if (legacy && *legacy && std::strcmp(legacy, "0") != 0)
            return true;
        std::wstring cfg_path = player::config_path();
        if (!cfg_path.empty())
            player::load(config, cfg_path, nullptr, !getenv("BAKUGAN_IPC_SIM") && !getenv("BAKUGAN_LAN_HOST"));
        else
            config = player::defaults();
    } else if (n >= 32768) {
        return false;
    } else {
        std::wstring error;
        if (!player::load(config, path, &error, !getenv("BAKUGAN_IPC_SIM") && !getenv("BAKUGAN_LAN_HOST"))) {
            fprintf(stderr, "[input] config failed\n");
            return false;
        }
    }
    physical_pair = false;
    std::optional<online::Family> simulation;
    if (const char *sim = getenv("BAKUGAN_IPC_SIM"); sim && *sim) {
        if (!strcmp(sim, "ps4-switch")) {
            const auto guest = player::guest_config_path();
            if (!player::separate_guest_config(guest, player::config_path()) ||
                (n && !player::separate_guest_config(guest, path))) {
                fprintf(stderr, "[input] J2 requires an isolated guest profile\n");
                return false;
            }
            physical_pair = true;
            simulation = online::Family::Nintendo;
        } else if (!strcmp(sim, "ps")) simulation = online::Family::PlayStation;
        else if (!strcmp(sim, "xbox")) simulation = online::Family::Xbox;
        else if (!strcmp(sim, "nintendo")) simulation = online::Family::Nintendo;
        else if (!strcmp(sim, "generic")) simulation = online::Family::Generic;
        else return false;
        const char *host = getenv("BAKUGAN_IPC_HOST");
        keyboard_host = !physical_pair && (!host || strcmp(host, "pad") != 0);
        config.input = keyboard_host ? player::InputMode::Auto : player::InputMode::Gamepad;
        config.pc_controls = keyboard_host;
    }
    const char *lan = getenv("BAKUGAN_LAN_HOST");
    lan_host = lan && *lan;
    if (lan_host) {
        if (simulation) return false;
#ifdef BAKUGAN_LAN_BUILD
        physical_pair = lobby::desktop_mode();
        if (physical_pair && strcmp(lan, "127.0.0.1")) return false;
#else
        fprintf(stderr, "[LAN] Missing private fork SDK at build time\n");
        return false;
#endif
        const auto *host = getenv("BAKUGAN_IPC_HOST");
        keyboard_host = !physical_pair && host && !strcmp(host, "keyboard");
        config.input = keyboard_host ? player::InputMode::Auto : player::InputMode::Gamepad;
        config.pc_controls = keyboard_host;
    }
    if (!config.pc_controls || config.input == player::InputMode::Gamepad)
        _putenv_s("PAD_NO_KEYBOARD", "1");
    config.button_prompts = player::resolve_button_prompts(config);
    player_one_prompt_override.reset();
    // Desktop dual-pad mode locks J1 to PlayStation and J2 to Nintendo, so ignore J1's saved prompt override.
    if (!physical_pair && config.button_prompts != L"auto") {
        player_one_prompt_override =
            player::resolve_prompt_style(config.button_prompts, player::ButtonPromptStyle::PlayStation);
    }
    const char *const motion_mode = config.motion == player::MotionMode::RightStick ? "right stick only"
        : config.motion == player::MotionMode::Sensors ? "sensors only" : "hybrid";
    fprintf(stderr, "[input] Sixaxis mode: %s\n", motion_mode);
    prompt_turn = {};
    port_prompt_styles = {};
    for (int i = 0; i < MAX_PORTS; ++i) {
        ports[i] = {};
        ports[i].report = neutral_report();
        rumble_targets[i] = 0;
        shake_read_until[i].store(0, std::memory_order_relaxed);
    }
    pc_mouse_port.store(-1, std::memory_order_relaxed);
    stop_event = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    HANDLE init_ready = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (!stop_event || !init_ready) {
        if (stop_event) CloseHandle(stop_event);
        if (init_ready) CloseHandle(init_ready);
        stop_event = nullptr;
        return false;
    }
    const auto source = physical_pair ? online::Source::SwitchPro : online::Source::Keyboard;
    if (simulation && !online::start_simulator(room, *simulation, source)) {
        fprintf(stderr, "[input] J2 IPC simulator startup failed\n");
        CloseHandle(init_ready);
        CloseHandle(stop_event);
        stop_event = nullptr;
        return false;
    }
    if (lan_host) room.reserved = 1u << 1;
    WorkerInit init{init_ready, false};
    worker = (HANDLE)_beginthreadex(nullptr, 0, run, &init, 0, nullptr);
    if (!worker) {
        room.stop();
        CloseHandle(init_ready);
        CloseHandle(stop_event);
        stop_event = nullptr;
        return false;
    }
    WaitForSingleObject(init_ready, INFINITE);
    CloseHandle(init_ready);
    if (!init.ok) {
        room.stop();
        WaitForSingleObject(worker, INFINITE);
        CloseHandle(worker);
        CloseHandle(stop_event);
        worker = stop_event = nullptr;
        return false;
    }
#ifdef BAKUGAN_LAN_BUILD
    if (lan_host && !lobby::start_host(room,
            std::filesystem::path(player::config_path()).parent_path().wstring())) {
        room.reserved = 0;
        fprintf(stderr, "[LAN] Invalid private LAN address\n");
    }
#endif
    installed = true;
    ppu_register_function(0x002A74E0, observe_shake_sensor_read);
    ps3_pad_set_host_provider(provider, nullptr);
    ps3_pad_set_host_actuator(actuator_sink, nullptr);
    if (getenv("BAKUGAN_SHAKE_TRACE")) {
        const auto &t = player::shake_tuning();
        fprintf(stderr,
                "[shake] trace: axis_mode=%d amp=%.2fG cross=%.2fG z=%d z_amp=%.2fG "
                "half=%llums speed=%.0fpx/s stick=%.1f/s\n",
                t.axis_mode, static_cast<double>(t.amp_drive_g),
                static_cast<double>(t.amp_cross_g), t.z_enabled,
                static_cast<double>(t.amp_z_g),
                static_cast<unsigned long long>(t.half_ms),
                static_cast<double>(t.speed_pixels),
                static_cast<double>(t.stick_speed));
    }
    return true;
}
void bakugan_input_shutdown() {
    if (!installed)
        return;
    ps3_pad_set_host_actuator(nullptr, nullptr);
    ps3_pad_set_host_provider(nullptr, nullptr);
    pc_mouse_port.store(-1, std::memory_order_relaxed);
    SetEvent(stop_event);
    WaitForSingleObject(worker, INFINITE);
    CloseHandle(worker);
    CloseHandle(stop_event);
    worker = stop_event = nullptr;
#ifdef BAKUGAN_LAN_BUILD
    lobby::ui_close_all();
    if (lan_host) lobby::stop_host();
#endif
    room.stop();
    installed = false;
}

bool bakugan_online_start_host(bool is_public) {
#ifdef BAKUGAN_LAN_BUILD
    if (!bakugan::online_mod::is_active()) return false;
    const auto data_dir = std::filesystem::path(player::config_path()).parent_path().wstring();
    return lobby::ui_start_host(room, data_dir, "", is_public);
#else
    (void)is_public;
    return false;
#endif
}

void bakugan_online_stop_all() {
#ifdef BAKUGAN_LAN_BUILD
    lobby::ui_close_all();
    room.reserved &= ~(1u << 1);
#endif
}
bool bakugan_input_gamepad_snapshot(ps3_host_pad_report *out) {
    if (!installed)
        return false;
    AcquireSRWLockShared(&lock);
    *out = (ports[0].connected && ports[0].is_gamepad) ? ports[0].report : ps3_host_pad_report{};
    ReleaseSRWLockShared(&lock);
    return true;
}

bool bakugan_input_j1_pad_snapshot(ps3_host_pad_report *out) {
    if (!installed || !out)
        return false;
    AcquireSRWLockShared(&lock);
    for (int p = 0; p < player::kMaxPlayerPorts; ++p) {
        if (ports[p].connected && ports[p].is_gamepad) {
            *out = ports[p].report;
            ReleaseSRWLockShared(&lock);
            return true;
        }
    }
    const bool ok = ports[0].connected;
    if (ok) *out = ports[0].report;
    ReleaseSRWLockShared(&lock);
    return ok;
}

bool bakugan_input_pc_controls_enabled() {
    return installed.load() && config.pc_controls && config.input != player::InputMode::Gamepad;
}

bool bakugan_input_gamepad_owns_port(unsigned port) {
    if (port >= MAX_PORTS || !installed.load(std::memory_order_relaxed))
        return false;
    AcquireSRWLockShared(&lock);
    const bool owned = ports[port].connected && (ports[port].is_gamepad || room.owns(port));
    ReleaseSRWLockShared(&lock);
    return owned;
}
int bakugan_input_button_prompt_style() {
    return active_prompt_style.load(std::memory_order_relaxed);
}

void bakugan_input_update_battle_prompt_port(int port) {
    if (!installed.load(std::memory_order_relaxed))
        return;
    AcquireSRWLockExclusive(&lock);
    const unsigned flip = cellGcm_flip_request_count();
    prompt_turn.update_battle_port(port, flip);
    refresh_prompt_style(flip);
    ReleaseSRWLockExclusive(&lock);
}

void bakugan_input_update_duel_prompt_ports(int left, int right) {
    if (!installed.load(std::memory_order_relaxed))
        return;
    AcquireSRWLockExclusive(&lock);
    const unsigned flip = cellGcm_flip_request_count();
    prompt_turn.update_duel_ports(left, right, flip);
    refresh_prompt_style(flip);
    ReleaseSRWLockExclusive(&lock);
}

void bakugan_input_update_pause_prompts() {
    if (!installed.load(std::memory_order_relaxed))
        return;
    AcquireSRWLockExclusive(&lock);
    const unsigned flip = cellGcm_flip_request_count();
    prompt_turn.update_pause(flip);
    refresh_prompt_style(flip);
    ReleaseSRWLockExclusive(&lock);
}

int bakugan_input_pc_mouse_port() {
    if (!bakugan_input_pc_controls_enabled())
        return -1;
    return pc_mouse_port.load(std::memory_order_relaxed);
}

bool bakugan_input_pc_mouse_enabled() {
    return bakugan_input_pc_mouse_port() >= 0;
}

/* The pointer hooks run on the guest thread; these read only atomics and the
 * port config, never the guest memory. */
extern "C" bool bakugan_input_pointer(float *x, float *y) {
    return bakugan_input_pc_mouse_enabled() && player::pointer_snapshot(x, y, nullptr);
}
