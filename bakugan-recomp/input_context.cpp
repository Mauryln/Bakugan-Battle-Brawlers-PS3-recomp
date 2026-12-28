#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include "input_context.h"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace player {
namespace {

std::atomic<int> g_context{static_cast<int>(GameInputContext::Menu)};
std::atomic<unsigned> g_context_flip{0};
std::atomic<int> g_pointer_x_milli{0};
std::atomic<int> g_pointer_y_milli{0};
std::atomic<int> g_pointer_valid{0};
std::atomic<int> g_pointer_absolute{1};
std::atomic<int> g_pointer_nav_active{1};
/* Writing the next frame must leave the current frame's draw readable. The
 * extra bit in each slot distinguishes an empty slot from flip zero. */
std::atomic<uint64_t> g_pointer_draw_flip[2]{};
std::array<std::atomic<uint64_t>, kMaxPlayerPorts> g_rolling_port_flip{};

void raise(std::array<float, ACTION_COUNT> &values, int action, float strength = 1.0f) {
    if (action >= 0 && action < ACTION_COUNT && values[action] < strength)
        values[action] = strength;
}

} // namespace

const char *context_name(GameInputContext context) {
    switch (context) {
    case GameInputContext::Menu: return "menu";
    case GameInputContext::ArenaCardSelect: return "arena_card";
    case GameInputContext::Aiming: return "aiming";
    case GameInputContext::PowerAndThrow: return "power_throw";
    case GameInputContext::Rolling: return "rolling";
    case GameInputContext::PowerBattle: return "power_battle";
    case GameInputContext::ShootingBattle: return "shooting_battle";
    case GameInputContext::SyncBattle: return "sync_battle";
    case GameInputContext::BattleCardPrompt: return "battle_card";
    case GameInputContext::BakuganTray: return "bakugan_tray";
    default: return "unknown";
    }
}

void publish_context(GameInputContext context, unsigned flip) {
    g_context.store(static_cast<int>(context), std::memory_order_relaxed);
    g_context_flip.store(flip, std::memory_order_relaxed);
}

GameInputContext current_context(unsigned flip, unsigned stale_frames) {
    const unsigned published = g_context_flip.load(std::memory_order_relaxed);
    if (static_cast<int>(flip - published) > static_cast<int>(stale_frames))
        return GameInputContext::Menu;
    return static_cast<GameInputContext>(g_context.load(std::memory_order_relaxed));
}

void reset_context() {
    g_context.store(static_cast<int>(GameInputContext::Menu), std::memory_order_relaxed);
    g_context_flip.store(0, std::memory_order_relaxed);
    g_pointer_nav_active.store(1, std::memory_order_relaxed);
    for (auto &draw : g_pointer_draw_flip)
        draw.store(0, std::memory_order_relaxed);
    clear_rolling_ports();
}

void clear_rolling_ports() {
    for (auto &rolling : g_rolling_port_flip)
        rolling.store(0, std::memory_order_relaxed);
}

void publish_rolling_port(int port, unsigned flip) {
    if (port < 0 || port >= kMaxPlayerPorts)
        return;
    for (int i = 0; i < kMaxPlayerPorts; ++i) {
        if (i == port) {
            g_rolling_port_flip[static_cast<size_t>(i)].store(
                uint64_t{flip} + 1, std::memory_order_relaxed);
        } else {
            g_rolling_port_flip[static_cast<size_t>(i)].store(
                0, std::memory_order_relaxed);
        }
    }
}

bool is_rolling_port(int port, unsigned flip, unsigned stale_frames) {
    if (port < 0 || port >= kMaxPlayerPorts)
        return false;
    const uint64_t stored = g_rolling_port_flip[static_cast<size_t>(port)].load(
        std::memory_order_relaxed);
    if (stored == 0)
        return false;
    const unsigned published = static_cast<unsigned>(stored - 1);
    const int diff = static_cast<int>(flip - published);
    return diff >= -1 && diff <= static_cast<int>(stale_frames);
}

PointerMode pointer_mode_for(GameInputContext context) {
    switch (context) {
    case GameInputContext::Menu:
    case GameInputContext::ArenaCardSelect:
    case GameInputContext::ShootingBattle:
    case GameInputContext::BattleCardPrompt:
    case GameInputContext::BakuganTray:
        return PointerMode::Absolute;
    default:
        return PointerMode::Relative;
    }
}

