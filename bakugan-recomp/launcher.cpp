#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#define UNICODE
#include <windows.h>
#include <windowsx.h>
#include <commdlg.h>
#include <commctrl.h>
#include <shellapi.h>
#include <winhttp.h>
#include <bcrypt.h>
#include <objidl.h>
#include <shobjidl.h>
#include <gdiplus.h>
#include <filesystem>
#include <algorithm>
#include <vector>
#include <string>
#include <string_view>
#include <fstream>
#include <sstream>
#include <iterator>
#include <cmath>
#include <thread>
#include <memory>
#include <functional>
#include <cwchar>
#include "player_config.h"
#include "gamepad_devices.h"
#include "launcher_theme.h"
#include "launcher_plugins.h"
#include "online_mod.h"
#include "bundled_mods.h"
#include "femc_shader.h"

namespace {
using namespace player;
enum {
    ID_OUTPUT = 100,
    ID_WINDOW,
    ID_ANISO,
    ID_LANG,
    ID_DEVICE,
    ID_GYRO_SENS,
    ID_DEADZONE,
    ID_SENSITIVITY,
    ID_MAP_MODE,
    ID_DEFAULTS,
    ID_SAVE,
    ID_PLAY,
    ID_UI_LANG,
    ID_LAUNCHER_THEME,
    ID_GAMEPAD_CANVAS,
    ID_SIXAXIS_PROFILE,
    ID_MOTION_MODE,
    ID_SIXAXIS_SMOOTH,
    ID_AA_MODE,
    ID_FRAME_GEN,
    ID_BUTTON_PROMPTS,
    ID_BUTTON_PROMPTS_STATUS,
    ID_LOD_BIAS,
    ID_GRADE,
    ID_PC_CONTROLS,
    ID_TOGGLE_STEER,
    ID_HD_TEX,
    ID_HD_INSTALL,
    ID_UPDATE_INFO,
    ID_UPDATE_OPEN,
    ID_TAB_SETTINGS,
    ID_TAB_MODS,
    ID_MODS_SUMMARY,
    ID_MODS_REFRESH,
    ID_MODS_LIST,
    ID_MOD_TITLE,
    ID_MOD_DESC,
    ID_MOD_STATUS,
    ID_MOD_ENABLE,
    ID_MOD_ACTION,
    ID_MOD_REMOVE,
    ID_MOD_EXTRA,
    ID_MOD_HINT,
    ID_MODS_OPEN_DIR,
    ID_SKIP_INTRO,
    ID_DATA_DIR,
    ID_CHALLENGE_LABEL,
    ID_CHALLENGE_SEED_LABEL,
    ID_CHALLENGE_MODE,
    ID_CHALLENGE_SEED,
    ID_CARD_ORIGINAL,
    ID_CARD_ANIME,
    ID_CARD_HD,
    ID_CARD_INFO,
    ID_CARD_UPDATE
};
constexpr UINT WM_APP_REBUILD = WM_APP + 1;
constexpr UINT WM_APP_MOD_CATALOG_READY = WM_APP + 2;
constexpr UINT WM_APP_MOD_PROGRESS = WM_APP + 3;
constexpr UINT WM_APP_UPDATE_AVAILABLE = WM_APP + 4;
constexpr UINT WM_APP_MOD_DONE = WM_APP + 5;
constexpr UINT WM_APP_ONLINE_MOD_DONE = WM_APP + 6;
constexpr UINT WM_APP_UPDATE_PROGRESS = WM_APP + 7;
constexpr UINT WM_APP_UPDATE_STAGED = WM_APP + 8;
#ifndef BAKUGAN_VERSION
#define BAKUGAN_VERSION "0.0.0"
#endif
#define BAKUGAN_WIDE2(s) L##s
#define BAKUGAN_WIDE(s) BAKUGAN_WIDE2(s)
constexpr wchar_t CURRENT_VERSION[] = BAKUGAN_WIDE(BAKUGAN_VERSION);
constexpr wchar_t RELEASE_HOST[] = L"github.com";
constexpr wchar_t RELEASE_LATEST_PATH[] = L"/Mauryln/Bakugan-Battle-Brawlers-PS3-recomp/releases/latest";
constexpr wchar_t RELEASE_TAG_BASE[] = L"https://github.com/Mauryln/Bakugan-Battle-Brawlers-PS3-recomp/releases/tag/";
constexpr wchar_t RELEASE_DOWNLOAD_BASE[] = L"https://github.com/Mauryln/Bakugan-Battle-Brawlers-PS3-recomp/releases/download/";
constexpr int MAP_KEYBOARD = static_cast<int>(GamepadProfile::Count);
constexpr DWORD WINDOW_STYLE = WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN;
constexpr int CANVAS_WIDTH = 628, CANVAS_HEIGHT = 364;
enum class LauncherTab { Settings = 0, Mods = 1 };
struct Control {
    HWND hwnd;
    int x, y, w, h;
    bool is_combo = false;
    int tab_group = -1; // -1 = always visible, 0 = Settings, 1 = Mods
};
std::vector<Control> controls;
LauncherTab active_tab = LauncherTab::Settings;
bool g_recomp_managed = false;
int current_build_tab = -1;
HWND window = nullptr, status = nullptr, gamepad_canvas = nullptr;
bool fullscreen = false;
WINDOWPLACEMENT windowed_placement{sizeof(windowed_placement)};
LONG_PTR windowed_style = 0;
std::wstring sensor_status;
HFONT font = nullptr, emphasis_font = nullptr;
Config config;
Gamepads pads;
std::wstring path, directory;
std::string device_signature;
int capture = -1;
int selected_action = player::CROSS;
int hover_action = -1;
bool capture_armed = false;
int mapping_to_edit = -1;
ULONGLONG capture_start = 0;
bool ui_english = false;
std::vector<bakugan::mods::ModEntry> mod_catalog = bakugan::mods::builtin_catalog();
std::vector<std::string> session_new_mod_ids;
bool mod_catalog_checking = false;
bool mod_catalog_loaded_remote = false;
bool mod_busy = false;
std::string busy_mod_id;
std::vector<std::string> auto_update_queue;
std::vector<std::string> auto_update_failed_ids;
bool auto_update_active = false;
bool auto_update_launch_pending = false;
int selected_mod_index = 0;
bool update_busy = false;
std::wstring update_detail;
std::wstring update_staging_dir;
std::wstring available_update_tag;
const wchar_t *S(const wchar_t *es, const wchar_t *en) {
    if (const wchar_t *translated = launcher_plugins::translate(en))
        return translated;
    return ui_english ? en : es;
}

std::wstring localized(const std::wstring &error) {
    if (!ui_english)
        return error;
    if (error == L"Versión de configuración desconocida")
        return L"Unknown configuration version";
    if (error == L"No se pudo resolver la carpeta de ajustes")
        return L"Could not resolve the settings folder";
    if (error == L"No se pudo crear la carpeta de ajustes")
        return L"Could not create the settings folder";
    if (error == L"No se pudo crear player.ini")
        return L"Could not create player.ini";
    if (error == L"No se pudo actualizar player.ini")
        return L"Could not upgrade player.ini";
    if (error == L"No se pudieron escribir todos los ajustes")
        return L"Could not write all settings";
    return error;
}

void apply_ui_language() {
    std::wstring chosen = config.ui_language;
    if (chosen == L"auto") {
        switch (PRIMARYLANGID(GetUserDefaultUILanguage())) {
        case LANG_SPANISH: chosen = L"es"; break;
        case LANG_PORTUGUESE: chosen = L"pt-br"; break;
        case LANG_ENGLISH: chosen = L"en"; break;
        default: chosen = L"en"; break;
        }
    }
    if (chosen == L"es") {
        ui_english = false;
        launcher_plugins::set_active_locale("");
        return;
    }
    if (chosen == L"en" || chosen == L"auto") {
        ui_english = true;
        launcher_plugins::set_active_locale("");
        return;
    }
    const std::string code = launcher_plugins::wide_to_utf8(chosen);
    ui_english = true;
    if (!launcher_plugins::has_locale(code) || !launcher_plugins::set_active_locale(code))
        launcher_plugins::set_active_locale("");
}

const wchar_t *render_resolutions[] = {L"720p", L"1080p", L"1440p", L"2160p"};
const wchar_t *windows[] = {L"windowed", L"borderless", L"fullscreen"};

bool region_is_us(const std::wstring &game_dir);

bool region_is_ntscu() {
    // Store keeps the disc outside the payload. Match the executable chosen at launch.
    static const bool us = [] {
        wchar_t root[32768];
        const DWORD length = GetEnvironmentVariableW(L"PS3_VFS_ROOT", root, 32768);
        return region_is_us(length && length < 32768 ? std::wstring(root)
                                                      : (std::filesystem::path(directory) / L"game").wstring());
    }();
    return us;
}

std::wstring plugin_language_label(const std::string &code) {
    for (const auto &language : launcher_plugins::game_languages())
        if (language.code == code)
            return launcher_plugins::utf8_to_wide(language.label);
    for (const auto &locale : launcher_plugins::locales())
        if (locale.code == code)
            return launcher_plugins::utf8_to_wide(locale.label);
    return {};
}

std::wstring language_label(const std::wstring &code) {
    if (code == L"auto")
        return S(L"Automático", L"Automatic");
    if (code == L"es") return L"Español";
    if (code == L"en") return L"English";
    if (code == L"fr") return L"Français";
    if (code == L"de") return L"Deutsch";
    if (code == L"it") return L"Italiano";
    if (code == L"nl") return L"Nederlands";
    if (code == L"sv") return L"Svenska";
    if (code == L"pt-br") return L"Português (BR)";
    const auto label = plugin_language_label(launcher_plugins::wide_to_utf8(code));
    return label.empty() ? code : label;
}

std::wstring ui_language_label(const std::wstring &code) {
    if (code == L"auto")
        return S(L"Automático (Windows)", L"Automatic (Windows)");
    if (code == L"es") return L"Español";
    if (code == L"en") return L"English";
    const auto label = plugin_language_label(launcher_plugins::wide_to_utf8(code));
    return label.empty() ? code : label;
}

bool pt_br_mod_installed();

std::vector<std::wstring> active_language_codes() {
    std::vector<std::wstring> codes{L"auto"};
    if (region_is_ntscu()) {
        codes.insert(codes.end(), {L"en", L"fr"});
    } else {
        codes.insert(codes.end(), {L"es", L"en", L"fr", L"de", L"it", L"nl", L"sv"});
    }
    if (pt_br_mod_installed())
        codes.push_back(L"pt-br");
    for (const auto &language : launcher_plugins::game_languages()) {
        const auto code = launcher_plugins::utf8_to_wide(language.code);
        if (std::find(codes.begin(), codes.end(), code) == codes.end())
            codes.push_back(code);
    }
    return codes;
}

bool language_is_available(const std::wstring &code) {
    const auto codes = active_language_codes();
    return std::find(codes.begin(), codes.end(), code) != codes.end();
}

std::vector<std::wstring> ui_language_codes() {
    std::vector<std::wstring> codes{L"auto", L"es", L"en"};
    for (const auto &locale : launcher_plugins::locales()) {
        const auto code = launcher_plugins::utf8_to_wide(locale.code);
        if (std::find(codes.begin(), codes.end(), code) == codes.end())
            codes.push_back(code);
    }
    return codes;
}

struct ThemeOption {
    std::wstring id;
    std::wstring label;
};

std::vector<ThemeOption> theme_options() {
    std::vector<ThemeOption> options{
        {L"default", S(L"Bakugan (predeterminado)", L"Bakugan (default)")}};
    for (const auto &theme : launcher_plugins::themes())
        options.push_back({launcher_plugins::utf8_to_wide(theme.id),
                           launcher_plugins::utf8_to_wide(theme.name)});
    return options;
}

void apply_launcher_theme() {
    BakuganThemePalette palette{};
    if (config.launcher_theme != L"default" &&
        launcher_plugins::find_theme(launcher_plugins::wide_to_utf8(config.launcher_theme), palette)) {
        launcher_theme::apply_palette(palette);
    } else {
        launcher_theme::reset_palette();
    }
}

constexpr const wchar_t *kChallengeValues[] = {L"normal", L"hard", L"nuzlocke", L"randomlock"};
const wchar_t *button_prompt_values[] = {L"auto", L"playstation", L"xbox", L"nintendo", L"keyboard_mouse"};
const wchar_t *lod_bias_values[] = {L"0", L"-0.25", L"-0.5", L"-1"};
const wchar_t *grade_values[] = {L"off", L"vivid", L"anime"};
ButtonPromptStyle last_prompt_style = ButtonPromptStyle::PlayStation;

Device *primary_gamepad() {
    if (auto *preferred = pads.selected(config))
        return preferred;
    return pads.at(0);
}

ButtonPromptStyle detected_prompt_style() {
    if (!config.pc_controls || config.input != InputMode::KeyboardMouse) {
        if (const auto *device = primary_gamepad())
            return prompt_style_for_gamepad_profile(gamepad_profile_for_device(*device));
    }
    return config.input != InputMode::Gamepad && config.pc_controls
        ? ButtonPromptStyle::KeyboardMouse : ButtonPromptStyle::PlayStation;
}

ButtonPromptStyle active_prompt_style() {
    return resolve_prompt_style(config.button_prompts, detected_prompt_style());
}

const wchar_t *prompt_style_display_name(ButtonPromptStyle style) {
    switch (style) {
    case ButtonPromptStyle::Xbox:
        return L"Xbox";
    case ButtonPromptStyle::Nintendo:
        return L"Nintendo";
    case ButtonPromptStyle::KeyboardMouse:
        return S(L"Teclado y ratón", L"Keyboard and mouse");
    case ButtonPromptStyle::PlayStation:
    default:
        return L"PlayStation";
    }
}

void update_prompt_style_label() {
    HWND lbl = GetDlgItem(window, ID_BUTTON_PROMPTS_STATUS);
    if (!lbl)
        return;
    const ButtonPromptStyle active = active_prompt_style();
    const wchar_t *name = prompt_style_display_name(active);
    const bool automatic = config.button_prompts == L"auto";
    const std::wstring text = std::wstring(automatic ? S(L"J1 (Auto): ", L"P1 (Auto): ")
                                                   : S(L"J1 (Manual): ", L"P1 (Manual): ")) + name;
    SetWindowTextW(lbl, text.c_str());
}

int selected(int id) { return (int)SendMessageW(GetDlgItem(window, id), CB_GETCURSEL, 0, 0); }
void message(const std::wstring &text) { SetWindowTextW(status, text.c_str()); }
void update_hd_button();
void refresh_mods_list();
void refresh_selected_mod_ui();
void update_mods_tab_badge();
bool challenge_extra_modes_unlocked();
void sync_challenge_mode_combo();
void set_active_tab(LauncherTab tab);
void finish_capture(Binding binding, bool cancelled);
std::filesystem::path game_executable(bool us);

HWND add(const wchar_t *cls, const wchar_t *text, int id, int x, int y, int w, int h, DWORD style = 0) {
    if (!wcscmp(cls, L"BUTTON") && (style & BS_TYPEMASK) == BS_GROUPBOX) {
        cls = L"STATIC";
        style = 0;
        x += 12;
        y += 5;
        w -= 24;
        h = 18;
    }
    if (!wcscmp(cls, L"BUTTON") &&
        ((style & BS_TYPEMASK) == BS_PUSHBUTTON || (style & BS_TYPEMASK) == BS_DEFPUSHBUTTON))
        style = (style & ~BS_TYPEMASK) | BS_OWNERDRAW;
    HWND child = CreateWindowExW(0, cls, text, WS_CHILD | WS_VISIBLE | style, x, y, w, h, window,
                                 (HMENU)(INT_PTR)id, GetModuleHandleW(nullptr), nullptr);
    controls.push_back({child, x, y, w, h, !wcscmp(cls, L"COMBOBOX"), current_build_tab});
    if (!wcscmp(cls, L"BUTTON") && (style & BS_TYPEMASK) == BS_OWNERDRAW)
        launcher_theme::track_button(child);
    return child;
}

HWND combo(int id, int x, int y, int w, std::initializer_list<const wchar_t *> items,
           int height = 230) {
    HWND child = add(L"COMBOBOX", L"", id, x, y, w, height,
                     CBS_DROPDOWNLIST | CBS_OWNERDRAWFIXED | CBS_HASSTRINGS | WS_TABSTOP | WS_VSCROLL);
    for (auto item : items)
        SendMessageW(child, CB_ADDSTRING, 0, (LPARAM)item);
    SendMessageW(child, CB_SETCURSEL, 0, 0);
    return child;
}

void label(const wchar_t *text, int x, int y, int w = 260) { add(L"STATIC", text, 0, x, y, w, 22); }
void choose(int id, int index) { SendMessageW(GetDlgItem(window, id), CB_SETCURSEL, std::max(0, index), 0); }
template <size_t N> void choose(int id, const wchar_t *const (&values)[N], const std::wstring &value) {
    int found = 0;
    for (size_t i = 0; i < N; ++i)
        if (value == values[i])
            found = (int)i;
    choose(id, found);
}
void check(int id, bool checked) {
    SendMessageW(GetDlgItem(window, id), BM_SETCHECK, checked ? BST_CHECKED : BST_UNCHECKED, 0);
}
bool checked(int id) { return SendMessageW(GetDlgItem(window, id), BM_GETCHECK, 0, 0) == BST_CHECKED; }
void slider(int id, int x, int y, int w, int lo, int hi, int value) {
    HWND c = add(TRACKBAR_CLASSW, L"", id, x, y, w, 28, WS_TABSTOP | TBS_NOTICKS);
    SendMessageW(c, TBM_SETRANGE, TRUE, MAKELPARAM(lo, hi));
    SendMessageW(c, TBM_SETPOS, TRUE, value);
}
int position(int id) { return (int)SendMessageW(GetDlgItem(window, id), TBM_GETPOS, 0, 0); }

void update_bindings() {
    if (gamepad_canvas)
        InvalidateRect(gamepad_canvas, nullptr, FALSE);
}

bool editing_keyboard() {
    return mapping_to_edit == MAP_KEYBOARD;
}

GamepadProfile edited_gamepad_profile() {
    return static_cast<GamepadProfile>(mapping_to_edit);
}

Device *capture_gamepad() {
    const auto profile = edited_gamepad_profile();
    if (auto *primary = primary_gamepad(); primary && gamepad_profile_for_device(*primary) == profile)
        return primary;
    for (size_t i = 0; i < pads.devices().size(); ++i) {
        auto *device = pads.at(i);
        if (gamepad_profile_for_device(*device) == profile)
            return device;
    }
    return nullptr;
}

const BindingMap &edited_bindings() {
    if (editing_keyboard())
        return config.keyboard;
    const auto profile = edited_gamepad_profile();
    const auto *primary = primary_gamepad();
    if (primary && gamepad_profile_for_device(*primary) == profile)
        return gamepad_bindings_for_device(config, *primary, 0);
    return gamepad_bindings(config, profile);
}

void sync_mapping_modes() {
    HWND box = GetDlgItem(window, ID_MAP_MODE);
    SendMessageW(box, CB_RESETCONTENT, 0, 0);
    for (const wchar_t *name : {L"PlayStation", L"Xbox", L"Nintendo Switch", S(L"USB genérico", L"Generic USB")})
        SendMessageW(box, CB_ADDSTRING, 0, (LPARAM)name);
    if (config.pc_controls)
        SendMessageW(box, CB_ADDSTRING, 0, (LPARAM)S(L"Teclado y ratón", L"Keyboard and mouse"));
    if (mapping_to_edit < 0 || (!config.pc_controls && editing_keyboard())) {
        const auto *primary = primary_gamepad();
        const auto profile = primary ? gamepad_profile_for_device(*primary) : GamepadProfile::PlayStation;
        mapping_to_edit = config.pc_controls ? MAP_KEYBOARD : static_cast<int>(profile);
    }
    choose(ID_MAP_MODE, mapping_to_edit);
    update_bindings();
}

void read_device() {
    int i = selected(ID_DEVICE);
    if (i == 0) {
        config.device_guid.clear();
        config.device_serial.clear();
    } else if (i > 0 && i <= (int)pads.devices().size()) {
        const auto &d = pads.devices()[i - 1];
        config.device_guid = d.guid;
        config.device_serial = d.serial;
    }
}

void refresh_devices(bool force = false) {
    pads.refresh();
    std::string signature;
    for (const auto &d : pads.devices())
        signature += std::to_string(d.id) + d.name + d.guid + d.serial + std::to_string(d.type);
    if (force || signature != device_signature) {
        device_signature = signature;
        HWND box = GetDlgItem(window, ID_DEVICE);
        SendMessageW(box, CB_RESETCONTENT, 0, 0);
        SendMessageW(box, CB_ADDSTRING, 0,
                     (LPARAM)S(L"Auto · Primer mando",
                              L"Auto · First controller"));
        int index = 0;
        for (size_t i = 0; i < pads.devices().size(); ++i) {
            const auto &d = pads.devices()[i];
            auto name = utf8_wide(d.name);
            SendMessageW(box, CB_ADDSTRING, 0, (LPARAM)name.c_str());
            if (d.guid == config.device_guid &&
                (config.device_serial.empty() || d.serial == config.device_serial))
                index = (int)i + 1;
        }
        if (!config.device_guid.empty() && !index) {
            index = (int)pads.devices().size() + 1;
            SendMessageW(box, CB_ADDSTRING, 0,
                         (LPARAM)S(L"Mando guardado (inactivo)",
                                  L"Saved pad (offline)"));
        }
        choose(ID_DEVICE, index);
        update_bindings();
    }
    Device *device = pads.selected(config);
    std::wstring info = S(L"Sin mando (Stick R / I J K L)",
                          L"No pad (Right stick / I J K L)");
    if (config.motion == MotionMode::RightStick) {
        info = S(L"Modo stick R (Giroscopio desact.)", L"Right stick only (Gyro off)");
    } else if (device) {
        std::array<float, 3> a{}, g{};
        bool real = pads.motion(device, a, g);
        info = real ? S(L"Giroscopio + Stick R activos", L"Gyroscope + Right stick active")
                    : S(L"Stick R activo (Sin giroscopio)", L"Right stick active (No gyro)");
    }
    if (info != sensor_status) {
        sensor_status = std::move(info);
        update_bindings();
    }
    const ButtonPromptStyle cur_style = active_prompt_style();
    if (force || cur_style != last_prompt_style) {
        last_prompt_style = cur_style;
        update_prompt_style_label();
        update_bindings();
    }
}

void read_controls() {
    auto index = [](int id, int count) { return std::clamp(selected(id), 0, count - 1); };
    config.render_resolution = render_resolutions[index(ID_OUTPUT, static_cast<int>(std::size(render_resolutions)))];
    config.display_mode = windows[index(ID_WINDOW, static_cast<int>(std::size(windows)))];
    config.frame_gen = index(ID_FRAME_GEN, 2) == 1 ? bakugan::FRAME_GEN_FSR3 : bakugan::FRAME_GEN_OFF;
    config.aa_mode = index(ID_AA_MODE, 2) == 1 ? L"off" : L"smaa";
    const int aniso[] = {1, 2, 4, 8, 16};
    config.aniso = aniso[index(ID_ANISO, 5)];
    config.lod_bias = lod_bias_values[index(ID_LOD_BIAS, 4)];
    config.grade = grade_values[index(ID_GRADE, 3)];
    {
        const auto codes = active_language_codes();
        const int idx = std::clamp(selected(ID_LANG), 0, static_cast<int>(codes.size()) - 1);
        config.language = codes[idx];
    }
    {
        const auto codes = ui_language_codes();
        const int idx = std::clamp(selected(ID_UI_LANG), 0, static_cast<int>(codes.size()) - 1);
        config.ui_language = codes[idx];
    }
    {
        const auto options = theme_options();
        const int idx = std::clamp(selected(ID_LAUNCHER_THEME), 0, static_cast<int>(options.size()) - 1);
        config.launcher_theme = options[idx].id;
    }
    config.button_prompts =
        button_prompt_values[index(ID_BUTTON_PROMPTS, static_cast<int>(std::size(button_prompt_values)))];
    config.motion = (MotionMode)index(ID_MOTION_MODE, 3);
    config.sixaxis_profile = (SixaxisProfile)index(ID_SIXAXIS_PROFILE, 4);
    const auto read_slider = [](int id, float &value) {
        const int current = position(id);
        if (current != std::lround(value * 100.f))
            value = current / 100.f;
    };
    read_slider(ID_GYRO_SENS, config.gyro_sensitivity);
    read_slider(ID_DEADZONE, config.deadzone);
    read_slider(ID_SIXAXIS_SMOOTH, config.sixaxis_smoothing);
    read_slider(ID_SENSITIVITY, config.mouse_sensitivity);
    config.pc_controls = checked(ID_PC_CONTROLS);
    config.toggle_steer_rolling = selected(ID_TOGGLE_STEER) == 1;
    config.hd_textures = checked(ID_HD_TEX);
    config.skip_intro = checked(ID_SKIP_INTRO);
    {
        const int max_modes = challenge_extra_modes_unlocked()
            ? static_cast<int>(std::size(kChallengeValues))
            : 2;
        config.challenge_mode = kChallengeValues[index(ID_CHALLENGE_MODE, max_modes)];
        wchar_t seed_buf[32]{};
        GetWindowTextW(GetDlgItem(window, ID_CHALLENGE_SEED), seed_buf, 32);
        wchar_t *end = nullptr;
        unsigned long sv = wcstoul(seed_buf, &end, 10);
        config.challenge_seed = (end && end != seed_buf && !*end) ? static_cast<uint32_t>(sv) : 0u;
    }
    read_device();
}

void sync_sixaxis_sliders() {
    SendMessageW(GetDlgItem(window, ID_DEADZONE), TBM_SETPOS, TRUE, (int)std::lround(config.deadzone * 100.f));
    SendMessageW(GetDlgItem(window, ID_GYRO_SENS), TBM_SETPOS, TRUE,
                 (int)std::lround(std::clamp(config.gyro_sensitivity, 0.1f, 5.0f) * 100.f));
    SendMessageW(GetDlgItem(window, ID_SIXAXIS_SMOOTH), TBM_SETPOS, TRUE,
                 (int)std::lround(config.sixaxis_smoothing * 100.f));
}

void fill_controls() {
    choose(ID_OUTPUT, render_resolutions, config.render_resolution);
    choose(ID_WINDOW, windows, config.display_mode);
    {
        const auto codes = active_language_codes();
        int found = 0;
        for (size_t i = 0; i < codes.size(); ++i)
            if (config.language == codes[i])
                found = static_cast<int>(i);
        if (std::find(codes.begin(), codes.end(), config.language) == codes.end())
            config.language = L"auto";
        choose(ID_LANG, found);
    }
    {
        const auto codes = ui_language_codes();
        int found = 0;
        for (size_t i = 0; i < codes.size(); ++i)
            if (config.ui_language == codes[i])
                found = static_cast<int>(i);
        choose(ID_UI_LANG, found);
    }
    {
        const auto options = theme_options();
        int found = 0;
        for (size_t i = 0; i < options.size(); ++i)
            if (config.launcher_theme == options[i].id)
                found = static_cast<int>(i);
        choose(ID_LAUNCHER_THEME, found);
    }
    int a = 0;
    for (int n = config.aniso; n > 1; n /= 2)
        ++a;
    choose(ID_ANISO, a);
    choose(ID_LOD_BIAS, lod_bias_values, config.lod_bias);
    choose(ID_GRADE, grade_values, config.grade);
    choose(ID_AA_MODE, config.aa_mode == L"off" ? 1 : 0);
    choose(ID_FRAME_GEN, config.frame_gen == bakugan::FRAME_GEN_FSR3 ? 1 : 0);
    choose(ID_SIXAXIS_PROFILE, (int)config.sixaxis_profile);
    choose(ID_MOTION_MODE, (int)config.motion);
    choose(ID_BUTTON_PROMPTS, button_prompt_values, normalize_button_prompts(config.button_prompts, L"auto"));
    sync_sixaxis_sliders();
    SendMessageW(GetDlgItem(window, ID_SENSITIVITY), TBM_SETPOS, TRUE, (int)std::lround(config.mouse_sensitivity * 100.f));
    check(ID_PC_CONTROLS, config.pc_controls);
    choose(ID_TOGGLE_STEER, config.toggle_steer_rolling ? 1 : 0);
    check(ID_HD_TEX, config.hd_textures);
    check(ID_SKIP_INTRO, config.skip_intro);
    {
        sync_challenge_mode_combo();
        SetWindowTextW(GetDlgItem(window, ID_CHALLENGE_SEED),
                       std::to_wstring(config.challenge_seed).c_str());
    }
    update_hd_button();
    refresh_mods_list();
    refresh_selected_mod_ui();
    update_mods_tab_badge();
    sync_mapping_modes();
    refresh_devices(true);
}

void refresh_language_combo() {
    const HWND box = window ? GetDlgItem(window, ID_LANG) : nullptr;
    if (!box)
        return;
    SendMessageW(box, CB_RESETCONTENT, 0, 0);
    const auto codes = active_language_codes();
    int found = 0;
    for (size_t i = 0; i < codes.size(); ++i) {
        const std::wstring text = language_label(codes[i]);
        SendMessageW(box, CB_ADDSTRING, 0, (LPARAM)text.c_str());
        if (config.language == codes[i])
            found = static_cast<int>(i);
    }
    if (std::find(codes.begin(), codes.end(), config.language) == codes.end()) {
        config.language = L"auto";
        found = 0;
    }
    SendMessageW(box, CB_SETCURSEL, found, 0);
}

std::filesystem::path mods_root_dir() {
    return std::filesystem::path(path).parent_path() / L"mods";
}

std::filesystem::path find_mod_dir(const std::wstring &folder, const std::wstring &alt_folder = L"") {
    std::error_code ec;
    const auto check_root = [&](const std::filesystem::path &base) -> std::filesystem::path {
        if (base.empty()) return {};
        const auto p1 = base / L"mods" / folder;
        if (std::filesystem::is_directory(p1, ec)) return p1;
        if (!alt_folder.empty()) {
            const auto p2 = base / L"mods" / alt_folder;
            if (std::filesystem::is_directory(p2, ec)) return p2;
        }
        return {};
    };
    if (auto p = check_root(std::filesystem::path(path).parent_path()); !p.empty()) return p;
    if (auto p = check_root(std::filesystem::path(directory)); !p.empty()) return p;
    if (auto p = check_root(std::filesystem::path(directory).parent_path()); !p.empty()) return p;
    if (auto p = check_root(std::filesystem::path(directory).parent_path().parent_path()); !p.empty()) return p;
    return mods_root_dir() / folder;
}

std::wstring hd_texture_directory() {
    return (mods_root_dir() / L"hd_textures").wstring();
}

std::wstring legacy_hd_texture_directory() {
    return (std::filesystem::path(directory) / L"assets" / L"hd_textures").wstring();
}

bool dir_has_extension(const std::wstring &dir, const wchar_t *ext) {
    std::error_code ec;
    std::filesystem::directory_iterator it(dir, ec);
    if (ec)
        return false;
    for (const auto &entry : it)
        if (_wcsicmp(entry.path().extension().c_str(), ext) == 0)
            return true;
    return false;
}

bool hd_dir_has_pack(const std::wstring &dir) {
    return dir_has_extension(dir, L".dds");
}

bool hd_pack_installed() {
    return hd_dir_has_pack(hd_texture_directory()) || hd_dir_has_pack(legacy_hd_texture_directory());
}

std::filesystem::path pack_meta_path(const std::string &id) {
    return mods_root_dir() / L".packs" / (player::utf8_wide(id) + L".meta");
}

struct PackMeta {
    bool exists = false;
    std::string version;
    std::string sha256;
    std::vector<std::string> files;
};

PackMeta read_pack_meta(const std::string &id) {
    PackMeta pm;
    const auto p = pack_meta_path(id);
    std::ifstream in(p, std::ios::binary);
    if (!in)
        return pm;
    pm.exists = true;
    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r')
            line.pop_back();
        if (line.rfind("version=", 0) == 0)
            pm.version = line.substr(8);
        else if (line.rfind("sha256=", 0) == 0)
            pm.sha256 = line.substr(7);
        else if (line.rfind("file=", 0) == 0)
            pm.files.push_back(line.substr(5));
    }
    return pm;
}

