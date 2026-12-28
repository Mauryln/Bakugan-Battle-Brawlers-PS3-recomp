#include "libs/input/cellPad.h"
#include "include/ps3emu/host_input.h"
#include "include/ps3emu/endian.h"
#include "../../bakugan-recomp/gamepad_devices.h"
#include "../../bakugan-recomp/input_context.h"
#include "../../bakugan-recomp/input_model.h"
#include "../../bakugan-recomp/input_profile_client.h"
#include <array>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <thread>
#include <process.h>
#include "../../bakugan-recomp/online_input_ipc.h"
static std::array<unsigned char, 65536> guest{};
extern "C" {
uint8_t *vm_base = guest.data();
uint32_t g_ww_lo = 0xFFFFFFFFu, g_ww_hi = 0;
int g_resv_store_active = 0;
u32 cellGcm_flip_request_count(void) { return 0; }
void ppu_resv_break_store(uint64_t) {}
void ps3_ww_report_inline(uint32_t, uint64_t, int) {}
int spu_coh_is_reserved(uint32_t) { return 0; }
void spu_lockline_lock() {}
void spu_lockline_unlock() {}
void spu_coh_notify_write(uint32_t) {}
s32 cellPadGetInfo(CellPadInfo2* info);
}
static std::array<ps3_host_pad_report, 5> snapshots;
static std::array<bool, 5> snapshot_connected{true, false, false, false, false};
static online::Room room;
static int provide(u32 port, ps3_host_pad_report *out, void *) {
    if (room.owns(port)) {
        *out = room.servers[port].snapshot().report;
        return 1;
    }
    if (port >= snapshot_connected.size() || !snapshot_connected[port])
        return 0;
    *out = snapshots[port];
    return 1;
}
struct ActuatorLog {
    u16 lo = 0;
    u16 hi = 0;
    int calls = 0;
};
static std::array<ActuatorLog, CELL_PAD_MAX_PORT_NUM> act_logs;
static int record_actuator(u32 port, u16 lo, u16 hi, void *) {
    if (room.actuator_sink(port, lo, hi)) return 1;
    if (port >= act_logs.size())
        return 0;
    act_logs[port].lo = lo;
    act_logs[port].hi = hi;
    act_logs[port].calls++;
    return 1;
}

