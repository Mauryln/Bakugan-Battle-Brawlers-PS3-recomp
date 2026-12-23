#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include "fps_cap.h"
#include "savedata_gdi_cache.h"
#include "player_config.h"
#include "d00_overlay.h"
#include "store_patch.h"
#include "portrait_patch.h"
#include "gamepad_devices.h"
#include "input_model.h"
#include "input_profile_client.h"
#include "input_context.h"
#include <filesystem>
#include <fstream>
#include <cstdio>
#include <cmath>
#include <cstring>
#include <limits>
#include <vector>

static int failures = 0;
#define CHECK(x)                                                                                             \
    do {                                                                                                     \
        if (!(x)) {                                                                                          \
            std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #x);                                        \
            ++failures;                                                                                      \
        }                                                                                                    \
    } while (0)
int main() {
    using namespace player;
    {
        namespace fs = std::filesystem;
        const auto dir = fs::temp_directory_path() / ("bakugan-profiles-" + std::to_string(GetCurrentProcessId()));
        CHECK(fs::create_directories(dir / "guest"));
        const auto host = dir / "player.ini", guest = dir / "guest" / "player.ini";
        // Old/missing keymap version would trigger a write through the offline loader.
        std::ofstream(host) << "[Input]\nGyroSensitivity=0.8\nDeadzone=0.35\n";
        std::ofstream(guest) << "[Input]\nGyroSensitivity=1.8\nGyroInvertX=1\nToggleSteerRolling=1\n"
                              "Deadzone=0.05\nbutton_prompts=xbox\n[Gamepad.Nintendo]\n14=button:2\n15=button:0\n";
        auto bytes = [](const auto &file) {
            std::ifstream in(file, std::ios::binary);
            return std::string(std::istreambuf_iterator<char>(in), {});
        };
        const auto h = bytes(host), g = bytes(guest);
        CHECK(!h.empty() && !g.empty() && separate_guest_config(guest, host));
        CHECK(!separate_guest_config(host, host));
        const auto saved = [](const wchar_t *name) {
            const auto p = _wgetenv(name);
            return std::wstring(p ? p : L"");
        };
        auto prev_guest = saved(L"BAKUGAN_GUEST_DATA"), prev_host = saved(L"PS3_PLAYER_CONFIG");
        _wputenv_s(L"PS3_PLAYER_CONFIG", host.c_str());
        _wputenv_s(L"BAKUGAN_GUEST_DATA", guest.parent_path().c_str());
        Config a, b;
        CHECK(load(a, host, nullptr, false) && load_guest_config(b));
        _wputenv_s(L"BAKUGAN_GUEST_DATA", prev_guest.c_str());
        _wputenv_s(L"PS3_PLAYER_CONFIG", prev_host.c_str());
        CHECK(a.deadzone == .35f && b.deadzone == .05f);
        CHECK(gamepad_bindings(b, GamepadProfile::Nintendo)[CROSS].code == 2);
        CHECK(a.gyro_sensitivity == .8f && b.gyro_sensitivity == 1.8f);
        InputProfile left, right;
        left.settings = input_settings(a);
        right.settings = input_settings(b);
        using Style = ButtonPromptStyle;
        const auto styles = resolve_port_prompt_styles({Style::PlayStation}, std::nullopt,
            {std::nullopt, Style::Nintendo, Style::Nintendo}, {Style::Xbox, right.settings.prompts});
        CHECK(styles[0] == Style::PlayStation && styles[1] == Style::Xbox && styles[2] == Style::Nintendo);
        ProfilePad ps, sw;
        left.motion = right.motion = MotionSample{1, true, {2.f, 9.f, 0.f}, {0.f, .7f, 0.f}};
        left.actions.values[R2] = right.actions.values[R2] = 1.f;
        for (int i = 0; i < 60; ++i) {
            ps.evaluate(left, 10, 1, .008f, 100 + 8*i, false, true);
            sw.evaluate(right, 20, 1, .008f, 100 + 8*i, false, true);
        }
        CHECK(ps.sixaxis.gyro[1] * sw.sixaxis.gyro[1] < 0);
        CHECK(std::abs(ps.sixaxis.gyro[1]) < std::abs(sw.sixaxis.gyro[1]));
        left.actions.values[R2] = right.actions.values[R2] = 0.f;
        CHECK(ps.evaluate(left, 10, 1, .008f, 600, false, true).r2 == 0);
        CHECK(sw.evaluate(right, 20, 1, .008f, 600, false, true).r2 == 255);
        CHECK(sw.evaluate(right, 20, 2, .008f, 610, false, true).r2 == 0);
        right.actions.values[MOTION_THROW] = 1.f;
        sw.evaluate(right, 20, 2, .008f, 620, false, false);
        CHECK(sw.pulse.held && !ps.pulse.held);
        CHECK(bytes(host) == h && bytes(guest) == g);
        fs::remove(host);
        fs::remove(guest);
        fs::remove(dir / "guest");
        fs::remove(dir);
    }
    auto c = defaults();
    CHECK(c.frame_gen == L"off");
    CHECK(c.motion == MotionMode::Auto);
    CHECK(c.sixaxis_profile == SixaxisProfile::Standard);
    CHECK(c.deadzone == 0.15f && c.gyro_sensitivity == 1.00f && c.sixaxis_smoothing == 0.45f);
    CHECK(c.button_prompts == L"auto");
    CHECK(!c.pc_controls);
    CHECK(!has_input_overrides(c));
    c.button_prompts = L"xbox";
    CHECK(has_input_overrides(c));
    c.button_prompts = L"auto";
    CHECK(!has_input_overrides(c));
    const Binding south{BindingKind::Button, SDL_GAMEPAD_BUTTON_SOUTH};
    CHECK(gamepad_bindings(c, GamepadProfile::Xbox)[CROSS] == south);
    Binding b;
    CHECK(!parse_binding(L"key:999", b));
    CHECK(!parse_binding(L"axis+:6", b));
    CHECK(!parse_binding(L"mouse:99", b));
    CHECK(!parse_binding(L"key:12oops", b));
    CHECK(parse_binding(L"axis-:3", b) && b.kind == BindingKind::AxisNegative && b.code == 3);
    auto path = std::filesystem::temp_directory_path() / L"bakugan-player-test-\u00f1.ini";
    std::filesystem::remove(path);
    c.language = L"es";
    c.render_resolution = L"1440p";
    c.display_mode = L"fullscreen";
    c.aa_mode = L"off";
    c.frame_gen = L"fsr3";
    c.aniso = 4;
    c.deadzone = 0.22f;
    c.keyboard[CROSS] = {BindingKind::Key, 'B'};
    auto xbox_bindings = default_gamepad_bindings();
    xbox_bindings[CROSS] = {BindingKind::Button, SDL_GAMEPAD_BUTTON_WEST};
    c.gamepad_profiles[static_cast<int>(GamepadProfile::Xbox)] = xbox_bindings;
    c.device_guid = "test-guid";
    c.device_serial = "serial";
    c.motion = MotionMode::RightStick;
    std::wstring error;
    CHECK(save(c, path.wstring(), &error));
    CHECK(GetPrivateProfileIntW(L"Keyboard", L"keymap_version", 0, path.c_str()) == KEYMAP_VERSION);
    wchar_t fps[16];
    CHECK(GetPrivateProfileStringW(L"Graphics", L"FPS", L"", fps, 16, path.c_str()) &&
          std::wstring(fps) == L"30");
    Config loaded;
    CHECK(load(loaded, path.wstring(), &error));
    CHECK(!loaded.pc_controls);
    CHECK(GetPrivateProfileStringW(L"Input", L"VibrationStrength", L"", fps, 16, path.c_str()) == 0);
    CHECK(loaded.language == c.language && loaded.render_resolution == c.render_resolution);
    CHECK(loaded.aa_mode == L"off" && loaded.aniso == 4);
    CHECK(loaded.frame_gen == L"fsr3");
    CHECK(loaded.display_mode == L"fullscreen");
    CHECK(WritePrivateProfileStringW(L"Graphics", L"Window", L"windowed", path.c_str()));
    CHECK(load(loaded, path.wstring(), &error) && loaded.display_mode == L"fullscreen");
    CHECK(WritePrivateProfileStringW(L"Graphics", L"display_mode", nullptr, path.c_str()));
    CHECK(load(loaded, path.wstring(), &error) && loaded.display_mode == L"windowed");
    wchar_t ini_frame_gen[16];
    CHECK(GetPrivateProfileStringW(L"Graphics", L"frame_gen", L"", ini_frame_gen, 16, path.c_str()) &&
          std::wstring(ini_frame_gen) == L"fsr3");
    CHECK(WritePrivateProfileStringW(L"Graphics", L"frame_gen", L"off", path.c_str()));
    CHECK(load(loaded, path.wstring(), &error) && loaded.frame_gen == L"off");
    CHECK(WritePrivateProfileStringW(L"Graphics", L"frame_gen", L"invalid", path.c_str()));
    CHECK(std::abs(loaded.deadzone - c.deadzone) < 0.001f && loaded.motion == c.motion);
    CHECK(loaded.keyboard[CROSS].code == 'B' && gamepad_bindings(loaded, GamepadProfile::Xbox) == xbox_bindings);
    for (const auto &profile : loaded.gamepad_profiles)
        CHECK(profile.has_value());
    CHECK(gamepad_bindings(loaded, GamepadProfile::Nintendo)[CROSS] == south);
    CHECK(gamepad_bindings(loaded, GamepadProfile::Generic)[CROSS] == south);
    CHECK(loaded.device_guid == c.device_guid && loaded.device_serial == c.device_serial);
    CHECK(WritePrivateProfileStringW(L"Graphics", L"RenderResolution", L"nonsense", path.c_str()));
    CHECK(WritePrivateProfileStringW(L"Graphics", L"AAMode", L"invalid", path.c_str()));
    CHECK(WritePrivateProfileStringW(L"Keyboard", L"14", L"key:9999", path.c_str()));
    CHECK(load(loaded, path.wstring(), &error));
    CHECK(loaded.render_resolution == L"1080p" && loaded.aa_mode == L"smaa");
    CHECK(loaded.frame_gen == L"off");
    CHECK(loaded.keyboard[CROSS].code == 'X');

    // The v1.5.2 reset replaces all old settings and stamps the complete new file.
    const auto upgrade_path = std::filesystem::temp_directory_path() / L"bakugan-player-upgrade-test.ini";
    const Config clean = defaults();
    for (const char *old_marker : {"", "keymap_version=1\n", "keymap_version=2\n"}) {
        std::filesystem::remove(upgrade_path);
        {
            std::ofstream ini(upgrade_path);
            ini << "[Player]\nVersion=1\nLanguage=es\n"
                   "[Graphics]\nOutput=1440p\nWindow=fullscreen\nFSR=fsr1\nHDTextures=0\n"
                   "[Input]\nPcControls=1\nDeadzone=0.200\nbutton_prompts=nintendo\n"
                   "[User]\nExtra=discard\n"
                   "[Gamepad]\n14=button:2\n[Gamepad.Nintendo]\n14=button:3\n"
                   "[Keyboard]\n14=key:66\n"
                << old_marker;
        }
        Config migrated;
        CHECK(load(migrated, upgrade_path.wstring(), &error));
        CHECK(migrated.keymap_version == KEYMAP_VERSION);
        CHECK(GetPrivateProfileIntW(L"Keyboard", L"keymap_version", 0, upgrade_path.c_str()) == KEYMAP_VERSION);
        CHECK(migrated.keyboard == clean.keyboard);
        CHECK(migrated.language == clean.language && migrated.render_resolution == clean.render_resolution &&
              migrated.display_mode == clean.display_mode &&
              migrated.hd_textures == clean.hd_textures);
        CHECK(!migrated.pc_controls && migrated.deadzone == clean.deadzone &&
              migrated.button_prompts == clean.button_prompts && !migrated.legacy_gamepad);
        for (const auto &profile : migrated.gamepad_profiles)
            CHECK(profile && *profile == default_gamepad_bindings());
        wchar_t value[16];
        CHECK(!GetPrivateProfileStringW(L"User", L"Extra", L"", value, 16, upgrade_path.c_str()));
        CHECK(!GetPrivateProfileStringW(L"Gamepad", L"14", L"", value, 16, upgrade_path.c_str()));
    }

    // A later launch must keep user changes, including a future compatible version number.
    for (const wchar_t *marker : {L"3", L"4"}) {
        CHECK(WritePrivateProfileStringW(L"Keyboard", L"keymap_version", marker, upgrade_path.c_str()));
        CHECK(WritePrivateProfileStringW(L"Graphics", L"RenderResolution", L"1440p", upgrade_path.c_str()));
        CHECK(WritePrivateProfileStringW(L"Keyboard", L"14", L"key:66", upgrade_path.c_str()));
        CHECK(WritePrivateProfileStringW(L"Gamepad.Nintendo", L"14", L"button:3", upgrade_path.c_str()));
        CHECK(WritePrivateProfileStringW(L"User", L"Extra", L"keep", upgrade_path.c_str()));
        Config customized;
        CHECK(load(customized, upgrade_path.wstring(), &error));
        CHECK(customized.keymap_version == wcstol(marker, nullptr, 10));
        CHECK(customized.render_resolution == L"1440p" && customized.keyboard[CROSS].code == 'B');
        CHECK(gamepad_bindings(customized, GamepadProfile::Nintendo)[CROSS].code == SDL_GAMEPAD_BUTTON_NORTH);
        CHECK(gamepad_bindings(customized, GamepadProfile::Xbox)[CROSS] == south);
        wchar_t value[16];
        CHECK(GetPrivateProfileStringW(L"User", L"Extra", L"", value, 16, upgrade_path.c_str()) &&
              std::wstring(value) == L"keep");
    }
    std::filesystem::remove(upgrade_path);

    // Aliases for aa_mode and anisotropic in player.ini
    auto alias_path = std::filesystem::temp_directory_path() / L"bakugan-gfx-alias-test.ini";
    std::filesystem::remove(alias_path);
    CHECK(WritePrivateProfileStringW(L"Player", L"Version", L"1", alias_path.c_str()));
    CHECK(WritePrivateProfileStringW(L"Keyboard", L"keymap_version", L"3", alias_path.c_str()));
    CHECK(WritePrivateProfileStringW(L"Graphics", L"aa_mode", L"off", alias_path.c_str()));
    CHECK(WritePrivateProfileStringW(L"Graphics", L"anisotropic", L"off", alias_path.c_str()));
    Config alias_cfg;
    CHECK(load(alias_cfg, alias_path.wstring(), &error));
    CHECK(alias_cfg.aa_mode == L"off" && alias_cfg.aniso == 1 && !alias_cfg.skip_intro && alias_cfg.game_path.empty());
    CHECK(WritePrivateProfileStringW(L"Player", L"SkipIntro", L"1", alias_path.c_str()));
    CHECK(WritePrivateProfileStringW(L"Game", L"Path", L"C:\\Games\\PS3_GAME\\USRDIR\\EBOOT.elf", alias_path.c_str()));
    CHECK(load(alias_cfg, alias_path.wstring(), &error));
    CHECK(alias_cfg.skip_intro && alias_cfg.game_path == L"C:\\Games\\PS3_GAME\\USRDIR\\EBOOT.elf");
    apply_environment(alias_cfg, alias_path.wstring());
    {
        wchar_t skip_env[16]{};
        CHECK(GetEnvironmentVariableW(L"PS3_SKIP_INTRO", skip_env, 16) && std::wstring(skip_env) == L"1");
    }
    std::filesystem::remove(alias_path);
    CHECK(WritePrivateProfileStringW(L"Player", L"Version", L"999", path.c_str()));
    CHECK(!load(loaded, path.wstring(), &error));
    c.language = L"auto";
    SetEnvironmentVariableW(L"PAD_AUTOPRESS", L"1");
    SetEnvironmentVariableW(L"PS3_LANG", L"de");
    SetEnvironmentVariableW(L"PS3_FRAME_GEN", L"off");
    CHECK(resolve_frame_gen(c) == L"off");
    SetEnvironmentVariableW(L"PS3_FRAME_GEN", L"invalid");
    CHECK(resolve_frame_gen(c) == L"fsr3");
    SetEnvironmentVariableW(L"PS3_FRAME_GEN", nullptr);
    CHECK(resolve_frame_gen(c) == L"fsr3");
    apply_environment(c, path.wstring());
    wchar_t env[128];
    CHECK(!GetEnvironmentVariableW(L"PAD_AUTOPRESS", env, 128));
    CHECK(!GetEnvironmentVariableW(L"PS3_LANG", env, 128));
    CHECK(GetEnvironmentVariableW(L"PS3_RENDER_RESOLUTION", env, 128) && std::wstring(env) == L"1440p");
    CHECK(GetEnvironmentVariableW(L"PS3_AA", env, 128) && std::wstring(env) == L"off");
    CHECK(GetEnvironmentVariableW(L"PS3_ANISO", env, 128) && std::wstring(env) == L"4");
    CHECK(GetEnvironmentVariableW(L"PS3_FRAME_GEN", env, 128) && std::wstring(env) == L"fsr3");
    CHECK(GetEnvironmentVariableW(L"PS3_FPS_CAP", env, 128) && std::wstring(env) == L"30");
    CHECK(bakugan::preyas_roulette_initial_idx(1u) == 0u);
    CHECK(bakugan::preyas_roulette_initial_idx(2u) == 1u);
    CHECK(bakugan::preyas_roulette_initial_idx(4u) == 2u);
    CHECK(bakugan::preyas_roulette_initial_idx(0u) == 3u);
    CHECK(bakugan::preyas_roulette_initial_idx(5u) == 4u);
    CHECK(bakugan::preyas_roulette_initial_idx(3u) == 5u);
    CHECK(bakugan::preyas_roulette_initial_idx(99u) == 0u);
    CHECK(bakugan::preyas_roulette_step(0u, -1, 0) == 2u);
    CHECK(bakugan::preyas_roulette_step(2u, 1, 0) == 0u);
    CHECK(bakugan::preyas_roulette_step(0u, 0, 1) == 3u);
    CHECK(bakugan::preyas_roulette_step(3u, 0, -1) == 0u);
    CHECK(bakugan::preyas_roulette_step(5u, 1, 1) == 0u);
    c.frame_gen = L"invalid";
    apply_environment(c, path.wstring());
    CHECK(!GetEnvironmentVariableW(L"PS3_FRAME_GEN", env, 128));
    CHECK(GetEnvironmentVariableW(L"PS3_FPS_CAP", env, 128) && std::wstring(env) == L"30");
    CHECK(bakugan::preyas_roulette_initial_idx(1u) == 0u);
    CHECK(bakugan::preyas_roulette_initial_idx(2u) == 1u);
    CHECK(bakugan::preyas_roulette_initial_idx(4u) == 2u);
    CHECK(bakugan::preyas_roulette_initial_idx(0u) == 3u);
    CHECK(bakugan::preyas_roulette_initial_idx(5u) == 4u);
    CHECK(bakugan::preyas_roulette_initial_idx(3u) == 5u);
    CHECK(bakugan::preyas_roulette_initial_idx(99u) == 0u);
    CHECK(bakugan::preyas_roulette_step(0u, -1, 0) == 2u);
    CHECK(bakugan::preyas_roulette_step(2u, 1, 0) == 0u);
    CHECK(bakugan::preyas_roulette_step(0u, 0, 1) == 3u);
    CHECK(bakugan::preyas_roulette_step(3u, 0, -1) == 0u);
    CHECK(bakugan::preyas_roulette_step(5u, 1, 1) == 0u);
    c.frame_gen = L"fsr3";
    SetEnvironmentVariableW(L"PS3_DEBUG", L"1");
    SetEnvironmentVariableW(L"PAD_REPLAY", L"test.padrec");
    SetEnvironmentVariableW(L"PS3_SAVEDATA_CHOICE", L"BLES00758-PLAYER-DATA-00");
    apply_environment(c, path.wstring());
    CHECK(GetEnvironmentVariableW(L"PAD_REPLAY", env, 128) && std::wstring(env) == L"test.padrec");
    CHECK(GetEnvironmentVariableW(L"PS3_SAVEDATA_CHOICE", env, 128));
    SetEnvironmentVariableW(L"PS3_DEBUG", nullptr);
    apply_environment(c, path.wstring());
    CHECK(!GetEnvironmentVariableW(L"PAD_REPLAY", env, 128));
    CHECK(!GetEnvironmentVariableW(L"PS3_SAVEDATA_CHOICE", env, 128));
    CHECK(GetEnvironmentVariableW(L"PS3_BUTTON_PROMPTS", env, 128) && std::wstring(env) == L"auto");

    // button_prompts config persistence, env precedence, and controller auto-detection
    {
        CHECK(normalize_button_prompts(L"AUTO") == L"auto");
        CHECK(normalize_button_prompts(L"PlayStation") == L"playstation");
        CHECK(normalize_button_prompts(L"XBOX") == L"xbox");
        CHECK(normalize_button_prompts(L"NiNtEnDo") == L"nintendo");
        CHECK(normalize_button_prompts(L"KEYBOARD_MOUSE") == L"keyboard_mouse");
        CHECK(normalize_button_prompts(L"bogus") == L"auto");
        CHECK(normalize_button_prompts(L"bogus", L"") == L"");

        auto prompt_ini = std::filesystem::temp_directory_path() / L"bakugan-button-prompts-test.ini";
        std::filesystem::remove(prompt_ini);
        for (const wchar_t *mode : {L"auto", L"playstation", L"xbox", L"nintendo", L"keyboard_mouse"}) {
            Config pc = defaults();
            pc.button_prompts = mode;
            CHECK(save(pc, prompt_ini.wstring(), &error));
            wchar_t ini_prompts[32];
            CHECK(GetPrivateProfileStringW(L"Input", L"button_prompts", L"", ini_prompts, 32, prompt_ini.c_str()) &&
                  std::wstring(ini_prompts) == mode);
            Config plc;
            CHECK(load(plc, prompt_ini.wstring(), &error) && plc.button_prompts == mode);
        }
        CHECK(WritePrivateProfileStringW(L"Input", L"button_prompts", L"XBOX", prompt_ini.c_str()));
        Config pcase;
        CHECK(load(pcase, prompt_ini.wstring(), &error) && pcase.button_prompts == L"xbox");
        CHECK(WritePrivateProfileStringW(L"Input", L"button_prompts", L"invalid_style", prompt_ini.c_str()));
        CHECK(load(pcase, prompt_ini.wstring(), &error) && pcase.button_prompts == L"auto");

        Config penv = defaults();
        penv.button_prompts = L"xbox";
        SetEnvironmentVariableW(L"PS3_BUTTON_PROMPTS", nullptr);
        CHECK(resolve_button_prompts(penv) == L"xbox");
        SetEnvironmentVariableW(L"PS3_BUTTON_PROMPTS", L"Nintendo");
        CHECK(resolve_button_prompts(penv) == L"nintendo");
        SetEnvironmentVariableW(L"PS3_BUTTON_PROMPTS", L"playstation");
        CHECK(resolve_button_prompts(penv) == L"playstation");
        SetEnvironmentVariableW(L"PS3_BUTTON_PROMPTS", L"auto");
        CHECK(resolve_button_prompts(penv) == L"auto");
        SetEnvironmentVariableW(L"PS3_BUTTON_PROMPTS", L"unknown");
        CHECK(resolve_button_prompts(penv) == L"xbox");
        SetEnvironmentVariableW(L"PS3_BUTTON_PROMPTS", nullptr);

        apply_environment(penv, prompt_ini.wstring());
        CHECK(GetEnvironmentVariableW(L"PS3_BUTTON_PROMPTS", env, 128) && std::wstring(env) == L"xbox");
        CHECK(GetEnvironmentVariableW(L"PS3_PLAYER_CONFIG", env, 128));
        penv.button_prompts = L"auto";
        apply_environment(penv, prompt_ini.wstring());
        CHECK(GetEnvironmentVariableW(L"PS3_BUTTON_PROMPTS", env, 128) && std::wstring(env) == L"auto");

        CHECK(resolve_prompt_style(L"auto", ButtonPromptStyle::Xbox) == ButtonPromptStyle::Xbox);
        CHECK(resolve_prompt_style(L"auto", ButtonPromptStyle::Nintendo) == ButtonPromptStyle::Nintendo);
        CHECK(resolve_prompt_style(L"auto", ButtonPromptStyle::PlayStation) == ButtonPromptStyle::PlayStation);
        CHECK(resolve_prompt_style(L"xbox", ButtonPromptStyle::Nintendo) == ButtonPromptStyle::Xbox);
        CHECK(resolve_prompt_style(L"nintendo", ButtonPromptStyle::Xbox) == ButtonPromptStyle::Nintendo);
        CHECK(resolve_prompt_style(L"playstation", ButtonPromptStyle::Xbox) == ButtonPromptStyle::PlayStation);
        CHECK(resolve_prompt_style(L"keyboard_mouse", ButtonPromptStyle::Xbox) == ButtonPromptStyle::KeyboardMouse);

        CHECK(std::string(prompt_style_name(ButtonPromptStyle::PlayStation)) == "playstation");
        CHECK(std::string(prompt_style_name(ButtonPromptStyle::Xbox)) == "xbox");
        CHECK(std::string(prompt_style_name(ButtonPromptStyle::Nintendo)) == "nintendo");
        CHECK(std::string(prompt_style_name(ButtonPromptStyle::KeyboardMouse)) == "keyboard_mouse");

        const auto style_for_type = [](SDL_GamepadType type) {
            return prompt_style_for_gamepad_profile(gamepad_profile_from_type(type));
        };
        CHECK(style_for_type(SDL_GAMEPAD_TYPE_XBOX360) == ButtonPromptStyle::Xbox);
        CHECK(style_for_type(SDL_GAMEPAD_TYPE_XBOXONE) == ButtonPromptStyle::Xbox);
        CHECK(style_for_type(SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_PRO) == ButtonPromptStyle::Nintendo);
        CHECK(style_for_type(SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_LEFT) == ButtonPromptStyle::Nintendo);
        CHECK(style_for_type(SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_RIGHT) == ButtonPromptStyle::Nintendo);
        CHECK(style_for_type(SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_PAIR) == ButtonPromptStyle::Nintendo);
        CHECK(style_for_type(SDL_GAMEPAD_TYPE_GAMECUBE) == ButtonPromptStyle::Nintendo);
        CHECK(style_for_type(SDL_GAMEPAD_TYPE_PS3) == ButtonPromptStyle::PlayStation);
        CHECK(style_for_type(SDL_GAMEPAD_TYPE_PS4) == ButtonPromptStyle::PlayStation);
        CHECK(style_for_type(SDL_GAMEPAD_TYPE_PS5) == ButtonPromptStyle::PlayStation);
        CHECK(style_for_type(SDL_GAMEPAD_TYPE_STANDARD) == ButtonPromptStyle::Xbox);
        CHECK(style_for_type(SDL_GAMEPAD_TYPE_UNKNOWN) == ButtonPromptStyle::Xbox);
        CHECK(gamepad_profile_from_type(SDL_GAMEPAD_TYPE_PS5) == GamepadProfile::PlayStation);
        CHECK(gamepad_profile_from_type(SDL_GAMEPAD_TYPE_XBOXONE) == GamepadProfile::Xbox);
        CHECK(gamepad_profile_from_type(SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_PRO) == GamepadProfile::Nintendo);
        CHECK(gamepad_profile_from_type(SDL_GAMEPAD_TYPE_STANDARD) == GamepadProfile::Generic);
        CHECK(gamepad_profile_from_type(SDL_GAMEPAD_TYPE_UNKNOWN) == GamepadProfile::Generic);

        std::filesystem::remove(prompt_ini);
        SetEnvironmentVariableW(L"PS3_BUTTON_PROMPTS", nullptr);
    }
    std::array<float, ACTION_COUNT> v{};
    std::array<float, 3> a{0, 9.80665f, 0}, g{};
    MotionPulse pulse;
    auto r = make_report(v, MotionMode::Auto, true, a, g, 1000, pulse);
    CHECK(r.buttons == 0 && r.lx == 128 && r.ly == 128 && r.rx == 128 && r.ry == 128);
    CHECK(r.sensors[0] == 512 && r.sensors[1] == 399 && r.sensors[2] == 512 && r.sensors[3] == 512);
    v[CROSS] = 1;
    v[L_RIGHT] = 1;
    v[L_UP] = 1;
    v[L2] = 0.5f;
    g[1] = 3.14159265358979323846f / 2;
    r = make_report(v, MotionMode::Auto, true, a, g, 1000, pulse);
    CHECK((r.buttons & (1 << 14)) && (r.buttons & (1 << 8)) && r.l2 == 128 && r.lx == 255 && r.ly == 0);
    CHECK(r.sensors[3] == 635);
    v[R_LEFT] = 1;
    v[R_DOWN] = 1;
    g[0] = std::numeric_limits<float>::quiet_NaN();
    r = make_report(v, MotionMode::Auto, true, a, g, 1000, pulse);
    CHECK(r.sensors[0] == 399 && r.sensors[1] == 739 && r.sensors[2] == 625 && r.sensors[3] == 389);
    std::array<float, ACTION_COUNT> v_sym{};
    v_sym[R_RIGHT] = 1.0f;
    v_sym[R_UP] = 1.0f;
    r = make_report(v_sym, MotionMode::RightStick, false, a, g, 1000, pulse);
    CHECK(r.sensors[0] == 625 && r.sensors[1] == 59 && r.sensors[2] == 399 && r.sensors[3] == 635);
    std::array<float, ACTION_COUNT> v_horiz{};
    v_horiz[R_RIGHT] = 1.0f;
    r = make_report(v_horiz, MotionMode::RightStick, false, a, g, 1000, pulse);
    CHECK(r.sensors[0] == 625 && r.sensors[1] == 399 && r.sensors[2] == 512 && r.sensors[3] == 635);
    std::array<float, ACTION_COUNT> v_half_pos{}, v_half_neg{};
    v_half_pos[R_RIGHT] = 0.5f;
    v_half_pos[R_UP] = 0.5f;
    v_half_neg[R_LEFT] = 0.5f;
    v_half_neg[R_DOWN] = 0.5f;
    auto r_pos = make_report(v_half_pos, MotionMode::RightStick, false, a, g, 1000, pulse);
    auto r_neg = make_report(v_half_neg, MotionMode::RightStick, false, a, g, 1000, pulse);
    CHECK(r_pos.sensors[0] == 569 && r_neg.sensors[0] == 455);
    CHECK(r_pos.sensors[2] == 455 && r_neg.sensors[2] == 569);
    CHECK(r_pos.sensors[1] == 229 && r_neg.sensors[1] == 569);
    v[MOTION_THROW] = 1;
    const auto pulse0 = make_report(v, MotionMode::RightStick, false, a, g, 1000, pulse);
    const auto pulse1 = make_report(v, MotionMode::RightStick, false, a, g, 1100, pulse);
    const auto pulse2 = make_report(v, MotionMode::RightStick, false, a, g, 1150, pulse);
    const auto pulse3 = make_report(v, MotionMode::RightStick, false, a, g, 1200, pulse);
    const auto pulse4 = make_report(v, MotionMode::RightStick, false, a, g, 1400, pulse);
    CHECK(pulse0.sensors[1] == 59 && pulse0.sensors[2] == 1023);
    CHECK(pulse1.sensors[1] == 229 && pulse1.sensors[2] == 0);
    CHECK(pulse2.sensors[1] == 314 && pulse2.sensors[2] == 0);
    CHECK(pulse3.sensors[1] == 739 && pulse3.sensors[2] == 625);
    CHECK(pulse4.sensors[1] == 739 && pulse4.sensors[2] == 625);
    v[MOTION_THROW] = 0;
    make_report(v, MotionMode::RightStick, false, a, g, 1500, pulse);
    v[MOTION_THROW] = 1;
    const auto pulse_re = make_report(v, MotionMode::RightStick, false, a, g, 1600, pulse);
    CHECK(pulse_re.sensors[1] == 59 && pulse_re.sensors[2] == 1023);
    float sx = 0.f, sy = 0.f;
    shape_stick_2d(0.10f, -0.10f, 0.15f, sx, sy);
    CHECK(sx == 0.f && sy == 0.f);
    shape_stick_2d(0.85f, 0.08f, 0.15f, sx, sy);
    CHECK(sx > 0.99f && sy > 0.08f); // radial deadzone must not snap slight tilt onto cardinal axis
    shape_stick_2d(0.60f, -0.60f, 0.15f, sx, sy);
    CHECK(sx > 0.99f && sy < -0.99f); // diagonal rim (PS4/Switch circular gate) expands to full corner
    for (int k = 0; k < 16; ++k) {
        float ang = (float)k * (2.f * 3.14159265f / 16.f);
        float rx = 0.85f * std::cos(ang), ry = 0.85f * std::sin(ang);
        shape_stick_2d(rx, ry, 0.15f, sx, sy);
        CHECK(std::max(std::abs(sx), std::abs(sy)) > 0.99f);
        CHECK(std::abs(sx * ry - sy * rx) < 1e-4f);
    }

    // The left stick keeps the same speed for axial and diagonal travel.
    constexpr float aim_deadzone = 0.10f;
    shape_aim_stick(0.08f, 0.04f, aim_deadzone, sx, sy);
    CHECK(sx == 0.f && sy == 0.f);
    shape_aim_stick(0.4f, 0.f, aim_deadzone, sx, sy);
    const float aim_speed = sx;
    CHECK(aim_speed > 0.20f && aim_speed < 0.30f && sy == 0.f);
    shape_aim_stick(0.4f / std::sqrt(2.f), 0.4f / std::sqrt(2.f), aim_deadzone, sx, sy);
    CHECK(std::abs(std::hypot(sx, sy) - aim_speed) < 1e-5f);
    shape_aim_stick(0.85f, 0.f, aim_deadzone, sx, sy);
    CHECK(sx < 0.85f);
    shape_aim_stick(1.f, 0.f, aim_deadzone, sx, sy);
    CHECK(sx == 1.f && sy == 0.f);

    // Equal travel gives equal camera speed and crosses the shooting gate
    // at the same point for cardinal and diagonal directions.
    constexpr float guest_deadzone = 0.2f;
    for (float radius : {0.5f, 0.74f, 0.78f, 1.0f}) {
        const float expected_speed = (radius - guest_deadzone) / (1.0f - guest_deadzone);
        for (int k = 0; k < 8; ++k) {
            const float angle = static_cast<float>(k) * (3.14159265f / 4.0f);
            const float dx = std::cos(angle), dy = std::sin(angle);
            const auto raw_x = static_cast<uint16_t>(std::lround(127.0f - 127.0f * radius * dx));
            const auto raw_y = static_cast<uint16_t>(std::lround(127.0f - 127.0f * radius * dy));
            CHECK(shape_radial_gamepad_stick(raw_x, raw_y, guest_deadzone, sx, sy));
            const float speed = std::hypot(sx, sy);
            CHECK(std::abs(speed - expected_speed) < 0.009f);
            CHECK((speed > 0.7f) == (expected_speed > 0.7f));
            CHECK(std::abs(sx * dy - sy * dx) < 0.012f);
            CHECK(sx * dx + sy * dy > 0.0f);
        }
    }
    CHECK(shape_radial_gamepad_stick(127, 128, guest_deadzone, sx, sy));
    CHECK(sx == 0.0f && sy == 0.0f);
    CHECK(shape_radial_gamepad_stick(0, 0, guest_deadzone, sx, sy));
    CHECK(std::abs(std::hypot(sx, sy) - 1.0f) < 1e-5f);
    CHECK(!shape_radial_gamepad_stick(256, 128, guest_deadzone, sx, sy));

    // Sixaxis radial deadzone + smooth response curve + NaN safety
    shape_sixaxis_2d(0.10f, -0.10f, 0.15f, 0.80f, sx, sy);
    CHECK(sx == 0.f && sy == 0.f);
    shape_sixaxis_2d(0.85f, 0.08f, 0.15f, 0.50f, sx, sy);
    CHECK(sx > 0.5f && sy > 0.04f && std::abs(sx * 0.08f - sy * 0.85f) < 1e-4f);
    shape_sixaxis_2d(0.25f, 0.0f, 0.0f, 0.80f, sx, sy);
    CHECK(sx > 0.05f && sx < 0.10f); // fine control near center
    shape_sixaxis_2d(-1.0f, 1.0f, 0.15f, 0.80f, sx, sy);
    CHECK(sx < -0.999f && sy > 0.999f); // preserves full corner travel
    shape_sixaxis_2d(std::numeric_limits<float>::quiet_NaN(), 0.5f, 0.15f, 0.5f, sx, sy);
    CHECK(sx == 0.f && sy == 0.f);

    // FPS-independent EMA step response, monotonic rest convergence, and zero drift
    Config smooth_cfg = defaults();
    smooth_cfg.pc_controls = true;
    CHECK(has_input_overrides(smooth_cfg));
    smooth_cfg.keyboard[CROSS] = {BindingKind::Key, '1'};
    smooth_cfg.keyboard[L1] = {BindingKind::Key, 'B'};
    apply_sixaxis_profile(smooth_cfg, SixaxisProfile::Smooth);
    CHECK(smooth_cfg.sixaxis_profile == SixaxisProfile::Smooth);
    CHECK(save(smooth_cfg, path.wstring(), &error));
    Config reloaded;
    CHECK(load(reloaded, path.wstring(), &error));
    CHECK(reloaded.sixaxis_profile == SixaxisProfile::Smooth);
    CHECK(reloaded.pc_controls);
    CHECK(std::abs(reloaded.sixaxis_curve - 0.80f) < 0.001f);
    CHECK(std::abs(reloaded.sixaxis_smoothing - 0.75f) < 0.001f);
    CHECK(reloaded.keyboard[CROSS].code == '1' && reloaded.keyboard[L1].code == 'B');
    reloaded.pc_controls = false;
    CHECK(save(reloaded, path.wstring(), &error) && load(reloaded, path.wstring(), &error));
    CHECK(!reloaded.pc_controls && reloaded.keyboard[CROSS].code == '1' && reloaded.keyboard[L1].code == 'B');

    // Fall back to Standard for missing settings while preserving explicit profile and tuning keys.
    auto legacy_path = std::filesystem::temp_directory_path() / L"bakugan-legacy-test.ini";
    std::filesystem::remove(legacy_path);
    CHECK(WritePrivateProfileStringW(L"Player", L"Version", L"1", legacy_path.c_str()));
    CHECK(WritePrivateProfileStringW(L"Keyboard", L"keymap_version", L"3", legacy_path.c_str()));
    CHECK(WritePrivateProfileStringW(L"Input", L"Deadzone", L"0.22", legacy_path.c_str()));
    Config legacy_cfg;
    CHECK(load(legacy_cfg, legacy_path.wstring(), &error));
    CHECK(legacy_cfg.sixaxis_profile == SixaxisProfile::Standard);
    CHECK(legacy_cfg.button_prompts == L"auto");
    CHECK(!legacy_cfg.pc_controls);
    CHECK(legacy_cfg.frame_gen == L"off");
    CHECK(legacy_cfg.display_mode == L"borderless");
    CHECK(std::abs(legacy_cfg.deadzone - 0.22f) < 0.001f);
    CHECK(std::abs(legacy_cfg.sixaxis_smoothing - 0.45f) < 0.001f);
    CHECK(WritePrivateProfileStringW(L"Input", L"SixaxisProfile", L"2", legacy_path.c_str()));
    CHECK(load(legacy_cfg, legacy_path.wstring(), &error));
    CHECK(legacy_cfg.sixaxis_profile == SixaxisProfile::Fast);
    CHECK(legacy_cfg.sixaxis_smoothing == 0.15f && legacy_cfg.deadzone == 0.22f);
    std::filesystem::remove(legacy_path);

    SixaxisState state_fast_hz, state_slow_hz;
    float tx_fast = 0.f, ty_fast = 0.f, tx_slow = 0.f, ty_slow = 0.f;
    std::array<float, 3> fa{0.f, 9.80665f, 0.f}, fg{0.f, 0.03f, 0.f}; // gyro inside deadzone (0.05)
    std::array<float, 3> out_a{}, out_g{};
    for (int i = 0; i < 40; ++i)
        step_sixaxis(state_fast_hz, 0.6f, 0.0f, 0.0f, true, fa, fg, smooth_cfg, 0.005f, tx_fast, ty_fast, out_a, out_g);
    for (int i = 0; i < 10; ++i)
        step_sixaxis(state_slow_hz, 0.6f, 0.0f, 0.0f, true, fa, fg, smooth_cfg, 0.020f, tx_slow, ty_slow, out_a, out_g);
    CHECK(std::isfinite(tx_fast) && std::isfinite(tx_slow));
    CHECK(std::abs(tx_fast - tx_slow) < 0.03f);
    CHECK(out_g[1] == 0.0f); // resting gyro drift inside deadzone is suppressed

    // Monotonic release to neutral (512, 399, 512, 512) without overshoot or drift
    float prev_tx = tx_fast;
    for (int i = 0; i < 60; ++i) {
        step_sixaxis(state_fast_hz, 0.0f, 0.0f, 0.0f, true, fa, fg, smooth_cfg, 0.010f, tx_fast, ty_fast, out_a, out_g);
        CHECK(tx_fast >= 0.0f && tx_fast <= prev_tx + 1e-6f);
        prev_tx = tx_fast;
    }
    auto rest_rep = make_report_with_tilt(std::array<float, ACTION_COUNT>{}, tx_fast, ty_fast,
                                          MotionMode::Auto, true, out_a, out_g, 2000, pulse);
    CHECK(rest_rep.sensors[0] == 512 && rest_rep.sensors[1] == 399 &&
          rest_rep.sensors[2] == 512 && rest_rep.sensors[3] == 512);

    // Extreme values & NaNs stay within [0, 1023] and respect MotionMode isolation
    std::array<float, ACTION_COUNT> ext_v{};
    ext_v[R_RIGHT] = 1.0f;
    std::array<float, 3> ext_a{100.f, -100.f, 100.f}, ext_g{-50.f, 50.f, 50.f};
    for (MotionMode m : {MotionMode::Auto, MotionMode::Sensors, MotionMode::RightStick}) {
        auto er = make_report_with_tilt(ext_v, 2.0f, -2.0f, m, true, ext_a, ext_g, 3000, pulse);
        for (int s = 0; s < 4; ++s)
            CHECK(er.sensors[s] <= 1023);
    }
    Config mode_cfg = defaults();
    apply_sixaxis_profile(mode_cfg, SixaxisProfile::Standard);
    mode_cfg.motion = MotionMode::Sensors;
    SixaxisState sensors_state;
    float stx = 0.f, sty = 0.f;
    for (int i = 0; i < 20; ++i)
        step_sixaxis(sensors_state, 1.0f, -1.0f, 0.0f, true,
                     std::array<float, 3>{0.f, 9.80665f, 0.f},
                     std::array<float, 3>{0.f, 0.f, 0.f}, mode_cfg, 0.020f, stx, sty, out_a, out_g);
    CHECK(stx == 0.0f && sty == 0.0f); // Sensors mode ignores right stick
    for (int i = 0; i < 20; ++i)
        step_sixaxis(sensors_state, 0.0f, 0.0f, 0.0f, true,
                     std::array<float, 3>{0.f, 9.80665f, 0.f},
                     std::array<float, 3>{0.f, -2.0f, 0.f}, mode_cfg, 0.020f, stx, sty, out_a, out_g);
    CHECK(stx > 0.90f); // physical yaw drives tilt_x (+right)
    SixaxisState roll_state;
    float rtx = 0.f, rty = 0.f;
    for (int i = 0; i < 20; ++i)
        step_sixaxis(roll_state, 0.0f, 0.0f, 0.0f, true,
                     std::array<float, 3>{0.f, 9.80665f, 0.f},
                     std::array<float, 3>{0.f, 0.f, -2.0f}, mode_cfg, 0.020f, rtx, rty, out_a, out_g);
    CHECK(rtx > 0.90f); // steering-wheel roll (g[2]) also drives tilt_x (+right)
    auto roll_rep = make_report_with_tilt(std::array<float, ACTION_COUNT>{}, rtx, rty,
                                          MotionMode::Sensors, true, out_a, out_g, 2500, pulse);
    CHECK(roll_rep.sensors[0] == 512 && roll_rep.sensors[3] > 512); // stick_s0 is not added when has_real is true

    // Gravity-referenced roll holds steady tilt angle even after gyro rate drops to 0,
    // without duplicating stick_s0 on top of base_s0
    SixaxisState hold_state;
    float htx = 0.f, hty = 0.f;
    const float tilt25 = 25.0f * (3.14159265f / 180.0f);
    std::array<float, 3> held_accel{-9.80665f * std::sin(tilt25), 9.80665f * std::cos(tilt25), 0.0f};
    for (int i = 0; i < 30; ++i)
        step_sixaxis(hold_state, 0.0f, 0.0f, 0.0f, true, held_accel,
                     std::array<float, 3>{0.f, 0.f, 0.f}, mode_cfg, 0.010f, htx, hty, out_a, out_g);
    CHECK(htx > 0.70f); // holding 25 deg right roll maintains steady steering
    auto hold_rep = make_report_with_tilt(std::array<float, ACTION_COUNT>{}, htx, hty,
                                          MotionMode::Sensors, true, out_a, out_g, 2600, pulse);
    CHECK(hold_rep.sensors[0] == 560 && hold_rep.sensors[3] == 512);

    // gyro_invert_x also inverts base_s0 (SENSOR_X) around 512
    Config inv_cfg = mode_cfg;
    inv_cfg.gyro_invert_x = true;
    SixaxisState inv_state;
    float itx = 0.f, ity = 0.f;
    for (int i = 0; i < 30; ++i)
        step_sixaxis(inv_state, 0.0f, 0.0f, 0.0f, true, held_accel,
                     std::array<float, 3>{0.f, 0.f, -1.0f}, inv_cfg, 0.010f, itx, ity, out_a, out_g);
    auto inv_rep = make_report_with_tilt(std::array<float, ACTION_COUNT>{}, itx, ity,
                                         MotionMode::Sensors, true, out_a, out_g, 2700, pulse);
    CHECK(itx < -0.70f && inv_rep.sensors[0] == 464 && inv_rep.sensors[3] < 512);

    // Sub-deadzone raw_gyro on roll/pitch must not integrate into complementary filter
    SixaxisState dz_cf_state;
    float dztx = 0.f, dzty = 0.f;
    for (int i = 0; i < 50; ++i)
        step_sixaxis(dz_cf_state, 0.0f, 0.0f, 0.0f, true,
                     std::array<float, 3>{0.f, 9.80665f, 0.f},
                     std::array<float, 3>{0.04f, 0.0f, -0.04f}, mode_cfg, 0.020f, dztx, dzty, out_a, out_g);
    CHECK(dztx == 0.0f && dzty == 0.0f && dz_cf_state.roll_angle == 0.0f && dz_cf_state.pitch_angle == 0.0f);

    // Ergonomic tilted hand posture calibrates neutral pitch, then further forward tilt drives up (-y)
    SixaxisState pose_state;
    float ptx = 0.f, pty = 0.f;
    const float rest20 = 20.0f * (3.14159265f / 180.0f);
    std::array<float, 3> rest_accel{0.0f, 9.80665f * std::cos(rest20), 9.80665f * std::sin(rest20)};
    for (int i = 0; i < 40; ++i)
        step_sixaxis(pose_state, 0.0f, 0.0f, 0.0f, true, rest_accel,
                     std::array<float, 3>{0.f, 0.f, 0.f}, mode_cfg, 0.025f, ptx, pty, out_a, out_g);
    CHECK(std::abs(pty) < 0.05f);
    const float fwd35 = 35.0f * (3.14159265f / 180.0f);
    std::array<float, 3> fwd_accel{0.0f, 9.80665f * std::cos(fwd35), 9.80665f * std::sin(fwd35)};
    for (int i = 0; i < 40; ++i)
        step_sixaxis(pose_state, 0.0f, 0.0f, 0.0f, true, fwd_accel,
                     std::array<float, 3>{-0.5f, 0.f, 0.f}, mode_cfg, 0.010f, ptx, pty, out_a, out_g);
    CHECK(pty < -0.45f);

    mode_cfg.motion = MotionMode::RightStick;
    SixaxisState stick_only_state;
    for (int i = 0; i < 20; ++i)
        step_sixaxis(stick_only_state, 0.0f, 0.0f, 0.0f, true,
                     std::array<float, 3>{0.f, 9.80665f, 0.f},
                     std::array<float, 3>{0.f, -2.0f, 0.f}, mode_cfg, 0.020f, stx, sty, out_a, out_g);
    CHECK(stx == 0.0f && sty == 0.0f); // RightStick mode ignores physical gyro

    // Test the complete report used by the SDL bridge with both sources active.
    Config hybrid = defaults();
    const std::array<float, 3> turn_right{0.f, -2.f, 0.f};
    const auto steady_report = [&](const Config &cfg, const std::array<float, ACTION_COUNT> &input) {
        SixaxisState state;
        MotionPulse held;
        Report report;
        for (unsigned i = 0; i < 80; ++i)
            report = make_gamepad_report(input, cfg, true, held_accel, turn_right,
                                         0.004f, 3000 + i * 4, state, held);
        return report;
    };
    std::array<float, ACTION_COUNT> hybrid_stick{};
    const auto gyro_alone = steady_report(hybrid, hybrid_stick);
    CHECK(gyro_alone.rx > 200 && gyro_alone.sensors[0] > 512 && gyro_alone.sensors[3] > 512);

    // Stick R inside deadzone must hand over cleanly to the gyroscope alone.
    float dz_rx = 0.0f, dz_ry = 0.0f;
    shape_stick_2d(0.05f, -0.05f, hybrid.deadzone, dz_rx, dz_ry);
    std::array<float, ACTION_COUNT> deadzone_stick{};
    deadzone_stick[R_RIGHT] = std::max(0.0f, dz_rx);
    deadzone_stick[R_UP] = std::max(0.0f, -dz_ry);
    const auto gyro_deadzone = steady_report(hybrid, deadzone_stick);
    CHECK(gyro_deadzone.rx == gyro_alone.rx && gyro_deadzone.ry == gyro_alone.ry &&
          gyro_deadzone.sensors == gyro_alone.sensors);

    hybrid_stick[R_UP] = 0.65f;
    const auto combined = steady_report(hybrid, hybrid_stick);
    CHECK(combined.rx > 200 && combined.ry < 70);
    CHECK(combined.sensors[0] == gyro_alone.sensors[0] && combined.sensors[3] == gyro_alone.sensors[3]);
    CHECK(combined.sensors[1] < gyro_alone.sensors[1] && combined.sensors[2] < gyro_alone.sensors[2]);

    hybrid_stick[R_LEFT] = 1.0f;
    const auto opposite = steady_report(hybrid, hybrid_stick);
    CHECK(opposite.rx == 0 && opposite.ry < 70);
    CHECK(opposite.sensors[0] < 512 && opposite.sensors[0] > 350);
    CHECK(opposite.sensors[1] < gyro_alone.sensors[1] && opposite.sensors[2] < gyro_alone.sensors[2]);

    std::array<float, ACTION_COUNT> tight_stick{};
    tight_stick[R_RIGHT] = 1.0f;
    const auto tight = steady_report(hybrid, tight_stick);
    const int expected_tight_s0 =
        static_cast<int>(std::clamp(std::lround(gyro_alone.sensors[0] + 113.0f * hybrid.gyro_sensitivity), 0l, 1023l));
    CHECK(tight.sensors[0] > gyro_alone.sensors[0] && tight.sensors[0] <= 1023);
    CHECK(std::abs((int)tight.sensors[0] - expected_tight_s0) <= 1);
    CHECK(tight.sensors[1] == gyro_alone.sensors[1] && tight.sensors[2] == gyro_alone.sensors[2]);

    hybrid.motion = MotionMode::Sensors;
    const auto only_sensors = steady_report(hybrid, hybrid_stick);
    CHECK(only_sensors.rx == gyro_alone.rx && only_sensors.ry == gyro_alone.ry &&
          only_sensors.sensors == gyro_alone.sensors);

    hybrid.motion = MotionMode::RightStick;
    const auto only_stick = steady_report(hybrid, hybrid_stick);
    const int expected_stick_left =
        static_cast<int>(512l - std::lround(113.0f * hybrid.gyro_sensitivity));
    CHECK(only_stick.rx == 0 && only_stick.ry < 70 &&
          std::abs((int)only_stick.sensors[0] - expected_stick_left) <= 1 &&
          only_stick.sensors[1] < 399 && only_stick.sensors[2] < 512 && only_stick.sensors[3] < 512);
    const auto only_stick_horiz = steady_report(hybrid, tight_stick);
    CHECK(only_stick_horiz.sensors[1] == 399 && only_stick_horiz.sensors[2] == 512);

    // Sixaxis profiles scale Stick R travel proportionally over the calibrated +-113 range.
    std::array<float, ACTION_COUNT> full_ru{};
    full_ru[R_RIGHT] = 1.0f;
    full_ru[R_UP] = 1.0f;
    const auto profile_report = [&](SixaxisProfile prof) {
        Config pcfg = defaults();
        apply_sixaxis_profile(pcfg, prof);
        pcfg.motion = MotionMode::RightStick;
        SixaxisState pst;
        MotionPulse pp;
        Report rep;
        for (unsigned i = 0; i < 120; ++i)
            rep = make_gamepad_report(full_ru, pcfg, false, fa, std::array<float, 3>{},
                                      0.010f, 5000 + i * 10, pst, pp);
        return rep;
    };
    const auto prof_smooth = profile_report(SixaxisProfile::Smooth);
    const auto prof_standard = profile_report(SixaxisProfile::Standard);
    const auto prof_fast = profile_report(SixaxisProfile::Fast);
    CHECK(prof_smooth.sensors[0] == 608 && prof_smooth.sensors[2] == 416);
    CHECK(prof_standard.sensors[0] == 625 && prof_standard.sensors[2] == 399);
    CHECK(prof_fast.sensors[0] == 670 && prof_fast.sensors[2] == 354);
    CHECK(prof_smooth.sensors[0] < prof_standard.sensors[0] && prof_standard.sensors[0] < prof_fast.sensors[0]);

    {
        const Config shake_config = defaults();
        std::array<float, ACTION_COUNT> actions{};
        SixaxisState state;
        MotionPulse button;
        actions[R3] = actions[MOTION_THROW] = 1.0f; // Same physical button in the stock map.
        const std::array<uint16_t, 4> neutral{512, 399, 512, 512};
        auto rep = make_gamepad_report(actions, shake_config, false, fa, {}, 0.004f, 0, state, button);
        CHECK(rep.sensors != neutral && button.active);
        for (uint64_t ms = 4; ms < 320; ms += 4) {
            rep = make_gamepad_report(actions, shake_config, false, fa, {}, 0.004f, ms, state, button, true);
            CHECK(rep.buttons & (1u << R3));
            CHECK(rep.sensors == neutral && !button.active);
        }
        rep = make_gamepad_report(actions, shake_config, false, fa, {}, 0.004f, 320, state, button);
        CHECK(rep.sensors == neutral && !button.active); // Held R3 cannot retrigger on exit.
        actions = {};
        make_gamepad_report(actions, shake_config, false, fa, {}, 0.004f, 324, state, button);
        actions[MOTION_THROW] = 1.0f;
        make_gamepad_report(actions, shake_config, false, fa, {}, 0.004f, 328, state, button);
        CHECK(button.active); // The separate throwing action is still available in ordinary play.
    }

    // An ordinary progressive sweep reaches the same +/-113 calibrated endpoints
    // outside the minigame, including the first samples after the scoring read ends.
    {
        const Config cfg = defaults();
        SixaxisState normal_state, shake_state;
        MotionPulse normal_button, shake_button;
        for (int i = 0; i <= 240; ++i) {
            std::array<float, ACTION_COUNT> actions{};
            const float travel = std::min(i / 120.0f, 1.0f);
            actions[R_RIGHT] = travel;
            actions[R_UP] = travel;
            const auto normal = make_gamepad_report(actions, cfg, false, fa, {},
                0.004f, i * 4, normal_state, normal_button);
            const auto switched = make_gamepad_report(actions, cfg, false, fa, {},
                0.004f, i * 4, shake_state, shake_button, i < 80);
            if (i >= 80)
                CHECK(normal.sensors == switched.sensors && normal.rx == switched.rx && normal.ry == switched.ry);
            if (i == 240)
                CHECK(switched.sensors[0] == 625 && switched.sensors[2] == 399);
        }
    }

    // Check all three deltas at guest cadence for circular, horizontal and
    // vertical gestures. The source reports are sampled at host cadence.
    {
        const auto verify_guest_reversals = [](const std::vector<Report> &reports) {
            for (size_t phase = 0; phase < 33; ++phase) {
                std::array<float, 3> previous{};
                int reversals = 0;
                for (size_t ms = phase; (ms + 3) / 4 < reports.size(); ms += 33) {
                    const auto &sensors = reports[(ms + 3) / 4].sensors;
                    std::array<float, 3> current{};
                    for (size_t axis = 0; axis < current.size(); ++axis) {
                        current[axis] = std::clamp((int(sensors[axis]) - 512) /
                            SIXAXIS_ONE_G_COUNTS, -1.0f, 1.0f);
                    }
                    const float length = std::hypot(current[0], current[1], current[2]);
                    if (length == 0.0f)
                        continue;
                    const float dot = (current[0] * previous[0] + current[1] * previous[1] +
                                       current[2] * previous[2]) / length;
                    if (dot < 0.5f && std::abs(current[0] - previous[0]) > 1.0f &&
                        std::abs(current[1] - previous[1]) > 1.2f &&
                        std::abs(current[2] - previous[2]) > 1.5f)
                        ++reversals;
                    for (size_t axis = 0; axis < current.size(); ++axis)
                        previous[axis] = current[axis] / length;
                }
                CHECK(reversals >= 6);
            }
        };

        const Config cfg = defaults();
        Config stick_only = cfg;
        stick_only.motion = MotionMode::RightStick;
        const HostMotion connected_pad{true, {3.0f, 8.0f, -4.0f}, {0.0f, 0.7f, 0.0f}};
        const HostMotion quiet_pad{true, {0.0f, 9.80665f, 0.0f}, {0.0f, 0.02f, 0.0f}};
        for (int pattern = 0; pattern < 3; ++pattern) {
            SixaxisState stick_state, stick_only_state, hybrid_state, mouse_state, mirrored_mouse_state;
            MotionPulse stick_button, stick_only_button, hybrid_button, mouse_button, mirrored_mouse_button;
            std::vector<Report> stick_reports, hybrid_reports, mouse_reports;
            for (uint64_t ms = 0; ms <= 650; ms += 4) {
                const float angle = 0.023f * ms;
                const float x = pattern == 1 ? 0.0f : 0.85f * std::cos(angle);
                const float y = pattern == 0 ? 0.0f : 0.85f * std::sin(angle);
                std::array<float, ACTION_COUNT> actions{};
                actions[R_RIGHT] = std::max(x, 0.0f);
                actions[R_LEFT] = std::max(-x, 0.0f);
                actions[R_DOWN] = std::max(y, 0.0f);
                actions[R_UP] = std::max(-y, 0.0f);
                stick_reports.push_back(make_gamepad_report(actions, cfg, false, fa, {},
                    0.004f, ms, stick_state, stick_button, true));
                const auto forced_stick = make_gamepad_report(actions, stick_only, true,
                    connected_pad.accel, connected_pad.gyro, 0.004f, ms, stick_only_state, stick_only_button, true);
                CHECK(forced_stick.sensors == stick_reports.back().sensors);
                hybrid_reports.push_back(make_gamepad_report(actions, cfg, true,
                    quiet_pad.accel, quiet_pad.gyro, 0.004f, ms, hybrid_state, hybrid_button, true));
                const int dx = static_cast<int>(std::lround(6 * x));
                const int dy = static_cast<int>(std::lround(6 * y));
                mouse_reports.push_back(make_keyboard_mouse_report({}, 0, 0, cfg,
                    0.004f, ms, mouse_state, mouse_button, true, {}, true, dx, dy));
                const auto mirrored_mouse = make_keyboard_mouse_report({}, 0, 0, cfg,
                    0.004f, ms, mirrored_mouse_state, mirrored_mouse_button, true, connected_pad, true, dx, dy);
                CHECK(mirrored_mouse.sensors == mouse_reports.back().sensors);
            }
            verify_guest_reversals(stick_reports);
            verify_guest_reversals(hybrid_reports);
            verify_guest_reversals(mouse_reports);
        }

        const auto mouse_peak = [&](int dx, bool shake_battle) {
            SixaxisState state;
            MotionPulse button;
            return make_keyboard_mouse_report({}, 0, 0, cfg, 0.004f, 20,
                state, button, true, {}, shake_battle, dx, 0);
        };
        const auto slow = mouse_peak(1, true), fast = mouse_peak(8, true);
        for (size_t axis = 0; axis < 3; ++axis)
            CHECK(fast.sensors[axis] > slow.sensors[axis]);
        CHECK(mouse_peak(8, false).sensors == mouse_peak(0, false).sensors);

        // A mouse only has X and Y, so the driven axis follows the pointer while
        // Z stays synthesized and the per-axis deltas the guest compares stay
        // above its 1.0/1.2/1.5 G thresholds.
        const auto mouse_shake = [&](int dx, int dy) {
            SixaxisState state;
            MotionPulse button;
            return make_keyboard_mouse_report({}, 0, 0, cfg, 0.004f, 20,
                state, button, true, {}, true, dx, dy);
        };
        const auto horizontal = mouse_shake(20, 0);
        const auto vertical = mouse_shake(0, 20);
        CHECK(horizontal.sensors[0] > 512 + 250);
        CHECK(vertical.sensors[1] > 399 + 250);
        CHECK(horizontal.sensors[1] > 399 + 100); /* cross axis keeps moving */
        CHECK(vertical.sensors[0] > 512 + 100);
        CHECK(horizontal.sensors[2] != 512); /* Z is never left flat */
        CHECK(vertical.sensors[2] != 512);
        {
            // The vertical pulse stays centered on the -1G rest so both
            // polarities reach the guest across a held shake.
            SixaxisState state;
            MotionPulse button;
            uint16_t lo = 1023, hi = 0;
            for (uint64_t ms = 20; ms < 200; ms += 4) {
                const auto rep = make_keyboard_mouse_report({}, 0, 0, cfg, 0.004f, ms,
                    state, button, true, {}, true, 0, 12);
                lo = std::min(lo, rep.sensors[1]);
                hi = std::max(hi, rep.sensors[1]);
            }
            CHECK(lo < 399 && hi > 399);
        }

        const auto stick_peak = [&](float travel) {
            SixaxisState state;
            MotionPulse button;
            make_gamepad_report({}, cfg, false, fa, {}, 0.004f, 0, state, button, true);
            std::array<float, ACTION_COUNT> actions{};
            actions[R_RIGHT] = travel;
            return make_gamepad_report(actions, cfg, false, fa, {}, 0.004f, 4, state, button, true);
        };
        const auto slow_stick = stick_peak(0.015f), fast_stick = stick_peak(0.10f);
        for (size_t axis = 0; axis < 3; ++axis)
            CHECK(fast_stick.sensors[axis] > slow_stick.sensors[axis]);

        // Pads without a gyro (or in Right stick only mode) shake with the raw
        // right stick: the deadzoned mapping would erase a small wiggle, and the
        // raw sample must only affect the minigame, never the reported stick.
        {
            Config pad_cfg = cfg;
            pad_cfg.motion = MotionMode::RightStick;
            const std::array<uint16_t, 4> neutral{512, 399, 512, 512};
            SixaxisState raw_state, mapped_state;
            MotionPulse raw_button, mapped_button;
            make_gamepad_report({}, pad_cfg, false, fa, {}, 0.004f, 0, raw_state, raw_button, true, 0.05f, 0.0f);
            make_gamepad_report({}, pad_cfg, false, fa, {}, 0.004f, 0, mapped_state, mapped_button, true);
            const auto raw_rep = make_gamepad_report({}, pad_cfg, false, fa, {}, 0.004f, 4,
                raw_state, raw_button, true, -0.05f, 0.0f);
            const auto mapped_rep = make_gamepad_report({}, pad_cfg, false, fa, {}, 0.004f, 4,
                mapped_state, mapped_button, true);
            CHECK(mapped_rep.sensors == neutral); /* inside the deadzone */
            CHECK(raw_rep.sensors[0] != 512);     /* driven X */
            CHECK(raw_rep.sensors[2] != 512);     /* synthesized Z */
            CHECK(raw_rep.rx == 128 && raw_rep.ry == 128);
            const auto idle_rep = make_gamepad_report({}, pad_cfg, false, fa, {}, 0.004f, 8,
                raw_state, raw_button, false, -0.05f, 0.0f);
            CHECK(idle_rep.sensors == neutral);   /* minigame only */

            SixaxisState vy_state;
            MotionPulse vy_button;
            make_gamepad_report({}, pad_cfg, false, fa, {}, 0.004f, 0, vy_state, vy_button, true, 0.0f, 0.05f);
            const auto vy_rep = make_gamepad_report({}, pad_cfg, false, fa, {}, 0.004f, 4,
                vy_state, vy_button, true, 0.0f, -0.05f);
            CHECK(vy_rep.sensors[1] > 700);       /* vertical drives Y */
        }
    }

    // Physical motion interrupts a synthetic shake immediately and holds
    // priority between peaks. Quiet sensors let the stick take over again.
    for (const bool gyro_present : {false, true}) {
        const Config hybrid = defaults();
        Config sensors_only = hybrid;
        sensors_only.motion = MotionMode::Sensors;
        SixaxisState physical_state, hybrid_state, sensors_only_state;
        MotionPulse physical_button, hybrid_button, sensors_only_button;
        for (uint64_t ms = 0; ms <= 400; ms += 4) {
            const bool physical_peak = ms == 80 || ms == 152;
            const std::array<float, 3> accel{physical_peak && !gyro_present ? 12.0f : 0.0f, 9.80665f, 0.0f};
            const std::array<float, 3> gyro{0.0f, physical_peak && gyro_present ? 1.0f : 0.0f, 0.0f};
            std::array<float, ACTION_COUNT> buttons{};
            buttons[R3] = buttons[MOTION_THROW] = 1.0f;
            buttons[ms % 40 < 20 ? R_RIGHT : R_LEFT] = 1.0f;
            const auto physical = make_gamepad_report({}, hybrid, true, accel, gyro,
                0.004f, ms, physical_state, physical_button, true);
            const auto hybrid_report = make_gamepad_report(buttons, hybrid, true, accel, gyro,
                0.004f, ms, hybrid_state, hybrid_button, true);
            const auto sensor_report = make_gamepad_report(buttons, sensors_only, true, accel, gyro,
                0.004f, ms, sensors_only_state, sensors_only_button, true);
            CHECK(sensor_report.sensors == physical.sensors);
            if (ms >= 80 && ms < 302)
                CHECK(hybrid_report.sensors == physical.sensors);
            if (ms == 76 || ms == 400)
                CHECK(hybrid_report.sensors[2] != physical.sensors[2]);
        }
    }

    // Vibration scaling (0%, 50%, 100%, small motor balance, and out-of-range clamping)
    uint16_t r_lo = 0, r_hi = 0;
    scale_rumble_motors(65535, 65535, 0, r_lo, r_hi);
    CHECK(r_lo == 0 && r_hi == 0);
    scale_rumble_motors(65535, 65535, 50, r_lo, r_hi);
    CHECK(r_lo == 32768 && r_hi == 22937 && r_hi < r_lo);
    scale_rumble_motors(65535, 65535, 100, r_lo, r_hi);
    CHECK(r_lo == 65535 && r_hi == 45875 && r_hi < r_lo);
    scale_rumble_motors(128 * 257, 0, 50, r_lo, r_hi);
    CHECK(r_lo == 16448 && r_hi == 0);
    scale_rumble_motors(65535, 65535, -20, r_lo, r_hi);
    CHECK(r_lo == 0 && r_hi == 0);
    scale_rumble_motors(65535, 65535, 200, r_lo, r_hi);
    CHECK(r_lo == 65535 && r_hi == 45875);

    // Rumble requested on the keyboard/mouse port (no host motor) reaches the pads.
    uint16_t src_lo = 0, src_hi = 0;
    resolve_rumble_source(0, 0, 65535, 65535, src_lo, src_hi);
    CHECK(src_lo == 65535 && src_hi == 65535);
    resolve_rumble_source(1234, 0, 65535, 65535, src_lo, src_hi);
    CHECK(src_lo == 1234 && src_hi == 0);
    resolve_rumble_source(0, 0, 0, 0, src_lo, src_hi);
    CHECK(src_lo == 0 && src_hi == 0);

    // Sixaxis mirroring: a physical pad's tilt reaches the keyboard/mouse pad report.
    {
        Config mirror_cfg = defaults();
        mirror_cfg.motion = MotionMode::Auto;
        SixaxisState mirror_state;
        MotionPulse mirror_pulse;
        HostMotion mirror_motion;
        mirror_motion.valid = true;
        mirror_motion.accel = {9.4f, 0.0f, 0.0f};
        Report mirrored{};
        for (int i = 0; i < 60; ++i)
            mirrored = make_keyboard_mouse_report({}, 0.0f, 0.0f, mirror_cfg, 0.008f,
                                                  20000 + static_cast<uint64_t>(i) * 8,
                                                  mirror_state, mirror_pulse, true, mirror_motion);
        CHECK(mirrored.sensors[0] < 450);
        CHECK(mirrored.rx != 128);
        const Report neutral_mirror = make_keyboard_mouse_report(
            {}, 0.0f, 0.0f, mirror_cfg, 0.008f, 30000, mirror_state, mirror_pulse, false, mirror_motion);
        CHECK(neutral_mirror.rx == 128 || neutral_mirror.rx == 127);
    }

    // Mouse leaky virtual stick: captures 1px sweeps, responds symmetrically in X/Y on the calibrated
    // +-113 range without jump-spike workarounds, counter-steers crisply, and returns smoothly to 0
    float mvx = 0.f, mvy = 0.f;
    step_mouse_virtual_stick(mvx, mvy, 0, 0, 0.5f, 0.008f);
    CHECK(mvx == 0.0f && mvy == 0.0f);
    step_mouse_virtual_stick(mvx, mvy, 1, 0, 0.5f, 0.008f);
    CHECK(mvx > 0.0f && mvx < 0.02f && mvy == 0.0f);
    float dummy_x = 0.f, mvy_fwd = 0.f, mvy_back = 0.f;
    step_mouse_virtual_stick(dummy_x, mvy_fwd, 0, -6, 0.5f, 0.004f);
    step_mouse_virtual_stick(dummy_x, mvy_back, 0, 6, 0.5f, 0.004f);
    CHECK(mvy_fwd < 0.0f && std::abs(mvy_fwd + mvy_back) < 1e-6f);
    mvy_fwd = 0.f;
    mvy_back = 0.f;
    step_mouse_virtual_stick(dummy_x, mvy_fwd, 0, -200, 0.5f, 0.008f);
    step_mouse_virtual_stick(dummy_x, mvy_back, 0, 200, 0.5f, 0.008f);
    CHECK(mvy_fwd == -1.0f && mvy_back == 1.0f);
    mvx = 0.f;
    mvy = 0.f;
    for (int i = 0; i < 15; ++i)
        step_mouse_virtual_stick(mvx, mvy, 12, 0, 0.5f, 0.008f);
    CHECK(mvx > 0.90f && mvx <= 1.0f);
    float peak_x = mvx;
    step_mouse_virtual_stick(mvx, mvy, -12, 0, 0.5f, 0.008f); // counter-steer cuts turn faster
    CHECK(mvx < peak_x - 0.20f);
    float cmvy = -1.0f;
    step_mouse_virtual_stick(dummy_x, cmvy, 0, 12, 0.5f, 0.008f); // counter-steer from forward boost to brake
    CHECK(cmvy > -1.0f + 0.20f);
    for (int i = 0; i < 160; ++i)
        step_mouse_virtual_stick(mvx, mvy, 0, 0, 0.5f, 0.010f);
    CHECK(mvx == 0.0f && mvy == 0.0f);

    // Exact PS3 Sixaxis axis decoder (func_002E3930 / func_002E3374: deadzone 0.035, clamp 3.0G)
    const auto decode_ps3_axis = [](uint16_t s) {
        const float raw = static_cast<float>(static_cast<int>(s) - 512) / 113.0f;
        const float mag = std::min(std::abs(raw), 3.0f);
        if (mag <= 0.035f)
            return 0.0f;
        return std::copysign((mag - 0.035f) / 0.965f, raw);
    };

    // Mouse Bakugan throw (CShootControlBakuganTask::func_000E4804): a 1-frame casual forward flick (-80 px)
    // crosses Y < -1.0 and delta_Y < -1.0 across Smooth, Standard, and Fast profiles
    for (SixaxisProfile prof : {SixaxisProfile::Smooth, SixaxisProfile::Standard, SixaxisProfile::Fast}) {
        Config tcfg = defaults();
        apply_sixaxis_profile(tcfg, prof);
        SixaxisState tst;
        MotionPulse tp;
        float vx = 0.f, vy = 0.f;
        const float prev_y = decode_ps3_axis(399);
        Report throw_rep;
        for (int i = 0; i < 8; ++i) {
            step_mouse_virtual_stick(vx, vy, 0, -10, tcfg.mouse_sensitivity, 0.004f);
            throw_rep = make_keyboard_mouse_report(std::array<float, ACTION_COUNT>{}, vx, vy, tcfg, 0.004f,
                                                   6000 + static_cast<uint64_t>(i) * 4, tst, tp);
        }
        const float curr_y = decode_ps3_axis(throw_rep.sensors[1]);
        CHECK(curr_y < -1.0f && (curr_y - prev_y) < -1.0f);
    }

    // End-to-end mouse Bakugan steering & throw: calibrated +-113 accel/brake on sensors[2],
    // sensors[1] throw/shake range (59..739) without jump spikes on release/reversal, and horizontal isolation
    const auto run_mouse_sweep = [&](SixaxisProfile prof, MotionMode mode, int dx, int dy, int first_dx, int first_dy) {
        Config mcfg = defaults();
        apply_sixaxis_profile(mcfg, prof);
        mcfg.motion = mode;
        SixaxisState mst;
        MotionPulse mp;
        float vx = 0.f, vy = 0.f;
        Report rep;
        for (int i = 0; i < 80; ++i) {
            step_mouse_virtual_stick(vx, vy, i == 0 ? first_dx : dx, i == 0 ? first_dy : dy,
                                     mcfg.mouse_sensitivity, 0.008f);
            rep = make_keyboard_mouse_report(std::array<float, ACTION_COUNT>{}, vx, vy, mcfg, 0.008f,
                                             7000 + static_cast<uint64_t>(i) * 8, mst, mp);
        }
        return rep;
    };
    const auto m_fwd_smooth = run_mouse_sweep(SixaxisProfile::Smooth, MotionMode::Auto, 0, -20, 0, -200);
    const auto m_fwd_standard = run_mouse_sweep(SixaxisProfile::Standard, MotionMode::Auto, 0, -20, 0, -200);
    const auto m_fwd_fast = run_mouse_sweep(SixaxisProfile::Fast, MotionMode::Auto, 0, -20, 0, -200);
    CHECK(m_fwd_smooth.sensors[2] == 416 && m_fwd_standard.sensors[2] == 399 && m_fwd_fast.sensors[2] == 354);
    CHECK(m_fwd_smooth.sensors[1] == 59 && m_fwd_standard.sensors[1] == 59 && m_fwd_fast.sensors[1] == 59);
    CHECK(m_fwd_fast.ry == 0 && m_fwd_standard.ry == 0 && m_fwd_smooth.ry == 0);

    const auto m_brk_smooth = run_mouse_sweep(SixaxisProfile::Smooth, MotionMode::Auto, 0, 20, 0, 200);
    const auto m_brk_standard = run_mouse_sweep(SixaxisProfile::Standard, MotionMode::Auto, 0, 20, 0, 200);
    const auto m_brk_fast = run_mouse_sweep(SixaxisProfile::Fast, MotionMode::Auto, 0, 20, 0, 200);
    CHECK(m_brk_smooth.sensors[2] == 608 && m_brk_standard.sensors[2] == 625 && m_brk_fast.sensors[2] == 670);
    CHECK(m_brk_smooth.sensors[1] == 739 && m_brk_standard.sensors[1] == 739 && m_brk_fast.sensors[1] == 739);
    CHECK(m_brk_fast.ry == 255 && m_brk_standard.ry == 255 && m_brk_smooth.ry == 255);
    CHECK((512 - m_fwd_fast.sensors[2]) == (m_brk_fast.sensors[2] - 512));

    const auto m_horiz = run_mouse_sweep(SixaxisProfile::Fast, MotionMode::Auto, 20, 0, 20, 0);
    CHECK(m_horiz.sensors[0] == 670 && m_horiz.sensors[1] == 399 &&
          m_horiz.sensors[2] == 512 && m_horiz.sensors[3] == 684);

    // Rolling jump safety (func_000C6F90): bounded upward slew keeps delta_Y <= +1.0G/frame (< +1.10G)
    // across sudden forward->idle release, forward->brake mouse reversal, and Stick R forward->brake snap
    {
        Config scfg = defaults();
        auto check_mouse_recovery = [&](int rev_first_dy, int rev_dy, uint16_t expected_end_s1) {
            SixaxisState mst;
            MotionPulse mp;
            float vx = 0.f, vy = 0.f;
            Report rep;
            for (int i = 0; i < 80; ++i) {
                step_mouse_virtual_stick(vx, vy, 0, -20, scfg.mouse_sensitivity, 0.008f);
                rep = make_keyboard_mouse_report(std::array<float, ACTION_COUNT>{}, vx, vy, scfg, 0.008f,
                                                 11000 + static_cast<uint64_t>(i) * 8, mst, mp);
            }
            CHECK(rep.sensors[1] == 59);
            float prev_y = decode_ps3_axis(rep.sensors[1]);
            uint64_t t_ms = 12000;
            for (int f = 0; f < 40; ++f) {
                for (int sub = 0; sub < 4; ++sub) {
                    const int dy = (f == 0 && sub == 0) ? rev_first_dy : rev_dy;
                    step_mouse_virtual_stick(vx, vy, 0, dy, scfg.mouse_sensitivity, 0.00825f);
                    t_ms += 8;
                    rep = make_keyboard_mouse_report(std::array<float, ACTION_COUNT>{}, vx, vy, scfg, 0.00825f,
                                                     t_ms, mst, mp);
                }
                const float curr_y = decode_ps3_axis(rep.sensors[1]);
                CHECK((curr_y - prev_y) <= 1.0f);
                prev_y = curr_y;
            }
            CHECK(rep.sensors[1] == expected_end_s1);
        };
        check_mouse_recovery(0, 0, 399);
        check_mouse_recovery(200, 20, 739);

        Config rcfg = defaults();
        rcfg.motion = MotionMode::RightStick;
        SixaxisState pst;
        MotionPulse pp;
        std::array<float, ACTION_COUNT> stick_fwd{};
        stick_fwd[R_UP] = 1.0f;
        Report srep;
        for (int i = 0; i < 40; ++i)
            srep = make_gamepad_report(stick_fwd, rcfg, false, fa, std::array<float, 3>{},
                                       0.008f, 13000 + static_cast<uint64_t>(i) * 8, pst, pp);
        CHECK(srep.sensors[1] == 59);
        std::array<float, ACTION_COUNT> stick_brk{};
        stick_brk[R_DOWN] = 1.0f;
        float prev_sy = decode_ps3_axis(srep.sensors[1]);
        uint64_t ts_ms = 14000;
        for (int f = 0; f < 20; ++f) {
            for (int sub = 0; sub < 4; ++sub) {
                ts_ms += 8;
                srep = make_gamepad_report(stick_brk, rcfg, false, fa, std::array<float, 3>{},
                                           0.00825f, ts_ms, pst, pp);
            }
            const float curr_sy = decode_ps3_axis(srep.sensors[1]);
            CHECK((curr_sy - prev_sy) <= 1.0f);
            prev_sy = curr_sy;
        }
        CHECK(srep.sensors[1] == 739);
    }

    // Diagonal turn + boost under MotionMode::Sensors still steers cleanly and decays to rest
    {
        Config mcfg = defaults();
        mcfg.motion = MotionMode::Sensors;
        SixaxisState mst;
        MotionPulse mp;
        float vx = 0.f, vy = 0.f;
        Report diag_rep;
        for (int i = 0; i < 80; ++i) {
            step_mouse_virtual_stick(vx, vy, 20, -20, mcfg.mouse_sensitivity, 0.008f);
            diag_rep = make_keyboard_mouse_report(std::array<float, ACTION_COUNT>{}, vx, vy, mcfg, 0.008f,
                                                  8000 + static_cast<uint64_t>(i) * 8, mst, mp);
            for (int s = 0; s < 4; ++s)
                CHECK(diag_rep.sensors[s] <= 1023);
        }
        CHECK(diag_rep.rx == 255 && diag_rep.ry == 0);
        CHECK(diag_rep.sensors[0] == 625 && diag_rep.sensors[1] == 59 &&
              diag_rep.sensors[2] == 399 && diag_rep.sensors[3] == 635);

        for (int i = 0; i < 160; ++i) {
            step_mouse_virtual_stick(vx, vy, 0, 0, mcfg.mouse_sensitivity, 0.010f);
            diag_rep = make_keyboard_mouse_report(std::array<float, ACTION_COUNT>{}, vx, vy, mcfg, 0.010f,
                                                  9000 + static_cast<uint64_t>(i) * 10, mst, mp);
        }
        CHECK(vx == 0.0f && vy == 0.0f);
        CHECK(diag_rep.rx == 128 && diag_rep.ry == 128);
        CHECK(diag_rep.sensors[0] == 512 && diag_rep.sensors[1] == 399 &&
              diag_rep.sensors[2] == 512 && diag_rep.sensors[3] == 512);

        // Counter-acting a held keyboard direction returns rx and sensors[0] to neutral
        std::array<float, ACTION_COUNT> kb_right{};
        kb_right[R_RIGHT] = 1.0f;
        SixaxisState kst;
        MotionPulse kp;
        Report oppose_rep;
        for (int i = 0; i < 80; ++i)
            oppose_rep = make_keyboard_mouse_report(kb_right, -1.0f, 0.0f, mcfg, 0.008f,
                                                    10000 + static_cast<uint64_t>(i) * 8, kst, kp);
        CHECK(oppose_rep.rx == 128 && oppose_rep.sensors[0] == 512);
    }
    Gamepads devices;
    std::string input_error;
    CHECK(devices.init(input_error));
    for (const auto &d : devices.devices())
        std::printf("DEVICE %s gyro=%d accel=%d\n", d.name.c_str(), d.gyro, d.accel);
    auto device = devices.selected(defaults());
    if (device) {
        std::array<float, 3> accel{}, gyro{};
        bool motion = devices.motion(device, accel, gyro);
        for (int i = 0; i < 50; ++i) {
            SDL_UpdateGamepads();
            Sleep(10);
            motion = devices.motion(device, accel, gyro);
        }
        std::printf("SENSORS read=%d accel=(%.3f,%.3f,%.3f) gyro=(%.3f,%.3f,%.3f)\n", motion, accel[0],
                    accel[1], accel[2], gyro[0], gyro[1], gyro[2]);
    }
    devices.close(true);
    std::filesystem::remove(path);

    // fps_cap_step: VSync active subtracts ~1.5 ms wake margin without accelerating next; VSync off uses exact interval
    {
        constexpr double interval = 1.0 / 30.0;
        double next_on = 0.0;
        const double wait_on = bakugan::fps_cap_step(10.0, interval, true, &next_on);
        CHECK(std::abs(wait_on - (interval - 0.0015)) < 1e-9);
        CHECK(std::abs(next_on - (10.0 + interval)) < 1e-9);

        double next_off = 0.0;
        const double wait_off = bakugan::fps_cap_step(10.0, interval, false, &next_off);
        CHECK(std::abs(wait_off - interval) < 1e-9);
        CHECK(std::abs(next_off - (10.0 + interval)) < 1e-9);

        // Simulate 5 frames on a 144 Hz vblank grid with 0.8 ms post-wait work before Present(1, 0):
        // margin allows 5,5,5,5,4 = 24 vblanks over 5 frames (exact 30.00 FPS vs 28.80 FPS without margin).
        constexpr double vblank = 1.0 / 144.0;
        double now = 100.0;
        double next = 0.0;
        int total_vblanks = 0;
        for (int f = 0; f < 5; ++f) {
            const double w = bakugan::fps_cap_step(now, interval, true, &next);
            const double present_arrival = now + w + 0.0008;
            const int vb = static_cast<int>(std::ceil((present_arrival - 100.0) / vblank - 1e-9));
            total_vblanks += (vb - total_vblanks);
            now = 100.0 + total_vblanks * vblank;
        }
        CHECK(total_vblanks == 24);

        // Long stall resets burst debt
        double next_stall = 10.0;
        CHECK(bakugan::fps_cap_step(10.5, interval, true, &next_stall) == 0.0);
        CHECK(std::abs(next_stall - 10.5) < 1e-9);

        // FSR 3.1 transitions keep phase when base_cap stays 30, and re-anchor only when base_cap changes
        double next_trans = 11.98;
        CHECK(!bakugan::fps_cap_reanchor_on_transition(30, 30, 12.0, &next_trans));
        CHECK(std::abs(next_trans - 11.98) < 1e-9);
        CHECK(bakugan::fps_cap_reanchor_on_transition(60, 30, 12.0, &next_trans));
        CHECK(std::abs(next_trans - 12.0) < 1e-9);
        const double w_after = bakugan::fps_cap_step(12.0, interval, false, &next_trans);
        CHECK(std::abs(w_after - interval) < 1e-9);
        CHECK(std::abs(next_trans - (12.0 + interval)) < 1e-9);
        CHECK(bakugan::fps_cap_reanchor_on_transition(0, 30, 15.0, &next_trans));
        CHECK(std::abs(next_trans - 15.0) < 1e-9);
    }

    // SavedataGdiCache: lazy reuse, bounded capacity, and clean teardown before GdiplusShutdown
    {
        for (int cycle = 0; cycle < 2; ++cycle) {
            Gdiplus::GdiplusStartupInput gdi_in;
            ULONG_PTR gdi_token = 0;
            CHECK(Gdiplus::GdiplusStartup(&gdi_token, &gdi_in, nullptr) == Gdiplus::Ok);
            bakugan::SavedataGdiCache cache;
            auto* fam1 = cache.get_family();
            auto* fam2 = cache.get_family();
            CHECK(fam1 != nullptr && fam1 == fam2);

            auto* f_near = cache.get_format(Gdiplus::StringAlignmentNear, false);
            auto* f_center = cache.get_format(Gdiplus::StringAlignmentCenter, false);
            auto* f_near_wrap = cache.get_format(Gdiplus::StringAlignmentNear, true);
            auto* f_center_wrap = cache.get_format(Gdiplus::StringAlignmentCenter, true);
            CHECK(f_near != nullptr && f_center != nullptr && f_near_wrap != nullptr && f_center_wrap != nullptr);
            CHECK(f_near != f_center && f_near != f_near_wrap && f_center != f_center_wrap);
            CHECK(cache.get_format(Gdiplus::StringAlignmentCenter, true) == f_center_wrap);

            auto* font1 = cache.get_font(22.0f, true);
            auto* font2 = cache.get_font(22.0f, true);
            auto* font3 = cache.get_font(22.0f, false);
            CHECK(font1 != nullptr && font1 == font2 && font1 != font3);

            auto* br1 = cache.get_brush(Gdiplus::Color(255, 214, 178, 74));
            auto* br2 = cache.get_brush(Gdiplus::Color(255, 214, 178, 74));
            auto* br3 = cache.get_brush(Gdiplus::Color(230, 122, 20, 26));
            CHECK(br1 != nullptr && br1 == br2 && br1 != br3);

            for (int i = 0; i < 40; ++i) {
                cache.get_font(12.0f + static_cast<float>(i), (i & 1) != 0);
                cache.get_brush(Gdiplus::Color(255, static_cast<BYTE>(i), 10, 20));
            }
            CHECK(cache.fonts.size() == bakugan::SavedataGdiCache::kMaxFonts);
            CHECK(cache.brushes.size() == bakugan::SavedataGdiCache::kMaxBrushes);

            cache.clear();
            CHECK(cache.family == nullptr);
            CHECK(cache.fonts.empty() && cache.brushes.empty());
            for (auto* fmt : cache.formats) CHECK(fmt == nullptr);
            Gdiplus::GdiplusShutdown(gdi_token);
        }
    }

    /* --- PC control scheme -------------------------------------------------
     * Unified explicit bindings stay consistent across all game phases while
     * relative/absolute mouse modes and shake-throw gating follow the phase. */
    {
        PcRawInput raw;
        PcSchemeOutput out;

        raw.lmb = true;
        apply_pc_scheme(GameInputContext::Menu, raw, out);
        CHECK(out.values[CROSS] > 0.25f && out.values[R2] == 0.0f && out.use_pointer && !out.look_with_mouse);

        out = {};
        apply_pc_scheme(GameInputContext::ShootingBattle, raw, out);
        CHECK(out.values[CROSS] > 0.25f && out.use_pointer && !out.look_with_mouse);

        out = {};
        raw = {};
        raw.rmb = true;
        apply_pc_scheme(GameInputContext::Aiming, raw, out);
        CHECK(out.values[CIRCLE] > 0.25f && out.values[L2] == 0.0f);
        CHECK(out.look_with_mouse && !out.use_pointer);

        out = {};
        raw = {};
        raw.esc = true;
        apply_pc_scheme(GameInputContext::Menu, raw, out);
        CHECK(out.values[CIRCLE] > 0.25f);

        out = {};
        raw = {};
        raw.space = true;
        apply_pc_scheme(GameInputContext::ShootingBattle, raw, out);
        CHECK(out.values[R2] > 0.25f && out.use_pointer);

        out = {};
        raw = {};
        raw.space = true;
        apply_pc_scheme(GameInputContext::BattleCardPrompt, raw, out);
        CHECK(out.values[R2] > 0.25f && out.use_pointer && !out.look_with_mouse);
        out = {};
        apply_pc_scheme(GameInputContext::PowerAndThrow, raw, out);
        CHECK(out.values[R2] > 0.25f && out.look_with_mouse);
        out = {};
        raw.shake_throw = true;
        apply_pc_scheme(GameInputContext::Menu, raw, out);
        CHECK(out.values[MOTION_THROW] > 0.25f && out.values[R2] > 0.25f);

        out = {};
        raw = {};
        raw.wheel = 1;
        apply_pc_scheme(GameInputContext::Aiming, raw, out);
        CHECK(out.values[L3] > 0.25f && out.values[R2] == 0.0f &&
              out.values[R1] == 0.0f && out.values[L1] == 0.0f);
        out = {};
        raw.wheel = -1;
        apply_pc_scheme(GameInputContext::Menu, raw, out);
        CHECK(out.values[L3] > 0.25f);
        out = {};
        raw.wheel = 2;
        apply_pc_scheme(GameInputContext::Rolling, raw, out);
        CHECK(out.values[L3] > 0.25f && out.look_with_mouse);

        out = {};
        raw = {};
        raw.up = true;
        raw.down = true;
        raw.left = true;
        raw.right = true;
        raw.enter = true;
        raw.backspace = true;
        raw.q = true;
        raw.e = true;
        raw.key1 = true;
        raw.key2 = true;
        raw.key3 = true;
        apply_pc_scheme(GameInputContext::ArenaCardSelect, raw, out);
        CHECK(out.values[UP] > 0.25f && out.values[DOWN] > 0.25f &&
              out.values[LEFT] > 0.25f && out.values[RIGHT] > 0.25f);
        CHECK(out.values[START] > 0.25f && out.values[SELECT] > 0.25f);
        CHECK(out.values[SQUARE] > 0.25f && out.values[TRIANGLE] > 0.25f);
        CHECK(out.values[R1] > 0.25f && out.values[L1] > 0.25f && out.values[L2] > 0.25f);
        CHECK(out.use_pointer && !out.look_with_mouse);

        out = {};
        raw = {};
        raw.key1 = true;
        apply_pc_scheme(GameInputContext::ArenaCardSelect, raw, out);
        CHECK(out.values[L1] == 1.0f && out.values[R1] == 0.0f);
        out = {};
        raw = {};
        raw.key2 = true;
        apply_pc_scheme(GameInputContext::ArenaCardSelect, raw, out);
        CHECK(out.values[R1] == 1.0f && out.values[L1] == 0.0f);
        const Config default_keys = defaults();
        CHECK(default_keys.keyboard[L1].code == '1' && default_keys.keyboard[R1].code == '2');
        CHECK(default_keys.keyboard[L2].code != '1' && default_keys.keyboard[R2].code != '2');

        /* Shake Battle takes mouse motion through the XYZ synthesizer. */
        out = {};
        raw = {};
        raw.shake_throw = true;
        apply_pc_scheme(GameInputContext::Menu, raw, out);
        CHECK(out.values[MOTION_THROW] == 0.0f);
        out = {};
        apply_pc_scheme(GameInputContext::PowerAndThrow, raw, out);
        CHECK(out.values[MOTION_THROW] > 0.25f);
        out = {};
        raw.space = true;
        apply_pc_scheme(GameInputContext::PowerBattle, raw, out);
        CHECK(out.values[MOTION_THROW] == 0.0f && out.values[R2] > 0.25f);
        out = {};
        raw.space = true;
        apply_pc_scheme(GameInputContext::Menu, raw, out);
        CHECK(out.values[MOTION_THROW] > 0.25f && out.values[R2] > 0.25f);

        /* SyncBattle & Rolling drive look_with_mouse (Relative). */
        out = {};
        raw = {};
        apply_pc_scheme(GameInputContext::SyncBattle, raw, out);
        CHECK(out.look_with_mouse && !out.use_pointer);

        /* No scheme values at all for the neutral state. */
        out = {};
        raw = {};
        apply_pc_scheme(GameInputContext::Menu, raw, out);
        for (int a = 0; a < ACTION_COUNT; ++a) CHECK(out.values[a] == 0.0f);

        CHECK(pc_button_bit("cross") == 0x0004 && pc_button_bit("r2") == 0x0080);
        CHECK(pc_button_bit("nope") == 0 && pc_button_bit("") == 0);
        CHECK(action_from_pc_button(pc_button_bit("cross")) == CROSS);
        CHECK(action_from_pc_button(pc_button_bit("l1")) == L1);
        CHECK(action_from_pc_button(pc_button_bit("start")) == START);
        CHECK(action_from_pc_button(0x4000u) == -1);
    }

    /* --- D-pad / pointer switching, wheel L3 pulse, Bakugan slots, mouse shake & L-stick gain --- */
    {
        PointerNavSwitch nav;
        CHECK(nav.active());
        CHECK(!nav.step(true, 0, 0) && !nav.active());
        CHECK(!nav.step(false, 1, 1) && !nav.active()); /* < 4 px jitter ignored */
        CHECK(!nav.step(true, 10, 10) && !nav.active()); /* held D-pad keeps priority */
        CHECK(nav.step(false, 2, 2) && nav.active()); /* >= 4 px restores pointer */
        CHECK(!nav.step(true, 0, 0) && !nav.active());
        nav.reset();
        CHECK(nav.active());

        WheelPulse wp;
        CHECK(wp.ready(50) && wp.step(0, 50) == 0);
        CHECK(wp.step(120, 100) == 1);
        CHECK(!wp.ready(100));
        CHECK(wp.step(0, 140) == 1);
        CHECK(wp.step(0, 179) == 1);
        CHECK(wp.step(0, 180) == 0);
        CHECK(!wp.ready(200) && wp.step(120, 200) == 0); /* enforced off-gap */
        CHECK(!wp.ready(229));
        CHECK(wp.ready(230));
        CHECK(wp.step(-120, 230) == -1);
        CHECK(wp.step(0, 310) == 0);
        wp.reset();
        CHECK(wp.ready(0) && wp.step(0, 0) == 0);

        CHECK(pick_bakugan_slot(640.0f, 360.0f, 1) == 0);
        CHECK(pick_bakugan_slot(200.0f, 360.0f, 1) == -1);
        CHECK(pick_bakugan_slot(640.0f, 650.0f, 1) == -1);
        CHECK(pick_bakugan_slot(640.0f, 80.0f, 1) == -1);
        CHECK(pick_bakugan_slot(400.0f, 360.0f, 2) == 0);
        CHECK(pick_bakugan_slot(880.0f, 360.0f, 2) == 1);
        CHECK(pick_bakugan_slot(150.0f, 360.0f, 2) == -1);
        CHECK(pick_bakugan_slot(300.0f, 360.0f, 3) == 0);
        CHECK(pick_bakugan_slot(640.0f, 360.0f, 3) == 1);
        CHECK(pick_bakugan_slot(980.0f, 360.0f, 3) == 2);
        CHECK(pick_bakugan_slot(50.0f, 360.0f, 3) == -1);
        CHECK(pick_bakugan_slot(1230.0f, 360.0f, 3) == -1);
        CHECK(pick_bakugan_slot(640.0f, 620.0f, 3) == -1);
        CHECK(pick_bakugan_slot(640.0f, 360.0f, 0) == -1);

        MouseShakeDetector shake;
        uint64_t t = 1000;
        bool aimed_triggered = false;
        for (int i = 0; i < 20; ++i) {
            t += 4;
            if (shake.step(3, 0, 0.004f, t))
                aimed_triggered = true;
        }
        CHECK(!aimed_triggered); /* steady aiming must not trigger throw */

        /* Horizontal shake (+25 px then -25 px) triggers once and enforces 220 ms cooldown. */
        shake.reset();
        CHECK(!shake.step(25, 0, 0.016f, 2000));
        CHECK(shake.step(-25, 0, 0.016f, 2030));
        CHECK(!shake.step(30, 0, 0.016f, 2080));
        CHECK(!shake.step(-30, 0, 0.016f, 2100)); /* inside cooldown */

        /* Sustained shake re-arms after cooldown. */
        CHECK(!shake.step(25, 0, 0.016f, 2260));
        CHECK(shake.step(-25, 0, 0.016f, 2290));

        /* Vertical shake and sharp flick both trigger, producing sensors[1] == 59 (-4.0G). */
        shake.reset();
        CHECK(!shake.step(0, 22, 0.016f, 3000));
        CHECK(shake.step(0, -22, 0.016f, 3030));

        shake.reset();
        CHECK(shake.step(90, 0, 0.012f, 4000));

        Config cfg = defaults();
        std::array<float, ACTION_COUNT> values{};
        values[R2] = 1.0f;
        values[MOTION_THROW] = 1.0f;
        SixaxisState six;
        MotionPulse pulse;
        const Report throw_rep = make_keyboard_mouse_report(values, 0.0f, 0.0f, cfg, 0.016f, 4000, six, pulse, true);
        CHECK(throw_rep.r2 == 255 && throw_rep.sensors[1] == 59);

        /* Higher L-stick gain produces larger deflection for the same mouse delta. */
        float slow_x = 0.0f, slow_y = 0.0f;
        float fast_x = 0.0f, fast_y = 0.0f;
        step_mouse_virtual_stick(slow_x, slow_y, 20, 0, 0.5f * 1.1f, 0.016f);
        step_mouse_virtual_stick(fast_x, fast_y, 20, 0, 0.5f * 2.2f, 0.016f);
        CHECK(fast_x > slow_x * 1.5f);
    }

    /* --- phase routing ---------------------------------------------------- */
    {
        reset_context();
        CHECK(current_context(100) == GameInputContext::Menu);
        publish_context(GameInputContext::Aiming, 100);
        CHECK(current_context(100) == GameInputContext::Aiming);
        CHECK(current_context(110) == GameInputContext::Aiming);
        CHECK(current_context(113) == GameInputContext::Menu); /* stale -> menu */
        publish_context(GameInputContext::ShootingBattle, 200);
        CHECK(pointer_mode_for(GameInputContext::ShootingBattle) == PointerMode::Absolute);
        CHECK(pointer_mode_for(GameInputContext::BakuganTray) == PointerMode::Absolute);
        CHECK(pointer_mode_for(GameInputContext::Aiming) == PointerMode::Relative);
        CHECK(pointer_mode_for(GameInputContext::PowerAndThrow) == PointerMode::Relative);
        CHECK(pointer_mode_for(GameInputContext::ArenaCardSelect) == PointerMode::Absolute);
        /* Unsigned wrap of the flip counter must not look stale. */
        publish_context(GameInputContext::Rolling, 0xFFFFFFFEu);
        CHECK(current_context(0x00000001u) == GameInputContext::Rolling);
        reset_context();
        CHECK(current_context(5) == GameInputContext::Menu);
    }

    /* --- window client -> 1280x720 pointer -------------------------------- */
    {
        float px = 0.0f, py = 0.0f;
        bool inside = false;
        /* Perfect 16:9: client (0,0,1280,720). */
        content_to_pointer(0, 0, 0, 0, 1280, 720, &px, &py, &inside);
        CHECK(px == 0.0f && py == 0.0f && inside);
        content_to_pointer(1279, 719, 0, 0, 1280, 720, &px, &py, &inside);
        CHECK(px > 1278.0f && py > 718.0f && inside);

        /* 1920x1080 window, 16:9 content filling it. */
        content_to_pointer(960, 540, 0, 0, 1920, 1080, &px, &py, &inside);
        CHECK(std::abs(px - 640.0f) < 0.01f && std::abs(py - 360.0f) < 0.01f && inside);

        /* Ultrawide 2560x1080: 16:9 content is 1920x1080 letterboxed at x=320. */
        content_to_pointer(1280, 540, 320, 0, 1920, 1080, &px, &py, &inside);
        CHECK(std::abs(px - 640.0f) < 0.01f && std::abs(py - 360.0f) < 0.01f && inside);
        content_to_pointer(10, 540, 320, 0, 1920, 1080, &px, &py, &inside);
        CHECK(!inside && px == 0.0f); /* bar area clamps to the edge */

        /* 4:3 window 1024x768: content is 1024x576 centered at y=96. */
        content_to_pointer(512, 384, 0, 96, 1024, 576, &px, &py, &inside);
        CHECK(std::abs(px - 640.0f) < 0.01f && std::abs(py - 360.0f) < 0.01f && inside);

        /* Degenerate rect (window minimizing) never divides by zero. */
        content_to_pointer(5, 5, 0, 0, 0, 0, &px, &py, &inside);
        CHECK(!inside && px == 0.0f && py == 0.0f);
    }

    /* --- absolute <-> relative transitions -------------------------------- */
    {
        PointerTracker t;
        int dx = 0, dy = 0;
        t.set_mode(true);
        t.sample(800, 600, false, dx, dy);
        CHECK(dx == 0 && dy == 0); /* first sample primes the tracker */
        t.sample(812, 590, false, dx, dy);
        CHECK(dx == 12 && dy == -10);

        t.set_mode(false); /* switch to mouse look */
        t.sample(300, 200, false, dx, dy);
        CHECK(dx == 0 && dy == 0); /* no jump from the absolute position */
        t.sample(305, 202, false, dx, dy);
        CHECK(dx == 5 && dy == 2);

        t.sample(900, 900, true, dx, dy); /* focus loss / window move */
        CHECK(dx == 0 && dy == 0);
        t.sample(901, 899, false, dx, dy);
        CHECK(dx == 1 && dy == -1);

        t.reset();
        t.sample(400, 300, false, dx, dy);
        CHECK(dx == 0 && dy == 0);
    }

    /* --- pointer publishing round trip ------------------------------------ */
    {
        float x = -1.0f, y = -1.0f;
        bool absolute = false;
        publish_pointer(640.0f, 360.0f, true, true);
        CHECK(pointer_snapshot(&x, &y, &absolute));
        CHECK(std::abs(x - 640.0f) < 0.01f && std::abs(y - 360.0f) < 0.01f && absolute);
        publish_pointer(0.0f, 0.0f, false, false);
        CHECK(!pointer_snapshot(&x, &y, &absolute) && !absolute);
    }

    /* --- cursor draw expires at the first flip without J1 ----------------- */
    {
        reset_context();
        CHECK(!pointer_drawn(0));
        publish_pointer_draw(11);
        CHECK(!pointer_drawn(10));
        CHECK(pointer_drawn(11));
        publish_pointer_draw(12);
        CHECK(pointer_drawn(11) && pointer_drawn(12));
        CHECK(!pointer_drawn(13));
        publish_pointer_draw(~0u);
        publish_pointer_draw(0);
        CHECK(pointer_drawn(~0u) && pointer_drawn(0));
        reset_context();
        CHECK(!pointer_drawn(0) && !pointer_drawn(~0u));
    }

    /* --- OS cursor visibility policy across content, native video, and overrides --- */
    {
        CHECK(!should_show_os_cursor(true, true, false, nullptr));   /* J1 replaces OS arrow */
        CHECK(should_show_os_cursor(true, false, false, nullptr));   /* OS arrow returns when no J1 */
        CHECK(!should_show_os_cursor(true, false, true, nullptr));   /* native video hides OS arrow even without J1 */
        CHECK(!should_show_os_cursor(true, true, true, nullptr));    /* native video hides OS arrow */
        CHECK(should_show_os_cursor(false, true, false, nullptr));   /* outside content / overlay / gamepad / PcControls=0 */
        CHECK(should_show_os_cursor(false, false, true, nullptr));   /* outside content / overlay / gamepad / PcControls=0 stays visible during video */
        CHECK(should_show_os_cursor(false, true, false, "0"));       /* override does not hide outside mouse controls */
        CHECK(!should_show_os_cursor(true, false, false, "0"));      /* BAKUGAN_PC_OS_CURSOR=0 hides */
        CHECK(should_show_os_cursor(true, true, false, "1"));        /* BAKUGAN_PC_OS_CURSOR=1 keeps visible */
        CHECK(should_show_os_cursor(true, false, true, "1"));        /* BAKUGAN_PC_OS_CURSOR=1 overrides even during video */
    }

    /* --- keyboard report regression with the scheme off ------------------- */
    {
        Config plain = defaults();
        CHECK(!plain.pc_controls && !has_input_overrides(plain));
        std::array<float, ACTION_COUNT> values{};
        values[CROSS] = 1.0f;
        SixaxisState six;
        MotionPulse pulse;
        const Report r = make_keyboard_mouse_report(values, 0.0f, 0.0f, plain, 0.016f, 0, six, pulse, true);
        CHECK((r.buttons & (1u << CROSS)) != 0); /* Report bits follow the Action enum */
        CHECK(r.lx >= 120 && r.lx <= 136); /* neutral stick */
        const Report idle = make_keyboard_mouse_report({}, 0.0f, 0.0f, plain, 0.016f, 0, six, pulse, true);
        CHECK(idle.buttons == 0);
    }

    /* --- 0..4 gamepad port assignment & hot-plug/unplug transitions ------- */
    {
        auto check_auto = [&](int pads, int expected_kb, int expected_count) {
            const PortAssignment a = assign_player_ports(InputMode::Auto, pads, true);
            CHECK(a.gamepad_count == std::min(pads, kMaxPlayerPorts));
            CHECK(a.keyboard_port == expected_kb);
            CHECK(a.count == expected_count);
            for (int p = 0; p < kMaxPlayerPorts; ++p)
                CHECK(a.gamepad_index[p] == (p < a.gamepad_count ? p : -1));
        };
        check_auto(0, 0, 1);
        check_auto(1, 1, 2);
        check_auto(2, 2, 3);
        check_auto(3, 3, 4);
        check_auto(4, -1, 4);
        check_auto(5, -1, 4);

        const PortAssignment unplugged = assign_player_ports(InputMode::Auto, 0, false);
        CHECK(unplugged.gamepad_count == 0 && unplugged.keyboard_port == -1 && unplugged.count == 0);
        for (int pads = 1; pads <= kMaxPlayerPorts; ++pads) {
            const PortAssignment a = assign_player_ports(InputMode::Auto, pads, false);
            CHECK(a.gamepad_count == pads && a.keyboard_port == -1 && a.count == pads);
        }

        const PortAssignment kb_only = assign_player_ports(InputMode::KeyboardMouse, 2, true);
        CHECK(kb_only.gamepad_count == 0 && kb_only.keyboard_port == 0 && kb_only.count == 1);
        const PortAssignment kb_disabled = assign_player_ports(InputMode::KeyboardMouse, 2, false);
        CHECK(kb_disabled.gamepad_count == 2 && kb_disabled.keyboard_port == -1 && kb_disabled.count == 2);

        const PortAssignment gp_only0 = assign_player_ports(InputMode::Gamepad, 0, false);
        CHECK(gp_only0.gamepad_count == 0 && gp_only0.keyboard_port == -1 && gp_only0.count == 0);

        const PortAssignment gp_only2 = assign_player_ports(InputMode::Gamepad, 2, false);
        CHECK(gp_only2.gamepad_count == 2 && gp_only2.keyboard_port == -1 && gp_only2.count == 2);

        const PortAssignment scripted = assign_player_ports(InputMode::Auto, 2, false, true);
        CHECK(scripted.gamepad_count == 0 && scripted.keyboard_port == 0 && scripted.count == 1);

        // Hot-plug / hot-unplug sequence 0 -> 1 -> 2 -> 3 -> 4 -> 3 -> 1 -> 0
        const int seq[] = {0, 1, 2, 3, 4, 3, 1, 0};
        for (int n : seq) {
            const PortAssignment a = assign_player_ports(InputMode::Auto, n, true);
            const int expected_kb = n < 4 ? n : -1;
            CHECK(a.keyboard_port == expected_kb);
            CHECK(should_show_os_cursor(expected_kb >= 0, true, false, nullptr) == (expected_kb < 0));
            const PortAssignment disabled = assign_player_ports(InputMode::Auto, n, false);
            CHECK(disabled.keyboard_port == -1);
        }
    }

    // RECOMPLAUNCHER_DATA override: portable config path and UTF-8 INI without UTF-16LE BOM
    {
        auto rl_dir = std::filesystem::temp_directory_path() / L"bakugan-rl-data-test";
        std::filesystem::remove_all(rl_dir);
        std::wstring rl_with_slash = rl_dir.wstring() + L"\\";
        SetEnvironmentVariableW(L"RECOMPLAUNCHER_DATA", rl_with_slash.c_str());
        const std::wstring resolved = config_path();
        CHECK(resolved == (rl_dir / L"player.ini").wstring());
        Config rl_cfg = defaults();
        rl_cfg.render_resolution = L"1440p";
        std::wstring rl_err;
        CHECK(save(rl_cfg, resolved, &rl_err));
        std::ifstream f(std::filesystem::path(resolved), std::ios::binary);
        CHECK(f.is_open());
        if (f.is_open()) {
            char head[2] = {0, 0};
            f.read(head, 2);
            CHECK(f.gcount() == 2 && !(static_cast<unsigned char>(head[0]) == 0xff &&
                                       static_cast<unsigned char>(head[1]) == 0xfe));
            f.close();
        }
        Config rl_loaded;
        CHECK(load(rl_loaded, resolved, &rl_err) && rl_loaded.render_resolution == L"1440p");
        SetEnvironmentVariableW(L"RECOMPLAUNCHER_DATA", nullptr);
        std::filesystem::remove_all(rl_dir);
    }

    {
        ButtonPromptTurn turn;
        PortPromptStyles styles;
        using Style = ButtonPromptStyle;
        CHECK(turn.detected_style(0, styles, false) == Style::PlayStation);

        styles[0] = Style::KeyboardMouse;
        CHECK(turn.detected_style(0, styles, false) == Style::KeyboardMouse);
        styles = {Style::Nintendo, Style::KeyboardMouse};
        CHECK(turn.detected_style(1, styles, false) == Style::Nintendo);
        styles = {Style::KeyboardMouse};
        CHECK(turn.detected_style(2, styles, false) == Style::KeyboardMouse);

        styles = {Style::Nintendo, Style::PlayStation, Style::KeyboardMouse};
        turn.update_battle_port(0, 10);
        CHECK(turn.detected_style(10, styles, false) == Style::Nintendo);
        turn.update_battle_port(1, 20);
        CHECK(turn.detected_style(20, styles, false) == Style::PlayStation);
        turn.update_battle_port(2, 30);
        CHECK(turn.detected_style(30, styles, false) == Style::KeyboardMouse);
        CHECK(turn.detected_style(30, styles, true) == Style::Nintendo);

        turn.update_pause(31);
        turn.update_battle_port(2, 31);
        CHECK(turn.detected_style(31, styles, false) == Style::Nintendo);
        CHECK(turn.detected_style(33, styles, false) == Style::KeyboardMouse);
        CHECK(turn.detected_style(44, styles, false) == Style::Nintendo);
        turn.update_battle_port(-1, 45);
        CHECK(turn.detected_style(45, styles, false) == Style::Nintendo);

        turn.update_battle_port(2, 46);
        styles[2].reset();
        CHECK(turn.detected_style(46, styles, false) == Style::Nintendo);
        CHECK(resolve_prompt_style(L"xbox", turn.detected_style(46, styles, false)) == Style::Xbox);

        styles = {Style::PlayStation, Style::Nintendo, Style::KeyboardMouse};
        CHECK(!turn.duel_styles(50, styles, false));
        turn.update_duel_ports(1, 2, 50);
        const auto forward = turn.duel_styles(50, styles, false);
        CHECK(forward && (*forward)[0] == Style::Nintendo && (*forward)[1] == Style::KeyboardMouse);
        CHECK(!turn.duel_styles(50, styles, true));
        CHECK(!turn.duel_styles(53, styles, false));
        turn.update_duel_ports(2, 1, 54);
        const auto reversed = turn.duel_styles(54, styles, false);
        CHECK(reversed && (*reversed)[0] == Style::KeyboardMouse && (*reversed)[1] == Style::Nintendo);
        turn.update_pause(54);
        CHECK(!turn.duel_styles(54, styles, false));
        turn.update_duel_ports(2, -1, 56);
        const auto single_human = turn.duel_styles(56, styles, false);
        CHECK(single_human && (*single_human)[0] == Style::KeyboardMouse &&
              (*single_human)[1] == Style::KeyboardMouse);

        RoomSeats room;
        const unsigned j2 = 1u << 1;
        auto seats = room.assign({}, true, j2);
        CHECK(seats.keyboard_port == 0 && seats.count == 2);
        seats = room.assign(std::array<uint32_t, 1>{42}, true, j2);
        CHECK(seats.keyboard_port == 0 && seats.gamepad_index[1] == -1 && seats.gamepad_index[2] == 0);
        seats = room.assign(std::array<uint32_t, 2>{7, 42}, true, j2);
        CHECK(seats.keyboard_port == 0 && seats.gamepad_index[2] == 1 && seats.gamepad_index[3] == 0);
        seats = room.assign(std::array<uint32_t, 1>{7}, true, j2);
        CHECK(seats.gamepad_index[2] == -1 && seats.gamepad_index[3] == 0);
        const auto online_styles = resolve_port_prompt_styles({Style::PlayStation}, std::nullopt,
                                                               {Style::Xbox, Style::Nintendo, Style::Xbox});
        CHECK(online_styles[0] == Style::PlayStation);
        turn.update_battle_port(2, 57);
        CHECK(turn.detected_style(57, online_styles, false) == Style::Xbox);
        turn.update_duel_ports(1, 2, 58);
        const auto online_duel = turn.duel_styles(58, online_styles, false);
        CHECK(online_duel && (*online_duel)[0] == Style::Nintendo && (*online_duel)[1] == Style::Xbox);

        const PortPromptStyles detected{Style::Xbox, Style::Nintendo, Style::PlayStation, Style::Nintendo};
        CHECK(resolve_port_prompt_styles(detected, std::nullopt) == detected);
        for (const auto manual : {Style::Xbox, Style::PlayStation, Style::Nintendo}) {
            const auto resolved = resolve_port_prompt_styles(detected, manual);
            CHECK(resolved[0] == manual && resolved[1] == Style::Nintendo &&
                  resolved[2] == Style::PlayStation && resolved[3] == Style::Nintendo);
            turn.update_battle_port(1, 60);
            CHECK(turn.detected_style(60, resolved, false) == Style::Nintendo);
            CHECK(turn.detected_style(60, resolved, true) == manual);
            turn.update_duel_ports(0, 1, 60);
            const auto mixed = turn.duel_styles(60, resolved, false);
            CHECK(mixed && (*mixed)[0] == manual && (*mixed)[1] == Style::Nintendo);
        }

        Config cfg = defaults();
        cfg.button_prompts = L"xbox";
        auto nintendo_bindings = default_gamepad_bindings();
        nintendo_bindings[CROSS] = {};
        cfg.gamepad_profiles[static_cast<int>(GamepadProfile::Nintendo)] = nintendo_bindings;
        cfg.legacy_gamepad = nintendo_bindings;
        Device switch_pro;
        switch_pro.type = SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_PRO;
        Device usb;
        usb.name = "Core (Plus) Wired Controller";
        usb.vendor = 0x20d6;
        usb.product = 0xa711;
        const auto p1_profile = gamepad_profile_for_device(switch_pro);
        const auto p1_icons = prompt_style_for_gamepad_profile(p1_profile);
        CHECK(p1_profile == GamepadProfile::Nintendo && p1_icons == Style::Nintendo);
        CHECK(gamepad_bindings_for_device(cfg, switch_pro, 0)[CROSS].kind == BindingKind::None);
        for (const auto type : {SDL_GAMEPAD_TYPE_STANDARD, SDL_GAMEPAD_TYPE_GAMECUBE}) {
            usb.type = type;
            const bool gamecube = type == SDL_GAMEPAD_TYPE_GAMECUBE;
            const auto p2_profile = gamepad_profile_for_device(usb);
            CHECK(p2_profile == (gamecube ? GamepadProfile::Nintendo : GamepadProfile::Generic));
            const auto p2_icons = prompt_style_for_gamepad_profile(p2_profile);
            const auto expected_icons = gamecube ? Style::Nintendo : Style::Xbox;
            CHECK(p2_icons == expected_icons);
            const PortPromptStyles automatic{p1_icons, p2_icons};
            CHECK(resolve_port_prompt_styles(automatic, std::nullopt) == automatic);
            const auto mixed = resolve_port_prompt_styles({p1_icons, p2_icons},
                                                           resolve_prompt_style(cfg.button_prompts, p1_icons));
            CHECK(mixed[0] == Style::Xbox && mixed[1] == expected_icons);
            turn.update_duel_ports(0, 1, 70);
            const auto duel = turn.duel_styles(70, mixed, false);
            CHECK(duel && (*duel)[0] == Style::Xbox && (*duel)[1] == expected_icons);
            const auto &bindings = gamepad_bindings_for_device(cfg, usb, 1);
            constexpr Action faces[] = {CROSS, CIRCLE, SQUARE, TRIANGLE};
            for (size_t i = 0; i < face_buttons.size(); ++i) {
                const Binding expected = gamecube && faces[i] == CROSS
                    ? Binding{} : Binding{BindingKind::Button, face_buttons[i]};
                CHECK(bindings[faces[i]] == expected);
            }
        }
    }

    /* --- Hidden Bakugan store patch tests ----------------- */
    {
        auto write_bytes = [](std::vector<uint8_t> &buf, uint32_t va, std::initializer_list<uint8_t> bytes) {
            std::copy(bytes.begin(), bytes.end(), buf.begin() + va);
        };
        auto write_be32_list = [](std::vector<uint8_t> &buf, uint32_t va, std::initializer_list<uint32_t> vals) {
            size_t off = va;
            for (uint32_t v : vals) {
                bakugan::detail::write_be32(buf.data() + off, v);
                off += 4;
            }
        };
        auto make_vanilla_vm = [&]() {
            std::vector<uint8_t> mem(0x682000u, 0u);
            write_bytes(mem, bakugan::kStoreTerrorclawVa,
                        {0x00, 0x00, 0x00, 0x32, 0x00, 0x00, 0x2E, 0xE0, 0x00, 0x00,
                         0x01, 0x0E, 0x01, 0x01, 0x01, 0x01, 0x01, 0x00, 0x00, 0x0C});
            write_bytes(mem, bakugan::kStoreManionVa,
                        {0x00, 0x00, 0x00, 0x38, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
                         0x00, 0xE6, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x0F});
            write_bytes(mem, bakugan::kStoreRavenoidVa,
                        {0x00, 0x00, 0x00, 0x3A, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
                         0x00, 0xFA, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x10});
            write_bytes(mem, bakugan::kStoreWariusVa,
                        {0x00, 0x00, 0x00, 0x3C, 0x00, 0x00, 0x13, 0x88, 0x00, 0x00,
                         0x00, 0xFA, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x11});
            // Duplicate Warius #2 (idx 38 at 0x624C18) must remain untouched.
            write_bytes(mem, 0x624C18u,
                        {0x00, 0x00, 0x00, 0x3C, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
                         0x00, 0xFA, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x11});
            write_be32_list(mem, bakugan::kModelManionRowVa, {655u, 655u, 655u, 661u, 655u, 667u});
            write_be32_list(mem, bakugan::kUnlockRule3Va, {1u, 1u, 0xFFFFFFFFu, 0u, 0u, bakugan::kUnlockPair3Va, 1u});
            write_be32_list(mem, bakugan::kUnlockRule4Va, {1u, 1u, 1u, 0u, 0u, bakugan::kUnlockPair4Va, 1u});
            write_be32_list(mem, bakugan::kUnlockRule6Va, {1u, 2u, 0xFFFFFFFFu, 0u, 0u, bakugan::kUnlockPair6Va, 1u});
            write_be32_list(mem, bakugan::kUnlockPair3Va, {0u, 3u});
            write_be32_list(mem, bakugan::kUnlockPair4Va, {0u, 3u});
            write_be32_list(mem, bakugan::kUnlockPair6Va, {0u, 3u});
            return mem;
        };

        auto vm = make_vanilla_vm();
        const std::vector<uint8_t> vanilla_dup(vm.begin() + 0x624C18u, vm.begin() + 0x624C18u + 20u);
        CHECK(!bakugan::apply_hidden_bakugan_store_patch(nullptr, vm.size()));
        CHECK(!bakugan::apply_hidden_bakugan_store_patch(vm.data(), bakugan::kStorePatchMinVmSize - 1u));
        CHECK(bakugan::apply_hidden_bakugan_store_patch(vm.data(), vm.size()));

        CHECK(vm[bakugan::kStoreTerrorclawVa + 17] == 1u);
        CHECK(bakugan::detail::read_be32(vm.data() + bakugan::kStoreManionVa + 4) == 5000u);
        const uint8_t expected_manion_avail[6] = {0u, 1u, 1u, 1u, 1u, 1u};
        CHECK(std::memcmp(vm.data() + bakugan::kStoreManionVa + 12, expected_manion_avail, 6) == 0);
        CHECK(bakugan::detail::read_be32(vm.data() + bakugan::kModelManionRowVa + 4) == 655u);
        CHECK(bakugan::detail::read_be32(vm.data() + bakugan::kModelManionRowVa + 16) == 655u);

        CHECK(bakugan::detail::read_be32(vm.data() + bakugan::kStoreRavenoidVa + 4) == 5000u);
        const uint8_t expected_ravenoid_avail[6] = {1u, 0u, 0u, 1u, 0u, 1u};
        CHECK(std::memcmp(vm.data() + bakugan::kStoreRavenoidVa + 12, expected_ravenoid_avail, 6) == 0);

        CHECK(bakugan::detail::read_be32(vm.data() + bakugan::kStoreWariusVa + 4) == 5000u);
        const uint8_t expected_warius_avail[6] = {1u, 1u, 0u, 0u, 1u, 0u};
        CHECK(std::memcmp(vm.data() + bakugan::kStoreWariusVa + 12, expected_warius_avail, 6) == 0);

        CHECK(std::memcmp(vm.data() + 0x624C18u, vanilla_dup.data(), 20u) == 0);

        CHECK(bakugan::detail::read_be32(vm.data() + bakugan::kUnlockRule3Va) == 0u);
        CHECK(bakugan::detail::read_be32(vm.data() + bakugan::kUnlockPair3Va) == 31u);
        CHECK(bakugan::detail::read_be32(vm.data() + bakugan::kUnlockPair3Va + 4) == 0u);
        CHECK(bakugan::detail::read_be32(vm.data() + bakugan::kUnlockRule4Va) == 0u);
        CHECK(bakugan::detail::read_be32(vm.data() + bakugan::kUnlockPair4Va) == 32u);
        CHECK(bakugan::detail::read_be32(vm.data() + bakugan::kUnlockPair4Va + 4) == 0u);
        CHECK(bakugan::detail::read_be32(vm.data() + bakugan::kUnlockRule6Va) == 0u);
        CHECK(bakugan::detail::read_be32(vm.data() + bakugan::kUnlockPair6Va) == 33u);
        CHECK(bakugan::detail::read_be32(vm.data() + bakugan::kUnlockPair6Va + 4) == 0u);

        // Re-running on an already patched buffer must be rejected.
        CHECK(!bakugan::apply_hidden_bakugan_store_patch(vm.data(), vm.size()));

        // A single-byte signature mismatch must abort without mutating any byte.
        auto mismatched = make_vanilla_vm();
        mismatched[bakugan::kStoreRavenoidVa + 3] = 0x99u;
        const std::vector<uint8_t> before = mismatched;
        CHECK(!bakugan::apply_hidden_bakugan_store_patch(mismatched.data(), mismatched.size()));
        CHECK(mismatched == before);
    }

    // Runtime DXT5 portrait recoloring for Manion WA/DA and Terrorclaw WI
    {
        auto rgb565 = [](uint8_t r5, uint8_t g6, uint8_t b5) -> uint16_t {
            return static_cast<uint16_t>((static_cast<uint16_t>(r5) << 11) |
                                         (static_cast<uint16_t>(g6) << 5) |
                                         static_cast<uint16_t>(b5));
        };
        auto unpack_rgb = [](uint16_t c, int &r, int &g, int &b) {
            r = ((c >> 11) & 31) * 255 / 31;
            g = ((c >> 5) & 63) * 255 / 63;
            b = (c & 31) * 255 / 31;
        };

        // 1. DXT5 recolor preserves alpha (bytes 0..7) and indices (bytes 12..15), remaps c0/c1.
        auto make_block = [&](uint16_t c0, uint16_t c1) {
            std::array<uint8_t, 16> blk = {0xFF, 0x80, 0x11, 0x22, 0x33, 0x44, 0x55, 0x66,
                                           0,    0,    0,    0,    0xAA, 0xBB, 0xCC, 0xDD};
            bakugan::portrait_detail::write_le16(blk.data() + 8, c0);
            bakugan::portrait_detail::write_le16(blk.data() + 10, c1);
            return blk;
        };

        // Emerald green (Ventus) -> Aquos blue
        {
            auto blk = make_block(rgb565(3, 46, 12), rgb565(0, 1, 0));
            const auto orig = blk;
            bakugan::recolor_dxt5_rgb565(blk.data(), blk.size(), bakugan::PortraitStyle::ManionAquos);
            CHECK(std::memcmp(blk.data(), orig.data(), 8) == 0);
            CHECK(std::memcmp(blk.data() + 12, orig.data() + 12, 4) == 0);
            int r, g, b;
            unpack_rgb(bakugan::portrait_detail::read_le16(blk.data() + 8), r, g, b);
            CHECK(b > g && b > r && b > 140);
            // Dark ink outline (c1) stays untouched
            CHECK(bakugan::portrait_detail::read_le16(blk.data() + 10) == rgb565(0, 1, 0));
        }

        // Emerald green (Ventus) -> Darkus charcoal-violet (darkened purple)
        {
            auto blk = make_block(rgb565(4, 48, 22), rgb565(18, 52, 22));
            bakugan::recolor_dxt5_rgb565(blk.data(), blk.size(), bakugan::PortraitStyle::ManionDarkus);
            int r, g, b;
            unpack_rgb(bakugan::portrait_detail::read_le16(blk.data() + 8), r, g, b);
            CHECK(b >= g && r >= g && b < 200);
        }

        // Royal blue (Aquos) -> Ventus emerald green, keeping amber eye intact
        {
            const uint16_t amber_eye = rgb565(29, 44, 3);
            auto blk = make_block(rgb565(2, 20, 29), amber_eye);
            bakugan::recolor_dxt5_rgb565(blk.data(), blk.size(), bakugan::PortraitStyle::TerrorclawVentus);
            int r, g, b;
            unpack_rgb(bakugan::portrait_detail::read_le16(blk.data() + 8), r, g, b);
            CHECK(g > b && g > r && g > 120);
            CHECK(bakugan::portrait_detail::read_le16(blk.data() + 10) == amber_eye);
        }

        // 2. Synthetic PAR\x02 (count=3 and count=18) patching
        auto build_par = [](const std::vector<std::string> &names,
                            const std::vector<size_t> &pix_sizes,
                            uint16_t fill_c0) {
            const uint32_t count = static_cast<uint32_t>(names.size());
            const size_t name_tab = (16u + count * 4u + 15u) & ~15u;
            size_t cur = (name_tab + count * 32u + 0xFFu) & ~size_t(0xFFu);
            std::vector<uint32_t> offs;
            offs.reserve(count);
            for (size_t sz : pix_sizes) {
                offs.push_back(static_cast<uint32_t>(cur));
                cur = (cur + 0x80u + sz + 0x7Fu) & ~size_t(0x7Fu);
            }
            std::vector<uint8_t> buf(cur, 0u);
            std::memcpy(buf.data(), "PAR\x02", 4);
            bakugan::detail::write_be32(buf.data() + 4, 2u);
            bakugan::detail::write_be32(buf.data() + 8, count);
            for (uint32_t i = 0; i < count; ++i) {
                bakugan::detail::write_be32(buf.data() + 16u + i * 4u, offs[i]);
                const size_t nlen = std::min(names[i].size(), size_t(31));
                std::memcpy(buf.data() + name_tab + i * 32u, names[i].data(), nlen);
                uint8_t *gtf = buf.data() + offs[i];
                bakugan::detail::write_be32(gtf + 0x10u, 0x80u);
                bakugan::detail::write_be32(gtf + 0x14u, static_cast<uint32_t>(pix_sizes[i]));
                gtf[0x18u] = 0xA8u; // linear DXT5
                for (size_t p = 0; p + 16u <= pix_sizes[i]; p += 16u) {
                    bakugan::portrait_detail::write_le16(gtf + 0x80u + p + 8u, fill_c0);
                    bakugan::portrait_detail::write_le16(gtf + 0x80u + p + 10u, fill_c0);
                }
            }
            return buf;
        };

        // 3-entry pack: 56_WA gets substituted from cache; unrelated pack stays untouched
        bakugan::PortraitPatchCache cache;
        cache.manion_aquos.ready = true;
        for (size_t k = 0; k < 3; ++k) {
            cache.manion_aquos.pixels[k].assign(16u, static_cast<uint8_t>(0x30u + k));
        }
        auto par3 = build_par({"baku1_56_WA.gtf", "baku2_56_WA.gtf", "baku3_56_WA.gtf"},
                              {16u, 16u, 16u}, rgb565(1, 1, 1));
        CHECK(bakugan::patch_bakugan_portrait_par(par3.data(), par3.size(), &cache, false) == 3u);
        CHECK(bakugan::patch_bakugan_portrait_par(par3.data(), par3.size(), &cache, true) == 0u);
        const uint32_t off0 = bakugan::detail::read_be32(par3.data() + 16u);
        CHECK(par3[off0 + 0x80u] == 0x30u);

        auto unrelated = build_par({"baku1_01_FI.gtf", "baku2_01_FI.gtf", "baku3_01_FI.gtf"},
                                   {16u, 16u, 16u}, rgb565(30, 0, 0));
        const auto unrelated_before = unrelated;
        CHECK(bakugan::patch_bakugan_portrait_par(unrelated.data(), unrelated.size(), &cache, false) == 0u);
        CHECK(unrelated == unrelated_before);

        // 18-entry pack: 56.bin copies real WI slots [5,11,17] into WA [1,7,13] and DA [4,10,16]
        std::vector<std::string> names18(18, "unused.gtf");
        names18[0] = "baku1_56_FI.gtf";
        std::vector<size_t> sizes18(18, 16u);
        auto par18 = build_par(names18, sizes18, rgb565(3, 46, 12));
        CHECK(bakugan::patch_bakugan_portrait_par(par18.data(), par18.size(), nullptr, false) == 6u);
        const uint32_t off_wa = bakugan::detail::read_be32(par18.data() + 16u + 1u * 4u);
        const uint32_t off_wi = bakugan::detail::read_be32(par18.data() + 16u + 5u * 4u);
        int r, g, b;
        unpack_rgb(bakugan::portrait_detail::read_le16(par18.data() + off_wa + 0x80u + 8u), r, g, b);
        CHECK(b > g && b > r);
        // Source WI slot remains untouched emerald green
        CHECK(bakugan::portrait_detail::read_le16(par18.data() + off_wi + 0x80u + 8u) == rgb565(3, 46, 12));

        // 3. 3D DXT1 mode preservation (c0 > c1 vs c0 <= c1) and container patching (sphere + battle)
        {
            // Opaque 4-color block where remapping flips ordering (c0 > c1 -> nc0 < nc1) must swap and XOR indices.
            std::array<uint8_t, 8> blk{};
            const uint16_t hi = rgb565(2, 20, 29); // bright blue (smaller RGB565 value? check c0 > c1)
            const uint16_t lo = rgb565(2, 10, 24);
            CHECK(hi > lo);
            bakugan::portrait_detail::write_le16(blk.data(), hi);
            bakugan::portrait_detail::write_le16(blk.data() + 2, lo);
            bakugan::portrait_detail::write_le32(blk.data() + 4, 0x000000E4u);
            bakugan::recolor_dxt1_rgb565(blk.data(), blk.size(), bakugan::PortraitStyle::TerrorclawVentus);
            const uint16_t nc0 = bakugan::portrait_detail::read_le16(blk.data());
            const uint16_t nc1 = bakugan::portrait_detail::read_le16(blk.data() + 2);
            CHECK(nc0 > nc1);
            int r, g, b;
            unpack_rgb(nc0, r, g, b);
            CHECK(g > b && g > r);

            // 3-color + transparent block (c0 <= c1) must preserve c0 <= c1 and never corrupt index 3.
            std::array<uint8_t, 8> ablk{};
            bakugan::portrait_detail::write_le16(ablk.data(), rgb565(12, 16, 4));
            bakugan::portrait_detail::write_le16(ablk.data() + 2, rgb565(24, 34, 8));
            bakugan::portrait_detail::write_le32(ablk.data() + 4, 0xFFFFFFFFu); // all index 3 (transparent)
            bakugan::recolor_dxt1_rgb565(ablk.data(), ablk.size(), bakugan::PortraitStyle::ManionAquosFromSubterra);
            CHECK(bakugan::portrait_detail::read_le16(ablk.data()) <=
                  bakugan::portrait_detail::read_le16(ablk.data() + 2));
            CHECK(bakugan::portrait_detail::read_le32(ablk.data() + 4) == 0xFFFFFFFFu);

            // Synthetic 12-pair container with sphere PAR (pair 2) and battle PAR (pair 8), both unrelocated & relocated.
            auto make_dxt1_par = [&](const std::vector<std::string> &names, uint16_t c0, uint16_t c1) {
                const uint32_t count = static_cast<uint32_t>(names.size());
                const size_t ntab = (16u + count * 4u + 15u) & ~15u;
                size_t cur = (ntab + count * 32u + 0x7Fu) & ~size_t(0x7Fu);
                std::vector<uint32_t> offs;
                for (uint32_t i = 0; i < count; ++i) {
                    offs.push_back(static_cast<uint32_t>(cur));
                    cur += 0x90u;
                }
                std::vector<uint8_t> buf(cur, 0u);
                std::memcpy(buf.data(), "PAR\x02", 4);
                bakugan::detail::write_be32(buf.data() + 4, 2u);
                bakugan::detail::write_be32(buf.data() + 8, count);
                for (uint32_t i = 0; i < count; ++i) {
                    bakugan::detail::write_be32(buf.data() + 16u + i * 4u, offs[i]);
                    std::memcpy(buf.data() + ntab + i * 32u, names[i].data(), std::min(names[i].size(), size_t(31)));
                    uint8_t *gtf = buf.data() + offs[i];
                    bakugan::detail::write_be32(gtf + 0x10u, 0x80u);
                    bakugan::detail::write_be32(gtf + 0x14u, 8u);
                    gtf[0x18u] = 0x86u; // DXT1
                    bakugan::portrait_detail::write_le16(gtf + 0x80u, c0);
                    bakugan::portrait_detail::write_le16(gtf + 0x82u, c1);
                }
                return buf;
            };

            auto sp_par = make_dxt1_par({"56_Manion_P_A_WA.gtf", "56_Manion_P_A_n_WA.gtf"},
                                        rgb565(22, 26, 6), rgb565(12, 14, 3));
            auto bt_par = make_dxt1_par({"56_Manion_U_A_03_WA.gtf", "ramp_WA.gtf",
                                         "56_Manion_U_A_02_WA.gtf", "56_Manion_U_A_04_WA.gtf",
                                         "56_Manion_U_A_01_WA.gtf"},
                                        rgb565(4, 46, 14), rgb565(2, 28, 8));
            const size_t sp_off = 0x100u;
            const size_t bt_off = sp_off + ((sp_par.size() + 0x7Fu) & ~size_t(0x7Fu));
            std::vector<uint8_t> cont(bt_off + bt_par.size(), 0u);
            bakugan::detail::write_be32(cont.data(), 0x18u);
            bakugan::detail::write_be32(cont.data() + 4u + 2u * 8u, static_cast<uint32_t>(sp_off));
            bakugan::detail::write_be32(cont.data() + 8u + 2u * 8u, static_cast<uint32_t>(sp_par.size()));
            bakugan::detail::write_be32(cont.data() + 4u + 8u * 8u, static_cast<uint32_t>(bt_off));
            bakugan::detail::write_be32(cont.data() + 8u + 8u * 8u, static_cast<uint32_t>(bt_par.size()));
            std::memcpy(cont.data() + sp_off, sp_par.data(), sp_par.size());
            std::memcpy(cont.data() + bt_off, bt_par.data(), bt_par.size());

            // Unrelocated container patches 1 sphere + 4 battle = 5 textures (leaves normal & ramp alone).
            auto cont_reloc = cont;
            CHECK(bakugan::patch_bakugan_model_container(cont.data(), 0x20000000u, cont.size(), false) == 5u);
            const uint32_t sp_gtf0 = bakugan::detail::read_be32(cont.data() + sp_off + 16u);
            unpack_rgb(bakugan::portrait_detail::read_le16(cont.data() + sp_off + sp_gtf0 + 0x80u), r, g, b);
            CHECK(b > r && b > g);
            // Normal map at sphere index 1 must remain untouched.
            const uint32_t sp_gtf1 = bakugan::detail::read_be32(cont.data() + sp_off + 20u);
            CHECK(bakugan::portrait_detail::read_le16(cont.data() + sp_off + sp_gtf1 + 0x80u) == rgb565(22, 26, 6));
            // Ramp at battle index 1 must remain untouched.
            const uint32_t bt_gtf1 = bakugan::detail::read_be32(cont.data() + bt_off + 20u);
            CHECK(bakugan::portrait_detail::read_le16(cont.data() + bt_off + bt_gtf1 + 0x80u) == rgb565(4, 46, 14));

            // Relocated container (bit 31 set, offsets shifted by buf_va) also patches cleanly.
            const uint32_t fake_va = 0x30000000u;
            bakugan::detail::write_be32(cont_reloc.data(), 0x80000018u);
            bakugan::detail::write_be32(cont_reloc.data() + 4u + 2u * 8u, fake_va + static_cast<uint32_t>(sp_off));
            bakugan::detail::write_be32(cont_reloc.data() + 4u + 8u * 8u, fake_va + static_cast<uint32_t>(bt_off));
            CHECK(bakugan::patch_bakugan_model_container(cont_reloc.data(), fake_va, cont_reloc.size(), false) == 5u);

            // Manion WA/DA now reuse the working EA bundle and the generic native
            // attribute palette (Darkus keeps charcoal-blacks; Aquos stays cobalt).
            auto ea_par = make_dxt1_par({"56_Manion_P_A_EA.gtf", "56_Manion_P_A_n_EA.gtf"},
                                        rgb565(22, 26, 6), rgb565(12, 14, 3));
            auto ea_wa = ea_par;
            CHECK(bakugan::patch_bakugan_model_par_for_attr(ea_wa.data(), ea_wa.size(), 1u) == 1u);
            const size_t name_tab = (16u + 2u * 4u + 15u) & ~size_t(15u);
            CHECK(std::memcmp(ea_wa.data() + name_tab, "56_Manion_P_A_WA.gtf", 21u) == 0);
            CHECK(std::memcmp(ea_wa.data() + name_tab + 32u, "56_Manion_P_A_n_EA.gtf", 22u) == 0);
            const uint32_t wa_gtf = bakugan::detail::read_be32(ea_wa.data() + 16u);
            unpack_rgb(bakugan::portrait_detail::read_le16(ea_wa.data() + wa_gtf + 0x80u), r, g, b);
            CHECK(b > r && b > g);
            auto ea_da = ea_par;
            CHECK(bakugan::patch_bakugan_model_par_for_attr(ea_da.data(), ea_da.size(), 4u) == 1u);
            CHECK(std::memcmp(ea_da.data() + name_tab, "56_Manion_P_A_DA.gtf", 21u) == 0);
            const uint32_t da_gtf = bakugan::detail::read_be32(ea_da.data() + 16u);
            CHECK(std::memcmp(ea_da.data() + da_gtf + 0x80u, ea_par.data() + wa_gtf + 0x80u, 8u) != 0);
            int dr, dg, db;
            unpack_rgb(bakugan::portrait_detail::read_le16(ea_da.data() + da_gtf + 0x80u), dr, dg, db);
            CHECK(std::max({dr, dg, db}) < 110);

            // Manion's golden wing blades span shaded values; the full gold range
            // is kept only inside the wing UV region, not on the face/body.
            const uint16_t wing_gold = rgb565(19, 32, 6); // h~45, s~67%, v~60%
            CHECK(bakugan::portrait_detail::manion_sphere_wing_block(14732u, 524288u));
            CHECK(!bakugan::portrait_detail::manion_sphere_wing_block(13281u, 524288u));
            CHECK(bakugan::portrait_detail::map_rgb565_manion_from_subterra(wing_gold, 1u, true) == wing_gold);
            CHECK(bakugan::portrait_detail::map_rgb565_manion_from_subterra(wing_gold, 1u, false) != wing_gold);
            const uint16_t manion_da_wing = bakugan::portrait_detail::map_rgb565_manion_from_subterra(wing_gold, 4u, true);
            CHECK(manion_da_wing != wing_gold);
            int mr, mg, mb;
            unpack_rgb(manion_da_wing, mr, mg, mb);
            CHECK(mb > mg && mr > mg);

            // Fortress Darkus converts Pyrus gold trim/wings to Darkus violet.
            const uint16_t fortress_gold = rgb565(25, 41, 11); // h~40, s~60%, v~80%
            const uint16_t fortress_purple = bakugan::portrait_detail::map_rgb565_fortress_darkus(fortress_gold);
            CHECK(fortress_purple != fortress_gold);
            int pr, pg, pb;
            unpack_rgb(fortress_purple, pr, pg, pb);
            CHECK(pb > pg && pr > pg);
        }
    }

    // Naga Phase 1: store/stats RAM patch and non-destructive D00 overlay
    {
        std::vector<uint8_t> vm(bakugan::kNagaPatchMinVmSize, 0u);
        static constexpr std::array<uint32_t, 6> kNagaModels = {811u, 811u, 811u, 811u, 811u, 811u};
        for (size_t i = 0; i < kNagaModels.size(); ++i)
            bakugan::detail::write_be32(vm.data() + bakugan::kNagaModelRowVa + i * 4u, kNagaModels[i]);
        vm[bakugan::kNagaAudioPasVa] = 0x15u;
        vm[bakugan::kNagaAudioPasVa + 1u] = 0x73u;
        static constexpr std::array<uint8_t, 46> kVanillaNagaCameraPen = {
            0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x04, 0x00, 0x00,
            0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xFF, 0xE7, 0x00, 0x03, 0xFF, 0xE8,
            0xFF, 0xE5, 0xFF, 0xEA, 0x00, 0x04, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01,
            0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x00};
        std::memcpy(vm.data() + bakugan::kNagaCameraPenRowVa, kVanillaNagaCameraPen.data(),
                    kVanillaNagaCameraPen.size());
        static constexpr std::array<uint8_t, 20> kWariusDup = {
            0x00, 0x00, 0x00, 0x3C, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
            0x00, 0xFA, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x11};
        std::memcpy(vm.data() + bakugan::kStoreNagaSlotVa, kWariusDup.data(), kWariusDup.size());
        static constexpr std::array<uint32_t, 7> kRule7 = {1u, 2u, 1u, 0u, 0u, bakugan::kUnlockPair7Va, 1u};
        for (size_t i = 0; i < kRule7.size(); ++i)
            bakugan::detail::write_be32(vm.data() + bakugan::kUnlockRule7Va + i * 4u, kRule7[i]);
        bakugan::detail::write_be32(vm.data() + bakugan::kUnlockPair7Va, 0u);
        bakugan::detail::write_be32(vm.data() + bakugan::kUnlockPair7Va + 4u, 3u);

        // Wrong signature must be rejected without mutating memory.
        auto bad_vm = vm;
        bad_vm[bakugan::kStoreNagaSlotVa + 3u] = 0x3Du;
        CHECK(!bakugan::apply_naga_store_patch(bad_vm.data(), bad_vm.size()));
        CHECK(bad_vm[bakugan::kNagaParamVa + 4u] == 0u);

        // Valid BLES00758 signature patches stats, store slot 38, and unlock Rule 7.
        CHECK(bakugan::apply_naga_store_patch(vm.data(), vm.size()));
        CHECK(bakugan::detail::read_be32(vm.data() + bakugan::kNagaParamVa) == 470u);
        CHECK(vm[bakugan::kNagaParamVa + 4u] == 40u && vm[bakugan::kNagaParamVa + 13u] == 1u &&
              vm[bakugan::kNagaParamVa + 21u] == 3u);
        CHECK(bakugan::detail::read_be32(vm.data() + bakugan::kStoreNagaSlotVa) == 66u);
        CHECK(bakugan::detail::read_be32(vm.data() + bakugan::kStoreNagaSlotVa + 4u) == 500u);
        CHECK(bakugan::detail::read_be32(vm.data() + bakugan::kStoreNagaSlotVa + 8u) == 470u);
        CHECK(vm[bakugan::kStoreNagaSlotVa + 16u] == 1u && vm[bakugan::kStoreNagaSlotVa + 19u] == 38u);
        CHECK(bakugan::detail::read_be32(vm.data() + bakugan::kUnlockRule7Va) == 0u);
        CHECK(bakugan::detail::read_be32(vm.data() + bakugan::kUnlockPair7Va) == 38u);
        CHECK(bakugan::detail::read_be32(vm.data() + bakugan::kUnlockPair7Va + 4u) == 0u);
        // Re-applying after patch must return false cleanly.
        CHECK(!bakugan::apply_naga_store_patch(vm.data(), vm.size()));

        // Path classification and synthetic D00.BIN + mods/naga overlay test.
        CHECK(bakugan::classify_d00_path("/dev_bdvd/PS3_GAME/USRDIR/D00.BIN") == bakugan::D00PathKind::Bin);
        CHECK(bakugan::classify_d00_path("game\\USRDIR\\d00.arc") == bakugan::D00PathKind::Arc);
        CHECK(bakugan::classify_d00_path("/dev_bdvd/PS3_GAME/USRDIR/EBOOT.BIN") == bakugan::D00PathKind::None);

        const auto tmp_root = std::filesystem::temp_directory_path() / "bakugan_naga_overlay_test";
        std::error_code ec;
        std::filesystem::remove_all(tmp_root, ec);
        std::filesystem::create_directories(tmp_root / "mods", ec);

        // Build minimal PAA\0 D00.BIN with count = 4020 and a real-like tail entry at 0x70BE6090.
        const uint32_t count = 4020u;
        const size_t off_table = 0x20u + static_cast<size_t>(count) * 16u;
        std::vector<uint8_t> syn_bin(off_table + static_cast<size_t>(count) * 4u, 0u);
        std::memcpy(syn_bin.data(), "PAA\0", 4);
        bakugan::detail::write_be32(syn_bin.data() + 0x08u, count);
        bakugan::detail::write_be32(syn_bin.data() + 0x20u + 4019u * 16u + 4u, 0x114u);
        bakugan::detail::write_be32(syn_bin.data() + off_table + 4019u * 4u, 0x70BE6090u);
        const auto syn_bin_path = tmp_root / "D00.BIN";
        {
            std::ofstream f(syn_bin_path, std::ios::binary);
            f.write(reinterpret_cast<const char *>(syn_bin.data()), static_cast<std::streamsize>(syn_bin.size()));
        }
        static constexpr std::array<uint32_t, 7> kCore = {811u, 812u, 813u, 814u, 815u, 816u, 4016u};
        for (uint32_t idx : kCore) {
            std::ofstream f(tmp_root / "mods" / (std::to_string(idx) + ".bin"), std::ios::binary);
            std::vector<uint8_t> payload(64u + (idx % 17u), static_cast<uint8_t>(idx & 0xFFu));
            f.write(reinterpret_cast<const char *>(payload.data()), static_cast<std::streamsize>(payload.size()));
        }

        bakugan::D00Overlay ov;
        CHECK(bakugan::load_d00_overlay(syn_bin_path.string(), (tmp_root / "mods").string(), ov, true));
        CHECK(ov.active && ov.patched_entries == 7u);
        const uint32_t sz_814 = bakugan::detail::read_be32(ov.d00_bin.data() + 0x20u + 814u * 16u + 4u);
        const uint32_t off_814 = bakugan::detail::read_be32(ov.d00_bin.data() + off_table + 814u * 4u);
        CHECK(sz_814 == 64u + (814u % 17u));
        CHECK(off_814 == bakugan::D00Overlay::kVirtualBase + 3u * bakugan::D00Overlay::kVirtualStride);

        std::vector<uint8_t> rd(sz_814, 0u);
        size_t got = 0;
        CHECK(ov.read_virtual_arc(off_814, rd.data(), rd.size(), got));
        CHECK(got == sz_814 && rd[0] == static_cast<uint8_t>(814u & 0xFFu));
        // Real D00.ARC offsets including tail files at 0x70156F10 / 0x70BE6090 must pass through untouched.
        CHECK(!ov.read_virtual_arc(0x00100000u, rd.data(), 16u, got));
        CHECK(!ov.read_virtual_arc(0x70156F10u, rd.data(), 16u, got));
        CHECK(!ov.read_virtual_arc(0x70BE6090u, rd.data(), 16u, got));

        // Any real D00.BIN entry overlapping kVirtualBase must be rejected instead of corrupting reads.
        bakugan::detail::write_be32(syn_bin.data() + off_table + 4019u * 4u, bakugan::D00Overlay::kVirtualBase);
        {
            std::ofstream f(syn_bin_path, std::ios::binary | std::ios::trunc);
            f.write(reinterpret_cast<const char *>(syn_bin.data()), static_cast<std::streamsize>(syn_bin.size()));
        }
        bakugan::D00Overlay bad_ov;
        CHECK(!bakugan::load_d00_overlay(syn_bin_path.string(), (tmp_root / "mods").string(), bad_ov, true));
        std::filesystem::remove_all(tmp_root, ec);
    }

    // All-attribute Bakugan store patch + universal 3D/2D attribute recolor tests.
    {
        std::vector<uint8_t> vm(bakugan::kNagaPatchMinVmSize + 0x100u, 0u);
        // Slot 0: Dragonoid (sp=0, 20000 BP, 340G, Pyrus only)
        bakugan::detail::write_be32(vm.data() + bakugan::kStoreTableBaseVa + 0u, 0u);
        bakugan::detail::write_be32(vm.data() + bakugan::kStoreTableBaseVa + 4u, 20000u);
        bakugan::detail::write_be32(vm.data() + bakugan::kStoreTableBaseVa + 8u, 340u);
        vm[bakugan::kStoreTableBaseVa + 12u] = 1u;
        // Slot 37: Battle Ax Vladitor (sp=65, 100000 BP, 470G, Darkus only)
        const uint32_t s37 = bakugan::kStoreTableBaseVa + 37u * 20u;
        bakugan::detail::write_be32(vm.data() + s37 + 0u, 65u);
        bakugan::detail::write_be32(vm.data() + s37 + 4u, 100000u);
        bakugan::detail::write_be32(vm.data() + s37 + 8u, 470u);
        vm[s37 + 16u] = 1u;
        // Preyas family shop slots: 4/5/6 = Preyas/Angelo/Diablo, sold as Aquos only.
        const uint32_t preyas_slots[3] = {4u, 5u, 6u};
        const uint32_t preyas_species[3] = {6u, 7u, 8u};
        for (uint32_t i = 0; i < 3u; ++i) {
            const uint32_t s = bakugan::kStoreTableBaseVa + preyas_slots[i] * 20u;
            bakugan::detail::write_be32(vm.data() + s + 0u, preyas_species[i]);
            bakugan::detail::write_be32(vm.data() + s + 4u, 20000u);
            bakugan::detail::write_be32(vm.data() + s + 8u, 340u);
            vm[s + 12u + 1u] = 1u; // vanilla shop availability: Aquos
        }
        auto set_param = [&](uint32_t sp, std::array<uint8_t, 6> avail, std::array<uint8_t, 6> tail) {
            const uint32_t p = bakugan::kBakuganParamBaseVa + sp * 24u;
            std::memcpy(vm.data() + p + 9u, avail.data(), avail.size());
            std::memcpy(vm.data() + p + 15u, tail.data(), tail.size());
        };
        set_param(6u,  {0u, 1u, 0u, 0u, 0u, 0u}, {0u, 0u, 1u, 0u, 1u, 0u});
        set_param(7u,  {0u, 1u, 0u, 0u, 0u, 0u}, {0u, 0u, 0u, 1u, 0u, 0u});
        set_param(8u,  {0u, 1u, 0u, 0u, 0u, 0u}, {1u, 0u, 0u, 0u, 0u, 0u});
        set_param(72u, {0u, 1u, 0u, 0u, 0u, 0u}, {0u, 0u, 1u, 0u, 1u, 0u});
        set_param(81u, {0u, 1u, 0u, 0u, 0u, 0u}, {0u, 0u, 0u, 1u, 0u, 0u});
        set_param(82u, {0u, 1u, 0u, 0u, 0u, 0u}, {1u, 0u, 0u, 0u, 0u, 0u});

        // Populate partner and PM ModelTable rows so apply_all_attributes_store_patch redirects PM 70..82 -> 0..14.
        for (uint32_t a = 0; a < 6u; ++a) {
            bakugan::detail::write_be32(vm.data() + bakugan::kModelTableBaseVa + 0u * 24u + a * 4u, 43u);
            bakugan::detail::write_be32(vm.data() + bakugan::kModelTableBaseVa + 13u * 24u + a * 4u, 121u);
            bakugan::detail::write_be32(vm.data() + bakugan::kModelTableBaseVa + 70u * 24u + a * 4u, 817u);
            bakugan::detail::write_be32(vm.data() + bakugan::kModelTableBaseVa + 75u * 24u + a * 4u, 859u);
        }

        CHECK(bakugan::apply_all_attributes_store_patch(vm.data(), vm.size()));
        for (uint32_t a = 0; a < 6u; ++a) {
            CHECK(vm[bakugan::kStoreTableBaseVa + 12u + a] == 1u);
            CHECK(vm[s37 + 12u + a] == 1u);
            CHECK(vm[bakugan::kBakuganParamBaseVa + 0u * 24u + 9u + a] == 1u);
            CHECK(vm[bakugan::kBakuganParamBaseVa + 65u * 24u + 9u + a] == 1u);
            CHECK(vm[bakugan::kBakuganParamBaseVa + 70u * 24u + 9u + a] == 1u);
            CHECK(vm[bakugan::kBakuganParamBaseVa + 75u * 24u + 9u + a] == 1u);
            CHECK(bakugan::detail::read_be32(vm.data() + bakugan::kModelTableBaseVa + 70u * 24u + a * 4u) == 43u);
            CHECK(bakugan::detail::read_be32(vm.data() + bakugan::kModelTableBaseVa + 75u * 24u + a * 4u) == 121u);
        }

        auto check_mask = [&](uint32_t va, const std::array<uint8_t, 6>& expected) {
            for (uint32_t a = 0; a < 6u; ++a)
                CHECK(vm[va + a] == expected[a]);
        };
        // Preyas family is Aquos-only in the shop.
        for (uint32_t slot = 4u; slot <= 6u; ++slot)
            check_mask(bakugan::kStoreTableBaseVa + slot * 20u + 12u, {0u, 1u, 0u, 0u, 0u, 0u});
        // Native battle attributes: Preyas keeps its roulette; Angelo/Diablo keep their dual attribute.
        check_mask(bakugan::kBakuganParamBaseVa + 6u * 24u + 9u, {0u, 1u, 1u, 0u, 1u, 0u});
        check_mask(bakugan::kBakuganParamBaseVa + 7u * 24u + 9u, {0u, 1u, 0u, 1u, 0u, 0u});
        check_mask(bakugan::kBakuganParamBaseVa + 8u * 24u + 9u, {1u, 1u, 0u, 0u, 0u, 0u});
        check_mask(bakugan::kBakuganParamBaseVa + 72u * 24u + 9u, {0u, 1u, 1u, 0u, 1u, 0u});
        check_mask(bakugan::kBakuganParamBaseVa + 81u * 24u + 9u, {0u, 1u, 0u, 1u, 0u, 0u});
        check_mask(bakugan::kBakuganParamBaseVa + 82u * 24u + 9u, {1u, 1u, 0u, 0u, 0u, 0u});
        // Evolution masks stay intact.
        check_mask(bakugan::kBakuganParamBaseVa + 7u * 24u + 15u, {0u, 0u, 0u, 1u, 0u, 0u});
        check_mask(bakugan::kBakuganParamBaseVa + 8u * 24u + 15u, {1u, 0u, 0u, 0u, 0u, 0u});
        check_mask(bakugan::kBakuganParamBaseVa + 81u * 24u + 15u, {0u, 0u, 0u, 1u, 0u, 0u});
        check_mask(bakugan::kBakuganParamBaseVa + 82u * 24u + 15u, {1u, 0u, 0u, 0u, 0u, 0u});
        // Slot 38 (Naga mod) must remain untouched.
        CHECK(vm[bakugan::kStoreNagaSlotVa + 12u] == 0u);
        CHECK(bakugan::PortraitPatchCache::kMaxSpecies >= 83u);

        // Filename attribute parser (including Battle Ax Vladitor's 31-char truncated "_DA.").
        CHECK(bakugan::portrait_detail::parse_attr_from_gtf_name("00_Dragonoid_P_FI.gtf") == 0u);
        CHECK(bakugan::portrait_detail::parse_attr_from_gtf_name("65_Battle_Ax_Vladitor2_U_03_DA.") == 4u);
        CHECK(bakugan::portrait_detail::is_non_diffuse_gtf_name("ramp_FI.gtf"));
        CHECK(bakugan::portrait_detail::is_non_diffuse_gtf_name("09_Gorem_P_n_EA.gtf"));
        CHECK(!bakugan::portrait_detail::is_non_diffuse_gtf_name("00_Dragonoid_P_FI.gtf"));

        // Color remapper sanity: preserves dark ink, shifts Pyrus red -> Aquos blue, lifts Darkus -> Pyrus red.
        CHECK(bakugan::portrait_detail::map_rgb565_attr(0x0000u, 0u, 1u) == 0x0000u);
        const uint16_t pyrus_red = static_cast<uint16_t>((28u << 11) | (4u << 5) | 3u);
        const uint16_t aquos_out = bakugan::portrait_detail::map_rgb565_attr(pyrus_red, 0u, 1u);
        CHECK((aquos_out & 31u) > ((aquos_out >> 11) & 31u)); // Blue channel dominates Red
        const uint16_t darkus_charcoal = static_cast<uint16_t>((8u << 11) | (16u << 5) | 9u);
        const uint16_t pyrus_from_da = bakugan::portrait_detail::map_rgb565_attr(darkus_charcoal, 4u, 0u);
        CHECK(((pyrus_from_da >> 11) & 31u) > (pyrus_from_da & 31u)); // Red dominates Blue
        // Dragonoid golden horn (H~31 deg, S~0.73, V~0.81) must stay golden in Darkus/Aquos/Haos.
        const uint16_t drago_horn_gold = static_cast<uint16_t>((25u << 11) | (34u << 5) | 7u);
        CHECK(bakugan::portrait_detail::map_rgb565_attr(drago_horn_gold, 0u, 4u) == drago_horn_gold);
        CHECK(bakugan::portrait_detail::map_rgb565_attr(drago_horn_gold, 0u, 1u) == drago_horn_gold);
        CHECK(bakugan::portrait_detail::map_rgb565_attr(drago_horn_gold, 0u, 3u) == drago_horn_gold);
        // Darkus -> Haos shadow curve must be smooth and monotonic without harsh jump/clipping.
        const uint16_t da_shadow = static_cast<uint16_t>((3u << 11) | (6u << 5) | 3u);
        const uint16_t da_mid    = static_cast<uint16_t>((6u << 11) | (12u << 5) | 6u);
        const uint16_t da_hi     = static_cast<uint16_t>((12u << 11) | (24u << 5) | 12u);
        const uint16_t haos_sh   = bakugan::portrait_detail::map_rgb565_attr(da_shadow, 4u, 3u);
        const uint16_t haos_md   = bakugan::portrait_detail::map_rgb565_attr(da_mid, 4u, 3u);
        const uint16_t haos_hi   = bakugan::portrait_detail::map_rgb565_attr(da_hi, 4u, 3u);
        CHECK(((haos_sh >> 5) & 63u) < ((haos_md >> 5) & 63u));
        CHECK(((haos_md >> 5) & 63u) < ((haos_hi >> 5) & 63u));
        CHECK(((haos_hi >> 5) & 63u) < 62u); // No blown-out clipping
        // Hydranoid / Dual Hydranoid bright blue-indigo battle neck (H~234, S~0.67, V~0.68) must become neutral Haos silver, not stay blue-purple.
        const uint16_t hydra_neck = static_cast<uint16_t>((7u << 11) | (16u << 5) | 21u);
        const uint16_t hydra_haos = bakugan::portrait_detail::map_rgb565_attr(hydra_neck, 4u, 3u);
        const uint32_t hr = (hydra_haos >> 11) & 31u;
        const uint32_t hb = hydra_haos & 31u;
        CHECK(hr >= 18u && hb >= 20u && (hb - hr) <= 6u);

        // Synthetic 3D model PAR\x02: slot 0 diffuse (_DA.), slot 1 normal (_n_DA.gtf), slot 2 ramp (ramp_DA.gtf).
        std::vector<uint8_t> par(0x300u, 0u);
        std::memcpy(par.data(), "PAR\x02", 4);
        bakugan::detail::write_be32(par.data() + 8u, 3u);
        const uint32_t gtf_offs[3] = {0x100u, 0x160u, 0x1C0u};
        const char* names[3] = {"65_Battle_Ax_Vladitor2_U_03_DA.", "65_Vlad_P_n_DA.gtf", "ramp_DA.gtf"};
        for (uint32_t k = 0; k < 3u; ++k) {
            bakugan::detail::write_be32(par.data() + 16u + k * 4u, gtf_offs[k]);
            const size_t nlen = std::strlen(names[k]);
            std::memcpy(par.data() + 0x20u + k * 32u, names[k], nlen < 31u ? nlen : 31u);
            bakugan::detail::write_be32(par.data() + gtf_offs[k] + 0x10u, 0x30u);
            bakugan::detail::write_be32(par.data() + gtf_offs[k] + 0x14u, 8u);
            par[gtf_offs[k] + 0x18u] = 0x86u;
            bakugan::portrait_detail::write_le16(par.data() + gtf_offs[k] + 0x30u, darkus_charcoal);
            bakugan::portrait_detail::write_le16(par.data() + gtf_offs[k] + 0x32u, 0x2104u);
        }
        // Matching attribute (DA -> DA) must do nothing.
        CHECK(bakugan::patch_bakugan_model_par_for_attr(par.data(), par.size(), 4u) == 0u);
        // Different attribute (DA -> FI) must patch only slot 0 (skip normal + ramp), and be idempotent.
        CHECK(bakugan::patch_bakugan_model_par_for_attr(par.data(), par.size(), 0u) == 1u);
        CHECK(bakugan::portrait_detail::read_le16(par.data() + gtf_offs[0] + 0x30u) != darkus_charcoal);
        CHECK(bakugan::portrait_detail::read_le16(par.data() + gtf_offs[1] + 0x30u) == darkus_charcoal);
        CHECK(bakugan::portrait_detail::read_le16(par.data() + gtf_offs[2] + 0x30u) == darkus_charcoal);
        CHECK(bakugan::patch_bakugan_model_par_for_attr(par.data(), par.size(), 0u) == 0u);

        // Synthetic 3D model PAR\x02 with DXT3 (0x87, Storm Skyress) and DXT5 (0x88, Sirenoid) diffuse textures.
        std::vector<uint8_t> par_dxt35(0x300u, 0u);
        std::memcpy(par_dxt35.data(), "PAR\x02", 4);
        bakugan::detail::write_be32(par_dxt35.data() + 8u, 2u);
        const uint32_t offs35[2] = {0x100u, 0x180u};
        const char* names35[2] = {"12_Storm_Skyress_1_WI.gtf", "27sirenoid02_WA.gtf"};
        const uint8_t fmts35[2] = {0x87u, 0x88u};
        for (uint32_t k = 0; k < 2u; ++k) {
            bakugan::detail::write_be32(par_dxt35.data() + 16u + k * 4u, offs35[k]);
            std::memcpy(par_dxt35.data() + 0x20u + k * 32u, names35[k], std::strlen(names35[k]));
            bakugan::detail::write_be32(par_dxt35.data() + offs35[k] + 0x10u, 0x30u);
            bakugan::detail::write_be32(par_dxt35.data() + offs35[k] + 0x14u, 16u);
            par_dxt35[offs35[k] + 0x18u] = fmts35[k];
            const uint16_t src_c = (k == 0u) ? static_cast<uint16_t>((4u << 11) | (52u << 5) | 8u)
                                             : static_cast<uint16_t>((3u << 11) | (24u << 5) | 28u);
            bakugan::portrait_detail::write_le16(par_dxt35.data() + offs35[k] + 0x30u + 8u, src_c);
            bakugan::portrait_detail::write_le16(par_dxt35.data() + offs35[k] + 0x30u + 10u, 0x2104u);
        }
        CHECK(bakugan::patch_bakugan_model_par_for_attr(par_dxt35.data(), par_dxt35.size(), 0u) == 2u);
        CHECK(bakugan::patch_bakugan_model_par_for_attr(par_dxt35.data(), par_dxt35.size(), 0u) == 0u);

        // Gorem / Hammer Gorem olive-green shoulder (H~86 deg, S~0.41, V~0.65) must recolor smoothly to Pyrus red, not stay green.
        const uint16_t gorem_olive = static_cast<uint16_t>((16u << 11) | (41u << 5) | 12u);
        const uint16_t gorem_pyrus = bakugan::portrait_detail::map_rgb565_attr(gorem_olive, 2u, 0u);
        CHECK(((gorem_pyrus >> 11) & 31u) > (((gorem_pyrus >> 5) & 63u) / 2u)); // Red dominates Green
        // Hammer Gorem bright gold forehead trim (H~46 deg, S~0.68, V~0.87) stays gold; emerald eyes (H~132 deg) stay green.
        const uint16_t gorem_gold = static_cast<uint16_t>((27u << 11) | (46u << 5) | 9u);
        CHECK(bakugan::portrait_detail::map_rgb565_attr(gorem_gold, 2u, 0u) == gorem_gold);
        const uint16_t emerald_eye = static_cast<uint16_t>((5u << 11) | (44u << 5) | 9u);
        CHECK(bakugan::portrait_detail::map_rgb565_attr(emerald_eye, 2u, 0u) == emerald_eye);
        // Preyas purple battle body (H~270 deg, S~0.65, V~0.65) must recolor cleanly from Aquos to Ventus & Pyrus.
        const uint16_t preyas_purple = static_cast<uint16_t>((14u << 11) | (14u << 5) | 20u);
        const uint16_t preyas_ventus = bakugan::portrait_detail::map_rgb565_attr(preyas_purple, 1u, 5u);
        CHECK((((preyas_ventus >> 5) & 63u) / 2u) > (preyas_ventus & 31u)); // Green dominates Blue
        const uint16_t preyas_pyrus = bakugan::portrait_detail::map_rgb565_attr(preyas_purple, 1u, 0u);
        CHECK(((preyas_pyrus >> 11) & 31u) > (preyas_pyrus & 31u)); // Red dominates Blue

        // Preyas Attribute Roulette: slot 0 = current attribute, slots 1 & 2 = 2 distinct random others in 0..5.
        for (uint32_t cur = 0; cur < 6u; ++cur) {
            uint32_t seen_mid_mask = 0u;
            uint32_t seen_right_mask = 0u;
            for (uint32_t seed = 0; seed < 64u; ++seed) {
                const auto r = bakugan::choose_preyas_roulette_attrs(cur, seed);
                CHECK(r[0] == cur);
                CHECK(r[1] < 6u && r[2] < 6u);
                CHECK(r[0] != r[1] && r[0] != r[2] && r[1] != r[2]);
                seen_mid_mask |= (1u << r[1]);
                seen_right_mask |= (1u << r[2]);
            }
            CHECK((seen_mid_mask & (1u << cur)) == 0u);
            CHECK((seen_right_mask & (1u << cur)) == 0u);
            CHECK(seen_mid_mask == (0x3Fu & ~(1u << cur)));
            CHECK(seen_right_mask == (0x3Fu & ~(1u << cur)));
        }
    }

    // Rolling controls QoL (Issue #21): Y stabilization + Cross/A jump across all MotionModes and toggle R2 steering
    {
        Config rc = defaults();
        CHECK(!rc.toggle_steer_rolling);
        CHECK(!has_input_overrides(rc));
        rc.toggle_steer_rolling = true;
        CHECK(has_input_overrides(rc));
        auto rc_path = std::filesystem::temp_directory_path() / L"bakugan-rolling-qol-test.ini";
        std::filesystem::remove(rc_path);
        std::wstring rc_err;
        CHECK(save(rc, rc_path.wstring(), &rc_err));
        Config rc_loaded;
        CHECK(load(rc_loaded, rc_path.wstring(), &rc_err));
        CHECK(rc_loaded.toggle_steer_rolling);
        CHECK(rc_loaded.keymap_version == KEYMAP_VERSION);
        CHECK(WritePrivateProfileStringW(L"Input", L"ToggleSteerRolling", nullptr, rc_path.c_str()));
        CHECK(load(rc_loaded, rc_path.wstring(), &rc_err));
        CHECK(!rc_loaded.toggle_steer_rolling);
        rc_loaded.toggle_steer_rolling = false;
        CHECK(save(rc_loaded, rc_path.wstring(), &rc_err));
        Config rc_off;
        CHECK(load(rc_off, rc_path.wstring(), &rc_err));
        CHECK(!rc_off.toggle_steer_rolling);
        std::filesystem::remove(rc_path);

        // Rolling port state isolation, overwrite, and immediate clear
        reset_context();
        CHECK(!is_rolling_port(0, 10));
        publish_rolling_port(0, 100);
        CHECK(is_rolling_port(0, 100));
        CHECK(is_rolling_port(0, 99)); // flip - 1 ordering tolerance
        CHECK(is_rolling_port(0, 103));
        CHECK(!is_rolling_port(0, 104));
        CHECK(!is_rolling_port(1, 100));
        publish_rolling_port(1, 101);
        CHECK(!is_rolling_port(0, 101));
        CHECK(is_rolling_port(1, 101));
        clear_rolling_ports();
        CHECK(!is_rolling_port(1, 101));
        publish_rolling_port(0, 102);
        reset_context();
        CHECK(!is_rolling_port(0, 102));

        // Y stabilization + Cross/A jump pulse across all 3 MotionModes (Auto, Sensors, RightStick)
        const std::array<float, 3> flat_accel{0.0f, 9.80665f, 0.0f};
        const std::array<float, 3> noisy_ps4_accel{-9.358f, -0.002f, 13.483f};
        const std::array<float, 3> zero_gyro{0.0f, 0.0f, 0.0f};
        for (MotionMode m : {MotionMode::Auto, MotionMode::Sensors, MotionMode::RightStick}) {
            Config jc = defaults();
            jc.motion = m;
            SixaxisState sx{};
            MotionPulse pulse{};
            RollingAssistState assist{};
            std::array<float, ACTION_COUNT> vals{};

            // Outside rolling: sensors[1] is NOT clamped to 399 (Sixaxis throw works normally)
            vals[MOTION_THROW] = 1.0f;
            Report r_throw = make_gamepad_report(vals, jc, true, noisy_ps4_accel, zero_gyro, 0.016f,
                                                 900, sx, pulse, false, 0.0f, 0.0f, false, &assist);
            CHECK(r_throw.sensors[1] != SIXAXIS_REST_SENSOR_Y);
            vals[MOTION_THROW] = 0.0f;
            pulse = {};

            // Not rolling -> Cross must NOT trigger jump
            vals[CROSS] = 1.0f;
            Report r_idle = make_gamepad_report(vals, jc, true, noisy_ps4_accel, zero_gyro, 0.016f,
                                                1000, sx, pulse, false, 0.0f, 0.0f, false, &assist);
            CHECK(r_idle.sensors[1] != SIXAXIS_JUMP_SENSOR_Y);

            // Entering rolling with Cross already held must NOT fire spuriously; Y stays stabilized at 399
            Report r_held_enter = make_gamepad_report(vals, jc, true, noisy_ps4_accel, zero_gyro, 0.016f,
                                                      1016, sx, pulse, false, 0.0f, 0.0f, true, &assist);
            CHECK(r_held_enter.sensors[1] == SIXAXIS_REST_SENSOR_Y);

            // Even with tilted PS4 accel + R_DOWN stick tilt + R2 pressed, Y stays 399 (zero false jumps)
            vals[CROSS] = 0.0f;
            vals[R_DOWN] = 1.0f;
            vals[R2] = 1.0f;
            Report r_steady = make_gamepad_report(vals, jc, true, noisy_ps4_accel, zero_gyro, 0.016f,
                                                  1032, sx, pulse, false, 0.0f, 0.0f, true, &assist);
            CHECK(r_steady.sensors[1] == SIXAXIS_REST_SENSOR_Y);
            vals[R_DOWN] = 0.0f;
            vals[R2] = 0.0f;

            // Press Cross while rolling -> immediate upward spike
            vals[CROSS] = 1.0f;
            Report r_jump0 = make_gamepad_report(vals, jc, true, noisy_ps4_accel, zero_gyro, 0.016f,
                                                 1050, sx, pulse, false, 0.0f, 0.0f, true, &assist);
            CHECK(r_jump0.sensors[1] == SIXAXIS_JUMP_SENSOR_Y);

            // Held within pulse window (now + 60 < 80 ms) stays active
            Report r_jump1 = make_gamepad_report(vals, jc, true, noisy_ps4_accel, zero_gyro, 0.016f,
                                                 1110, sx, pulse, false, 0.0f, 0.0f, true, &assist);
            CHECK(r_jump1.sensors[1] == SIXAXIS_JUMP_SENSOR_Y);

            // Expires at now + 80 ms back to 399 even while Cross remains held
            Report r_jump2 = make_gamepad_report(vals, jc, true, noisy_ps4_accel, zero_gyro, 0.016f,
                                                 1130, sx, pulse, false, 0.0f, 0.0f, true, &assist);
            CHECK(r_jump2.sensors[1] == SIXAXIS_REST_SENSOR_Y);

            // Shake battle suppresses Cross jump even when rolling flag is true
            vals[CROSS] = 0.0f;
            make_gamepad_report(vals, jc, true, flat_accel, zero_gyro, 0.016f,
                                1146, sx, pulse, false, 0.0f, 0.0f, true, &assist);
            vals[CROSS] = 1.0f;
            Report r_shake = make_gamepad_report(vals, jc, true, flat_accel, zero_gyro, 0.016f,
                                                 1162, sx, pulse, true, 0.0f, 0.0f, true, &assist);
            CHECK(r_shake.sensors[1] != SIXAXIS_JUMP_SENSOR_Y);
        }

        // Toggle R2 steering state machine
        {
            Config tc = defaults();
            SixaxisState sx{};
            MotionPulse pulse{};
            RollingAssistState assist{};
            std::array<float, ACTION_COUNT> vals{};
            const uint16_t r2_bit = static_cast<uint16_t>(1u << R2);

            // With toggle disabled, releasing R2 immediately clears R2
            tc.toggle_steer_rolling = false;
            vals[R2] = 1.0f;
            Report r_hold = make_gamepad_report(vals, tc, false, flat_accel, zero_gyro, 0.016f,
                                                2000, sx, pulse, false, 0.0f, 0.0f, true, &assist);
            CHECK(r_hold.r2 == 255 && (r_hold.buttons & r2_bit) != 0);
            vals[R2] = 0.0f;
            Report r_rel = make_gamepad_report(vals, tc, false, flat_accel, zero_gyro, 0.016f,
                                               2016, sx, pulse, false, 0.0f, 0.0f, true, &assist);
            CHECK(r_rel.r2 == 0 && (r_rel.buttons & r2_bit) == 0);

            // With toggle enabled:
            tc.toggle_steer_rolling = true;
            assist = {};
            // Hold R2 before entering rolling, then enter rolling with R2 already held -> must NOT latch
            vals[R2] = 1.0f;
            make_gamepad_report(vals, tc, false, flat_accel, zero_gyro, 0.016f,
                                2024, sx, pulse, false, 0.0f, 0.0f, false, &assist);
            make_gamepad_report(vals, tc, false, flat_accel, zero_gyro, 0.016f,
                                2032, sx, pulse, false, 0.0f, 0.0f, true, &assist);
            vals[R2] = 0.0f;
            Report r_no_latch = make_gamepad_report(vals, tc, false, flat_accel, zero_gyro, 0.016f,
                                                    2048, sx, pulse, false, 0.0f, 0.0f, true, &assist);
            CHECK(r_no_latch.r2 == 0 && (r_no_latch.buttons & r2_bit) == 0);

            // First press latches ON and stays ON after release
            vals[R2] = 1.0f;
            Report r_t1 = make_gamepad_report(vals, tc, false, flat_accel, zero_gyro, 0.016f,
                                              2064, sx, pulse, false, 0.0f, 0.0f, true, &assist);
            CHECK(r_t1.r2 == 255 && (r_t1.buttons & r2_bit) != 0);
            vals[R2] = 0.0f;
            Report r_t1_rel = make_gamepad_report(vals, tc, false, flat_accel, zero_gyro, 0.016f,
                                                  2080, sx, pulse, false, 0.0f, 0.0f, true, &assist);
            CHECK(r_t1_rel.r2 == 255 && (r_t1_rel.buttons & r2_bit) != 0);

            // Second press immediately turns OFF even while physical R2 stays held
            vals[R2] = 1.0f;
            Report r_t2 = make_gamepad_report(vals, tc, false, flat_accel, zero_gyro, 0.016f,
                                              2096, sx, pulse, false, 0.0f, 0.0f, true, &assist);
            CHECK(r_t2.r2 == 0 && (r_t2.buttons & r2_bit) == 0);
            Report r_t2_hold = make_gamepad_report(vals, tc, false, flat_accel, zero_gyro, 0.016f,
                                                   2112, sx, pulse, false, 0.0f, 0.0f, true, &assist);
            CHECK(r_t2_hold.r2 == 0 && (r_t2_hold.buttons & r2_bit) == 0);

            // Lift R2, then third press latches ON again; leaving rolling resets to OFF
            vals[R2] = 0.0f;
            make_gamepad_report(vals, tc, false, flat_accel, zero_gyro, 0.016f,
                                2128, sx, pulse, false, 0.0f, 0.0f, true, &assist);
            vals[R2] = 1.0f;
            make_gamepad_report(vals, tc, false, flat_accel, zero_gyro, 0.016f,
                                2144, sx, pulse, false, 0.0f, 0.0f, true, &assist);
            vals[R2] = 0.0f;
            Report r_t3 = make_gamepad_report(vals, tc, false, flat_accel, zero_gyro, 0.016f,
                                              2160, sx, pulse, false, 0.0f, 0.0f, true, &assist);
            CHECK(r_t3.r2 == 255);
            Report r_exit = make_gamepad_report(vals, tc, false, flat_accel, zero_gyro, 0.016f,
                                                2176, sx, pulse, false, 0.0f, 0.0f, false, &assist);
            CHECK(r_exit.r2 == 0);
            Report r_reenter = make_gamepad_report(vals, tc, false, flat_accel, zero_gyro, 0.016f,
                                                   2192, sx, pulse, false, 0.0f, 0.0f, true, &assist);
            CHECK(r_reenter.r2 == 0);
        }

        // Keyboard/mouse path also supports Cross jump and R2 toggle while rolling
        {
            Config kc = defaults();
            kc.toggle_steer_rolling = true;
            SixaxisState sx{};
            MotionPulse pulse{};
            RollingAssistState assist{};
            std::array<float, ACTION_COUNT> vals{};
            vals[R2] = 1.0f;
            vals[CROSS] = 1.0f;
            Report r_kb = make_keyboard_mouse_report(vals, 0.0f, 0.0f, kc, 0.016f, 3000,
                                                     sx, pulse, true, HostMotion{}, false, 0, 0,
                                                     true, &assist);
            CHECK(r_kb.r2 == 255 && r_kb.sensors[1] == SIXAXIS_JUMP_SENSOR_Y);
            vals[R2] = 0.0f;
            vals[CROSS] = 0.0f;
            Report r_kb_rel = make_keyboard_mouse_report(vals, 0.0f, 0.0f, kc, 0.016f, 3100,
                                                         sx, pulse, true, HostMotion{}, false, 0, 0,
                                                         true, &assist);
            CHECK(r_kb_rel.r2 == 255 && r_kb_rel.sensors[1] == SIXAXIS_REST_SENSOR_Y);
        }

        // Ergonomic resting pitch (nose-down / nose-up) stays neutral on sensors[2] during rolling
        {
            const std::array<float, 3> zero_g{0.0f, 0.0f, 0.0f};
            constexpr float deg2rad = 3.14159265f / 180.0f;
            for (MotionMode m : {MotionMode::Auto, MotionMode::Sensors}) {
                for (float deg : {25.0f, 45.0f, -25.0f, -45.0f}) {
                    Config ec = defaults();
                    ec.motion = m;
                    SixaxisState sx{};
                    MotionPulse pulse{};
                    RollingAssistState assist{};
                    std::array<float, ACTION_COUNT> vals{};
                    const float rad = deg * deg2rad;
                    const std::array<float, 3> rest_a{
                        0.0f, 9.80665f * std::cos(rad), 9.80665f * std::sin(rad)};
                    Report rep{};
                    for (int i = 0; i < 30; ++i) {
                        rep = make_gamepad_report(vals, ec, true, rest_a, zero_g, 0.016f,
                                                  4000 + static_cast<uint64_t>(i) * 16, sx, pulse,
                                                  false, 0.0f, 0.0f, true, &assist);
                    }
                    CHECK(rep.sensors[2] == 512 && rep.sensors[1] == SIXAXIS_REST_SENSOR_Y);

                    // Small +-10 deg pitch wobble stays inside the rolling Z deadzone
                    const float wob_rad = (deg + (deg >= 0.0f ? 10.0f : -10.0f)) * deg2rad;
                    const std::array<float, 3> wob_a{
                        0.0f, 9.80665f * std::cos(wob_rad), 9.80665f * std::sin(wob_rad)};
                    Report rep_wob = make_gamepad_report(vals, ec, true, wob_a, zero_g, 0.016f,
                                                         4500, sx, pulse, false, 0.0f, 0.0f,
                                                         true, &assist);
                    CHECK(rep_wob.sensors[2] == 512);
                }
            }

            // Deliberate +25 deg forward/back pitch beyond 35 deg rest moves sensors[2] cleanly
            {
                Config pc = defaults();
                pc.motion = MotionMode::Sensors;
                SixaxisState sx{};
                MotionPulse pulse{};
                RollingAssistState assist{};
                std::array<float, ACTION_COUNT> vals{};
                const float rest35 = 35.0f * deg2rad;
                const std::array<float, 3> rest_a{
                    0.0f, 9.80665f * std::cos(rest35), 9.80665f * std::sin(rest35)};
                for (int i = 0; i < 30; ++i) {
                    make_gamepad_report(vals, pc, true, rest_a, zero_g, 0.016f,
                                        5000 + static_cast<uint64_t>(i) * 16, sx, pulse,
                                        false, 0.0f, 0.0f, true, &assist);
                }
                const float fwd60 = 60.0f * deg2rad;
                const std::array<float, 3> fwd_a{
                    0.0f, 9.80665f * std::cos(fwd60), 9.80665f * std::sin(fwd60)};
                Report r_fwd{};
                for (int i = 0; i < 20; ++i) {
                    r_fwd = make_gamepad_report(vals, pc, true, fwd_a, zero_g, 0.016f,
                                                5500 + static_cast<uint64_t>(i) * 16, sx, pulse,
                                                false, 0.0f, 0.0f, true, &assist);
                }
                CHECK(r_fwd.sensors[2] < 512);

                const float back10 = 10.0f * deg2rad;
                const std::array<float, 3> back_a{
                    0.0f, 9.80665f * std::cos(back10), 9.80665f * std::sin(back10)};
                Report r_back{};
                for (int i = 0; i < 20; ++i) {
                    r_back = make_gamepad_report(vals, pc, true, back_a, zero_g, 0.016f,
                                                 6000 + static_cast<uint64_t>(i) * 16, sx, pulse,
                                                 false, 0.0f, 0.0f, true, &assist);
                }
                CHECK(r_back.sensors[2] > 512);
            }

            // Hybrid mode: right stick Y drives sensors[2] immediately while physical pad rests at 35 deg
            {
                Config hc = defaults();
                hc.motion = MotionMode::Auto;
                SixaxisState sx{};
                MotionPulse pulse{};
                RollingAssistState assist{};
                std::array<float, ACTION_COUNT> vals{};
                const float rest35 = 35.0f * deg2rad;
                const std::array<float, 3> rest_a{
                    0.0f, 9.80665f * std::cos(rest35), 9.80665f * std::sin(rest35)};
                for (int i = 0; i < 30; ++i) {
                    make_gamepad_report(vals, hc, true, rest_a, zero_g, 0.016f,
                                        7000 + static_cast<uint64_t>(i) * 16, sx, pulse,
                                        false, 0.0f, 0.0f, true, &assist);
                }
                vals[R_UP] = 1.0f;
                Report r_up{};
                for (int i = 0; i < 20; ++i) {
                    r_up = make_gamepad_report(vals, hc, true, rest_a, zero_g, 0.016f,
                                               7500 + static_cast<uint64_t>(i) * 16, sx, pulse,
                                               false, 0.0f, 0.0f, true, &assist);
                }
                CHECK(r_up.sensors[2] < 512);
                vals[R_UP] = 0.0f;
                vals[R_DOWN] = 1.0f;
                Report r_down{};
                for (int i = 0; i < 30; ++i) {
                    r_down = make_gamepad_report(vals, hc, true, rest_a, zero_g, 0.016f,
                                                 8000 + static_cast<uint64_t>(i) * 16, sx, pulse,
                                                 false, 0.0f, 0.0f, true, &assist);
                }
                CHECK(r_down.sensors[2] > 512);
            }
        }
    }

    {
        // Dynamic catalog mod toggles and seen IDs round-trip.
        Config mc = defaults();
        CHECK(mc.white_naga && mc.extra_players && mc.seen_mod_ids.empty());
        const auto tmp = std::filesystem::temp_directory_path() / ("bakugan-mods-cfg-" + std::to_string(GetCurrentProcessId()) + ".ini");
        mc.white_naga = false;
        mc.extra_players = false;
        mc.seen_mod_ids = L"anime_cards,hd_bonus";
        CHECK(save(mc, tmp.wstring()));
        Config loaded;
        CHECK(load(loaded, tmp.wstring(), nullptr, false));
        CHECK(!loaded.white_naga && !loaded.extra_players && loaded.seen_mod_ids == L"anime_cards,hd_bonus");
        // Run this fixture beside the unpacked release to exercise both offline packs.
        const auto profile = tmp.parent_path() / tmp.stem();
        const auto ini = (profile / "player.ini").wstring();
        if (!pal_pack(profile.wstring(), "white_naga").empty() || !pal_pack(profile.wstring(), "extra_players").empty()) {
            for (unsigned mask = 0; mask < 4; ++mask) {
                loaded.white_naga = (mask & 1) != 0;
                loaded.extra_players = (mask & 2) != 0;
                apply_environment(loaded, ini, true);
                wchar_t flag[2]{};
                CHECK(GetEnvironmentVariableW(L"PS3_MOD_NAGA", flag, 2) == 1);
                CHECK(flag[0] == (loaded.white_naga ? L'1' : L'0'));
                CHECK((GetEnvironmentVariableW(L"PS3_MOD_NAGA_DIR", nullptr, 0) > 0) == loaded.white_naga);
                CHECK((GetEnvironmentVariableW(L"PS3_EXTRA_PLAYERS", nullptr, 0) > 0) == loaded.extra_players);
            }
            apply_environment(loaded, ini, false);
            CHECK(!GetEnvironmentVariableW(L"PS3_MOD_NAGA_DIR", nullptr, 0));
            CHECK(!GetEnvironmentVariableW(L"PS3_EXTRA_PLAYERS", nullptr, 0));
            std::puts("Bundled mods: four PAL combinations and NTSC-U exclusion checked");
        }
        std::error_code ec;
        std::filesystem::remove(tmp, ec);
    }

    std::printf("Player config / input model: %s (%d failures)\n", failures ? "FAIL" : "PASS", failures);
    return failures ? 1 : 0;
}