bool write_pack_meta(const std::string &id, const std::string &version, const std::string &sha256,
                     const std::vector<std::string> &files) {
    std::error_code ec;
    const auto p = pack_meta_path(id);
    std::filesystem::create_directories(p.parent_path(), ec);
    if (ec)
        return false;
    std::ofstream out(p, std::ios::binary | std::ios::trunc);
    if (!out)
        return false;
    out << "version=" << version << "\n";
    out << "sha256=" << sha256 << "\n";
    for (const auto &f : files)
        out << "file=" << f << "\n";
    return out.good();
}

void remove_pack_files(const std::string &id) {
    const auto pm = read_pack_meta(id);
    const auto ct_root = mods_root_dir() / L"custom_textures";
    std::error_code ec;
    for (const auto &rel : pm.files) {
        if (rel.empty() || rel.find("..") != std::string::npos)
            continue;
        std::filesystem::remove(ct_root / player::utf8_wide(rel), ec);
    }
    std::filesystem::remove(pack_meta_path(id), ec);
}

void remove_legacy_anime_cards_fix() {
    const auto meta = pack_meta_path("fix_hd_anime_cards");
    std::error_code ec;
    if (!std::filesystem::is_regular_file(meta, ec))
        return;
    remove_pack_files("fix_hd_anime_cards");
    std::filesystem::remove_all(mods_root_dir() / L"custom_textures" / L"anime_cards_reference", ec);
}

std::filesystem::path mod_entry_dir(const bakugan::mods::ModEntry &entry) {
    if (entry.kind == "custom_textures")
        return mods_root_dir() / L"custom_textures";
    if (entry.kind == "female_mc") return mods_root_dir() / L"female_mc";
    if (bakugan::mods::bundled_kind(entry.kind)) {
        const auto pack = player::pal_pack(mods_root_dir().parent_path().wstring(), entry.kind);
        return pack.empty() ? mods_root_dir() / player::utf8_wide(entry.install_dir) : std::filesystem::path(pack);
    }
    return find_mod_dir(player::utf8_wide(entry.install_dir));
}

std::filesystem::path find_save_editor_exe(const std::filesystem::path &base) {
    std::error_code ec;
    for (const auto &cand : {base / L"BakuganSaveEditor" / L"BakuganSaveEditor.exe",
                             base / L"BakuganSaveEditor.exe"}) {
        if (std::filesystem::is_regular_file(cand, ec))
            return cand;
    }
    return {};
}

bool dir_has_any_file(const std::filesystem::path &dir) {
    std::error_code ec;
    if (!std::filesystem::is_directory(dir, ec))
        return false;
    for (const auto &it : std::filesystem::directory_iterator(dir, ec)) {
        if (it.is_regular_file(ec) || it.is_directory(ec)) {
            const auto name = it.path().filename().wstring();
            if (name != L".mod_version" && name != L".installed")
                return true;
        }
    }
    return false;
}

bool pt_br_mod_installed() {
    const auto dir = find_mod_dir(L"pt_br");
    if (dir.empty())
        return false;
    if (region_is_ntscu()) {
        std::error_code ec;
        return std::filesystem::is_regular_file(dir / L"pt_br_resources_us.bin", ec) ||
               std::filesystem::is_regular_file(dir / L"pt_br_mod_us.bin", ec);
    }
    return dir_has_any_file(dir);
}

bakugan::mods::InstalledMeta inspect_mod_state(const bakugan::mods::ModEntry &entry) {
    if (entry.id == "challenge_mode") {
        const auto dir = mod_entry_dir(entry);
        std::error_code ec;
        if (std::filesystem::is_regular_file(dir / L"BakuganChallenge.dll", ec)) {
            auto meta = bakugan::mods::read_installed_meta(dir);
            meta.installed = true;
            if (meta.version.empty())
                meta.version = "1.0";
            return meta;
        }
        return {true, "1.0", {}};
    }
    if (entry.id == "anime_cards") {
        const auto root =
            player::pal_pack(mods_root_dir().parent_path().wstring(), "anime_cards");
        if (root.empty())
            return {!card_pack(1).empty() || !card_pack(2).empty(), entry.version, {}};
        auto meta = bakugan::mods::read_installed_meta(root);
        meta.installed = bakugan::mods::pack_present(root, "anime_cards");
        if (meta.version.empty() && meta.installed)
            meta.version = entry.version;
        return meta;
    }
    if (entry.kind == "custom_textures") {
        const auto pm = read_pack_meta(entry.id);
        return {pm.exists, pm.version, pm.sha256};
    }
    const auto dir = mod_entry_dir(entry);
    auto meta = bakugan::mods::read_installed_meta(dir);
    std::error_code ec;
    if (entry.kind == "hd_textures") {
        meta.installed = hd_pack_installed();
        if (meta.installed && !meta.version.size() && !meta.sha256.size())
            meta = bakugan::mods::read_installed_meta(legacy_hd_texture_directory());
        meta.installed = hd_pack_installed();
    } else if (entry.kind == "ds_music") {
        meta.installed = dir_has_extension(dir.wstring(), L".past");
    } else if (entry.kind == "save_editor") {
        meta.installed = !find_save_editor_exe(dir).empty();
    } else if (entry.kind == "white_naga" || entry.kind == "extra_players") {
        const auto resolved = player::pal_pack(mods_root_dir().parent_path().wstring(), entry.kind);
        if (!resolved.empty()) {
            meta = bakugan::mods::read_installed_meta(resolved);
            meta.installed = bakugan::mods::pack_present(resolved, entry.kind);
        } else {
            meta.installed = false;
        }
    } else if (entry.kind == "female_mc") {
        meta.installed = bakugan::mods::pack_present(dir, entry.kind) &&
                         (!region_is_ntscu() || bakugan::mods::femc_supports_us(dir));
    } else if (entry.kind == "online_multiplayer") {
        const auto oi = bakugan::online_mod::inspect_mod(dir.wstring());
        meta.installed = oi.installed;
        if (meta.version.empty()) meta.version = oi.version;
    } else {
        meta.installed = dir_has_any_file(dir);
    }
    return meta;
}

bool plugin_disabled(const std::string &id) {
    const auto ids = bakugan::mods::split_seen_ids(launcher_plugins::wide_to_utf8(config.disabled_plugins));
    return std::find(ids.begin(), ids.end(), id) != ids.end();
}

void set_plugin_disabled(const std::string &id, bool disabled) {
    auto ids = bakugan::mods::split_seen_ids(launcher_plugins::wide_to_utf8(config.disabled_plugins));
    ids.erase(std::remove(ids.begin(), ids.end(), id), ids.end());
    if (disabled)
        ids.push_back(id);
    config.disabled_plugins = launcher_plugins::utf8_to_wide(bakugan::mods::join_seen_ids(ids));
}

bool is_mod_toggleable(const bakugan::mods::ModEntry &entry) {
    return entry.kind == "hd_textures" || entry.kind == "ds_music" ||
           entry.kind == "white_naga" || entry.kind == "extra_players" ||
           entry.kind == "female_mc" || entry.kind == "online_multiplayer" ||
           entry.kind == "plugin";
}

bool get_mod_enabled(const bakugan::mods::ModEntry &entry) {
    if (entry.kind == "hd_textures") return config.hd_textures;
    if (entry.kind == "ds_music") return config.ds_music;
    if (entry.kind == "white_naga") return config.white_naga;
    if (entry.kind == "extra_players") return config.extra_players;
    if (entry.kind == "female_mc") return config.female_mc;
    if (entry.kind == "online_multiplayer") return config.online_multiplayer;
    if (entry.kind == "plugin") return !plugin_disabled(entry.id);
    return false;
}

void set_mod_enabled(const bakugan::mods::ModEntry &entry, bool on) {
    if (entry.kind == "hd_textures") {
        config.hd_textures = on;
        check(ID_HD_TEX, on);
    } else if (entry.kind == "ds_music") {
        config.ds_music = on;
    } else if (entry.kind == "white_naga") {
        config.white_naga = on;
    } else if (entry.kind == "extra_players") {
        config.extra_players = on;
    } else if (entry.kind == "female_mc") {
        config.female_mc = on;
    } else if (entry.kind == "online_multiplayer") {
        config.online_multiplayer = on;
    } else if (entry.kind == "plugin") {
        set_plugin_disabled(entry.id, !on);
    }
}

bool is_session_new_mod(const std::string &id) {
    return std::find(session_new_mod_ids.begin(), session_new_mod_ids.end(), id) != session_new_mod_ids.end();
}

const bakugan::mods::ModEntry *find_catalog_entry(std::string_view id) {
    for (const auto &m : mod_catalog)
        if (m.id == id)
            return &m;
    return nullptr;
}

bool challenge_extra_modes_unlocked() {
    auto version_unlocks = [](std::string_view v) {
        return !v.empty() && !bakugan::mods::compare_versions_newer("1.2", v);
    };
    if (const auto *entry = find_catalog_entry("challenge_mode")) {
        if (version_unlocks(entry->version))
            return true;
        const auto st = inspect_mod_state(*entry);
        if (st.installed && version_unlocks(st.version))
            return true;
    } else {
        const auto meta = bakugan::mods::read_installed_meta(
            std::filesystem::path(path).parent_path() / L"mods" / L"challenge_mode");
        if (version_unlocks(meta.version))
            return true;
    }
    return false;
}

void sync_challenge_mode_combo() {
    HWND cb = GetDlgItem(window, ID_CHALLENGE_MODE);
    if (!cb)
        return;
    const bool unlocked = challenge_extra_modes_unlocked();
    const int expected_count = unlocked ? 4 : 2;
    if (!unlocked && (config.challenge_mode == L"nuzlocke" || config.challenge_mode == L"randomlock"))
        config.challenge_mode = L"hard";
    if ((int)SendMessageW(cb, CB_GETCOUNT, 0, 0) != expected_count) {
        SendMessageW(cb, CB_RESETCONTENT, 0, 0);
        SendMessageW(cb, CB_ADDSTRING, 0, (LPARAM)L"Normal");
        SendMessageW(cb, CB_ADDSTRING, 0, (LPARAM)L"Hard");
        if (unlocked) {
            SendMessageW(cb, CB_ADDSTRING, 0, (LPARAM)L"Nuzlocke");
            SendMessageW(cb, CB_ADDSTRING, 0, (LPARAM)L"Randomlock");
        }
    }
    choose(ID_CHALLENGE_MODE, kChallengeValues, config.challenge_mode);
}

std::wstring mod_display_name(const bakugan::mods::ModEntry &entry) {
    const std::string &raw = ui_english ? (entry.name_en.empty() ? entry.name_es : entry.name_en)
                                        : (entry.name_es.empty() ? entry.name_en : entry.name_es);
    return player::utf8_wide(raw.empty() ? entry.id : raw);
}

std::wstring mod_display_desc(const bakugan::mods::ModEntry &entry) {
    const std::string &raw = ui_english ? (entry.desc_en.empty() ? entry.desc_es : entry.desc_en)
                                        : (entry.desc_es.empty() ? entry.desc_en : entry.desc_es);
    return player::utf8_wide(raw);
}

bool can_direct_install_kind(std::string_view kind) {
    // Allow any catalog mod with a valid download URL (including future mods) to install directly.
    return !kind.empty();
}

bool mod_has_download(const bakugan::mods::ModEntry &entry) {
    if (entry.kind == "female_mc" && entry.pal_only && region_is_ntscu()) return false;
    return !bakugan::mods::candidate_download_urls(entry).empty();
}

void update_hd_button() {
    HWND button = GetDlgItem(window, ID_HD_INSTALL);
    if (!button)
        return;
    if (mod_busy && busy_mod_id == "hd_textures") {
        SetWindowTextW(button, S(L"Instalando…", L"Installing…"));
        EnableWindow(button, FALSE);
        return;
    }
    EnableWindow(button, !mod_busy ? TRUE : FALSE);
    const auto *hd = find_catalog_entry("hd_textures");
    if (hd) {
        const auto st = inspect_mod_state(*hd);
        if (bakugan::mods::has_update(*hd, st)) {
            SetWindowTextW(button, S(L"Actualizar", L"Update"));
            return;
        }
    }
    SetWindowTextW(button, hd_pack_installed() ? S(L"Quitar", L"Remove")
                                               : S(L"Instalar", L"Install"));
}

void count_mod_alerts(int &updates, int &new_mods) {
    updates = 0;
    new_mods = 0;
    for (const auto &entry : mod_catalog) {
        if (entry.pal_only && region_is_ntscu())
            continue;
        if (is_session_new_mod(entry.id))
            ++new_mods;
        if (bakugan::mods::has_update(entry, inspect_mod_state(entry)))
            ++updates;
    }
}

void update_mods_tab_badge() {
    HWND tab = GetDlgItem(window, ID_TAB_MODS);
    if (!tab)
        return;
    int updates = 0, new_mods = 0;
    count_mod_alerts(updates, new_mods);
    const int total = updates + new_mods;
    std::wstring label = total > 0 ? (L"Mods (" + std::to_wstring(total) + L")") : std::wstring(L"Mods");
    SetWindowTextW(tab, label.c_str());

    HWND summary = GetDlgItem(window, ID_MODS_SUMMARY);
    if (summary) {
        std::wstring text;
        if (mod_catalog_checking) {
            text = S(L"Comprobando catálogo de mods…", L"Checking mod catalog…");
        } else if (total > 0) {
            if (updates > 0) {
                text += std::to_wstring(updates) + (updates == 1
                    ? S(L" actualización", L" update")
                    : S(L" actualizaciones", L" updates"));
            }
            if (updates > 0 && new_mods > 0)
                text += L" · ";
            if (new_mods > 0) {
                text += std::to_wstring(new_mods) + (new_mods == 1
                    ? S(L" mod nuevo disponible", L" new mod available")
                    : S(L" mods nuevos disponibles", L" new mods available"));
            }
        } else if (mod_catalog_loaded_remote) {
            text = S(L"Catálogo al día · ", L"Catalog up to date · ") +
                   std::to_wstring(mod_catalog.size()) + S(L" mods.", L" mods.");
        } else {
            text = S(L"Catálogo local (sin conexión o sin publicar).",
                     L"Local catalog (offline or not yet published).");
        }
        SetWindowTextW(summary, text.c_str());
    }
}

bool is_mod_remotely_disabled(const bakugan::mods::ModEntry &entry) {
    if (entry.enabled)
        return false;
    if (entry.kind == "online_multiplayer" &&
        GetEnvironmentVariableW(L"BAKUGAN_FORK_ROOT", nullptr, 0) != 0)
        return false;
    return true;
}

void refresh_mods_list() {
    HWND list = GetDlgItem(window, ID_MODS_LIST);
    if (!list)
        return;
    if (mod_catalog.empty()) {
        selected_mod_index = -1;
        SendMessageW(list, LB_RESETCONTENT, 0, 0);
        return;
    }
    selected_mod_index = std::clamp(selected_mod_index, 0, static_cast<int>(mod_catalog.size()) - 1);
    SendMessageW(list, LB_RESETCONTENT, 0, 0);
    for (const auto &entry : mod_catalog) {
        const auto st = inspect_mod_state(entry);
        const bool disabled_remote = is_mod_remotely_disabled(entry);
        std::wstring prefix;
        if (disabled_remote) {
            prefix = L"[—] ";
        } else if (st.installed) {
            if (entry.id == "challenge_mode")
                prefix = config.challenge_mode == L"normal" ? L"[OFF] " : L"[ON] ";
            else if ((entry.id == "anime_cards" && config.card_style) ||
                (is_mod_toggleable(entry) && get_mod_enabled(entry)))
                prefix = L"[ON] ";
            else
                prefix = L"[OK] ";
        } else {
            prefix = L"[—] ";
        }
        std::wstring line = prefix + mod_display_name(entry);
        if (disabled_remote)
            line += ui_english ? L"  [COMING SOON]" : L"  [PRÓXIMAMENTE]";
        else if (bakugan::mods::has_update(entry, st) && !entry.version.empty())
            line += L"  [↑ v" + player::utf8_wide(entry.version) + L"]";
        if (!disabled_remote && is_session_new_mod(entry.id))
            line += ui_english ? L"  [NEW]" : L"  [NUEVO]";
        SendMessageW(list, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(line.c_str()));
    }
    SendMessageW(list, LB_SETCURSEL, selected_mod_index, 0);
}

void clean_online_firewall_rules() {
    static const wchar_t kDelParams[] =
        L"/c netsh advfirewall firewall delete rule name=\"Bakugan Admission TCP\" >nul 2>&1 & "
        L"netsh advfirewall firewall delete rule name=\"Bakugan Sunshine TCP\" >nul 2>&1 & "
        L"netsh advfirewall firewall delete rule name=\"Bakugan Sunshine UDP\" >nul 2>&1";
    SHELLEXECUTEINFOW sei{};
    sei.cbSize = sizeof sei;
    sei.fMask = SEE_MASK_NOCLOSEPROCESS;
    sei.lpVerb = L"runas";
    sei.lpFile = L"cmd.exe";
    sei.lpParameters = kDelParams;
    sei.nShow = SW_HIDE;
    if (!ShellExecuteExW(&sei)) {
        message(S(L"Limpieza de Firewall cancelada.", L"Firewall cleanup cancelled."));
        return;
    }
    if (sei.hProcess) {
        WaitForSingleObject(sei.hProcess, 8000);
        CloseHandle(sei.hProcess);
    }
    std::error_code ec;
    std::filesystem::remove(std::filesystem::path(path).parent_path() / L"online_firewall.cfg", ec);
    message(S(L"Reglas de Firewall del mod online eliminadas.",
              L"Online mod Firewall rules removed."));
}