static bool test_sdl_profiles() {
    using namespace player;
    Gamepads pads;
    std::string error;
    if (!pads.init(error)) {
        std::fprintf(stderr, "SDL virtual controller initialization: %s\n", error.c_str());
        return false;
    }
    std::array<SDL_JoystickID, 3> ids{};
    auto attach = [&](int port, const char *name, SDL_GamepadType type, const char *mapping,
                      Uint16 vendor = 0, Uint16 product = 0, const char *mapping_name = nullptr) -> Device * {
        SDL_VirtualJoystickDesc desc{};
        SDL_INIT_INTERFACE(&desc);
        desc.type = SDL_JOYSTICK_TYPE_GAMEPAD;
        desc.nbuttons = 4;
        desc.naxes = 2;
        desc.name = name;
        desc.vendor_id = vendor;
        desc.product_id = product;
        const auto id = ids[port] = SDL_AttachVirtualJoystick(&desc);
        if (!id) {
            std::fprintf(stderr, "%s attach: %s\n", name, SDL_GetError());
            return nullptr;
        }
        char guid[64];
        SDL_GUIDToString(SDL_GetJoystickGUIDForID(id), guid, sizeof guid);
        const std::string sdl_mapping = std::string(guid) + "," + (mapping_name ? mapping_name : name) + "," + mapping +
            ",type:" + SDL_GetGamepadStringForType(type) + ",";
        if (!SDL_SetGamepadMapping(id, sdl_mapping.c_str())) {
            std::fprintf(stderr, "%s mapping: %s\n", name, SDL_GetError());
            return nullptr;
        }
        snapshot_connected[port] = true;
        pads.refresh();
        for (size_t i = 0; i < pads.devices().size(); ++i) {
            auto *device = pads.at(i);
            if (device->id == id) {
                if (device->type == type)
                    return device;
                std::fprintf(stderr, "%s type: got %d, expected %d\n", name, device->type, type);
                return nullptr;
            }
        }
        std::fprintf(stderr, "%s not found after refresh: %s\n", name, SDL_GetError());
        return nullptr;
    };

    Config config = defaults();
    config.button_prompts = L"xbox";
    auto xbox = default_gamepad_bindings();
    xbox[TRIANGLE] = {BindingKind::Button, SDL_GAMEPAD_BUTTON_EAST};
    xbox[CIRCLE] = {};
    config.gamepad_profiles[static_cast<int>(GamepadProfile::Xbox)] = xbox;
    auto generic = default_gamepad_bindings();
    generic[SQUARE] = {BindingKind::Button, SDL_GAMEPAD_BUTTON_SOUTH};
    generic[CROSS] = {};
    config.gamepad_profiles[static_cast<int>(GamepadProfile::Generic)] = generic;

    auto check_button = [&](int port, int raw_button, SDL_GamepadButtonLabel label, u16 expected) {
        auto *pad = pads.handle_by_id(ids[port]);
        auto *stick = SDL_GetGamepadJoystick(pad);
        for (int i = 0; i < 4; ++i)
            if (!SDL_SetJoystickVirtualButton(stick, i, i == raw_button)) {
                std::fprintf(stderr, "P%d virtual input: %s\n", port + 1, SDL_GetError());
                return false;
            }
        SDL_UpdateGamepads();
        std::array<float, ACTION_COUNT> values{};
        for (const auto &device : pads.devices()) {
            if (device.id == ids[port])
                read_gamepad_actions(config, device, port, values);
        }
        if (label != SDL_GAMEPAD_BUTTON_LABEL_UNKNOWN) {
            bool physical_label_matches = false;
            for (const auto face : face_buttons)
                if (SDL_GetGamepadButton(pad, face) && SDL_GetGamepadButtonLabel(pad, face) == label)
                    physical_label_matches = true;
            if (!physical_label_matches) {
                std::fprintf(stderr, "P%d raw button %d did not report SDL label %d\n", port + 1, raw_button, label);
                return false;
            }
        }
        SixaxisState sixaxis{};
        MotionPulse pulse{};
        const auto report = make_gamepad_report(values, config, false, {}, {}, 0.004f, 0, sixaxis, pulse);
        snapshots[port].buttons = report.buttons;
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
        if (cellPadGetData(port, (CellPadData *)0x100) != CELL_OK) {
            std::fprintf(stderr, "P%d cellPadGetData failed\n", port + 1);
            return false;
        }
        const auto *data = (const CellPadData *)(guest.data() + 0x100);
        constexpr u16 faces = CELL_PAD_CTRL_CROSS | CELL_PAD_CTRL_CIRCLE |
                              CELL_PAD_CTRL_SQUARE | CELL_PAD_CTRL_TRIANGLE;
        const u16 actual = (ps3_bswap16(data->button[CELL_PAD_BTN_OFFSET_DIGITAL2]) << 8) & faces;
        if (actual != expected)
            std::fprintf(stderr, "P%d raw button %d: got 0x%02x, expected 0x%02x\n",
                         port + 1, raw_button, actual, expected);
        return actual == expected;
    };

    snapshots = {};
    snapshot_connected = {};
    const bool initialized = cellPadInit(7) == CELL_OK;
    const bool ok = initialized && [&] {
        const auto *p1 = attach(0, "Virtual Xbox", SDL_GAMEPAD_TYPE_XBOXONE, "a:b0,b:b1,x:b2,y:b3");
        if (!p1 || gamepad_profile_for_device(*p1) != GamepadProfile::Xbox)
            return false;
        const auto p1_style = prompt_style_for_gamepad_profile(gamepad_profile_for_device(*p1));
        // Switch raw indices follow its printed labels A, B, X, Y. SDL maps by position.
        const auto *p2 = attach(1, "Virtual Switch", SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_PRO, "a:b1,b:b0,x:b3,y:b2");
        if (!p2)
            return false;
        const auto styles = resolve_port_prompt_styles(
            {p1_style, prompt_style_for_gamepad_profile(gamepad_profile_for_device(*p2))},
            resolve_prompt_style(config.button_prompts, p1_style));
        if (styles[0] != ButtonPromptStyle::Xbox || styles[1] != ButtonPromptStyle::Nintendo)
            return false;
        if (!check_button(0, 1, SDL_GAMEPAD_BUTTON_LABEL_B, CELL_PAD_CTRL_TRIANGLE) ||
            !check_button(1, 0, SDL_GAMEPAD_BUTTON_LABEL_A, CELL_PAD_CTRL_CIRCLE) ||
            !check_button(1, 1, SDL_GAMEPAD_BUTTON_LABEL_B, CELL_PAD_CTRL_CROSS) ||
            !check_button(1, 2, SDL_GAMEPAD_BUTTON_LABEL_X, CELL_PAD_CTRL_TRIANGLE) ||
            !check_button(1, 3, SDL_GAMEPAD_BUTTON_LABEL_Y, CELL_PAD_CTRL_SQUARE))
            return false;
        const auto *p3 = attach(2, "Virtual Generic USB", SDL_GAMEPAD_TYPE_STANDARD, "a:b0,b:b1,x:b2,y:b3");
        return p3 && gamepad_profile_for_device(*p3) == GamepadProfile::Generic &&
               check_button(2, 0, SDL_GAMEPAD_BUTTON_LABEL_UNKNOWN, CELL_PAD_CTRL_SQUARE) &&
               check_button(0, 0, SDL_GAMEPAD_BUTTON_LABEL_A, CELL_PAD_CTRL_CROSS) &&
               check_button(1, 1, SDL_GAMEPAD_BUTTON_LABEL_B, CELL_PAD_CTRL_CROSS);
    }();
    auto detach = [&](int port) {
        if (ids[port])
            SDL_DetachVirtualJoystick(ids[port]);
        ids[port] = 0;
        snapshots[port] = {};
        snapshot_connected[port] = false;
    };
    for (int port = 0; port < static_cast<int>(ids.size()); ++port)
        detach(port);

    config = defaults();
    config.button_prompts = L"nintendo";
    const bool switch_and_usb_ok = initialized && [&] {
        const auto *p1 = attach(0, "Virtual Switch Pro", SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_PRO, "a:b1,b:b0,x:b3,y:b2");
        if (!p1 || gamepad_profile_for_device(*p1) != GamepadProfile::Nintendo)
            return false;
        const auto p1_style = prompt_style_for_gamepad_profile(gamepad_profile_for_device(*p1));
        constexpr u16 expected[] = {CELL_PAD_CTRL_CROSS, CELL_PAD_CTRL_CIRCLE,
                                    CELL_PAD_CTRL_SQUARE, CELL_PAD_CTRL_TRIANGLE};
        const auto check_usb = [&](const Device *p2, const std::array<int, 4> &raw, GamepadProfile expected_profile,
                                   ButtonPromptStyle expected_icons) {
            if (!p2)
                return false;
            const auto profile = gamepad_profile_for_device(*p2);
            if (profile != expected_profile) {
                std::fprintf(stderr, "P2 %s profile: got %s, expected %s\n", p2->name.c_str(),
                             gamepad_profile_name(profile), gamepad_profile_name(expected_profile));
                return false;
            }
            const auto styles = resolve_port_prompt_styles(
                {p1_style, prompt_style_for_gamepad_profile(profile)},
                resolve_prompt_style(config.button_prompts, p1_style));
            if (styles[0] != ButtonPromptStyle::Nintendo || styles[1] != expected_icons)
                return false;
            for (size_t i = 0; i < raw.size(); ++i)
                if (!check_button(1, raw[i], SDL_GAMEPAD_BUTTON_LABEL_UNKNOWN, expected[i]))
                    return false;
            return check_button(0, 1, SDL_GAMEPAD_BUTTON_LABEL_B, CELL_PAD_CTRL_CROSS);
        };
        const auto *usb = attach(1, "Virtual Generic USB", SDL_GAMEPAD_TYPE_STANDARD, "a:b0,b:b1,x:b2,y:b3");
        if (!check_usb(usb, {0, 1, 2, 3}, GamepadProfile::Generic, ButtonPromptStyle::Xbox))
            return false;
        detach(1);
        // Stock SDL 3.4.20 HIDAPI map and a positional override for the same hardware.
        for (const char *mapping : {"a:b0,b:b2,x:b1,y:b3", "a:b1,b:b0,x:b3,y:b2"}) {
            const auto positional_mapping = std::string(mapping) + ",hint:!SDL_GAMECONTROLLER_USE_GAMECUBE_LABELS:=1";
            const auto *powera = attach(1, "Core (Plus) Wired Controller", SDL_GAMEPAD_TYPE_GAMECUBE,
                                       positional_mapping.c_str(), 0x20d6, 0xa711);
            if (!check_usb(powera, {1, 0, 3, 2}, GamepadProfile::Nintendo, ButtonPromptStyle::Nintendo))
                return false;
            detach(1);
        }
        for (const auto &[name, alias] : {std::pair{"Virtual Wired Pad", "gAmEcUbE USB pad"},
                                          std::pair{"Game Cube USB pad", "Virtual Wired Pad"},
                                          std::pair{"USB GC Adapter", "Virtual Wired Pad"},
                                          std::pair{"USB GC Controller", "Virtual Wired Pad"}}) {
            const auto *gamecube = attach(1, name, SDL_GAMEPAD_TYPE_STANDARD, "a:b0,b:b1,x:b2,y:b3", 0, 0, alias);
            if (!check_usb(gamecube, {0, 1, 2, 3}, GamepadProfile::Nintendo, ButtonPromptStyle::Nintendo))
                return false;
            detach(1);
        }
        return true;
    }();
    for (int port = 0; port < static_cast<int>(ids.size()); ++port)
        detach(port);

    auto check_pair = [&](bool identical) {
        const char *sw = "a:b1,b:b0,x:b3,y:b2,leftx:a0,lefty:a1";
        const char *ps = "a:b0,b:b1,x:b2,y:b3,leftx:a0,lefty:a1";
        if (!attach(0, "Profile local", identical ? SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_PRO : SDL_GAMEPAD_TYPE_PS4,
                    identical ? sw : ps) ||
            !attach(1, "Profile guest", SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_PRO, sw)) return false;
        Config host = defaults(), guest = defaults();
        host.deadzone = .45f;
        guest.deadzone = .06f;
        guest.gyro_invert_x = true;
        guest.gyro_sensitivity = 1.8f;
        guest.toggle_steer_rolling = true;
        auto alternative = default_gamepad_bindings();
        std::swap(alternative[CROSS], alternative[SQUARE]);
        guest.gamepad_profiles[int(GamepadProfile::Nintendo)] = alternative;
        online::Server server;
        online::Ticket ticket;
        online::Client peer;
        if (!server.start(1, 1, 1, _getpid(), ticket) || !peer.connect(ticket) ||
            !peer.attach(online::Family::Nintendo, online::Sensors) ||
            !peer.configure(input_settings(guest))) return false;
        ProfilePad model;
        for (int step = 0; step < 2; ++step) {
            for (int p = 0; p < 2; ++p) {
                auto *joystick = SDL_GetGamepadJoystick(pads.handle_by_id(ids[p]));
                // South then west on both devices. SDL raw indices differ by family.
                const int raw = p || identical ? (step ? 3 : 1) : (step ? 2 : 0);
                for (int i = 0; i < 4; ++i)
                    if (!SDL_SetJoystickVirtualButton(joystick, i, i == raw)) return false;
                if (!SDL_SetJoystickVirtualAxis(joystick, 0, 10000)) return false;
            }
            SDL_UpdateGamepads();
            ActionState local, remote;
            for (const auto &d : pads.devices()) {
                if (d.id == ids[0]) read_gamepad_actions(host, d, 0, local.values);
                if (d.id == ids[1]) sample_actions(guest, d, remote);
            }
            if (local.values[L_RIGHT] != 0 || remote.values[L_RIGHT] <= .06f) return false;
            MotionSample m;
            m.elapsed_ms = step + 1;
            if (!peer.update(remote, m)) return false;
            for (int i = 0; i < 100 && server.snapshot().profile.motion.elapsed_ms != m.elapsed_ms; ++i)
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            const auto received = server.sample();
            if (!received.ready || received.profile.actions.values != remote.values ||
                !received.profile.settings.toggle_r2 || !received.profile.settings.invert_x ||
                received.profile.settings.sensitivity != 1.8f) return false;
            const auto j2 = model.evaluate(received.profile, ticket.route.session, 1, .008f,
                                           10 + step * 20, false, false);
            const auto j1 = step ? CELL_PAD_CTRL_SQUARE : CELL_PAD_CTRL_CROSS;
            const auto expected = step ? CELL_PAD_CTRL_CROSS : CELL_PAD_CTRL_SQUARE;
            if (local.digital() != unsigned(j1) || j2.buttons != expected ||
                j2.lx != stick(0, remote.values[L_RIGHT])) return false;
            snapshots[0].buttons = uint16_t(j1);
            snapshots[1].buttons = j2.buttons;
            snapshots[1].lx = j2.lx;
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
            for (int p = 0; p < 2; ++p) {
                if (cellPadGetData(p, (CellPadData *)0x100) != CELL_OK) return false;
                const auto *data = (const CellPadData *)(::guest.data() + 0x100);
                const auto bits = ps3_bswap16(data->button[CELL_PAD_BTN_OFFSET_DIGITAL2]) << 8;
                if (bits != (p ? expected : j1)) return false;
            }
        }
        return true;
    };
    bool pairs_ok = initialized;
    for (bool identical : {true, false}) {
        const bool passed = initialized && check_pair(identical);
        std::printf("Semantic IPC %s: %s\n", identical ? "Switch + Switch" : "PS4 + Switch",
                    passed ? "PASS" : "FAIL");
        pairs_ok &= passed;
        detach(0);
        detach(1);
    }
    if (initialized)
        cellPadEnd();
    for (int port = 0; port < static_cast<int>(ids.size()); ++port)
        detach(port);
    bool unmapped_hotplug_ok = [&] {
        SDL_VirtualJoystickDesc desc{};
        SDL_INIT_INTERFACE(&desc);
        desc.type = SDL_JOYSTICK_TYPE_GAMEPAD;
        desc.naxes = 6;
        desc.nbuttons = 12;
        desc.nhats = 1;
        desc.vendor_id = 0x1234;
        desc.product_id = 0x5678;
        desc.name = "Unmapped Generic DirectInput Pad";
        SDL_JoystickID jid = SDL_AttachVirtualJoystick(&desc);
        if (!jid)
            return false;
        pads.refresh();
        auto find_by_id = [&](SDL_JoystickID target) -> const Device * {
            for (const auto &d : pads.devices())
                if (d.id == target)
                    return &d;
            return nullptr;
        };
        const Device *dev = find_by_id(jid);
        if (!dev || gamepad_profile_for_device(*dev) != GamepadProfile::Generic) {
            SDL_DetachVirtualJoystick(jid);
            pads.refresh();
            return false;
        }
        auto *joy = SDL_GetGamepadJoystick(dev->handle);
        if (!joy || !SDL_SetJoystickVirtualButton(joy, 0, true)) {
            SDL_DetachVirtualJoystick(jid);
            pads.refresh();
            return false;
        }
        SDL_UpdateGamepads();
        const bool south_down = gamepad_button_down(*dev, SDL_GAMEPAD_BUTTON_SOUTH);

        RoomSeats seats;
        const std::array<uint32_t, 1> first_ids{jid};
        const auto a1 = seats.assign(first_ids, false, 0);
        if (!south_down || a1.gamepad_index[0] != 0) {
            SDL_DetachVirtualJoystick(jid);
            pads.refresh();
            return false;
        }

        // Disconnect and reconnect -> new SDL_JoystickID must reclaim port 0.
        SDL_DetachVirtualJoystick(jid);
        pads.refresh();
        if (find_by_id(jid) != nullptr)
            return false;
        const std::array<uint32_t, 0> empty_ids{};
        const auto a_empty = seats.assign(empty_ids, false, 0);
        if (a_empty.gamepad_count != 0)
            return false;

        SDL_JoystickID jid2 = SDL_AttachVirtualJoystick(&desc);
        if (!jid2 || jid2 == jid)
            return false;
        pads.refresh();
        const Device *dev2 = find_by_id(jid2);
        const std::array<uint32_t, 1> second_ids{jid2};
        const auto a2 = seats.assign(second_ids, false, 0);
        const bool reclaimed = dev2 != nullptr && a2.gamepad_index[0] == 0 && a2.gamepad_count == 1;
        SDL_DetachVirtualJoystick(jid2);
        pads.refresh();
        return reclaimed;
    }();
    std::printf("SDL unmapped joystick fallback and hotplug reconnect: %s\n",
                unmapped_hotplug_ok ? "PASS" : "FAIL");
    pads.close(true);
    std::printf("SDL Xbox / Switch A B X Y / Generic USB to cellPad: %s\n", ok ? "PASS" : "FAIL");
    std::printf("SDL Switch Pro / Generic USB and GameCube profiles and four distinct face bits: %s\n",
                switch_and_usb_ok ? "PASS" : "FAIL");
    return ok && switch_and_usb_ok && pairs_ok && unmapped_hotplug_ok;
}

