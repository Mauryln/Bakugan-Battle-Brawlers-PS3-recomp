#pragma once
#include "mod_catalog.h"

namespace bakugan::mods {
inline bool bundled_kind(std::string_view kind) {
    return kind == "white_naga" || kind == "extra_players";
}

inline bool pack_present(const std::filesystem::path &dir, bool naga) {
    std::error_code ec;
    const auto file = [&](const char *name) {
        return std::filesystem::is_regular_file(dir / name, ec);
    };
    return naga ? file("811.bin") && file("4016.bin") && file("3599.bin")
                : file("battle_slots.bin") && file("alice/949.bin") &&
                  file("hal_g/928.bin") && file("selector/2321.bin");
}

// The installer owns the offline copy. The launcher updates only the profile.
inline std::filesystem::path resolve_pack(const std::filesystem::path &profile,
                                          const std::filesystem::path &app, bool naga) {
    const auto name = naga ? "white_naga" : "alice_hal_g";
    const auto base = app / "bundled_mods" / name;
    const auto has_base = pack_present(base, naga);
    for (const auto folder : {name, naga ? "white-naga" : "extra_players"}) {
        const auto local = profile / "mods" / folder;
        if (!pack_present(local, naga)) continue;
        if (has_base) {
            const auto version = read_installed_meta(local).version;
            if (version.empty() || compare_versions_newer(read_installed_meta(base).version, version))
                continue;
        }
        return local;
    }
    return has_base ? base : std::filesystem::path{};
}

inline bool install_pack(const std::filesystem::path &stage, const std::filesystem::path &dst,
                         const ModEntry &entry, const std::string &sha) {
    namespace fs = std::filesystem;
    if (!pack_present(stage, entry.kind == "white_naga") ||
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
} // namespace bakugan::mods