void refresh_selected_mod_ui() {
    const bool on_mods = (active_tab == LauncherTab::Mods);
    HWND title_w = GetDlgItem(window, ID_MOD_TITLE);
    HWND desc_w = GetDlgItem(window, ID_MOD_DESC);
    HWND status_w = GetDlgItem(window, ID_MOD_STATUS);
    HWND enable_w = GetDlgItem(window, ID_MOD_ENABLE);
    HWND action_w = GetDlgItem(window, ID_MOD_ACTION);
    HWND remove_w = GetDlgItem(window, ID_MOD_REMOVE);
    HWND extra_w = GetDlgItem(window, ID_MOD_EXTRA);
    HWND hint_w = GetDlgItem(window, ID_MOD_HINT);
    if (!title_w || selected_mod_index < 0 ||
        selected_mod_index >= static_cast<int>(mod_catalog.size())) {
        return;
    }

    const auto &entry = mod_catalog[selected_mod_index];
    const auto st = inspect_mod_state(entry);
    const bool has_upd = bakugan::mods::has_update(entry, st);
    const bool port_ok = bakugan::mods::is_port_compatible(entry, BAKUGAN_VERSION);
    const bool region_blocked = entry.pal_only && region_is_ntscu() && entry.kind != "female_mc";
    const bool is_this_busy = mod_busy && busy_mod_id == entry.id;
    std::error_code pack_ec;
    const bool legacy_female = entry.kind == "female_mc" && !st.installed &&
        std::filesystem::is_regular_file(mod_entry_dir(entry) / L"mod.json", pack_ec);

    std::wstring title = mod_display_name(entry);
    if (!entry.version.empty())
        title += L"  v" + player::utf8_wide(entry.version);
    if (entry.size_mb > 0)
        title += L"  (~" + std::to_wstring(entry.size_mb) + L" MB)";
    SetWindowTextW(title_w, title.c_str());
    const bool challenge = entry.id == "challenge_mode";
    const bool cards = entry.id == "anime_cards";
    const bool extra_modes = challenge_extra_modes_unlocked();
    for (int id = ID_CHALLENGE_LABEL; id <= ID_CHALLENGE_SEED; ++id) {
        const bool is_seed = (id == ID_CHALLENGE_SEED_LABEL || id == ID_CHALLENGE_SEED);
        ShowWindow(GetDlgItem(window, id), challenge && on_mods && (!is_seed || extra_modes) ? SW_SHOW : SW_HIDE);
    }
    for (int id = ID_CARD_ORIGINAL; id <= ID_CARD_INFO; ++id)
        ShowWindow(GetDlgItem(window, id), cards && on_mods ? SW_SHOW : SW_HIDE);
    if (!cards || !on_mods)
        ShowWindow(GetDlgItem(window, ID_CARD_UPDATE), SW_HIDE);
    for (HWND control : {desc_w, status_w, hint_w})
        ShowWindow(control, !cards && on_mods ? SW_SHOW : SW_HIDE);
    if (cards || challenge) {
        for (HWND control : {enable_w, action_w, remove_w, extra_w})
            ShowWindow(control, SW_HIDE);
    }
    const auto position_mod_action_controls = [&](bool challenge_update_visible) {
        const int action_y = challenge_update_visible ? 434 : 402;
        const int hint_y = challenge_update_visible ? 478 : 452;
        const int hint_h = challenge_update_visible ? 72 : 92;
        RECT client{};
        GetClientRect(window, &client);
        const auto [scale, ox, oy] = launcher_theme::measure_layout(client);
        bool moved = false;
        for (auto &c : controls) {
            if (c.hwnd == action_w && c.y != action_y) {
                c.y = action_y;
                if (scale > 0) {
                    SetWindowPos(c.hwnd, nullptr,
                                 ox + static_cast<int>(std::lround(c.x * scale)),
                                 oy + static_cast<int>(std::lround(c.y * scale)),
                                 static_cast<int>(std::lround(c.w * scale)),
                                 static_cast<int>(std::lround(c.h * scale)),
                                 SWP_NOZORDER | SWP_NOACTIVATE);
                }
                moved = true;
            } else if (c.hwnd == hint_w && (c.y != hint_y || c.h != hint_h)) {
                c.y = hint_y;
                c.h = hint_h;
                if (scale > 0) {
                    SetWindowPos(c.hwnd, nullptr,
                                 ox + static_cast<int>(std::lround(c.x * scale)),
                                 oy + static_cast<int>(std::lround(c.y * scale)),
                                 static_cast<int>(std::lround(c.w * scale)),
                                 static_cast<int>(std::lround(c.h * scale)),
                                 SWP_NOZORDER | SWP_NOACTIVATE);
                }
                moved = true;
            }
        }
        if (moved && window)
            InvalidateRect(window, nullptr, FALSE);
    };
    if (challenge) {
        sync_challenge_mode_combo();
        SetWindowTextW(desc_w, mod_display_desc(entry).c_str());
        const auto &mode = config.challenge_mode;
        const bool random = extra_modes && mode == L"randomlock";
        const bool active = mode != L"normal";
        const bool can_update = mod_has_download(entry) && port_ok && has_upd;
        position_mod_action_controls(is_this_busy || can_update);
        if (can_update) {
            const std::wstring upd_st =
                S(L"Actualización disponible: v", L"Update available: v") +
                player::utf8_wide(st.version.empty() ? "1.0" : st.version) +
                L" → v" + player::utf8_wide(entry.version);
            SetWindowTextW(status_w, upd_st.c_str());
        } else {
            SetWindowTextW(status_w, active ? S(L"Reto activado", L"Challenge enabled")
                                           : S(L"Desactivado · Reglas originales", L"Off · Original rules"));
        }
        if (is_this_busy) {
            SetWindowTextW(action_w, S(L"Instalando…", L"Installing…"));
            EnableWindow(action_w, FALSE);
            ShowWindow(action_w, on_mods ? SW_SHOW : SW_HIDE);
        } else if (can_update) {
            SetWindowTextW(action_w, S(L"Actualizar", L"Update"));
            EnableWindow(action_w, !mod_busy ? TRUE : FALSE);
            ShowWindow(action_w, on_mods ? SW_SHOW : SW_HIDE);
        }
        EnableWindow(GetDlgItem(window, ID_CHALLENGE_SEED), random);
        const wchar_t *hint = extra_modes
            ? S(L"Elige una dificultad y pulsa Guardar o Jugar.",
                L"Choose a difficulty and press Save or Play.")
            : S(L"Modo Hard disponible. Nuzlocke y Randomlock se activarán automáticamente con la versión 1.2 del mod.",
                L"Hard mode available. Nuzlocke and Randomlock will unlock automatically with mod version 1.2.");
        if (mode == L"hard")
            hint = extra_modes
                ? S(L"Precios dobles, mejoras hasta el nivel 5, rivales más fuertes y la mitad de BP de combate.",
                    L"Double prices, upgrades capped at level 5, stronger opponents and half the battle BP.")
                : S(L"Precios x1.5, mejoras limitadas por torneo, rivales más fuertes y menos BP. Nuzlocke y Randomlock se activarán en la v1.2.",
                    L"1.5x prices, per-tournament upgrade caps, stronger opponents and lower BP. Nuzlocke and Randomlock unlock in v1.2.");
        else if (extra_modes && mode == L"nuzlocke")
            hint = S(L"Incluye Hard. La tienda ofrece un atributo por especie y bloquea la recompra de Bakugan perdidos.",
                     L"Includes Hard. The shop offers one attribute per species and blocks repurchases of lost Bakugan.");
        else if (random)
            hint = S(L"Incluye Nuzlocke. La semilla determina los atributos aleatorios y las cartas adicionales. Usa 0 para elegirla automáticamente.",
                     L"Includes Nuzlocke. The seed determines random attributes and bonus cards. Use 0 for automatic selection.");
        SetWindowTextW(hint_w, hint);
        return;
    }
    position_mod_action_controls(false);
    if (cards) {
        bool complete = true;
        for (int style = 0; style <= 2; ++style) {
            HWND button = GetDlgItem(window, ID_CARD_ORIGINAL + style);
            const bool available = !style || launcher_theme::card_image(style, card_pack(style));
            complete = complete && available;
            EnableWindow(button, available);
            InvalidateRect(button, nullptr, FALSE);
        }
        SetWindowTextW(GetDlgItem(window, ID_CARD_INFO), complete ? mod_display_desc(entry).c_str() :
            S(L"Faltan archivos de cartas. Vuelve a instalar el paquete del launcher.",
              L"Missing card files. Reinstall the launcher package."));
        HWND update_w = GetDlgItem(window, ID_CARD_UPDATE);
        if (update_w) {
            const bool updatable = mod_has_download(entry) && port_ok && entry.enabled;
            if (is_this_busy) {
                SetWindowTextW(update_w, S(L"Actualizando…", L"Updating…"));
                EnableWindow(update_w, FALSE);
                ShowWindow(update_w, on_mods ? SW_SHOW : SW_HIDE);
            } else if (updatable && (!st.installed || has_upd)) {
                SetWindowTextW(update_w, st.installed && has_upd ? S(L"Actualizar", L"Update")
                                                                 : S(L"Instalar", L"Install"));
                EnableWindow(update_w, !mod_busy ? TRUE : FALSE);
                ShowWindow(update_w, on_mods ? SW_SHOW : SW_HIDE);
            } else {
                ShowWindow(update_w, SW_HIDE);
            }
        }
        return;
    }
    SetWindowTextW(desc_w, mod_display_desc(entry).c_str());

    const bool disabled_remote = is_mod_remotely_disabled(entry);
    std::wstring st_text;
    if (disabled_remote) {
        st_text = S(L"Próximamente. Se habilitará automáticamente al publicarse en GitHub.",
                    L"Coming soon. It will enable automatically once published on GitHub.");
        if (entry.kind == "online_multiplayer" && config.online_multiplayer)
            config.online_multiplayer = false;
    } else if (region_blocked) {
        st_text = S(L"No disponible en NTSC-U (BLUS30356). Requiere copia PAL BLES00758.",
                    L"Unavailable on NTSC-U (BLUS30356). Requires PAL BLES00758.");
    } else if (!port_ok && entry.kind == "female_mc") {
        st_text = S(L"Esta actualización requiere v1.5.3.4.", L"This update requires v1.5.3.4.");
    } else if (!port_ok) {
        st_text = S(L"Requiere una versión más nueva del juego (≥ v",
                    L"Requires a newer port version (≥ v") +
                  player::utf8_wide(entry.min_port_version) + L").";
    } else if (entry.kind == "online_multiplayer" && st.installed) {
        const auto oi = bakugan::online_mod::inspect_mod(mod_entry_dir(entry).wstring());
        if (!oi.api_compatible) {
            st_text = S(L"Incompatible (API v", L"Incompatible (API v") +
                      std::to_wstring(oi.api_version) + S(L", requiere v", L", requires v") +
                      std::to_wstring(bakugan::online_mod::kApiVersion) + L").";
        } else {
            st_text = S(L"Instalado (v", L"Installed (v") +
                      player::utf8_wide(oi.version.empty() ? "test" : oi.version) +
                      L" · API v" + std::to_wstring(oi.api_version) + L")";
        }
    } else if (st.installed && has_upd) {
        st_text = S(L"Actualización disponible: ", L"Update available: v") +
                  (st.version.empty() ? std::wstring(S(L"anterior", L"older"))
                                      : player::utf8_wide(st.version)) +
                  L" → v" + player::utf8_wide(entry.version);
    } else if (st.installed) {
        st_text = S(L"Instalado", L"Installed");
        if (!st.version.empty())
            st_text += L" (v" + player::utf8_wide(st.version) + L")";
        st_text += S(L" · Al día.", L" · Up to date.");
    } else if (legacy_female) {
        st_text = S(L"Paquete antiguo o incompleto. Instala FemC v1.1 o posterior.",
                    L"Legacy or incomplete pack. Install FemC v1.1 or later.");
    } else if (!mod_has_download(entry) && entry.kind == "online_multiplayer") {
        st_text = S(L"No instalado (pruebas internas: instala el ZIP del mod).",
                    L"Not installed (internal test: install the mod ZIP).");
    } else {
        st_text = S(L"Sin instalar.", L"Not installed.");
    }
    SetWindowTextW(status_w, st_text.c_str());

    const bool show_enable = on_mods && is_mod_toggleable(entry);
    ShowWindow(enable_w, show_enable ? SW_SHOW : SW_HIDE);
    if (show_enable) {
        bool can_enable = !disabled_remote && st.installed && !region_blocked && port_ok && !mod_busy;
        if (entry.kind == "online_multiplayer" && st.installed) {
            const auto oi = bakugan::online_mod::inspect_mod(mod_entry_dir(entry).wstring());
            can_enable = can_enable && oi.api_compatible;
            if ((!oi.api_compatible || disabled_remote) && config.online_multiplayer)
                config.online_multiplayer = false;
        }
        SetWindowTextW(enable_w, S(L"Activar este mod", L"Enable this mod"));
        check(ID_MOD_ENABLE, get_mod_enabled(entry) && (entry.kind != "female_mc" || (st.installed && port_ok && !region_blocked)));
        EnableWindow(enable_w, can_enable ? TRUE : FALSE);
    }

    const bool bundled = bakugan::mods::bundled_kind(entry.kind);
    const bool direct = can_direct_install_kind(entry.kind) && mod_has_download(entry);
    if (disabled_remote) {
        ShowWindow(action_w, SW_HIDE);
    } else if (is_this_busy) {
        SetWindowTextW(action_w, S(L"Instalando…", L"Installing…"));
        EnableWindow(action_w, FALSE);
        ShowWindow(action_w, on_mods ? SW_SHOW : SW_HIDE);
    } else if (entry.kind == "female_mc" && !direct) {
        SetWindowTextW(action_w, S(L"Instalar ZIP…", L"Install ZIP…"));
        EnableWindow(action_w, !mod_busy && !region_blocked && port_ok);
        ShowWindow(action_w, on_mods ? SW_SHOW : SW_HIDE);
    } else if (bundled && entry.kind != "female_mc" && st.installed && !has_upd) {
        ShowWindow(action_w, SW_HIDE);
    } else if (!port_ok && !entry.page.empty()) {
        SetWindowTextW(action_w, S(L"Ver en GitHub", L"View on GitHub"));
        EnableWindow(action_w, TRUE);
        ShowWindow(action_w, on_mods ? SW_SHOW : SW_HIDE);
    } else if (entry.kind == "online_multiplayer" && !mod_has_download(entry)) {
        SetWindowTextW(action_w, S(L"Instalar ZIP…", L"Install ZIP…"));
        EnableWindow(action_w, !mod_busy ? TRUE : FALSE);
        ShowWindow(action_w, on_mods ? SW_SHOW : SW_HIDE);
    } else if (direct) {
        if (has_upd)
            SetWindowTextW(action_w, S(L"Actualizar", L"Update"));
        else if (!st.installed)
            SetWindowTextW(action_w, S(L"Instalar", L"Install"));
        else
            SetWindowTextW(action_w, S(L"Reinstalar", L"Reinstall"));
        EnableWindow(action_w, (!mod_busy && !region_blocked && port_ok) ? TRUE : FALSE);
        ShowWindow(action_w, on_mods ? SW_SHOW : SW_HIDE);
    } else if (!entry.page.empty()) {
        SetWindowTextW(action_w, S(L"Abrir página", L"Open page"));
        EnableWindow(action_w, TRUE);
        ShowWindow(action_w, on_mods ? SW_SHOW : SW_HIDE);
    } else {
        ShowWindow(action_w, SW_HIDE);
    }

    const bool show_remove = on_mods && (st.installed || legacy_female) &&
        (!bakugan::mods::bundled_kind(entry.kind) || entry.kind == "female_mc");
    ShowWindow(remove_w, show_remove ? SW_SHOW : SW_HIDE);
    if (show_remove) {
        SetWindowTextW(remove_w, S(L"Quitar", L"Remove"));
        EnableWindow(remove_w, !mod_busy ? TRUE : FALSE);
    }

    bool show_extra = false;
    if (on_mods) {
        if (entry.kind == "save_editor") {
            SetWindowTextW(extra_w, S(L"Abrir editor", L"Open editor"));
            EnableWindow(extra_w, st.installed && !mod_busy ? TRUE : FALSE);
            show_extra = true;
        } else if (entry.kind == "online_multiplayer" && !disabled_remote) {
            SetWindowTextW(extra_w, S(L"Limpiar Firewall", L"Clean Firewall"));
            EnableWindow(extra_w, !mod_busy ? TRUE : FALSE);
            show_extra = true;
        } else if (entry.kind == "female_mc" && direct && !disabled_remote) {
            SetWindowTextW(extra_w, S(L"Instalar ZIP…", L"Install ZIP…"));
            EnableWindow(extra_w, !mod_busy && !region_blocked && port_ok);
            show_extra = true;
        } else if (!entry.page.empty()) {
            SetWindowTextW(extra_w, S(L"Ver en GitHub", L"View on GitHub"));
            EnableWindow(extra_w, TRUE);
            show_extra = true;
        }
    }
    ShowWindow(extra_w, show_extra ? SW_SHOW : SW_HIDE);

    std::wstring hint;
    if (entry.kind == "custom_textures") {
        hint = S(L"Se instala en mods\\custom_textures y funciona aunque Texturas HD esté desactivado.",
                 L"Installs into mods\\custom_textures and works even when HD Textures is off.");
    } else if (!entry.builtin && !can_direct_install_kind(entry.kind)) {
        hint = S(L"Mod nuevo detectado en el catálogo. Pulsa «Abrir página» para ver sus instrucciones o si requiere actualizar el juego.",
                 L"New mod detected in catalog. Click \"Open page\" to read its instructions or check if a port update is required.");
    } else if (entry.kind == "hd_textures") {
        hint = S(L"También puedes activar o quitar este pack desde la pestaña Ajustes.",
                 L"You can also toggle or remove this pack from the Settings tab.");
    } else if (entry.kind == "female_mc") {
        hint = S(L"FemC 1.3 · BLES00758 / BLUS30356. Tras activar o desactivar, pulsa Guardar o Jugar.",
                 L"FemC 1.3 · BLES00758 / BLUS30356. Press Save or Play after toggling.");
    } else if (entry.kind == "white_naga" || entry.kind == "extra_players") {
        hint = S(L"Compatible con la edición PAL BLES00758. Pulsa Guardar o Jugar tras activarlo.",
                 L"Compatible with PAL BLES00758. Press Save or Play after enabling it.");
    }
    SetWindowTextW(hint_w, hint.c_str());
    InvalidateRect(action_w, nullptr, FALSE);
}

std::string sha256_bytes_hex(const uint8_t digest[32]) {
    static constexpr char kHex[] = "0123456789abcdef";
    std::string out(64, '0');
    for (int i = 0; i < 32; ++i) {
        out[i * 2] = kHex[(digest[i] >> 4) & 0xF];
        out[i * 2 + 1] = kHex[digest[i] & 0xF];
    }
    return out;
}

bool winhttp_download_file(const std::wstring &url, const std::filesystem::path &dest,
                           std::string &out_sha256, std::wstring &out_error,
                           const std::function<void(int)> &on_progress) {
    struct WinHttpHandle {
        HINTERNET h = nullptr;
        ~WinHttpHandle() { if (h) WinHttpCloseHandle(h); }
    };
    WinHttpHandle session{WinHttpOpen(L"BakuganLauncher/1.5.3.5", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                                      WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0)};
    if (!session.h) {
        out_error = L"WinHTTP init error";
        return false;
    }
    WinHttpSetTimeouts(session.h, 10000, 15000, 30000, 120000);
    // Handle redirects manually so 301/302/307/308 (including GameBanana /dl/ -> CDN)
    // all follow cleanly while enforcing HTTPS-only hops.
    DWORD policy = WINHTTP_OPTION_REDIRECT_POLICY_NEVER;
    WinHttpSetOption(session.h, WINHTTP_OPTION_REDIRECT_POLICY, &policy, sizeof(policy));

    std::wstring current_url = url;
    WinHttpHandle connect;
    WinHttpHandle request;
    DWORD status_code = 0;
    constexpr int kMaxRedirects = 8;
    for (int hop = 0; hop <= kMaxRedirects; ++hop) {
        URL_COMPONENTS uc{};
        uc.dwStructSize = sizeof(uc);
        wchar_t host[256]{};
        wchar_t path_buf[2048]{};
        wchar_t extra_buf[2048]{};
        uc.lpszHostName = host;
        uc.dwHostNameLength = static_cast<DWORD>(std::size(host));
        uc.lpszUrlPath = path_buf;
        uc.dwUrlPathLength = static_cast<DWORD>(std::size(path_buf));
        uc.lpszExtraInfo = extra_buf;
        uc.dwExtraInfoLength = static_cast<DWORD>(std::size(extra_buf));
        if (!WinHttpCrackUrl(current_url.c_str(), static_cast<DWORD>(current_url.size()), 0, &uc) ||
            uc.nScheme != INTERNET_SCHEME_HTTPS || uc.dwHostNameLength == 0) {
            out_error = L"URL inválida";
            return false;
        }
        std::wstring req_path(path_buf, uc.dwUrlPathLength);
        if (uc.dwExtraInfoLength > 0)
            req_path.append(extra_buf, uc.dwExtraInfoLength);
        if (req_path.empty())
            req_path = L"/";

        if (request.h) { WinHttpCloseHandle(request.h); request.h = nullptr; }
        if (connect.h) { WinHttpCloseHandle(connect.h); connect.h = nullptr; }

        connect.h = WinHttpConnect(session.h, host, uc.nPort ? uc.nPort : INTERNET_DEFAULT_HTTPS_PORT, 0);
        if (!connect.h) {
            out_error = L"No se pudo conectar al servidor";
            return false;
        }
        request.h = WinHttpOpenRequest(connect.h, L"GET", req_path.c_str(), nullptr,
                                       WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
                                       WINHTTP_FLAG_SECURE);
        if (!request.h) {
            out_error = L"No se pudo abrir la petición HTTP";
            return false;
        }
        if (!WinHttpSendRequest(request.h, WINHTTP_NO_ADDITIONAL_HEADERS, 0,
                                WINHTTP_NO_REQUEST_DATA, 0, 0, 0) ||
            !WinHttpReceiveResponse(request.h, nullptr)) {
            out_error = L"Error de red al descargar (¿release no publicada aún?)";
            return false;
        }
        status_code = 0;
        DWORD status_size = sizeof(status_code);
        if (!WinHttpQueryHeaders(request.h, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                                 WINHTTP_HEADER_NAME_BY_INDEX, &status_code, &status_size,
                                 WINHTTP_NO_HEADER_INDEX)) {
            out_error = L"HTTP status error";
            return false;
        }
        if (status_code == 301 || status_code == 302 || status_code == 303 ||
            status_code == 307 || status_code == 308) {
            if (hop == kMaxRedirects) {
                out_error = L"Demasiadas redirecciones HTTP";
                return false;
            }
            wchar_t loc[4096]{};
            DWORD loc_size = sizeof(loc);
            if (!WinHttpQueryHeaders(request.h, WINHTTP_QUERY_LOCATION,
                                     WINHTTP_HEADER_NAME_BY_INDEX, loc, &loc_size,
                                     WINHTTP_NO_HEADER_INDEX) || !loc[0]) {
                out_error = L"Redirección HTTP sin Location";
                return false;
            }
            std::wstring next(loc);
            if (next.rfind(L"https://", 0) == 0) {
                current_url = next;
            } else if (next.rfind(L"//", 0) == 0) {
                current_url = L"https:" + next;
            } else if (!next.empty() && next[0] == L'/') {
                current_url = std::wstring(L"https://") + std::wstring(host, uc.dwHostNameLength) + next;
            } else {
                out_error = L"Redirección insegura o relativa no soportada";
                return false;
            }
            continue;
        }
        break;
    }
    if (status_code != 200) {
        out_error = L"HTTP " + std::to_wstring(status_code);
        return false;
    }
    wchar_t ct_buf[256]{};
    DWORD ct_size = sizeof(ct_buf);
    if (WinHttpQueryHeaders(request.h, WINHTTP_QUERY_CONTENT_TYPE,
                            WINHTTP_HEADER_NAME_BY_INDEX, ct_buf, &ct_size,
                            WINHTTP_NO_HEADER_INDEX) && ct_buf[0]) {
        std::string ct_ascii;
        for (const wchar_t *p = ct_buf; *p; ++p)
            ct_ascii.push_back((*p >= 0 && *p < 128) ? static_cast<char>(*p) : '?');
        if (bakugan::mods::is_html_content_type(ct_ascii)) {
            out_error = L"HTTP Content-Type text/html (mirror no disponible)";
            return false;
        }
    }
    // Inspect optional Content-Disposition (GameBanana /dl/ endpoints) without
    // trusting remote filenames for local path construction.
    wchar_t cd_buf[512]{};
    DWORD cd_size = sizeof(cd_buf);
    (void)WinHttpQueryHeaders(request.h, WINHTTP_QUERY_CUSTOM, L"Content-Disposition",
                              cd_buf, &cd_size, WINHTTP_NO_HEADER_INDEX);
    uint64_t total = 0;
    wchar_t cl_buf[64]{};
    DWORD cl_size = sizeof(cl_buf);
    if (WinHttpQueryHeaders(request.h, WINHTTP_QUERY_CONTENT_LENGTH,
                            WINHTTP_HEADER_NAME_BY_INDEX, cl_buf, &cl_size,
                            WINHTTP_NO_HEADER_INDEX)) {
        total = wcstoull(cl_buf, nullptr, 10);
    }

    BCRYPT_ALG_HANDLE alg = nullptr;
    BCRYPT_HASH_HANDLE hash = nullptr;
    if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, nullptr, 0) != 0 ||
        BCryptCreateHash(alg, &hash, nullptr, 0, nullptr, 0, 0) != 0) {
        if (hash) BCryptDestroyHash(hash);
        if (alg) BCryptCloseAlgorithmProvider(alg, 0);
        out_error = L"BCrypt SHA-256 error";
        return false;
    }

    std::error_code ec;
    std::filesystem::create_directories(dest.parent_path(), ec);
    std::ofstream out(dest, std::ios::binary | std::ios::trunc);
    if (!out) {
        BCryptDestroyHash(hash);
        BCryptCloseAlgorithmProvider(alg, 0);
        out_error = L"No se pudo crear el archivo temporal";
        return false;
    }

    std::vector<uint8_t> buf(65536);
    uint64_t done = 0;
    int last_pct = -1;
    bool ok = true;
    for (;;) {
        DWORD read = 0;
        if (!WinHttpReadData(request.h, buf.data(), static_cast<DWORD>(buf.size()), &read)) {
            out_error = L"Error leyendo la descarga";
            ok = false;
            break;
        }
        if (read == 0)
            break;
        out.write(reinterpret_cast<const char *>(buf.data()), static_cast<std::streamsize>(read));
        if (!out.good()) {
            out_error = L"Error escribiendo en disco";
            ok = false;
            break;
        }
        BCryptHashData(hash, buf.data(), read, 0);
        done += read;
        if (total > 0 && on_progress) {
            const int pct = static_cast<int>(std::min<uint64_t>(100, (done * 100) / total));
            if (pct != last_pct) {
                last_pct = pct;
                on_progress(pct);
            }
        }
    }
    out.close();

    uint8_t digest[32]{};
    if (ok && BCryptFinishHash(hash, digest, sizeof(digest), 0) == 0) {
        out_sha256 = sha256_bytes_hex(digest);
    } else if (ok) {
        out_error = L"Error finalizando SHA-256";
        ok = false;
    }
    BCryptDestroyHash(hash);
    BCryptCloseAlgorithmProvider(alg, 0);
    if (!ok)
        std::filesystem::remove(dest, ec);
    return ok;
}