static bool test_imu_quarantine_and_recovery() {
    using namespace player;
    bool ok = true;

    // 1. Repeated identical bad sample polled every 4 ms must count as 1 sample,
    //    never tripping quarantine or disabling sensors.
    {
        Device d{};
        d.name = "Test PS4 Repeated";
        d.gyro = true;
        d.accel = true;
        d.sensors_enabled = true;
        bool rearm = false;
        for (int i = 0; i < 12; ++i) {
            std::array<float, 3> a{30.0f, 0.0f, 0.0f}, g{0.0f, 0.0f, 0.0f};
            const bool res = evaluate_device_motion_sample(d, true, true, a, g, 1000u + static_cast<uint64_t>(i * 4), rearm);
            ok = ok && !res && !rearm;
        }
        ok = ok && d.sensor_bad_samples == 1 && !d.sensor_corrupt && d.gyro && d.accel && d.sensors_enabled;
    }

    // 2. Vigorous initial pickup (6+ distinct bad samples) temporarily quarantines
    //    without permanently killing gyro/accel, and recovers once 8 distinct 1G samples arrive.
    {
        Device d{};
        d.name = "Test PS4 Pickup";
        d.gyro = true;
        d.accel = true;
        d.sensors_enabled = true;
        bool rearm = false;
        for (int i = 0; i < 8; ++i) {
            std::array<float, 3> a{28.0f + static_cast<float>(i), 0.0f, 0.0f}, g{15.0f, 0.0f, 0.0f};
            const bool res = evaluate_device_motion_sample(d, true, true, a, g, 2000u + static_cast<uint64_t>(i * 8), rearm);
            ok = ok && !res;
        }
        ok = ok && d.sensor_corrupt && d.gyro && d.accel && d.sensors_enabled && !d.sensor_verified_healthy;

        bool recovered = false;
        for (int i = 0; i < 8; ++i) {
            std::array<float, 3> a{0.05f * static_cast<float>(i), 9.80f, 0.0f}, g{0.0f, 0.01f * static_cast<float>(i), 0.0f};
            const bool res = evaluate_device_motion_sample(d, true, true, a, g, 2200u + static_cast<uint64_t>(i * 8), rearm);
            if (i < 7)
                ok = ok && !res && d.sensor_corrupt;
            else
                recovered = res && !d.sensor_corrupt && d.sensor_verified_healthy;
        }
        ok = ok && recovered;

        // Once verified healthy, vigorous real shakes must never be dropped.
        std::array<float, 3> shake_a{35.0f, 9.8f, -12.0f}, shake_g{16.0f, -4.0f, 2.0f};
        ok = ok && evaluate_device_motion_sample(d, true, true, shake_a, shake_g, 2400u, rearm) && !d.sensor_corrupt;
    }

    // 3. (0,0,0) zero-sample stall for >1s warns once and caps re-arm attempts at 3,
    //    then resets cleanly once a real sample arrives.
    {
        Device d{};
        d.name = "Test PS4 Zero";
        d.gyro = true;
        d.accel = true;
        d.sensors_enabled = true;
        int rearm_count = 0;
        for (uint64_t t = 1000; t <= 6500; t += 250) {
            std::array<float, 3> a{0.0f, 0.0f, 0.0f}, g{0.0f, 0.0f, 0.0f};
            bool rearm = false;
            const bool res = evaluate_device_motion_sample(d, true, true, a, g, t, rearm);
            ok = ok && !res;
            if (rearm)
                ++rearm_count;
            if (t < 2000)
                ok = ok && !d.sensor_zero_warned && !rearm;
            else
                ok = ok && d.sensor_zero_warned;
        }
        ok = ok && rearm_count == 3 && d.sensor_zero_rearm_attempts == 3;

        // Real sample clears zero-stall state.
        std::array<float, 3> a{0.1f, 9.81f, 0.0f}, g{0.0f, 0.0f, 0.0f};
        bool rearm = false;
        ok = ok && evaluate_device_motion_sample(d, true, true, a, g, 7000u, rearm) &&
             !rearm && !d.sensor_zero_warned && d.sensor_zero_rearm_attempts == 0 && d.sensor_zero_since_ms == 0;
    }

    std::printf("IMU repeated-sample guard, pickup recovery, and (0,0,0) rearm cap: %s\n",
                ok ? "PASS" : "FAIL");
    return ok;
}

