#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>
#include "plugin_abi.h"

namespace launcher_plugins {

struct ThemeInfo {
    std::string id;
    std::string name;
    BakuganThemePalette palette{};
};

struct LocaleInfo {
    std::string code;
    std::string label;
};

struct LanguageInfo {
    std::string code;
    std::string label;
};

struct PluginStatus {
    std::string id;
    std::string version;
    std::string dll;
    bool loaded = false;
    std::string error;
};

std::wstring utf8_to_wide(std::string_view text);
std::string wide_to_utf8(std::wstring_view text);

void initialize(const std::filesystem::path &mods_root,
                const std::filesystem::path &profile_root,
                const std::string &disabled_csv);
void shutdown();

const std::vector<ThemeInfo> &themes();
const std::vector<LocaleInfo> &locales();
const std::vector<LanguageInfo> &game_languages();
const std::vector<PluginStatus> &statuses();

bool has_locale(std::string_view code);
bool set_active_locale(std::string_view code);
const wchar_t *translate(const wchar_t *english_utf16);
bool find_theme(std::string_view id, BakuganThemePalette &palette);

} // namespace launcher_plugins
