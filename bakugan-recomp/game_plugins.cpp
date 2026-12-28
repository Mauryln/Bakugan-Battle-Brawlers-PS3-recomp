#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include "game_plugins.h"

#include <windows.h>
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <set>

#include "mod_catalog.h"
#include "plugin_abi.h"

namespace bakugan::game_plugins {
namespace {

struct Manifest {
    std::string id;
    std::string version;
    std::string kind;
    std::string dll;
    std::vector<std::string> targets;
    int api_version = 0;
};

std::vector<PluginStatus> g_statuses;
std::vector<HMODULE> g_modules;
std::wstring g_ini_path;
std::string g_host_version;
std::string g_title_id;
std::string g_vfs_root;
std::wstring g_data_root;

std::string lower_ascii(std::string s) {
    for (char &c : s)
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

std::wstring utf8_to_wide(const std::string &s) {
    if (s.empty())
        return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    if (n <= 0)
        return {};
    std::wstring out(static_cast<size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), out.data(), n);
    return out;
}

bool safe_id(std::string_view s) {
    if (s.empty() || s.size() > 64)
        return false;
    for (char c : s) {
        const unsigned char u = static_cast<unsigned char>(c);
        if (std::isalnum(u) || c == '_' || c == '-' || c == '.')
            continue;
        return false;
    }
    return s != "." && s != "..";
}

bool safe_dll_name(std::string_view s) {
    if (s.empty() || s.size() > 96)
        return false;
    if (s.find('\\') != std::string_view::npos || s.find('/') != std::string_view::npos ||
        s.find("..") != std::string_view::npos)
        return false;
    if (s.size() < 5)
        return false;
    return lower_ascii(std::string(s.substr(s.size() - 4))) == ".dll";
}

bool parse_manifest(std::string_view json, Manifest &m) {
    bakugan::mods::detail::JsonCursor cur(json);
    if (!cur.consume('{'))
        return false;
    if (cur.consume('}'))
        return true;
    for (;;) {
        std::string key;
        if (!cur.parse_string(key) || !cur.consume(':'))
            return false;
        if (key == "id" || key == "version" || key == "kind" || key == "dll") {
            std::string value;
            if (!cur.parse_string(value))
                return false;
            if (key == "id") m.id = value;
            else if (key == "version") m.version = value;
            else if (key == "kind") m.kind = value;
            else m.dll = value;
        } else if (key == "api_version") {
            if (!cur.parse_int(m.api_version))
                return false;
        } else if (key == "targets") {
            if (cur.peek() == '"') {
                std::string value;
                if (!cur.parse_string(value))
                    return false;
                m.targets.push_back(value);
            } else if (cur.consume('[')) {
                if (!cur.consume(']')) {
                    for (;;) {
                        std::string value;
                        if (!cur.parse_string(value))
                            return false;
                        m.targets.push_back(value);
                        if (cur.consume(']'))
                            break;
                        if (!cur.consume(','))
                            return false;
                    }
                }
            } else {
                return false;
            }
        } else {
            if (!cur.skip_value())
                return false;
        }
        if (cur.consume('}'))
            return true;
        if (!cur.consume(','))
            return false;
    }
}

bool target_is_game(const Manifest &m) {
    for (const auto &t : m.targets)
        if (lower_ascii(t) == "game")
            return true;
    return false;
}

void host_log(int level, const char *message) {
    if (!message)
        return;
    std::fprintf(stderr, "[game-plugin][%d] %s\n", level, message);
    std::fflush(stderr);
}

int host_set_d00_overlay_dir(const char *dir_utf8) {
    if (!dir_utf8 || !*dir_utf8)
        return 0;
    return _putenv_s("PS3_MOD_ARENA_DIR", dir_utf8) == 0 ? 1 : 0;
}

int host_read_player_ini(const wchar_t *section, const wchar_t *key,
                         wchar_t *out, size_t out_cap) {
    if (!section || !key || !out || out_cap == 0 || g_ini_path.empty())
        return 0;
    const DWORD n = GetPrivateProfileStringW(
        section, key, L"", out, static_cast<DWORD>(out_cap), g_ini_path.c_str());
    return n > 0 ? 1 : 0;
}

} // namespace

void initialize(const InitOptions &opts) {
    shutdown();
    g_host_version = opts.host_version;
    g_title_id = opts.title_id;
    g_vfs_root = opts.vfs_root;
    g_data_root = opts.data_root.wstring();
    g_ini_path = (opts.data_root / L"player.ini").wstring();

    const auto disabled = bakugan::mods::split_seen_ids(opts.disabled_plugins_csv);
    const auto is_disabled = [&](const std::string &id) {
        return std::find(disabled.begin(), disabled.end(), id) != disabled.end();
    };

    BakuganGameHostApi host_api{};
    host_api.api_version = BAKUGAN_GAME_PLUGIN_API_VERSION;
    host_api.struct_size = sizeof(BakuganGameHostApi);
    host_api.host_version = g_host_version.c_str();
    host_api.title_id = g_title_id.c_str();
    host_api.is_ntscu = opts.is_ntscu ? 1 : 0;
    host_api.vm_base = opts.vm_base;
    host_api.vm_size = opts.vm_size;
    host_api.vfs_root = g_vfs_root.c_str();
    host_api.data_root = g_data_root.c_str();
    host_api.log = &host_log;
    host_api.set_d00_overlay_dir = &host_set_d00_overlay_dir;
    host_api.read_player_ini = &host_read_player_ini;

    std::set<std::string> seen_ids;
    struct RootSpec {
        std::filesystem::path dir;
        bool bundled;
    };
    const RootSpec roots[] = {
        {opts.data_root / L"mods", false},
        {opts.exe_dir / L"bundled_mods", true},
    };

    for (const auto &root : roots) {
        std::error_code ec;
        if (root.dir.empty() || !std::filesystem::is_directory(root.dir, ec))
            continue;
        std::vector<std::filesystem::path> dirs;
        for (const auto &entry : std::filesystem::directory_iterator(root.dir, ec)) {
            if (ec) break;
            if (entry.is_directory(ec))
                dirs.push_back(entry.path());
        }
        std::sort(dirs.begin(), dirs.end());

        for (const auto &mod_dir : dirs) {
            const auto manifest_path = mod_dir / L"mod.json";
            if (!std::filesystem::is_regular_file(manifest_path, ec))
                continue;
            Manifest manifest;
            const std::string json = bakugan::mods::detail::read_small_file(manifest_path, 65536);
            if (!parse_manifest(json, manifest))
                continue;
            if (manifest.kind != "plugin" ||
                manifest.api_version != static_cast<int>(BAKUGAN_GAME_PLUGIN_API_VERSION))
                continue;
            if (!target_is_game(manifest))
                continue;
            if (!safe_id(manifest.id) || manifest.version.empty() || !safe_dll_name(manifest.dll))
                continue;
            if (!seen_ids.insert(manifest.id).second)
                continue;

            PluginStatus status{manifest.id, manifest.version, manifest.dll, false, {}};
            if (is_disabled(manifest.id)) {
                status.error = "disabled";
                g_statuses.push_back(std::move(status));
                continue;
            }
            // Bundled arena_continua stays opt-in unless installed in mods/ or enabled via ArenaContinua=1.
            if (root.bundled && manifest.id == "arena_continua" && !opts.arena_continua_opt_in) {
                status.error = "opt-in disabled";
                g_statuses.push_back(std::move(status));
                continue;
            }

            const auto dll_path = mod_dir / utf8_to_wide(manifest.dll);
            if (!std::filesystem::is_regular_file(dll_path, ec)) {
                status.error = "missing dll";
                g_statuses.push_back(std::move(status));
                continue;
            }
            HMODULE module = LoadLibraryExW(
                dll_path.c_str(), nullptr,
                LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
            if (!module) {
                status.error = "could not load dll";
                g_statuses.push_back(std::move(status));
                continue;
            }
            auto init = reinterpret_cast<BakuganGamePluginInitFn>(
                GetProcAddress(module, BAKUGAN_GAME_PLUGIN_ENTRY));
            if (!init) {
                FreeLibrary(module);
                status.error = "missing game plugin entry";
                g_statuses.push_back(std::move(status));
                continue;
            }
            const int rc = init(&host_api, mod_dir.c_str());
            if (rc != 0) {
                FreeLibrary(module);
                status.error = "plugin init failed";
                g_statuses.push_back(std::move(status));
                continue;
            }
            status.loaded = true;
            g_statuses.push_back(std::move(status));
            g_modules.push_back(module);
            std::printf("[game-plugins] loaded %s v%s (%s)\n",
                        manifest.id.c_str(), manifest.version.c_str(),
                        root.bundled ? "bundled" : "mods");
        }
    }
}

void shutdown() {
    for (HMODULE m : g_modules) {
        if (m)
            FreeLibrary(m);
    }
    g_modules.clear();
    g_statuses.clear();
}

const std::vector<PluginStatus> &statuses() {
    return g_statuses;
}

} // namespace bakugan::game_plugins
