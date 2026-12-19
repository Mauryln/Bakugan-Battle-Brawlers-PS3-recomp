#include "input_profile_client.h"
#include <cstdlib>
#include <filesystem>

namespace player {
std::wstring guest_config_path() {
    const auto root = _wgetenv(L"BAKUGAN_GUEST_DATA");
    if (root && *root) {
        const std::filesystem::path dir(root);
        if (!dir.is_absolute()) return {};
        return (dir / L"player.ini").wstring();
    }
    const auto local = _wgetenv(L"LOCALAPPDATA");
    if (!local || !*local) return {};
    return std::wstring(local) + L"\\BakuganRecomp\\ipc-guest\\player.ini";
}

bool separate_guest_config(const std::wstring &guest, const std::wstring &host) {
    namespace fs = std::filesystem;
    if (guest.empty() || host.empty()) return false;
    std::error_code error;
    if (!fs::exists(guest, error)) return !error;
    if (!fs::exists(host, error)) return !error;
    // Compare file identities as well as paths (junctions and hard links).
    return !fs::equivalent(guest, host, error) && !error;
}

bool load_guest_config(Config &config) {
    const auto path = guest_config_path();
    if (path.empty()) return false;
    if (const auto root = _wgetenv(L"BAKUGAN_GUEST_DATA"); root && *root) {
        std::error_code ec;
        if (!std::filesystem::is_regular_file(path, ec)) return false;
    }
    return load(config, path, nullptr, false);
}

void sample_actions(const Config &cfg, const Device &device, ActionState &out) {
    // Family bindings take precedence, with the client's local legacy J1 map as fallback.
    read_gamepad_actions(cfg, device, 0, out.values);
    read_shake_stick(cfg, device, 0, out.shake_x, out.shake_y);
}

void sample_motion(Gamepads &pads, Device &device, uint32_t elapsed_ms, MotionSample &out) {
    out = {};
    out.elapsed_ms = elapsed_ms;
    out.valid = pads.motion(&device, out.accel, out.gyro);
    if (!out.valid) {
        out.accel = {0.f, 9.80665f, 0.f};
        out.gyro = {};
    }
}
} // namespace player
