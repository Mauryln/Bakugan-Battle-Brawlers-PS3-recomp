#pragma once
#include <SDL3/SDL.h>
#include "player_config.h"
#include <vector>
#include <array>
#include <string>
namespace player {
constexpr std::array<SDL_GamepadButton, 4> face_buttons{
    SDL_GAMEPAD_BUTTON_SOUTH, SDL_GAMEPAD_BUTTON_EAST, SDL_GAMEPAD_BUTTON_WEST, SDL_GAMEPAD_BUTTON_NORTH};

struct Device {
    SDL_JoystickID id = 0;
    SDL_Gamepad *handle = nullptr;
    SDL_GamepadType type = SDL_GAMEPAD_TYPE_UNKNOWN;
    Uint16 vendor = 0, product = 0;
    std::string name, guid, serial;
    bool gamecube_by_name = false;
    bool gyro = false, accel = false, sensors_enabled = false, rumble = false;
    std::array<SDL_GamepadButton, 4> face_sources = face_buttons;
    std::array<float, 3> last_accel{0.0f, 0.0f, 0.0f};
    std::array<float, 3> last_gyro{0.0f, 0.0f, 0.0f};
    uint64_t sensor_stale_since_ms = 0;
    uint64_t sensor_rearm_ms = 0;
    uint32_t sensor_bad_samples = 0;
    uint32_t sensor_good_samples = 0;
    bool sensor_has_sample = false;
    bool sensor_verified_healthy = false;
    bool sensor_corrupt = false;
};
class Gamepads {
    bool initialized = false;
    GamepadProfile filter = GamepadProfile::Count;
    std::vector<Device> items;

  public:
    bool init(std::string &error, GamepadProfile only = GamepadProfile::Count);
    void refresh();
    void close(bool quit_subsystem);
    const std::vector<Device> &devices() const { return items; }
    Device *at(size_t index) { return index < items.size() ? &items[index] : nullptr; }
    Device *selected(const Config &config);
    SDL_Gamepad *handle_by_id(SDL_JoystickID id) const;
    void stop_all_rumble();
    bool motion(Device *d, std::array<float, 3> &accel, std::array<float, 3> &gyro);
};
float binding_strength(Binding b, SDL_Gamepad *gamepad, bool keyboard, float deadzone);
bool gamepad_button_down(const Device &device, SDL_GamepadButton position);
std::array<int, 4> gamepad_raw_face_buttons(const Device &device);
void read_gamepad_actions(const Config &config, const Device &device, int port,
                          std::array<float, ACTION_COUNT> &out);
/* Raw right-stick position for the Sixaxis shake substitute in the minigames.
 * It skips the stick's deadzone and response curve so pads without a gyro can
 * shake with the same sensitivity as the mouse; the deadzoned values keep
 * driving the reported right stick and the tilt. */
void read_shake_stick(const Config &config, const Device &device, int port, float &x, float &y);
GamepadProfile gamepad_profile_from_type(SDL_GamepadType type);
GamepadProfile gamepad_profile_for_device(const Device &device);
const char *gamepad_profile_name(GamepadProfile profile);
const BindingMap &gamepad_bindings_for_device(const Config &config, const Device &device, int port);
ButtonPromptStyle prompt_style_for_gamepad_profile(GamepadProfile profile);
std::wstring utf8_wide(const std::string &value);
} // namespace player
