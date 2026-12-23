#pragma once
#include "mod_catalog.h"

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
    if (kind == "female_mc")
        return file("mod.json") && file("manifest.json") && file("d00/2577.bin") &&
               file("d00/3339.bin") && file("voices/english/gv_hero.pas") &&
               file("voices/swedish/gv_hero.pas");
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
    const auto base = app / "bundled_mods" / name;
    const auto has_base = pack_present(base, kind);
    std::vector<std::string> folders{name};
    if (kind == "white_naga") folders.push_back("white-naga");
    else if (kind == "extra_players") folders.push_back("extra_players");
    else if (kind == "female_mc") folders.push_back("female-mc");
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
    if (previous) fs::remove_all(backup, ec);
    return true;
}
}
