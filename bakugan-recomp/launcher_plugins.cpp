#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include "launcher_plugins.h"

#include <windows.h>
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <memory>
#include <unordered_map>

#include "mod_catalog.h"

#ifndef BAKUGAN_VERSION
#define BAKUGAN_VERSION "0.0.0"
#endif

namespace launcher_plugins {
namespace {

struct Manifest {
    std::string id;
    std::string version;
    std::string kind;
    std::string dll;
    std::vector<std::string> targets;
    int api_version = 0;
};

struct PluginRecord {
    std::string id;
    std::string version;
    std::string dll;
    bool loaded = false;
    std::string error;
};

struct LocaleRecord {
    std::string plugin_id;
    std::string code;
    std::string label;
    const char *(*translate)(const char *) = nullptr;
};

struct ThemeRecord {
    std::string plugin_id;
    ThemeInfo info;
};

struct LanguageRecord {
    std::string plugin_id;
    LanguageInfo info;
};

std::vector<PluginRecord> g_plugins;
std::vector<ThemeInfo> g_themes;
std::vector<ThemeRecord> g_theme_records;
std::vector<LocaleInfo> g_locales;
std::vector<LocaleRecord> g_locale_records;
std::vector<LanguageInfo> g_languages;
std::vector<LanguageRecord> g_language_records;
std::vector<PluginStatus> g_statuses;
std::vector<HMODULE> g_modules;
std::vector<std::filesystem::path> g_cache_files;
std::string g_current_plugin;
std::string g_active_locale;
std::unordered_map<std::string, std::wstring> g_translation_cache;

std::string lower_ascii(std::string s) {
    for (char &c : s)
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

bool safe_id(std::string_view s, bool allow_colon = false) {
    if (s.empty() || s.size() > 64)
        return false;
    for (char c : s) {
        const unsigned char u = static_cast<unsigned char>(c);
        if (std::isalnum(u) || c == '_' || c == '-' || (allow_colon && c == ':') || c == '.')
            continue;
        return false;
    }
    return s != "." && s != "..";
}

bool safe_language_code(std::string_view s) {
    if (s.empty() || s.size() > 24)
        return false;
    for (char c : s) {
        const unsigned char u = static_cast<unsigned char>(c);
        if (std::isalnum(u) || c == '-')
            continue;
        return false;
    }
    return true;
}

bool safe_dll_name(std::string_view s) {
    if (s.empty() || s.size() > 96)
        return false;
    if (s.find('\\') != std::string_view::npos || s.find('/') != std::string_view::npos ||
        s.find("..") != std::string_view::npos)
        return false;
    if (s.size() < 5)
        return false;
    const std::string tail = lower_ascii(std::string(s.substr(s.size() - 4)));
    return tail == ".dll";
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
            break;
        if (!cur.consume(','))
            return false;
    }
    return true;
}

bool target_is_launcher(const Manifest &m) {
    if (m.targets.empty())
        return true;
    for (const auto &t : m.targets)
        if (t == "launcher")
            return true;
    return false;
}

void remove_registrations(const std::string &plugin_id) {
    g_locale_records.erase(
        std::remove_if(g_locale_records.begin(), g_locale_records.end(),
                       [&](const LocaleRecord &r) { return r.plugin_id == plugin_id; }),
        g_locale_records.end());
    g_locales.clear();
    for (const auto &r : g_locale_records)
        g_locales.push_back({r.code, r.label});
    g_theme_records.erase(
        std::remove_if(g_theme_records.begin(), g_theme_records.end(),
                       [&](const ThemeRecord &r) { return r.plugin_id == plugin_id; }),
        g_theme_records.end());
    g_themes.clear();
    for (const auto &r : g_theme_records)
        g_themes.push_back(r.info);
    g_language_records.erase(
        std::remove_if(g_language_records.begin(), g_language_records.end(),
                       [&](const LanguageRecord &r) { return r.plugin_id == plugin_id; }),
        g_language_records.end());
    g_languages.clear();
    for (const auto &r : g_language_records)
        g_languages.push_back(r.info);
}

int host_register_theme(const BakuganLauncherTheme *theme) {
    if (!theme || !theme->id || !theme->name || !theme->palette)
        return 0;
    if (!safe_id(theme->id) || std::string(theme->id).size() > 48)
        return 0;
    if (g_current_plugin.empty())
        return 0;
    std::string id = g_current_plugin + ":" + theme->id;
    for (const auto &existing : g_theme_records)
        if (existing.info.id == id)
            return 0;
    ThemeRecord record;
    record.plugin_id = g_current_plugin;
    record.info.id = id;
    record.info.name = theme->name;
    record.info.palette = *theme->palette;
    g_theme_records.push_back(record);
    g_themes.push_back(record.info);
    return 1;
}

int host_register_locale(const BakuganLauncherLocale *locale) {
    if (!locale || !locale->code || !locale->label || !locale->translate)
        return 0;
    if (g_current_plugin.empty())
        return 0;
    const std::string code = lower_ascii(locale->code);
    if (!safe_language_code(code) || code == "auto" || code == "es" || code == "en")
        return 0;
    for (const auto &existing : g_locale_records)
        if (existing.code == code)
            return 0;
    LocaleRecord record;
    record.plugin_id = g_current_plugin;
    record.code = code;
    record.label = locale->label;
    record.translate = locale->translate;
    g_locale_records.push_back(record);
    g_locales.push_back({record.code, record.label});
    return 1;
}

int host_register_game_language(const BakuganLauncherLanguage *language) {
    if (!language || !language->code || !language->label)
        return 0;
    if (g_current_plugin.empty())
        return 0;
    const std::string code = lower_ascii(language->code);
    if (!safe_language_code(code))
        return 0;
    for (const auto &existing : g_language_records)
        if (existing.info.code == code)
            return 0;
    LanguageRecord record;
    record.plugin_id = g_current_plugin;
    record.info.code = code;
    record.info.label = language->label;
    g_language_records.push_back(record);
    g_languages.push_back(record.info);
    return 1;
}

void host_log(int level, const char *message) {
    if (!message)
        return;
    char buffer[1024];
    std::snprintf(buffer, sizeof(buffer), "[plugins][%d][%s] %s", level,
                  g_current_plugin.c_str(), message);
    OutputDebugStringA(buffer);
    OutputDebugStringA("\n");
}

BakuganLauncherHostApi g_host_api{
    BAKUGAN_PLUGIN_API_VERSION,
    static_cast<uint32_t>(sizeof(BakuganLauncherHostApi)),
    BAKUGAN_VERSION,
    &host_log,
    &host_register_theme,
    &host_register_locale,
    &host_register_game_language,
};

} // namespace

std::wstring utf8_to_wide(std::string_view text) {
    if (text.empty())
        return {};
    const int count = MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()),
                                          nullptr, 0);
    if (count <= 0)
        return {};
    std::wstring out(static_cast<size_t>(count), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), out.data(), count);
    return out;
}

