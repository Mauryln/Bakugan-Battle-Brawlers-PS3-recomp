#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <utility>

#include "port_region.h"

namespace bakugan {

constexpr uint32_t kStoreTableBaseVa = port_va(0x624920u);
constexpr uint32_t kBakuganParamBaseVa = port_va(0x5FAC70u);
constexpr uint32_t kModelTableBaseVa = port_va(0x5FDD68u);
constexpr uint32_t kStoreTerrorclawVa = port_va(0x624B64u);
constexpr uint32_t kStoreManionVa = port_va(0x624B8Cu);
constexpr uint32_t kStoreRavenoidVa = port_va(0x624BA0u);
constexpr uint32_t kStoreWariusVa = port_va(0x624BB4u);
constexpr uint32_t kStoreNagaSlotVa = port_va(0x624C18u);
constexpr uint32_t kModelManionRowVa = port_va(0x5FE2A8u);
constexpr uint32_t kNagaParamVa = port_va(0x5FB2A0u);
constexpr uint32_t kNagaModelRowVa = port_va(0x5FE398u);
constexpr uint32_t kNagaAudioPasVa = port_va(0x603D0Au);
constexpr uint32_t kNagaAttackEffectRowVa = port_va(0x60AE78u);
constexpr uint32_t kPreyasRouletteAttrsVa = port_va(0x604B34u);
constexpr uint32_t kUnlockRule3Va = port_va(0x6810F4u);
constexpr uint32_t kUnlockRule4Va = port_va(0x681110u);
constexpr uint32_t kUnlockRule6Va = port_va(0x681148u);
constexpr uint32_t kUnlockRule7Va = port_va(0x681164u);
constexpr uint32_t kUnlockPair3Va = port_va(0x624C9Cu);
constexpr uint32_t kUnlockPair4Va = port_va(0x624CA4u);
constexpr uint32_t kUnlockPair6Va = port_va(0x624CB4u);
constexpr uint32_t kUnlockPair7Va = port_va(0x624CBCu);
constexpr uint32_t kCameraPenTableBaseVa = port_va(0x6C82A0u);
constexpr uint32_t kNagaCameraPenRowVa = port_va(0x6C8E7Cu);
constexpr uint32_t kDualHydranoidAudioPasVa = port_va(0x603CA2u);
constexpr uint32_t kDualHydranoidAttackEffectRowVa = port_va(0x60A998u);
constexpr uint32_t kDualHydranoidCameraPenRowVa = port_va(0x6C8524u);
constexpr uint32_t kAlphaParamVa = port_va(0x5FB2B8u);
constexpr uint32_t kAlphaModelRowVa = port_va(0x5FE3B0u);
constexpr uint32_t kAlphaAudioPasVa = port_va(0x603D0Cu);
constexpr uint32_t kAlphaAttackEffectRowVa = port_va(0x60AE90u);
constexpr uint32_t kAlphaCameraPenRowVa = port_va(0x6C8EAAu);
constexpr uint32_t kUnlockRule14Va = port_va(0x681228u);
constexpr uint32_t kUnlockPair14Va = port_va(0x624CF4u);
// Unmapped PT_LOAD gap (0x67A3E0..0x680000) in continuous VM RAM: holds 20-byte store slot 39.
constexpr uint32_t kStoreAlphaSlotVa = port_va(0x67A400u);
constexpr uint32_t kStoreBakuganCountVa = port_va(0x624C58u);
constexpr uint32_t kAlphaModelBundleBase = 5385u;
constexpr size_t kStorePatchMinVmSize = 0x681164u;
constexpr size_t kNagaPatchMinVmSize = 0x6C8EC0u;
constexpr size_t kAlphaPatchMinVmSize = 0x6C8EE0u;

inline bool &alpha_hydranoid_store_active() {
    static bool active = false;
    return active;
}

namespace detail {

inline uint32_t read_be32(const uint8_t *p) {
    return (static_cast<uint32_t>(p[0]) << 24) |
           (static_cast<uint32_t>(p[1]) << 16) |
           (static_cast<uint32_t>(p[2]) << 8) |
           static_cast<uint32_t>(p[3]);
}

inline void write_be32(uint8_t *p, uint32_t v) {
    p[0] = static_cast<uint8_t>((v >> 24) & 0xFFu);
    p[1] = static_cast<uint8_t>((v >> 16) & 0xFFu);
    p[2] = static_cast<uint8_t>((v >> 8) & 0xFFu);
    p[3] = static_cast<uint8_t>(v & 0xFFu);
}

template <size_t N>
inline bool match_bytes(const uint8_t *vm, uint32_t va, const std::array<uint8_t, N> &expected) {
    return std::memcmp(vm + va, expected.data(), N) == 0;
}

template <size_t N>
inline bool match_be32s(const uint8_t *vm, uint32_t va, const std::array<uint32_t, N> &expected) {
    for (size_t i = 0; i < N; ++i) {
        if (read_be32(vm + va + i * 4) != expected[i])
            return false;
    }
    return true;
}

inline void patch_unlock_rule(uint8_t *vm, uint32_t rule_va, uint32_t pair_va, uint32_t store_idx) {
    // Rules 3/4/6 are unused (0,3) no-ops in 0x6240CC; setting cond=0 unlocks them without save edits.
    std::memset(vm + rule_va, 0, 20);
    write_be32(vm + pair_va, store_idx);
    write_be32(vm + pair_va + 4, 0u);
}

} // namespace detail

inline bool apply_hidden_bakugan_store_patch(uint8_t *vm, size_t vm_size) {
    if (!vm || vm_size < kStorePatchMinVmSize)
        return false;

    static constexpr std::array<uint8_t, 20> kVanillaTerrorclaw = {
        0x00, 0x00, 0x00, 0x32, 0x00, 0x00, 0x2E, 0xE0, 0x00, 0x00,
        0x01, 0x0E, 0x01, 0x01, 0x01, 0x01, 0x01, 0x00, 0x00, 0x0C};
    static constexpr std::array<uint8_t, 20> kVanillaManion = {
        0x00, 0x00, 0x00, 0x38, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        0x00, 0xE6, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x0F};
    static constexpr std::array<uint8_t, 20> kVanillaRavenoid = {
        0x00, 0x00, 0x00, 0x3A, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        0x00, 0xFA, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x10};
    static constexpr std::array<uint8_t, 20> kVanillaWarius = {
        0x00, 0x00, 0x00, 0x3C, 0x00, 0x00, 0x13, 0x88, 0x00, 0x00,
        0x00, 0xFA, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x11};
    static constexpr std::array<uint32_t, 6> kVanillaManionModels = {655u, 655u, 655u, 661u, 655u, 667u};
    static constexpr std::array<uint32_t, 7> kVanillaRule3 = {1u, 1u, 0xFFFFFFFFu, 0u, 0u, kUnlockPair3Va, 1u};
    static constexpr std::array<uint32_t, 7> kVanillaRule4 = {1u, 1u, 1u, 0u, 0u, kUnlockPair4Va, 1u};
    static constexpr std::array<uint32_t, 7> kVanillaRule6 = {1u, 2u, 0xFFFFFFFFu, 0u, 0u, kUnlockPair6Va, 1u};
    static constexpr std::array<uint32_t, 2> kVanillaNoopPair = {0u, 3u};

    if (!detail::match_bytes(vm, kStoreTerrorclawVa, kVanillaTerrorclaw) ||
        !detail::match_bytes(vm, kStoreManionVa, kVanillaManion) ||
        !detail::match_bytes(vm, kStoreRavenoidVa, kVanillaRavenoid) ||
        !detail::match_bytes(vm, kStoreWariusVa, kVanillaWarius) ||
        !detail::match_be32s(vm, kModelManionRowVa, kVanillaManionModels) ||
        !detail::match_be32s(vm, kUnlockRule3Va, kVanillaRule3) ||
        !detail::match_be32s(vm, kUnlockRule4Va, kVanillaRule4) ||
        !detail::match_be32s(vm, kUnlockRule6Va, kVanillaRule6) ||
        !detail::match_be32s(vm, kUnlockPair3Va, kVanillaNoopPair) ||
        !detail::match_be32s(vm, kUnlockPair4Va, kVanillaNoopPair) ||
        !detail::match_be32s(vm, kUnlockPair6Va, kVanillaNoopPair)) {
        return false;
    }

    // Terrorclaw (idx 29, sp=50): enable Ventus (WI); 50_Terrorclaw_WI is already linked at 0x5FE218.
    vm[kStoreTerrorclawVa + 17] = 1u;

    // Manion (sp=56): WA/DA keep vanilla bundle 655. D00 5391/5385 contain an
    // unfinished sphere rig (Dragonoid outline mesh and mismatched bind poses).

    // Manion (idx 31, sp=56): 5000 BP, WA/EA/LI/DA/WI.
    detail::write_be32(vm + kStoreManionVa + 4, 5000u);
    static constexpr std::array<uint8_t, 6> kManionAvail = {0u, 1u, 1u, 1u, 1u, 1u};
    std::memcpy(vm + kStoreManionVa + 12, kManionAvail.data(), kManionAvail.size());

    // Ravenoid (idx 32, sp=58): 5000 BP, FI/LI/WI.
    detail::write_be32(vm + kStoreRavenoidVa + 4, 5000u);
    static constexpr std::array<uint8_t, 6> kRavenoidAvail = {1u, 0u, 0u, 1u, 0u, 1u};
    std::memcpy(vm + kStoreRavenoidVa + 12, kRavenoidAvail.data(), kRavenoidAvail.size());

    // Warius (idx 33, sp=60): keep 5000 BP, FI/WA/DA (leave duplicate idx 38 at 0x624C18 untouched).
    static constexpr std::array<uint8_t, 6> kWariusAvail = {1u, 1u, 0u, 0u, 1u, 0u};
    std::memcpy(vm + kStoreWariusVa + 12, kWariusAvail.data(), kWariusAvail.size());

    detail::patch_unlock_rule(vm, kUnlockRule3Va, kUnlockPair3Va, 31u);
    detail::patch_unlock_rule(vm, kUnlockRule4Va, kUnlockPair4Va, 32u);
    detail::patch_unlock_rule(vm, kUnlockRule6Va, kUnlockPair6Va, 33u);

    return true;
}

inline bool apply_naga_store_patch(uint8_t *vm, size_t vm_size) {
    if (!vm || vm_size < kNagaPatchMinVmSize)
        return false;

    static constexpr std::array<uint8_t, 24> kVanillaNagaParam = {};
    static constexpr std::array<uint32_t, 6> kVanillaNagaModels = {811u, 811u, 811u, 811u, 811u, 811u};
    static constexpr std::array<uint8_t, 2> kVanillaNagaPas = {0x15u, 0x73u}; // 5491 = sound/g_00dra.pas
    static constexpr std::array<uint32_t, 6> kVanillaNagaAttackEffects = {0u, 0u, 0u, 0u, 0u, 0u};
    static constexpr std::array<uint8_t, 46> kVanillaNagaCameraPen = {
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x04, 0x00, 0x00,
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xFF, 0xE7, 0x00, 0x03, 0xFF, 0xE8,
        0xFF, 0xE5, 0xFF, 0xEA, 0x00, 0x04, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01,
        0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x00};
    static constexpr std::array<uint8_t, 20> kVanillaWariusDupSlot38 = {
        0x00, 0x00, 0x00, 0x3C, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        0x00, 0xFA, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x11};
    static constexpr std::array<uint32_t, 7> kVanillaRule7 = {1u, 2u, 1u, 0u, 0u, kUnlockPair7Va, 1u};
    static constexpr std::array<uint32_t, 2> kVanillaNoopPair = {0u, 3u};

    if (!detail::match_bytes(vm, kNagaParamVa, kVanillaNagaParam) ||
        !detail::match_be32s(vm, kNagaModelRowVa, kVanillaNagaModels) ||
        !detail::match_bytes(vm, kNagaAudioPasVa, kVanillaNagaPas) ||
        !detail::match_be32s(vm, kNagaAttackEffectRowVa, kVanillaNagaAttackEffects) ||
        !detail::match_bytes(vm, kNagaCameraPenRowVa, kVanillaNagaCameraPen) ||
        !detail::match_bytes(vm, kStoreNagaSlotVa, kVanillaWariusDupSlot38) ||
        !detail::match_be32s(vm, kUnlockRule7Va, kVanillaRule7) ||
        !detail::match_be32s(vm, kUnlockPair7Va, kVanillaNoopPair)) {
        return false;
    }

    // Reuse Dragonoid's attack/battle .pen camera row to match 815.bin clips, routing
    // Attack 1 (slot 1, +2) to Dragonoid's beam .pen (-26 = dragonoid_04_A.pen) too,
    // and assign the Darkus energy beam effect ID (793 from 0x60B010) to Naga's attack row.
    std::memcpy(vm + kNagaCameraPenRowVa, vm + kCameraPenTableBaseVa, kVanillaNagaCameraPen.size());
    vm[kNagaCameraPenRowVa + 2u] = 0xFFu;
    vm[kNagaCameraPenRowVa + 3u] = 0xE6u;
    for (uint32_t i = 0; i < 6u; ++i)
        detail::write_be32(vm + kNagaAttackEffectRowVa + i * 4u, 793u);

    // Master BakuganParam row for sp=66 (Naga): 470G, stats 4/4/4/3/4 (x10), Darkus only, tier 3.
    static constexpr std::array<uint8_t, 24> kNagaParam = {
        0x00, 0x00, 0x01, 0xD6,             // base G-Power = 470
        40u,  40u,  40u,  30u,  40u,        // speed, defense, accel, endurance, jump
        0u,   0u,   0u,   0u,   1u,   0u,   // avail [FI, WA, EA, LI, DA, WI] -> Darkus
        0u,   0u,   0u,   0u,   0u,   0u,
        3u,   0u,   0u,                     // upgrade tier = 3 (matches all playable Bakugan)
    };
    std::memcpy(vm + kNagaParamVa, kNagaParam.data(), kNagaParam.size());

    // Store slot 38 (replaces unused Warius #2 duplicate): sp=66, 500 BP, 470G, Darkus, order=38.
    static constexpr std::array<uint8_t, 20> kStoreNagaEntry = {
        0x00, 0x00, 0x00, 0x42,             // species_id = 66 (Naga)
        0x00, 0x00, 0x01, 0xF4,             // price = 500 BP
        0x00, 0x00, 0x01, 0xD6,             // base_g = 470
        0u,   0u,   0u,   0u,   1u,   0u,   // avail -> Darkus
        0u,   0x26u,                        // flag_12 = 0, sort_order = 38 (after Battle Ax Vladitor)
    };
    std::memcpy(vm + kStoreNagaSlotVa, kStoreNagaEntry.data(), kStoreNagaEntry.size());

    // Unlock slot 38 via unused vanilla no-op Rule 7 without touching save data.
    detail::patch_unlock_rule(vm, kUnlockRule7Va, kUnlockPair7Va, 38u);
    return true;
}

inline bool apply_alpha_hydranoid_store_patch(uint8_t *vm, size_t vm_size) {
    if (!vm || vm_size < kAlphaPatchMinVmSize)
        return false;

    static constexpr std::array<uint8_t, 24> kVanillaAlphaParam = {};
    static constexpr std::array<uint32_t, 6> kVanillaAlphaModels = {43u, 43u, 43u, 43u, 43u, 43u};
    static constexpr std::array<uint32_t, 7> kVanillaRule14 = {1u, 4u, 1u, 0u, 0u, kUnlockPair14Va, 1u};
    static constexpr std::array<uint32_t, 2> kVanillaNoopPair = {0u, 3u};

    if (!detail::match_bytes(vm, kAlphaParamVa, kVanillaAlphaParam) ||
        !detail::match_be32s(vm, kAlphaModelRowVa, kVanillaAlphaModels) ||
        !detail::match_be32s(vm, kUnlockRule14Va, kVanillaRule14) ||
        !detail::match_be32s(vm, kUnlockPair14Va, kVanillaNoopPair) ||
        detail::read_be32(vm + kStoreBakuganCountVa) != 39u) {
        return false;
    }

    // Reuse Dual Hydranoid's audio bank, attack effects, and battle camera row for sp=67.
    std::memcpy(vm + kAlphaAudioPasVa, vm + kDualHydranoidAudioPasVa, 2u);
    std::memcpy(vm + kAlphaAttackEffectRowVa, vm + kDualHydranoidAttackEffectRowVa, 24u);
    std::memcpy(vm + kAlphaCameraPenRowVa, vm + kDualHydranoidCameraPenRowVa, 46u);

    for (uint32_t i = 0; i < 6u; ++i)
        detail::write_be32(vm + kAlphaModelRowVa + i * 4u, kAlphaModelBundleBase);

    // Master BakuganParam row for sp=67 (Alpha Hydranoid): 480G, stats 5/4/4/4/4 (x10), all 6 attrs, tier 3.
    static constexpr std::array<uint8_t, 24> kAlphaParam = {
        0x00, 0x00, 0x01, 0xE0,             // base G-Power = 480
        50u,  40u,  40u,  40u,  40u,        // speed, defense, accel, endurance, jump
        1u,   1u,   1u,   1u,   1u,   1u,   // avail [FI, WA, EA, LI, DA, WI]
        0u,   0u,   0u,   0u,   0u,   0u,
        3u,   0u,   0u,                     // upgrade tier = 3
    };
    std::memcpy(vm + kAlphaParamVa, kAlphaParam.data(), kAlphaParam.size());

    // Store slot 39 (served via func_0026D1B0/func_0026D3B4): sp=67, 500 BP, 480G, all 6 attrs, order=39.
    static constexpr std::array<uint8_t, 20> kStoreAlphaEntry = {
        0x00, 0x00, 0x00, 0x43,             // species_id = 67 (Alpha Hydranoid)
        0x00, 0x00, 0x01, 0xF4,             // price = 500 BP
        0x00, 0x00, 0x01, 0xE0,             // base_g = 480
        1u,   1u,   1u,   1u,   1u,   1u,   // avail -> all 6 attributes
        0u,   0x27u,                        // flag_12 = 0, sort_order = 39 (after White Naga)
    };
    std::memcpy(vm + kStoreAlphaSlotVa, kStoreAlphaEntry.data(), kStoreAlphaEntry.size());

    // Unlock slot 39 via unused vanilla no-op Rule 14 and extend shop count 39 -> 40.
    detail::patch_unlock_rule(vm, kUnlockRule14Va, kUnlockPair14Va, 39u);
    detail::write_be32(vm + kStoreBakuganCountVa, 40u);
    alpha_hydranoid_store_active() = true;
    return true;
}

/* Preyas and its evolutions are Aquos in the shop, but keep their native
 * battle attributes: Preyas rolls Aquos/Subterra/Darkus, Angelo is Aquos/Haos
 * and Diablo is Aquos/Pyrus. */
inline bool is_preyas_family_species(uint32_t sp) {
    return sp == 6u || sp == 7u || sp == 8u || sp == 72u || sp == 81u || sp == 82u;
}

inline const std::array<uint8_t, 6> &preyas_battle_attrs(uint32_t sp) {
    static constexpr std::array<uint8_t, 6> kPreyas = {0u, 1u, 1u, 0u, 1u, 0u};
    static constexpr std::array<uint8_t, 6> kAngelo = {0u, 1u, 0u, 1u, 0u, 0u};
    static constexpr std::array<uint8_t, 6> kDiablo = {1u, 1u, 0u, 0u, 0u, 0u};
    if (sp == 6u || sp == 72u)
        return kPreyas;
    if (sp == 7u || sp == 81u)
        return kAngelo;
    return kDiablo;
}

inline bool apply_all_attributes_store_patch(uint8_t *vm, size_t vm_size) {
    if (!vm || vm_size < kStoreTableBaseVa + 38u * 20u)
        return false;

    // Verify slot 0 (Dragonoid: sp=0, 20000 BP, 340G) and slot 37 (Battle Ax Vladitor: sp=65, 100000 BP, 470G).
    static constexpr std::array<uint32_t, 3> kSlot0Header = {0u, 20000u, 340u};
    static constexpr std::array<uint32_t, 3> kSlot37Header = {65u, 100000u, 470u};
    if (!detail::match_be32s(vm, kStoreTableBaseVa, kSlot0Header) ||
        !detail::match_be32s(vm, kStoreTableBaseVa + 37u * 20u, kSlot37Header)) {
        return false;
    }

    static constexpr std::array<uint8_t, 6> kAllAttrs = {1u, 1u, 1u, 1u, 1u, 1u};
    static constexpr std::array<uint8_t, 6> kAquosOnly = {0u, 1u, 0u, 0u, 0u, 0u};
    for (uint32_t slot = 0; slot < 38u; ++slot) {
        const uint32_t entry_va = kStoreTableBaseVa + slot * 20u;
        const uint32_t sp = detail::read_be32(vm + entry_va);
        const auto &shop_attrs = is_preyas_family_species(sp) ? kAquosOnly : kAllAttrs;
        std::memcpy(vm + entry_va + 12u, shop_attrs.data(), shop_attrs.size());
        if (sp < 66u) {
            const uint32_t param_va = kBakuganParamBaseVa + sp * 24u;
            const auto &battle_attrs =
                is_preyas_family_species(sp) ? preyas_battle_attrs(sp) : kAllAttrs;
            std::memcpy(vm + param_va + 9u, battle_attrs.data(), battle_attrs.size());
        }
    }

    /* Player-owned main-character Bakugan remap to PM species 70..82 in battle.
     * Enable all 6 attributes in BakuganParam[70..82] and redirect ModelTable[70..82]
     * to the full partner rows (0..14) so Dragonoid, Hydranoid, Delta Dragonoid,
     * Dual Hydranoid, Tigrerra, etc. retain their horns and complete geometry. */
    static constexpr std::array<std::pair<uint32_t, uint32_t>, 13> kPmToPartner = {{
        {70u, 0u},  {71u, 4u},  {72u, 6u},  {73u, 9u},  {74u, 11u}, {75u, 13u},
        {76u, 1u},  {77u, 5u},  {78u, 10u}, {79u, 12u}, {80u, 14u}, {81u, 7u}, {82u, 8u},
    }};
    for (const auto &[pm_sp, partner_sp] : kPmToPartner) {
        const uint32_t pm_param_va = kBakuganParamBaseVa + pm_sp * 24u;
        if (pm_param_va + 24u <= vm_size) {
            const auto &battle_attrs =
                is_preyas_family_species(pm_sp) ? preyas_battle_attrs(pm_sp) : kAllAttrs;
            std::memcpy(vm + pm_param_va + 9u, battle_attrs.data(), battle_attrs.size());
        }
    }
    const uint32_t pm70_row_va = kModelTableBaseVa + 70u * 24u;
    const uint32_t pm75_row_va = kModelTableBaseVa + 75u * 24u;
    if (kModelTableBaseVa + 83u * 24u <= vm_size &&
        detail::read_be32(vm + pm70_row_va) == 817u &&
        detail::read_be32(vm + pm75_row_va) == 859u) {
        for (const auto &[pm_sp, partner_sp] : kPmToPartner) {
            std::memcpy(vm + kModelTableBaseVa + pm_sp * 24u,
                        vm + kModelTableBaseVa + partner_sp * 24u,
                        24u);
        }
    }
    return true;
}

/* Fixed 2x3 Preyas Attribute Roulette table:
 * row 0 (original 3): Aquos (1), Subterra (2), Darkus (4)
 * row 1 (added 3):    Pyrus (0), Ventus (5), Haos (3) */
constexpr std::array<uint32_t, 6> kPreyasAllRouletteAttrs = {1u, 2u, 4u, 0u, 5u, 3u};

inline uint32_t preyas_roulette_initial_idx(uint32_t current_attr) {
    for (uint32_t i = 0; i < 6u; ++i) {
        if (kPreyasAllRouletteAttrs[i] == current_attr)
            return i;
    }
    return 0u; // Default to Aquos.
}

inline uint32_t preyas_roulette_step(uint32_t idx, int dx, int dy) {
    uint32_t row = (idx < 6u) ? (idx / 3u) : 0u;
    uint32_t col = (idx < 6u) ? (idx % 3u) : 0u;
    if (dx != 0)
        col = static_cast<uint32_t>((static_cast<int>(col) + dx + 3) % 3);
    if (dy != 0)
        row = static_cast<uint32_t>((static_cast<int>(row) + dy + 2) % 2);
    return row * 3u + col;
}

/* Picks the 3 attributes for Preyas's Attribute Roulette:
 * slot 0 (left) = Preyas's current attribute; slots 1 & 2 = 2 distinct random other attributes. */
inline std::array<uint32_t, 3> choose_preyas_roulette_attrs(uint32_t current_attr, uint32_t seed) {
    const uint32_t left = (current_attr < 6u) ? current_attr : 1u;
    std::array<uint32_t, 5> others{};
    size_t n = 0;
    for (uint32_t a = 0; a < 6u; ++a) {
        if (a != left)
            others[n++] = a;
    }
    uint32_t s = seed ^ 0x9E3779B9u;
    s ^= s >> 16;
    s *= 0x85EBCA6Bu;
    s ^= s >> 13;
    s *= 0xC2B2AE35u;
    s ^= s >> 16;
    const size_t i1 = s % 5u;
    const uint32_t mid = others[i1];
    others[i1] = others[4u];
    const size_t i2 = (s / 5u) % 4u;
    const uint32_t right = others[i2];
    return {left, mid, right};
}

} // namespace bakugan