bool winhttp_fetch_text(const wchar_t *host, const wchar_t *path_w, std::string &out_text) {
    out_text.clear();
    struct WinHttpHandle {
        HINTERNET h = nullptr;
        ~WinHttpHandle() { if (h) WinHttpCloseHandle(h); }
    };
    WinHttpHandle session{WinHttpOpen(L"BakuganLauncher", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                                      WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0)};
    if (!session.h)
        return false;
    WinHttpSetTimeouts(session.h, 4000, 4000, 4000, 5000);
    DWORD policy = WINHTTP_OPTION_REDIRECT_POLICY_DISALLOW_HTTPS_TO_HTTP;
    WinHttpSetOption(session.h, WINHTTP_OPTION_REDIRECT_POLICY, &policy, sizeof(policy));
    WinHttpHandle connect{WinHttpConnect(session.h, host, INTERNET_DEFAULT_HTTPS_PORT, 0)};
    if (!connect.h)
        return false;
    WinHttpHandle request{WinHttpOpenRequest(connect.h, L"GET", path_w, nullptr,
                                             WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
                                             WINHTTP_FLAG_SECURE)};
    if (!request.h)
        return false;
    if (!WinHttpSendRequest(request.h, WINHTTP_NO_ADDITIONAL_HEADERS, 0,
                            WINHTTP_NO_REQUEST_DATA, 0, 0, 0) ||
        !WinHttpReceiveResponse(request.h, nullptr))
        return false;
    DWORD status_code = 0, status_size = sizeof(status_code);
    if (!WinHttpQueryHeaders(request.h, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                             WINHTTP_HEADER_NAME_BY_INDEX, &status_code, &status_size,
                             WINHTTP_NO_HEADER_INDEX) || status_code != 200)
        return false;
    char buf[4096];
    DWORD read = 0;
    while (WinHttpReadData(request.h, buf, sizeof(buf), &read) && read > 0) {
        if (out_text.size() + read > 256 * 1024)
            return false;
        out_text.append(buf, read);
    }
    return !out_text.empty();
}

bool extract_zip_safe(const std::filesystem::path &zip_file, const std::filesystem::path &dest_dir,
                      const std::string &zip_prefix) {
    auto ps_escape = [](const std::wstring &s) {
        std::wstring out;
        for (wchar_t c : s) {
            if (c == L'\'') out += L"''";
            else out.push_back(c);
        }
        return out;
    };
    std::error_code ec;
    std::filesystem::remove_all(dest_dir, ec);
    std::filesystem::create_directories(dest_dir, ec);

    const std::wstring prefix_w = player::utf8_wide(zip_prefix);
    std::wstring script =
        L"$ErrorActionPreference='Stop';"
        L"Add-Type -AssemblyName System.IO.Compression.FileSystem;"
        L"$zip='" + ps_escape(zip_file.wstring()) + L"';"
        L"$dst=[IO.Path]::GetFullPath('" + ps_escape(dest_dir.wstring()) + L"').TrimEnd('\\','/')+'\\';"
        L"$pfx='" + ps_escape(prefix_w) + L"';"
        L"$arc=[IO.Compression.ZipFile]::OpenRead($zip);"
        L"try{"
        L"$hasPfx=$false;"
        L"if($pfx.Length -gt 0){foreach($e in $arc.Entries){if($e.Name -ne '' -and $e.FullName.Replace('\\','/').StartsWith($pfx,[StringComparison]::OrdinalIgnoreCase)){$hasPfx=$true;break}}}"
        L"$common='';"
        L"if(-not $hasPfx){$roots=@{};foreach($e in $arc.Entries){if($e.Name -eq ''){continue};$n=$e.FullName.Replace('\\','/').TrimStart('/');$i=$n.IndexOf('/');if($i -lt 0){$common='';$roots=@{};break};$roots[$n.Substring(0,$i+1)]=$true};if($roots.Count -eq 1){$common=@($roots.Keys)[0]}}"
        L"foreach($e in $arc.Entries){"
        L"if($e.Name -eq ''){continue};"
        L"$n=$e.FullName.Replace('\\','/').TrimStart('/');"
        L"if($hasPfx){if($n.StartsWith($pfx,[StringComparison]::OrdinalIgnoreCase)){$n=$n.Substring($pfx.Length)}elseif($n.IndexOf('/') -ge 0){continue}}"
        L"elseif($common.Length -gt 0 -and $n.StartsWith($common,[StringComparison]::OrdinalIgnoreCase)){$n=$n.Substring($common.Length)}"
        L"$n=$n.TrimStart('/');if($n.Length -eq 0){continue};"
        L"$out=[IO.Path]::GetFullPath([IO.Path]::Combine($dst,$n));"
        L"if(-not $out.StartsWith($dst,[StringComparison]::OrdinalIgnoreCase)){throw 'Invalid path'}"
        L"$dir=[IO.Path]::GetDirectoryName($out);if(-not [IO.Directory]::Exists($dir)){[void][IO.Directory]::CreateDirectory($dir)}"
        L"$in=$e.Open();try{$fs=[IO.File]::Create($out);try{$in.CopyTo($fs)}finally{$fs.Dispose()}}finally{$in.Dispose()}"
        L"}}finally{$arc.Dispose()}";

    std::wstring cmd = L"powershell.exe -NoProfile -ExecutionPolicy Bypass -Command \"" + script + L"\"";
    STARTUPINFOW si{};
    si.cb = sizeof si;
    si.dwFlags = STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    PROCESS_INFORMATION pi{};
    DWORD code = 1;
    if (CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, FALSE,
                       CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) {
        WaitForSingleObject(pi.hProcess, 300000);
        GetExitCodeProcess(pi.hProcess, &code);
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
    }
    return code == 0;
}

struct ModDonePayload {
    std::string id;
    bool ok = false;
    std::wstring error;
    bool auto_update = false;
};

struct CatalogReadyPayload {
    bool fetched_remote = false;
    bool user_initiated = false;
    std::vector<bakugan::mods::ModEntry> catalog;
    std::vector<std::string> new_ids;
};

void start_mod_catalog_check(HWND target, bool user_initiated) {
    if (mod_catalog_checking)
        return;
    mod_catalog_checking = true;
    update_mods_tab_badge();
    const auto seen = bakugan::mods::split_seen_ids(
        [&]() {
            std::string out;
            for (wchar_t c : config.seen_mod_ids)
                out.push_back(c < 128 ? static_cast<char>(c) : '?');
            return out;
        }());
    std::thread([target, user_initiated, seen] {
        auto *payload = new CatalogReadyPayload();
        payload->user_initiated = user_initiated;
        std::string json;
        wchar_t local_env[1024]{};
        const DWORD n = GetEnvironmentVariableW(L"BAKUGAN_MODS_CATALOG_FILE", local_env,
                                                static_cast<DWORD>(std::size(local_env)));
        if (n > 0 && n < std::size(local_env)) {
            std::ifstream in(std::filesystem::path(local_env), std::ios::binary);
            if (in)
                json.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
        } else {
            winhttp_fetch_text(bakugan::mods::kCatalogHost, bakugan::mods::kCatalogPath, json);
        }
        std::vector<bakugan::mods::ModEntry> remote;
        if (!json.empty() && bakugan::mods::parse_catalog_json(json, remote)) {
            payload->fetched_remote = true;
            payload->catalog = bakugan::mods::merge_catalog(remote);
        } else {
            payload->catalog = bakugan::mods::builtin_catalog();
        }
        for (const auto &entry : payload->catalog) {
            if (bakugan::mods::is_new_mod(entry, seen))
                payload->new_ids.push_back(entry.id);
        }
        if (!PostMessageW(target, WM_APP_MOD_CATALOG_READY, 0, reinterpret_cast<LPARAM>(payload)))
            delete payload;
    }).detach();
}

void mark_new_mods_as_seen() {
    if (session_new_mod_ids.empty())
        return;
    std::string cur;
    for (wchar_t c : config.seen_mod_ids)
        cur.push_back(c < 128 ? static_cast<char>(c) : '?');
    auto seen = bakugan::mods::split_seen_ids(cur);
    bool changed = false;
    for (const auto &id : session_new_mod_ids) {
        if (std::find(seen.begin(), seen.end(), id) == seen.end()) {
            seen.push_back(id);
            changed = true;
        }
    }
    if (changed) {
        config.seen_mod_ids = player::utf8_wide(bakugan::mods::join_seen_ids(seen));
        std::wstring err;
        player::save(config, path, &err);
    }
}

std::string sha256_file_hex(const std::filesystem::path &file_path);

void start_mod_download(bakugan::mods::ModEntry entry, bool is_auto_update = false,
                        std::filesystem::path local_zip = {}) {
    const bool local = !local_zip.empty();
    if (mod_busy || (local && entry.kind != "female_mc") ||
        !bakugan::mods::is_port_compatible(entry, BAKUGAN_VERSION) || is_mod_remotely_disabled(entry))
        return;
    if (bakugan::mods::bundled_kind(entry.kind) &&
        ((entry.pal_only && region_is_ntscu() && !(local && entry.kind == "female_mc")) ||
         (!local && entry.sha256.empty()) ||
         entry.version.empty() || entry.install_dir != bakugan::mods::pack_name(entry.kind))) {
        if (!is_auto_update)
            message(S(L"Paquete PAL incompatible o incompleto.", L"Incompatible or incomplete PAL package."));
        return;
    }
    const auto download_urls = bakugan::mods::candidate_download_urls(entry);
    if (!bakugan::mods::is_safe_id(entry.id) || !bakugan::mods::is_safe_id(entry.install_dir) ||
        !bakugan::mods::is_safe_zip_prefix(entry.zip_prefix) ||
        (!local && download_urls.empty()) || !bakugan::mods::is_valid_sha256(entry.sha256)) {
        if (!is_auto_update)
            message(S(L"Entrada de mod inválida en el catálogo.", L"Invalid mod entry in catalog."));
        return;
    }
    mod_busy = true;
    busy_mod_id = entry.id;
    update_hd_button();
    refresh_selected_mod_ui();
    const std::wstring mod_name = mod_display_name(entry);
    message((local ? S(L"Instalando ", L"Installing ") :
             is_auto_update ? S(L"Actualizando automáticamente ", L"Auto-updating ")
                            : S(L"Descargando ", L"Downloading ")) + mod_name + L"…");

    HWND target = window;
    const auto root = mods_root_dir();
    std::thread([entry, download_urls, mod_name, root, target, is_auto_update, local_zip, local, us = region_is_ntscu()]() mutable {
        auto *res = new ModDonePayload{entry.id, false, {}, is_auto_update};
        const auto tmp_zip = root / (L"_tmp_" + player::utf8_wide(entry.id) + L".zip.part");
        const auto tmp_dir = root / (L"_tmp_extract_" + player::utf8_wide(entry.id));
        std::error_code ec;
        std::string actual_sha;
        const bool en = ui_english;
        bool dl_ok = false;
        std::wstring last_error;
        if (local) {
            actual_sha = sha256_file_hex(local_zip);
            dl_ok = !actual_sha.empty();
            last_error = en ? L"Cannot read ZIP" : L"No se puede leer el ZIP";
        }
        for (const auto &candidate : download_urls) {
            if (local) break;
            std::error_code rm_ec;
            std::filesystem::remove(tmp_zip, rm_ec);
            actual_sha.clear();
            std::wstring candidate_error;
            const bool fetched = winhttp_download_file(
                player::utf8_wide(candidate), tmp_zip, actual_sha, candidate_error,
                [target, mod_name, en](int pct) {
                    auto *line = new std::wstring(
                        (en ? L"Downloading " : L"Descargando ") + mod_name + L"\u2026 " +
                        std::to_wstring(pct) + L" %");
                    if (!PostMessageW(target, WM_APP_MOD_PROGRESS, 0, reinterpret_cast<LPARAM>(line)))
                        delete line;
                });
            if (!fetched) {
                last_error = candidate_error;
                continue;
            }
            if (!entry.sha256.empty() && !bakugan::mods::detail::iequals(actual_sha, entry.sha256)) {
                last_error = en ? L"SHA-256 mismatch (corrupted download)"
                                : L"SHA-256 no coincide (descarga da\u00f1ada)";
                continue;
            }
            dl_ok = true;
            break;
        }
        if (!dl_ok) {
            std::error_code rm_ec;
            if (!local) std::filesystem::remove(tmp_zip, rm_ec);
            res->error = last_error;
            if (!PostMessageW(target, WM_APP_MOD_DONE, 0, reinterpret_cast<LPARAM>(res)))
                delete res;
            return;
        }
        {
            auto *line = new std::wstring(
                (en ? L"Installing " : L"Instalando ") + mod_name + L"…");
            if (!PostMessageW(target, WM_APP_MOD_PROGRESS, 0, reinterpret_cast<LPARAM>(line)))
                delete line;
        }
        if (!extract_zip_safe(local ? local_zip : tmp_zip, tmp_dir, entry.zip_prefix)) {
            if (!local) std::filesystem::remove(tmp_zip, ec);
            std::filesystem::remove_all(tmp_dir, ec);
            res->error = en ? L"ZIP extraction failed" : L"Error al extraer el ZIP";
            if (!PostMessageW(target, WM_APP_MOD_DONE, 0, reinterpret_cast<LPARAM>(res)))
                delete res;
            return;
        }
        if (!local) std::filesystem::remove(tmp_zip, ec);

        if (entry.kind == "custom_textures") {
            remove_pack_files(entry.id);
            const auto ct_root = root / L"custom_textures";
            std::filesystem::create_directories(ct_root, ec);
            std::vector<std::string> files;
            for (const auto &it : std::filesystem::recursive_directory_iterator(tmp_dir, ec)) {
                if (!it.is_regular_file(ec))
                    continue;
                const auto rel = std::filesystem::relative(it.path(), tmp_dir, ec);
                const auto dest = ct_root / rel;
                std::filesystem::create_directories(dest.parent_path(), ec);
                std::filesystem::copy_file(it.path(), dest,
                                           std::filesystem::copy_options::overwrite_existing, ec);
                if (!ec) {
                    std::string rel_s = rel.generic_string();
                    files.push_back(std::move(rel_s));
                }
            }
            write_pack_meta(entry.id, entry.version, actual_sha, files);
            std::filesystem::remove_all(tmp_dir, ec);
            res->ok = !ec;
        } else if (bakugan::mods::bundled_kind(entry.kind)) {
            const auto dst = root / player::utf8_wide(entry.install_dir);
            if (local)
                entry.version = bakugan::mods::detail::extract_json_string_simple(
                    bakugan::mods::detail::read_small_file(tmp_dir / "mod.json", 8192), "version");
            bool valid = true;
            if (entry.kind == "female_mc") {
                const auto json = bakugan::mods::detail::read_small_file(tmp_dir / "mod.json", 8192);
                const bool native = bakugan::mods::detail::extract_json_string_simple(json, "kind") == "femc_native";
                const auto dll = tmp_dir / L"BakuganFemC.dll";
                valid = (!us || bakugan::mods::femc_supports_us(tmp_dir)) &&
                        bakugan::mods::verify_female_mc(tmp_dir, entry.version, sha256_file_hex, dst) &&
                        (native ? bakugan::mods::femc_native_abi(dll)
                                : (!std::filesystem::exists(dll) || !bakugan::mods::femc_shader_source(dll).empty()));
            }
            res->ok = valid && bakugan::mods::install_pack(tmp_dir, dst, entry, actual_sha);
            if (!res->ok) {
                if (!valid)
                    res->error = en ? L"Invalid FemC ZIP or missing base installation for update."
                                    : L"ZIP de FemC inválido o falta la instalación base para actualizar.";
                else
                    res->error = en ? L"Could not install PAL package" : L"No se pudo instalar el paquete PAL";
                std::filesystem::remove_all(tmp_dir, ec);
            }
        } else {
            const auto dst = root / player::utf8_wide(entry.install_dir);
            std::filesystem::remove_all(dst, ec);
            ec.clear();
            std::filesystem::create_directories(dst.parent_path(), ec);
            std::filesystem::rename(tmp_dir, dst, ec);
            if (ec) {
                ec.clear();
                std::filesystem::copy(tmp_dir, dst,
                                      std::filesystem::copy_options::recursive |
                                          std::filesystem::copy_options::overwrite_existing,
                                      ec);
                std::filesystem::remove_all(tmp_dir, ec);
            }
            if (!ec) {
                bakugan::mods::write_installed_meta(dst, entry.version, actual_sha);
                res->ok = true;
            } else {
                res->error = player::utf8_wide(ec.message());
            }
        }
        if (!PostMessageW(target, WM_APP_MOD_DONE, 0, reinterpret_cast<LPARAM>(res)))
            delete res;
    }).detach();
}

void install_mod_from_zip(bakugan::mods::ModEntry entry) {
    if (mod_busy)
        return;
    wchar_t zip_buf[MAX_PATH]{};
    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof ofn;
    ofn.hwndOwner = window;
    ofn.lpstrFilter = L"ZIP (*.zip)\0*.zip\0";
    ofn.lpstrFile = zip_buf;
    ofn.nMaxFile = MAX_PATH;
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    ofn.lpstrTitle = entry.kind == "female_mc" ? S(L"Selecciona el ZIP de FemC", L"Select FemC ZIP") :
        S(L"Selecciona el ZIP del mod de Multijugador Online",
                       L"Select the Online Multiplayer mod ZIP");
    if (!GetOpenFileNameW(&ofn))
        return;
    if (entry.kind == "female_mc") {
        if (MessageBoxW(window, S(L"Un ZIP de FemC puede incluir código nativo que se ejecutará al jugar. ¿Confías en el origen del archivo?",
                                  L"A FemC ZIP may contain native code that runs when playing. Do you trust the source of this file?"),
                        L"FemC", MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) != IDYES) return;
        start_mod_download(entry, false, zip_buf);
        return;
    }
    const std::filesystem::path zip_file(zip_buf);
    const std::filesystem::path dst = mods_root_dir() / L"online_multiplayer";
    const std::filesystem::path tmp = mods_root_dir() / L"_online_mod_extract_tmp";
    HWND target = window;
    mod_busy = true;
    busy_mod_id = "online_multiplayer";
    refresh_selected_mod_ui();
    message(S(L"Extrayendo mod de Multijugador Online…", L"Extracting Online Multiplayer mod…"));

    std::thread([zip_file, dst, tmp, target] {
        DWORD code = extract_zip_safe(zip_file, tmp, "") ? 0 : 1;
        std::error_code ec;
        if (code == 0) {
            std::filesystem::remove_all(dst, ec);
            ec.clear();
            std::filesystem::create_directories(dst.parent_path(), ec);
            std::filesystem::rename(tmp, dst, ec);
            if (ec) {
                ec.clear();
                std::filesystem::copy(tmp, dst,
                                      std::filesystem::copy_options::recursive |
                                          std::filesystem::copy_options::overwrite_existing,
                                      ec);
            }
            if (ec) code = 2;
        }
        std::filesystem::remove_all(tmp, ec);
        PostMessageW(target, WM_APP_ONLINE_MOD_DONE, static_cast<WPARAM>(code), 0);
    }).detach();
}

void remove_mod_entry(const bakugan::mods::ModEntry &entry) {
    if (mod_busy)
        return;
    if (bakugan::mods::bundled_kind(entry.kind) && entry.kind != "female_mc") return;
    const std::wstring msg = S(L"¿Quitar ", L"Remove ") + mod_display_name(entry) + L"?";
    if (MessageBoxW(window, msg.c_str(), L"Bakugan: Battle Brawlers",
                    MB_YESNO | MB_ICONQUESTION) != IDYES)
        return;
    std::error_code ec;
    if (entry.kind == "custom_textures") {
        remove_pack_files(entry.id);
    } else if (entry.kind == "hd_textures") {
        std::filesystem::remove_all(hd_texture_directory(), ec);
        std::error_code legacy_ec;
        if (!dir_has_extension(legacy_hd_texture_directory(), L".hdp"))
            std::filesystem::remove_all(legacy_hd_texture_directory(), legacy_ec);
    } else {
        std::filesystem::remove_all(mod_entry_dir(entry), ec);
    }
    if (ec) {
        message(S(L"No se pudo quitar el mod. Cierra el juego e inténtalo de nuevo.",
                  L"Could not remove the mod. Close the game and try again."));
    } else {
        if (is_mod_toggleable(entry))
            set_mod_enabled(entry, false);
        if (entry.kind == "female_mc" && !WritePrivateProfileStringW(L"Mods", L"FemaleMC", L"0", path.c_str())) {
            message(S(L"Mod eliminado. No se pudo guardar el ajuste.", L"Removed mod. Could not save setting."));
            refresh_mods_list();
            refresh_selected_mod_ui();
            return;
        }
        if (entry.kind == "online_multiplayer") {
            if (MessageBoxW(window,
                            S(L"¿Quieres eliminar también las reglas de Firewall creadas para este mod?",
                              L"Do you also want to remove the Windows Firewall rules created for this mod?"),
                            S(L"Limpiar Firewall", L"Clean Firewall"),
                            MB_YESNO | MB_ICONQUESTION) == IDYES) {
                clean_online_firewall_rules();
            }
        }
        message(mod_display_name(entry) + S(L" eliminado.", L" removed."));
    }
    update_hd_button();
    refresh_mods_list();
    refresh_selected_mod_ui();
    update_mods_tab_badge();
    if (entry.id == "pt_br")
        refresh_language_combo();
}

void trigger_selected_mod_action() {
    if (selected_mod_index < 0 || selected_mod_index >= static_cast<int>(mod_catalog.size()))
        return;
    const auto &entry = mod_catalog[selected_mod_index];
    if (is_mod_remotely_disabled(entry))
        return;
    const bool port_ok = bakugan::mods::is_port_compatible(entry, BAKUGAN_VERSION);
    if (!port_ok && !entry.page.empty()) {
        ShellExecuteW(window, L"open", player::utf8_wide(entry.page).c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        return;
    }
    if ((entry.kind == "online_multiplayer" || entry.kind == "female_mc") && !mod_has_download(entry)) {
        install_mod_from_zip(entry);
        return;
    }
    if (can_direct_install_kind(entry.kind) && mod_has_download(entry)) {
        start_mod_download(entry);
        return;
    }
    if (!entry.page.empty()) {
        ShellExecuteW(window, L"open", player::utf8_wide(entry.page).c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        return;
    }
    ShellExecuteW(window, L"open", bakugan::mods::kModsRepoReleasesPage, nullptr, nullptr, SW_SHOWNORMAL);
}

void trigger_selected_mod_extra() {
    if (selected_mod_index < 0 || selected_mod_index >= static_cast<int>(mod_catalog.size()))
        return;
    const auto &entry = mod_catalog[selected_mod_index];
    if (is_mod_remotely_disabled(entry))
        return;
    if (entry.kind == "female_mc" && mod_has_download(entry)) {
        install_mod_from_zip(entry);
    } else if (entry.kind == "save_editor") {
        const auto exe = find_save_editor_exe(mod_entry_dir(entry));
        if (exe.empty()) {
            message(S(L"El editor de partidas aún no está instalado. Pulsa Instalar primero.",
                      L"The save editor is not installed yet. Press Install first."));
            return;
        }
        const std::wstring work_dir = exe.parent_path().wstring();
        HINSTANCE res = ShellExecuteW(window, L"open", exe.c_str(), nullptr, work_dir.c_str(), SW_SHOWNORMAL);
        if (reinterpret_cast<INT_PTR>(res) <= 32)
            message(S(L"No se pudo abrir el editor de partidas.", L"Could not open the save editor."));
        else
            message(S(L"Abriendo editor de partidas… (cierra el juego antes de guardar cambios).",
                      L"Opening save editor… (close the game before saving changes)."));
    } else if (entry.kind == "online_multiplayer") {
        clean_online_firewall_rules();
    } else if (!entry.page.empty()) {
        ShellExecuteW(window, L"open", player::utf8_wide(entry.page).c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    }
}

void toggle_hd_pack() {
    if (mod_busy)
        return;
    const auto *hd = find_catalog_entry("hd_textures");
    if (!hd)
        return;
    const auto st = inspect_mod_state(*hd);
    if (!hd_pack_installed() || bakugan::mods::has_update(*hd, st)) {
        start_mod_download(*hd);
        return;
    }
    remove_mod_entry(*hd);
}

void open_mods_folder() {
    const auto dir = mods_root_dir();
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    ShellExecuteW(window, L"open", dir.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}

void choose_data_folder() {
    if (g_recomp_managed)
        return;
    HRESULT hr_init = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    IFileOpenDialog *dialog = nullptr;
    HRESULT hr = CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER,
                                  IID_PPV_ARGS(&dialog));
    std::wstring chosen;
    if (SUCCEEDED(hr) && dialog) {
        DWORD opts = 0;
        if (SUCCEEDED(dialog->GetOptions(&opts)))
            dialog->SetOptions(opts | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_NOCHANGEDIR);
        dialog->SetTitle(S(L"Elegir carpeta de datos de Bakugan", L"Choose Bakugan data folder"));
        if (SUCCEEDED(dialog->Show(window))) {
            IShellItem *item = nullptr;
            if (SUCCEEDED(dialog->GetResult(&item)) && item) {
                PWSTR fs_path = nullptr;
                if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &fs_path)) && fs_path) {
                    chosen = fs_path;
                    CoTaskMemFree(fs_path);
                }
                item->Release();
            }
        }
        dialog->Release();
    }
    if (SUCCEEDED(hr_init))
        CoUninitialize();
    if (chosen.empty())
        return;
    const std::filesystem::path old_root = std::filesystem::path(path).parent_path();
    const std::filesystem::path new_root = std::filesystem::absolute(chosen).lexically_normal();
    if (_wcsicmp(old_root.c_str(), new_root.c_str()) == 0)
        return;
    const int answer = MessageBoxW(
        window,
        S(L"¿Copiar los datos existentes (partidas, ajustes y mods) a la nueva carpeta?\nLa carpeta anterior no se borrará.",
          L"Copy existing data (saves, settings and mods) to the new folder?\nThe previous folder will not be deleted."),
        L"Bakugan: Battle Brawlers",
        MB_YESNOCANCEL | MB_ICONQUESTION);
    if (answer == IDCANCEL)
        return;
    std::error_code ec;
    std::filesystem::create_directories(new_root, ec);
    if (answer == IDYES && std::filesystem::is_directory(old_root, ec)) {
        std::filesystem::copy(old_root, new_root,
                              std::filesystem::copy_options::recursive |
                                  std::filesystem::copy_options::skip_existing,
                              ec);
        if (ec) {
            message(S(L"Error al copiar datos: ", L"Error copying data: ") + player::utf8_wide(ec.message()));
            return;
        }
    }
    std::wstring error;
    if (!player::save_data_root(new_root.wstring(), &error)) {
        message(localized(error));
        return;
    }
    path = player::config_path();
    player::load(config, path, &error);
    fill_controls();
    message(S(L"Carpeta de datos actualizada: ", L"Data folder updated: ") + new_root.wstring());
}

