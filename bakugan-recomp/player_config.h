#pragma once
#include <array>
#include <optional>
#include <string>
#include <string_view>
#include <cstdint>
#include "graphics_config.h"

namespace player {
constexpr int ACTION_COUNT = 25;
// Version 3 is the one-time full player.ini reset for v1.5.2.
constexpr int KEYMAP_VERSION = 3;
constexpr int KEY_PREVIOUS = '1';
constexpr int KEY_NEXT = '2';
enum Action {
    SELECT,
    L3,
    R3,
    START,
    UP,
    RIGHT,
    DOWN,
    LEFT,
    L2,
    R2,
    L1,
    R1,
    TRIANGLE,
    CIRCLE,
    CROSS,
    SQUARE,
    MOTION_THROW,
    L_UP,
    L_RIGHT,
    L_DOWN,
    L_LEFT,
    R_UP,
    R_RIGHT,
    R_DOWN,
    R_LEFT
};
enum class BindingKind { None, Key, Mouse, Button, AxisPositive, AxisNegative };
struct Binding {
    BindingKind kind = BindingKind::None;
    int code = 0;
    bool operator==(const Binding &) const = default;
};
using BindingMap = std::array<Binding, ACTION_COUNT>;
enum class GamepadProfile { PlayStation, Xbox, Nintendo, Generic, Count };
enum class InputMode { Auto, KeyboardMouse, Gamepad };
enum class MotionMode { Auto, Sensors, RightStick };
enum class SixaxisProfile { Smooth, Standard, Fast, Custom };
enum class ButtonPromptStyle : int { PlayStation = 0, Xbox = 1, Nintendo = 2, KeyboardMouse = 3 };
struct Config {
    std::wstring render_resolution = L"" PS3_DEFAULT_RENDER_RESOLUTION, display_mode = L"borderless";
    std::wstring aa_mode = L"smaa", language = L"auto", ui_language = L"auto";
    std::wstring launcher_theme = L"default";
    std::wstring disabled_plugins;
    std::wstring lod_bias = L"0", grade = L"off";
    std::wstring frame_gen = bakugan::FRAME_GEN_OFF;
    std::wstring button_prompts = L"auto";
    float mouse_sensitivity = 0.5f, deadzone = 0.15f;
    float gyro_sensitivity = 1.00f, gyro_deadzone = 0.05f;
    float sixaxis_curve = 0.50f, sixaxis_smoothing = 0.45f;
    bool gyro_invert_x = false, gyro_invert_y = false;
    int aniso = 16;
    InputMode input = InputMode::Auto;
    MotionMode motion = MotionMode::Auto;
    SixaxisProfile sixaxis_profile = SixaxisProfile::Standard;
    std::string device_guid, device_serial;
    BindingMap keyboard{};
    std::array<std::optional<BindingMap>, static_cast<int>(GamepadProfile::Count)> gamepad_profiles;
    std::optional<BindingMap> legacy_gamepad;
    int keymap_version = KEYMAP_VERSION;
    bool mouse_look = true, mouse_left_cross = true;
    /* Native PC control scheme: per-phase keyboard/mouse routing plus the Wii
     * pointer. Off restores the pre-scheme pad-only behaviour. */
    bool pc_controls = false;
    bool toggle_steer_rolling = false;
    bool hd_textures = true;
    int card_style = 0; // 0 original, 1 anime, 2 HD
    bool ds_music = false;
    bool online_multiplayer = false;
    bool white_naga = true;
    bool extra_players = true;
    bool female_mc = false;
    std::wstring seen_mod_ids;
    bool skip_intro = false;
    std::wstring game_path;
    std::wstring challenge_mode = L"normal";
    uint32_t challenge_seed = 0;
};
void apply_sixaxis_profile(Config &config, SixaxisProfile profile);
const wchar_t *action_name(int action, bool english = false);
Config defaults();
const BindingMap &default_gamepad_bindings();
const BindingMap &gamepad_bindings(const Config &config, GamepadProfile profile, bool use_legacy = false);
bool has_input_overrides(const Config& config);
std::wstring data_root();
std::wstring card_pack(int style);
std::wstring female_mc_pack(const std::wstring &profile, bool ntscu);
std::wstring pal_pack(const std::wstring &profile, std::string_view kind);
bool save_data_root(const std::wstring &dir, std::wstring *error = nullptr);
std::wstring config_path();
bool load(Config &config, const std::wstring &path, std::wstring *error = nullptr, bool migrate = true);
bool save(const Config &config, const std::wstring &path, std::wstring *error = nullptr);
std::wstring binding_name(Binding binding, bool english = false);
std::wstring binding_text(Binding binding);
bool parse_binding(const std::wstring &text, Binding &binding);
std::wstring resolve_frame_gen(const Config &config);
std::wstring normalize_button_prompts(const std::wstring &value, const std::wstring &fallback = L"auto");
std::wstring resolve_button_prompts(const Config &config);
ButtonPromptStyle resolve_prompt_style(const std::wstring &setting, ButtonPromptStyle detected);
const char *prompt_style_name(ButtonPromptStyle style);
void apply_environment(const Config &config, const std::wstring &path, bool pal = true);
} // namespace player
