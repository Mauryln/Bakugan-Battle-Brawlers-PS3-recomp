#pragma once

#include <cmath>
#include <optional>

namespace arena31::idle {

struct Metadata {
    int field = -1;
    int slot = -1;
    int first = -1;
    int last = -1;
};

struct ReturnPose {
    int clip = -1;
    double frame = 0.0;
    bool loop = false;
};

inline constexpr int remap(int field) noexcept {
    return field == 3 ? 4 : field == 1 ? 5 : 3;
}

inline bool alternate(const Metadata& m, int clip, double frame, bool loop) noexcept {
    if (!loop || !std::isfinite(frame) || (clip != 4 && clip != 5))
        return false;
    if (clip != remap(m.field) || clip != m.slot)
        return false;
    if (m.first < 0 || m.last <= m.first || m.last > 600)
        return false;
    return frame >= m.first && frame <= m.last;
}

inline std::optional<ReturnPose> restore_alternate(
        const Metadata& m, int saved_clip, double saved_frame, bool saved_loop,
        bool same_verified_owner_model_and_shot, bool still_owns_private_pose) noexcept {
    if (!same_verified_owner_model_and_shot || !still_owns_private_pose ||
        !alternate(m, saved_clip, saved_frame, saved_loop))
        return std::nullopt;
    return ReturnPose{saved_clip, saved_frame, true};
}

} // namespace arena31::idle