bool is_safe_release_tag(std::wstring_view tag) {
    if (tag.empty() || tag.size() > 64 || tag.find(L"..") != std::wstring_view::npos)
        return false;
    for (wchar_t ch : tag) {
        const bool ok = (ch >= L'0' && ch <= L'9') || (ch >= L'A' && ch <= L'Z') ||
                        (ch >= L'a' && ch <= L'z') || ch == L'.' || ch == L'-' || ch == L'_';
        if (!ok)
            return false;
    }
    return true;
}

std::wstring extract_release_tag(std::wstring_view location) {
    constexpr std::wstring_view marker = L"/releases/tag/";
    const size_t pos = location.find(marker);
    if (pos == std::wstring_view::npos)
        return {};
    std::wstring_view tail = location.substr(pos + marker.size());
    const size_t end = tail.find_first_of(L"?#/ \r\n\t");
    if (end != std::wstring_view::npos)
        tail = tail.substr(0, end);
    return is_safe_release_tag(tail) ? std::wstring(tail) : std::wstring{};
}

bool parse_version_parts(std::wstring_view text, std::vector<unsigned long> &parts, bool &prerelease) {
    parts.clear();
    prerelease = false;
    if (!text.empty() && (text.front() == L'v' || text.front() == L'V'))
        text.remove_prefix(1);
    const size_t dash = text.find(L'-');
    if (dash != std::wstring_view::npos) {
        prerelease = true;
        text = text.substr(0, dash);
    }
    if (text.empty())
        return false;
    size_t i = 0;
    while (i < text.size()) {
        if (text[i] < L'0' || text[i] > L'9')
            return false;
        unsigned long value = 0;
        while (i < text.size() && text[i] >= L'0' && text[i] <= L'9') {
            value = value * 10 + static_cast<unsigned long>(text[i] - L'0');
            ++i;
        }
        parts.push_back(value);
        if (i < text.size()) {
            if (text[i] != L'.' || i + 1 == text.size())
                return false;
            ++i;
        }
    }
    return !parts.empty();
}

bool is_newer_version(std::wstring_view latest_tag, std::wstring_view current_ver) {
    std::vector<unsigned long> latest, current;
    bool latest_pre = false, current_pre = false;
    if (!parse_version_parts(latest_tag, latest, latest_pre) ||
        !parse_version_parts(current_ver, current, current_pre))
        return false;
    const size_t count = std::max(latest.size(), current.size());
    for (size_t i = 0; i < count; ++i) {
        const unsigned long a = i < latest.size() ? latest[i] : 0;
        const unsigned long b = i < current.size() ? current[i] : 0;
        if (a != b)
            return a > b;
    }
    return !latest_pre && current_pre;
}

std::wstring fetch_latest_release_tag() {
    struct WinHttpHandle {
        HINTERNET h = nullptr;
        ~WinHttpHandle() {
            if (h)
                WinHttpCloseHandle(h);
        }
    };
    WinHttpHandle session{WinHttpOpen(L"BakuganLauncher", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                                      WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0)};
    if (!session.h)
        return {};
    WinHttpSetTimeouts(session.h, 3000, 3000, 3000, 3000);
    WinHttpHandle connect{WinHttpConnect(session.h, RELEASE_HOST, INTERNET_DEFAULT_HTTPS_PORT, 0)};
    if (!connect.h)
        return {};
    WinHttpHandle request{WinHttpOpenRequest(connect.h, L"HEAD", RELEASE_LATEST_PATH, nullptr,
                                             WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
                                             WINHTTP_FLAG_SECURE)};
    if (!request.h)
        return {};
    DWORD disable = WINHTTP_DISABLE_REDIRECTS;
    if (!WinHttpSetOption(request.h, WINHTTP_OPTION_DISABLE_FEATURE, &disable, sizeof(disable)))
        return {};
    if (!WinHttpSendRequest(request.h, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) ||
        !WinHttpReceiveResponse(request.h, nullptr))
        return {};
    DWORD bytes = 0;
    WinHttpQueryHeaders(request.h, WINHTTP_QUERY_LOCATION, WINHTTP_HEADER_NAME_BY_INDEX, nullptr, &bytes,
                        WINHTTP_NO_HEADER_INDEX);
    if (GetLastError() != ERROR_INSUFFICIENT_BUFFER || bytes == 0 || bytes > 4096)
        return {};
    std::wstring location(bytes / sizeof(wchar_t), L'\0');
    if (!WinHttpQueryHeaders(request.h, WINHTTP_QUERY_LOCATION, WINHTTP_HEADER_NAME_BY_INDEX, location.data(),
                             &bytes, WINHTTP_NO_HEADER_INDEX))
        return {};
    location.resize(bytes / sizeof(wchar_t));
    while (!location.empty() && location.back() == L'\0')
        location.pop_back();
    return extract_release_tag(location);
}

std::string sha256_file_hex(const std::filesystem::path &file_path) {
    std::ifstream in(file_path, std::ios::binary);
    if (!in)
        return {};
    BCRYPT_ALG_HANDLE alg = nullptr;
    BCRYPT_HASH_HANDLE hash = nullptr;
    if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, nullptr, 0) != 0 ||
        BCryptCreateHash(alg, &hash, nullptr, 0, nullptr, 0, 0) != 0) {
        if (hash) BCryptDestroyHash(hash);
        if (alg) BCryptCloseAlgorithmProvider(alg, 0);
        return {};
    }
    std::vector<uint8_t> buf(65536);
    bool ok = true;
    while (in) {
        in.read(reinterpret_cast<char *>(buf.data()), static_cast<std::streamsize>(buf.size()));
        const std::streamsize got = in.gcount();
        if (got > 0 && BCryptHashData(hash, buf.data(), static_cast<ULONG>(got), 0) != 0) {
            ok = false;
            break;
        }
    }
    uint8_t digest[32]{};
    std::string out;
    if (ok && BCryptFinishHash(hash, digest, sizeof(digest), 0) == 0)
        out = sha256_bytes_hex(digest);
    BCryptDestroyHash(hash);
    BCryptCloseAlgorithmProvider(alg, 0);
    return out;
}

std::string fetch_release_zip_sha256(const std::wstring &tag) {
    std::wstring ver = tag;
    if (!ver.empty() && (ver.front() == L'v' || ver.front() == L'V'))
        ver.erase(ver.begin());
    const std::wstring sha_path =
        L"/Mauryln/Bakugan-Battle-Brawlers-PS3-recomp/releases/download/" + tag +
        L"/Bakugan-Battle-Brawlers-Recomp-" + ver + L"-win64.zip.sha256";
    std::string text;
    if (!winhttp_fetch_text(RELEASE_HOST, sha_path.c_str(), text))
        return {};
    const size_t start = text.find_first_not_of(" \t\r\n");
    if (start == std::string::npos)
        return {};
    const size_t end = text.find_first_of(" \t\r\n", start);
    std::string token = bakugan::mods::detail::to_lower_str(
        end == std::string::npos ? text.substr(start) : text.substr(start, end - start));
    return bakugan::mods::is_valid_sha256(token) ? token : std::string{};
}

void start_update_check(HWND target) {
    const std::filesystem::path data_root = std::filesystem::path(path).parent_path();
    const std::filesystem::path launcher_exe = std::filesystem::path(directory) / L"BakuganLauncher.exe";
    std::thread([target, data_root, launcher_exe] {
        std::wstring tag = fetch_latest_release_tag();
        if (tag.empty())
            return;
        bool update_available = is_newer_version(tag, CURRENT_VERSION);
        if (!update_available) {
            std::wstring ver = tag;
            if (!ver.empty() && (ver.front() == L'v' || ver.front() == L'V'))
                ver.erase(ver.begin());
            if (ver == CURRENT_VERSION) {
                const std::string remote_sha = fetch_release_zip_sha256(tag);
                const std::string local_launcher_sha = sha256_file_hex(launcher_exe);
                if (!remote_sha.empty() && !local_launcher_sha.empty()) {
                    const auto state_path = data_root / L"release_sha256.txt";
                    std::string saved_launcher, saved_tag, saved_zip;
                    if (std::ifstream in(state_path); in) {
                        std::string line;
                        while (std::getline(in, line)) {
                            if (!line.empty() && line.back() == '\r')
                                line.pop_back();
                            if (line.rfind("launcher=", 0) == 0)
                                saved_launcher = line.substr(9);
                            else if (line.rfind("tag=", 0) == 0)
                                saved_tag = line.substr(4);
                            else if (line.rfind("zip=", 0) == 0)
                                saved_zip = line.substr(4);
                        }
                    }
                    std::string tag_utf8;
                    tag_utf8.reserve(tag.size());
                    for (wchar_t ch : tag)
                        tag_utf8.push_back(ch >= 0 && ch <= 0x7F ? static_cast<char>(ch) : '?');
                    if (saved_launcher == local_launcher_sha && saved_tag == tag_utf8 && !saved_zip.empty()) {
                        if (saved_zip != remote_sha)
                            update_available = true;
                    } else {
                        std::error_code ec;
                        std::filesystem::create_directories(data_root, ec);
                        if (std::ofstream out(state_path, std::ios::trunc); out) {
                            out << "launcher=" << local_launcher_sha << "\n";
                            out << "tag=" << tag_utf8 << "\n";
                            out << "zip=" << remote_sha << "\n";
                        }
                    }
                }
            }
        }
        if (!update_available)
            return;
        auto *payload = new std::wstring(std::move(tag));
        if (!PostMessageW(target, WM_APP_UPDATE_AVAILABLE, 0, reinterpret_cast<LPARAM>(payload)))
            delete payload;
    }).detach();
}

/* Only self-update when BakuganSetup.exe sits directly beside the running launcher
 * (installed or portable payload layout), never from a source build tree. */
std::filesystem::path find_local_setup_for_update() {
    const auto candidate = std::filesystem::path(directory) / L"BakuganSetup.exe";
    std::error_code ec;
    return std::filesystem::is_regular_file(candidate, ec) ? candidate : std::filesystem::path{};
}

void cleanup_old_update_staging() {
    std::error_code ec;
    const auto temp = std::filesystem::temp_directory_path(ec);
    if (ec)
        return;
    for (const auto &entry : std::filesystem::directory_iterator(temp, ec)) {
        if (!entry.is_directory(ec))
            continue;
        const std::wstring name = entry.path().filename().wstring();
        if (name.rfind(L"BakuganUpdate-", 0) == 0)
            std::filesystem::remove_all(entry.path(), ec);
    }
}

std::wstring release_version_from_tag(std::wstring_view tag) {
    if (!tag.empty() && (tag.front() == L'v' || tag.front() == L'V'))
        tag.remove_prefix(1);
    return std::wstring(tag);
}