void publish_pointer(float x, float y, bool valid, bool absolute) {
    g_pointer_x_milli.store(static_cast<int>(x * 1000.0f), std::memory_order_relaxed);
    g_pointer_y_milli.store(static_cast<int>(y * 1000.0f), std::memory_order_relaxed);
    g_pointer_valid.store(valid ? 1 : 0, std::memory_order_relaxed);
    g_pointer_absolute.store(absolute ? 1 : 0, std::memory_order_relaxed);
}

bool pointer_snapshot(float *x, float *y, bool *absolute) {
    if (x) *x = static_cast<float>(g_pointer_x_milli.load(std::memory_order_relaxed)) / 1000.0f;
    if (y) *y = static_cast<float>(g_pointer_y_milli.load(std::memory_order_relaxed)) / 1000.0f;
    if (absolute) *absolute = g_pointer_absolute.load(std::memory_order_relaxed) != 0;
    return g_pointer_valid.load(std::memory_order_relaxed) != 0;
}

void publish_pointer_nav(bool active) {
    g_pointer_nav_active.store(active ? 1 : 0, std::memory_order_relaxed);
}

bool pointer_nav_active() {
    return g_pointer_nav_active.load(std::memory_order_relaxed) != 0;
}

void publish_pointer_draw(unsigned flip) {
    g_pointer_draw_flip[flip % 2].store(uint64_t{flip} + 1, std::memory_order_relaxed);
}

bool pointer_drawn(unsigned flip) {
    return g_pointer_draw_flip[flip % 2].load(std::memory_order_relaxed) == uint64_t{flip} + 1;
}

bool should_show_os_cursor(bool mouse_controls, bool j1_drawn, bool video_active,
                           const char *os_cursor_override) {
    if (!mouse_controls)
        return true;
    bool visible = !video_active && !j1_drawn;
    if (os_cursor_override && std::strcmp(os_cursor_override, "0") == 0)
        visible = false;
    else if (os_cursor_override && std::strcmp(os_cursor_override, "1") == 0)
        visible = true;
    return visible;
}

void content_to_pointer(double client_x, double client_y, int rect_x, int rect_y,
                        int rect_w, int rect_h, float *out_x, float *out_y, bool *inside) {
    double px = 0.0, py = 0.0;
    bool in = false;
    if (rect_w > 0 && rect_h > 0) {
        px = (client_x - static_cast<double>(rect_x)) * 1280.0 / static_cast<double>(rect_w);
        py = (client_y - static_cast<double>(rect_y)) * 720.0 / static_cast<double>(rect_h);
        in = px >= 0.0 && px <= 1280.0 && py >= 0.0 && py <= 720.0;
    }
    if (out_x) *out_x = static_cast<float>(px < 0.0 ? 0.0 : (px > 1279.0 ? 1279.0 : px));
    if (out_y) *out_y = static_cast<float>(py < 0.0 ? 0.0 : (py > 719.0 ? 719.0 : py));
    if (inside) *inside = in;
}

void PointerTracker::set_mode(bool absolute) {
    if (absolute != absolute_) {
        absolute_ = absolute;
        have_ = false; /* discard the first sample across a mode change */
    }
}

void PointerTracker::reset() { have_ = false; }

void PointerTracker::sample(int cursor_x, int cursor_y, bool discontinuity, int &dx, int &dy) {
    dx = 0;
    dy = 0;
    if (have_ && !discontinuity) {
        dx = cursor_x - x_;
        dy = cursor_y - y_;
    }
    x_ = cursor_x;
    y_ = cursor_y;
    have_ = true;
}

bool PointerNavSwitch::step(bool dpad_any, int dx, int dy) {
    if (dpad_any) {
        active_ = false;
        accum_px_ = 0;
        return false;
    }
    if (!active_ && (dx != 0 || dy != 0)) {
        accum_px_ += std::abs(dx) + std::abs(dy);
        if (accum_px_ >= 4) {
            active_ = true;
            accum_px_ = 0;
        }
    }
    return active_;
}

int WheelPulse::step(int notches, uint64_t now_ms) {
    if (now_ms >= ready_at_ && notches != 0) {
        dir_ = notches > 0 ? 1 : -1;
        pulse_until_ = now_ms + kPulseMs;
        ready_at_ = pulse_until_ + kGapMs;
    }
    if (now_ms < pulse_until_)
        return dir_;
    dir_ = 0;
    return 0;
}

