#include <cassert>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <vector>

#include "challenge_mode.h"

extern "C" uint8_t *vm_base = nullptr;

int main() {
    using namespace bakugan;

    assert(parse_challenge_mode("normal") == ChallengeMode::Normal);
    assert(parse_challenge_mode("hard") == ChallengeMode::Hard);
    assert(parse_challenge_mode("nuzlocke") == ChallengeMode::Nuzlocke);
    assert(parse_challenge_mode("randomlock") == ChallengeMode::Randomlock);
    assert(parse_challenge_mode("unknown") == ChallengeMode::Normal);

    assert(is_leonidas_species(62u));
    assert(is_leonidas_species(63u));
    assert(!is_leonidas_species(0u));
    assert(!is_leonidas_species(64u));

    // Verify Hard doubles prices and Nuzlocke restricts to 1 attribute variant.
    std::vector<uint8_t> vm(kStoreTableBaseVa + 38u * 20u + 64u, 0);
    for (uint32_t i = 0; i < 38u; ++i) {
        const uint32_t va = kStoreTableBaseVa + i * 20u;
        detail::write_be32(vm.data() + va, i);
        detail::write_be32(vm.data() + va + 4u, 1000u + i * 100u);
        for (uint32_t a = 0; a < 6u; ++a)
            vm[va + 12u + a] = 1u;
    }
    std::vector<uint8_t> vm_hard = vm;
    assert(apply_challenge_store_patch(vm_hard.data(), vm_hard.size(), ChallengeMode::Hard, 42u));
    assert(detail::read_be32(vm_hard.data() + kStoreTableBaseVa + 4u) == 2000u);
    assert(vm_hard[kStoreTableBaseVa + 12u] == 1u && vm_hard[kStoreTableBaseVa + 13u] == 1u);

    std::vector<uint8_t> vm_nuz = vm;
    assert(apply_challenge_store_patch(vm_nuz.data(), vm_nuz.size(), ChallengeMode::Nuzlocke, 42u));
    assert(detail::read_be32(vm_nuz.data() + kStoreTableBaseVa + 4u) == 2000u);
    for (uint32_t i = 0; i < 38u; ++i) {
        uint32_t cnt = 0;
        for (uint32_t a = 0; a < 6u; ++a)
            cnt += vm_nuz[kStoreTableBaseVa + i * 20u + 12u + a];
        assert(cnt == 1u);
    }

    // Randomlock determinism with same seed.
    std::vector<uint8_t> vm_r1 = vm, vm_r2 = vm;
    assert(apply_challenge_store_patch(vm_r1.data(), vm_r1.size(), ChallengeMode::Randomlock, 12345u));
    assert(apply_challenge_store_patch(vm_r2.data(), vm_r2.size(), ChallengeMode::Randomlock, 12345u));
    assert(vm_r1 == vm_r2);

    // NuzlockeTracker: Leonidas immunity, loss recording, 3-slot lock cycle, atomic sidecar.
    NuzlockeTracker tr;
    tr.mode = ChallengeMode::Nuzlocke;
    tr.seed = 987654u;
    assert(!tr.mark_lost(62u, 0u));
    assert(!tr.mark_lost(63u, 4u));
    assert(tr.mark_lost(0u, 0u));
    assert(!tr.mark_lost(0u, 0u));
    assert(tr.is_lost(0u, 0u));
    assert(!tr.is_lost(62u, 0u));

    tr.on_miss_or_ringout(0u);
    assert(!tr.can_select_slot(0u));
    assert(tr.can_select_slot(1u));
    assert(tr.can_select_slot(2u));
    tr.on_slot_used(1u);
    assert(!tr.can_select_slot(0u));
    tr.on_slot_used(2u);
    assert(tr.can_select_slot(0u));

    const auto tmp = std::filesystem::temp_directory_path() / L"bakugan_challenge_test.json";
    std::filesystem::remove(tmp);
    assert(tr.save_sidecar(tmp.wstring()));
    NuzlockeTracker loaded;
    assert(loaded.load_sidecar(tmp.wstring()));
    assert(loaded.mode == ChallengeMode::Nuzlocke);
    assert(loaded.seed == 987654u);
    assert(loaded.lost.size() == 1u && loaded.is_lost(0u, 0u));
    std::filesystem::remove(tmp);

    // Per-slot challenge mode inspection, non-destructive clone, and fresh allocation.
    const auto slot_root = std::filesystem::temp_directory_path() / L"bakugan_slot_clone_test";
    std::error_code ec;
    std::filesystem::remove_all(slot_root, ec);
    const auto s0 = slot_root / L"BLES00758-PLAYER-DATA-00";
    const auto s1 = slot_root / L"BLES00758-PLAYER-DATA-01";
    std::filesystem::create_directories(s0);
    std::filesystem::create_directories(s1);
    {
        std::ofstream(s0 / L"PARAM.SFO", std::ios::binary) << "SFO0";
        std::ofstream(s0 / L"PLAYER.BIN", std::ios::binary) << "SAVE0";
        std::ofstream(s1 / L"PARAM.SFO", std::ios::binary) << "SFO1";
    }
    assert(read_slot_challenge_mode(s0.wstring()) == ChallengeMode::Normal);

    std::string cloned_hard_name;
    std::wstring cloned_hard_dir;
    assert(clone_save_slot_for_mode(s0.wstring(), "BLES00758-PLAYER-DATA-00",
                                    ChallengeMode::Hard, 777u,
                                    cloned_hard_name, cloned_hard_dir));
    assert(cloned_hard_name == "BLES00758-PLAYER-DATA-02");
    assert(read_slot_challenge_mode(s0.wstring()) == ChallengeMode::Normal);
    assert(read_slot_challenge_mode(cloned_hard_dir) == ChallengeMode::Hard);
    assert(std::filesystem::exists(std::filesystem::path(cloned_hard_dir) / L"PARAM.SFO"));
    assert(std::filesystem::exists(std::filesystem::path(cloned_hard_dir) / L"PLAYER.BIN"));

    std::string cloned_normal_name;
    std::wstring cloned_normal_dir;
    assert(clone_save_slot_for_mode(cloned_hard_dir, cloned_hard_name,
                                    ChallengeMode::Normal, 0u,
                                    cloned_normal_name, cloned_normal_dir));
    assert(cloned_normal_name == "BLES00758-PLAYER-DATA-03");
    assert(read_slot_challenge_mode(cloned_normal_dir) == ChallengeMode::Normal);
    assert(!std::filesystem::exists(std::filesystem::path(cloned_normal_dir) / L"challenge_mode.json"));

    std::string fresh_nuz_name;
    std::wstring fresh_nuz_dir;
    assert(allocate_fresh_slot_for_mode(s0.wstring(), "BLES00758-PLAYER-DATA-00",
                                        ChallengeMode::Nuzlocke, 888u,
                                        fresh_nuz_name, fresh_nuz_dir));
    assert(fresh_nuz_name == "BLES00758-PLAYER-DATA-04");
    assert(read_slot_challenge_mode(fresh_nuz_dir) == ChallengeMode::Nuzlocke);
    assert(!std::filesystem::exists(std::filesystem::path(fresh_nuz_dir) / L"PLAYER.BIN"));
    assert(read_slot_challenge_mode(s0.wstring()) == ChallengeMode::Normal);
    std::filesystem::remove_all(slot_root, ec);

    // Also verify Preyas 2x3 navigation invariants.
    assert(preyas_roulette_initial_idx(1u) == 0u);
    assert(preyas_roulette_initial_idx(3u) == 5u);
    assert(preyas_roulette_step(0u, -1, 0) == 2u);
    assert(preyas_roulette_step(2u, 1, 0) == 0u);
    assert(preyas_roulette_step(0u, 0, 1) == 3u);
    assert(preyas_roulette_step(3u, 0, -1) == 0u);

    std::printf("PASS: challenge modes, Leonidas immunity, 3-cycle lock, sidecar, and Preyas 2x3 grid\n");
    return 0;
}
