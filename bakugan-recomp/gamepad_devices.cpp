#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#define SDL_MAIN_HANDLED
#include <windows.h>
#include <SDL3/SDL_main.h>
#include "gamepad_devices.h"
#include "input_model.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string_view>
#include <unordered_set>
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
static void load_optional_controller_db() {
    char exe[MAX_PATH]{};
    DWORD n = GetModuleFileNameA(nullptr, exe, MAX_PATH);
    if (n == 0 || n >= MAX_PATH)
        return;
    std::string dir(exe, n);
    const size_t slash = dir.find_last_of("\\/");
    if (slash == std::string::npos)
        return;
    dir.resize(slash + 1);
    const std::string db = dir + "gamecontrollerdb.txt";
    if (GetFileAttributesA(db.c_str()) != INVALID_FILE_ATTRIBUTES) {
        const int added = SDL_AddGamepadMappingsFromFile(db.c_str());
        if (added > 0)
            fprintf(stderr, "[input] loaded %d mappings from gamecontrollerdb.txt\n", added);
    }
}

static void ensure_unmapped_joysticks_mapped() {
    static std::unordered_set<std::string> attempted_guids;
    int joy_count = 0;
    SDL_JoystickID *jids = SDL_GetJoysticks(&joy_count);
    for (int i = 0; jids && i < joy_count; ++i) {
        const SDL_JoystickID jid = jids[i];
        if (SDL_IsGamepad(jid))
            continue;
        char guid_buf[64]{};
        SDL_GUIDToString(SDL_GetJoystickGUIDForID(jid), guid_buf, sizeof guid_buf);
        if (!guid_buf[0] || !attempted_guids.insert(guid_buf).second)
            continue;
        const char *raw_name = SDL_GetJoystickNameForID(jid);
        std::string safe_name = (raw_name && raw_name[0]) ? raw_name : "Generic USB Controller";
        for (char &ch : safe_name) {
            if (ch == ',' || ch == '\r' || ch == '\n')
                ch = ' ';
        }
        const std::string mapping =
            std::string(guid_buf) + "," + safe_name +
            ",platform:Windows,a:b0,b:b1,x:b2,y:b3,leftshoulder:b4,rightshoulder:b5,"
            "back:b6,start:b7,leftstick:b8,rightstick:b9,"
            "dpup:h0.1,dpright:h0.2,dpdown:h0.4,dpleft:h0.8,"
            "leftx:a0,lefty:a1,rightx:a2,righty:a3,lefttrigger:a4,righttrigger:a5,";
        const int rc = SDL_AddGamepadMapping(mapping.c_str());
        fprintf(stderr, "[input] fallback mapping for unmapped joystick '%s' guid=%s rc=%d\n",
                safe_name.c_str(), guid_buf, rc);
    }
    SDL_free(jids);
}

