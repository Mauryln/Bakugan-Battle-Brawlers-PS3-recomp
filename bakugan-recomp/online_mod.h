#pragma once

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace bakugan::online_mod {

inline constexpr int kApiVersion = 1;

namespace detail {

inline std::wstring get_env_w(const wchar_t *name) {
#ifdef _WIN32
    wchar_t buf[2048]{};
    const DWORD n = GetEnvironmentVariableW(name, buf, static_cast<DWORD>(std::size(buf)));
    if (n > 0 && n < std::size(buf)) return std::wstring(buf, n);
#else
    (void)name;
#endif
    return {};
}

inline std::string get_env_a(const char *name) {
#ifdef _WIN32
    char buf[2048]{};
    const DWORD n = GetEnvironmentVariableA(name, buf, static_cast<DWORD>(std::size(buf)));
    if (n > 0 && n < std::size(buf)) return std::string(buf, n);
    return {};
#else
    const char *e = std::getenv(name);
    return (e && *e) ? std::string(e) : std::string{};
#endif
}

inline std::filesystem::path executable_dir() {
#ifdef _WIN32
    wchar_t buf[MAX_PATH]{};
    const DWORD n = GetModuleFileNameW(nullptr, buf, MAX_PATH);
    if (n > 0 && n < MAX_PATH) return std::filesystem::path(buf).parent_path();
#endif
    return {};
}

inline std::string trim(std::string s) {
    auto is_ws = [](unsigned char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; };
    while (!s.empty() && is_ws(static_cast<unsigned char>(s.front()))) s.erase(s.begin());
    while (!s.empty() && is_ws(static_cast<unsigned char>(s.back()))) s.pop_back();
    return s;
}

inline std::string read_json_string_field(const std::string &json, const std::string &key) {
    const std::string needle = "\"" + key + "\"";
    size_t pos = json.find(needle);
    if (pos == std::string::npos) return {};
    pos = json.find(':', pos + needle.size());
    if (pos == std::string::npos) return {};
    pos = json.find('"', pos + 1);
    if (pos == std::string::npos) return {};
    size_t end = json.find('"', pos + 1);
    if (end == std::string::npos) return {};
    return json.substr(pos + 1, end - pos - 1);
}

inline int read_json_int_field(const std::string &json, const std::string &key) {
    const std::string needle = "\"" + key + "\"";
    size_t pos = json.find(needle);
    if (pos == std::string::npos) return 0;
    pos = json.find(':', pos + needle.size());
    if (pos == std::string::npos) return 0;
    ++pos;
    while (pos < json.size() && (json[pos] == ' ' || json[pos] == '\t')) ++pos;
    return std::atoi(json.c_str() + pos);
}

} // namespace detail

struct ModInfo {
    bool installed = false;
    bool api_compatible = false;
    int api_version = 0;
    std::string version;
    std::string firebase_url;
    std::string firebase_auth;
    std::wstring mod_dir;
    std::wstring runtime_dir;
};

inline bool is_enabled_by_env() {
    std::string v = detail::trim(detail::get_env_a("PS3_ONLINE_MOD"));
    for (char &c : v) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return v == "1" || v == "true" || v == "on" || v == "yes";
}

inline std::wstring resolve_mod_dir() {
    std::error_code ec;
    if (const std::wstring env_dir = detail::get_env_w(L"PS3_ONLINE_MOD_DIR"); !env_dir.empty()) {
        const std::filesystem::path p(env_dir);
        if (std::filesystem::is_directory(p, ec)) return p.wstring();
    }

    std::vector<std::filesystem::path> candidates;
    if (const std::wstring rl = detail::get_env_w(L"RECOMPLAUNCHER_DATA"); !rl.empty())
        candidates.emplace_back(std::filesystem::path(rl) / L"mods" / L"online_multiplayer");
    if (const std::wstring la = detail::get_env_w(L"LOCALAPPDATA"); !la.empty())
        candidates.emplace_back(std::filesystem::path(la) / L"BakuganRecomp" / L"mods" / L"online_multiplayer");
    const auto exe = detail::executable_dir();
    if (!exe.empty()) {
        candidates.emplace_back(exe / L"mods" / L"online_multiplayer");
        candidates.emplace_back(exe.parent_path() / L"mods" / L"online_multiplayer");
        candidates.emplace_back(exe.parent_path().parent_path() / L"mods" / L"online_multiplayer");
    }
    candidates.emplace_back(std::filesystem::path(L"mods") / L"online_multiplayer");

    for (const auto &c : candidates) {
        if (!c.empty() && std::filesystem::is_directory(c, ec)) return c.wstring();
    }
    return {};
}

inline ModInfo inspect_mod(const std::wstring &dir_override = L"") {
    ModInfo info{};
    const std::wstring dir = dir_override.empty() ? resolve_mod_dir() : dir_override;
    if (dir.empty()) return info;

    std::error_code ec;
    const std::filesystem::path root(dir);
    if (!std::filesystem::is_directory(root, ec)) return info;
    info.mod_dir = root.wstring();
    info.runtime_dir = (root / L"runtime").wstring();

    // Read mod.json (version + api_version ABI contract).
    {
        std::ifstream f(root / L"mod.json");
        if (f.is_open()) {
            std::string body((std::istreambuf_iterator<char>(f)), {});
            info.version = detail::read_json_string_field(body, "version");
            info.api_version = detail::read_json_int_field(body, "api_version");
        }
    }

    // Read online_config.ini (firebase_url, optional firebase_auth) — kept out of source code.
    {
        std::ifstream f(root / L"online_config.ini");
        for (std::string line; std::getline(f, line);) {
            line = detail::trim(std::move(line));
            if (line.empty() || line[0] == '#' || line[0] == ';' || line[0] == '[') continue;
            size_t eq = line.find('=');
            if (eq == std::string::npos) continue;
            std::string k = detail::trim(line.substr(0, eq));
            std::string v = detail::trim(line.substr(eq + 1));
            for (char &c : k) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            if (k == "firebase_url") {
                while (!v.empty() && v.back() == '/') v.pop_back();
                info.firebase_url = std::move(v);
            } else if (k == "firebase_auth") {
                info.firebase_auth = std::move(v);
            }
        }
    }

    // Env overrides take precedence over online_config.ini.
    if (std::string env_url = detail::trim(detail::get_env_a("BAKUGAN_FIREBASE_URL")); !env_url.empty()) {
        while (!env_url.empty() && env_url.back() == '/') env_url.pop_back();
        info.firebase_url = std::move(env_url);
    }
    if (std::string env_auth = detail::trim(detail::get_env_a("BAKUGAN_FIREBASE_AUTH")); !env_auth.empty()) {
        info.firebase_auth = std::move(env_auth);
    }

    const auto moon = root / L"runtime" / L"moonbuild" / L"app" / L"release" / L"Moonlight.exe";
    const auto sun = root / L"runtime" / L"Sunshine" / L"cmake-build-bakugan" / L"sunshine.exe";
    info.installed = std::filesystem::is_regular_file(moon, ec) || std::filesystem::is_regular_file(sun, ec);
    info.api_compatible = info.installed && (info.api_version == kApiVersion);
    return info;
}

inline bool is_active() {
    if (!is_enabled_by_env()) return false;
    const ModInfo info = inspect_mod();
    if (info.api_compatible) return true;
    // Allow developer fork testing when BAKUGAN_FORK_ROOT is explicitly set alongside PS3_ONLINE_MOD=1.
    return !detail::get_env_w(L"BAKUGAN_FORK_ROOT").empty();
}

} // namespace bakugan::online_mod
