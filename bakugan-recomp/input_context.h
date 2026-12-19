#pragma once
/* Game phase context shared between the guest-thread hooks (stubs.cpp) and the
 * host input thread (input_bridge.cpp), plus the pure PC control scheme that
 * turns raw keyboard/mouse state into PS3 pad actions per phase.
 *
 * Nothing here touches Windows or SDL, so the whole mapping is unit-testable. */
#include "player_config.h"
#include <array>
#include <cstdint>
#include <optional>
#include <span>

namespace player {

enum class GameInputContext : int {
    Menu = 0,
    ArenaCardSelect,
    Aiming,
    PowerAndThrow,
    Rolling,
    PowerBattle,
    ShootingBattle,
    SyncBattle,
    BattleCardPrompt,
    BakuganTray,
    Count
};

const char *context_name(GameInputContext context);

/* Guest-thread side: mark a phase as running at the given flip count. */
void publish_context(GameInputContext context, unsigned flip);
/* Any-thread side: the published phase while it is fresh, Menu otherwise. */
GameInputContext current_context(unsigned flip, unsigned stale_frames = 12);
void reset_context();

/* Guest-thread side: mark or clear a human pad port as actively rolling. */
void publish_rolling_port(int port, unsigned flip);
void clear_rolling_ports();
/* Any-thread side: true while the given port's Bakugan is actively rolling. */
bool is_rolling_port(int port, unsigned flip, unsigned stale_frames = 3);

/* How a phase consumes the mouse. Absolute phases read the cursor as their main
 * pointer; Relative phases read movement as stick input. The host cursor stays
 * free in both cases, so the game's sprite always follows it. */
enum class PointerMode { Relative, Absolute };
PointerMode pointer_mode_for(GameInputContext context);

/* Latest absolute pointer position in the title's internal 1280x720 space,
 * published by the input thread and consumed by the pointer hooks. */
void publish_pointer(float x, float y, bool valid, bool absolute);
bool pointer_snapshot(float *x, float *y, bool *absolute);

/* Latest pointer navigation flag: true while the mouse pointer should drive
 * menu/selection hit-testing, false after D-pad input until the mouse moves. */
void publish_pointer_nav(bool active);
bool pointer_nav_active();

/* Guest cursor draw for the frame closed by this flip. */
void publish_pointer_draw(unsigned flip);
bool pointer_drawn(unsigned flip);

/* Whether the Windows OS cursor should be shown for the current host state.
 * Hides the Windows cursor during native video playback and when J1 was drawn
 * under mouse controls; keeps it visible outside content/overlays/gamepad mode
 * and with PcControls=0, while respecting BAKUGAN_PC_OS_CURSOR ("0" / "1"). */
bool should_show_os_cursor(bool mouse_controls, bool j1_drawn, bool video_active,
                           const char *os_cursor_override);

/* Maps a window-client position inside the presented 16:9 content rect to the
 * title's internal 1280x720 space. `inside` is false outside the image. */
void content_to_pointer(double client_x, double client_y, int rect_x, int rect_y,
                        int rect_w, int rect_h, float *out_x, float *out_y, bool *inside);

/* Describes how a phase consumes the mouse: Absolute phases read the cursor as
 * their main pointer, Relative phases read movement as stick input. The host
 * cursor itself stays free in both cases. */
PointerMode pointer_mode_for(GameInputContext context);

/* Relative mouse deltas across pointer-mode changes. The first sample after a
 * switch, a focus change or a window move is reported as zero so the cursor
 * never jumps. */
class PointerTracker {
public:
    void set_mode(bool absolute);
    void reset();
    void sample(int cursor_x, int cursor_y, bool discontinuity, int &dx, int &dy);

private:
    bool have_ = false;
    bool absolute_ = false;
    int x_ = 0, y_ = 0;
};

/* Switches menu/selection hit-testing between the mouse pointer and the D-pad:
 * any D-pad press yields to the D-pad until deliberate mouse movement (>= 4 px)
 * while no D-pad key is held. */
class PointerNavSwitch {
public:
    bool active() const { return active_; }
    void reset() { active_ = true; accum_px_ = 0; }
    bool step(bool dpad_any, int dx, int dy);

private:
    bool active_ = true;
    int accum_px_ = 0;
};

/* Converts wheel notches into crisp L3 pulses with a mandatory off-gap so
 * consecutive notches always create rising edges for guest pressed checks. */
class WheelPulse {
public:
    static constexpr uint64_t kPulseMs = 80;
    static constexpr uint64_t kGapMs = 50;
    void reset() { dir_ = 0; pulse_until_ = 0; ready_at_ = 0; }
    bool ready(uint64_t now_ms) const { return now_ms >= ready_at_; }
    int step(int notches, uint64_t now_ms);

private:
    int dir_ = 0;
    uint64_t pulse_until_ = 0;
    uint64_t ready_at_ = 0;
};

/* Detects deliberate mouse shaking (rapid axis reversal) or a sharp flick so
 * Sixaxis throw/shake gestures fire without triggering on normal aiming. */
class MouseShakeDetector {
public:
    void reset();
    bool step(int dx, int dy, float dt_sec, uint64_t now_ms);

private:
    float burst_x_ = 0.0f;
    float burst_y_ = 0.0f;
    int run_x_ = 0;
    int run_y_ = 0;
    int armed_x_sign_ = 0;
    int armed_y_sign_ = 0;
    uint64_t last_move_ms_ = 0;
    uint64_t armed_x_until_ = 0;
    uint64_t armed_y_until_ = 0;
    uint64_t cooldown_until_ = 0;
};

/* Raw host state for one input tick. */
struct PcRawInput {
    bool lmb = false, rmb = false;
    bool space = false, enter = false, esc = false, backspace = false;
    bool tab = false, shift = false;
    bool q = false, e = false;
    bool key1 = false, key2 = false, key3 = false;
    bool up = false, down = false, left = false, right = false;
    int wheel = 0; /* notches since the previous tick, +up */
    bool pointer_valid = false;
    bool shake_throw = false; /* active output from MouseShakeDetector */
};

/* PS3 pad bits the scheme adds on top of the configured key bindings. */
struct PcSchemeOutput {
    std::array<float, ACTION_COUNT> values{};
    bool look_with_mouse = false;  /* drive the left stick from raw deltas */
    bool light_click = false;      /* LMB is consumed as a pad button */
    bool use_pointer = false;      /* absolute pointer is meaningful */
};

/* Short conversion helpers shared with the tests. */
unsigned pc_button_bit(const char *name);
int action_from_pc_button(unsigned bit);
const char *pc_scheme_name(GameInputContext context);
int pick_bakugan_slot(float x, float y, int count);
bool shape_radial_gamepad_stick(uint16_t raw_x, uint16_t raw_y, float deadzone,
                                float &x, float &y);

constexpr int kMaxPlayerPorts = 4;

using PortPromptStyles = std::array<std::optional<ButtonPromptStyle>, kMaxPlayerPorts>;

inline PortPromptStyles resolve_port_prompt_styles(PortPromptStyles detected,
                                                   std::optional<ButtonPromptStyle> player_one_override,
                                                   const PortPromptStyles &remote = {}) {
    for (int p = 1; p < kMaxPlayerPorts; ++p)
        if (remote[p]) detected[p] = remote[p];
    if (player_one_override)
        detected[0] = player_one_override;
    return detected;
}

// Guest battle and pause tasks update these observations under the input bridge lock.
class ButtonPromptTurn {
public:
    void update_battle_port(int port, unsigned flip);
    void update_duel_ports(int left, int right, unsigned flip);
    void update_pause(unsigned flip);
    ButtonPromptStyle detected_style(unsigned flip, const PortPromptStyles &styles,
                                     bool menu_open) const;
    std::optional<std::array<ButtonPromptStyle, 2>> duel_styles(
        unsigned flip, const PortPromptStyles &styles, bool menu_open) const;

private:
    bool pause_open(unsigned flip) const;
    int battle_port_ = -1;
    unsigned battle_flip_ = 0;
    std::optional<unsigned> pause_flip_;
    std::array<int, 2> duel_ports_{-1, -1};
    unsigned duel_flip_ = 0;
};

struct PortAssignment {
    int count = 0;
    int gamepad_count = 0;
    int keyboard_port = -1;
    std::array<int, kMaxPlayerPorts> gamepad_index{-1, -1, -1, -1};
};

// SDL instance IDs, not enumeration order, own local seats for the room lifetime.
struct RoomSeats {
    std::array<uint32_t, kMaxPlayerPorts> owners{};
    PortAssignment assign(std::span<const uint32_t> ids, bool keyboard_host, unsigned reserved);
};

PortAssignment assign_player_ports(InputMode mode, int physical_gamepads, bool pc_controls,
                                   bool mouse_script_active = false);

void apply_pc_scheme(GameInputContext context, const PcRawInput &in, PcSchemeOutput &out);

} // namespace player