bool shape_radial_gamepad_stick(uint16_t raw_x, uint16_t raw_y, float deadzone,
                                float &x, float &y) {
    if (raw_x > 255 || raw_y > 255 || !std::isfinite(deadzone) || deadzone < 0.0f || deadzone >= 1.0f)
        return false;

    // The title decodes both stick axes in reverse. Both midpoint bytes
    // represent neutral, including 128 from the host provider.
    const float dx = raw_x == 128 ? 0.0f : (127.0f - raw_x) / 127.0f;
    const float dy = raw_y == 128 ? 0.0f : (127.0f - raw_y) / 127.0f;
    const float radius = std::hypot(dx, dy);
    const float scale = radius > deadzone
        ? (std::min(radius, 1.0f) - deadzone) / ((1.0f - deadzone) * radius)
        : 0.0f;
    x = dx * scale;
    y = dy * scale;
    return true;
}

int pick_bakugan_slot(float x, float y, int count) {
    if (count <= 0)
        return -1;
    /* Battle Bakugan selection lays out 1..3 Bakugans horizontally across
     * the central band while keeping the header and bottom Return button clear. */
    if (y < 130.0f || y > 600.0f)
        return -1;
    const float slot_w = (count == 1) ? 520.0f
                       : (count == 2) ? 420.0f
                                      : std::min(334.0f, 1000.0f / static_cast<float>(count));
    const float total_w = slot_w * static_cast<float>(count);
    const float left = 640.0f - total_w * 0.5f;
    const float right = 640.0f + total_w * 0.5f;
    if (x < left || x > right)
        return -1;
    const int slot = static_cast<int>((x - left) / slot_w);
    return std::clamp(slot, 0, count - 1);
}

namespace {

bool step_shake_axis(int delta, uint64_t now_ms, int &run, int &armed_sign, uint64_t &armed_until) {
    constexpr int kReversalMinPx = 18;
    constexpr uint64_t kReversalWindowMs = 180;
    if (armed_sign != 0 && now_ms > armed_until)
        armed_sign = 0;
    if (delta == 0)
        return false;
    if ((run > 0 && delta < 0) || (run < 0 && delta > 0)) {
        if (std::abs(run) >= kReversalMinPx) {
            armed_sign = (run > 0) ? 1 : -1;
            armed_until = now_ms + kReversalWindowMs;
        }
        run = delta;
    } else {
        run += delta;
    }
    return armed_sign != 0 &&
           ((armed_sign > 0 && run <= -kReversalMinPx) ||
            (armed_sign < 0 && run >= kReversalMinPx));
}

} // namespace

void MouseShakeDetector::reset() {
    burst_x_ = 0.0f;
    burst_y_ = 0.0f;
    run_x_ = 0;
    run_y_ = 0;
    armed_x_sign_ = 0;
    armed_y_sign_ = 0;
    last_move_ms_ = 0;
    armed_x_until_ = 0;
    armed_y_until_ = 0;
    cooldown_until_ = 0;
}

bool MouseShakeDetector::step(int dx, int dy, float dt_sec, uint64_t now_ms) {
    constexpr uint64_t kIdleResetMs = 140;
    constexpr float kBurstTauSec = 0.040f;
    constexpr float kFlickThresholdPx = 85.0f;
    constexpr uint64_t kCooldownMs = 220;

    if (now_ms < cooldown_until_) {
        burst_x_ = 0.0f;
        burst_y_ = 0.0f;
        run_x_ = 0;
        run_y_ = 0;
        armed_x_sign_ = 0;
        armed_y_sign_ = 0;
        return false;
    }

    if (std::isfinite(dt_sec) && dt_sec > 0.0f) {
        const float decay = std::exp(-dt_sec / kBurstTauSec);
        burst_x_ *= decay;
        burst_y_ *= decay;
    }
    if (dx == 0 && dy == 0) {
        if (last_move_ms_ != 0 && now_ms - last_move_ms_ > kIdleResetMs) {
            run_x_ = 0;
            run_y_ = 0;
            armed_x_sign_ = 0;
            armed_y_sign_ = 0;
        }
        return false;
    }
    last_move_ms_ = now_ms;
    burst_x_ += static_cast<float>(dx);
    burst_y_ += static_cast<float>(dy);

    const bool rev_x = step_shake_axis(dx, now_ms, run_x_, armed_x_sign_, armed_x_until_);
    const bool rev_y = step_shake_axis(dy, now_ms, run_y_, armed_y_sign_, armed_y_until_);
    const bool flick = std::hypot(burst_x_, burst_y_) >= kFlickThresholdPx;

    if (rev_x || rev_y || flick) {
        burst_x_ = 0.0f;
        burst_y_ = 0.0f;
        run_x_ = 0;
        run_y_ = 0;
        armed_x_sign_ = 0;
        armed_y_sign_ = 0;
        cooldown_until_ = now_ms + kCooldownMs;
        return true;
    }
    return false;
}

