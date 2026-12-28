#pragma once

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <unordered_map>
#include <vector>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace bakugan {

namespace ds_music_detail {

inline std::string get_env_string(const char *name) {
#ifdef _WIN32
    char buf[1024] = {};
    const DWORD n = GetEnvironmentVariableA(name, buf, static_cast<DWORD>(sizeof(buf)));
    if (n > 0 && n < sizeof(buf))
        return std::string(buf, n);
    return {};
#else
    const char *e = std::getenv(name);
    return (e && *e) ? std::string(e) : std::string();
#endif
}

inline std::filesystem::path executable_dir() {
#ifdef _WIN32
    char buf[MAX_PATH] = {};
    const DWORD n = GetModuleFileNameA(nullptr, buf, MAX_PATH);
    if (n > 0 && n < MAX_PATH)
        return std::filesystem::path(buf).parent_path();
#endif
    return {};
}

inline std::string to_upper_ascii(const std::string &s) {
    std::string out = s;
    for (char &c : out)
        c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return out;
}

inline bool is_valid_sndp_past(const std::filesystem::path &path) {
    std::error_code ec;
    const auto sz = std::filesystem::file_size(path, ec);
    if (ec || sz < 0x34u)
        return false;
    std::ifstream in(path, std::ios::binary);
    if (!in)
        return false;
    char magic[4] = {};
    if (!in.read(magic, 4))
        return false;
    return std::memcmp(magic, "SNDP", 4) == 0;
}

} // namespace ds_music_detail

inline bool is_ds_music_enabled() {
    const std::string e = ds_music_detail::get_env_string("PS3_DS_MUSIC");
    if (e.empty())
        return false;
    std::string lower;
    lower.reserve(e.size());
    for (char c : e)
        lower.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
    return lower == "1" || lower == "on" || lower == "true" || lower == "yes" || lower == "ds";
}

inline std::string resolve_ds_music_dir(const char *vfs_root) {
    std::error_code ec;
    if (const std::string env_dir = ds_music_detail::get_env_string("PS3_DS_MUSIC_DIR"); !env_dir.empty()) {
        const std::filesystem::path p(env_dir);
        if (std::filesystem::is_directory(p, ec))
            return p.string();
    }

    std::vector<std::filesystem::path> candidates;
    if (const std::string rl_data = ds_music_detail::get_env_string("RECOMPLAUNCHER_DATA"); !rl_data.empty())
        candidates.emplace_back(std::filesystem::path(rl_data) / "mods" / "ds_music");
    if (const std::string gd_root = ds_music_detail::get_env_string("PS3_GAMEDATA_ROOT"); !gd_root.empty())
        candidates.emplace_back(std::filesystem::path(gd_root) / "mods" / "ds_music");
#ifdef _WIN32
    if (const std::string local_app = ds_music_detail::get_env_string("LOCALAPPDATA"); !local_app.empty())
        candidates.emplace_back(std::filesystem::path(local_app) / "BakuganRecomp" / "mods" / "ds_music");
#endif
    candidates.emplace_back(std::filesystem::path("mods") / "ds_music");
    if (vfs_root && *vfs_root) {
        const std::filesystem::path vr(vfs_root);
        candidates.emplace_back(vr / "mods" / "ds_music");
        candidates.emplace_back(vr.parent_path() / "mods" / "ds_music");
        candidates.emplace_back(vr.parent_path().parent_path() / "mods" / "ds_music");
    }
    const std::filesystem::path exe_dir = ds_music_detail::executable_dir();
    if (!exe_dir.empty()) {
        candidates.emplace_back(exe_dir / "mods" / "ds_music");
        candidates.emplace_back(exe_dir.parent_path() / "mods" / "ds_music");
        candidates.emplace_back(exe_dir.parent_path().parent_path() / "mods" / "ds_music");
    }

    for (const auto &c : candidates) {
        if (!c.empty() && std::filesystem::is_directory(c, ec))
            return c.string();
    }
    return {};
}

// Extract uppercase filename only if the guest path is a direct child of SOUND/
// (e.g. ".../USRDIR/SOUND/B_MENU.PAST"). Language voice subdirs like SOUND/SPANISH/VCM*.PAST
// are never matched.
inline bool extract_top_level_sound_past(const char *guest_path, std::string &out_upper_name) {
    if (!guest_path || !*guest_path)
        return false;
    std::string norm(guest_path);
    for (char &c : norm) {
        if (c == '\\')
            c = '/';
    }
    const std::string upper = ds_music_detail::to_upper_ascii(norm);
    const size_t pos = upper.rfind("/SOUND/");
    if (pos == std::string::npos)
        return false;
    const std::string rel = upper.substr(pos + 7u);
    if (rel.empty() || rel.find('/') != std::string::npos)
        return false;
    if (rel.size() < 6u || rel.compare(rel.size() - 5u, 5u, ".PAST") != 0)
        return false;
    out_upper_name = rel;
    return true;
}

struct DsMusicMod {
    bool active = false;
    std::string mod_dir;
    std::unordered_map<std::string, std::string> tracks; // UPPERCASE filename -> host path

    bool init(const char *vfs_root) {
        active = false;
        mod_dir.clear();
        tracks.clear();

        if (!is_ds_music_enabled())
            return false;

        const std::string dir = resolve_ds_music_dir(vfs_root);
        if (dir.empty())
            return false;

        std::error_code ec;
        for (const auto &entry : std::filesystem::directory_iterator(dir, ec)) {
            if (!entry.is_regular_file(ec))
                continue;
            const std::string name = ds_music_detail::to_upper_ascii(entry.path().filename().string());
            if (name.size() < 6u || name.compare(name.size() - 5u, 5u, ".PAST") != 0)
                continue;
            if (!ds_music_detail::is_valid_sndp_past(entry.path()))
                continue;
            std::string host = entry.path().string();
            for (char &c : host) {
                if (c == '\\')
                    c = '/';
            }
            tracks.emplace(name, std::move(host));
        }

        if (tracks.empty())
            return false;

        mod_dir = dir;
        active = true;
        return true;
    }

    const std::string *lookup(const char *guest_path) const {
        if (!active)
            return nullptr;
        std::string key;
        if (!extract_top_level_sound_past(guest_path, key))
            return nullptr;
        auto it = tracks.find(key);
        return (it != tracks.end()) ? &it->second : nullptr;
    }
};

} // namespace bakugan
