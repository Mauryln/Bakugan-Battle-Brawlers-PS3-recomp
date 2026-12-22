#pragma once
#include "input_profile.h"
#include "gamepad_devices.h"

namespace player {
// The embedding process supplies its own data root. No inherited host input settings.
std::wstring guest_config_path();
bool separate_guest_config(const std::wstring &guest, const std::wstring &host);
bool load_guest_config(Config &config);
void sample_actions(const Config &cfg, const Device &device, ActionState &out);
void sample_motion(Gamepads &pads, Device &device, uint32_t elapsed_ms, MotionSample &out);
} // namespace player
