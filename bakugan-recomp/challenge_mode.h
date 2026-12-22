#pragma once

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

inline bool is_hard_rules(ChallengeMode mode) {
    return mode != ChallengeMode::Normal;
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

constexpr uint32_t kChallengeUpgradeCap = 5u;

inline bool apply_challenge_store_patch(uint8_t *vm, size_t vm_size,
                                        ChallengeMode mode, uint32_t seed) {
    if (mode == ChallengeMode::Normal)
        return false;
    if (!vm || vm_size < kStoreTableBaseVa + 38u * 20u)
        return false;

    uint32_t rng = seed ? seed : 0xB4C06A11u;
    for (uint32_t slot = 0; slot < 38u; ++slot) {
        const uint32_t entry_va = kStoreTableBaseVa + slot * 20u;
        const uint32_t price = detail::read_be32(vm + entry_va + 4u);
        if (price > 0u) {
            const uint64_t doubled = static_cast<uint64_t>(price) * 2ull;
            detail::write_be32(vm + entry_va + 4u,
                               doubled > 9999999u ? 9999999u : static_cast<uint32_t>(doubled));
        }

        if (is_nuzlocke_rules(mode)) {
            uint8_t avail[6]{};
            std::memcpy(avail, vm + entry_va + 12u, 6u);
            uint32_t valid[6]{};
            uint32_t n = 0;
            for (uint32_t a = 0; a < 6u; ++a) {
                if (avail[a] != 0u)
                    valid[n++] = a;
            }
            if (n > 1u) {
                const uint32_t keep = is_randomlock_rules(mode)
                                          ? valid[splitmix32(rng) % n]
                                          : valid[0];
                std::memset(avail, 0, sizeof(avail));
                avail[keep] = 1u;
                std::memcpy(vm + entry_va + 12u, avail, 6u);
            }
        }
    }
    return true;
}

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

// Per-slot sidecar inspection and non-destructive mode separation.
ChallengeMode read_slot_challenge_mode(const std::wstring &slot_dir);
bool clone_save_slot_for_mode(const std::wstring &src_slot_dir,
                              const std::string &src_dir_name,
                              ChallengeMode target_mode,
                              uint32_t seed,
                              std::string &out_new_dir_name,
                              std::wstring &out_new_slot_dir);
bool allocate_fresh_slot_for_mode(const std::wstring &src_slot_dir,
                                  const std::string &src_dir_name,
                                  ChallengeMode target_mode,
                                  uint32_t seed,
                                  std::string &out_new_dir_name,
                                  std::wstring &out_new_slot_dir);
void challenge_bind_slot(const std::wstring &slot_dir);
void challenge_on_savedata_complete(int is_save, const char *dir_name, const char *save_path);

// Runtime integration (initialized once on boot when mode != Normal).
void challenge_init(const std::wstring &data_root, uint8_t *vm_base, size_t vm_size);
ChallengeMode challenge_active_mode();
uint32_t challenge_active_seed();
void challenge_install_hooks();
void challenge_observe_battle_tick(uint32_t battle_self, uint32_t app_va, uint32_t save_va);
const challenge_plugin::PluginApi *challenge_loaded_plugin();
NuzlockeTracker &challenge_tracker();

} // namespace bakugan
