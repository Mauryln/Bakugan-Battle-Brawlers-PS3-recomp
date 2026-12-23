#include "challenge_mode.h"
#include "mod_catalog.h"
#include <windows.h>
#include <cassert>
#include <fstream>
#include <filesystem>

extern "C" uint8_t *vm_base = nullptr;
extern "C" void ppu_register_function(uint64_t, void (*)(ppu_context *)) {}

int main(int argc, char **argv) {
    using namespace bakugan;
    const auto root = std::filesystem::temp_directory_path() /
        (L"challenge-host-" + std::to_wstring(GetCurrentProcessId()) + L"-" + std::to_wstring(GetTickCount64()));
    assert(std::filesystem::create_directory(root));
    // Per-slot challenge mode inspection, non-destructive clone, and fresh allocation.
    const auto slot_root = root / L"bakugan_slot_clone_test";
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


    const auto dir = root / "mods" / "challenge_mode";
    std::filesystem::create_directories(dir);
    wchar_t exe[MAX_PATH]{};
    assert(GetModuleFileNameW(nullptr, exe, MAX_PATH));
    std::filesystem::copy_file(std::filesystem::path(exe).parent_path() / "BakuganChallenge.dll",
                               dir / "BakuganChallenge.dll");
    std::vector<uint8_t> memory(0x800000);
    vm_base = memory.data();
    _putenv_s("PS3_CHALLENGE_MODE", "hard");
    _putenv_s("PS3_CHALLENGE_SEED", "123");
    detail::write_be32(vm_base + kStoreTableBaseVa + 4, 500);
    challenge_init(root.wstring(), vm_base, memory.size());
    const auto api = challenge_loaded_plugin();
    assert(api && api->api_version == 1 && api->on_battle_tick && api->install_hooks);
    assert(detail::read_be32(vm_base + kStoreTableBaseVa + 4) == 750);
    assert(!api->on_upgrade_check(0x10000));
    vm_base[0x10010] = 2;
    assert(api->on_upgrade_check(0x10000));
    challenge_on_savedata_complete(1, "BLES00758-PLAYER-DATA-00", root.string().c_str());
    NuzlockeTracker slot;
    assert(slot.load_sidecar((root / "challenge_mode.json").wstring()) && slot.seed == 123);
    FreeLibrary(GetModuleHandleW(L"BakuganChallenge.dll"));
    std::filesystem::remove_all(root);
    if (argc == 2) {
        std::ifstream f(argv[1]);
        std::string json((std::istreambuf_iterator<char>(f)), {});
        std::vector<mods::ModEntry> entries;
        assert(mods::parse_catalog_json(json, entries));
        bool ok = false;
        for (const auto &e : mods::merge_catalog(entries))
            if (e.id == "challenge_mode")
                ok = e.builtin && e.enabled && e.install_dir == "challenge_mode" &&
                     e.zip_prefix == "challenge_mode/" && mods::is_port_compatible(e, "1.5.3") &&
                     mods::has_update(e, {true, "1.0", {}}) && !mods::has_update(e, {true, "1.1", {}});
        assert(ok);
    }
    std::puts("PASS: host 1.5.3, DLL ABI 1, slot cloning and save");
}
