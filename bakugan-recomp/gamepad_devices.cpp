#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#define SDL_MAIN_HANDLED
#include <windows.h>
#include <SDL3/SDL_main.h>
#include "gamepad_devices.h"
#include "input_model.h"
#include <algorithm>
#include <cmath>
namespace player {
std::wstring utf8_wide(const std::string &s) {
    if (s.empty())
        return {};
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
    std::wstring w(n, L' ');
    if (n)
        MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), n);
    return w;
}
bool Gamepads::init(std::string &error) {
    SDL_SetMainReady();
    /* There is no SDL video window. The owner separately filters host focus. */
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    SDL_SetHint(SDL_HINT_JOYSTICK_THREAD, "1");
    if (!SDL_Init(SDL_INIT_GAMEPAD)) {
        error = SDL_GetError();
        return false;
    }
    initialized = true;
    SDL_SetGamepadEventsEnabled(false);
    refresh();
    return true;
}
static bool enable_device_sensors(Device &d) {
    if (!d.gyro && !d.accel)
        return false;
    bool accel = !d.accel || SDL_GamepadSensorEnabled(d.handle, SDL_SENSOR_ACCEL) ||
                 SDL_SetGamepadSensorEnabled(d.handle, SDL_SENSOR_ACCEL, true);
    bool gyro = !d.gyro || SDL_GamepadSensorEnabled(d.handle, SDL_SENSOR_GYRO) ||
                SDL_SetGamepadSensorEnabled(d.handle, SDL_SENSOR_GYRO, true);
    if (!((d.accel && accel) || (d.gyro && gyro)))
        return false;
    d.sensors_enabled = accel && gyro;
    return true;
}
void Gamepads::refresh() {
    if (!initialized)
        return;
    SDL_UpdateGamepads();
    int count = 0;
    SDL_JoystickID *ids = SDL_GetGamepads(&count);
    for (auto it = items.begin(); it != items.end();) {
        const bool present = ids && std::any_of(ids, ids + count, [&](SDL_JoystickID id) {
            return id == it->id;
        });
        if (!present || !SDL_GamepadConnected(it->handle)) {
            SDL_CloseGamepad(it->handle);
            it = items.erase(it);
        } else {
            ++it;
        }
    }
    for (int i = 0; ids && i < count; ++i) {
        if (std::any_of(items.begin(), items.end(), [&](const Device &d) { return d.id == ids[i]; }))
            continue;
        SDL_Gamepad *handle = SDL_OpenGamepad(ids[i]);
        if (!handle)
            continue;
        Device d;
        d.id = ids[i];
        d.handle = handle;
        SDL_GamepadType gp_type = SDL_GetGamepadType(handle);
        if (gp_type == SDL_GAMEPAD_TYPE_UNKNOWN || gp_type == SDL_GAMEPAD_TYPE_STANDARD) {
            SDL_GamepadType real_type = SDL_GetRealGamepadType(handle);
            if (real_type != SDL_GAMEPAD_TYPE_UNKNOWN)
                gp_type = real_type;
        }
        d.type = gp_type;
        const char *name = SDL_GetGamepadName(handle);
        d.name = name ? name : "Mando";
        const char *serial = SDL_GetGamepadSerial(handle);
        d.serial = serial ? serial : "";
        char guid[64];
        SDL_GUIDToString(SDL_GetGamepadGUIDForID(ids[i]), guid, sizeof guid);
        d.guid = guid;
        d.gyro = SDL_GamepadHasSensor(handle, SDL_SENSOR_GYRO);
        d.accel = SDL_GamepadHasSensor(handle, SDL_SENSOR_ACCEL);
        d.rumble = SDL_GetBooleanProperty(SDL_GetGamepadProperties(handle),
                                          SDL_PROP_GAMEPAD_CAP_RUMBLE_BOOLEAN, false);
        enable_device_sensors(d);
        items.push_back(d);
    }
    SDL_free(ids);
}
Device *Gamepads::selected(const Config &c) {
    if (c.device_guid.empty())
        return items.empty() ? nullptr : &items[0];
    for (auto &d : items)
        if (d.guid == c.device_guid && (c.device_serial.empty() || d.serial == c.device_serial))
            return &d;
    return nullptr; // A different controller must not silently receive this mapping.
}
SDL_Gamepad *Gamepads::handle_by_id(SDL_JoystickID id) const {
    if (!id)
        return nullptr;
    for (const auto &d : items)
        if (d.id == id)
            return d.handle;
    return nullptr;
}
void Gamepads::stop_all_rumble() {
    for (const auto &d : items)
        if (d.handle)
            SDL_RumbleGamepad(d.handle, 0, 0, 0);
}
bool Gamepads::motion(Device *d, std::array<float, 3> &a, std::array<float, 3> &g) {
    a = {0.0f, 9.80665f, 0.0f};
    g = {0.0f, 0.0f, 0.0f};
    if (!d || (!d->gyro && !d->accel))
        return false;
    if (!d->sensors_enabled && !enable_device_sensors(*d))
        return false;
    bool got_a = d->accel && SDL_GetGamepadSensorData(d->handle, SDL_SENSOR_ACCEL, a.data(), 3);
    bool got_g = d->gyro && SDL_GetGamepadSensorData(d->handle, SDL_SENSOR_GYRO, g.data(), 3);
    if (!got_a)
        a = {0.0f, 9.80665f, 0.0f};
    if (!got_g)
        g = {0.0f, 0.0f, 0.0f};
    return (got_g || got_a) && finite_motion(a, g);
}
void Gamepads::close(bool quit_subsystem) {
    for (auto &d : items) {
        if (d.handle)
            SDL_RumbleGamepad(d.handle, 0, 0, 0);
        SDL_CloseGamepad(d.handle);
    }
    items.clear();
    if (initialized && quit_subsystem)
        SDL_QuitSubSystem(SDL_INIT_GAMEPAD);
    initialized = false;
}
float binding_strength(Binding b, SDL_Gamepad *pad, bool keyboard, float deadzone) {
#ifdef BAKUGAN_LAUNCHER_BUILD
    auto key_down = [](int code) { return (GetKeyState(code) & 0x8000) != 0; };
#else
    auto key_down = [](int code) { return (GetAsyncKeyState(code) & 0x8000) != 0; };
#endif
    if (b.kind == BindingKind::Key)
        return keyboard && key_down(b.code) ? 1.f : 0.f;
    if (b.kind == BindingKind::Mouse) {
        const int vk[] = {0, VK_LBUTTON, VK_MBUTTON, VK_RBUTTON, VK_XBUTTON1, VK_XBUTTON2};
        return keyboard && b.code > 0 && b.code < 6 && key_down(vk[b.code]) ? 1.f : 0.f;
    }
    if (!pad)
        return 0;
    if (b.kind == BindingKind::Button)
        return SDL_GetGamepadButton(pad, (SDL_GamepadButton)b.code) ? 1.f : 0.f;
    if (b.kind != BindingKind::AxisPositive && b.kind != BindingKind::AxisNegative)
        return 0;
    int raw = SDL_GetGamepadAxis(pad, (SDL_GamepadAxis)b.code);
    float value = b.kind == BindingKind::AxisNegative ? -(float)raw / 32768.f : (float)raw / 32767.f;
    bool is_trigger = (b.code == SDL_GAMEPAD_AXIS_LEFT_TRIGGER || b.code == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER);
    float dz = is_trigger ? 0.0f : std::clamp(deadzone, 0.0f, 0.95f);
    return std::clamp((value - dz) / (1.f - dz), 0.f, 1.f);
}
static float raw_axis_component(Binding b, SDL_Gamepad *pad) {
    int raw = SDL_GetGamepadAxis(pad, (SDL_GamepadAxis)b.code);
    float value = b.kind == BindingKind::AxisNegative ? -(float)raw / 32768.f : (float)raw / 32767.f;
    return std::clamp(value, 0.f, 1.f);
}
static void sample_stick_2d(const Config &config, SDL_Gamepad *pad,
                            int neg_x, int pos_x, int neg_y, int pos_y,
                            std::array<float, ACTION_COUNT> &out) {
    auto is_axis = [](Binding b) {
        return b.kind == BindingKind::AxisPositive || b.kind == BindingKind::AxisNegative;
    };
    const Binding bx0 = config.gamepad[neg_x], bx1 = config.gamepad[pos_x];
    const Binding by0 = config.gamepad[neg_y], by1 = config.gamepad[pos_y];
    if (is_axis(bx0) && is_axis(bx1) && is_axis(by0) && is_axis(by1)) {
        float sx = 0.f, sy = 0.f;
        const float x = raw_axis_component(bx1, pad) - raw_axis_component(bx0, pad);
        const float y = raw_axis_component(by1, pad) - raw_axis_component(by0, pad);
        if (neg_x == L_LEFT)
            shape_aim_stick(x, y, config.deadzone, sx, sy);
        else
            shape_stick_2d(x, y, config.deadzone, sx, sy);
        out[neg_x] = std::max(0.f, -sx);
        out[pos_x] = std::max(0.f, sx);
        out[neg_y] = std::max(0.f, -sy);
        out[pos_y] = std::max(0.f, sy);
        return;
    }
    for (int a : {neg_x, pos_x, neg_y, pos_y})
        out[a] = binding_strength(config.gamepad[a], pad, false, config.deadzone);
}
void read_gamepad_actions(const Config &config, SDL_Gamepad *pad, std::array<float, ACTION_COUNT> &out) {
    out.fill(0.f);
    if (!pad)
        return;
    for (int i = 0; i < L_UP; ++i) {
        float dz = (i == L2 || i == R2) ? 0.0f : config.deadzone;
        out[i] = binding_strength(config.gamepad[i], pad, false, dz);
    }
    sample_stick_2d(config, pad, L_LEFT, L_RIGHT, L_UP, L_DOWN, out);
    sample_stick_2d(config, pad, R_LEFT, R_RIGHT, R_UP, R_DOWN, out);
}
ButtonPromptStyle prompt_style_from_gamepad_type(SDL_GamepadType type) {
    switch (type) {
    case SDL_GAMEPAD_TYPE_XBOX360:
    case SDL_GAMEPAD_TYPE_XBOXONE:
        return ButtonPromptStyle::Xbox;
    case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_PRO:
    case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_LEFT:
    case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_RIGHT:
    case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_PAIR:
    case SDL_GAMEPAD_TYPE_GAMECUBE:
        return ButtonPromptStyle::Nintendo;
    case SDL_GAMEPAD_TYPE_PS3:
    case SDL_GAMEPAD_TYPE_PS4:
    case SDL_GAMEPAD_TYPE_PS5:
    default:
        return ButtonPromptStyle::PlayStation;
    }
}
} // namespace player
