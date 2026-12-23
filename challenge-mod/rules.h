#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <string_view>
#include <vector>

#include "store_patch.h"
#include "challenge_plugin_abi.h"

namespace bakugan {

enum class ChallengeMode : int {
    Normal = 0,
    Hard = 1,
    Nuzlocke = 2,
    Randomlock = 3,
};

inline ChallengeMode parse_challenge_mode(std::string_view text) {
    if (text == "hard" || text == "Hard" || text == "HARD")
        return ChallengeMode::Hard;
    if (text == "nuzlocke" || text == "Nuzlocke" || text == "NUZLOCKE")
        return ChallengeMode::Nuzlocke;
    if (text == "randomlock" || text == "Randomlock" || text == "RANDOMLOCK")
        return ChallengeMode::Randomlock;
    return ChallengeMode::Normal;
}

inline const char *challenge_mode_name(ChallengeMode mode) {
    switch (mode) {
    case ChallengeMode::Hard:
        return "hard";
    case ChallengeMode::Nuzlocke:
        return "nuzlocke";
    case ChallengeMode::Randomlock:
        return "randomlock";
    case ChallengeMode::Normal:
    default:
        return "normal";
    }
}

inline bool is_nuzlocke_rules(ChallengeMode mode) {
    return mode == ChallengeMode::Nuzlocke || mode == ChallengeMode::Randomlock;
}

inline bool is_randomlock_rules(ChallengeMode mode) {
    return mode == ChallengeMode::Randomlock;
}

// Verified from D00.BIN: 62_Leonidas and 63_OmegaLeonidas.
inline bool is_leonidas_species(uint32_t species) {
    return species == 62u || species == 63u;
}

inline uint32_t splitmix32(uint32_t &state) {
    state += 0x9E3779B9u;
    uint32_t z = state;
    z = (z ^ (z >> 16)) * 0x85EBCA6Bu;
    z = (z ^ (z >> 13)) * 0xC2B2AE35u;
    return z ^ (z >> 16);
}

// func_00251D84: save + 0x458 + 0x26F0 + 0x14 (0x117-byte buffer cleared at 0021E440).
// The disc card table at 0x5FB438 has 191 rows (0..190) before its 0x7FFF sentinel.
constexpr uint32_t kCardOwnership = 0x2B5Cu;
constexpr uint32_t kCardCount = 191u;

inline uint32_t replacement_card(const uint8_t *save, uint32_t seed, uint32_t requested) {
    if (!save || requested >= kCardCount)
        return kCardCount;
    uint32_t state = seed ^ (requested * 0xA3C59AC3u);
    const uint32_t start = splitmix32(state) % kCardCount;
    for (uint32_t i = 0; i < kCardCount; ++i) {
        const uint32_t id = (start + i) % kCardCount;
        if (id != requested && !save[kCardOwnership + id])
            return id;
    }
    return !save[kCardOwnership + requested] ? requested : kCardCount;
}

struct Balance {
    uint32_t cap;
    uint32_t bonus;
    uint32_t stats;
};

constexpr Balance tournament_balance(uint32_t index) {
    const uint32_t cap = 2u + (std::min)(index, 5u);
    return {cap, cap * 15u, 10u};
}

struct ChallengeRules {
    bool cpu, arena, power, stats, upgrades, prices, rewards;
};

const ChallengeRules &challenge_rules();
Balance active_balance(uint32_t save);
void challenge_begin_battle(uint32_t battle, uint32_t save, uint32_t decks);
uint32_t challenge_random_attribute();

constexpr uint32_t price_150(uint32_t price) {
    return static_cast<uint32_t>(std::min<uint64_t>(9999999u, uint64_t(price) * 3 / 2));
}

constexpr uint32_t reward_70(uint32_t bp) {
    return static_cast<uint32_t>(uint64_t(bp) * 7 / 10);
}

constexpr uint32_t kShopRows = 39;
inline uint32_t shop_va = kStoreTableBaseVa;
inline uint32_t kCardTable = port_va(0x5FB438u);
inline uint32_t kUpgradePrices = shop_va + 0x314u;
constexpr uint32_t kTournamentTable = 0x681030u;

inline void patch_prices(uint8_t *vm) {
    for (uint32_t i = 0; i < kShopRows; ++i) {
        auto *row = vm + shop_va + i * 20;
        if (i == 38 && detail::read_be32(row) != 66)
            continue;
        detail::write_be32(row + 4, price_150(detail::read_be32(row + 4)));
    }
    for (uint32_t i = 0; i < 9; ++i) {
        auto *p = vm + kUpgradePrices + i * 4;
        detail::write_be32(p, price_150(detail::read_be32(p)));
    }
    // The disc table has kCardCount (191) rows before its 0x7FFF sentinel.
    for (uint32_t i = 0; i < kCardCount; ++i) {
        auto *p = vm + kCardTable + i * 24 + 20;
        const auto price = (std::min)(65535u, price_150((uint32_t(p[0]) << 8) | p[1]));
        p[0] = uint8_t(price >> 8);
        p[1] = uint8_t(price);
    }
}

// func_00244F9C reads round +1 into field difficulty (+882), and
// each opponent +9 into CPU level (+21C). Leave deck IDs untouched.
inline void patch_story_difficulty(uint8_t *vm, size_t size, const ChallengeRules &rules) {
    constexpr uint8_t rounds[] = {3, 4, 3, 5, 4, 7};
    for (size_t t = 0; t < 6; ++t) {
        const auto *record = vm + kTournamentTable + t * 12;
        const uint32_t base = detail::read_be32(record + 8);
        if (record[4] != rounds[t] || base != detail::read_be32(record) + 8 ||
            base < 0x10000 || uint64_t(base) + rounds[t] * 28 > size)
            continue;
        for (unsigned j = 0; j < rounds[t]; ++j) {
            auto *round = vm + base + j * 28;
            if (rules.arena && round[1] < 2)
                round[1] = 2;
            for (unsigned p = 4; rules.cpu && p < 28; p += 8)
                if (detail::read_be32(round + p) != UINT32_MAX && round[p + 5] < 2)
                    round[p + 5] = 2;
        }
    }
}

// The source deck (r4 of 0009C0A4) is separate from the live battle vector.
// Never derive a bonus from a previous result, even on a rematch.
inline void scale_cpu(uint8_t *row, const uint8_t *original, Balance b) {
    const uint32_t g = (uint32_t(original[8]) << 8) | original[9];
    if (g && b.bonus) {
        const auto boosted = (std::min)(65535u, g + b.bonus);
        row[8] = uint8_t(boosted >> 8);
        row[9] = uint8_t(boosted);
    }
    for (unsigned i = 11; b.stats && i < 16; ++i)
        row[i] = uint8_t((std::min)(100u, original[i] + b.stats));
}

// Keep an immutable copy so loading a different save cannot reshuffle
// an already filtered table or apply price multipliers twice.
struct ShopVariants {
    std::array<std::array<uint8_t, 6>, kShopRows> allowed{};

