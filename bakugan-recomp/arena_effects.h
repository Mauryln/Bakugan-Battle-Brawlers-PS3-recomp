#pragma once

#include <atomic>
#include <cstdint>
#include <cstdlib>
#include <cstring>

namespace bakugan::arena {

// Battlefield archive order differs from the Bakugan attribute order.
enum Field : uint32_t {
    STANDARD, PYRUS, AQUOS, VENTUS, SUBTERRA, HAOS, DARKUS, STANDARD_ANIM
};

inline bool enabled()
{
    static const bool active = [] {
        const char* value = std::getenv("PS3_ARENA_FX");
        return !value || std::strcmp(value, "0") != 0;
    }();
    return active;
}

// Last presented Ventus frame plus one. Zero outside the arena effect.
inline std::atomic<uint32_t> ventus_frame{0};
inline std::atomic<uint32_t> field{STANDARD};
inline std::atomic<uint32_t> last_action{UINT32_MAX / 2};

inline uint32_t active_field(uint32_t flip)
{
    const uint32_t id = field.load(std::memory_order_relaxed);
    if (flip - last_action.load(std::memory_order_relaxed) > 4) return STANDARD;
    return id >= PYRUS && id <= DARKUS ? id : STANDARD;
}

} // namespace bakugan::arena
