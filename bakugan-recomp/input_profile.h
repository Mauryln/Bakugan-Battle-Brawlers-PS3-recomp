#pragma once
#include "player_config.h"

namespace player {
// Only game input crosses the IPC boundary. No bindings, host paths or device IDs.
struct InputSettings {
    static constexpr uint8_t VERSION = 1;
    MotionMode motion = MotionMode::Auto;
    SixaxisProfile profile = SixaxisProfile::Standard;
    float sensitivity = 1.f, gyro_deadzone = .05f, curve = .5f, smoothing = .45f;
    bool invert_x = false, invert_y = false, toggle_r2 = false;
    std::optional<ButtonPromptStyle> prompts;
};
struct ActionState {
    std::array<float, ACTION_COUNT> values{};
    float shake_x = 0, shake_y = 0;

    uint32_t digital() const {
        uint32_t mask = 0;
        for (int i = 0; i <= MOTION_THROW; ++i)
            if (values[i] > .25f) mask |= 1u << i;
        return mask;
    }
};
struct MotionSample {
    uint32_t elapsed_ms = 0;
    bool valid = false;
    std::array<float, 3> accel{0.f, 9.80665f, 0.f}, gyro{};
};
struct InputProfile {
    InputSettings settings;
    ActionState actions;
    MotionSample motion;
};

inline InputSettings input_settings(const Config &c) {
    InputSettings result{c.motion, c.sixaxis_profile, c.gyro_sensitivity, c.gyro_deadzone,
                         c.sixaxis_curve, c.sixaxis_smoothing, c.gyro_invert_x, c.gyro_invert_y,
                         c.toggle_steer_rolling, std::nullopt};
    if (c.button_prompts != L"auto")
        result.prompts = resolve_prompt_style(c.button_prompts, ButtonPromptStyle::PlayStation);
    return result;
}

inline void apply_input_settings(Config &c, const InputSettings &s) {
    c.motion = s.motion;
    c.sixaxis_profile = s.profile;
    c.gyro_sensitivity = s.sensitivity;
    c.gyro_deadzone = s.gyro_deadzone;
    c.sixaxis_curve = s.curve;
    c.sixaxis_smoothing = s.smoothing;
    c.gyro_invert_x = s.invert_x;
    c.gyro_invert_y = s.invert_y;
    c.toggle_steer_rolling = s.toggle_r2;
}
} // namespace player
