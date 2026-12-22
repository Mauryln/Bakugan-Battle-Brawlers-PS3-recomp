#pragma once
#include "arena_effects.h"
#include <atomic>
#include <initializer_list>
#include <cstdint>

namespace bakugan::extras {
enum Actor : unsigned { Base, Alice, HalG };
struct Fighter {
    unsigned bundle, model, motion;
};
constexpr unsigned first = 5557;
constexpr Fighter fighters[] = {{}, {first, 962, 14}, {first + 1, 956, 7}};
inline std::atomic<uint32_t> owners[4]{};
inline std::atomic<unsigned> available{};
inline bool enabled = false;
inline bool wind_pack = false, ventus = false;
constexpr unsigned camera_base = first + 102;
constexpr unsigned klaus_shots[] = {
    1736, 1737, 1738, 1739, 1740, 1741, 1742, 1743, 1744, 1745, 1746,
    1747, 1748, 1749, 1919, 1920, 1921, 1922, 1923, 1981, 1999, 2016
};
// Populated once from the mounted PAL motion files, including older packs.
inline uint64_t jewls_moves = 0;
inline bool from_jewls(unsigned move) { return (jewls_moves >> move) & 1; }
inline std::atomic<unsigned> selected[4]{};
inline std::atomic<unsigned> team_for[4]{};
inline unsigned actor_for_deck(unsigned deck)
{
    for (unsigned p = 0; p < 4; ++p) {
        const unsigned actor = selected[p].load();
        if (actor && team_for[p] == deck) return actor;
    }
    return Base;
}
inline uint32_t selector{};
inline unsigned column[4]{};
constexpr float tile_x(unsigned actor) { return actor == Alice ? 1067.f : 1055.f; }
constexpr float tile_y(unsigned actor) { return actor == Alice ? 439.f : 520.f; }
constexpr unsigned hit_tile(float x, float y)
{
    for (unsigned actor : {Alice, HalG}) {
        const float dy = y - tile_y(actor);
        const float dx = x - tile_x(actor) + 12.f * dy / 81.f;
        if (dy >= -40 && dy < 41 && dx >= -41 && dx < 41) return actor;
    }
    return Base;
}
inline std::atomic<unsigned> focus{}, last_flip{}, request{};
inline void reset()
{
    ventus = false;
    last_flip = 0;
    request = 0;
    available = 0;
    focus = 0;
    selector = 0;
    for (auto& row : column) row = Base;
    for (auto& actor : selected) actor = Base;
    for (auto& owner : owners) owner = 0;
}
}
