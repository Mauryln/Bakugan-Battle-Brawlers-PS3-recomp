#include "female_mc_mod.h"
#include "game_plugins.h"

#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <vector>

namespace fs = std::filesystem;

static int failures = 0;

static void check(bool cond, const char *label) {
    if (!cond) {
        std::fprintf(stderr, "FAIL: %s\n", label);
        ++failures;
    }
}

static void write_bytes(const fs::path &p, const std::vector<uint8_t> &data) {
    fs::create_directories(p.parent_path());
    std::ofstream out(p, std::ios::binary | std::ios::trunc);
    out.write(reinterpret_cast<const char *>(data.data()), static_cast<std::streamsize>(data.size()));
}

static std::vector<uint8_t> build_synthetic_d00_bin(uint32_t count) {
    // PAA\0 header (0x20) + count*16 entries + count*4 arc offsets + string table
    const size_t entries_off = 0x20u;
    const size_t offsets_off = entries_off + static_cast<size_t>(count) * 16u;
    const size_t names_off = offsets_off + static_cast<size_t>(count) * 4u;
    std::vector<uint8_t> bin(names_off, 0u);
    std::memcpy(bin.data(), "PAA\0", 4);
    bakugan::d00_detail::write_be32(bin.data() + 0x08u, count);

    auto append_name = [&](uint32_t idx, const char *name) {
        const uint32_t pos = static_cast<uint32_t>(bin.size());
        const size_t n = std::strlen(name) + 1u;
        bin.insert(bin.end(), reinterpret_cast<const uint8_t *>(name),
                   reinterpret_cast<const uint8_t *>(name) + n);
        bakugan::d00_detail::write_be32(bin.data() + entries_off + static_cast<size_t>(idx) * 16u, pos);
    };

    append_name(2577u, "player/edit/base.bin");
    append_name(907u, "arena/bank_907.bin");
    append_name(958u, "arena/bank_958.bin");
    append_name(2131u, "voices/english/gv_hero.pas");
    append_name(2185u, "voices/spanish/gv_hero.pas");

    // Set initial non-virtual arc offsets and sizes
    for (uint32_t i = 0; i < count; ++i) {
        bakugan::d00_detail::write_be32(bin.data() + entries_off + static_cast<size_t>(i) * 16u + 4u, 16u);
        bakugan::d00_detail::write_be32(bin.data() + offsets_off + static_cast<size_t>(i) * 4u, 0x1000u + i * 16u);
    }
    return bin;
}

static bool read_virtual_entry(const bakugan::D00Overlay &ov, uint32_t count, uint32_t idx,
                               std::vector<uint8_t> &out) {
    const size_t off_table = 0x20u + static_cast<size_t>(count) * 16u;
    const uint32_t size = bakugan::d00_detail::read_be32(ov.d00_bin.data() + 0x20u + static_cast<size_t>(idx) * 16u + 4u);
    const uint32_t arc = bakugan::d00_detail::read_be32(ov.d00_bin.data() + off_table + static_cast<size_t>(idx) * 4u);
    if (arc < bakugan::D00Overlay::kVirtualBase)
        return false;
    const uint64_t rel = static_cast<uint64_t>(arc) - bakugan::D00Overlay::kVirtualBase;
    const size_t blob_idx = static_cast<size_t>(rel / bakugan::D00Overlay::kVirtualStride);
    const size_t inner = static_cast<size_t>(rel % bakugan::D00Overlay::kVirtualStride);
    if (blob_idx >= ov.virtual_files.size() || inner + size > ov.virtual_files[blob_idx].size())
        return false;
    out.assign(ov.virtual_files[blob_idx].begin() + inner,
               ov.virtual_files[blob_idx].begin() + inner + size);
    return true;
}