void open_update_page() {
    if (available_update_tag.empty())
        return;
    const std::wstring url = std::wstring(RELEASE_TAG_BASE) + available_update_tag;
    ShellExecuteW(window, L"open", url.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}

std::wstring update_progress_text(const std::wstring &line) {
    if (line.find(L"Verifying") != std::wstring::npos)
        return S(L"Verificando actualización…", L"Verifying update…");
    if (line.find(L"Downloading") != std::wstring::npos) {
        const int percent = (int)std::lround(wcstod(line.c_str() + 9, nullptr) * 100.0);
        return S(L"Descargando actualización… ", L"Downloading update… ") + std::to_wstring(percent) + L" %";
    }
    if (line.find(L"Extracting") != std::wstring::npos)
        return S(L"Extrayendo actualización…", L"Extracting update…");
    if (line.find(L"ready") != std::wstring::npos)
        return S(L"Aplicando actualización…", L"Applying update…");
    return line;
}

void start_game_update() {
    if (update_busy || available_update_tag.empty() || g_recomp_managed)
        return;
    const auto setup = find_local_setup_for_update();
    if (setup.empty()) {
        open_update_page();
        return;
    }
    std::error_code ec;
    const auto temp = std::filesystem::temp_directory_path(ec);
    if (ec) {
        open_update_page();
        return;
    }
    const std::wstring ver = release_version_from_tag(available_update_tag);
    const std::wstring zip_url = std::wstring(RELEASE_DOWNLOAD_BASE) + available_update_tag +
                                 L"/Bakugan-Battle-Brawlers-Recomp-" + ver + L"-win64.zip";
    const std::wstring sha_url = zip_url + L".sha256";
    update_staging_dir = (temp / (L"BakuganUpdate-" + ver)).wstring();
    update_detail.clear();
    update_busy = true;
    EnableWindow(GetDlgItem(window, ID_UPDATE_OPEN), FALSE);
    EnableWindow(GetDlgItem(window, ID_PLAY), FALSE);
    SetWindowTextW(GetDlgItem(window, ID_UPDATE_OPEN), S(L"Actualizando…", L"Updating…"));
    message(S(L"Descargando actualización ", L"Downloading update ") + available_update_tag + L"…");
    std::wstring exe = std::filesystem::absolute(setup).wstring();
    std::wstring command = L"\"" + exe + L"\" \"--stage-update=" + zip_url +
                           L"\" \"--stage-update-sha256=" + sha_url +
                           L"\" \"--out=" + update_staging_dir + L"\"";
    HWND target = window;
    std::thread([exe = std::move(exe), command = std::move(command), target] {
        HANDLE read_pipe = nullptr, write_pipe = nullptr;
        SECURITY_ATTRIBUTES sa{sizeof(sa), nullptr, TRUE};
        if (!CreatePipe(&read_pipe, &write_pipe, &sa, 0)) {
            PostMessageW(target, WM_APP_UPDATE_STAGED, 1, 0);
            return;
        }
        SetHandleInformation(read_pipe, HANDLE_FLAG_INHERIT, 0);
        STARTUPINFOW startup{sizeof(startup)};
        startup.dwFlags = STARTF_USESTDHANDLES;
        startup.hStdOutput = write_pipe;
        startup.hStdError = write_pipe;
        startup.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
        PROCESS_INFORMATION process{};
        std::wstring mutable_command = command;
        BOOL ok = CreateProcessW(exe.c_str(), mutable_command.data(), nullptr, nullptr, TRUE,
                                 CREATE_NO_WINDOW, nullptr, nullptr, &startup, &process);
        CloseHandle(write_pipe);
        DWORD code = 1;
        if (ok) {
            CloseHandle(process.hThread);
            const auto post = [target](std::wstring &&line) {
                auto *text = new std::wstring(std::move(line));
                if (!PostMessageW(target, WM_APP_UPDATE_PROGRESS, 0, reinterpret_cast<LPARAM>(text)))
                    delete text;
            };
            std::string pending;
            char buffer[1024];
            DWORD read = 0;
            while (ReadFile(read_pipe, buffer, sizeof(buffer), &read, nullptr) && read) {
                pending.append(buffer, read);
                size_t end;
                while ((end = pending.find('\n')) != std::string::npos) {
                    std::string line = pending.substr(0, end);
                    pending.erase(0, end + 1);
                    if (!line.empty() && line.back() == '\r')
                        line.pop_back();
                    if (!line.empty())
                        post(player::utf8_wide(line));
                }
            }
            if (!pending.empty())
                post(player::utf8_wide(pending));
            WaitForSingleObject(process.hProcess, INFINITE);
            GetExitCodeProcess(process.hProcess, &code);
            CloseHandle(process.hProcess);
        }
        CloseHandle(read_pipe);
        PostMessageW(target, WM_APP_UPDATE_STAGED, (WPARAM)code, 0);
    }).detach();
}

void sync_update_notice() {
    HWND info = GetDlgItem(window, ID_UPDATE_INFO);
    HWND button = GetDlgItem(window, ID_UPDATE_OPEN);
    if (!info || !button)
        return;
    const bool visible = active_tab == LauncherTab::Settings && !available_update_tag.empty();
    if (visible) {
        const std::wstring text =
            S(L"Nueva actualización disponible: ", L"New update available: ") + available_update_tag +
            S(L"\nVersión actual: v", L"\nCurrent version: v") + CURRENT_VERSION;
        SetWindowTextW(info, text.c_str());
        if (!update_busy) {
            const bool can_auto = !find_local_setup_for_update().empty();
            SetWindowTextW(button, can_auto ? S(L"Actualizar ahora", L"Update now")
                                            : S(L"Descargar actualización", L"Download update"));
        }
    }
    ShowWindow(info, visible ? SW_SHOW : SW_HIDE);
    ShowWindow(button, visible ? SW_SHOW : SW_HIDE);
}

void set_active_tab(LauncherTab tab) {
    if (capture >= 0 && tab != LauncherTab::Settings)
        finish_capture({}, true);
    active_tab = tab;
    const int target = static_cast<int>(tab);
    for (const auto &c : controls) {
        if (c.tab_group < 0)
            continue;
        if (c.hwnd == GetDlgItem(window, ID_UPDATE_INFO) || c.hwnd == GetDlgItem(window, ID_UPDATE_OPEN))
            continue;
        if (c.hwnd == GetDlgItem(window, ID_DATA_DIR) && g_recomp_managed) {
            ShowWindow(c.hwnd, SW_HIDE);
            continue;
        }
        ShowWindow(c.hwnd, c.tab_group == target ? SW_SHOW : SW_HIDE);
    }
    sync_update_notice();
    if (tab == LauncherTab::Mods) {
        refresh_mods_list();
        refresh_selected_mod_ui();
        update_mods_tab_badge();
        mark_new_mods_as_seen();
        message(S(L"Selecciona un mod para instalar, actualizar, activar o quitar.",
                  L"Select a mod to install, update, enable or remove."));
    } else {
        message(S(L"Haz clic en un botón del mando para editar su asignación.",
                  L"Click a controller button to edit its binding."));
    }
    if (HWND btn = GetDlgItem(window, ID_TAB_SETTINGS))
        InvalidateRect(btn, nullptr, FALSE);
    if (HWND btn = GetDlgItem(window, ID_TAB_MODS))
        InvalidateRect(btn, nullptr, FALSE);
    RedrawWindow(window, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE);
}

void layout() {
    RECT client{};
    GetClientRect(window, &client);
    const auto [scale, x, y] = launcher_theme::measure_layout(client);
    if (scale <= 0)
        return;
    HFONT previous_font = font;
    HFONT previous_emphasis_font = emphasis_font;
    const auto create_font = [scale](int weight) {
        return CreateFontW(-(int)std::lround(15 * scale), 0, 0, 0, weight, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                           OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
    };
    font = create_font(FW_NORMAL);
    emphasis_font = create_font(FW_SEMIBOLD);
    const HWND pc_controls = GetDlgItem(window, ID_PC_CONTROLS);
    const HWND update_info = GetDlgItem(window, ID_UPDATE_INFO);
    const HWND mod_title = GetDlgItem(window, ID_MOD_TITLE);
    const HWND mods_summary = GetDlgItem(window, ID_MODS_SUMMARY);
    for (const auto &c : controls) {
        const HFONT control_font =
            (c.hwnd == pc_controls || c.hwnd == update_info ||
             c.hwnd == mod_title || c.hwnd == mods_summary) && emphasis_font
                ? emphasis_font
                : font;
        SendMessageW(c.hwnd, WM_SETFONT, (WPARAM)control_font, FALSE);
        SetWindowPos(c.hwnd, nullptr, x + (int)std::lround(c.x * scale), y + (int)std::lround(c.y * scale),
                     (int)std::lround(c.w * scale), (int)std::lround(c.h * scale),
                     SWP_NOCOPYBITS | SWP_NOREDRAW | SWP_NOZORDER | SWP_NOACTIVATE);
        if (c.is_combo) {
            const int height = static_cast<int>(std::lround(24 * scale));
            SendMessageW(c.hwnd, CB_SETITEMHEIGHT, -1, height);
            SendMessageW(c.hwnd, CB_SETITEMHEIGHT, 0, height);
        }
    }
    if (previous_font) DeleteObject(previous_font);
    if (previous_emphasis_font) DeleteObject(previous_emphasis_font);
    // Moving the controls together can expose pixels from their old positions.
    RedrawWindow(window, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN);
}

void fit_window(UINT dpi) {
    MONITORINFO info{sizeof(info)};
    GetMonitorInfoW(MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST), &info);
    RECT chrome{0, 0, 0, 0};
    AdjustWindowRectExForDpi(&chrome, WINDOW_STYLE, FALSE, 0, dpi);
    const int chrome_w = chrome.right - chrome.left;
    const int chrome_h = chrome.bottom - chrome.top;
    const int max_cw = std::max(320, (int)(info.rcWork.right - info.rcWork.left) - chrome_w);
    const int max_ch = std::max(240, (int)(info.rcWork.bottom - info.rcWork.top) - chrome_h);
    const double scale = std::min({(double)dpi / 96.0,
                                   (double)max_cw / launcher_theme::WIDTH,
                                   (double)max_ch / launcher_theme::HEIGHT});
    const int w = (int)std::lround(launcher_theme::WIDTH * scale) + chrome_w;
    const int h = (int)std::lround(launcher_theme::HEIGHT * scale) + chrome_h;
    const int x = info.rcWork.left + (info.rcWork.right - info.rcWork.left - w) / 2;
    const int y = info.rcWork.top + (info.rcWork.bottom - info.rcWork.top - h) / 2;
    SetWindowPos(window, nullptr, x, y, w, h, SWP_NOZORDER | SWP_NOACTIVATE);
}

void size_fullscreen_window(const RECT &monitor) {
    SetWindowPos(window, nullptr, monitor.left, monitor.top, monitor.right - monitor.left,
                 monitor.bottom - monitor.top, SWP_FRAMECHANGED | SWP_NOZORDER | SWP_NOACTIVATE);
}

void toggle_fullscreen() {
    if (fullscreen) {
        fullscreen = false;
        SetWindowLongPtrW(window, GWL_STYLE, windowed_style & ~WS_MAXIMIZE);
        SetWindowPlacement(window, &windowed_placement);
        SetWindowPos(window, nullptr, 0, 0, 0, 0,
                     SWP_FRAMECHANGED | SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
        return;
    }
    MONITORINFO monitor{sizeof(monitor)};
    if (!GetMonitorInfoW(MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST), &monitor) ||
        !GetWindowPlacement(window, &windowed_placement))
        return;

    windowed_style = GetWindowLongPtrW(window, GWL_STYLE);
    fullscreen = true;
    SetWindowLongPtrW(window, GWL_STYLE, (windowed_style & ~(WS_OVERLAPPEDWINDOW | WS_MAXIMIZE)) | WS_POPUP);
    size_fullscreen_window(monitor.rcMonitor);
}

bool window_shortcut(const MSG &msg) {
    if (capture >= 0 || msg.message != WM_KEYDOWN ||
        (msg.wParam != VK_F11 && !(fullscreen && msg.wParam == VK_ESCAPE)))
        return false;
    if ((msg.lParam & (1L << 30)) == 0)
        toggle_fullscreen();
    return true;
}

bool save_settings() {
    std::wstring error;
    Config disk;
    if (!load(disk, path, &error)) {
        message(localized(error));
        return false;
    }
    config.input = disk.input;
    config.gyro_invert_x = disk.gyro_invert_x;
    config.gyro_invert_y = disk.gyro_invert_y;
    read_controls();
    if (!save(config, path, &error)) {
        message(localized(error));
        return false;
    }
    message(S(L"Ajustes guardados. Se aplicarán al iniciar el juego.",
              L"Settings saved. They will apply when the game starts."));
    return true;
}

void launch();

std::vector<std::string> collect_installed_mod_updates() {
    std::vector<std::string> ids;
    for (const auto &entry : mod_catalog) {
        if (is_mod_remotely_disabled(entry))
            continue;
        if (entry.pal_only && region_is_ntscu())
            continue;
        if (!bakugan::mods::is_port_compatible(entry, BAKUGAN_VERSION))
            continue;
        if (std::find(auto_update_failed_ids.begin(), auto_update_failed_ids.end(), entry.id) !=
            auto_update_failed_ids.end())
            continue;
        const auto local = inspect_mod_state(entry);
        if (local.installed && bakugan::mods::has_update(entry, local))
            ids.push_back(entry.id);
    }
    return ids;
}

void pump_mandatory_mod_updates() {
    if (mod_busy)
        return;
    while (!auto_update_queue.empty()) {
        const std::string id = auto_update_queue.front();
        auto_update_queue.erase(auto_update_queue.begin());
        const auto *entry = find_catalog_entry(id);
        if (!entry)
            continue;
        const auto local = inspect_mod_state(*entry);
        if (!local.installed || !bakugan::mods::has_update(*entry, local))
            continue;
        auto_update_active = true;
        start_mod_download(*entry, true);
        if (mod_busy)
            return;
    }
    auto_update_active = false;
    if (auto_update_launch_pending) {
        auto_update_launch_pending = false;
        launch();
    }
}

void launch() {
    if (auto_update_active || mod_busy) {
        auto_update_launch_pending = true;
        message(S(L"Finalizando actualización de mods instalados antes de iniciar…",
                  L"Finishing installed mod updates before launch…"));
        return;
    }
    if (!save_settings())
        return;
    std::filesystem::path elf;
    wchar_t vfs[32768];
    DWORD n = GetEnvironmentVariableW(L"PS3_VFS_ROOT", vfs, 32768);
    auto is_valid_elf = [](const std::filesystem::path &p) {
        return !p.empty() && std::filesystem::exists(p) &&
               p.parent_path().filename() == L"USRDIR" &&
               p.parent_path().parent_path().filename() == L"PS3_GAME";
    };
    if (n && n < 32768)
        elf = std::filesystem::path(vfs) / L"PS3_GAME/USRDIR/EBOOT.elf";
    if (!is_valid_elf(elf) && !config.game_path.empty()) {
        std::filesystem::path saved = config.game_path;
        if (is_valid_elf(saved))
            elf = saved;
    }
    for (const auto &candidate : {std::filesystem::path(directory) / L"../../game/PS3_GAME/USRDIR/EBOOT.elf",
                                  std::filesystem::path(directory) / L"game/PS3_GAME/USRDIR/EBOOT.elf"})
        if (!std::filesystem::exists(elf) && std::filesystem::exists(candidate))
            elf = candidate;
    bool picked_from_dialog = false;
    if (!std::filesystem::exists(elf)) {
        wchar_t file[32768]{};
        OPENFILENAMEW dialog{sizeof(dialog)};
        dialog.hwndOwner = window;
        dialog.lpstrFilter = S(L"Ejecutable del juego (EBOOT.elf)\0EBOOT.elf\0",
                               L"Game executable (EBOOT.elf)\0EBOOT.elf\0");
        dialog.lpstrFile = file;
        dialog.nMaxFile = 32768;
        dialog.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
        if (!GetOpenFileNameW(&dialog)) {
            message(S(L"Selecciona EBOOT.elf para iniciar.", L"Select EBOOT.elf to start."));
            return;
        }
        elf = file;
        picked_from_dialog = true;
    }
    elf = std::filesystem::absolute(elf).lexically_normal();
    if (elf.parent_path().filename() != L"USRDIR" ||
        elf.parent_path().parent_path().filename() != L"PS3_GAME") {
        message(S(L"EBOOT.elf debe estar dentro de PS3_GAME/USRDIR.",
                  L"EBOOT.elf must be inside PS3_GAME/USRDIR."));
        return;
    }
    if (picked_from_dialog && config.game_path != elf.wstring()) {
        config.game_path = elf.wstring();
        std::wstring save_err;
        save(config, path, &save_err);
    }
    /* Payload ships both builds; an installed copy keeps the regional one. */
    const std::filesystem::path exe =
        game_executable(region_is_us(elf.parent_path().parent_path().parent_path().wstring()));
    if (!std::filesystem::exists(exe)) {
        message(S(L"No se encuentra el ejecutable del juego junto al launcher.",
                  L"The game executable was not found next to the launcher."));
        return;
    }
    apply_environment(config, path, !region_is_ntscu());
    SetEnvironmentVariableW(L"PS3_WINDOW_MONITOR", L"primary");
    SetEnvironmentVariableW(L"PS3_PLAYER_CONFIG", path.c_str());
    SetEnvironmentVariableW(L"PS3_VFS_ROOT", elf.parent_path().parent_path().parent_path().c_str());
    SetEnvironmentVariableW(L"PS3_TITLE", L"Bakugan: Battle Brawlers");
    const std::wstring active_data_root = std::filesystem::path(path).parent_path().wstring();
    std::wstring command = L"\"" + exe.wstring() + L"\" \"" + elf.wstring() +
                           L"\" --data \"" + active_data_root + L"\"";
    std::wstring log_path = (std::filesystem::path(path).parent_path() / L"BakuganRecomp.log").wstring();
    std::error_code log_ec;
    std::filesystem::create_directories(std::filesystem::path(path).parent_path(), log_ec);
    SECURITY_ATTRIBUTES sa{sizeof(sa), nullptr, TRUE};
    HANDLE log = CreateFileW(log_path.c_str(), GENERIC_WRITE, FILE_SHARE_READ, &sa,
                             CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    STARTUPINFOW startup{sizeof(startup)};
    if (log != INVALID_HANDLE_VALUE) {
        startup.dwFlags = STARTF_USESTDHANDLES;
        startup.hStdOutput = log;
        startup.hStdError = log;
        startup.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
    }
    // Release SDL HID handles before starting the game: closing a Switch Pro
    // or DualShock 4 in SDL3 sends a hardware IMU-off / HID teardown that can
    // overlap with BakuganRecomp.exe's enumeration if we spawn immediately.
    KillTimer(window, 1);
    const bool had_open_gamepads = !pads.devices().empty();
    pads.close(true);
    if (had_open_gamepads)
        Sleep(180);
    auto restore_pads = [&]() {
        std::string ignored;
        pads.init(ignored);
        SetTimer(window, 1, 16, nullptr);
    };
    PROCESS_INFORMATION process{};
    BOOL started = CreateProcessW(exe.c_str(), command.data(), nullptr, nullptr,
                                  log != INVALID_HANDLE_VALUE, 0, nullptr, directory.c_str(),
                                  &startup, &process);
    if (!started) {
        DWORD error = GetLastError();
        if (log != INVALID_HANDLE_VALUE) CloseHandle(log);
        restore_pads();
        message(S(L"No se pudo iniciar el juego. Error ", L"The game could not start. Error ") +
                std::to_wstring(error));
        return;
    }
    if (log != INVALID_HANDLE_VALUE) CloseHandle(log);
    DWORD wait_res = WaitForSingleObject(process.hProcess, 1500);
    DWORD exit_code = 0;
    bool aborted = (wait_res == WAIT_OBJECT_0 &&
                    GetExitCodeProcess(process.hProcess, &exit_code) &&
                    exit_code != 0);
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    if (aborted) {
        restore_pads();
        std::wstring err_msg =
            (exit_code == 2 || exit_code == STATUS_ILLEGAL_INSTRUCTION)
                ? S(L"BakuganRecomp.exe se cerró al arrancar (código ",
                    L"BakuganRecomp.exe aborted on startup (code ") +
                      std::to_wstring(exit_code) +
                      S(L"). Verifica que tu CPU soporte AVX2/SSE4.1 y revisa BakuganRecomp.log.",
                        L"). Verify that your CPU supports AVX2/SSE4.1 and check BakuganRecomp.log.")
                : S(L"BakuganRecomp.exe falló al arrancar (código ",
                    L"BakuganRecomp.exe failed to start (code ") +
                      std::to_wstring(exit_code) +
                      S(L"). Revisa BakuganRecomp.log.",
                        L"). Check BakuganRecomp.log.");
        message(err_msg);
        MessageBoxW(window, err_msg.c_str(), L"Bakugan: Battle Brawlers", MB_OK | MB_ICONERROR);
        return;
    }
    PostMessageW(window, WM_CLOSE, 0, 0);
}

void finish_capture(Binding binding, bool cancel = false) {
    if (!cancel && capture >= 0 && capture < ACTION_COUNT) {
        if (editing_keyboard()) {
            config.keyboard[capture] = binding;
        } else {
            auto &profile = config.gamepad_profiles[static_cast<int>(edited_gamepad_profile())];
            BindingMap map = edited_bindings();
            map[capture] = binding;
            profile = map;
        }
    }
    capture = -1;
    capture_armed = false;
    update_bindings();
    message(cancel ? S(L"Asignación cancelada.", L"Binding cancelled.")
                   : S(L"Asignación aplicada. Guarda los ajustes para conservarla.",
                       L"Binding applied. Save settings to preserve it."));
}

void poll_capture() {
    if (capture < 0)
        return;
    if (GetForegroundWindow() != window)
        return;
    if (GetTickCount64() - capture_start > 15000) {
        finish_capture({}, true);
        return;
    }
    Device *device = editing_keyboard() ? nullptr : capture_gamepad();
    SDL_Gamepad *pad = device && SDL_GamepadConnected(device->handle) ? device->handle : nullptr;
    bool gamepad = !editing_keyboard(), held = false;
    for (int key = 1; key < 256; ++key)
        if (GetKeyState(key) & 0x8000)
            held = true;
    if (gamepad && pad) {
        for (int b = 0; b < SDL_GAMEPAD_BUTTON_COUNT; ++b)
            if (gamepad_button_down(*device, static_cast<SDL_GamepadButton>(b)))
                held = true;
        for (int a = 0; a < SDL_GAMEPAD_AXIS_COUNT; ++a)
            if (std::abs((int)SDL_GetGamepadAxis(pad, (SDL_GamepadAxis)a)) > 16000)
                held = true;
    }
    if (!capture_armed) {
        if (!held)
            capture_armed = true;
        return;
    }
    if (GetKeyState(VK_ESCAPE) & 0x8000) {
        finish_capture({}, true);
        return;
    }
    if (GetKeyState(VK_DELETE) & 0x8000) {
        finish_capture({});
        return;
    }
    if (gamepad) {
        if (!pad)
            return;
        for (int b = 0; b < SDL_GAMEPAD_BUTTON_COUNT; ++b)
            if (gamepad_button_down(*device, static_cast<SDL_GamepadButton>(b))) {
                finish_capture({BindingKind::Button, b});
                return;
            }
        for (int a = 0; a < SDL_GAMEPAD_AXIS_COUNT; ++a) {
            int value = SDL_GetGamepadAxis(pad, (SDL_GamepadAxis)a);
            if (std::abs(value) > 22000) {
                finish_capture({value < 0 ? BindingKind::AxisNegative : BindingKind::AxisPositive, a});
                return;
            }
        }
    } else {
        const int mouse[] = {VK_LBUTTON, VK_MBUTTON, VK_RBUTTON, VK_XBUTTON1, VK_XBUTTON2};
        for (int i = 0; i < 5; ++i)
            if (GetKeyState(mouse[i]) & 0x8000) {
                finish_capture({BindingKind::Mouse, i + 1});
                return;
            }
        for (int key = 8; key < 256; ++key) {
            if (key == VK_LSHIFT || key == VK_RSHIFT || key == VK_LCONTROL || key == VK_RCONTROL ||
                key == VK_LMENU || key == VK_RMENU)
                continue;
            if (GetKeyState(key) & 0x8000) {
                finish_capture({BindingKind::Key, key});
                return;
            }
        }
    }
}

bool capture_message(const MSG &msg) {
    if (capture < 0)
        return false;
    // A click on a settings control must reach that control even during capture.
    if (msg.message == WM_LBUTTONDOWN && msg.hwnd != window && msg.hwnd != gamepad_canvas) {
        finish_capture({}, true);
        return false;
    }
    if (!capture_armed || !editing_keyboard())
        return false;
    if (msg.message == WM_KEYDOWN) {
        if (msg.wParam == VK_ESCAPE)
            finish_capture({}, true);
        else if (msg.wParam == VK_DELETE)
            finish_capture({});
        else
            finish_capture({BindingKind::Key, (int)msg.wParam});
        return true;
    }
    int mouse = msg.message == WM_LBUTTONDOWN   ? 1
                : msg.message == WM_MBUTTONDOWN ? 2
                : msg.message == WM_RBUTTONDOWN ? 3
                : msg.message == WM_XBUTTONDOWN ? (GET_XBUTTON_WPARAM(msg.wParam) == XBUTTON1 ? 4 : 5)
                                                : 0;
    if (mouse) {
        finish_capture({BindingKind::Mouse, mouse});
        return true;
    }
    return false;
}

bool activate_button(const MSG &msg) {
    if (capture >= 0 || msg.message != WM_KEYDOWN || msg.wParam != VK_RETURN)
        return false;
    wchar_t class_name[32];
    if (!GetClassNameW(msg.hwnd, class_name, 32) || wcscmp(class_name, L"Button") ||
        (GetWindowLongPtrW(msg.hwnd, GWL_STYLE) & BS_TYPEMASK) != BS_OWNERDRAW)
        return false;
    SendMessageW(msg.hwnd, BM_CLICK, 0, 0);
    return true;
}

// Visual Gamepad Controller Data & Rendering
struct ButtonHotspot {
    int action;
    const wchar_t *ps_name;
    const wchar_t *desc_es;
    const wchar_t *desc_en;
    float x, y, w, h;
    bool is_circle;
};

// Crop the margins of the supplied image. The same transform places the hotspots.
struct ControllerCrop { float x, y, width, height; };
constexpr ControllerCrop CONTROLLER_CROP{200, 157, 1120, 702};
constexpr float CONTROLLER_SCALE = 0.385f;
constexpr float CONTROLLER_X = (CANVAS_WIDTH - CONTROLLER_CROP.width * CONTROLLER_SCALE) / 2;
constexpr float CONTROLLER_Y = 4.f;

constexpr ButtonHotspot pad_button(int action, const wchar_t *symbol, const wchar_t *es, const wchar_t *en,
                                   float image_x, float image_y, float width, float height, bool circle) {
    return {action, symbol, es, en,
            CONTROLLER_X + (image_x - CONTROLLER_CROP.x) * CONTROLLER_SCALE - width / 2,
            CONTROLLER_Y + (image_y - CONTROLLER_CROP.y) * CONTROLLER_SCALE - height / 2,
            width, height, circle};
}

constexpr ButtonHotspot kButtons[ACTION_COUNT] = {
    pad_button(player::SELECT, L"SEL", L"Seleccionar / Mapa", L"Select / Map", 657, 496, 40.f, 18.f, false),
    pad_button(player::L3, L"L3", L"Stick izquierdo (pulsar)", L"Left stick click", 598, 665, 28.f, 28.f, true),
    pad_button(player::R3, L"R3", L"Stick derecho (pulsar)", L"Right stick click", 916, 665, 28.f, 28.f, true),
    pad_button(player::START, L"START", L"Pausa / Opciones", L"Pause / Start", 854, 496, 48.f, 18.f, false),
    pad_button(player::UP, L"▲", L"Cruceta arriba", L"D-Pad up", 432, 422, 24.f, 22.f, false),
    pad_button(player::RIGHT, L"▶", L"Cruceta derecha", L"D-Pad right", 507, 500, 22.f, 22.f, false),
    pad_button(player::DOWN, L"▼", L"Cruceta abajo", L"D-Pad down", 432, 571, 24.f, 22.f, false),
    pad_button(player::LEFT, L"◀", L"Cruceta izquierda", L"D-Pad left", 358, 500, 22.f, 22.f, false),
    pad_button(player::L2, L"L2", L"Gatillo L2 analógico", L"Left trigger L2", 441, 194, 44.f, 15.5f, false),
    pad_button(player::R2, L"R2", L"Gatillo R2 analógico", L"Right trigger R2", 1074, 194, 44.f, 15.5f, false),
    pad_button(player::L1, L"L1", L"Botón superior L1", L"Left shoulder L1", 441, 238, 44.f, 15.5f, false),
    pad_button(player::R1, L"R1", L"Botón superior R1", L"Right shoulder R1", 1074, 238, 44.f, 15.5f, false),
    pad_button(player::TRIANGLE, L"△", L"Triángulo / Acción superior", L"Triangle / North action", 1075, 414, 25.f, 25.f, true),
    pad_button(player::CIRCLE, L"○", L"Círculo / Cancelar", L"Circle / East action", 1163, 499, 25.f, 25.f, true),
    pad_button(player::CROSS, L"✕", L"Cruz / Aceptar / Salto", L"Cross / South action", 1074, 582, 25.f, 25.f, true),
    pad_button(player::SQUARE, L"□", L"Cuadrado / Ataque", L"Square / West action", 988, 499, 25.f, 25.f, true),
    pad_button(player::MOTION_THROW, L"SIX", L"Impulso Sixaxis / Lanzar", L"Sixaxis impulse / Throw", 757, 562, 26.f, 26.f, true),
    pad_button(player::L_UP, L"▲", L"Stick L arriba", L"Left stick up", 598, 580, 20.f, 19.f, false),
    pad_button(player::L_RIGHT, L"▶", L"Stick L derecha", L"Left stick right", 688, 665, 19.f, 19.f, false),
    pad_button(player::L_DOWN, L"▼", L"Stick L abajo", L"Left stick down", 598, 751, 20.f, 19.f, false),
    pad_button(player::L_LEFT, L"◀", L"Stick L izquierda", L"Left stick left", 508, 665, 19.f, 19.f, false),
    pad_button(player::R_UP, L"▲", L"Stick R arriba (Sixaxis)", L"Right stick up (Sixaxis)", 916, 580, 20.f, 19.f, false),
    pad_button(player::R_RIGHT, L"▶", L"Stick R derecha (Sixaxis)", L"Right stick right (Sixaxis)", 1006, 665, 19.f, 19.f, false),
    pad_button(player::R_DOWN, L"▼", L"Stick R abajo (Sixaxis)", L"Right stick down (Sixaxis)", 916, 751, 20.f, 19.f, false),
    pad_button(player::R_LEFT, L"◀", L"Stick R izquierda (Sixaxis)", L"Right stick left (Sixaxis)", 826, 665, 19.f, 19.f, false),
};

const wchar_t *prompt_button_label(const ButtonHotspot &b, ButtonPromptStyle style) {
    if (style == ButtonPromptStyle::Xbox) {
        switch (b.action) {
        case player::SELECT:   return L"VIEW";
        case player::START:    return L"MENU";
        case player::L3:       return L"LS";
        case player::R3:       return L"RS";
        case player::L2:       return L"LT";
        case player::R2:       return L"RT";
        case player::L1:       return L"LB";
        case player::R1:       return L"RB";
        case player::TRIANGLE: return L"Y";
        case player::CIRCLE:   return L"B";
        case player::CROSS:    return L"A";
        case player::SQUARE:   return L"X";
        default: break;
        }
    } else if (style == ButtonPromptStyle::Nintendo) {
        switch (b.action) {
        case player::SELECT:   return L"-";
        case player::START:    return L"+";
        case player::L3:       return L"LS";
        case player::R3:       return L"RS";
        case player::L2:       return L"ZL";
        case player::R2:       return L"ZR";
        case player::L1:       return L"L";
        case player::R1:       return L"R";
        case player::TRIANGLE: return L"X";
        case player::CIRCLE:   return L"A";
        case player::CROSS:    return L"B";
        case player::SQUARE:   return L"Y";
        default: break;
        }
    } else if (style == ButtonPromptStyle::KeyboardMouse) {
        static constexpr wchar_t previous_key[] = {player::KEY_PREVIOUS, L'\0'};
        static constexpr wchar_t next_key[] = {player::KEY_NEXT, L'\0'};
        switch (b.action) {
        case player::SELECT:       return L"Bksp";
        case player::START:        return L"Enter";
        case player::L3:           return L"↕";
        case player::R3:           return L"–";
        case player::UP:           return L"W";
        case player::RIGHT:        return L"D";
        case player::DOWN:         return L"S";
        case player::LEFT:         return L"A";
        case player::L2:           return L"3";
        case player::R2:           return L"Space";
        case player::L1:           return previous_key;
        case player::R1:           return next_key;
        case player::TRIANGLE:     return L"E";
        case player::CIRCLE:       return L"RMB";
        case player::CROSS:        return L"LMB";
        case player::SQUARE:       return L"Q";
        case player::MOTION_THROW: return L"↔";
        default: break;
        }
    }
    return b.ps_name;
}

struct ConflictResult {
    bool conflict = false;
    int other_action = -1;
};

ConflictResult check_conflict(int action, bool is_gamepad, const BindingMap &map) {
    ConflictResult res{};
    const auto &target = map[action];
    if (target.kind == BindingKind::None)
        return res;
    for (int i = 0; i < ACTION_COUNT; ++i) {
        if (i == action)
            continue;
        // Allowed intentional shared mappings:
        // 1. R3 (stick click) and MOTION_THROW (Sixaxis gesture impulse) share the same button on gamepad
        if (is_gamepad && ((action == R3 && i == MOTION_THROW) || (action == MOTION_THROW && i == R3)))
            continue;
        // 2. Right stick directions feed Sixaxis ball tilt directly without conflict
        if (action >= R_UP && action <= R_LEFT && (i == MOTION_THROW || i == R3))
            continue;
        if ((action == MOTION_THROW || action == R3) && i >= R_UP && i <= R_LEFT)
            continue;

        if (map[i].kind == target.kind && map[i].code == target.code) {
            res.conflict = true;
            res.other_action = i;
            return res;
        }
    }
    return res;
}

int hit_test_button(float mx, float my) {
    for (int i = 0; i < ACTION_COUNT; ++i) {
        const auto &b = kButtons[i];
        if (b.is_circle) {
            float cx = b.x + b.w / 2.f, cy = b.y + b.h / 2.f;
            float r = b.w / 2.f;
            float dx = mx - cx, dy = my - cy;
            if (dx * dx + dy * dy <= r * r)
                return b.action;
        } else {
            if (mx >= b.x && mx <= b.x + b.w && my >= b.y && my <= b.y + b.h)
                return b.action;
        }
    }
    return -1;
}

void draw_gamepad(Gdiplus::Graphics &g, int width, int height) {
    using namespace Gdiplus;
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);

    g.Clear(Color(255, 15, 14, 17));
    const float scale = std::min(float(width) / CANVAS_WIDTH, float(height) / CANVAS_HEIGHT);
    g.ScaleTransform(scale, scale);

    Pen border(Color(255, 65, 49, 55));
    g.DrawRectangle(&border, RectF(0.5f, 0.5f, CANVAS_WIDTH - 1.f, CANVAS_HEIGHT - 1.f));

    if (auto *picture = launcher_theme::controller_image()) {
        g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
        g.SetPixelOffsetMode(PixelOffsetModeHighQuality);
        ImageAttributes edges;
        edges.SetWrapMode(WrapModeTileFlipXY);
        g.DrawImage(picture, RectF(CONTROLLER_X, CONTROLLER_Y, CONTROLLER_CROP.width * CONTROLLER_SCALE,
                                   CONTROLLER_CROP.height * CONTROLLER_SCALE),
                    CONTROLLER_CROP.x, CONTROLLER_CROP.y, CONTROLLER_CROP.width, CONTROLLER_CROP.height,
                    UnitPixel, &edges);
    }

    const bool is_gamepad = !editing_keyboard();
    const auto &bindings = edited_bindings();
    const auto prompt_style = is_gamepad ? prompt_style_for_gamepad_profile(edited_gamepad_profile())
                                        : ButtonPromptStyle::KeyboardMouse;

    Font sym_font(L"Segoe UI", 12.f, FontStyleBold, UnitPixel);
    Font small_sym_font(L"Segoe UI", 10.5f, FontStyleBold, UnitPixel);
    StringFormat sf_center;
    sf_center.SetAlignment(StringAlignmentCenter);
    sf_center.SetLineAlignment(StringAlignmentCenter);

    for (int i = 0; i < ACTION_COUNT; ++i) {
        const auto &b = kButtons[i];
        bool is_sel = (selected_action == b.action);
        bool is_hov = (hover_action == b.action);
        bool is_cap = (capture == b.action);
        ConflictResult cr = check_conflict(b.action, is_gamepad, bindings);

        Color fill_col = is_cap ? Color(255, 95, 75, 20)
                       : is_sel ? Color(255, 70, 52, 16)
                       : is_hov ? Color(250, 106, 42, 56)
                       : cr.conflict ? Color(255, 80, 25, 30)
                       : Color(230, 35, 30, 36);

        Color border_col = is_cap ? Color(255, 238, 193, 97)
                         : is_sel ? Color(255, 238, 193, 97)
                         : cr.conflict ? Color(255, 240, 65, 65)
                         : is_hov ? Color(255, 222, 125, 141)
                         : Color(255, 100, 75, 82);

        float pen_w = (is_sel || is_cap || cr.conflict) ? 2.0f : 1.0f;
        SolidBrush btn_brush(fill_col);
        Pen btn_pen(border_col, pen_w);

        RectF r(b.x, b.y, b.w, b.h);
        if (b.is_circle) {
            g.FillEllipse(&btn_brush, r);
            g.DrawEllipse(&btn_pen, r);
        } else {
            g.FillRectangle(&btn_brush, r);
            g.DrawRectangle(&btn_pen, r);
        }

        Color sym_col = Color(255, 240, 245, 255);
        if (prompt_style == ButtonPromptStyle::Xbox) {
            if (b.action == player::TRIANGLE)
                sym_col = Color(255, 245, 200, 60);
            else if (b.action == player::CIRCLE)
                sym_col = Color(255, 240, 75, 75);
            else if (b.action == player::CROSS)
                sym_col = Color(255, 75, 215, 95);
            else if (b.action == player::SQUARE)
                sym_col = Color(255, 70, 165, 255);
            else if (b.action == player::MOTION_THROW)
                sym_col = Color(255, 238, 193, 97);
        } else if (prompt_style == ButtonPromptStyle::Nintendo) {
            if (b.action == player::TRIANGLE)
                sym_col = Color(255, 225, 230, 240);
            else if (b.action == player::CIRCLE)
                sym_col = Color(255, 245, 85, 85);
            else if (b.action == player::CROSS)
                sym_col = Color(255, 245, 195, 75);
            else if (b.action == player::SQUARE)
                sym_col = Color(255, 95, 185, 255);
            else if (b.action == player::MOTION_THROW)
                sym_col = Color(255, 238, 193, 97);
        } else if (prompt_style == ButtonPromptStyle::PlayStation) {
            if (b.action == player::TRIANGLE)
                sym_col = Color(255, 70, 220, 120);
            else if (b.action == player::CIRCLE)
                sym_col = Color(255, 245, 70, 70);
            else if (b.action == player::CROSS)
                sym_col = Color(255, 65, 180, 255);
            else if (b.action == player::SQUARE)
                sym_col = Color(255, 240, 110, 190);
            else if (b.action == player::MOTION_THROW)
                sym_col = Color(255, 238, 193, 97);
        }

        SolidBrush sym_brush(sym_col);
        const bool mouse_label = prompt_style == ButtonPromptStyle::KeyboardMouse &&
                                 (b.action == player::CROSS || b.action == player::CIRCLE);
        const Font &label_font = (mouse_label || b.action == player::SELECT || b.action == player::START)
                                 ? small_sym_font : sym_font;
        g.DrawString(prompt_button_label(b, prompt_style), -1, &label_font, r, &sf_center, &sym_brush);

        // Conflict exclamation badge
        if (cr.conflict) {
            SolidBrush warn_bg(Color(255, 230, 50, 50));
            g.FillEllipse(&warn_bg, RectF(b.x + b.w - 8.f, b.y - 4.f, 10.f, 10.f));
            SolidBrush warn_txt(Color(255, 255, 255, 255));
            Font warn_font(L"Segoe UI", 8.5f, FontStyleBold, UnitPixel);
            g.DrawString(L"!", -1, &warn_font, RectF(b.x + b.w - 8.f, b.y - 4.f, 10.f, 10.f), &sf_center, &warn_txt);
        }
    }

    // Inspector Panel Card at the bottom (y = 282 .. 358)
    SolidBrush panel_bg(Color(255, 28, 25, 29));
    Pen panel_border(Color(255, 68, 53, 59), 1.0f);
    g.FillRectangle(&panel_bg, RectF(12.f, 282.f, 604.f, 76.f));
    g.DrawRectangle(&panel_border, RectF(12.f, 282.f, 604.f, 76.f));

    int cur_act = (selected_action >= 0 && selected_action < ACTION_COUNT) ? selected_action : player::CROSS;
    const auto &cur_b = kButtons[cur_act];
    ConflictResult cur_cr = check_conflict(cur_act, is_gamepad, bindings);

    Font head_font(L"Segoe UI", 14.5f, FontStyleBold, UnitPixel);
    Font sub_font(L"Segoe UI", 12.f, FontStyleRegular, UnitPixel);
    Font val_font(L"Segoe UI", 14.f, FontStyleBold, UnitPixel);

    // Left info sub-box
    SolidBrush gold_txt(Color(255, 238, 193, 97));
    SolidBrush white_txt(Color(255, 240, 245, 255));
    SolidBrush dim_txt(Color(255, 182, 170, 173));

    std::wstring title = std::wstring(prompt_button_label(cur_b, prompt_style)) + L" — " +
                         (ui_english ? cur_b.desc_en : cur_b.desc_es);
    g.DrawString(title.c_str(), -1, &head_font, PointF(24.f, 290.f), &gold_txt);

    const auto binding = bindings[cur_act];
    std::wstring b_text = binding_name(binding, ui_english);
    if (is_gamepad && binding.kind == BindingKind::Button) {
        for (const auto action : {TRIANGLE, CIRCLE, CROSS, SQUARE}) {
            if (binding == default_gamepad_bindings()[action]) {
                b_text = prompt_button_label(kButtons[action], prompt_style);
                break;
            }
        }
    }
    const wchar_t *binding_caption = S(L"Asignación actual: [ ", L"Current binding: [ ");
    std::wstring bind_label = binding_caption + b_text + L" ]";
    g.DrawString(bind_label.c_str(), -1, &val_font, PointF(24.f, 315.f), &white_txt);

    const auto *device = is_gamepad ? capture_gamepad() : nullptr;
    std::wstring dev_mode_str = device ? utf8_wide(device->name)
        : is_gamepad ? S(L"Conecta un mando de este perfil", L"Connect a controller for this profile")
                     : S(L"Editando teclado y ratón", L"Editing keyboard and mouse");
    g.DrawString(dev_mode_str.c_str(), -1, &sub_font, PointF(24.f, 336.f), &dim_txt);

    // Right status / alert sub-box (x = 336 .. 608)
    RectF status_card(336.f, 288.f, 272.f, 64.f);
    if (capture == cur_act) {
        SolidBrush cap_bg(Color(255, 65, 50, 15));
        Pen cap_pen(Color(255, 238, 193, 97), 1.5f);
        g.FillRectangle(&cap_bg, status_card);
        g.DrawRectangle(&cap_pen, status_card);

        SolidBrush cap_head(Color(255, 255, 220, 120));
        g.DrawString(S(L"Pulsa una entrada", L"Press an input"), -1, &head_font, PointF(344.f, 294.f), &cap_head);
        g.DrawString(S(L"Pulsa una tecla, botón o eje.\nEsc cancela · Supr desasigna.",
                       L"Press a key, button, or axis.\nEsc cancels · Del clears."),
                     -1, &sub_font, PointF(344.f, 314.f), &white_txt);
    } else if (cur_cr.conflict) {
        SolidBrush cr_bg(Color(255, 65, 20, 25));
        Pen cr_pen(Color(255, 240, 60, 60), 1.5f);
        g.FillRectangle(&cr_bg, status_card);
        g.DrawRectangle(&cr_pen, status_card);

        SolidBrush cr_head(Color(255, 255, 90, 90));
        g.DrawString(S(L"Conflicto de asignación", L"Binding conflict"), -1, &head_font, PointF(344.f, 294.f), &cr_head);
        std::wstring other_name = action_name(cur_cr.other_action, ui_english);
        std::wstring cr_desc = S(L"Coincide con: ", L"Clashes with: ") + other_name;
        g.DrawString(cr_desc.c_str(), -1, &sub_font, PointF(344.f, 316.f), &white_txt);
    } else {
        g.DrawString(L"Sixaxis", -1, &head_font, PointF(344.f, 294.f), &gold_txt);
        g.DrawString(sensor_status.c_str(), -1, &sub_font, RectF(344.f, 316.f, 260.f, 34.f), nullptr, &dim_txt);
    }
}

LRESULT CALLBACK canvas_wndproc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(hwnd, &ps);
        RECT r;
        GetClientRect(hwnd, &r);
        int w = r.right - r.left, h = r.bottom - r.top;
        if (w > 0 && h > 0) {
            HDC mem_dc = CreateCompatibleDC(dc);
            HBITMAP mem_bm = CreateCompatibleBitmap(dc, w, h);
            HGDIOBJ old_bm = SelectObject(mem_dc, mem_bm);
            {
                Gdiplus::Graphics g(mem_dc);
                draw_gamepad(g, w, h);
            }
            BitBlt(dc, 0, 0, w, h, mem_dc, 0, 0, SRCCOPY);
            SelectObject(mem_dc, old_bm);
            DeleteObject(mem_bm);
            DeleteDC(mem_dc);
        }
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_MOUSEMOVE: {
        RECT r;
        GetClientRect(hwnd, &r);
        const float scale = std::min(float(r.right) / CANVAS_WIDTH, float(r.bottom) / CANVAS_HEIGHT);
        const int hit = scale > 0 ? hit_test_button(GET_X_LPARAM(lp) / scale, GET_Y_LPARAM(lp) / scale) : -1;
        if (hit != hover_action) {
            TRACKMOUSEEVENT tracking{sizeof(tracking), TME_LEAVE, hwnd, 0};
            TrackMouseEvent(&tracking);
            hover_action = hit;
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        SetCursor(LoadCursor(nullptr, hit >= 0 ? IDC_HAND : IDC_ARROW));
        return 0;
    }
    case WM_LBUTTONDOWN: {
        RECT r;
        GetClientRect(hwnd, &r);
        const float scale = std::min(float(r.right) / CANVAS_WIDTH, float(r.bottom) / CANVAS_HEIGHT);
        const int hit = scale > 0 ? hit_test_button(GET_X_LPARAM(lp) / scale, GET_Y_LPARAM(lp) / scale) : -1;
        if (hit >= 0) {
            selected_action = hit;
            capture = hit;
            capture_start = GetTickCount64();
            capture_armed = false;
            InvalidateRect(hwnd, nullptr, FALSE);
            SetFocus(window);
            message(S(L"Suelta los controles y pulsa una tecla, botón o eje. Esc cancela; Supr borra.",
                      L"Release controls and press a key, button, or axis. Esc cancels; Del clears."));
        }
        return 0;
    }
    case WM_MOUSELEAVE:
        hover_action = -1;
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
    case WM_SETCURSOR:
        if (hover_action >= 0) {
            SetCursor(LoadCursor(nullptr, IDC_HAND));
            return TRUE;
        }
        break;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

void create_controls() {
    apply_ui_language();
    current_build_tab = -1;
    add(L"BUTTON", S(L"Ajustes", L"Settings"), ID_TAB_SETTINGS, 444, 52, 114, 34, WS_TABSTOP);
    add(L"BUTTON", L"Mods", ID_TAB_MODS, 566, 52, 114, 34, WS_TABSTOP);
    label(S(L"Idioma", L"Language"), 700, 26, 138);
    HWND ui_lang_combo = combo(ID_UI_LANG, 700, 48, 138, {});
    for (const auto &code : ui_language_codes()) {
        const std::wstring text = ui_language_label(code);
        SendMessageW(ui_lang_combo, CB_ADDSTRING, 0, (LPARAM)text.c_str());
    }
    label(S(L"Tema", L"Theme"), 848, 26, 128);
    HWND theme_combo = combo(ID_LAUNCHER_THEME, 848, 48, 128, {});
    for (const auto &option : theme_options())
        SendMessageW(theme_combo, CB_ADDSTRING, 0, (LPARAM)option.label.c_str());

    current_build_tab = static_cast<int>(LauncherTab::Settings);
    label(S(L"Pantalla y gráficos", L"Display and graphics"), 32, 136, 270);
    label(S(L"Resolución interna", L"Internal resolution"), 32, 170, 270);
    combo(ID_OUTPUT, 32, 191, 268,
          {S(L"720p (original)", L"720p (original)"), L"1080p", L"1440p", L"2160p (4K)"});
    label(S(L"Modo de pantalla", L"Display mode"), 32, 225, 270);
    combo(ID_WINDOW, 32, 246, 268,
          {S(L"Ventana", L"Windowed"), S(L"Ventana sin bordes", L"Borderless window"),
           S(L"Pantalla completa", L"Fullscreen")});
    label(S(L"Fluidez de imagen", L"Frame generation"), 32, 280, 270);
    combo(ID_FRAME_GEN, 32, 301, 268,
          {S(L"30 FPS nativos (recomendado)", L"30 native FPS (recommended)"),
           S(L"FSR 3.1 · Hasta 60 FPS visuales", L"FSR 3.1 · Up to 60 displayed FPS")});
    add(L"STATIC", S(L"30 FPS nativos; FSR 3.1 interpola en combates compatibles.",
                     L"30 native FPS; FSR 3.1 interpolates in compatible battles."),
        0, 32, 339, 268, 40);
    label(S(L"Idioma del juego", L"Game language"), 32, 388, 131);
    {
        HWND lang_combo = combo(ID_LANG, 168, 384, 132, {}, 270);
        for (const auto &code : active_language_codes()) {
            const std::wstring text = language_label(code);
            SendMessageW(lang_combo, CB_ADDSTRING, 0, (LPARAM)text.c_str());
        }
    }
    add(L"BUTTON", S(L"Texturas HD", L"HD textures"), ID_HD_TEX, 32, 427, 150, 24,
        BS_AUTOCHECKBOX | WS_TABSTOP);
    add(L"BUTTON", S(L"Instalar", L"Install"), ID_HD_INSTALL, 188, 425, 112, 26, WS_TABSTOP);

    label(S(L"Filtro anisotrópico", L"Anisotropic filter"), 32, 469, 131);
    combo(ID_ANISO, 168, 465, 132, {L"1×", L"2×", L"4×", L"8×", L"16×"});
    label(S(L"Antialiasing", L"Antialiasing"), 32, 509, 131);
    combo(ID_AA_MODE, 168, 505, 132, {L"SMAA", S(L"Desactivado", L"Off")});
    label(S(L"Sesgo LOD", L"LOD bias"), 32, 549, 131);
    combo(ID_LOD_BIAS, 168, 545, 132, {L"0", L"-0.25", L"-0.5", L"-1"});
    label(S(L"Color", L"Colour"), 32, 589, 131);
    combo(ID_GRADE, 168, 585, 132, {S(L"Original", L"Original"), S(L"Vivo", L"Vivid"), L"Anime"});

    add(L"STATIC", L"", ID_UPDATE_INFO, 32, 620, 268, 54);
    add(L"BUTTON", S(L"Descargar actualización", L"Download update"), ID_UPDATE_OPEN, 32, 682, 268, 36, WS_TABSTOP);
    add(L"BUTTON", S(L"Saltar vídeos de inicio", L"Skip startup videos"),
        ID_SKIP_INTRO, 32, 728, 268, 24, BS_AUTOCHECKBOX | WS_TABSTOP);

    label(S(L"Controles", L"Controls"), 348, 136, 136);
    label(S(L"Alternar R2", L"Toggle R2"), 348, 173, 112);
    combo(ID_TOGGLE_STEER, 465, 169, 163,
          {S(L"Apagado", L"Off"), S(L"Encendido", L"On")});
    label(S(L"Mando", L"Controller"), 646, 173, 103);
    combo(ID_DEVICE, 751, 169, 217, {S(L"Buscando mandos…", L"Searching for controllers…")});
    label(S(L"Perfil Sixaxis", L"Sixaxis profile"), 348, 213, 112);
    combo(ID_SIXAXIS_PROFILE, 465, 209, 163,
          {S(L"Suave / Preciso", L"Smooth / Precise"), S(L"Estándar", L"Standard"),
           S(L"Rápido", L"Fast"), S(L"Personalizado", L"Custom")});
    label(S(L"Modo Sixaxis", L"Sixaxis mode"), 646, 213, 103);
    combo(ID_MOTION_MODE, 751, 209, 217,
          {S(L"Híbrido (Auto)", L"Hybrid (Auto)"), S(L"Solo sensores", L"Sensors only"),
           S(L"Solo stick R", L"Right stick only")});
    label(S(L"Iconos de J1", L"P1 button icons"), 348, 253, 115);
    combo(ID_BUTTON_PROMPTS, 465, 249, 163,
          {S(L"Automático", L"Auto"), L"PlayStation", L"Xbox", L"Nintendo",
           prompt_style_display_name(ButtonPromptStyle::KeyboardMouse)});
    label(S(L"Editar mapeo", L"Edit mapping"), 646, 253, 103);
    combo(ID_MAP_MODE, 751, 249, 217, {});

    label(S(L"Sensibilidad Sixaxis", L"Sixaxis sensitivity"), 348, 291, 143);
    slider(ID_GYRO_SENS, 344, 310, 147, 10, 500, 100);
    label(S(L"Zona muerta", L"Deadzone"), 507, 291, 143);
    slider(ID_DEADZONE, 503, 310, 147, 2, 50, 15);
    label(S(L"Suavizado Sixaxis", L"Sixaxis smoothing"), 666, 291, 143);
    slider(ID_SIXAXIS_SMOOTH, 662, 310, 147, 0, 100, 45);
    label(S(L"Sensibilidad del ratón", L"Mouse sensitivity"), 825, 291, 148);
    slider(ID_SENSITIVITY, 821, 310, 147, 5, 200, 50);

    add(L"STATIC", L"", ID_BUTTON_PROMPTS_STATUS, 348, 348, 225, 40);
    add(L"BUTTON", S(L"Usar teclado y ratón\ncomo mando", L"Use keyboard and mouse\nas a controller"),
        ID_PC_CONTROLS, 590, 344, 218, 44, BS_AUTOCHECKBOX | BS_MULTILINE | WS_TABSTOP);
    add(L"BUTTON", S(L"Restaurar mapeo", L"Reset mapping"), ID_DEFAULTS, 822, 350, 146, 32, WS_TABSTOP);

    WNDCLASSW canvas_class{};
    canvas_class.lpfnWndProc = canvas_wndproc;
    canvas_class.hInstance = GetModuleHandleW(nullptr);
    canvas_class.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    canvas_class.lpszClassName = L"bakugan_gamepad_canvas";
    RegisterClassW(&canvas_class);

    constexpr int canvas_x = 344, canvas_y = 395;
    gamepad_canvas = CreateWindowExW(0, canvas_class.lpszClassName, L"", WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS,
                                     canvas_x, canvas_y, CANVAS_WIDTH, CANVAS_HEIGHT, window,
                                     (HMENU)ID_GAMEPAD_CANVAS, GetModuleHandleW(nullptr), nullptr);
    controls.push_back({gamepad_canvas, canvas_x, canvas_y, CANVAS_WIDTH, CANVAS_HEIGHT, false,
                        static_cast<int>(LauncherTab::Settings)});

    current_build_tab = static_cast<int>(LauncherTab::Mods);
    label(S(L"Gestor de mods", L"Mods manager"), 36, 132, 220);
    add(L"STATIC", L"", ID_MODS_SUMMARY, 250, 132, 480, 22);
    add(L"BUTTON", S(L"Buscar actualizaciones", L"Check updates"), ID_MODS_REFRESH, 748, 128, 212, 30, WS_TABSTOP);

    add(L"LISTBOX", L"", ID_MODS_LIST, 36, 174, 344, 412,
        WS_VSCROLL | WS_BORDER | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT | WS_TABSTOP);

    add(L"STATIC", L"", ID_MOD_TITLE, 404, 178, 556, 26);
    add(L"STATIC", L"", ID_MOD_DESC, 404, 212, 556, 108);
    add(L"STATIC", L"", ID_MOD_STATUS, 404, 330, 556, 24);
    add(L"BUTTON", S(L"Activar este mod", L"Enable this mod"), ID_MOD_ENABLE, 404, 362, 556, 26,
        BS_AUTOCHECKBOX | WS_TABSTOP);
    add(L"BUTTON", S(L"Instalar", L"Install"), ID_MOD_ACTION, 404, 402, 168, 34, WS_TABSTOP);
    add(L"BUTTON", S(L"Quitar", L"Remove"), ID_MOD_REMOVE, 586, 402, 136, 34, WS_TABSTOP);
    add(L"BUTTON", L"", ID_MOD_EXTRA, 736, 402, 190, 34, WS_TABSTOP);
    add(L"STATIC", L"", ID_MOD_HINT, 404, 452, 556, 92);
    add(L"STATIC", L"", ID_CARD_INFO, 404, 212, 556, 50);
    add(L"BUTTON", L"Anime", ID_CARD_ANIME, 404, 270, 268, 248, WS_TABSTOP);
    add(L"BUTTON", L"Anime HD", ID_CARD_HD, 692, 270, 268, 248, WS_TABSTOP);
    add(L"BUTTON", S(L"Usar cartas originales", L"Use original cards"),
        ID_CARD_ORIGINAL, 404, 536, 556, 38, WS_TABSTOP);
    add(L"BUTTON", S(L"Actualizar cartas", L"Update cards"), ID_CARD_UPDATE, 404, 590, 268, 40, WS_TABSTOP);

    add(L"STATIC", S(L"Dificultad", L"Difficulty"), ID_CHALLENGE_LABEL, 404, 362, 240, 24);
    combo(ID_CHALLENGE_MODE, 404, 390, 240,
          {L"Normal", L"Hard", L"Nuzlocke", L"Randomlock"});
    add(L"STATIC", S(L"Semilla (0 = auto)", L"Seed (0 = auto)"), ID_CHALLENGE_SEED_LABEL,
        674, 362, 266, 24);
    add(L"EDIT", L"0", ID_CHALLENGE_SEED, 674, 390, 266, 28,
        WS_BORDER | ES_NUMBER | ES_AUTOHSCROLL | WS_TABSTOP);

    add(L"BUTTON", S(L"Abrir carpeta de mods", L"Open mods folder"), ID_MODS_OPEN_DIR, 36, 694, 220, 34, WS_TABSTOP);
    add(L"BUTTON", S(L"Carpeta de datos…", L"Data folder…"), ID_DATA_DIR, 270, 694, 220, 34, WS_TABSTOP);

    current_build_tab = -1;
    status = add(L"STATIC", L"", 0, 24, 806, 608, 42);
    add(L"BUTTON", S(L"Guardar ajustes", L"Save settings"), ID_SAVE, 650, 798, 155, 44, WS_TABSTOP);
    add(L"BUTTON", S(L"Jugar", L"Play"), ID_PLAY, 825, 798, 149, 44, BS_DEFPUSHBUTTON | WS_TABSTOP);

    fill_controls();
    set_active_tab(active_tab);
    SetTimer(window, 1, 16, nullptr);
}

void rebuild_controls() {
    if (capture >= 0)
        finish_capture({}, true);
    for (auto &c : controls)
        DestroyWindow(c.hwnd);
    controls.clear();
    create_controls();
    layout();
}

LRESULT CALLBACK wndproc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT paint;
        HDC dc = BeginPaint(hwnd, &paint);
        launcher_theme::paint(hwnd, dc, active_tab == LauncherTab::Mods);
        EndPaint(hwnd, &paint);
        return 0;
    }
    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLORBTN:
    case WM_CTLCOLORLISTBOX: {
        HBRUSH brush = launcher_theme::control_color((HWND)lp, (HDC)wp, (HWND)lp == status);
        if (msg == WM_CTLCOLORSTATIC && (HWND)lp == GetDlgItem(window, ID_UPDATE_INFO))
            SetTextColor((HDC)wp, launcher_theme::highlight_color());
        if (msg == WM_CTLCOLORSTATIC && (HWND)lp == GetDlgItem(window, ID_MODS_SUMMARY)) {
            int upd = 0, nw = 0;
            count_mod_alerts(upd, nw);
            if (upd + nw > 0)
                SetTextColor((HDC)wp, launcher_theme::highlight_color());
        }
        return (LRESULT)brush;
    }
    case WM_MEASUREITEM:
        if (auto *item = reinterpret_cast<MEASUREITEMSTRUCT *>(lp); item->CtlType == ODT_COMBOBOX) {
            item->itemHeight = 24;
            return TRUE;
        }
        break;
    case WM_DRAWITEM: {
        const auto &item = *reinterpret_cast<DRAWITEMSTRUCT *>(lp);
        if (item.CtlType == ODT_BUTTON) {
            if (wp >= ID_CARD_ORIGINAL && wp <= ID_CARD_HD) {
                const int style = static_cast<int>(wp) - ID_CARD_ORIGINAL;
                auto *preview = style ? launcher_theme::card_image(style, card_pack(style)) : nullptr;
                launcher_theme::draw_button(item, config.card_style == style, preview);
                return TRUE;
            }
            bool action_primary = false;
            if (wp == ID_MOD_ACTION && selected_mod_index >= 0 &&
                selected_mod_index < static_cast<int>(mod_catalog.size())) {
                const auto &e = mod_catalog[selected_mod_index];
                action_primary = bakugan::mods::has_update(e, inspect_mod_state(e));
            }
            const bool is_primary =
                wp == ID_PLAY || wp == ID_UPDATE_OPEN || action_primary ||
                (wp == ID_TAB_SETTINGS && active_tab == LauncherTab::Settings) ||
                (wp == ID_TAB_MODS && active_tab == LauncherTab::Mods);
            launcher_theme::draw_button(item, is_primary);
            return TRUE;
        }
        if (item.CtlType == ODT_COMBOBOX) {
            launcher_theme::draw_combo(item);
            return TRUE;
        }
        break;
    }
    case WM_CREATE:
        window = hwnd;
        create_controls();
        return 0;
    case WM_SIZE:
        if (!controls.empty() && wp != SIZE_MINIMIZED)
            layout();
        return 0;
    case WM_GETMINMAXINFO: {
        auto *bounds = reinterpret_cast<MINMAXINFO *>(lp);
        MONITORINFO monitor{sizeof(monitor)};
        if (GetMonitorInfoW(MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST), &monitor)) {
            const UINT dpi = GetDpiForWindow(hwnd);
            RECT minimum{0, 0, MulDiv(750, dpi, 96), MulDiv(645, dpi, 96)};
            AdjustWindowRectExForDpi(&minimum, WINDOW_STYLE, FALSE, 0, dpi);
            bounds->ptMinTrackSize.x = std::min(minimum.right - minimum.left, monitor.rcWork.right - monitor.rcWork.left);
            bounds->ptMinTrackSize.y = std::min(minimum.bottom - minimum.top, monitor.rcWork.bottom - monitor.rcWork.top);
        }
        return 0;
    }
    case WM_DPICHANGED: {
        const auto &suggested = *reinterpret_cast<const RECT *>(lp);
        if (!fullscreen) {
            SetWindowPos(hwnd, nullptr, suggested.left, suggested.top, suggested.right - suggested.left,
                         suggested.bottom - suggested.top, SWP_NOZORDER | SWP_NOACTIVATE);
        }
        return 0;
    }
    case WM_DISPLAYCHANGE: {
        MONITORINFO monitor{sizeof(monitor)};
        if (fullscreen && GetMonitorInfoW(MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST), &monitor))
            size_fullscreen_window(monitor.rcMonitor);
        return 0;
    }
    case WM_TIMER: {
        static ULONGLONG next = 0;
        if (GetTickCount64() >= next) {
            if (capture < 0)
                refresh_devices();
            next = GetTickCount64() + 500;
        } else
            SDL_UpdateGamepads();
        poll_capture();
        return 0;
    }
    case WM_HSCROLL: {
        HWND slider_hwnd = (HWND)lp;
        if (slider_hwnd == GetDlgItem(window, ID_GYRO_SENS) ||
            slider_hwnd == GetDlgItem(window, ID_DEADZONE) ||
            slider_hwnd == GetDlgItem(window, ID_SIXAXIS_SMOOTH)) {
            choose(ID_SIXAXIS_PROFILE, (int)SixaxisProfile::Custom);
        }
        return 0;
    }
    case WM_COMMAND: {
        int id = LOWORD(wp);
        if (id == ID_MAP_MODE && HIWORD(wp) == CBN_SELCHANGE) {
            if (capture >= 0)
                finish_capture({}, true);
            const int selection = selected(ID_MAP_MODE);
            if (selection >= 0)
                mapping_to_edit = selection;
            update_bindings();
        } else if (id == ID_SIXAXIS_PROFILE && HIWORD(wp) == CBN_SELCHANGE) {
            int p = std::clamp(selected(ID_SIXAXIS_PROFILE), 0, 3);
            if (p < (int)SixaxisProfile::Custom) {
                apply_sixaxis_profile(config, (SixaxisProfile)p);
                sync_sixaxis_sliders();
            }
        } else if (id == ID_MOTION_MODE && HIWORD(wp) == CBN_SELCHANGE) {
            config.motion = (MotionMode)std::clamp(selected(ID_MOTION_MODE), 0, 2);
            refresh_devices();
        } else if (id == ID_DEVICE && HIWORD(wp) == CBN_SELCHANGE) {
            if (capture >= 0)
                finish_capture({}, true);
            read_device();
            refresh_devices();
            update_bindings();
        } else if (id == ID_BUTTON_PROMPTS && HIWORD(wp) == CBN_SELCHANGE) {
            config.button_prompts = button_prompt_values[std::clamp(
                selected(ID_BUTTON_PROMPTS), 0, static_cast<int>(std::size(button_prompt_values)) - 1)];
            last_prompt_style = active_prompt_style();
            update_prompt_style_label();
            update_bindings();
        } else if (id == ID_PC_CONTROLS && HIWORD(wp) == BN_CLICKED) {
            if (capture >= 0)
                finish_capture({}, true);
            config.pc_controls = checked(ID_PC_CONTROLS);
            sync_mapping_modes();
            last_prompt_style = active_prompt_style();
            update_prompt_style_label();
        } else if (id == ID_TOGGLE_STEER && HIWORD(wp) == CBN_SELCHANGE) {
            config.toggle_steer_rolling = selected(ID_TOGGLE_STEER) == 1;
            if (config.toggle_steer_rolling)
                message(S(L"Control al rodar: pulsa R2 una vez para dirigir y otra para soltar.",
                          L"Rolling steer: press R2 once to steer and again to release."));
            else
                message(S(L"Control al rodar: mantener R2 pulsado (original de PS3).",
                          L"Rolling steer: hold R2 continuously (original PS3 behavior)."));
        } else if (id == ID_HD_TEX && HIWORD(wp) == BN_CLICKED) {
            config.hd_textures = checked(ID_HD_TEX);
            if (!config.hd_textures)
                message(S(L"Texturas HD desactivadas. Pulsa Guardar o Jugar para aplicarlo.",
                          L"HD textures off. Press Save or Play to apply it."));
            else if (!hd_pack_installed())
                message(S(L"El pack HD aún no está instalado: pulsa Instalar para descargarlo.",
                          L"The HD pack is not installed yet: press Install to download it."));
            else
                message(S(L"Texturas HD activadas. Pulsa Guardar o Jugar para aplicarlo.",
                          L"HD textures on. Press Save or Play to apply it."));
        } else if (id == ID_HD_INSTALL)
            toggle_hd_pack();
        else if (id == ID_TAB_SETTINGS)
            set_active_tab(LauncherTab::Settings);
        else if (id == ID_TAB_MODS)
            set_active_tab(LauncherTab::Mods);
        else if (id == ID_MODS_REFRESH)
            start_mod_catalog_check(window, true);
        else if (id == ID_MODS_LIST && HIWORD(wp) == LBN_SELCHANGE) {
            const int sel = static_cast<int>(SendMessageW(GetDlgItem(window, ID_MODS_LIST), LB_GETCURSEL, 0, 0));
            if (sel >= 0 && sel < static_cast<int>(mod_catalog.size())) {
                selected_mod_index = sel;
                refresh_selected_mod_ui();
            }
        } else if (id >= ID_CARD_ORIGINAL && id <= ID_CARD_HD && HIWORD(wp) == BN_CLICKED) {
            config.card_style = id - ID_CARD_ORIGINAL;
            refresh_mods_list();
            refresh_selected_mod_ui();
            message(S(L"Selección de cartas lista. Pulsa Guardar o Jugar para aplicarla.",
                      L"Card style selected. Press Save or Play to apply it."));
        } else if (id == ID_MOD_ENABLE && HIWORD(wp) == BN_CLICKED) {
            if (selected_mod_index >= 0 && selected_mod_index < static_cast<int>(mod_catalog.size())) {
                const auto &entry = mod_catalog[selected_mod_index];
                if (is_mod_toggleable(entry)) {
                    const bool on = checked(ID_MOD_ENABLE);
                    if (on && entry.kind == "female_mc" &&
                        (mod_busy || is_mod_remotely_disabled(entry) ||
                         !bakugan::mods::is_port_compatible(entry, BAKUGAN_VERSION) ||
                         !inspect_mod_state(entry).installed))
                        return 0;
                    set_mod_enabled(entry, on);
                    refresh_mods_list();
                    refresh_selected_mod_ui();
                    message(mod_display_name(entry) +
                            (on ? S(L" activado. Pulsa Guardar o Jugar para aplicarlo.",
                                    L" enabled. Press Save or Play to apply it.")
                                : S(L" desactivado. Pulsa Guardar o Jugar para aplicarlo.",
                                    L" disabled. Press Save or Play to apply it.")));
                }
            }
        } else if (id == ID_CARD_UPDATE) {
            if (selected_mod_index >= 0 &&
                selected_mod_index < static_cast<int>(mod_catalog.size()))
                start_mod_download(mod_catalog[selected_mod_index]);
        } else if (id == ID_MOD_ACTION)
            trigger_selected_mod_action();
        else if (id == ID_MOD_REMOVE) {
            if (selected_mod_index >= 0 && selected_mod_index < static_cast<int>(mod_catalog.size()))
                remove_mod_entry(mod_catalog[selected_mod_index]);
        } else if (id == ID_MOD_EXTRA)
            trigger_selected_mod_extra();
        else if (id == ID_MODS_OPEN_DIR)
            open_mods_folder();
        else if (id == ID_DATA_DIR)
            choose_data_folder();
        else if (id == ID_SKIP_INTRO && HIWORD(wp) == BN_CLICKED)
            config.skip_intro = checked(ID_SKIP_INTRO);
        else if (id == ID_CHALLENGE_MODE && HIWORD(wp) == CBN_SELCHANGE) {
            const int mode = selected(ID_CHALLENGE_MODE);
            const int max_modes = challenge_extra_modes_unlocked()
                ? static_cast<int>(std::size(kChallengeValues))
                : 2;
            if (mode >= 0 && mode < max_modes) {
                config.challenge_mode = kChallengeValues[mode];
                refresh_mods_list();
                refresh_selected_mod_ui();
            }
        }
        else if (id == ID_UPDATE_OPEN)
            start_game_update();
        else if (id == ID_LANG && HIWORD(wp) == CBN_SELCHANGE) {
            const auto codes = active_language_codes();
            const int idx = std::clamp(selected(ID_LANG), 0, static_cast<int>(codes.size()) - 1);
            config.language = codes[idx];
        } else if ((id == ID_UI_LANG || id == ID_LAUNCHER_THEME) && HIWORD(wp) == CBN_SELCHANGE) {
            read_controls();
            apply_ui_language();
            apply_launcher_theme();
            PostMessageW(window, WM_APP_REBUILD, 0, 0);
        } else if (id == ID_DEFAULTS) {
            if (editing_keyboard())
                config.keyboard = defaults().keyboard;
            else
                config.gamepad_profiles[static_cast<int>(edited_gamepad_profile())] = default_gamepad_bindings();
            update_bindings();
            message(S(L"Mapeo predeterminado restaurado. Guarda para conservarlo.",
                      L"Default mapping restored. Save to preserve it."));
        } else if (id == ID_SAVE)
            save_settings();
        else if (id == ID_PLAY)
            launch();
        return 0;
    }
    case WM_APP_REBUILD:
        rebuild_controls();
        return 0;
    case WM_APP_MOD_CATALOG_READY: {
        std::unique_ptr<CatalogReadyPayload> payload(reinterpret_cast<CatalogReadyPayload *>(lp));
        mod_catalog_checking = false;
        if (payload) {
            mod_catalog_loaded_remote = payload->fetched_remote;
            mod_catalog = std::move(payload->catalog);
            session_new_mod_ids = std::move(payload->new_ids);
            sync_challenge_mode_combo();
            refresh_mods_list();
            refresh_selected_mod_ui();
            update_hd_button();
            update_mods_tab_badge();
            if (active_tab == LauncherTab::Mods)
                mark_new_mods_as_seen();
            if (payload->fetched_remote) {
                auto_update_queue = collect_installed_mod_updates();
                pump_mandatory_mod_updates();
            }
            if (payload->user_initiated) {
                int upd = 0, nw = 0;
                count_mod_alerts(upd, nw);
                if (!payload->fetched_remote)
                    message(S(L"No se pudo conectar al catálogo online. Mostrando catálogo local.",
                              L"Could not reach the online catalog. Showing local catalog."));
                else if (upd + nw > 0)
                    message(S(L"Catálogo actualizado: hay actualizaciones o mods nuevos.",
                              L"Catalog updated: updates or new mods are available."));
                else
                    message(S(L"Catálogo comprobado: todos los mods están al día.",
                              L"Catalog checked: all mods are up to date."));
            }
        }
        return 0;
    }
    case WM_APP_MOD_PROGRESS: {
        std::unique_ptr<std::wstring> line(reinterpret_cast<std::wstring *>(lp));
        if (line)
            message(*line);
        return 0;
    }
    case WM_APP_MOD_DONE: {
        std::unique_ptr<ModDonePayload> res(reinterpret_cast<ModDonePayload *>(lp));
        mod_busy = false;
        busy_mod_id.clear();
        if (res && res->ok) {
            if (const auto *entry = find_catalog_entry(res->id)) {
                if (entry->kind == "hd_textures") {
                    std::error_code legacy_ec;
                    if (!dir_has_extension(legacy_hd_texture_directory(), L".hdp"))
                        std::filesystem::remove_all(legacy_hd_texture_directory(), legacy_ec);
                }
                // Mandatory auto-updates preserve the user's existing enabled/disabled state in player.ini.
                if (!res->auto_update && is_mod_toggleable(*entry) &&
                    !bakugan::mods::bundled_kind(entry->kind)) {
                    set_mod_enabled(*entry, true);
                    std::wstring save_err;
                    player::save(config, path, &save_err);
                }
                if (entry->kind == "plugin") {
                    message(mod_display_name(*entry) +
                            S(L" actualizado. Reinicia el launcher para cargar el plugin.",
                              L" updated. Restart the launcher to load the plugin."));
                } else if (entry->kind == "anime_cards") {
                    message(mod_display_name(*entry) +
                            S(L" actualizado. Pulsa Guardar o Jugar para aplicarlo.",
                              L" updated. Press Save or Play to apply it."));
                } else if (res->auto_update) {
                    message(mod_display_name(*entry) +
                            S(L" actualizado automáticamente.",
                              L" updated automatically."));
                } else {
                    message(mod_display_name(*entry) +
                            S(L" instalado correctamente. Pulsa Guardar o Jugar.",
                              L" installed successfully. Press Save or Play."));
                }
            } else {
                message(S(L"Mod instalado correctamente.", L"Mod installed successfully."));
            }
        } else {
            const std::wstring err = (res && !res->error.empty())
                ? res->error
                : std::wstring(S(L"error desconocido", L"unknown error"));
            if (res && res->auto_update) {
                auto_update_failed_ids.push_back(res->id);
                message(S(L"No se pudo auto-actualizar el mod (puedes jugar igual): ",
                          L"Could not auto-update mod (you can still play): ") + err);
            } else {
                message(S(L"No se pudo instalar el mod: ", L"Could not install the mod: ") + err);
            }
        }
        update_hd_button();
        refresh_mods_list();
        refresh_selected_mod_ui();
        update_mods_tab_badge();
        if (res && res->ok && res->id == "pt_br")
            refresh_language_combo();
        if (res && res->auto_update)
            pump_mandatory_mod_updates();
        else if (auto_update_launch_pending && !mod_busy && !auto_update_active) {
            auto_update_launch_pending = false;
            launch();
        }
        return 0;
    }
    case WM_APP_UPDATE_AVAILABLE: {
        std::unique_ptr<std::wstring> tag(reinterpret_cast<std::wstring *>(lp));
        if (!tag || tag->empty())
            return 0;
        available_update_tag = *tag;
        sync_update_notice();
        const bool can_auto = !find_local_setup_for_update().empty();
        const std::wstring prompt =
            S(L"Hay una nueva actualización disponible (", L"A new update is available (") +
            available_update_tag + S(L", actual v", L", current v") + CURRENT_VERSION +
            (can_auto
                 ? S(L").\n\n¿Quieres descargarla e instalarla ahora?",
                     L").\n\nDo you want to download and install it now?")
                 : S(L").\n\n¿Quieres abrir la página de descarga en GitHub?",
                     L").\n\nDo you want to open the download page on GitHub?"));
        if (MessageBoxW(window, prompt.c_str(),
                        S(L"Actualización disponible", L"Update available"),
                        MB_YESNO | MB_ICONINFORMATION) == IDYES) {
            start_game_update();
        }
        return 0;
    }
    case WM_APP_UPDATE_PROGRESS: {
        std::unique_ptr<std::wstring> line(reinterpret_cast<std::wstring *>(lp));
        if (line) {
            const bool progress = line->rfind(L"progress ", 0) == 0;
            if (!progress)
                update_detail = *line;
            message(progress ? update_progress_text(*line) : *line);
        }
        return 0;
    }
    case WM_APP_UPDATE_STAGED: {
        const int code = (int)wp;
        if (code == 0 && !update_staging_dir.empty()) {
            const auto staged_setup = std::filesystem::path(update_staging_dir) / L"BakuganSetup.exe";
            std::wstring exe = staged_setup.wstring();
            std::wstring command = L"\"" + exe + L"\" --apply-update \"--dir=" + directory +
                                   L"\" --wait-pid=" + std::to_wstring(GetCurrentProcessId()) + L" --relaunch";
            STARTUPINFOW startup{sizeof(startup)};
            PROCESS_INFORMATION process{};
            std::wstring mutable_command = command;
            if (CreateProcessW(exe.c_str(), mutable_command.data(), nullptr, nullptr, FALSE,
                               CREATE_NO_WINDOW, nullptr, update_staging_dir.c_str(), &startup, &process)) {
                CloseHandle(process.hThread);
                CloseHandle(process.hProcess);
                PostMessageW(window, WM_CLOSE, 0, 0);
                return 0;
            }
            update_detail = S(L"No se pudo iniciar el actualizador.", L"Could not start the updater.");
        }
        update_busy = false;
        EnableWindow(GetDlgItem(window, ID_UPDATE_OPEN), TRUE);
        EnableWindow(GetDlgItem(window, ID_PLAY), TRUE);
        sync_update_notice();
        const std::wstring detail =
            update_detail.empty() ? std::wstring(S(L"error desconocido", L"unknown error")) : update_detail;
        message(S(L"No se pudo actualizar: ", L"Could not update: ") + detail);
        return 0;
    }
    case WM_APP_ONLINE_MOD_DONE: {
        mod_busy = false;
        busy_mod_id.clear();
        const auto info = bakugan::online_mod::inspect_mod(find_mod_dir(L"online_multiplayer").wstring());
        if (wp == 0 && info.api_compatible) {
            config.online_multiplayer = true;
            message(S(L"Mod de Multijugador Online instalado y activado. Pulsa Guardar o Jugar.",
                      L"Online Multiplayer mod installed and enabled. Press Save or Play."));
        } else if (wp == 0 && info.installed && !info.api_compatible) {
            message(S(L"Mod instalado pero incompatible con esta versión del juego.",
                      L"Mod installed but incompatible with this game version."));
        } else {
            message(S(L"No se pudo instalar el ZIP del mod online.",
                      L"Could not install the online mod ZIP."));
        }
        refresh_mods_list();
        refresh_selected_mod_ui();
        update_mods_tab_badge();
        return 0;
    }
    case WM_CLOSE:
        DestroyWindow(hwnd);
        return 0;
    case WM_DESTROY:
        KillTimer(hwnd, 1);
        pads.close(true);
        if (font)
            DeleteObject(font);
        if (emphasis_font)
            DeleteObject(emphasis_font);
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}
std::string read_prefix(const std::filesystem::path &file, size_t limit) {
    std::ifstream input(file, std::ios::binary);
    if (!input)
        return {};
    std::string text(limit, '\0');
    input.read(text.data(), static_cast<std::streamsize>(limit));
    text.resize(static_cast<size_t>(input.gcount()));
    return text;
}

