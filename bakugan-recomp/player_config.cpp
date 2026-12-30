#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <SDL3/SDL.h>
#include "player_config.h"
#include "bundled_mods.h"
#include <filesystem>
#include <fstream>
#include <algorithm>
#include <cwchar>
#include <cmath>
#include <cstring>

namespace player {
const wchar_t *action_name(int a, bool english) {
    static const wchar_t *names[ACTION_COUNT] = {L"Select",
                                                 L"L3",
                                                 L"R3",
                                                 L"Start",
                                                 L"D-pad arriba",
                                                 L"D-pad derecha",
                                                 L"D-pad abajo",
                                                 L"D-pad izquierda",
                                                 L"L2",
                                                 L"R2",
                                                 L"L1",
                                                 L"R1",
                                                 L"Triángulo",
                                                 L"Círculo",
                                                 L"Cruz",
                                                 L"Cuadrado",
                                                 L"Impulso Sixaxis",
                                                 L"Stick L arriba",
                                                 L"Stick L derecha",
                                                 L"Stick L abajo",
                                                 L"Stick L izquierda",
                                                 L"Stick R arriba",
                                                 L"Stick R derecha",
                                                 L"Stick R abajo",
                                                 L"Stick R izquierda"};
    static const wchar_t *names_en[ACTION_COUNT] = {L"Select",
                                                    L"L3",
                                                    L"R3",
                                                    L"Start",
                                                    L"D-pad up",
                                                    L"D-pad right",
                                                    L"D-pad down",
                                                    L"D-pad left",
                                                    L"L2",
                                                    L"R2",
                                                    L"L1",
                                                    L"R1",
                                                    L"Triangle",
                                                    L"Circle",
                                                    L"Cross",
                                                    L"Square",
                                                    L"Sixaxis throw",
                                                    L"Left stick up",
                                                    L"Left stick right",
                                                    L"Left stick down",
                                                    L"Left stick left",
                                                    L"Right stick up",
                                                    L"Right stick right",
                                                    L"Right stick down",
                                                    L"Right stick left"};
    return a >= 0 && a < ACTION_COUNT ? (english ? names_en : names)[a] : L"";
}
Config defaults() {
    Config c;
    const int keys[ACTION_COUNT] = {
        VK_TAB, '3', 'R', 'P', VK_UP, VK_RIGHT, VK_DOWN, VK_LEFT, 'Q', 'E', KEY_PREVIOUS, KEY_NEXT, 'T',
        'C',    'X', 'Z', 'F', 'W', 'D', 'S', 'A', 'I', 'L', 'K', 'J'};
    for (int a = 0; a < ACTION_COUNT; ++a)
        c.keyboard[a] = {BindingKind::Key, keys[a]};
    return c;
}

const BindingMap &default_gamepad_bindings() {
    // Xbox and Generic use A/B/X/Y by position. Switch B/A/Y/X use the same SDL positions.
    static constexpr BindingMap bindings{{
        {BindingKind::Button, SDL_GAMEPAD_BUTTON_BACK},
        {BindingKind::Button, SDL_GAMEPAD_BUTTON_LEFT_STICK},
        {BindingKind::Button, SDL_GAMEPAD_BUTTON_RIGHT_STICK},
        {BindingKind::Button, SDL_GAMEPAD_BUTTON_START},
        {BindingKind::Button, SDL_GAMEPAD_BUTTON_DPAD_UP},
        {BindingKind::Button, SDL_GAMEPAD_BUTTON_DPAD_RIGHT},
        {BindingKind::Button, SDL_GAMEPAD_BUTTON_DPAD_DOWN},
        {BindingKind::Button, SDL_GAMEPAD_BUTTON_DPAD_LEFT},
        {BindingKind::AxisPositive, SDL_GAMEPAD_AXIS_LEFT_TRIGGER},
        {BindingKind::AxisPositive, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER},
        {BindingKind::Button, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER},
        {BindingKind::Button, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER},
        {BindingKind::Button, SDL_GAMEPAD_BUTTON_NORTH},
        {BindingKind::Button, SDL_GAMEPAD_BUTTON_EAST},
        {BindingKind::Button, SDL_GAMEPAD_BUTTON_SOUTH},
        {BindingKind::Button, SDL_GAMEPAD_BUTTON_WEST},
        {BindingKind::Button, SDL_GAMEPAD_BUTTON_RIGHT_STICK},
        {BindingKind::AxisNegative, SDL_GAMEPAD_AXIS_LEFTY},
        {BindingKind::AxisPositive, SDL_GAMEPAD_AXIS_LEFTX},
        {BindingKind::AxisPositive, SDL_GAMEPAD_AXIS_LEFTY},
        {BindingKind::AxisNegative, SDL_GAMEPAD_AXIS_LEFTX},
        {BindingKind::AxisNegative, SDL_GAMEPAD_AXIS_RIGHTY},
        {BindingKind::AxisPositive, SDL_GAMEPAD_AXIS_RIGHTX},
        {BindingKind::AxisPositive, SDL_GAMEPAD_AXIS_RIGHTY},
        {BindingKind::AxisNegative, SDL_GAMEPAD_AXIS_RIGHTX},
    }};
    return bindings;
}

static constexpr std::array<const wchar_t *, static_cast<int>(GamepadProfile::Count)> gamepad_sections{
    L"Gamepad.PlayStation", L"Gamepad.Xbox", L"Gamepad.Nintendo", L"Gamepad.Generic"};

const BindingMap &gamepad_bindings(const Config &c, GamepadProfile profile, bool use_legacy) {
    const auto &bindings = c.gamepad_profiles[static_cast<int>(profile)];
    if (bindings)
        return *bindings;
    if (use_legacy && c.legacy_gamepad)
        return *c.legacy_gamepad;
    return default_gamepad_bindings();
}
void apply_sixaxis_profile(Config &c, SixaxisProfile profile) {
    c.sixaxis_profile = profile;
    switch (profile) {
    case SixaxisProfile::Smooth:
        c.deadzone = 0.18f;
        c.gyro_sensitivity = 0.85f;
        c.gyro_deadzone = 0.07f;
        c.sixaxis_curve = 0.80f;
        c.sixaxis_smoothing = 0.75f;
        break;
    case SixaxisProfile::Standard:
        c.deadzone = 0.15f;
        c.gyro_sensitivity = 1.00f;
        c.gyro_deadzone = 0.05f;
        c.sixaxis_curve = 0.50f;
        c.sixaxis_smoothing = 0.45f;
        break;
    case SixaxisProfile::Fast:
        c.deadzone = 0.10f;
        c.gyro_sensitivity = 1.40f;
        c.gyro_deadzone = 0.03f;
        c.sixaxis_curve = 0.15f;
        c.sixaxis_smoothing = 0.15f;
        break;
    case SixaxisProfile::Custom:
        break;
    }
}
bool has_input_overrides(const Config& c) {
    const Config base = defaults();
    return c.input != base.input || c.motion != base.motion ||
           c.sixaxis_profile != base.sixaxis_profile ||
           c.sixaxis_curve != base.sixaxis_curve ||
           c.sixaxis_smoothing != base.sixaxis_smoothing ||
           c.button_prompts != base.button_prompts ||
           !c.device_guid.empty() || !c.device_serial.empty() ||
           c.mouse_look != base.mouse_look || c.mouse_left_cross != base.mouse_left_cross ||
           c.pc_controls != base.pc_controls ||
           c.toggle_steer_rolling != base.toggle_steer_rolling ||
           c.mouse_sensitivity != base.mouse_sensitivity || c.deadzone != base.deadzone ||
           c.gyro_sensitivity != base.gyro_sensitivity || c.gyro_deadzone != base.gyro_deadzone ||
           c.gyro_invert_x != base.gyro_invert_x || c.gyro_invert_y != base.gyro_invert_y ||
           c.keyboard != base.keyboard || c.legacy_gamepad.has_value() ||
           std::any_of(c.gamepad_profiles.begin(), c.gamepad_profiles.end(), [](const auto &map) {
               return map && *map != default_gamepad_bindings();
           });
}
static std::wstring trim_dir(std::wstring dir) {
    while (!dir.empty() && (dir.back() == L'\\' || dir.back() == L'/' || dir.back() == L'\r' || dir.back() == L'\n' || dir.back() == L' '))
        dir.pop_back();
    size_t start = 0;
    while (start < dir.size() && (dir[start] == L' ' || dir[start] == L'\t'))
        ++start;
    return start ? dir.substr(start) : dir;
}

static std::wstring default_standalone_root() {
    wchar_t root[32768];
    DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", root, 32768);
    if (!n || n >= 32768)
        return L"";
    return std::wstring(root, n) + L"\\BakuganRecomp";
}

static std::wstring data_dir_pointer_path() {
    const std::wstring base = default_standalone_root();
    return base.empty() ? L"" : base + L"\\data_dir.txt";
}

std::wstring data_root() {
    wchar_t root[32768];
    DWORD n = GetEnvironmentVariableW(L"RECOMPLAUNCHER_DATA", root, 32768);
    if (n && n < 32768) {
        std::wstring dir = trim_dir(std::wstring(root, n));
        if (!dir.empty())
            return dir;
    }
    const std::wstring pointer = data_dir_pointer_path();
    if (!pointer.empty()) {
        std::ifstream f(std::filesystem::path(pointer), std::ios::binary);
        if (f) {
            std::string line;
            if (std::getline(f, line) && !line.empty()) {
                int wlen = MultiByteToWideChar(CP_UTF8, 0, line.data(), (int)line.size(), nullptr, 0);
                if (wlen > 0) {
                    std::wstring wdir(wlen, L'\0');
                    MultiByteToWideChar(CP_UTF8, 0, line.data(), (int)line.size(), wdir.data(), wlen);
                    wdir = trim_dir(std::move(wdir));
                    std::error_code ec;
                    if (!wdir.empty() && std::filesystem::is_directory(wdir, ec) && !ec)
                        return wdir;
                }
            }
        }
    }
    return default_standalone_root();
}

bool save_data_root(const std::wstring &dir, std::wstring *error) {
    const std::wstring cleaned = trim_dir(dir);
    if (cleaned.empty()) {
        if (error)
            *error = L"Ruta de carpeta de datos inválida";
        return false;
    }
    const std::wstring pointer = data_dir_pointer_path();
    if (pointer.empty()) {
        if (error)
            *error = L"No se pudo resolver LOCALAPPDATA";
        return false;
    }
    std::error_code ec;
    std::filesystem::create_directories(std::filesystem::path(pointer).parent_path(), ec);
    std::filesystem::create_directories(cleaned, ec);
    if (ec) {
        if (error)
            *error = L"No se pudo crear la carpeta de datos";
        return false;
    }
    const std::wstring def = trim_dir(default_standalone_root());
    if (!def.empty() && _wcsicmp(cleaned.c_str(), def.c_str()) == 0) {
        std::filesystem::remove(pointer, ec);
        return true;
    }
    int len = WideCharToMultiByte(CP_UTF8, 0, cleaned.data(), (int)cleaned.size(), nullptr, 0, nullptr, nullptr);
    if (len <= 0) {
        if (error)
            *error = L"No se pudo codificar la ruta";
        return false;
    }
    std::string utf8(len, '\0');
    WideCharToMultiByte(CP_UTF8, 0, cleaned.data(), (int)cleaned.size(), utf8.data(), len, nullptr, nullptr);
    std::ofstream out(std::filesystem::path(pointer), std::ios::binary | std::ios::trunc);
    out.write(utf8.data(), (std::streamsize)utf8.size());
    out.write("\n", 1);
    out.close();
    if (!out && error)
        *error = L"No se pudo guardar data_dir.txt";
    return static_cast<bool>(out);
}

std::wstring config_path() {
    const std::wstring root = data_root();
    return root.empty() ? L"" : root + L"\\player.ini";
}
static std::wstring get(const wchar_t *section, const wchar_t *key, const std::wstring &fallback,
                        const std::wstring &path) {
    wchar_t value[1024];
    DWORD n = GetPrivateProfileStringW(section, key, fallback.c_str(), value, 1024, path.c_str());
    return n < 1023 ? std::wstring(value, n) : fallback;
}
static float number(const std::wstring &s, float fallback, float lo, float hi) {
    wchar_t *end = nullptr;
    float v = wcstof(s.c_str(), &end);
    return end && end != s.c_str() && !*end && std::isfinite(v) ? std::clamp(v, lo, hi) : fallback;
}
static std::wstring choose(const std::wstring &s, std::initializer_list<const wchar_t *> values,
                           const std::wstring &fallback) {
    for (auto v : values)
        if (s == v)
            return s;
    return fallback;
}
static std::wstring ascii_lower(std::wstring s) {
    for (auto &ch : s)
        ch = (wchar_t)towlower(ch);
    return s;
}
static std::wstring sanitize_code(const std::wstring &raw, const std::wstring &fallback,
                                  bool allow_extra) {
    const std::wstring s = ascii_lower(raw);
    if (s.empty() || s.size() > 48)
        return fallback;
    for (wchar_t c : s) {
        const bool ok = (c >= L'a' && c <= L'z') || (c >= L'0' && c <= L'9') || c == L'-' ||
                        (allow_extra && (c == L'_' || c == L':' || c == L'.'));
        if (!ok)
            return fallback;
    }
    return s;
}
static std::wstring sanitize_id_list(const std::wstring &raw) {
    std::wstring out;
    size_t start = 0;
    while (start <= raw.size()) {
        const size_t comma = raw.find(L',', start);
        std::wstring item = ascii_lower(raw.substr(start, comma == std::wstring::npos
                                                               ? std::wstring::npos
                                                               : comma - start));
        const auto begin = item.find_first_not_of(L" \t");
        const auto end = item.find_last_not_of(L" \t");
        item = begin == std::wstring::npos ? L"" : item.substr(begin, end - begin + 1);
        if (!item.empty() && sanitize_code(item, L"", true) == item) {
            if (!out.empty())
                out += L',';
            out += item;
        }
        if (comma == std::wstring::npos)
            break;
        start = comma + 1;
    }
    return out;
}
std::wstring binding_text(Binding b) {
    static const wchar_t *prefix[] = {L"none", L"key", L"mouse", L"button", L"axis+", L"axis-"};
    return std::wstring(prefix[(int)b.kind]) + L":" + std::to_wstring(b.code);
}
bool parse_binding(const std::wstring &s, Binding &out) {
    auto at = s.find(L':');
    if (at == std::wstring::npos)
        return false;
    std::wstring kind = s.substr(0, at);
    wchar_t *end = nullptr;
    long code = wcstol(s.c_str() + at + 1, &end, 10);
    if (end == s.c_str() + at + 1 || *end)
        return false;
    static const wchar_t *names[] = {L"none", L"key", L"mouse", L"button", L"axis+", L"axis-"};
    for (int i = 0; i < 6; ++i)
        if (kind == names[i]) {
            int max = i == 0   ? 0
                      : i == 1 ? 255
                      : i == 2 ? 5
                      : i == 3 ? SDL_GAMEPAD_BUTTON_COUNT - 1
                               : SDL_GAMEPAD_AXIS_COUNT - 1;
            if (code < 0 || code > max)
                return false;
            out = {(BindingKind)i, (int)code};
            return true;
        }
    return false;
}
static bool write_binding_map(const wchar_t *name, const BindingMap &map, const std::wstring &path,
                              std::wstring section = {}) {
    for (int i = 0; i < ACTION_COUNT; ++i) {
        section += std::to_wstring(i) + L"=" + binding_text(map[i]);
        section.push_back(L'\0');
    }
    return WritePrivateProfileSectionW(name, section.c_str(), path.c_str()) != FALSE;
}

static bool write_keyboard_map(const Config &c, const std::wstring &path) {
    // Commit the bindings and their version together, leaving other INI sections alone.
    return write_binding_map(L"Keyboard", c.keyboard, path,
                             L"keymap_version=" + std::to_wstring(c.keymap_version) + L'\0');
}

static std::optional<BindingMap> load_gamepad_map(const wchar_t *section, const std::wstring &path) {
    BindingMap map = default_gamepad_bindings();
    bool found = false;
    for (int i = 0; i < ACTION_COUNT; ++i) {
        const auto key = std::to_wstring(i);
        if (parse_binding(get(section, key.c_str(), L"", path), map[i]))
            found = true;
    }
    return found ? std::optional{map} : std::nullopt;
}

static int read_keymap_version(const std::wstring &path) {
    const auto value = get(L"Keyboard", L"keymap_version", L"", path);
    wchar_t *end = nullptr;
    const auto version = wcstol(value.c_str(), &end, 10);
    return *end == L'\0' && version > 0 ? static_cast<int>(version) : 0;
}

static bool initialize_ini(const std::wstring &path) {
    // RecompLauncher edits UTF-8 INIs. The standalone Win32 profile uses UTF-16.
    std::ofstream file(std::filesystem::path(path), std::ios::binary | std::ios::trunc);
    if (GetEnvironmentVariableW(L"RECOMPLAUNCHER_DATA", nullptr, 0) == 0)
        file.write("\xff\xfe", 2);
    file.close();
    return static_cast<bool>(file);
}

static bool replace_legacy_ini(const Config &clean, const std::wstring &path) {
    const auto parent = std::filesystem::absolute(std::filesystem::path(path)).parent_path();
    wchar_t temp[MAX_PATH]{};
    if (!GetTempFileNameW(parent.c_str(), L"bpi", 0, temp))
        return false;

    // Publish the version only with a complete file on the same volume.
    bool ok = initialize_ini(temp) && save(clean, temp);
    if (ok) {
        WritePrivateProfileStringW(nullptr, nullptr, nullptr, temp);
        ok = MoveFileExW(temp, path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != FALSE;
    }
    if (!ok)
        DeleteFileW(temp);
    return ok;
}

static bool upgrade_ini(const Config &clean, const std::wstring &path) {
    HANDLE lock = CreateMutexW(nullptr, FALSE, L"Local\\BakuganRecomp.PlayerIniUpgrade");
    if (!lock)
        return false;
    const DWORD acquired = WaitForSingleObject(lock, 5000);
    bool ok = false;
    if (acquired == WAIT_OBJECT_0 || acquired == WAIT_ABANDONED) {
        // Another launcher or game may have finished while this process waited.
        ok = read_keymap_version(path) >= KEYMAP_VERSION || replace_legacy_ini(clean, path);
        ReleaseMutex(lock);
    }
    CloseHandle(lock);
    return ok;
}

bool load(Config &c, const std::wstring &path, std::wstring *error, bool migrate) {
    c = defaults();
    if (path.empty() || !std::filesystem::exists(path))
        return true;
    if (migrate && read_keymap_version(path) < KEYMAP_VERSION && !upgrade_ini(c, path)) {
        if (error)
            *error = L"No se pudo actualizar player.ini";
        return false;
    }
    c.keymap_version = read_keymap_version(path);
    if (get(L"Player", L"Version", L"1", path) != L"1") {
        if (error)
            *error = L"Versión de configuración desconocida";
        return false;
    }
    c.render_resolution = choose(get(L"Graphics", L"RenderResolution", c.render_resolution, path),
                                 {L"720p", L"1080p", L"1440p", L"2160p"}, c.render_resolution);
    const auto legacy_mode = get(L"Graphics", L"Window", c.display_mode, path);
    c.display_mode = choose(get(L"Graphics", L"display_mode", legacy_mode, path),
                            {L"windowed", L"borderless", L"fullscreen"}, c.display_mode);
    c.frame_gen = choose(get(L"Graphics", L"frame_gen", c.frame_gen, path),
                         {bakugan::FRAME_GEN_OFF, bakugan::FRAME_GEN_FSR3}, c.frame_gen);
    auto first_set = [&](const wchar_t *k1, const wchar_t *k2, const std::wstring &fb) {
        std::wstring v = get(L"Graphics", k1, L"", path);
        if (v.empty() && k2)
            v = get(L"Graphics", k2, L"", path);
        return v.empty() ? fb : v;
    };
    auto lower_ws = [](std::wstring s) {
        for (auto &ch : s)
            ch = (wchar_t)towlower(ch);
        return s;
    };
    std::wstring aa_raw = lower_ws(first_set(L"AAMode", L"aa_mode", c.aa_mode));
    if (aa_raw == L"off" || aa_raw == L"0")
        c.aa_mode = L"off";
    else
        c.aa_mode = L"smaa";
    c.language = sanitize_code(get(L"Player", L"Language", c.language, path), L"auto", false);
    c.ui_language = sanitize_code(get(L"Player", L"LauncherLanguage", c.ui_language, path),
                                  L"auto", false);
    c.launcher_theme = sanitize_code(get(L"Launcher", L"Theme", c.launcher_theme, path),
                                     L"default", true);
    c.disabled_plugins = sanitize_id_list(get(L"Plugins", L"Disabled", L"", path));
    std::wstring aniso_raw = lower_ws(first_set(L"Anisotropy", L"anisotropic", L"16"));
    int a = 16;
    if (aniso_raw == L"off")
        a = 1;
    else if (aniso_raw == L"4x")
        a = 4;
    else if (aniso_raw == L"8x")
        a = 8;
    else if (aniso_raw == L"16x")
        a = 16;
    else
        a = (int)number(aniso_raw, 16, 1, 16);
    c.aniso = (a == 1 || a == 2 || a == 4 || a == 8 || a == 16) ? a : 16;
    std::wstring lod_raw = lower_ws(first_set(L"LodBias", L"lod_bias", L"0"));
    c.lod_bias = choose(lod_raw, {L"0", L"-0.25", L"-0.5", L"-1"}, L"0");
    std::wstring grade_raw = lower_ws(first_set(L"Grade", L"grade", L"off"));
    c.grade = choose(grade_raw, {L"off", L"vivid", L"anime"}, L"off");
    c.hd_textures = first_set(L"HDTextures", L"hd_textures", L"1") != L"0";
    c.ds_music = get(L"Audio", L"DsMusic", L"0", path) == L"1";
    c.online_multiplayer = get(L"Mods", L"OnlineMultiplayer", L"0", path) == L"1";
    c.white_naga = get(L"Mods", L"WhiteNaga", L"1", path) == L"1";
    const auto style = get(L"Mods", L"CardStyle", L"0", path);
    c.card_style = style == L"1" ? 1 : style == L"2" ? 2 : 0;
    c.extra_players = get(L"Mods", L"ExtraPlayers", L"1", path) == L"1";
    c.female_mc = get(L"Mods", L"FemaleMC", L"0", path) == L"1";
    c.seen_mod_ids = get(L"Mods", L"SeenCatalogIds", L"", path);
    c.skip_intro = get(L"Player", L"SkipIntro", L"0", path) == L"1";
    c.game_path = get(L"Game", L"Path", L"", path);
    c.challenge_mode = choose(lower_ws(get(L"Gameplay", L"ChallengeMode", L"normal", path)),
                              {L"normal", L"hard", L"nuzlocke", L"randomlock"}, L"normal");
    {
        const std::wstring seed_s = get(L"Gameplay", L"ChallengeSeed", L"0", path);
        wchar_t *end = nullptr;
        unsigned long sv = wcstoul(seed_s.c_str(), &end, 10);
        c.challenge_seed = (end && end != seed_s.c_str() && !*end) ? static_cast<uint32_t>(sv) : 0u;
    }
    c.input = (InputMode)(int)number(get(L"Input", L"Mode", L"0", path), 0, 0, 2);
    c.motion = (MotionMode)(int)number(get(L"Input", L"Motion", L"0", path), 0, 0, 2);
    const auto profile = static_cast<SixaxisProfile>(static_cast<int>(
        number(get(L"Input", L"SixaxisProfile", L"", path), static_cast<float>(c.sixaxis_profile), 0, 3)));
    apply_sixaxis_profile(c, profile);
    const auto input_number = [&](const wchar_t *key, float fallback, float minimum, float maximum) {
        return number(get(L"Input", key, L"", path), fallback, minimum, maximum);
    };
    c.deadzone = input_number(L"Deadzone", c.deadzone, 0.02f, 0.5f);
    c.mouse_sensitivity = number(get(L"Input", L"MouseSensitivity", L"0.5", path), 0.5f, 0.05f, 2);
    c.mouse_look = get(L"Input", L"MouseLook", L"1", path) != L"0";
    c.mouse_left_cross = get(L"Input", L"MouseLeftCross", L"1", path) != L"0";
    c.pc_controls = get(L"Input", L"PcControls", L"0", path) == L"1";
    c.toggle_steer_rolling = get(L"Input", L"ToggleSteerRolling", L"0", path) == L"1";
    c.gyro_sensitivity = input_number(L"GyroSensitivity", c.gyro_sensitivity, 0.1f, 5.0f);
    c.gyro_deadzone = input_number(L"GyroDeadzone", c.gyro_deadzone, 0.0f, 0.5f);
    c.sixaxis_curve = input_number(L"SixaxisCurve", c.sixaxis_curve, 0.0f, 1.0f);
    c.sixaxis_smoothing = input_number(L"SixaxisSmoothing", c.sixaxis_smoothing, 0.0f, 1.0f);
    c.gyro_invert_x = get(L"Input", L"GyroInvertX", L"0", path) != L"0";
    c.gyro_invert_y = get(L"Input", L"GyroInvertY", L"0", path) != L"0";
    c.button_prompts = normalize_button_prompts(
        get(L"Input", L"button_prompts", c.button_prompts, path), L"auto");
    auto guid = get(L"Input", L"GUID", L"", path);
    auto serial = get(L"Input", L"Serial", L"", path);
    c.device_guid.assign(guid.begin(), guid.end());
    c.device_serial.assign(serial.begin(), serial.end());
    for (int i = 0; i < ACTION_COUNT; ++i) {
        auto key = std::to_wstring(i);
        Binding b;
        if (parse_binding(get(L"Keyboard", key.c_str(), binding_text(c.keyboard[i]), path), b))
            c.keyboard[i] = b;
    }
    c.legacy_gamepad = load_gamepad_map(L"Gamepad", path);
    if (c.legacy_gamepad == default_gamepad_bindings())
        c.legacy_gamepad.reset();
    for (size_t i = 0; i < gamepad_sections.size(); ++i)
        c.gamepad_profiles[i] = load_gamepad_map(gamepad_sections[i], path);
    return true;
}
bool save(const Config &c, const std::wstring &path, std::wstring *error) {
    if (path.empty()) {
        if (error)
            *error = L"No se pudo resolver la carpeta de ajustes";
        return false;
    }
    std::error_code ec;
    std::filesystem::create_directories(std::filesystem::path(path).parent_path(), ec);
    if (ec) {
        if (error)
            *error = L"No se pudo crear la carpeta de ajustes";
        return false;
    }
    if (!std::filesystem::exists(path) && !initialize_ini(path)) {
        if (error)
            *error = L"No se pudo crear player.ini";
        return false;
    }
    bool ok = true;
    auto put = [&](const wchar_t *section, const wchar_t *key, const std::wstring &value) {
        if (!WritePrivateProfileStringW(section, key, value.c_str(), path.c_str()))
            ok = false;
    };
    put(L"Player", L"Version", L"1");
    put(L"Player", L"Language", c.language);
    put(L"Player", L"LauncherLanguage", c.ui_language);
    put(L"Launcher", L"Theme", c.launcher_theme);
    if (!c.disabled_plugins.empty())
        put(L"Plugins", L"Disabled", c.disabled_plugins);
    put(L"Player", L"SkipIntro", c.skip_intro ? L"1" : L"0");
    if (!c.game_path.empty())
        put(L"Game", L"Path", c.game_path);
    put(L"Gameplay", L"ChallengeMode", c.challenge_mode);
    put(L"Gameplay", L"ChallengeSeed", std::to_wstring(c.challenge_seed));
    put(L"Graphics", L"RenderResolution", c.render_resolution);
    put(L"Graphics", L"FPS", L"" PS3_DEFAULT_FPS_CAP);
    put(L"Graphics", L"display_mode", c.display_mode);
    put(L"Graphics", L"frame_gen", c.frame_gen);
    put(L"Graphics", L"AAMode", c.aa_mode);
    put(L"Graphics", L"Anisotropy", std::to_wstring(c.aniso));
    put(L"Graphics", L"LodBias", c.lod_bias);
    put(L"Graphics", L"Grade", c.grade);
    put(L"Graphics", L"HDTextures", c.hd_textures ? L"1" : L"0");
    put(L"Audio", L"DsMusic", c.ds_music ? L"1" : L"0");
    put(L"Mods", L"OnlineMultiplayer", c.online_multiplayer ? L"1" : L"0");
    put(L"Mods", L"WhiteNaga", c.white_naga ? L"1" : L"0");
    put(L"Mods", L"CardStyle", std::to_wstring(c.card_style));
    put(L"Mods", L"ExtraPlayers", c.extra_players ? L"1" : L"0");
    put(L"Mods", L"FemaleMC", c.female_mc ? L"1" : L"0");
    if (!c.seen_mod_ids.empty())
        put(L"Mods", L"SeenCatalogIds", c.seen_mod_ids);
    put(L"Input", L"Mode", std::to_wstring((int)c.input));
    put(L"Input", L"Motion", std::to_wstring((int)c.motion));
    put(L"Input", L"SixaxisProfile", std::to_wstring((int)c.sixaxis_profile));
    put(L"Input", L"GUID", std::wstring(c.device_guid.begin(), c.device_guid.end()));
    put(L"Input", L"Serial", std::wstring(c.device_serial.begin(), c.device_serial.end()));
    put(L"Input", L"Deadzone", std::to_wstring(c.deadzone));
    put(L"Input", L"MouseSensitivity", std::to_wstring(c.mouse_sensitivity));
    put(L"Input", L"MouseLook", c.mouse_look ? L"1" : L"0");
    put(L"Input", L"MouseLeftCross", c.mouse_left_cross ? L"1" : L"0");
    put(L"Input", L"PcControls", c.pc_controls ? L"1" : L"0");
    put(L"Input", L"ToggleSteerRolling", c.toggle_steer_rolling ? L"1" : L"0");
    put(L"Input", L"GyroSensitivity", std::to_wstring(c.gyro_sensitivity));
    put(L"Input", L"GyroDeadzone", std::to_wstring(c.gyro_deadzone));
    put(L"Input", L"SixaxisCurve", std::to_wstring(c.sixaxis_curve));
    put(L"Input", L"SixaxisSmoothing", std::to_wstring(c.sixaxis_smoothing));
    put(L"Input", L"GyroInvertX", c.gyro_invert_x ? L"1" : L"0");
    put(L"Input", L"GyroInvertY", c.gyro_invert_y ? L"1" : L"0");
    put(L"Input", L"button_prompts", normalize_button_prompts(c.button_prompts, L"auto"));
    if (c.legacy_gamepad) {
        for (int i = 0; i < ACTION_COUNT; ++i) {
            const auto key = std::to_wstring(i);
            put(L"Gamepad", key.c_str(), binding_text((*c.legacy_gamepad)[i]));
        }
    }
    // Keep an unedited profile implicit while legacy P1 bindings might still apply to it.
    for (size_t i = 0; i < gamepad_sections.size(); ++i) {
        const auto &map = c.gamepad_profiles[i];
        if ((map || !c.legacy_gamepad) &&
            !write_binding_map(gamepad_sections[i], map ? *map : default_gamepad_bindings(), path))
            ok = false;
    }
    if (!write_keyboard_map(c, path))
        ok = false;
    if (!ok && error)
        *error = L"No se pudieron escribir todos los ajustes";
    return ok;
}
std::wstring binding_name(Binding b, bool english) {
    if (b.kind == BindingKind::None)
        return english ? L"Unassigned" : L"Sin asignar";
    if (b.kind == BindingKind::Mouse) {
        static const wchar_t *n[] = {L"",           L"Ratón izq.", L"Ratón centro",
                                     L"Ratón der.", L"Ratón X1",   L"Ratón X2"};
        static const wchar_t *n_en[] = {L"",            L"Mouse left", L"Mouse middle",
                                        L"Mouse right", L"Mouse X1",   L"Mouse X2"};
        return (english ? n_en : n)[std::clamp(b.code, 0, 5)];
    }
    if (b.kind == BindingKind::Key) {
        UINT scan = MapVirtualKeyW(b.code, MAPVK_VK_TO_VSC);
        if (b.code == VK_LEFT || b.code == VK_RIGHT || b.code == VK_UP || b.code == VK_DOWN ||
            b.code == VK_INSERT || b.code == VK_DELETE)
            scan |= 0x100;
        wchar_t name[80];
        if (GetKeyNameTextW((LONG)(scan << 16), name, 80))
            return name;
        return english ? L"Key " + std::to_wstring(b.code) : L"Tecla " + std::to_wstring(b.code);
    }
    if (b.kind == BindingKind::Button) {
        const char *n = SDL_GetGamepadStringForButton((SDL_GamepadButton)b.code);
        if (n)
            return std::wstring(n, n + strlen(n));
    }
    const char *a = SDL_GetGamepadStringForAxis((SDL_GamepadAxis)b.code);
    std::string n = a ? a : (english ? "axis" : "eje");
    return std::wstring(n.begin(), n.end()) + (b.kind == BindingKind::AxisNegative ? L" -" : L" +");
}
std::wstring resolve_frame_gen(const Config &c) {
    wchar_t value[std::size(bakugan::FRAME_GEN_FSR3)];
    const DWORD size = GetEnvironmentVariableW(bakugan::FRAME_GEN_ENV, value, (DWORD)std::size(value));
    if (size > 0 && size < std::size(value))
        return choose(value, {bakugan::FRAME_GEN_OFF, bakugan::FRAME_GEN_FSR3}, c.frame_gen);
    return c.frame_gen;
}

std::wstring normalize_button_prompts(const std::wstring &value, const std::wstring &fallback) {
    std::wstring lowered = value;
    for (auto &ch : lowered)
        ch = (wchar_t)towlower(ch);
    return choose(lowered, {L"auto", L"playstation", L"xbox", L"nintendo", L"keyboard_mouse"}, fallback);
}

std::wstring resolve_button_prompts(const Config &c) {
    const std::wstring fallback = normalize_button_prompts(c.button_prompts, L"auto");
    wchar_t value[32];
    const DWORD size = GetEnvironmentVariableW(L"PS3_BUTTON_PROMPTS", value, (DWORD)std::size(value));
    if (size > 0 && size < std::size(value)) {
        const std::wstring parsed = normalize_button_prompts(value, L"");
        if (!parsed.empty())
            return parsed;
    }
    return fallback;
}

ButtonPromptStyle resolve_prompt_style(const std::wstring &setting, ButtonPromptStyle detected) {
    const std::wstring norm = normalize_button_prompts(setting, L"auto");
    if (norm == L"xbox")
        return ButtonPromptStyle::Xbox;
    if (norm == L"nintendo")
        return ButtonPromptStyle::Nintendo;
    if (norm == L"keyboard_mouse")
        return ButtonPromptStyle::KeyboardMouse;
    if (norm == L"playstation")
        return ButtonPromptStyle::PlayStation;
    return detected;
}

const char *prompt_style_name(ButtonPromptStyle style) {
    switch (style) {
    case ButtonPromptStyle::Xbox:
        return "xbox";
    case ButtonPromptStyle::Nintendo:
        return "nintendo";
    case ButtonPromptStyle::KeyboardMouse:
        return "keyboard_mouse";
    case ButtonPromptStyle::PlayStation:
    default:
        return "playstation";
    }
}

std::wstring card_pack(int style) {
    if (style != 1 && style != 2) return {};
    wchar_t exe[32768];
    const DWORD n = GetModuleFileNameW(nullptr, exe, 32768);
    if (!n || n >= 32768) return {};
    const auto app = std::filesystem::path(exe).parent_path();
    const auto resolved = bakugan::mods::resolve_pack(
        std::filesystem::path(data_root()), app, std::string_view("anime_cards"));
    const wchar_t *folder = style == 1 ? L"anime_cards" : L"hd_anime_card_back_design";
    const auto dir = !resolved.empty() ? resolved / folder : app / L"assets" / L"launcher" /
                                                                 L"cards" / folder;
    std::error_code ec;
    for (const auto *file : {L"0ef18737970963bd.png", L"e6e82b363d233698.png",
                             L"25393db6aded1ec1.png", L"2bbd13b42d56256f.png"})
        if (!std::filesystem::is_regular_file(dir / file, ec)) return {};
    return dir.wstring();
}

std::wstring pal_pack(const std::wstring &profile, std::string_view kind) {
#ifdef BAKUGAN_LAUNCHER_BUILD
    if (kind == "female_mc" &&
        bakugan::mods::compare_versions_newer(bakugan::mods::female_mc_port, BAKUGAN_VERSION))
        return {};
#endif
    wchar_t exe[32768];
    const DWORD n = GetModuleFileNameW(nullptr, exe, 32768);
    if (!n || n >= 32768) return {};
    return bakugan::mods::resolve_pack(profile, std::filesystem::path(exe).parent_path(), kind).wstring();
}

std::wstring female_mc_pack(const std::wstring &profile, bool ntscu) {
    auto dir = pal_pack(profile, "female_mc");
    if (ntscu && !dir.empty() && !bakugan::mods::femc_supports_us(dir)) return {};
    return dir;
}

void apply_environment(const Config &c, const std::wstring &path, bool pal) {
    auto env = [](const wchar_t *key, const std::wstring &value) {
        SetEnvironmentVariableW(key, value.empty() ? nullptr : value.c_str());
    };
    /* "Auto" with no device chosen is the fresh-install default. Leave it on
     * the port's old input path, which is the one the reference runs use; the
     * launcher bridge is opt-in by choosing a device or a manual mode. */
    const bool default_input = !has_input_overrides(c);
    env(L"PS3_PLAYER_CONFIG", default_input ? L"" : path);
    env(L"PS3_INTERNAL", L"720");
    env(L"" PS3_ENV_RENDER_RESOLUTION, c.render_resolution);
    env(L"PS3_AA", c.aa_mode);
    env(bakugan::FRAME_GEN_ENV,
        choose(c.frame_gen, {bakugan::FRAME_GEN_OFF, bakugan::FRAME_GEN_FSR3}, L""));
    env(L"PS3_ANISO", std::to_wstring(c.aniso));
    env(L"PS3_LOD_BIAS", c.lod_bias);
    env(L"PS3_GRADE", c.grade);
    env(L"PS3_BUTTON_PROMPTS", normalize_button_prompts(c.button_prompts, L"auto"));
    env(L"" PS3_ENV_FPS_CAP, L"" PS3_DEFAULT_FPS_CAP);
    env(L"PS3_TICK_HZ", L"");
    env(L"PS3_WINDOW_MODE", c.display_mode);
    env(L"PS3_WINDOW_MONITOR", L"primary");
    env(L"PS3_LANG", c.language == L"auto" ? L"" : c.language);
    env(L"PS3_DS_MUSIC", c.ds_music ? L"1" : L"0");
    env(L"PS3_ONLINE_MOD", c.online_multiplayer ? L"1" : L"0");
    {
        const auto profile = std::filesystem::path(path).parent_path().wstring();
        const auto naga = c.white_naga ? pal_pack(profile, "white_naga") : L"";
        env(L"PS3_MOD_NAGA", naga.empty() ? L"0" : L"1");
        env(L"PS3_MOD_NAGA_DIR", naga);
        env(L"PS3_EXTRA_PLAYERS", c.extra_players ? pal_pack(profile, "extra_players") : L"");
        const auto female = c.female_mc ? female_mc_pack(profile, !pal) : L"";
        env(L"PS3_MOD_FEMALE_MC", female.empty() ? L"0" : L"1");
        env(L"PS3_MOD_FEMALE_MC_DIR", female);
    }
    env(L"PS3_SKIP_INTRO", c.skip_intro ? L"1" : L"0");
    env(L"PS3_CHALLENGE_MODE", c.challenge_mode);
    env(L"PS3_CHALLENGE_SEED", c.challenge_seed ? std::to_wstring(c.challenge_seed) : L"0");
    env(L"PS3_VERBOSE", L"0");
    const wchar_t *probes[] = {L"PAD_RECORD",    L"PAD_REPLAY",      L"PAD_FILE",
                               L"PAD_AUTOPRESS", L"PAD_SCRIPT",      L"PAD_STICK",
                               L"PAD_SWEEP",     L"YDKJ_INJECT_PAD", L"PS3_SAVEDATA_CHOICE"};
    /* Do not forward a renderer diagnostic from whatever shell started the
     * launcher: these are documented to remove the HUD, cinematics or cards.
     * PS3_DEBUG=1 is the explicit opt-in for a diagnostic run. */
    {
        wchar_t debug[8];
        if (GetEnvironmentVariableW(L"PS3_DEBUG", debug, 8) == 0) {
            for (auto k : probes)
                SetEnvironmentVariableW(k, nullptr);
            static const wchar_t *const kBreaksImage[] = {
                L"SRV_SHADOW", L"DRAW_KEEP_TEX", L"DRAW_LAST_TEX", L"DRAW_KEEP_BLEND",
                L"TEX_MARKEMPTY", L"EMPTYTEX", L"DEPTH_OFF", L"TEX_RESOLVE_AUTO",
                L"PS3_NOVSYNC", L"SPU_CH_BLOCK"};
            for (auto k : kBreaksImage)
                SetEnvironmentVariableW(k, nullptr);
        }
    }
}
} // namespace player
