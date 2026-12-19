#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include "online_input_ipc.h"
#include "gamepad_devices.h"
#include "input_profile_client.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>

static int run_switch(uintptr_t handle) {
    online::Ticket ticket;
    if (!online::read_ticket(handle, ticket)) return 2;
    player::Gamepads pads;
    std::string error;
    if (!pads.init(error, player::GamepadProfile::Nintendo)) return 3;
    struct Cleanup {
        player::Gamepads &pads;
        ~Cleanup() { pads.close(true); }
    } cleanup{pads};
    auto cfg = player::defaults();
    if (!player::load_guest_config(cfg)) {
        std::fprintf(stderr, "J2: no se pudo leer la configuracion del invitado\n");
        return 4;
    }
    auto *pad = pads.at(0);
    if (!pad || player::gamepad_profile_for_device(*pad) != player::GamepadProfile::Nintendo) {
        std::fprintf(stderr, "J2 Nintendo no disponible\n");
        return 5;
    }
    const uint8_t caps = (pad->rumble ? online::Vibration : 0) |
                         (pad->gyro || pad->accel ? online::Sensors : 0);
    online::Client client;
    if (!client.connect(ticket) || !client.attach(online::Family::Nintendo, caps) ||
        !client.configure(player::input_settings(cfg))) return 6;
    SecureZeroMemory(ticket.key.data(), ticket.key.size());
    std::printf("J2 Nintendo IPC - rumble=%d gyro=%d accel=%d\n", pad->rumble, pad->gyro, pad->accel);
    std::printf("InputProfile v1 - deadzone %.2f gyro %.2f invertX=%d toggleR2=%d\n",
                cfg.deadzone, cfg.gyro_sensitivity, cfg.gyro_invert_x, cfg.toggle_steer_rolling);
    online::Motors received{}, applied{};
    const auto start = SDL_GetTicks();
    Uint64 renewed = 0;
    while (true) {
        SDL_UpdateGamepads();
        if (!SDL_GamepadConnected(pad->handle)) break;
        DWORD active = 0;
        GetWindowThreadProcessId(GetForegroundWindow(), &active);
        const bool focused = active == ticket.host_pid;
        const auto now = SDL_GetTicks();
        player::ActionState actions;
        player::MotionSample motion;
        motion.elapsed_ms = uint32_t(now - start);
        if (focused) {
            player::sample_actions(cfg, *pad, actions);
            player::sample_motion(pads, *pad, motion.elapsed_ms, motion);
        }
        if (!client.update(actions, motion) || !client.feedback(received)) break;
        const auto next = focused ? received : online::Motors{};
        const bool running = next.low || next.high;
        if (next != applied || (running && now - renewed >= 100)) {
            const bool ok = SDL_RumbleGamepad(pad->handle, next.low, next.high, running ? 200 : 0);
            if (next != applied)
                std::printf("J2 rumble %u %u SDL=%d\n", unsigned(next.low), unsigned(next.high), ok);
            applied = next;
            renewed = now;
        }
        SDL_Delay(8);
    }
    pads.stop_all_rumble();
    client.detach();
    return 0;
}

int main(int argc, char** argv) {
    if (argc == 4 && !std::strcmp(argv[3], "switch"))
        return run_switch(std::strtoull(argv[1], nullptr, 10));
    const bool probe = argc == 4 && !std::strcmp(argv[3], "probe");
    if ((!probe && argc != 3) || argv[2][0] < '0' || argv[2][0] > '3' || argv[2][1]) return 1;
    return online::run_simulator(std::strtoull(argv[1], nullptr, 10), online::Family(argv[2][0] - '0'), probe);
}