unsigned pc_button_bit(const char *name) {
    if (!name || !*name) return 0;
    if (!_stricmp(name, "square")) return 0x0001;
    if (!_stricmp(name, "triangle")) return 0x0002;
    if (!_stricmp(name, "cross")) return 0x0004;
    if (!_stricmp(name, "circle")) return 0x0008;
    if (!_stricmp(name, "l1")) return 0x0010;
    if (!_stricmp(name, "r1")) return 0x0020;
    if (!_stricmp(name, "l2")) return 0x0040;
    if (!_stricmp(name, "r2")) return 0x0080;
    if (!_stricmp(name, "start")) return 0x0800;
    return 0;
}

int action_from_pc_button(unsigned bit) {
    switch (bit) {
    case 0x0001: return SQUARE;
    case 0x0002: return TRIANGLE;
    case 0x0004: return CROSS;
    case 0x0008: return CIRCLE;
    case 0x0010: return L1;
    case 0x0020: return R1;
    case 0x0040: return L2;
    case 0x0080: return R2;
    case 0x0800: return START;
    default: return -1;
    }
}

const char *pc_scheme_name(GameInputContext context) {
    switch (context) {
    case GameInputContext::Menu: return "menu";
    case GameInputContext::ArenaCardSelect: return "arena";
    case GameInputContext::Aiming: return "aim";
    case GameInputContext::PowerAndThrow: return "throw";
    case GameInputContext::Rolling: return "roll";
    case GameInputContext::PowerBattle: return "power";
    case GameInputContext::ShootingBattle: return "shoot";
    case GameInputContext::SyncBattle: return "sync";
    case GameInputContext::BattleCardPrompt: return "card";
    case GameInputContext::BakuganTray: return "tray";
    default: return "?";
    }
}

/* Unified PC controls: direct 1:1 pad bindings across screens so menus,
 * selection lists, aiming, rolling and mini-games stay predictable, while
 * mouse movement continues to drive L-stick in Relative gameplay phases. */
void apply_pc_scheme(GameInputContext context, const PcRawInput &in, PcSchemeOutput &out) {
    if (in.lmb) raise(out.values, CROSS);
    if (in.rmb || in.esc) raise(out.values, CIRCLE);
    if (in.wheel != 0) raise(out.values, L3);
    if (in.space) raise(out.values, R2);
    if (in.up) raise(out.values, UP);
    if (in.down) raise(out.values, DOWN);
    if (in.left) raise(out.values, LEFT);
    if (in.right) raise(out.values, RIGHT);
    if (in.enter) raise(out.values, START);
    if (in.backspace) raise(out.values, SELECT);
    if (in.q) raise(out.values, SQUARE);
    if (in.e) raise(out.values, TRIANGLE);
    if (in.key1) raise(out.values, L1);
    if (in.key2) raise(out.values, R1);
    if (in.key3) raise(out.values, L2);
    if (in.shake_throw && context != GameInputContext::PowerBattle &&
        (context == GameInputContext::PowerAndThrow || out.values[R2] > 0.25f)) {
        raise(out.values, MOTION_THROW);
    }

    out.light_click = true;
    const bool absolute = (pointer_mode_for(context) == PointerMode::Absolute);
    out.use_pointer = absolute;
    out.look_with_mouse = !absolute;
}

void ButtonPromptTurn::update_battle_port(int port, unsigned flip) {
    battle_port_ = (port >= 0 && port < kMaxPlayerPorts) ? port : -1;
    battle_flip_ = flip;
}

void ButtonPromptTurn::update_pause(unsigned flip) {
    pause_flip_ = flip;
}