/* Both discs are shipped side by side in payload/. The prepared copy carries
 * the title id; older profiles only have region.ini. */
bool region_is_us(const std::wstring &game_dir) {
    const auto parse = [](const std::string &text, int &answer) {
        if (text.find("region=us") != std::string::npos || text.find("BLUS30356") != std::string::npos) {
            answer = 1;
            return true;
        }
        if (text.find("region=eu") != std::string::npos || text.find("BLES00758") != std::string::npos) {
            answer = 0;
            return true;
        }
        return false;
    };
    int answer = 0;
    if (parse(read_prefix(std::filesystem::path(path).parent_path() / L"region.ini", 4096), answer))
        return answer != 0;
    for (const auto &sfo : {std::filesystem::path(game_dir) / L"PS3_GAME" / L"PARAM.SFO",
                            std::filesystem::path(game_dir) / L"PARAM.SFO",
                            std::filesystem::path(game_dir) / L".." / L"PARAM.SFO"}) {
        if (parse(read_prefix(sfo, 256 * 1024), answer))
            return answer != 0;
    }
    if (parse(read_prefix(std::filesystem::path(directory) / L"region.ini", 4096), answer))
        return answer != 0;
    return false;
}

std::filesystem::path game_executable(bool us) {
    const std::filesystem::path dir(directory);
    if (us) {
        const auto us_exe = dir / L"BakuganRecomp-US.exe";
        if (std::filesystem::exists(us_exe))
            return us_exe;
    }
    return dir / L"BakuganRecomp.exe";
}