std::string wide_to_utf8(std::wstring_view text) {
    if (text.empty())
        return {};
    const int count = WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()),
                                          nullptr, 0, nullptr, nullptr);
    if (count <= 0)
        return {};
    std::string out(static_cast<size_t>(count), '\0');
    WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), out.data(), count,
                        nullptr, nullptr);
    return out;
}

void initialize(const std::filesystem::path &mods_root,
                const std::filesystem::path &profile_root,
                const std::string &disabled_csv) {
    shutdown();
    const auto disabled = bakugan::mods::split_seen_ids(disabled_csv);
    std::error_code ec;
    if (!std::filesystem::is_directory(mods_root, ec))
        return;

    std::vector<std::filesystem::path> directories;
    for (const auto &entry : std::filesystem::directory_iterator(mods_root, ec)) {
        if (ec)
            break;
        if (entry.is_directory(ec))
            directories.push_back(entry.path());
    }
    std::sort(directories.begin(), directories.end());

    const auto cache_root = profile_root / L"plugin_cache";
    std::filesystem::create_directories(cache_root, ec);
    if (ec)
        return;

    for (const auto &mod_dir : directories) {
        Manifest manifest;
        const auto manifest_path = mod_dir / L"mod.json";
        if (!std::filesystem::is_regular_file(manifest_path, ec))
            continue;
        const std::string json =
            bakugan::mods::detail::read_small_file(manifest_path, 65536);
        if (!parse_manifest(json, manifest))
            continue;
        if (manifest.kind != "plugin" || manifest.api_version != BAKUGAN_PLUGIN_API_VERSION)
            continue;
        if (!target_is_launcher(manifest))
            continue;
        const std::string id = manifest.id;
        if (!safe_id(id) || manifest.version.empty() || !safe_dll_name(manifest.dll))
            continue;

        PluginRecord record;
        record.id = id;
        record.version = manifest.version;
        record.dll = manifest.dll;
        if (std::find(disabled.begin(), disabled.end(), id) != disabled.end()) {
            record.error = "disabled";
            g_plugins.push_back(record);
            continue;
        }
        const auto source_dll = mod_dir / utf8_to_wide(manifest.dll);
        if (!std::filesystem::is_regular_file(source_dll, ec)) {
            record.error = "missing dll";
            g_plugins.push_back(record);
            continue;
        }
        const auto cache_dll =
            cache_root / (utf8_to_wide(id) + L"_" + std::to_wstring(GetCurrentProcessId()) + L".dll");
        if (!CopyFileW(source_dll.c_str(), cache_dll.c_str(), FALSE)) {
            record.error = "could not stage dll";
            g_plugins.push_back(record);
            continue;
        }
        HMODULE module = LoadLibraryExW(
            cache_dll.c_str(), nullptr,
            LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
        if (!module) {
            record.error = "could not load dll";
            g_plugins.push_back(record);
            continue;
        }
        auto init = reinterpret_cast<BakuganLauncherPluginInitFn>(
            GetProcAddress(module, BAKUGAN_LAUNCHER_PLUGIN_ENTRY));
        if (!init) {
            FreeLibrary(module);
            record.error = "missing plugin entry";
            g_plugins.push_back(record);
            continue;
        }
        g_current_plugin = id;
        const int result = init(&g_host_api, mod_dir.c_str());
        g_current_plugin.clear();
        if (result != 0) {
            remove_registrations(id);
            FreeLibrary(module);
            record.error = "plugin init failed";
            g_plugins.push_back(record);
            continue;
        }
        record.loaded = true;
        g_plugins.push_back(record);
        g_modules.push_back(module);
        g_cache_files.push_back(cache_dll);
    }
}

void shutdown() {
    g_translation_cache.clear();
    g_active_locale.clear();
    for (HMODULE module : g_modules) {
        if (module)
            FreeLibrary(module);
    }
    g_modules.clear();
    std::error_code ec;
    for (const auto &file : g_cache_files)
        std::filesystem::remove(file, ec);
    g_cache_files.clear();
    g_plugins.clear();
    g_themes.clear();
    g_theme_records.clear();
    g_locales.clear();
    g_locale_records.clear();
    g_languages.clear();
    g_language_records.clear();
    g_statuses.clear();
}

const std::vector<ThemeInfo> &themes() { return g_themes; }
const std::vector<LocaleInfo> &locales() { return g_locales; }
const std::vector<LanguageInfo> &game_languages() { return g_languages; }

const std::vector<PluginStatus> &statuses() {
    g_statuses.clear();
    for (const auto &p : g_plugins)
        g_statuses.push_back({p.id, p.version, p.dll, p.loaded, p.error});
    return g_statuses;
}

bool has_locale(std::string_view code) {
    const std::string lower = lower_ascii(std::string(code));
    for (const auto &l : g_locale_records)
        if (l.code == lower)
            return true;
    return false;
}

bool set_active_locale(std::string_view code) {
    const std::string lower = lower_ascii(std::string(code));
    if (lower == g_active_locale)
        return true;
    if (!lower.empty() && !has_locale(lower))
        return false;
    g_active_locale = lower;
    g_translation_cache.clear();
    return true;
}

const wchar_t *translate(const wchar_t *english_utf16) {
    if (!english_utf16 || g_active_locale.empty())
        return nullptr;
    const LocaleRecord *provider = nullptr;
    for (const auto &l : g_locale_records) {
        if (l.code == g_active_locale) {
            provider = &l;
            break;
        }
    }
    if (!provider || !provider->translate)
        return nullptr;
    const std::string key = wide_to_utf8(english_utf16);
    auto it = g_translation_cache.find(key);
    if (it != g_translation_cache.end())
        return it->second.c_str();
    const char *translated = provider->translate(key.c_str());
    std::wstring wide;
    if (translated && *translated)
        wide = utf8_to_wide(translated);
    else
        wide = english_utf16;
    auto inserted = g_translation_cache.emplace(key, std::move(wide));
    return inserted.first->second.c_str();
}

bool find_theme(std::string_view id, BakuganThemePalette &palette) {
    for (const auto &t : g_themes) {
        if (t.id == id) {
            palette = t.palette;
            return true;
        }
    }
    return false;
}

} // namespace launcher_plugins