void ButtonPromptTurn::update_duel_ports(int left, int right, unsigned flip) {
    duel_ports_ = {left, right};
    duel_flip_ = flip;
}

bool ButtonPromptTurn::pause_open(unsigned flip) const {
    // The pause task may run before or after the battle task in a frame.
    return pause_flip_ && flip - *pause_flip_ <= 1;
}

ButtonPromptStyle ButtonPromptTurn::detected_style(unsigned flip, const PortPromptStyles &styles,
                                                  bool menu_open) const {
    if (!menu_open && !pause_open(flip) && battle_port_ >= 0 && flip - battle_flip_ <= 12) {
        if (const auto &style = styles[battle_port_])
            return *style;
    }
    return styles[0].value_or(ButtonPromptStyle::PlayStation);
}

std::optional<std::array<ButtonPromptStyle, 2>> ButtonPromptTurn::duel_styles(
    unsigned flip, const PortPromptStyles &styles, bool menu_open) const {
    if (menu_open || pause_open(flip) || flip - duel_flip_ > 2)
        return std::nullopt;
    const auto style_at = [&](int port) -> std::optional<ButtonPromptStyle> {
        return port >= 0 && port < kMaxPlayerPorts ? styles[port] : std::nullopt;
    };
    const auto left = style_at(duel_ports_[0]);
    const auto right = style_at(duel_ports_[1]);
    if (!left && !right)
        return std::nullopt;
    const auto human_style = left ? *left : *right;
    return std::array{left.value_or(human_style), right.value_or(human_style)};
}

PortPromptStyles resolve_port_prompt_styles(PortPromptStyles detected,
                                            std::optional<ButtonPromptStyle> player_one_override,
                                            const PortPromptStyles &remote,
                                            const PortPromptStyles &overrides) {
    // Only an attached guest can override its own physical family. J1 owns global UI.
    for (int p = 1; p < kMaxPlayerPorts; ++p) {
        if (remote[p]) detected[p] = overrides[p].value_or(*remote[p]);
    }
    if (player_one_override) detected[0] = player_one_override;
    return detected;
}

PortAssignment RoomSeats::assign(std::span<const uint32_t> ids, bool keyboard_host, unsigned reserved) {
    // Release stale seat ownership when a controller disconnects so a replugged
    // device (which gets a new SDL_JoystickID) can reclaim the open port.
    for (int p = 0; p < kMaxPlayerPorts; ++p) {
        if (!owners[p]) continue;
        const bool still_present = std::find(ids.begin(), ids.end(), owners[p]) != ids.end();
        if (!still_present)
            owners[p] = 0;
    }
    PortAssignment result;
    if (keyboard_host) result.keyboard_port = 0;
    for (int p = 0; p < kMaxPlayerPorts; ++p) {
        if (p == result.keyboard_port || (reserved & (1u << p))) {
            ++result.count;
            continue;
        }
        for (size_t i = 0; i < ids.size(); ++i) {
            if (!ids[i]) continue;
            if (!owners[p]) {
                if (std::find(owners.begin(), owners.end(), ids[i]) != owners.end()) continue;
                owners[p] = ids[i];
            }
            if (owners[p] == ids[i]) {
                result.gamepad_index[p] = static_cast<int>(i);
                ++result.gamepad_count;
                ++result.count;
                break;
            }
        }
    }
    return result;
}

PortAssignment assign_player_ports(InputMode mode, int physical_gamepads, bool pc_controls,
                                   bool mouse_script_active) {
    PortAssignment out;
    const bool allow_keyboard = (mode == InputMode::Auto || mode == InputMode::KeyboardMouse);
    const bool allow_gamepad = !pc_controls || mode != InputMode::KeyboardMouse;
    if (mouse_script_active && allow_keyboard) {
        out.count = 1;
        out.gamepad_count = 0;
        out.keyboard_port = 0;
        return out;
    }
    const int pads = allow_gamepad ? std::clamp(physical_gamepads, 0, kMaxPlayerPorts) : 0;
    for (int i = 0; i < pads; ++i)
        out.gamepad_index[i] = i;
    out.gamepad_count = pads;
    if (allow_keyboard && pc_controls && pads < kMaxPlayerPorts) {
        out.keyboard_port = pads;
        out.count = pads + 1;
    } else {
        out.keyboard_port = -1;
        out.count = pads;
    }
    return out;
}

} // namespace player
