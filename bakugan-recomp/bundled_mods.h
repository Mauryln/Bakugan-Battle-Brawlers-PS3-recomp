#pragma once
#include "mod_catalog.h"
#include <set>

namespace bakugan::mods {
inline bool bundled_kind(std::string_view kind) {
    return kind == "white_naga" || kind == "extra_players" || kind == "female_mc" ||
           kind == "anime_cards";
}

inline const char *pack_name(std::string_view kind) {
    if (kind == "white_naga") return "white_naga";
    if (kind == "extra_players") return "alice_hal_g";
    if (kind == "female_mc") return "female_mc";
    if (kind == "anime_cards") return "anime_cards";
    return "";
}

inline bool anime_cards_present(const std::filesystem::path &dir) {
    std::error_code ec;
    const auto file = [&](const char *name) {
        return std::filesystem::is_regular_file(dir / name, ec);
    };
    for (const char *style : {"anime_cards", "hd_anime_card_back_design"}) {
        for (const char *name : {"0ef18737970963bd.png", "e6e82b363d233698.png",
                                 "25393db6aded1ec1.png", "2bbd13b42d56256f.png"}) {
            if (!file((std::string(style) + "/" + name).c_str()))
                return false;
        }
    }
    return file("anime_cards.png") && file("hd_anime_card_back_design.png");
}

inline bool pack_present(const std::filesystem::path &dir, std::string_view kind) {
    std::error_code ec;
    const auto file = [&](const char *name) {
        return std::filesystem::is_regular_file(dir / name, ec);
    };
    if (kind == "white_naga")
        return file("811.bin") && file("4016.bin") && file("3599.bin");
    if (kind == "extra_players")
        return file("battle_slots.bin") && file("alice/949.bin") &&
               file("hal_g/928.bin") && file("selector/2321.bin");
    if (kind == "female_mc") {
        const auto json = detail::read_small_file(dir / "mod.json", 8192);
        const auto field = [&](const char *key) { return detail::extract_json_string_simple(json, key); };
        return field("id") == "female_mc" && field("region") == "BLES00758" &&
               ((field("kind") == "data" && field("min_port_version") == female_mc_legacy_port) ||
                ((field("kind") == "data" || field("kind") == "femc_native") &&
                 field("min_port_version") == female_mc_port && file("BakuganFemC.dll"))) &&
               !field("version").empty() && !compare_versions_newer("1.1", field("version")) &&
               file("character.json") && file("body/base.glb") &&
               file("textures/eye_00.png") && file("voices/english/gv_hero.pas") &&
               file("voices/spanish/gv_hero.pas");
    }
    if (kind == "anime_cards")
        return anime_cards_present(dir);
    return false;
}

// The installer owns the offline copy. The launcher updates only the profile.
inline std::filesystem::path resolve_pack(const std::filesystem::path &profile,
                                          const std::filesystem::path &app,
                                          std::string_view kind) {
    const char *name = pack_name(kind);
    if (!*name) return {};
    if (kind == "female_mc") {
        const auto local = profile / "mods" / name;
        return pack_present(local, kind) ? local : std::filesystem::path{};
    }
    const auto base = app / "bundled_mods" / name;
    const auto has_base = pack_present(base, kind);
    std::vector<std::string> folders{name};
    if (kind == "white_naga") folders.push_back("white-naga");
    else if (kind == "extra_players") folders.push_back("extra_players");
    for (const auto &folder : folders) {
        const auto local = profile / "mods" / folder;
        if (!pack_present(local, kind)) continue;
        if (has_base) {
            const auto version = read_installed_meta(local).version;
            if (version.empty() || compare_versions_newer(read_installed_meta(base).version, version))
                continue;
        }
        return local;
    }
    return has_base ? base : std::filesystem::path{};
}

inline std::filesystem::path resolve_pack(const std::filesystem::path &profile,
                                          const std::filesystem::path &app, bool naga) {
    return resolve_pack(profile, app, naga ? std::string_view("white_naga")
                                          : std::string_view("extra_players"));
}

// Verified update files win. Preserve remaining assets in staging before the swap.
inline bool stage_femc_update(const std::filesystem::path &stage,
                                     const std::filesystem::path &installed) {
    namespace fs = std::filesystem;
    if (!pack_present(installed, "female_mc")) return false;
    std::error_code ec;
    fs::directory_iterator it(installed, ec), end;
    for (; !ec && it != end; it.increment(ec)) {
        const auto name = it->path().filename();
        if (name == "mod.json" || name == "checksums.sha256" || name == "BakuganFemC.dll" ||
            name == ".installed" || name == ".mod_version") continue;
        fs::copy(it->path(), stage / name, fs::copy_options::recursive |
                 fs::copy_options::skip_symlinks | fs::copy_options::skip_existing, ec);
    }
    return !ec && pack_present(stage, "female_mc");
}

template<class Hash>
inline bool verify_female_mc(const std::filesystem::path &stage, const std::string &version, Hash hash,
                             const std::filesystem::path &installed = {}) {
    const auto json = detail::read_small_file(stage / "mod.json");
    const auto package = detail::extract_json_string_simple(json, "package");
    const auto kind = detail::extract_json_string_simple(json, "kind");
    const bool native = package == "runtime_update";
    const bool update = native || package == "shader_update";
    if ((!update && !pack_present(stage, "female_mc")) ||
        detail::extract_json_string_simple(json, "version") != version)
        return false;
    std::ifstream sums(stage / "checksums.sha256");
    std::string line;
    std::error_code ec;
    std::set<std::string> files;
    std::filesystem::recursive_directory_iterator it(stage, ec), end;
    for (; !ec && it != end; it.increment(ec)) {
        if (it->is_directory(ec)) continue;
        if (!it->is_regular_file(ec) || !it->file_size(ec) || ec) return false;
        const auto rel = it->path().lexically_relative(stage).generic_string();
        if (rel != "checksums.sha256") files.insert(rel);
    }
    if (ec || files.empty()) return false;
    if (update) {
        if (installed.empty() || kind != (native ? "femc_native" : "data") ||
            !files.contains("BakuganFemC.dll") || !files.contains("mod.json") ||
            detail::extract_json_string_simple(json, "min_port_version") != female_mc_port)
            return false;
        for (const auto &file : files) {
            if (file == "mod.json" || file == "BakuganFemC.dll") continue;
            if (!native) return false;
            const auto ext = std::filesystem::path(file).extension();
            if (ext != ".glb" && ext != ".png" && ext != ".json" && ext != ".anim") return false;
        }
    } else {
        for (const char *lang : {"english", "spanish", "dutch", "swedish", "italian", "german", "french"})
            if (!files.contains(std::string("voices/") + lang + "/gv_hero.pas")) return false;
        for (int i = 0; i < 8; ++i) {
            const auto suffix = std::to_string(i) + ".glb";
            if (!files.contains(i == 7 ? "hair/hair_07_bob.glb" : "hair/hair_0" + suffix)) return false;
            if (i < 5 && !files.contains("caps/cap_0" + suffix)) return false;
            if (i < 6 && (!files.contains("tops/top_0" + suffix) || !files.contains("shoes/shoes_0" + suffix) ||
                          !files.contains(i == 1 ? "bottoms/bottom_01_qun.glb" : "bottoms/bottom_0" + suffix)))
                return false;
        }
    }
    while (std::getline(sums, line)) {
        if (line.size() < 67 || line.substr(64, 2) != "  ") return false;
        const auto rel = line.substr(66);
        if (!files.erase(rel) || hash(stage / rel) != line.substr(0, 64)) return false;
    }
    if (!sums.eof() || !files.empty()) return false;
    return !update || stage_femc_update(stage, installed);
}

inline bool install_pack(const std::filesystem::path &stage, const std::filesystem::path &dst,
                         const ModEntry &entry, const std::string &sha) {
    namespace fs = std::filesystem;
    if (!pack_present(stage, entry.kind) ||
        read_installed_meta(stage).version != entry.version ||
        !write_installed_meta(stage, entry.version, sha)) return false;
    // Stage and destination share a volume. Keep the previous pack until the swap succeeds.
    auto backup = dst;
    backup += ".previous";
    std::error_code ec;
    const bool previous = fs::exists(dst, ec);
    if (ec || fs::exists(backup, ec) || ec) return false;
    if (previous) {
        fs::rename(dst, backup, ec);
        if (ec) return false;
    }
    fs::rename(stage, dst, ec);
    if (ec) {
        if (previous) fs::rename(backup, dst, ec);
        return false;
    }
    // Preserve previously installed female_mc voice streams/banks not shipped in an update pack.
    if (previous && entry.kind == "female_mc") {
        std::error_code vec;
        const auto old_voices = backup / "voices";
        if (fs::is_directory(old_voices, vec)) {
            fs::recursive_directory_iterator it(old_voices, vec), end;
            for (; !vec && it != end; it.increment(vec)) {
                if (!it->is_regular_file(vec)) continue;
                const auto rel = it->path().lexically_relative(old_voices);
                const auto target = dst / "voices" / rel;
                if (!fs::exists(target, vec)) {
                    fs::create_directories(target.parent_path(), vec);
                    fs::copy_file(it->path(), target, fs::copy_options::skip_existing, vec);
                }
            }
        }
    }
    if (previous) fs::remove_all(backup, ec);
    return true;
}
}
