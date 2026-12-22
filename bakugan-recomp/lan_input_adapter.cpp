#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include "online_input_ipc.h"
#include "input_profile_client.h"
#include <algorithm>
#include <cstring>
#include <filesystem>

// C ABI for the UCRT Sunshine and MSVC Qt forks. One authorized stream per child.
namespace {
online::Ticket ticket;
online::Client pipe_client;
online::Motors feedback{};
std::array<uint8_t, 24> identity{};
bool initialized = false;
std::atomic<uint32_t> levels{};
}

#define API extern "C" __declspec(dllexport)
API int bk_boot() {
    return online::read_ticket(uintptr_t(GetStdHandle(STD_INPUT_HANDLE)), ticket);
}
API int bk_receive(const uint8_t *packet, unsigned length, uint16_t *low, uint16_t *high) {
    if (length != 165) return -1;
    if (!initialized) {
        if (!pipe_client.connect(ticket)) return -1;
        SecureZeroMemory(ticket.key.data(), ticket.key.size());
        memcpy(identity.data(), packet, identity.size());
    } else if (memcmp(identity.data(), packet, identity.size())) return -1;
    if (!pipe_client.forward_profile({packet, length}, !initialized)) return -1;
    initialized = true;
    const auto old = feedback;
    if (!pipe_client.feedback(feedback)) return -1;
    *low = feedback.low;
    *high = feedback.high;
    return old != feedback;
}
API void bk_detach() {
    if (initialized) pipe_client.detach();
}

API void bk_rumble(uint16_t low, uint16_t high) {
    levels = uint32_t(low) | (uint32_t(high) << 16);
}

// Moonlight maps any adapter failure to exit 7. Preserve the specific stage
// in the private session, including when ExitProcess bypasses stdio flushing.
namespace {
int input_stage(int code) {
    if (const auto *root = _wgetenv(L"BK_PRIVATE"); root && *root) {
        const auto path = std::filesystem::path(root) / L"input.status";
        HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr,
                                  CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (file != INVALID_HANDLE_VALUE) {
            DWORD written;
            WriteFile(file, &code, sizeof(code), &written, nullptr);
            CloseHandle(file);
        }
    }
    return code;
}
}

using Submit = int (*)(const uint8_t *, int);
API int bk_sample(Submit submit, HANDLE stop) {
    input_stage(10);
    player::Config config;
    const bool desktop = getenv("BK_DESKTOP") != nullptr;
    const char *embed_arg = getenv("BK_EMBED_HWND");
    HWND embed_parent = embed_arg ? reinterpret_cast<HWND>(strtoull(embed_arg, nullptr, 10)) : nullptr;
    HWND game = nullptr;
    if (desktop) {
        auto arg = getenv("BK_HWND");
        if (!arg || !player::separate_guest_config(player::guest_config_path(), player::config_path()) ||
            !player::load_guest_config(config)) return input_stage(1);
        game = reinterpret_cast<HWND>(strtoull(arg, nullptr, 10));
        if (!IsWindow(game)) return input_stage(1);
    } else if (!player::load(config, player::config_path(), nullptr, false)) return input_stage(1);
    player::Gamepads pads;
    std::string error;
    if (!pads.init(error, desktop ? player::GamepadProfile::Nintendo :
                                   player::GamepadProfile::Count)) return input_stage(2);
    struct Cleanup {
        player::Gamepads &pads;
        ~Cleanup() { pads.close(true); }
    } cleanup{pads};
    auto *pad = desktop ? pads.at(0) : pads.selected(config);
    if (desktop && !pad) {
        // HID enumeration may finish after RTSP. Never substitute J1's device.
        input_stage(11);
        const auto until = GetTickCount64() + 20000;
        while (!pad && GetTickCount64() < until) {
            if (WaitForSingleObject(stop, 200) != WAIT_TIMEOUT) return 0;
            pads.refresh();
            pad = pads.at(0);
        }
    }
    if (!pad) return input_stage(3);
    input_stage(12);
    uint8_t data[165]{};
    data[0] = uint8_t(player::gamepad_profile_for_device(*pad));
    data[1] = (pad->gyro || pad->accel ? online::Sensors : 0) |
              (pad->rumble ? online::Vibration : 0);
    auto settings = online::wire::pack(player::input_settings(config));
    std::copy(settings.begin(), settings.end(), data+2);
    const auto start = SDL_GetTicks();
    uint64_t renewed = 0;
    uint32_t applied = 0;
    bool submitted = false;
    while (WaitForSingleObject(stop, 9) == WAIT_TIMEOUT) {
        SDL_UpdateGamepads();
        if (!SDL_GamepadConnected(pad->handle)) return input_stage(4);
        DWORD active = 0;
        HWND front = GetForegroundWindow();
        GetWindowThreadProcessId(front, &active);
        const bool focused = front && !IsIconic(front) &&
            (active == GetCurrentProcessId() || (embed_parent && front == embed_parent) ||
             (desktop && game == front)) &&
            (!desktop || (IsWindowVisible(game) && !IsIconic(game)));
        auto now = SDL_GetTicks();
        player::MotionSample motion;
        player::ActionState actions;
        motion.elapsed_ms = uint32_t(now - start);
        if (focused) {
            player::sample_actions(config, *pad, actions);
            player::sample_motion(pads, *pad, motion.elapsed_ms, motion);
        }
        const auto m = online::wire::pack(motion);
        const auto a = online::wire::pack(actions);
        std::copy(m.begin(), m.end(), data+24);
        std::copy(a.begin(), a.end(), data+53);
        if (submit(data, sizeof(data))) return input_stage(5);
        if (!submitted) {
            input_stage(13);
            submitted = true;
        }
        uint32_t target = focused ? levels.load() : 0;
        if (target != applied || (target && now - renewed >= 90)) {
            SDL_RumbleGamepad(pad->handle, uint16_t(target), uint16_t(target >> 16), target ? 200 : 0);
            applied = target;
            renewed = now;
        }
    }
    return 0;
}
