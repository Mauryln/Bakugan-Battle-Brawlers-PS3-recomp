#include "launcher_plugins.h"
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>

#ifndef BAKUGAN_TEST_THEMES_DLL
#error "BAKUGAN_TEST_THEMES_DLL must be defined"
#endif
#ifndef BAKUGAN_TEST_LOCALE_DLL
#error "BAKUGAN_TEST_LOCALE_DLL must be defined"
#endif

namespace fs = std::filesystem;
static int g_failures = 0;
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #x); ++g_failures; } } while (0)

static void write_plugin(const fs::path &mods, const char *id, const char *dll_source,
                         const char *kind = "plugin", int api = 1,
                         const char *targets = "[\"launcher\"]") {
    const auto dir = mods / id;
    fs::create_directories(dir);
    const fs::path dll_path(dll_source);
    const auto name = dll_path.filename().wstring();
    fs::copy_file(dll_path, dir / name, fs::copy_options::overwrite_existing);
    std::ofstream out(dir / "mod.json", std::ios::binary);
    out << "{\n"
        << "  \"id\": \"" << id << "\",\n"
        << "  \"version\": \"1.0\",\n"
        << "  \"kind\": \"" << kind << "\",\n"
        << "  \"api_version\": " << api << ",\n"
        << "  \"dll\": \"" << launcher_plugins::wide_to_utf8(name) << "\",\n"
        << "  \"targets\": " << targets << "\n"
        << "}\n";
}

int main() {
    const auto root = fs::temp_directory_path() / "bakugan-launcher-plugins-test";
    std::error_code ec;
    fs::remove_all(root, ec);
    const auto mods = root / "mods";
    const auto profile = root / "profile";
    fs::create_directories(mods / "broken_plugin");
    {
        std::ofstream bad(mods / "broken_plugin" / "mod.json", std::ios::binary);
        bad << "{not valid json";
    }
    write_plugin(mods, "themes", BAKUGAN_TEST_THEMES_DLL);
    write_plugin(mods, "locale", BAKUGAN_TEST_LOCALE_DLL);
    write_plugin(mods, "wrong_target", BAKUGAN_TEST_LOCALE_DLL, "plugin", 1, "[\"game\"]");
    write_plugin(mods, "wrong_api", BAKUGAN_TEST_LOCALE_DLL, "plugin", 2);

    launcher_plugins::initialize(mods, profile, "");
    CHECK(launcher_plugins::themes().size() == 2);
    CHECK(launcher_plugins::themes()[0].id == "themes:tokyo_night");
    CHECK(launcher_plugins::themes()[0].name == "Tokyo Night");
    CHECK(launcher_plugins::themes()[1].id == "themes:tokyo_night_storm");
    CHECK(launcher_plugins::locales().size() == 1);
    CHECK(launcher_plugins::locales()[0].code == "pt-br");
    CHECK(launcher_plugins::game_languages().size() == 1);
    CHECK(launcher_plugins::game_languages()[0].code == "pt-br");
    {
        bool cached_dll = false;
        for (const auto &entry : fs::directory_iterator(profile / "plugin_cache", ec)) {
            if (entry.path().extension() == L".dll") {
                cached_dll = true;
                break;
            }
        }
        CHECK(cached_dll);
    }
    {
        BakuganThemePalette palette{};
        CHECK(launcher_plugins::find_theme("themes:tokyo_night", palette));
        CHECK(palette.base == 0x16161E);
        CHECK(palette.accent == 0x7AA2F7);
        CHECK(!launcher_plugins::find_theme("themes:missing", palette));
    }
    CHECK(launcher_plugins::has_locale("pt-br"));
    CHECK(!launcher_plugins::has_locale("es-419"));
    CHECK(launcher_plugins::set_active_locale("pt-br"));
    const wchar_t *translated = launcher_plugins::translate(L"Settings");
    CHECK(translated && std::wstring(translated) == L"Configurações");
    const wchar_t *fallback = launcher_plugins::translate(L"Unknown key");
    CHECK(fallback && std::wstring(fallback) == L"Unknown key");
    CHECK(!launcher_plugins::set_active_locale("missing"));
    launcher_plugins::shutdown();
    CHECK(launcher_plugins::themes().empty());

    launcher_plugins::initialize(mods, profile, "themes,locale");
    CHECK(launcher_plugins::themes().empty());
    CHECK(launcher_plugins::locales().empty());
    launcher_plugins::shutdown();
    fs::remove_all(root, ec);
    std::printf("Launcher plugins test: %s (%d failures)\n", g_failures ? "FAIL" : "PASS", g_failures);
    return g_failures ? 1 : 0;
}
