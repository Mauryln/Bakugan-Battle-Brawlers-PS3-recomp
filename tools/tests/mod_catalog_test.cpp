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
        CHECK(parsed.size() == 13);
        const auto offline = builtin_catalog();
        const auto cards = std::find_if(offline.begin(), offline.end(), [](const ModEntry &e) {
            return e.id == "anime_cards";
        });
        CHECK(cards != offline.end() && cards->builtin && !cards->url.empty() &&
              cards->version == "1.1");
        CHECK(merge_catalog(parsed).size() == offline.size() + 3); // pt_br + arena_continua + alpha_hydranoid only in remote catalog

        auto find_id = [&](const char *id) -> const ModEntry * {
            for (const auto &e : parsed)
                if (e.id == id)
                    return &e;
            return nullptr;
        };
        const auto *challenge = find_id("challenge_mode");
        CHECK(challenge && challenge->kind == "challenge_mode" && challenge->version == "1.1" &&
              !challenge->url.empty() && challenge->gamebanana_url.empty());
        CHECK(std::any_of(offline.begin(), offline.end(), [](const ModEntry &e) {
            return e.id == "challenge_mode" && e.builtin && e.version == "1.1" && !e.url.empty();
        }));
        const auto *local_cards = find_id("anime_cards");
        CHECK(local_cards && local_cards->kind == "anime_cards" &&
              local_cards->version == "1.1" && !local_cards->url.empty() &&
              local_cards->zip_prefix == "anime_cards/");
        const auto *hd = find_id("hd_textures");
        CHECK(hd && hd->version == "2.1" &&
              hd->sha256 == "937e4791a5b0958ef953748a80ba5f8872a90b1dbfc29ba01d5347d64f32e7ed");
        if (hd) {
            const auto urls = candidate_download_urls(*hd);
            CHECK(urls.size() == 1 && urls[0] == hd->url);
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
        CHECK(fm && fm->kind == "female_mc" && fm->version == "1.3.4" && !fm->pal_only);
        if (fm) {
            CHECK(is_port_compatible(*fm, "1.5.3.4"));
            CHECK(!is_port_compatible(*fm, "1.5.3.3"));
            CHECK(!is_port_compatible(*fm, "1.5.3.2"));
            auto legacy = *fm;
            legacy.min_port_version = "1.5.3.3";
            legacy.pal_only = true;
            CHECK(is_port_compatible(legacy, "1.5.3.3"));
            CHECK(is_port_compatible(legacy, "1.5.3.4"));
            auto remote_fm = *fm;
            auto dual_catalog = merge_catalog({remote_fm});
            CHECK(std::any_of(dual_catalog.begin(), dual_catalog.end(), [](const ModEntry &m) {
                return m.id == "female_mc" && !m.pal_only && m.version == "1.3.4";
            }));
            remote_fm.version = "1.0";
            remote_fm.enabled = false;
            auto merged_fm = merge_catalog({remote_fm});
            CHECK(std::any_of(merged_fm.begin(), merged_fm.end(), [](const ModEntry &m) {
                return m.id == "female_mc" && m.enabled && m.version == "1.1";
            }));
            remote_fm = *fm;
            remote_fm.url = "https://github.com/Mauryln/Bakugan-Battle-Brawlers-PS3-Mods/releases/download/test/femc.zip";
            remote_fm.sha256 = std::string(64, 'a');
            merged_fm = merge_catalog({remote_fm});
            CHECK(std::any_of(merged_fm.begin(), merged_fm.end(), [&](const ModEntry &m) {
                return m.id == "female_mc" && m.url == remote_fm.url;
            }));
        }
        const auto *alpha = find_id("alpha_hydranoid");
        CHECK(alpha && alpha->kind == "plugin" && alpha->version == "1.1" &&
              !alpha->pal_only && alpha->install_dir == "alpha_hydranoid" &&
              alpha->zip_prefix == "alpha_hydranoid/");
        const auto *online_local = find_id("online_multiplayer");
        CHECK(online_local && online_local->kind == "online_multiplayer" && !online_local->enabled);
        const auto *themes = find_id("themes");
        CHECK(themes && themes->kind == "plugin" && themes->install_dir == "themes" &&
              themes->zip_prefix == "themes/");
        const auto *arena = find_id("arena_continua");
        CHECK(arena && arena->kind == "plugin" && arena->version == "1.5" &&
              !arena->url.empty() && !arena->page.empty() && arena->gamebanana_url.empty() &&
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
                    "gamebanana_url": "https://gamebanana.com/dl/123456",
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
              hd->gamebanana_url == "https://gamebanana.com/dl/123456");
        if (hd) {
            const auto urls = candidate_download_urls(*hd);
            CHECK(urls.size() == 2 && urls[0] == hd->gamebanana_url && urls[1] == hd->url);
        }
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
        CHECK(is_safe_download_url("https://gamebanana.com/dl/123456"));
        CHECK(is_safe_download_url("https://files.gamebanana.com/mods/bakugan_hd.zip"));
        CHECK(!is_safe_download_url("https://f005.backblazeb2.com/file/recomp-storage/mods/anime_cards/1.1/bakugan-anime-cards-1.1.zip"));
        CHECK(!is_safe_download_url("https://recomp-storage.s3.us-east-005.backblazeb2.com/mods/x.zip"));
        CHECK(!is_safe_github_url("https://gamebanana.com/dl/123456"));
        CHECK(!is_safe_download_url("https://gamebanana.com.evil.example/x.zip"));
        CHECK(!is_safe_download_url("http://gamebanana.com/dl/123456"));
        {
            ModEntry gb_only;
            gb_only.id = "hd_textures";
            gb_only.kind = "hd_textures";
            gb_only.version = "2.2";
            gb_only.gamebanana_url = "https://gamebanana.com/dl/123456";
            gb_only.page = "https://gamebanana.com/mods/999999";
            gb_only.sha256 = "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa";
            gb_only.install_dir = "hd_textures";
            gb_only.zip_prefix = "hd_textures/";
            CHECK(is_valid_entry(gb_only));
            CHECK(has_update(gb_only, InstalledMeta{true, "2.1", ""}));
            CHECK(!has_update(gb_only, InstalledMeta{true, "2.2", ""}));
            const auto only_gb = candidate_download_urls(gb_only);
            CHECK(only_gb.size() == 1 && only_gb[0] == gb_only.gamebanana_url);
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
        ModEntry femc_compat;
        femc_compat.kind = "female_mc";
        femc_compat.min_port_version = "1.5.3.4";
        CHECK(!is_port_compatible(femc_compat, "1.5.3.3"));
        CHECK(is_port_compatible(femc_compat, "1.5.3.4"));
        CHECK(is_port_compatible(femc_compat, "1.5.3.5"));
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

    // 7. Remote override, dynamic new mod, fallback_urls, HTML rejection, and female_mc voice preservation.
    {
        const std::string remote_json = R"json({
            "format": 1,
            "mods": [
                {
                    "id": "hd_textures",
                    "version": "2.2",
                    "gamebanana_url": "https://gamebanana.com/dl/777777",
                    "url": "https://github.com/Mauryln/Bakugan-Battle-Brawlers-PS3-Mods/releases/download/hd-textures-2.2/bakugan-hd-textures-2.2.zip",
                    "fallback_urls": [
                        "https://files.gamebanana.com/mods/hd_22.zip",
                        "https://github.com/Mauryln/Bakugan-Battle-Brawlers-PS3-Mods/releases/download/hd-textures-2.2/bakugan-hd-textures-2.2.zip"
                    ],
                    "sha256": "bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb"
                },
                {
                    "id": "dynamic_new_mod",
                    "kind": "data",
                    "version": "1.0",
                    "url": "https://github.com/Mauryln/Bakugan-Battle-Brawlers-PS3-Mods/releases/download/dyn-1.0/dyn.zip",
                    "sha256": "cccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccc",
                    "name_es": "Mod Dinamico",
                    "name_en": "Dynamic Mod"
                },
                {
                    "id": "bad_fallback_http",
                    "version": "1.0",
                    "url": "https://github.com/a/b.zip",
                    "fallback_urls": ["http://gamebanana.com/dl/1"]
                },
                {
                    "id": "bad_fallback_host",
                    "version": "1.0",
                    "url": "https://github.com/a/b.zip",
                    "fallback_urls": ["https://evil.example.com/x.zip"]
                }
            ]
        })json";
        std::vector<ModEntry> remote;
        CHECK(parse_catalog_json(remote_json, remote));
        CHECK(remote.size() == 2); // bad_fallback_http and bad_fallback_host rejected
        const auto merged = merge_catalog(remote);
        const auto hd_it = std::find_if(merged.begin(), merged.end(),
                                        [](const ModEntry &m) { return m.id == "hd_textures"; });
        CHECK(hd_it != merged.end() && hd_it->builtin && hd_it->version == "2.2" &&
              hd_it->sha256 == std::string(64, 'b'));
        if (hd_it != merged.end()) {
            const auto urls = candidate_download_urls(*hd_it);
            CHECK(urls.size() == 3 &&
                  urls[0] == "https://gamebanana.com/dl/777777" &&
                  urls[1] == hd_it->url &&
                  urls[2] == "https://files.gamebanana.com/mods/hd_22.zip");
        }
        const auto dyn_it = std::find_if(merged.begin(), merged.end(),
                                         [](const ModEntry &m) { return m.id == "dynamic_new_mod"; });
        CHECK(dyn_it != merged.end() && !dyn_it->builtin && dyn_it->version == "1.0");

        // Content-Type HTML guard
        CHECK(is_html_content_type("text/html"));
        CHECK(is_html_content_type("TEXT/HTML; charset=UTF-8"));
        CHECK(is_html_content_type("  application/xhtml+xml ; charset=utf-8"));
        CHECK(!is_html_content_type("application/zip"));
        CHECK(!is_html_content_type("application/octet-stream"));
        CHECK(!is_html_content_type(""));

        // female_mc native pack (no legacy manifest.json) + voice preservation on update
        const auto dir = std::filesystem::temp_directory_path() / "bakugan-femc-preserve-test";
        std::error_code ec;
        std::filesystem::remove_all(dir, ec);
        const auto dst = dir / "female_mc";
        const auto stage = dir / "stage";
        auto make_femc = [&](const std::filesystem::path &root, const char *ver) {
            std::filesystem::create_directories(root / "body", ec);
            std::filesystem::create_directories(root / "textures", ec);
            std::filesystem::create_directories(root / "voices/english", ec);
            std::filesystem::create_directories(root / "voices/spanish", ec);
            std::ofstream(root / "mod.json")
                << "{\"id\":\"female_mc\",\"region\":\"BLES00758\",\"kind\":\"data\","
                   "\"min_port_version\":\"1.5.3.3\",\"version\":\"" << ver << "\"}\n";
            std::ofstream(root / "character.json") << "{}";
            std::ofstream(root / "body/base.glb") << "glb";
            std::ofstream(root / "textures/eye_00.png") << "png";
            std::ofstream(root / "voices/english/gv_hero.pas") << "en";
            std::ofstream(root / "voices/spanish/gv_hero.pas") << "es";
            CHECK(write_installed_meta(root, ver, std::string(64, 'a')));
        };
        make_femc(dst, "1.1");
        std::ofstream(dst / "voices/spanish/VCM0043.PAST") << "keep_me";
        CHECK(pack_present(dst, "female_mc"));
        make_femc(stage, "1.2");
        ModEntry femc_update;
        femc_update.kind = "female_mc";
        femc_update.version = "1.2";
        CHECK(install_pack(stage, dst, femc_update, std::string(64, 'b')));
        CHECK(std::filesystem::is_regular_file(dst / "voices/spanish/VCM0043.PAST", ec));

        // DLL-only updates preserve the current data and require an installed PAL base.
        std::filesystem::create_directories(stage, ec);
        std::ofstream(stage / "mod.json")
            << R"({"id":"female_mc","region":"BLES00758","kind":"data","package":"shader_update","min_port_version":"1.5.3.4","version":"1.2.1"})";
        std::ofstream(stage / "BakuganFemC.dll") << "resource";
        const std::string sum(64, 'c');
        std::ofstream(stage / "checksums.sha256") << sum << "  mod.json\n" << sum << "  BakuganFemC.dll\n";
        const auto digest = [&](const auto &) { return sum; };
        CHECK(!verify_female_mc(stage, "1.2.1", digest, dir / "missing"));
        CHECK(!verify_female_mc(stage, "1.2.1", [](const auto &) { return "bad"; }, dst));
        CHECK(!verify_female_mc(stage, "1.2", digest, dst));
        CHECK(verify_female_mc(stage, "1.2.1", digest, dst));
        femc_update.version = "1.2.1";
        CHECK(install_pack(stage, dst, femc_update, sum));
        CHECK(read_installed_meta(dst).version == "1.2.1");
        CHECK(std::filesystem::is_regular_file(dst / "voices/spanish/VCM0043.PAST", ec));
        CHECK(std::filesystem::is_regular_file(dst / "body/base.glb", ec));
        CHECK(std::filesystem::is_regular_file(dst / "BakuganFemC.dll", ec));

        // A native overlay may replace a model and add animation data without
        // losing a sibling mesh, voices or the established checkbox.
        std::filesystem::create_directories(stage / "body", ec);
        std::ofstream(stage / "mod.json")
            << R"({"id":"female_mc","region":"BLES00758","kind":"femc_native","package":"runtime_update","min_port_version":"1.5.3.4","version":"1.2.2"})";
        std::ofstream(stage / "BakuganFemC.dll") << "native";
        std::ofstream(stage / "body/base.glb") << "updated";
        std::ofstream(stage / "body/pose.anim") << "sample";
        std::ofstream(dst / "body/other.glb") << "keep";
        std::ofstream(stage / "checksums.sha256") << sum << "  mod.json\n" << sum << "  BakuganFemC.dll\n"
                                                  << sum << "  body/base.glb\n" << sum << "  body/pose.anim\n";
        CHECK(!femc_supports_us(stage));
        CHECK(verify_female_mc(stage, "1.2.2", digest, dst));
        const auto dual = dir / "dual";
        std::filesystem::create_directories(dual);
        std::ofstream(dual / "mod.json")
            << R"({"id":"female_mc","region":"BLES00758","region_us":"BLUS30356","kind":"femc_native","min_port_version":"1.5.3.4","version":"1.3"})";
        CHECK(femc_supports_us(dual));
        femc_update.version = "1.2.2";
        CHECK(install_pack(stage, dst, femc_update, sum));
        CHECK(detail::read_small_file(dst / "body/base.glb") == "updated");
        CHECK(detail::read_small_file(dst / "body/other.glb") == "keep");
        CHECK(detail::read_small_file(dst / "body/pose.anim") == "sample");
        CHECK(detail::read_small_file(dst / "voices/spanish/VCM0043.PAST") == "keep_me");
        std::filesystem::remove_all(dir, ec);
    }

    std::printf("Mod catalog test: %s (%d failures)\n", g_failures ? "FAIL" : "PASS", g_failures);
    return g_failures ? 1 : 0;
}