bool Gamepads::init(std::string &error, GamepadProfile only) {
    filter = only;
    if (initialized) {
        refresh();
        return true;
    }
    SDL_SetMainReady();
    /* There is no SDL video window. The owner separately filters host focus. */
    SDL_SetHintWithPriority(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1", SDL_HINT_DEFAULT);
    SDL_SetHintWithPriority(SDL_HINT_JOYSTICK_THREAD, "1", SDL_HINT_DEFAULT);
    SDL_SetHintWithPriority(SDL_HINT_JOYSTICK_ENHANCED_REPORTS, "1", SDL_HINT_DEFAULT);
    SDL_SetHintWithPriority(SDL_HINT_JOYSTICK_HIDAPI, "1", SDL_HINT_DEFAULT);
    SDL_SetHintWithPriority(SDL_HINT_JOYSTICK_HIDAPI_PS3, "1", SDL_HINT_DEFAULT);
    SDL_SetHintWithPriority(SDL_HINT_JOYSTICK_HIDAPI_PS4, "1", SDL_HINT_DEFAULT);
    SDL_SetHintWithPriority(SDL_HINT_JOYSTICK_HIDAPI_PS5, "1", SDL_HINT_DEFAULT);
    SDL_SetHintWithPriority(SDL_HINT_JOYSTICK_HIDAPI_SWITCH, "1", SDL_HINT_DEFAULT);
    SDL_SetHintWithPriority(SDL_HINT_JOYSTICK_HIDAPI_GAMECUBE, "1", SDL_HINT_DEFAULT);
    SDL_SetHintWithPriority(SDL_HINT_JOYSTICK_RAWINPUT, "1", SDL_HINT_DEFAULT);
    SDL_SetHintWithPriority(SDL_HINT_JOYSTICK_DIRECTINPUT, "1", SDL_HINT_DEFAULT);
    SDL_SetHintWithPriority(SDL_HINT_XINPUT_ENABLED, "1", SDL_HINT_DEFAULT);
    SDL_SetHintWithPriority(SDL_HINT_JOYSTICK_WGI, "1", SDL_HINT_DEFAULT);
    if (!SDL_InitSubSystem(SDL_INIT_GAMEPAD | SDL_INIT_JOYSTICK)) {
        error = SDL_GetError();
        return false;
    }
    initialized = true;
    SDL_SetGamepadEventsEnabled(false);
    SDL_SetJoystickEventsEnabled(false);
    load_optional_controller_db();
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
static SDL_GamepadType detected_gamepad_type(SDL_Gamepad *handle) {
    const auto type = SDL_GetGamepadType(handle);
    if (type == SDL_GAMEPAD_TYPE_UNKNOWN || type == SDL_GAMEPAD_TYPE_STANDARD) {
        const auto real_type = SDL_GetRealGamepadType(handle);
        if (real_type != SDL_GAMEPAD_TYPE_UNKNOWN)
            return real_type;
    }
    return type;
}

static bool is_gamecube_name(const char *name) {
    if (!name)
        return false;
    // Treat separators such as spaces, dashes and underscores alike.
    std::string words = " ";
    for (const unsigned char c : std::string_view(name)) {
        if (SDL_isalnum(c))
            words += static_cast<char>(SDL_tolower(c));
        else if (words.back() != ' ')
            words += ' ';
    }
    constexpr std::string_view markers[] = {
        "gamecube", "game cube", " gc adapter", " gc controller", " gc gamepad", " gc pad",
        " gcn adapter", " gcn controller"};
    return std::any_of(std::begin(markers), std::end(markers), [&](std::string_view marker) {
        return words.find(marker) != std::string::npos;
    });
}

static bool uses_powera_core_layout(const Device &d) {
    // The GameCube-shaped PowerA also uses this VID:PID.
    return d.vendor == 0x20d6 && d.product == 0xa711 && d.type == SDL_GAMEPAD_TYPE_GAMECUBE &&
           d.name == "Core (Plus) Wired Controller";
}

std::array<int, 4> gamepad_raw_face_buttons(const Device &d) {
    std::array<int, 4> raw{-1, -1, -1, -1};
    int count = 0;
    SDL_GamepadBinding **bindings = SDL_GetGamepadBindings(d.handle, &count);
    for (int i = 0; bindings && i < count; ++i) {
        const auto &binding = *bindings[i];
        if (binding.output_type != SDL_GAMEPAD_BINDTYPE_BUTTON ||
            binding.output.button < SDL_GAMEPAD_BUTTON_SOUTH || binding.output.button > SDL_GAMEPAD_BUTTON_NORTH)
            continue;
        auto &source = raw[binding.output.button - SDL_GAMEPAD_BUTTON_SOUTH];
        source = source == -1 && binding.input_type == SDL_GAMEPAD_BINDTYPE_BUTTON ? binding.input.button : -2;
    }
    SDL_free(bindings);
    return raw;
}

static void refresh_gamepad_layout(Device &d) {
    d.type = detected_gamepad_type(d.handle);
    d.face_sources = face_buttons;
    // SDL's stock HIDAPI map for the Core Plus uses the shared GameCube PID.
    // Its raw SDL button numbers for bottom/right/left/top are 1/0/3/2.
    // Match the stock sources so a corrected SDL mapping is used as-is.
    if (uses_powera_core_layout(d) && gamepad_raw_face_buttons(d) == std::array{0, 2, 1, 3}) {
        d.face_sources = {SDL_GAMEPAD_BUTTON_WEST, SDL_GAMEPAD_BUTTON_SOUTH,
                          SDL_GAMEPAD_BUTTON_NORTH, SDL_GAMEPAD_BUTTON_EAST};
    }
}

bool gamepad_button_down(const Device &d, SDL_GamepadButton position) {
    if (position >= SDL_GAMEPAD_BUTTON_SOUTH && position <= SDL_GAMEPAD_BUTTON_NORTH)
        position = d.face_sources[position - SDL_GAMEPAD_BUTTON_SOUTH];
    return SDL_GetGamepadButton(d.handle, position);
}

void Gamepads::refresh() {
    if (!initialized)
        return;
    static std::unordered_set<SDL_JoystickID> logged_open_failures;
    SDL_UpdateJoysticks();
    ensure_unmapped_joysticks_mapped();
    SDL_UpdateGamepads();
    int count = 0;
    SDL_JoystickID *ids = SDL_GetGamepads(&count);
    for (auto it = items.begin(); it != items.end();) {
        const bool present = ids && std::any_of(ids, ids + count, [&](SDL_JoystickID id) {
            return id == it->id;
        });
        if (!present || !SDL_GamepadConnected(it->handle)) {
            logged_open_failures.erase(it->id);
            SDL_CloseGamepad(it->handle);
            it = items.erase(it);
        } else {
            refresh_gamepad_layout(*it);
            ++it;
        }
    }
    for (int i = 0; ids && i < count; ++i) {
        if (std::any_of(items.begin(), items.end(), [&](const Device &d) { return d.id == ids[i]; }))
            continue;
        // Filter before opening HID handles so the IPC peer owns its motors exclusively.
        if (filter != GamepadProfile::Count) {
            auto type = SDL_GetGamepadTypeForID(ids[i]);
            if (type == SDL_GAMEPAD_TYPE_UNKNOWN || type == SDL_GAMEPAD_TYPE_STANDARD)
                type = SDL_GetRealGamepadTypeForID(ids[i]);
            if (gamepad_profile_from_type(type) != filter) continue;
        }
        SDL_Gamepad *handle = SDL_OpenGamepad(ids[i]);
        if (!handle) {
            if (logged_open_failures.insert(ids[i]).second) {
                fprintf(stderr, "[input] SDL_OpenGamepad(id=%u) failed: %s\n",
                        static_cast<unsigned>(ids[i]), SDL_GetError());
            }
            continue;
        }
        logged_open_failures.erase(ids[i]);
        Device d;
        d.id = ids[i];
        d.handle = handle;
        d.vendor = SDL_GetGamepadVendor(handle);
        d.product = SDL_GetGamepadProduct(handle);
        const char *name = SDL_GetGamepadName(handle);
        d.name = name ? name : "Mando";
        d.gamecube_by_name = is_gamecube_name(name) ||
                             is_gamecube_name(SDL_GetJoystickName(SDL_GetGamepadJoystick(handle)));
        refresh_gamepad_layout(d);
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
static bool matches_preferred_device(const Config &c, const Device &d) {
    return d.guid == c.device_guid && (c.device_serial.empty() || d.serial == c.device_serial);
}
Device *Gamepads::selected(const Config &c) {
    if (c.device_guid.empty())
        return items.empty() ? nullptr : &items[0];
    for (auto &d : items)
        if (matches_preferred_device(c, d))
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
static void rearm_device_sensors(Device &d) {
    if (!d.handle)
        return;
    // SDL skips the HID subcommand when its internal enabled flag is already
    // true; toggling false -> true forces Switch Pro / HIDAPI controllers to
    // re-send EnableIMU and full-report mode after an external teardown.
    if (d.accel) {
        SDL_SetGamepadSensorEnabled(d.handle, SDL_SENSOR_ACCEL, false);
        SDL_SetGamepadSensorEnabled(d.handle, SDL_SENSOR_ACCEL, true);
    }
    if (d.gyro) {
        SDL_SetGamepadSensorEnabled(d.handle, SDL_SENSOR_GYRO, false);
        SDL_SetGamepadSensorEnabled(d.handle, SDL_SENSOR_GYRO, true);
    }
    d.sensors_enabled = (!d.accel || SDL_GamepadSensorEnabled(d.handle, SDL_SENSOR_ACCEL)) &&
                        (!d.gyro || SDL_GamepadSensorEnabled(d.handle, SDL_SENSOR_GYRO));
}
bool evaluate_device_motion_sample(Device &d, bool got_a, bool got_g,
                                   std::array<float, 3> &a, std::array<float, 3> &g,
                                   uint64_t now, bool &out_request_rearm) {
    out_request_rearm = false;
    if (!got_a)
        a = {0.0f, 9.80665f, 0.0f};
    if (!got_g)
        g = {0.0f, 0.0f, 0.0f};
    if (!(got_g || got_a) || !finite_motion(a, g))
        return false;

    const bool accel_zero = got_a && a[0] == 0.0f && a[1] == 0.0f && a[2] == 0.0f;
    const bool gyro_zero = !got_g || (g[0] == 0.0f && g[1] == 0.0f && g[2] == 0.0f);
    if (accel_zero && gyro_zero) {
        // Real gravity is ~9.81 m/s^2; exact (0,0,0) means the IMU has not
        // sent its first packet yet or was powered off in hardware.
        if (d.sensor_zero_since_ms == 0)
            d.sensor_zero_since_ms = now;
        if (now >= d.sensor_zero_since_ms && now - d.sensor_zero_since_ms >= 1000) {
            if (!d.sensor_zero_warned) {
                d.sensor_zero_warned = true;
                std::fprintf(stderr,
                             "[input] IMU on \"%s\" returned (0,0,0) for >1s; attempting sensor re-enable\n",
                             d.name.c_str());
            }
            constexpr uint32_t kMaxZeroRearmAttempts = 3;
            if (d.sensor_zero_rearm_attempts < kMaxZeroRearmAttempts &&
                (d.sensor_rearm_ms == 0 || (now >= d.sensor_rearm_ms && now - d.sensor_rearm_ms >= 1000))) {
                out_request_rearm = true;
                d.sensor_rearm_ms = now;
                ++d.sensor_zero_rearm_attempts;
            }
        }
        a = {0.0f, 9.80665f, 0.0f};
        g = {0.0f, 0.0f, 0.0f};
        return false;
    }

    d.sensor_zero_since_ms = 0;
    d.sensor_zero_warned = false;
    d.sensor_zero_rearm_attempts = 0;

    // Only advance quarantine/health counters on genuinely new sensor packets so
    // polling at 4 ms cannot amplify a single repeated Bluetooth packet into a trip.
    const bool is_new_sample = !d.sensor_has_raw_sample ||
                               a != d.prev_raw_accel || g != d.prev_raw_gyro;
    const float a_jump = d.sensor_has_raw_sample
        ? std::hypot(a[0] - d.prev_raw_accel[0], a[1] - d.prev_raw_accel[1], a[2] - d.prev_raw_accel[2])
        : 0.0f;
    d.prev_raw_accel = a;
    d.prev_raw_gyro = g;
    d.sensor_has_raw_sample = true;

    // Some third-party Bluetooth DS4 controllers emit corrupt/saturated IMU
    // packets (e.g. >2.5G or >800 deg/s while stationary). Temporarily suppress
    // bad samples during initial bring-up without permanently disabling sensors,
    // so picking up or moving a genuine controller recovers once a 1G baseline arrives.
    if (!d.sensor_verified_healthy || d.sensor_corrupt) {
        const float a_mag = std::hypot(a[0], a[1], a[2]);
        const float g_mag = std::hypot(g[0], g[1], g[2]);
        const bool bad_sample = (got_a && a_mag > 25.0f) || (got_g && g_mag > 14.0f) ||
                                (got_a && got_g && a_jump > 18.0f && g_mag > 8.0f);
        if (bad_sample) {
            if (is_new_sample) {
                d.sensor_good_samples = 0;
                if (++d.sensor_bad_samples >= 6 && !d.sensor_corrupt) {
                    d.sensor_corrupt = true;
                    std::fprintf(stderr,
                                 "[input] temporarily quarantining noisy/uncalibrated IMU on \"%s\" "
                                 "(|a|=%.1f m/s^2 |g|=%.1f rad/s); will recover on valid 1G baseline\n",
                                 d.name.c_str(), a_mag, g_mag);
                }
            }
            a = {0.0f, 9.80665f, 0.0f};
            g = {0.0f, 0.0f, 0.0f};
            return false;
        }
        if (is_new_sample &&
            (!got_a || (a_mag >= 6.0f && a_mag <= 14.0f)) && (!got_g || g_mag <= 4.0f)) {
            if (++d.sensor_good_samples >= 8) {
                if (d.sensor_corrupt) {
                    std::fprintf(stderr, "[input] IMU on \"%s\" recovered with valid 1G baseline\n",
                                 d.name.c_str());
                }
                d.sensor_corrupt = false;
                d.sensor_verified_healthy = true;
                d.sensor_bad_samples = 0;
            }
        }
        if (d.sensor_corrupt) {
            a = {0.0f, 9.80665f, 0.0f};
            g = {0.0f, 0.0f, 0.0f};
            return false;
        }
    }

    if (d.sensor_has_sample && a == d.last_accel && g == d.last_gyro) {
        if (d.sensor_stale_since_ms == 0)
            d.sensor_stale_since_ms = now;
        else if (now >= d.sensor_stale_since_ms && now - d.sensor_stale_since_ms >= 500 &&
                 (d.sensor_rearm_ms == 0 || (now >= d.sensor_rearm_ms && now - d.sensor_rearm_ms >= 1000))) {
            out_request_rearm = true;
            d.sensor_rearm_ms = now;
            d.sensor_stale_since_ms = now;
        }
    } else {
        d.last_accel = a;
        d.last_gyro = g;
        d.sensor_has_sample = true;
        d.sensor_stale_since_ms = 0;
    }
    return true;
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
    bool request_rearm = false;
    const bool ok = evaluate_device_motion_sample(*d, got_a, got_g, a, g, GetTickCount64(), request_rearm);
    if (request_rearm)
        rearm_device_sensors(*d);
    return ok;
}
void Gamepads::close(bool quit_subsystem) {
    for (auto &d : items) {
        if (d.handle)
            SDL_RumbleGamepad(d.handle, 0, 0, 0);
        SDL_CloseGamepad(d.handle);
    }
    items.clear();
    if (initialized && quit_subsystem)
        SDL_QuitSubSystem(SDL_INIT_GAMEPAD | SDL_INIT_JOYSTICK);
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
static float gamepad_binding_strength(Binding binding, const Device &device, float deadzone) {
    if (binding.kind == BindingKind::Button)
        return gamepad_button_down(device, static_cast<SDL_GamepadButton>(binding.code)) ? 1.f : 0.f;
    return binding_strength(binding, device.handle, false, deadzone);
}
static void sample_stick_2d(const BindingMap &bindings, float deadzone, const Device &device,
                            int neg_x, int pos_x, int neg_y, int pos_y,
                            std::array<float, ACTION_COUNT> &out) {
    auto is_axis = [](Binding b) {
        return b.kind == BindingKind::AxisPositive || b.kind == BindingKind::AxisNegative;
    };
    const Binding bx0 = bindings[neg_x], bx1 = bindings[pos_x];
    const Binding by0 = bindings[neg_y], by1 = bindings[pos_y];
    if (is_axis(bx0) && is_axis(bx1) && is_axis(by0) && is_axis(by1)) {
        float sx = 0.f, sy = 0.f;
        const float x = raw_axis_component(bx1, device.handle) - raw_axis_component(bx0, device.handle);
        const float y = raw_axis_component(by1, device.handle) - raw_axis_component(by0, device.handle);
        if (neg_x == L_LEFT)
            shape_aim_stick(x, y, deadzone, sx, sy);
        else
            shape_stick_2d(x, y, deadzone, sx, sy);
        out[neg_x] = std::max(0.f, -sx);
        out[pos_x] = std::max(0.f, sx);
        out[neg_y] = std::max(0.f, -sy);
        out[pos_y] = std::max(0.f, sy);
        return;
    }
    for (int a : {neg_x, pos_x, neg_y, pos_y})
        out[a] = gamepad_binding_strength(bindings[a], device, deadzone);
}
void read_gamepad_actions(const Config &config, const Device &device, int port,
                          std::array<float, ACTION_COUNT> &out) {
    out.fill(0.f);
    if (!device.handle)
        return;
    const auto &bindings = gamepad_bindings_for_device(config, device, port);
    for (int i = 0; i < L_UP; ++i) {
        float dz = (i == L2 || i == R2) ? 0.0f : config.deadzone;
        out[i] = gamepad_binding_strength(bindings[i], device, dz);
    }
    sample_stick_2d(bindings, config.deadzone, device, L_LEFT, L_RIGHT, L_UP, L_DOWN, out);
    sample_stick_2d(bindings, config.deadzone, device, R_LEFT, R_RIGHT, R_UP, R_DOWN, out);
}
void read_shake_stick(const Config &config, const Device &device, int port, float &x, float &y) {
    x = 0.f;
    y = 0.f;
    if (!device.handle)
        return;
    // Only a drift guard: the Sixaxis shake substitute must see every movement,
    // while the deadzoned values keep driving the pad's right stick and tilt.
    constexpr float kDriftDeadzone = 0.03f;
    const auto &bindings = gamepad_bindings_for_device(config, device, port);
    const auto strength = [&](int action) {
        return gamepad_binding_strength(bindings[action], device, kDriftDeadzone);
    };
    x = strength(R_RIGHT) - strength(R_LEFT);
    y = strength(R_DOWN) - strength(R_UP);
}
GamepadProfile gamepad_profile_from_type(SDL_GamepadType type) {
    switch (type) {
    case SDL_GAMEPAD_TYPE_XBOX360:
    case SDL_GAMEPAD_TYPE_XBOXONE:
        return GamepadProfile::Xbox;
    case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_PRO:
    case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_LEFT:
    case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_RIGHT:
    case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_PAIR:
    case SDL_GAMEPAD_TYPE_GAMECUBE:
        return GamepadProfile::Nintendo;
    case SDL_GAMEPAD_TYPE_PS3:
    case SDL_GAMEPAD_TYPE_PS4:
    case SDL_GAMEPAD_TYPE_PS5:
        return GamepadProfile::PlayStation;
    default:
        return GamepadProfile::Generic;
    }
}
const BindingMap &gamepad_bindings_for_device(const Config &config, const Device &device, int port) {
    // Older INIs have no family information. Preserve the map for the preferred P1 device.
    const bool use_legacy = port == 0 &&
        (config.device_guid.empty() || matches_preferred_device(config, device));
    return gamepad_bindings(config, gamepad_profile_for_device(device), use_legacy);
}
GamepadProfile gamepad_profile_for_device(const Device &device) {
    if (device.gamecube_by_name)
        return GamepadProfile::Nintendo;
    return gamepad_profile_from_type(device.type);
}
const char *gamepad_profile_name(GamepadProfile profile) {
    switch (profile) {
    case GamepadProfile::PlayStation: return "PlayStation";
    case GamepadProfile::Xbox:        return "Xbox";
    case GamepadProfile::Nintendo:    return "Nintendo";
    default:                         return "Generic";
    }
}
ButtonPromptStyle prompt_style_for_gamepad_profile(GamepadProfile profile) {
    switch (profile) {
    case GamepadProfile::Xbox:
    case GamepadProfile::Generic:
        return ButtonPromptStyle::Xbox;
    case GamepadProfile::Nintendo:
        return ButtonPromptStyle::Nintendo;
    default:
        return ButtonPromptStyle::PlayStation;
    }
}
} // namespace player