int main(int argc, char **argv) {
    if (argc == 3) {
        bakugan::D00Overlay real;
        bakugan::female_mc::VoiceStreams streams;
        const fs::path voices = fs::path(argv[2]) / "voices";
        check(bakugan::female_mc::is_enabled(), "PS3_MOD_FEMALE_MC enabled");
        check(fs::equivalent(bakugan::female_mc::resolve_dir(nullptr), argv[2]), "profile audio root");
        check(bakugan::female_mc::mount(real, argv[1], argv[2],
              bakugan::female_mc::MountScope::voices_only), "installed PAS overlay");
        check(streams.init(argv[2]) && streams.files.size() == 130, "130 installed streams");
        if (!real.active) return 1;
        const auto count = bakugan::d00_detail::read_be32(real.d00_bin.data() + 8);
        std::vector<uint8_t> got;
        for (const auto lang : {"english", "spanish"}) {
            std::ifstream bank(voices / lang / "gv_hero.pas", std::ios::binary);
            std::vector<uint8_t> data(std::istreambuf_iterator<char>(bank), {});
            const unsigned idx = lang[0] == 'e' ? 2131 : 2185;
            check(!data.empty() && read_virtual_entry(real, count, idx, got) && got == data, lang);
            int hits = 0;
            for (const auto &entry : fs::directory_iterator(voices / lang)) {
                const auto path = "/dev_bdvd/PS3_GAME/USRDIR/sound/" + std::string(lang) +
                                  "/" + entry.path().filename().string();
                const auto *hit = streams.lookup(path.c_str());
                if (hit && fs::equivalent(*hit, entry.path())) ++hits;
            }
            check(hits == 65, "VCM language routing");
        }
        check(real.patched_entries == 7 && !read_virtual_entry(real, count, 2577, got)
            && !read_virtual_entry(real, count, 3339, got), "only 7 audio banks");
        if (!failures) std::puts("PASS: GV_HERO.PAS 2131/2185 byte-identical, 130 active streams, zero PMD overlays");
        return failures ? 1 : 0;
    }
    const fs::path root = fs::temp_directory_path() / "bakugan_d00_coexistence_test";
    std::error_code ec;
    fs::remove_all(root, ec);
    fs::create_directories(root, ec);

    constexpr uint32_t kCount = 3400u;
    const fs::path d00_bin_path = root / "D00.BIN";
    write_bytes(d00_bin_path, build_synthetic_d00_bin(kCount));

    // Prepare female_mc pack (2577.bin, 3339.bin, plus English & Spanish voices)
    const fs::path female_dir = root / "female_mc";
    const std::vector<uint8_t> f_base = {'F', 'E', 'M', '_', '2', '5', '7', '7'};
    const std::vector<uint8_t> f_3339 = {'F', 'E', 'M', '_', '3', '3', '3', '9'};
    const std::vector<uint8_t> f_voice_en = {'V', 'O', 'X', '_', 'E', 'N', '!'};
    const std::vector<uint8_t> f_voice_es = {'V', 'O', 'X', '_', 'E', 'S', '!'};
    write_bytes(female_dir / "d00" / "2577.bin", f_base);
    write_bytes(female_dir / "d00" / "3339.bin", f_3339);
    write_bytes(female_dir / "voices" / "english" / "gv_hero.pas", f_voice_en);
    write_bytes(female_dir / "voices" / "spanish" / "gv_hero.pas", f_voice_es);

    // A regional archive with a moved English bank and no Spanish bank.
    auto regional_bin = build_synthetic_d00_bin(kCount);
    const auto english = bakugan::d00_detail::read_be32(regional_bin.data() + 0x20 + 2131*16);
    std::memcpy(regional_bin.data()+english, "sound/english/gv_hero.pas", 26);
    for (unsigned index : {2131u, 2185u})
        bakugan::d00_detail::write_be32(regional_bin.data()+0x20+index*16, 0);
    bakugan::d00_detail::write_be32(regional_bin.data()+0x20+132*16, english);
    write_bytes(root / "regional.bin", regional_bin);
    bakugan::D00Overlay regional;
    check(bakugan::female_mc::mount(regional, (root/"regional.bin").string(), female_dir.string(),
          bakugan::female_mc::MountScope::voices_only), "regional voice overlay");
    std::vector<uint8_t> moved;
    check(regional.patched_entries == 1 && read_virtual_entry(regional,kCount,132,moved) &&
          moved == f_voice_en, "only the named bank is replaced");

    // Prepare arena_continua ("enhanced") overlay (907.bin, 958.bin — no 2577.bin)
    const fs::path arena_dir = root / "arena_continua";
    const std::vector<uint8_t> a_907 = {'A', 'R', 'E', 'N', 'A', '9', '0', '7'};
    const std::vector<uint8_t> a_958 = {'A', 'R', 'E', 'N', 'A', '9', '5', '8'};
    write_bytes(arena_dir / "d00" / "907.bin", a_907);
    write_bytes(arena_dir / "d00" / "958.bin", a_958);

    // Layer BOTH overlays onto the same D00Overlay instance (female_mc + enhanced)
    bakugan::D00Overlay overlay;
    check(bakugan::female_mc::mount(overlay, d00_bin_path.string(), female_dir.string()),
          "mount female_mc with voices");
    check(bakugan::female_mc::mount(overlay, d00_bin_path.string(), arena_dir.string()),
          "layer arena_continua overlay alongside female_mc");
    check(overlay.active, "overlay is active");
    check(overlay.patched_entries == 6u, "all 6 entries (4 female_mc + 2 arena) patched");
    check(overlay.virtual_files.size() <= bakugan::D00Overlay::kMaxVirtualEntries,
          "virtual files within kMaxVirtualEntries");

    std::vector<uint8_t> got;
    check(read_virtual_entry(overlay, kCount, 2577u, got) && got == f_base, "female_mc 2577 intact");
    check(read_virtual_entry(overlay, kCount, 3339u, got) && got == f_3339, "female_mc 3339 intact");
    check(read_virtual_entry(overlay, kCount, 2131u, got) && got == f_voice_en, "female_mc EN voice mounted");
    check(read_virtual_entry(overlay, kCount, 2185u, got) && got == f_voice_es, "female_mc ES voice mounted");
    check(read_virtual_entry(overlay, kCount, 907u, got) && got == a_907, "arena 907 intact");
    check(read_virtual_entry(overlay, kCount, 958u, got) && got == a_958, "arena 958 intact");

    // Mode 6 keeps the guest model and motion for the native rig.
    bakugan::D00Overlay native;
    check(bakugan::female_mc::mount(native, d00_bin_path.string(), female_dir.string(),
                                    bakugan::female_mc::MountScope::voices_only),
          "mount hero audio without PMDs");
    check(native.patched_entries == 2u, "only the two fixture voice banks are patched");
    check(bakugan::female_mc::mount(native, d00_bin_path.string(), arena_dir.string()),
          "arena still mounts with native mode");
    check(native.patched_entries == 4u, "only audio and arena mounted");
    check(read_virtual_entry(native, kCount, 2131u, got) && got == f_voice_en, "native EN bank");
    check(read_virtual_entry(native, kCount, 2185u, got) && got == f_voice_es, "native ES bank");
    check(!read_virtual_entry(native, kCount, 2577u, got), "original base");
    check(!read_virtual_entry(native, kCount, 3339u, got), "original motion");
    check(read_virtual_entry(native, kCount, 907u, got) && got == a_907, "native arena");
    check(read_virtual_entry(native, kCount, 958u, got) && got == a_958, "native arena 958");

    // Verify env-based separation: PS3_MOD_FEMALE_MC_DIR (voices_only) + PS3_MOD_ARENA_DIR (d00)
    // do not clobber each other even when both are set simultaneously.
    _putenv_s("PS3_MOD_FEMALE_MC", "1");
    _putenv_s("PS3_MOD_FEMALE_MC_DIR", female_dir.string().c_str());
    _putenv_s("PS3_MOD_ARENA_DIR", arena_dir.string().c_str());
    const std::string resolved_female = bakugan::female_mc::resolve_dir(nullptr);
    const std::string resolved_arena = bakugan::d00_detail::get_env_string("PS3_MOD_ARENA_DIR");
    check(bakugan::female_mc::is_enabled(), "env female_mc enabled");
    check(resolved_female == female_dir.string(), "PS3_MOD_FEMALE_MC_DIR preserved");
    check(resolved_arena == arena_dir.string() && resolved_arena != resolved_female,
          "PS3_MOD_ARENA_DIR distinct from PS3_MOD_FEMALE_MC_DIR");
    _putenv_s("PS3_MOD_FEMALE_MC", "");
    _putenv_s("PS3_MOD_FEMALE_MC_DIR", "");
    _putenv_s("PS3_MOD_ARENA_DIR", "");

#ifdef BAKUGAN_TEST_ARENA_DLL
    // Verify in-process game plugin loader with real BakuganArena.dll:
    // (a) bundled opt-in disabled by default, (b) [Plugins] Disabled respected,
    // (c) in-process load succeeds without touching PS3_MOD_FEMALE_MC_DIR.
    {
        const fs::path dll_src = BAKUGAN_TEST_ARENA_DLL;
        check(fs::is_regular_file(dll_src), "BakuganArena.dll exists for in-process test");
        const fs::path gp_root = root / "game_plugins_case";
        const fs::path data_dir = gp_root / "data";
        const fs::path exe_dir = gp_root / "exe";
        const fs::path bundled_arena = exe_dir / "bundled_mods" / "arena_continua";
        const fs::path mods_arena = data_dir / "mods" / "arena_continua";
        fs::create_directories(bundled_arena, ec);
        fs::copy_file(dll_src, bundled_arena / "BakuganArena.dll", fs::copy_options::overwrite_existing, ec);
        const char *arena_manifest =
            "{\"id\":\"arena_continua\",\"version\":\"1.4\",\"kind\":\"plugin\","
            "\"api_version\":1,\"dll\":\"BakuganArena.dll\",\"targets\":[\"game\"]}\n";
        write_bytes(bundled_arena / "mod.json",
                    std::vector<uint8_t>(arena_manifest, arena_manifest + std::strlen(arena_manifest)));

        // (a) Bundled default: opt-in disabled
        bakugan::game_plugins::InitOptions opts;
        opts.data_root = data_dir;
        opts.exe_dir = exe_dir;
        opts.host_version = "1.5.3.3";
        opts.title_id = "BLES00758";
        opts.arena_continua_opt_in = false;
        bakugan::game_plugins::initialize(opts);
        check(bakugan::game_plugins::statuses().size() == 1 &&
              !bakugan::game_plugins::statuses()[0].loaded &&
              bakugan::game_plugins::statuses()[0].error == "opt-in disabled",
              "bundled arena_continua stays disabled by default");
        bakugan::game_plugins::shutdown();

        // (b) Installed in mods/ but listed in [Plugins] Disabled
        fs::create_directories(mods_arena, ec);
        fs::copy_file(dll_src, mods_arena / "BakuganArena.dll", fs::copy_options::overwrite_existing, ec);
        write_bytes(mods_arena / "mod.json",
                    std::vector<uint8_t>(arena_manifest, arena_manifest + std::strlen(arena_manifest)));
        opts.disabled_plugins_csv = "arena_continua";
        bakugan::game_plugins::initialize(opts);
        check(bakugan::game_plugins::statuses().size() == 1 &&
              !bakugan::game_plugins::statuses()[0].loaded &&
              bakugan::game_plugins::statuses()[0].error == "disabled",
              "mods/arena_continua respects [Plugins] Disabled");
        bakugan::game_plugins::shutdown();

        // (c) Enabled in mods/ with female_mc env active -> loads in-process without clobbering female_mc
        _putenv_s("PS3_MOD_FEMALE_MC", "1");
        _putenv_s("PS3_MOD_FEMALE_MC_DIR", female_dir.string().c_str());
        opts.disabled_plugins_csv.clear();
        bakugan::game_plugins::initialize(opts);
        check(bakugan::game_plugins::statuses().size() == 1 &&
              bakugan::game_plugins::statuses()[0].loaded,
              "BakuganArena.dll loads in-process via bakugan_game_plugin_v1");
        check(bakugan::female_mc::resolve_dir(nullptr) == female_dir.string(),
              "in-process BakuganArena.dll does not clobber PS3_MOD_FEMALE_MC_DIR");
        bakugan::game_plugins::shutdown();
        _putenv_s("PS3_MOD_FEMALE_MC", "");
        _putenv_s("PS3_MOD_FEMALE_MC_DIR", "");
    }
#endif

    // Verify female_mc VCMxxxx.PAST stream redirection + clean disable
    write_bytes(female_dir / "voices" / "spanish" / "VCM0043.PAST", {'S', 'N', 'D', 'P'});
    write_bytes(female_dir / "voices" / "english" / "VCM0262.PAST", {'S', 'N', 'D', 'P'});
    bakugan::female_mc::VoiceStreams vs;
    check(vs.init(female_dir.string()) && vs.files.size() == 2u, "VoiceStreams indexed 2 VCMs");
    check(vs.lookup("/dev_bdvd/PS3_GAME/USRDIR/SOUND/SPANISH/VCM0043.PAST") != nullptr, "ES VCM0043 redirected");
    check(vs.lookup("/dev_bdvd/PS3_GAME/USRDIR/SOUND/ENGLISH/VCM0262.PAST") != nullptr, "EN VCM0262 redirected");
    check(vs.lookup("/dev_bdvd/PS3_GAME/USRDIR/SOUND/SPANISH/VCM0070.PAST") == nullptr, "non-hero VCM untouched");
    check(vs.lookup("/dev_bdvd/PS3_GAME/USRDIR/SOUND/FRENCH/VCM0043.PAST") == nullptr, "other lang untouched");
    vs.reset();
    check(vs.lookup("/dev_bdvd/PS3_GAME/USRDIR/SOUND/SPANISH/VCM0043.PAST") == nullptr, "disabled falls back");

    fs::remove_all(root, ec);
    if (failures == 0) {
        std::printf("D00 female_mc + enhanced coexistence test: PASS (0 failures)\n");
        return 0;
    }
    std::fprintf(stderr, "D00 female_mc + enhanced coexistence test: FAIL (%d failures)\n", failures);
    return 1;
}