// Opt-in hardware check. No title, keyboard injection or nonzero motor commands.
static int check_physical_pair() {
    player::Gamepads local;
    std::string error;
    if (!local.init(error, player::GamepadProfile::PlayStation)) return 30;
    const auto *ps = local.at(0);
    const bool host_ok = ps && ps->type == SDL_GAMEPAD_TYPE_PS4 && ps->rumble &&
                         local.devices().size() == 1;
    std::printf("Host SDL pads=%zu PS4=%d rumble=%d\n", local.devices().size(),
                ps && ps->type == SDL_GAMEPAD_TYPE_PS4, ps && ps->rumble);
    bool remote_ok = false;
    if (player::separate_guest_config(player::guest_config_path(), player::config_path()) &&
        online::start_simulator(room, online::Family::Nintendo, online::Source::SwitchCheck)) {
        for (int i = 0; i < 250; ++i) {
            SDL_UpdateGamepads();
            const auto remote = room.servers[1].snapshot();
            if (remote.ready && remote.mode == online::InputFrame::Mode::Profile) {
                std::printf("J2 Nintendo=%d rumble=%d sensors=%d\n",
                            remote.family == online::Family::Nintendo,
                            !!(remote.capabilities & online::Vibration),
                            !!(remote.capabilities & online::Sensors));
                remote_ok = remote.family == online::Family::Nintendo &&
                            (remote.capabilities & online::Vibration);
                break;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(15));
        }
    }
    room.stop();
    local.close(true);
    return host_ok && remote_ok ? 0 : 31;
}

