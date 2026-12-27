#include "bundled_mods.h"
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

static int g_failures = 0;

#define CHECK(cond)                                                                                \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #cond);                           \
            ++g_failures;                                                                          \
        }                                                                                          \
    } while (0)

int main() {
    using namespace bakugan::mods;

    // 1. Parse tools/mods_catalog.json template and verify expected 7 entries.
    {
        std::filesystem::path catalog_path = "tools/mods_catalog.json";
        if (!std::filesystem::exists(catalog_path))
            catalog_path = "../tools/mods_catalog.json";
        std::ifstream in(catalog_path, std::ios::binary);
        CHECK(in.good());
        const std::string json((std::istreambuf_iterator<char>(in)),
                               std::istreambuf_iterator<char>());
        std::vector<ModEntry> parsed;
        CHECK(parse_catalog_json(json, parsed));
        CHECK(parsed.size() == 12);
        const auto offline = builtin_catalog();
        const auto cards = std::find_if(offline.begin(), offline.end(), [](const ModEntry &e) {
            return e.id == "anime_cards";
        });
        CHECK(cards != offline.end() && cards->builtin && !cards->url.empty() &&
              cards->version == "1.1");
        CHECK(merge_catalog(parsed).size() == offline.size() + 2); // pt_br + arena_continua only in remote catalog

        auto find_id = [&](const char *id) -> const ModEntry * {
            for (const auto &e : parsed)
                if (e.id == id)
                    return &e;
            return nullptr;
        };
        const auto *challenge = find_id("challenge_mode");
        CHECK(challenge && challenge->kind == "challenge_mode" && challenge->version == "1.1" &&
              !challenge->url.empty() && !challenge->b2_url.empty());
        CHECK(std::any_of(offline.begin(), offline.end(), [](const ModEntry &e) {
            return e.id == "challenge_mode" && e.builtin && e.url.empty();
        }));
        const auto *local_cards = find_id("anime_cards");
        CHECK(local_cards && local_cards->kind == "anime_cards" &&
              local_cards->version == "1.1" && !local_cards->url.empty() &&
              local_cards->zip_prefix == "anime_cards/");
        const auto *hd = find_id("hd_textures");
        CHECK(hd && hd->version == "2.1" &&
              hd->sha256 == "937e4791a5b0958ef953748a80ba5f8872a90b1dbfc29ba01d5347d64f32e7ed");
        CHECK(hd && hd->b2_url == "https://f005.backblazeb2.com/file/recomp-storage/mods/hd_textures/2.1/bakugan-hd-textures-2.1.zip");
        if (hd) {
            const auto urls = candidate_download_urls(*hd);
            CHECK(urls.size() == 2 && urls[0] == hd->b2_url && urls[1] == hd->url);
        }
        const auto *ds = find_id("ds_music");
        CHECK(ds && ds->version == "1.0" &&
              ds->sha256 == "1d6458e490c1a5602d7493ffd229afb40a21868a20bdb5c16a389ecd494eb126");
        const auto *se = find_id("save_editor");
        CHECK(se && se->version == "1.1" &&
              se->sha256 == "2f9c502238beb999b5683a2db61b2409541690f94f06de48a6abc674dee50752");
        const auto *wn = find_id("white_naga");
        CHECK(wn && wn->kind == "white_naga" && !wn->pal_only);
        const auto *ah = find_id("alice_hal_g");
        CHECK(ah && ah->kind == "extra_players" && !ah->pal_only);
        const auto *fm = find_id("female_mc");
        CHECK(fm && fm->kind == "female_mc" && fm->version == "1.0" && fm->pal_only);
        const auto *online_local = find_id("online_multiplayer");
        CHECK(online_local && online_local->kind == "online_multiplayer" && !online_local->enabled);
        const auto *themes = find_id("themes");
        CHECK(themes && themes->kind == "plugin" && themes->install_dir == "themes" &&
              themes->zip_prefix == "themes/");
        const auto *arena = find_id("arena_continua");
        CHECK(arena && arena->kind == "plugin" && arena->version == "1.3" &&
              !arena->url.empty() && !arena->page.empty() && arena->b2_url.empty() &&
              arena->install_dir == "arena_continua" && arena->zip_prefix == "arena_continua/");
        if (arena) {
            const auto urls = candidate_download_urls(*arena);
            CHECK(urls.size() == 1 && urls[0] == arena->url);
        }
    }

    // 2. Merge remote catalog with updated hd_textures and a new future mod.
    {
        const std::string remote_json = R"json({
            "format": 1,
            "mods": [
                {
                    "id": "hd_textures",
                    "kind": "hd_textures",
                    "version": "2.2",
                    "url": "https://github.com/Mauryln/Bakugan-Battle-Brawlers-PS3-Mods/releases/download/hd-textures-2.2/pack.zip",
                    "b2_url": "https://f005.backblazeb2.com/file/recomp-storage/mods/hd_textures/2.2/bakugan-hd-textures-2.2.zip",
                    "sha256": "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa",
                    "install_dir": "hd_textures",
                    "zip_prefix": "hd_textures/",
                    "min_port_version": "1.5.2.9"
                },
                {
                    "id": "other_cards",
                    "kind": "custom_textures",
                    "version": "1.0",
                    "url": "https://github.com/Mauryln/Bakugan-Battle-Brawlers-PS3-Mods/releases/download/anime-cards-1.0/anime-cards.zip",
                    "sha256": "",
                    "page": "https://github.com/Mauryln/Bakugan-Battle-Brawlers-PS3-Mods/releases/tag/anime-cards-1.0",
                    "install_dir": "anime_cards",
                    "zip_prefix": "anime_cards/",
                    "name_es": "Cartas Anime",
                    "name_en": "Anime Cards"
                }
            ]
        })json";
        std::vector<ModEntry> remote;
        CHECK(parse_catalog_json(remote_json, remote));
        CHECK(remote.size() == 2);

        const auto merged = merge_catalog(remote);
        CHECK(merged.size() == 11); // 10 builtin + 1 new

        const ModEntry *hd = nullptr;
        const ModEntry *online = nullptr;
        const ModEntry *anime = nullptr;
        for (const auto &e : merged) {
            if (e.id == "hd_textures") hd = &e;
            if (e.id == "online_multiplayer") online = &e;
            if (e.id == "other_cards") anime = &e;
        }
        CHECK(hd && hd->builtin && hd->version == "2.2" &&
              hd->b2_url == "https://f005.backblazeb2.com/file/recomp-storage/mods/hd_textures/2.2/bakugan-hd-textures-2.2.zip");
        CHECK(online && online->builtin && !online->enabled);
        CHECK(anime && !anime->builtin && anime->kind == "custom_textures");

        // Remote switch enables online_multiplayer when published with enabled:true.
        const std::string enable_online_json = R"json({
            "format": 1,
            "mods": [
                {
                    "id": "online_multiplayer",
                    "kind": "online_multiplayer",
                    "enabled": true,
                    "version": "1.0",
                    "url": "https://github.com/Mauryln/Bakugan-Battle-Brawlers-PS3-Mods/releases/download/online-1.0/online.zip",
                    "sha256": "cccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccc",
                    "install_dir": "online_multiplayer"
                }
            ]
        })json";
        std::vector<ModEntry> online_remote;
        CHECK(parse_catalog_json(enable_online_json, online_remote));
        const auto merged_online = merge_catalog(online_remote);
        const auto om_it = std::find_if(merged_online.begin(), merged_online.end(),
                                        [](const ModEntry &e) { return e.id == "online_multiplayer"; });
        CHECK(om_it != merged_online.end() && om_it->enabled && om_it->version == "1.0");

        // Remote catalog can also publish external challenge_mode updates (BakuganChallenge.dll).
        const std::string chal_json = R"json({
            "format": 1,
            "mods": [
                {
                    "id": "challenge_mode",
                    "kind": "challenge_mode",
                    "version": "1.1",
                    "url": "https://github.com/Mauryln/Bakugan-Battle-Brawlers-PS3-Mods/releases/download/challenge-mode-1.1/bakugan-challenge-mode-1.1.zip",
                    "sha256": "dddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddd",
                    "install_dir": "challenge_mode"
                }
            ]
        })json";
        std::vector<ModEntry> chal_remote;
        CHECK(parse_catalog_json(chal_json, chal_remote));
        const auto merged_chal = merge_catalog(chal_remote);
        const auto cm_it = std::find_if(merged_chal.begin(), merged_chal.end(),
                                        [](const ModEntry &e) { return e.id == "challenge_mode"; });
        CHECK(cm_it != merged_chal.end() && cm_it->version == "1.1" && !cm_it->url.empty());
        CHECK(has_update(*cm_it, InstalledMeta{true, "1.0", ""}));

        // Update detection against .mod_version and legacy SHA-256.
        CHECK(has_update(*hd, InstalledMeta{true, "2.1", ""}));
        CHECK(!has_update(*hd, InstalledMeta{true, "2.2", ""}));
        CHECK(has_update(*hd, InstalledMeta{true, "", "bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb"}));
        CHECK(!has_update(*hd, InstalledMeta{true, "", "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa"}));

        // New mod detection and seen_ids round-trip.
        const auto seen_empty = split_seen_ids("");
        CHECK(!is_new_mod(*hd, seen_empty));
        CHECK(is_new_mod(*anime, seen_empty));
        const auto seen_with_anime = split_seen_ids(join_seen_ids({"foo", "other_cards"}));
        CHECK(!is_new_mod(*anime, seen_with_anime));
    }

    // 3. Security validation rejections.
    {
        CHECK(!is_safe_id("../escape"));
        CHECK(!is_safe_id("a/b"));
        CHECK(!is_safe_id(""));
        CHECK(is_safe_id("white_naga-1"));

        CHECK(!is_safe_zip_prefix("../foo/"));
        CHECK(!is_safe_zip_prefix("/abs/"));
        CHECK(!is_safe_zip_prefix("no_slash"));
        CHECK(is_safe_zip_prefix("hd_textures/"));
        CHECK(is_safe_zip_prefix(""));

        CHECK(!is_safe_github_url("http://github.com/a/b.zip"));
        CHECK(!is_safe_github_url("https://evil.example.com/a.zip"));
        CHECK(!is_safe_github_url("https://github.com/a'b.zip"));
        CHECK(is_safe_github_url("https://github.com/Mauryln/Bakugan-Battle-Brawlers-PS3-Mods/releases/download/t/a.zip"));
        CHECK(is_safe_github_url("https://raw.githubusercontent.com/Mauryln/repo/main/catalog.json"));
        CHECK(is_safe_download_url("https://f005.backblazeb2.com/file/recomp-storage/mods/anime_cards/1.1/bakugan-anime-cards-1.1.zip"));
        CHECK(is_safe_download_url("https://recomp-storage.s3.us-east-005.backblazeb2.com/mods/x.zip"));
        CHECK(!is_safe_github_url("https://f005.backblazeb2.com/file/recomp-storage/mods/x.zip"));
        CHECK(!is_safe_download_url("https://f005.backblazeb2.com.evil.example/x.zip"));
        CHECK(!is_safe_download_url("http://f005.backblazeb2.com/file/recomp-storage/x.zip"));
        {
            ModEntry pruned;
            pruned.id = "hd_textures";
            pruned.kind = "hd_textures";
            pruned.version = "2.2";
            pruned.b2_url = "https://f005.backblazeb2.com/file/recomp-storage/mods/hd_textures/2.2/bakugan-hd-textures-2.2.zip";
            pruned.sha256 = "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa";
            pruned.install_dir = "hd_textures";
            pruned.zip_prefix = "hd_textures/";
            CHECK(is_valid_entry(pruned));
            CHECK(has_update(pruned, InstalledMeta{true, "2.1", ""}));
            CHECK(!has_update(pruned, InstalledMeta{true, "2.2", ""}));
            const auto only_b2 = candidate_download_urls(pruned);
            CHECK(only_b2.size() == 1 && only_b2[0] == pruned.b2_url);
        }

        CHECK(!is_valid_sha256("1234"));
        CHECK(!is_valid_sha256("zzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzz"));
        CHECK(is_valid_sha256(""));
        CHECK(is_valid_sha256("937e4791a5b0958ef953748a80ba5f8872a90b1dbfc29ba01d5347d64f32e7ed"));

        const std::string bad_json = R"json({
            "format": 1,
            "mods": [
                { "id": "../bad", "url": "https://github.com/a/b.zip" },
                { "id": "bad_url", "url": "http://github.com/a/b.zip" },
                { "id": "bad_host", "url": "https://evil.com/a.zip" },
                { "id": "bad_sha", "sha256": "nope" },
                { "id": "bad_pfx", "zip_prefix": "../x/" },
                { "id": "good_one", "version": "1.0", "url": "https://github.com/a/b.zip" }
            ]
        })json";
        std::vector<ModEntry> parsed;
        CHECK(parse_catalog_json(bad_json, parsed));
        CHECK(parsed.size() == 1 && parsed[0].id == "good_one");
    }

    // 4. Version compatibility checks.
    {
        ModEntry e;
        e.min_port_version = "1.5.3";
        CHECK(!is_port_compatible(e, "1.5.2.9"));
        CHECK(is_port_compatible(e, "1.5.3"));
        CHECK(is_port_compatible(e, "1.6.0"));
        e.min_port_version = "";
        CHECK(is_port_compatible(e, "1.5.2.9"));
        CHECK(compare_versions_newer("1.0", "1.0-beta"));
        CHECK(!compare_versions_newer("1.0-beta", "1.0"));
    }

    // 5. .mod_version / .installed round-trip in temp directory.
    {
        const auto dir = std::filesystem::temp_directory_path() / "bakugan-mod-catalog-test";
        std::error_code ec;
        std::filesystem::remove_all(dir, ec);
        const std::string sha = "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef";
        CHECK(write_installed_meta(dir, "2.1", sha));
        const auto meta = read_installed_meta(dir);
        CHECK(meta.installed && meta.version == "2.1" && meta.sha256 == sha);

        // Legacy .installed-only fallback.
        std::filesystem::remove(dir / L".mod_version", ec);
        const auto legacy = read_installed_meta(dir);
        CHECK(legacy.installed && legacy.version.empty() && legacy.sha256 == sha);

        const auto base = dir / "bundled_mods/white_naga";
        const auto profile = dir / "profile";
        const auto local = profile / "mods/white_naga";
        const auto stage = profile / "mods/stage";
        auto make_pack = [&](const auto &path, const char *version) {
            CHECK(write_installed_meta(path, version, sha));
            for (auto file : {"811.bin", "4016.bin", "3599.bin"})
                std::ofstream(path / file) << "test";
        };
        make_pack(base, "1.0");
        make_pack(local, "0.9");
        CHECK(resolve_pack(profile, dir, true) == base);
        CHECK(resolve_pack(profile, dir, false).empty());
        ModEntry update;
        update.kind = "white_naga";
        update.version = "1.1";
        update.url = "https://github.com/example/releases/download/1.1/white-naga.zip";
        CHECK(has_update(update, read_installed_meta(base)));
        CHECK(!install_pack(stage, local, update, sha));
        CHECK(read_installed_meta(local).version == "0.9");
        make_pack(stage, "1.1");
        CHECK(install_pack(stage, local, update, sha));
        CHECK(resolve_pack(profile, dir, true) == local);
        CHECK(!has_update(update, read_installed_meta(local)));
        CHECK(read_installed_meta(base).version == "1.0");
        std::filesystem::remove_all(dir, ec);
    }

    // 6. Anime Cards bundled/offline package and profile update precedence.
    {
        const auto dir = std::filesystem::temp_directory_path() / "bakugan-anime-cards-pack-test";
        std::error_code ec;
        std::filesystem::remove_all(dir, ec);
        const auto base = dir / "bundled_mods/anime_cards";
        const auto profile = dir / "profile";
        const auto local = profile / "mods/anime_cards";
        const std::string sha =
            "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef";
        auto make_cards = [&](const auto &path, const char *version) {
            CHECK(write_installed_meta(path, version, sha));
            for (auto style : {"anime_cards", "hd_anime_card_back_design"}) {
                std::filesystem::create_directories(path / style, ec);
                for (auto file : {"0ef18737970963bd.png", "e6e82b363d233698.png",
                                  "25393db6aded1ec1.png", "2bbd13b42d56256f.png"})
                    std::ofstream(path / style / file) << "test";
                std::ofstream(path / (std::string(style) + ".png")) << "test";
            }
        };
        const std::string_view anime_kind = "anime_cards";
        make_cards(base, "1.1");
        CHECK(pack_present(base, "anime_cards"));
        CHECK(resolve_pack(profile, dir, anime_kind) == base);
        make_cards(local, "1.0");
        CHECK(resolve_pack(profile, dir, anime_kind) == base);
        write_installed_meta(local, "1.2", sha);
        CHECK(resolve_pack(profile, dir, anime_kind) == local);
        std::filesystem::remove_all(dir, ec);
    }

    std::printf("Mod catalog test: %s (%d failures)\n", g_failures ? "FAIL" : "PASS", g_failures);
    return g_failures ? 1 : 0;
}