    void capture(const uint8_t *vm) {
        allowed = {};
        for (unsigned i = 0; i < kShopRows; ++i) {
            const auto *row = vm + shop_va + i * 20;
            if (i != 38 || detail::read_be32(row) == 66)
                std::copy_n(row + 12, 6, allowed[i].begin());
        }
    }

    void distribute(uint8_t *vm, uint32_t seed) const {
        unsigned counts[6]{};
        // Allocate the constrained species (Preyas family and Naga) first.
        for (int choices = 1; choices <= 6; ++choices) {
            for (unsigned i = 0; i < kShopRows; ++i) {
                const auto &attrs = allowed[i];
                if (std::count_if(attrs.begin(), attrs.end(), [](auto v) { return v != 0; }) != choices)
                    continue;
                unsigned best = 6, first = splitmix32(seed) % 6;
                for (unsigned j = 0; j < 6; ++j) {
                    const unsigned a = (first + j) % 6;
                    if (attrs[a] && (best == 6 || counts[a] < counts[best]))
                        best = a;
                }
                auto *row = vm + shop_va + i * 20 + 12;
                std::fill_n(row, 6, 0);
                row[best] = attrs[best];
                ++counts[best];
            }
        }
    }
};

struct LostBakugan {
    uint32_t species = 0;
    uint32_t attr = 0;
    bool operator==(const LostBakugan &) const = default;
};

class NuzlockeTracker {
public:
    ChallengeMode mode = ChallengeMode::Normal;
    uint32_t seed = 0;
    std::vector<LostBakugan> lost;

    bool is_lost(uint32_t species, uint32_t attr) const;
    // Returns false if species is Leonidas (immune) or already recorded.
    bool remove_defeated(uint8_t *save, uint32_t species, uint32_t attr);
    bool mark_lost(uint32_t species, uint32_t attr);

    // Per-match 3-Bakugan rotation lock: after a missed throw or ring-out,
    // a slot cannot be re-selected until all other active slots have been used.
    void reset_match_locks();
    void on_miss_or_ringout(uint32_t slot);
    void on_slot_used(uint32_t slot);
    bool can_select_slot(uint32_t slot) const;

    bool save_sidecar(const std::wstring &path) const;
    bool load_sidecar(const std::wstring &path);

private:
    std::array<bool, 3> locked_{};
    std::array<bool, 3> used_since_lock_{};
};

void challenge_bind_slot(const std::wstring &slot_dir);
void challenge_on_savedata_complete(int is_save, const char *dir_name, const char *save_path);

ChallengeMode challenge_active_mode();
uint32_t challenge_active_seed();
void challenge_observe_battle_tick(uint32_t battle_self, uint32_t app_va, uint32_t save_va, uint32_t prev);
NuzlockeTracker &challenge_tracker();

} // namespace bakugan