/* RecompLauncher starts this launcher with --play: no window, pick the
 * regional executable and wait so play time and Stop follow the game. */
int play_headless(int argc, wchar_t **argv, const std::wstring &game_arg) {
    const std::filesystem::path data_root = std::filesystem::path(path).parent_path();
    const std::wstring game = game_arg.empty() ? (data_root / L"game").wstring() : game_arg;
    const std::filesystem::path exe = game_executable(region_is_us(game));
    if (!std::filesystem::exists(exe)) {
        std::ofstream log(data_root / L"BakuganRecomp.log", std::ios::app);
        log << "The game executable is missing: " << exe.string() << "\n";
        return 2;
    }
    apply_environment(config, path, !region_is_ntscu());
    SetEnvironmentVariableW(L"PS3_WINDOW_MONITOR", L"primary");
    SetEnvironmentVariableW(L"PS3_PLAYER_CONFIG", path.c_str());
    SetEnvironmentVariableW(L"PS3_TITLE", L"Bakugan: Battle Brawlers");

    std::wstring command = L"\"" + exe.wstring() + L"\"";
    bool has_game = false, has_data = false;
    for (int i = 1; i < argc; ++i) {
        const std::wstring arg = argv[i];
        if (arg == L"--play")
            continue;
        if (arg == L"--game" || arg.rfind(L"--game=", 0) == 0)
            has_game = true;
        if (arg == L"--data" || arg.rfind(L"--data=", 0) == 0)
            has_data = true;
        command += L" \"" + arg + L"\"";
    }
    if (!has_game)
        command += L" --game \"" + game + L"\"";
    if (!has_data)
        command += L" --data \"" + data_root.wstring() + L"\"";

    std::error_code ec;
    std::filesystem::create_directories(data_root, ec);
    SECURITY_ATTRIBUTES sa{sizeof(sa), nullptr, TRUE};
    HANDLE log = CreateFileW((data_root / L"BakuganRecomp.log").c_str(), GENERIC_WRITE,
                             FILE_SHARE_READ, &sa, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    STARTUPINFOW startup{sizeof(startup)};
    if (log != INVALID_HANDLE_VALUE) {
        startup.dwFlags = STARTF_USESTDHANDLES;
        startup.hStdOutput = log;
        startup.hStdError = log;
        startup.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
    }
    PROCESS_INFORMATION process{};
    std::wstring mutable_command = command;
    BOOL started = CreateProcessW(exe.c_str(), mutable_command.data(), nullptr, nullptr,
                                  log != INVALID_HANDLE_VALUE, 0, nullptr, directory.c_str(),
                                  &startup, &process);
    if (log != INVALID_HANDLE_VALUE)
        CloseHandle(log);
    if (!started)
        return 1;
    CloseHandle(process.hThread);
    WaitForSingleObject(process.hProcess, INFINITE);
    DWORD code = 0;
    GetExitCodeProcess(process.hProcess, &code);
    CloseHandle(process.hProcess);
    return static_cast<int>(code);
}
} // namespace

int WINAPI WinMain(HINSTANCE instance, HINSTANCE, LPSTR, int show) {
    // SDL can load Windows input libraries after startup. Keep the search out
    // of the caller's working directory and PATH.
    if (!SetDefaultDllDirectories(LOAD_LIBRARY_SEARCH_APPLICATION_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32))
        return 1;
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    wchar_t module[32768];
    const DWORD module_length = GetModuleFileNameW(nullptr, module, static_cast<DWORD>(std::size(module)));
    if (module_length == 0 || module_length >= std::size(module))
        return 1;
    directory = std::filesystem::path(std::wstring_view(module, module_length)).parent_path().wstring();
    int argc = 0;
    LPWSTR *argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    bool play_mode = false, show_launcher = false;
    std::wstring data_arg, game_arg;
    if (argv) {
        for (int i = 1; i < argc; ++i) {
            const std::wstring arg = argv[i];
            if (arg == L"--play")
                play_mode = true;
            else if (arg == L"--launcher")
                show_launcher = true;
            else if (arg == L"--data" && i + 1 < argc)
                data_arg = argv[++i];
            else if (arg.rfind(L"--data=", 0) == 0)
                data_arg = arg.substr(7);
            else if (arg == L"--game" && i + 1 < argc)
                game_arg = argv[++i];
            else if (arg.rfind(L"--game=", 0) == 0)
                game_arg = arg.substr(7);
        }
    }
    const bool recomp_managed = !data_arg.empty() ||
                                GetEnvironmentVariableW(L"RECOMPLAUNCHER", nullptr, 0) != 0 ||
                                GetEnvironmentVariableW(L"RECOMPLAUNCHER_DATA", nullptr, 0) != 0;
    g_recomp_managed = recomp_managed;
    /* RecompLauncher passes --data; resolve player.ini inside that profile. */
    if (!data_arg.empty())
        _wputenv_s(L"RECOMPLAUNCHER_DATA", data_arg.c_str());
    path = player::config_path();
    std::wstring error;
    player::load(config, path, &error);
    remove_legacy_anime_cards_fix();
    {
        const auto profile_root = std::filesystem::path(path).parent_path();
        launcher_plugins::initialize(profile_root / L"mods", profile_root,
                                     launcher_plugins::wide_to_utf8(config.disabled_plugins));
    }
    if (!language_is_available(config.language))
        config.language = L"auto";
    // Store appends the optional launcher choice to the usual --play arguments.
    if (show_launcher && !game_arg.empty())
        SetEnvironmentVariableW(L"PS3_VFS_ROOT", game_arg.c_str());
    if (play_mode && !show_launcher) {
        const int code = play_headless(argc, argv, game_arg);
        LocalFree(argv);
        return code;
    }
    LocalFree(argv);
    launcher_theme::initialize(directory);
    apply_launcher_theme();
    apply_ui_language();
    std::string input_error;
    pads.init(input_error);
    INITCOMMONCONTROLSEX common{sizeof(common), ICC_BAR_CLASSES};
    InitCommonControlsEx(&common);
    WNDCLASSW wc{};
    wc.lpfnWndProc = wndproc;
    wc.hInstance = instance;
    wc.hIcon = (HICON)LoadImageW(instance, MAKEINTRESOURCEW(1), IMAGE_ICON, 0, 0,
                                 LR_DEFAULTSIZE | LR_SHARED);
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = nullptr;
    wc.lpszClassName = L"bakugan_launcher";
    RegisterClassW(&wc);
    HWND hwnd =
        CreateWindowW(wc.lpszClassName, L"Bakugan: Battle Brawlers — Launcher",
                      WINDOW_STYLE, CW_USEDEFAULT, CW_USEDEFAULT, launcher_theme::WIDTH,
                      launcher_theme::HEIGHT, nullptr, nullptr, instance, nullptr);
    if (!hwnd) {
        pads.close(true);
        launcher_theme::shutdown();
        return 1;
    }
    fit_window(GetDpiForWindow(hwnd));
    ShowWindow(hwnd, show);
    if (!recomp_managed) {
        cleanup_old_update_staging();
        start_update_check(hwnd);
    }
    start_mod_catalog_check(hwnd, false);
    if (!error.empty())
        message(localized(error));
    else if (!input_error.empty())
        message(L"SDL3: " + player::utf8_wide(input_error));
    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        if (!capture_message(msg) && !window_shortcut(msg) && !activate_button(msg) && !IsDialogMessageW(hwnd, &msg)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }
    launcher_theme::shutdown();
    launcher_plugins::shutdown();
    return 0;
}