int main(int argc, char **argv) {
    if (argc == 2 && std::string(argv[1]) == "--physical-pair") return check_physical_pair();
    for (auto key : {"PAD_RECORD", "PAD_REPLAY", "PAD_FILE", "PAD_AUTOPRESS", "PAD_SCRIPT", "PAD_STICK",
                     "PAD_SWEEP", "YDKJ_INJECT_PAD"})
        _putenv_s(key, "");
    _putenv_s("PAD_NO_KEYBOARD", "1");
    ps3_pad_set_host_provider(provide, nullptr);
    ps3_pad_set_host_actuator(record_actuator, nullptr);
    if (cellPadInit(7) != CELL_OK)
        return 1;
    cellPadSetPortSetting(0, CELL_PAD_SETTING_SENSOR_ON | CELL_PAD_SETTING_PRESS_ON);
    snapshots[0].buttons = CELL_PAD_CTRL_CROSS | CELL_PAD_CTRL_L2;
    snapshots[0].lx = 17;
    snapshots[0].ly = 128;
    snapshots[0].rx = 240;
    snapshots[0].ry = 99;
    snapshots[0].l2 = 77;
    snapshots[0].sensors[0] = 123;
    snapshots[0].sensors[1] = 399;
    snapshots[0].sensors[2] = 777;
    snapshots[0].sensors[3] = 635;
    snapshots[0].sensors_valid = 1;
    if (cellPadGetData(0, (CellPadData *)0x100) != CELL_OK)
        return 2;
    auto data = (CellPadData *)(guest.data() + 0x100);
    auto word = [&](int index) { return ps3_bswap16(data->button[index]); };
    bool ok = word(CELL_PAD_BTN_OFFSET_DIGITAL2) == 0x41 && word(CELL_PAD_BTN_OFFSET_ANALOG_LEFT_X) == 17 &&
              word(CELL_PAD_BTN_OFFSET_ANALOG_RIGHT_X) == 240 && word(CELL_PAD_BTN_OFFSET_PRESS_L2) == 77 &&
              word(CELL_PAD_BTN_OFFSET_PRESS_CROSS) == 255 && word(CELL_PAD_BTN_OFFSET_SENSOR_X) == 123 &&
              word(CELL_PAD_BTN_OFFSET_SENSOR_Z) == 777 && word(CELL_PAD_BTN_OFFSET_SENSOR_G) == 635;

    // Multi-port test: ports 0, 1, 2 active; port 3 disconnected.
    snapshot_connected = {true, true, true};
    snapshots[1].buttons = CELL_PAD_CTRL_CIRCLE;
    snapshots[1].lx = 200;
    snapshots[1].ly = 128;
    snapshots[1].rx = 128;
    snapshots[1].ry = 128;
    snapshots[2].buttons = CELL_PAD_CTRL_START;
    snapshots[2].lx = 128;
    snapshots[2].ly = 128;
    snapshots[2].rx = 128;
    snapshots[2].ry = 128;
    std::this_thread::sleep_for(std::chrono::milliseconds(10)); // surpass PAD_POLL_INTERVAL_MS (4 ms) before next GetInfo/GetData

    if (cellPadGetInfo((CellPadInfo2 *)0x400) != CELL_OK)
        return 4;
    if (cellPadGetInfo2((CellPadInfo2 *)0x800) != CELL_OK)
        return 5;
    if (cellPadPeriphGetInfo((CellPadPeriphInfo *)0xC00) != CELL_OK)
        return 6;
    auto info1_now = ps3_bswap32(*(u32 *)(guest.data() + 0x404));
    auto info1_s1 = guest.data()[0x400 + 0x208 + 1];
    auto info1_s2 = guest.data()[0x400 + 0x208 + 2];
    auto info1_s3 = guest.data()[0x400 + 0x208 + 3];
    auto *info2 = (CellPadInfo2 *)(guest.data() + 0x800);
    auto *pinfo = (CellPadPeriphInfo *)(guest.data() + 0xC00);
    ok = ok && info1_now == 3 && info1_s1 == CELL_PAD_STATUS_CONNECTED &&
         info1_s2 == CELL_PAD_STATUS_CONNECTED && info1_s3 == CELL_PAD_STATUS_DISCONNECTED;
    ok = ok && ps3_bswap32(info2->now_connect) == 3 &&
         ps3_bswap32(info2->port_status[1]) == CELL_PAD_STATUS_CONNECTED &&
         ps3_bswap32(info2->port_status[2]) == CELL_PAD_STATUS_CONNECTED &&
         ps3_bswap32(info2->port_status[3]) == CELL_PAD_STATUS_DISCONNECTED;
    ok = ok && ps3_bswap32(pinfo->now_connect) == 3 &&
         ps3_bswap32(pinfo->port_status[2]) == CELL_PAD_STATUS_CONNECTED &&
         ps3_bswap32(pinfo->port_status[3]) == CELL_PAD_STATUS_DISCONNECTED;

    if (cellPadGetData(1, (CellPadData *)0x100) != CELL_OK)
        return 7;
    ok = ok && ps3_bswap32((u32)data->len) > 0 && word(CELL_PAD_BTN_OFFSET_DIGITAL2) == 0x20 &&
         word(CELL_PAD_BTN_OFFSET_ANALOG_LEFT_X) == 200;
    if (cellPadGetData(2, (CellPadData *)0x100) != CELL_OK)
        return 8;
    ok = ok && ps3_bswap32((u32)data->len) > 0 && word(CELL_PAD_BTN_OFFSET_DIGITAL1) == 0x08;
    if (cellPadGetData(3, (CellPadData *)0x100) != CELL_OK)
        return 9;
    ok = ok && ps3_bswap32((u32)data->len) == 0;

    // Boundary check: 10-bit sensor extremes (0, 399, 512, 1023) and neutral fallback when sensors_valid=0
    snapshots[0].sensors[0] = 0;
    snapshots[0].sensors[1] = 1023;
    snapshots[0].sensors[2] = 512;
    snapshots[0].sensors[3] = 399;
    snapshots[0].sensors_valid = 1;
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
    if (cellPadGetData(0, (CellPadData *)0x100) != CELL_OK)
        return 10;
    ok = ok && word(CELL_PAD_BTN_OFFSET_SENSOR_X) == 0 && word(CELL_PAD_BTN_OFFSET_SENSOR_Y) == 1023 &&
         word(CELL_PAD_BTN_OFFSET_SENSOR_Z) == 512 && word(CELL_PAD_BTN_OFFSET_SENSOR_G) == 399;

    snapshots[0].sensors_valid = 0;
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
    if (cellPadGetData(0, (CellPadData *)0x100) != CELL_OK)
        return 11;
    ok = ok && word(CELL_PAD_BTN_OFFSET_SENSOR_X) == 512 && word(CELL_PAD_BTN_OFFSET_SENSOR_Y) == 399 &&
         word(CELL_PAD_BTN_OFFSET_SENSOR_Z) == 512 && word(CELL_PAD_BTN_OFFSET_SENSOR_G) == 512;

    // 0..4 gamepad + keyboard/mouse assignment, hot-plug/unplug, and port isolation
    {
        for (int p = 0; p < 4; ++p)
            cellPadSetPortSetting((u32)p, CELL_PAD_SETTING_SENSOR_ON | CELL_PAD_SETTING_PRESS_ON);

        // 3 gamepads (J1..J3) + keyboard/mouse (J4); port 4 unassigned
        snapshot_connected = {true, true, true, true, false};
        for (int p = 0; p < 4; ++p) {
            snapshots[p] = {};
            snapshots[p].lx = (u8)(10 + p * 40);
            snapshots[p].ly = 128;
            snapshots[p].rx = 128;
            snapshots[p].ry = 128;
            snapshots[p].sensors[0] = (u16)(500 + p);
            snapshots[p].sensors[1] = 399;
            snapshots[p].sensors[2] = 512;
            snapshots[p].sensors[3] = 512;
            snapshots[p].sensors_valid = 1;
        }
        snapshots[0].buttons = CELL_PAD_CTRL_CROSS;
        snapshots[3].buttons = CELL_PAD_CTRL_R2;
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
        ok = ok && cellPadGetInfo2((CellPadInfo2 *)0x800) == CELL_OK &&
             ps3_bswap32(info2->now_connect) == 4 &&
             ps3_bswap32(info2->port_status[3]) == CELL_PAD_STATUS_CONNECTED &&
             ps3_bswap32(info2->port_status[4]) == CELL_PAD_STATUS_DISCONNECTED;
        ok = ok && cellPadGetData(0, (CellPadData *)0x100) == CELL_OK &&
             word(CELL_PAD_BTN_OFFSET_DIGITAL2) == 0x40 &&
             word(CELL_PAD_BTN_OFFSET_ANALOG_LEFT_X) == 10 &&
             word(CELL_PAD_BTN_OFFSET_SENSOR_X) == 500;
        ok = ok && cellPadGetData(3, (CellPadData *)0x100) == CELL_OK &&
             word(CELL_PAD_BTN_OFFSET_DIGITAL2) == 0x02 &&
             word(CELL_PAD_BTN_OFFSET_ANALOG_LEFT_X) == 130 &&
             word(CELL_PAD_BTN_OFFSET_SENSOR_X) == 503;
        ok = ok && cellPadGetData(4, (CellPadData *)0x100) == CELL_OK &&
             ps3_bswap32((u32)data->len) == 0;

        // Hot-unplug back to 1 gamepad (J1) + keyboard/mouse (J2); J3 & J4 must disconnect cleanly
        snapshot_connected = {true, true, false, false, false};
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
        ok = ok && cellPadGetInfo((CellPadInfo2 *)0x400) == CELL_OK &&
             ps3_bswap32(*(u32 *)(guest.data() + 0x404)) == 2 &&
             guest.data()[0x400 + 0x208 + 2] == CELL_PAD_STATUS_DISCONNECTED &&
             guest.data()[0x400 + 0x208 + 3] == CELL_PAD_STATUS_DISCONNECTED;
        ok = ok && cellPadGetInfo2((CellPadInfo2 *)0x800) == CELL_OK &&
             ps3_bswap32(info2->now_connect) == 2 &&
             ps3_bswap32(info2->port_status[2]) == CELL_PAD_STATUS_DISCONNECTED;
        ok = ok && cellPadGetData(2, (CellPadData *)0x100) == CELL_OK &&
             ps3_bswap32((u32)data->len) == 0;

        // Disconnect all pads/keyboard (InputMode::Gamepad with 0 pads): even port 0 reports disconnected
        snapshot_connected = {false, false, false, false, false};
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
        ok = ok && cellPadGetInfo2((CellPadInfo2 *)0x800) == CELL_OK &&
             ps3_bswap32(info2->now_connect) == 0 &&
             ps3_bswap32(info2->port_status[0]) == CELL_PAD_STATUS_DISCONNECTED;
        ok = ok && cellPadGetData(0, (CellPadData *)0x100) == CELL_OK &&
             ps3_bswap32((u32)data->len) == 0;

        // Reconnect 1 gamepad + keyboard on port 1 for remaining sensor/actuator tests
        snapshot_connected = {true, true, false, false, false};
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }

    // Calibrated Stick R full-deflection sensor words (right + up at 1.0x sensitivity)
    snapshots[0].sensors[0] = 625;
    snapshots[0].sensors[1] = 399;
    snapshots[0].sensors[2] = 399;
    snapshots[0].sensors[3] = 635;
    snapshots[0].sensors_valid = 1;
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
    if (cellPadGetData(0, (CellPadData *)0x100) != CELL_OK)
        return 12;
    ok = ok && word(CELL_PAD_BTN_OFFSET_SENSOR_X) == 625 && word(CELL_PAD_BTN_OFFSET_SENSOR_Y) == 399 &&
         word(CELL_PAD_BTN_OFFSET_SENSOR_Z) == 399 && word(CELL_PAD_BTN_OFFSET_SENSOR_G) == 635;

    // The authoritative provider sends R3 as a digital button and keeps its XYZ samples.
    snapshots[0].buttons |= CELL_PAD_CTRL_R3;
    snapshots[0].sensors[0] = 512;
    snapshots[0].sensors[1] = 399;
    snapshots[0].sensors[2] = 512;
    snapshots[0].sensors[3] = 512;
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
    if (cellPadGetData(0, (CellPadData *)0x100) != CELL_OK)
        return 12;
    ok = ok && (word(CELL_PAD_BTN_OFFSET_DIGITAL1) & CELL_PAD_CTRL_R3) != 0 &&
         word(CELL_PAD_BTN_OFFSET_SENSOR_X) == 512 && word(CELL_PAD_BTN_OFFSET_SENSOR_Y) == 399 &&
         word(CELL_PAD_BTN_OFFSET_SENSOR_Z) == 512 && word(CELL_PAD_BTN_OFFSET_SENSOR_G) == 512;

    auto *act = (CellPadActParam *)(guest.data() + 0xF00);
    auto set_act = [&](u32 port, u8 small_motor, u8 large_motor) {
        act->motor[CELL_PAD_ACTUATOR_PARAM_SMALL] = small_motor;
        act->motor[CELL_PAD_ACTUATOR_PARAM_LARGE] = large_motor;
        return cellPadSetActDirect(port, (CellPadActParam *)0xF00);
    };
    ok = ok && set_act(0, 1, 0) == CELL_OK &&
         act_logs[0].lo == 0 && act_logs[0].hi == 65535 && act_logs[0].calls == 1;
    ok = ok && set_act(0, 0, 128) == CELL_OK &&
         act_logs[0].lo == 128 * 257 && act_logs[0].hi == 0 && act_logs[0].calls == 2;
    {
        uint16_t scaled_lo = 0, scaled_hi = 0;
        player::scale_rumble_motors(act_logs[0].lo, act_logs[0].hi, 50, scaled_lo, scaled_hi);
        ok = ok && scaled_lo == 16448 && scaled_hi == 0;
    }
    ok = ok && set_act(0, 1, 255) == CELL_OK &&
         act_logs[0].lo == 65535 && act_logs[0].hi == 65535 && act_logs[0].calls == 3;
    {
        uint16_t lo0 = 0, hi0 = 0, lo50 = 0, hi50 = 0, lo100 = 0, hi100 = 0;
        player::scale_rumble_motors(act_logs[0].lo, act_logs[0].hi, 0, lo0, hi0);
        player::scale_rumble_motors(act_logs[0].lo, act_logs[0].hi, 50, lo50, hi50);
        player::scale_rumble_motors(act_logs[0].lo, act_logs[0].hi, 100, lo100, hi100);
        ok = ok && lo0 == 0 && hi0 == 0 &&
             lo50 == 32768 && hi50 == 22937 &&
             lo100 == 65535 && hi100 == 45875;
    }
    ok = ok && set_act(0, 255, 0) == CELL_OK &&
         act_logs[0].lo == 0 && act_logs[0].hi == 65535 && act_logs[0].calls == 4;
    ok = ok && set_act(0, 0, 0) == CELL_OK &&
         act_logs[0].lo == 0 && act_logs[0].hi == 0 && act_logs[0].calls == 5;

    // Multi-port isolation + invalid args
    ok = ok && set_act(1, 0, 64) == CELL_OK &&
         act_logs[1].lo == 64 * 257 && act_logs[1].hi == 0 && act_logs[1].calls == 1;
    ok = ok && set_act(2, 1, 200) == CELL_OK &&
         act_logs[2].lo == 200 * 257 && act_logs[2].hi == 65535 && act_logs[2].calls == 1;
    ok = ok && act_logs[0].calls == 5;
    ok = ok && set_act(CELL_PAD_MAX_PORT_NUM, 1, 1) == (s32)CELL_PAD_ERROR_INVALID_PARAMETER;
    ok = ok && cellPadSetActDirect(0, nullptr) == (s32)CELL_PAD_ERROR_INVALID_PARAMETER;
    ok = ok && act_logs[0].calls == 5;

    {
        using namespace std::chrono_literals;
        online::Ticket ticket;
        online::Client sim;
        auto &server = room.servers[1];
        if (!room.open(1, 1, 3, _getpid(), ticket) || !sim.connect(ticket) ||
            !sim.attach(online::Family::Nintendo, online::Vibration)) return 21;
        auto j2 = online::Snapshot{}.report;
        j2.buttons = CELL_PAD_CTRL_CIRCLE;
        j2.ly = 9;
        snapshots[0].buttons = CELL_PAD_CTRL_CROSS;
        if (!sim.update(j2)) return 22;
        for (int i = 0; i < 100 && !server.snapshot().report.buttons; ++i)
            std::this_thread::sleep_for(1ms);
        std::this_thread::sleep_for(10ms);
        ok = ok && cellPadGetData(0, (CellPadData *)0x100) == CELL_OK &&
             word(CELL_PAD_BTN_OFFSET_DIGITAL2) == 0x40;
        ok = ok && cellPadGetData(1, (CellPadData *)0x100) == CELL_OK &&
             word(CELL_PAD_BTN_OFFSET_DIGITAL2) == 0x20 && word(CELL_PAD_BTN_OFFSET_ANALOG_LEFT_Y) == 9;
        if (set_act(1, 1, 200) != CELL_OK) return 23;
        online::Motors motors;
        for (int i = 0; i < 100 && !motors.low; ++i) {
            if (!sim.feedback(motors)) return 24;
            std::this_thread::sleep_for(1ms);
        }
        ok = ok && motors.low == 200 * 257 && motors.high == 65535 && act_logs[1].calls == 1;
        if (!sim.detach()) return 25;
        for (int i = 0; i < 100 && server.snapshot().attached; ++i)
            std::this_thread::sleep_for(1ms);
        std::this_thread::sleep_for(10ms);
        ok = ok && cellPadGetData(1, (CellPadData *)0x100) == CELL_OK &&
             !word(CELL_PAD_BTN_OFFSET_DIGITAL2) && word(CELL_PAD_BTN_OFFSET_ANALOG_LEFT_Y) == 128;
        room.stop();
    }

    // Re-arm port 0 and confirm cellPadEnd stops all ports
    ok = ok && set_act(0, 1, 100) == CELL_OK && act_logs[0].calls == 6;
    std::array<int, CELL_PAD_MAX_PORT_NUM> pre_end_calls{};
    for (size_t i = 0; i < pre_end_calls.size(); ++i)
        pre_end_calls[i] = act_logs[i].calls;

    cellPadEnd();
    for (size_t i = 0; i < act_logs.size(); ++i) {
        ok = ok && act_logs[i].lo == 0 && act_logs[i].hi == 0 &&
             act_logs[i].calls == pre_end_calls[i] + 1;
    }
    ok = ok && set_act(0, 1, 1) == (s32)CELL_PAD_ERROR_NOT_OPENED;
    std::printf("cellPad multi-port provider / GetInfo / GetData / Sixaxis / Actuator: %s\n",
                ok ? "PASS" : "FAIL");
    return test_sdl_profiles() && test_imu_quarantine_and_recovery() && ok ? 0 : 3;
}
