#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#define UNICODE
#include <windows.h>
#include <windowsx.h>
#include <commdlg.h>
#include <commctrl.h>
#include <shellapi.h>
#include <winhttp.h>
#include <objidl.h>
#include <gdiplus.h>
#include <filesystem>
#include <algorithm>
#include <vector>
#include <string>
#include <string_view>
#include <fstream>
#include <iterator>
#include <cmath>
#include <thread>
#include <memory>
#include <cwchar>
#include "player_config.h"
#include "gamepad_devices.h"
#include "launcher_theme.h"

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
    ID_DS_MUSIC,
    ID_DS_MUSIC_INSTALL,
    ID_DS_MUSIC_STATUS,
    ID_SAVE_EDITOR_LAUNCH,
    ID_SAVE_EDITOR_INSTALL,
    ID_SAVE_EDITOR_STATUS,
    ID_MODS_OPEN_DIR
};
constexpr UINT WM_APP_REBUILD = WM_APP + 1;
constexpr UINT WM_APP_HD_PROGRESS = WM_APP + 2;
constexpr UINT WM_APP_HD_DONE = WM_APP + 3;
constexpr UINT WM_APP_UPDATE_AVAILABLE = WM_APP + 4;
constexpr UINT WM_APP_DS_MUSIC_PROGRESS = WM_APP + 5;
constexpr UINT WM_APP_DS_MUSIC_DONE = WM_APP + 6;
constexpr UINT WM_APP_SAVE_EDITOR_PROGRESS = WM_APP + 7;
constexpr UINT WM_APP_SAVE_EDITOR_DONE = WM_APP + 8;
#ifndef BAKUGAN_VERSION
#define BAKUGAN_VERSION "0.0.0"
#endif
#define BAKUGAN_WIDE2(s) L##s
#define BAKUGAN_WIDE(s) BAKUGAN_WIDE2(s)
constexpr wchar_t CURRENT_VERSION[] = BAKUGAN_WIDE(BAKUGAN_VERSION);
constexpr wchar_t RELEASE_HOST[] = L"github.com";
constexpr wchar_t RELEASE_LATEST_PATH[] = L"/Mauryln/Bakugan-Battle-Brawlers-PS3-recomp/releases/latest";
constexpr wchar_t RELEASE_TAG_BASE[] = L"https://github.com/Mauryln/Bakugan-Battle-Brawlers-PS3-recomp/releases/tag/";
/* Keep in sync with prepare.options in recomplauncher.json. The pack lives in
 * the separate mods repository, never in this one. */
constexpr wchar_t HD_PACK_URL[] =
    L"https://github.com/Mauryln/Bakugan-Battle-Brawlers-PS3-Mods/releases/download/"
    L"hd-textures-2.0/bakugan-hd-textures-2.0.zip";
constexpr wchar_t HD_PACK_SHA256[] =
    L"bec6605ee970df262bc4ec34735c059ca0cb5e2c36f881f6185cda1e8247a5a7";
constexpr wchar_t HD_PACK_PAGE[] =
    L"https://github.com/Mauryln/Bakugan-Battle-Brawlers-PS3-Mods/releases/tag/hd-textures-2.0";
constexpr wchar_t DS_MUSIC_PACK_URL[] =
    L"https://github.com/Mauryln/Bakugan-Battle-Brawlers-PS3-Mods/releases/download/"
    L"ds-music-1.0/bakugan-ds-music-1.0.zip";
constexpr wchar_t DS_MUSIC_PACK_SHA256[] =
    L"1d6458e490c1a5602d7493ffd229afb40a21868a20bdb5c16a389ecd494eb126";
constexpr wchar_t DS_MUSIC_PACK_PAGE[] =
    L"https://github.com/Mauryln/Bakugan-Battle-Brawlers-PS3-Mods/releases/tag/ds-music-1.0";
constexpr wchar_t SAVE_EDITOR_PACK_URL[] =
    L"https://github.com/Mauryln/Bakugan-Battle-Brawlers-PS3-Mods/releases/download/"
    L"save-editor-1.1/bakugan-save-editor-1.1.zip";
constexpr wchar_t SAVE_EDITOR_PACK_SHA256[] =
    L"2f9c502238beb999b5683a2db61b2409541690f94f06de48a6abc674dee50752";
constexpr wchar_t SAVE_EDITOR_PACK_PAGE[] =
    L"https://github.com/Mauryln/Bakugan-Battle-Brawlers-PS3-Mods/releases/tag/save-editor-1.1";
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
bool hd_busy = false;
std::wstring hd_detail;
bool ds_music_busy = false;
std::wstring ds_music_detail;
bool save_editor_busy = false;
std::wstring save_editor_detail;
std::wstring available_update_tag;
const wchar_t *S(const wchar_t *es, const wchar_t *en) { return ui_english ? en : es; }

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
    if (config.ui_language == L"en")
        ui_english = true;
    else if (config.ui_language == L"es")
        ui_english = false;
    else
        ui_english = PRIMARYLANGID(GetUserDefaultUILanguage()) != LANG_SPANISH;
}

const wchar_t *render_resolutions[] = {L"720p", L"1080p", L"1440p", L"2160p"};
const wchar_t *windows[] = {L"windowed", L"borderless", L"fullscreen"};
const wchar_t *languages_eu[] = {L"auto", L"es", L"en", L"fr", L"de", L"it", L"nl", L"sv"};
const wchar_t *languages_us[] = {L"auto", L"en", L"fr"};
const wchar_t *ui_languages[] = {L"auto", L"es", L"en"};

/* BLUS30356 only ships English and French voice/menu data, so the launcher
 * must not offer the other PAL languages for that install. The installer
 * writes region.ini; when it is missing (older install, RecompLauncher) the
 * installed PARAM.SFO is the fallback. */
bool region_is_ntscu() {
    static int cached = -1;
    if (cached >= 0) return cached != 0;
    cached = 0;
    std::error_code ec;
    std::ifstream ini(std::filesystem::path(directory) / L"region.ini");
    std::string line;
    while (std::getline(ini, line)) {
        if (line.rfind("region=", 0) == 0) {
            if (line.find("us") != std::string::npos) cached = 1;
            break;
        }
    }
    if (!cached) {
        std::ifstream sfo(std::filesystem::path(directory) / L"game/PS3_GAME/PARAM.SFO", std::ios::binary);
        if (sfo) {
            std::string data((std::istreambuf_iterator<char>(sfo)), std::istreambuf_iterator<char>());
            if (data.find("BLUS30356") != std::string::npos) cached = 1;
        }
    }
    (void)ec;
    return cached != 0;
}

const wchar_t *const *active_languages(size_t &count) {
    if (region_is_ntscu()) {
        count = std::size(languages_us);
        return languages_us;
    }
    count = std::size(languages_eu);
    return languages_eu;
}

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
void update_ds_music_status();
void update_save_editor_status();
void set_active_tab(LauncherTab tab);
void finish_capture(Binding binding, bool cancelled);
bool region_is_us(const std::wstring &game_dir);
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

HWND combo(int id, int x, int y, int w, std::initializer_list<const wchar_t *> items) {
    HWND child = add(L"COMBOBOX", L"", id, x, y, w, 230,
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
        size_t count = 0;
        const wchar_t *const *active = active_languages(count);
        int idx = index(ID_LANG, static_cast<int>(count));
        if (idx < 0) idx = 0;
        if (static_cast<size_t>(idx) >= count) idx = static_cast<int>(count) - 1;
        config.language = active[idx];
    }
    config.ui_language = ui_languages[index(ID_UI_LANG, 3)];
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
    config.toggle_steer_rolling = checked(ID_TOGGLE_STEER);
    config.hd_textures = checked(ID_HD_TEX);
    config.ds_music = checked(ID_DS_MUSIC);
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
        size_t count = 0;
        const wchar_t *const *active = active_languages(count);
        int found = 0;
        for (size_t i = 0; i < count; ++i)
            if (config.language == active[i])
                found = static_cast<int>(i);
        choose(ID_LANG, found);
    }
    choose(ID_UI_LANG, ui_languages, config.ui_language);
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
    check(ID_TOGGLE_STEER, config.toggle_steer_rolling);
    check(ID_HD_TEX, config.hd_textures);
    check(ID_DS_MUSIC, config.ds_music);
    update_hd_button();
    update_ds_music_status();
    update_save_editor_status();
    sync_mapping_modes();
    refresh_devices(true);
}

std::wstring hd_texture_directory() {
    return (std::filesystem::path(path).parent_path() / L"mods" / L"hd_textures").wstring();
}

std::wstring legacy_hd_texture_directory() {
    return (std::filesystem::path(directory) / L"assets" / L"hd_textures").wstring();
}

bool hd_dir_has_pack(const std::wstring &dir) {
    std::error_code ec;
    std::filesystem::directory_iterator it(dir, ec);
    if (ec)
        return false;
    for (const auto &entry : it)
        if (entry.path().extension() == L".dds")
            return true;
    return false;
}

bool hd_pack_installed() {
    return hd_dir_has_pack(hd_texture_directory()) || hd_dir_has_pack(legacy_hd_texture_directory());
}

void update_hd_button() {
    HWND button = GetDlgItem(window, ID_HD_INSTALL);
    if (!button)
        return;
    SetWindowTextW(button, hd_pack_installed() ? S(L"Quitar", L"Remove")
                                               : S(L"Instalar", L"Install"));
}

std::wstring ds_music_directory() {
    const auto profile_dir = std::filesystem::path(path).parent_path() / L"mods" / L"ds_music";
    std::error_code ec;
    if (std::filesystem::is_directory(profile_dir, ec))
        return profile_dir.wstring();
    const auto local_dir = std::filesystem::path(directory) / L"mods" / L"ds_music";
    if (std::filesystem::is_directory(local_dir, ec))
        return local_dir.wstring();
    const auto parent_dir = std::filesystem::path(directory).parent_path() / L"mods" / L"ds_music";
    if (std::filesystem::is_directory(parent_dir, ec))
        return parent_dir.wstring();
    const auto grand_dir = std::filesystem::path(directory).parent_path().parent_path() / L"mods" / L"ds_music";
    if (std::filesystem::is_directory(grand_dir, ec))
        return grand_dir.wstring();
    return profile_dir.wstring();
}

size_t ds_music_track_count(const std::wstring &dir) {
    std::error_code ec;
    std::filesystem::directory_iterator it(dir, ec);
    if (ec)
        return 0;
    size_t count = 0;
    for (const auto &entry : it) {
        if (!entry.is_regular_file(ec))
            continue;
        auto ext = entry.path().extension().wstring();
        std::transform(ext.begin(), ext.end(), ext.begin(), ::towlower);
        if (ext == L".past")
            ++count;
    }
    return count;
}

void update_ds_music_status() {
    const std::wstring dir = ds_music_directory();
    const size_t count = ds_music_track_count(dir);
    if (HWND button = GetDlgItem(window, ID_DS_MUSIC_INSTALL); button && !ds_music_busy) {
        SetWindowTextW(button, count > 0 ? S(L"Quitar", L"Remove")
                                         : S(L"Instalar", L"Install"));
    }
    HWND lbl = GetDlgItem(window, ID_DS_MUSIC_STATUS);
    if (!lbl)
        return;
    std::wstring text;
    if (count > 0) {
        text = S(L"Estado: mod instalado (", L"Status: mod installed (") + std::to_wstring(count) +
               S(L" pistas .PAST) en:\n", L" .PAST tracks) in:\n") + dir;
    } else {
        text = S(L"Estado: no instalado (~265 MB). Pulsa Instalar para descargarlo desde Bakugan-Battle-Brawlers-PS3-Mods.\n"
                 L"Carpeta destino: ",
                 L"Status: not installed (~265 MB). Press Install to download it from Bakugan-Battle-Brawlers-PS3-Mods.\n"
                 L"Target folder: ") + dir;
    }
    SetWindowTextW(lbl, text.c_str());
}

std::wstring ds_music_progress_text(const std::wstring &line) {
    if (line.find(L"Downloading") != std::wstring::npos) {
        const int percent = (int)std::lround(wcstod(line.c_str() + 9, nullptr) * 100.0);
        return S(L"Descargando música de DS… ", L"Downloading DS soundtrack… ") + std::to_wstring(percent) + L" %";
    }
    if (line.find(L"Installing") != std::wstring::npos)
        return S(L"Instalando música de DS…", L"Installing DS soundtrack…");
    if (line.find(L"ready") != std::wstring::npos || line.find(L"already installed") != std::wstring::npos)
        return S(L"Música de DS preparada.", L"DS soundtrack ready.");
    return line;
}

void start_ds_music_install() {
    if (ds_music_busy)
        return;
    std::filesystem::path setup;
    for (const auto &candidate : {std::filesystem::path(directory) / L"BakuganSetup.exe",
                                  std::filesystem::path(directory) / L"../BakuganSetup.exe",
                                  std::filesystem::path(directory) / L"../../BakuganSetup.exe"}) {
        if (std::filesystem::exists(candidate)) {
            setup = candidate;
            break;
        }
    }
    if (setup.empty()) {
        ShellExecuteW(window, L"open", DS_MUSIC_PACK_PAGE, nullptr, nullptr, SW_SHOWNORMAL);
        message(S(L"No se encontró BakuganSetup.exe. Abriendo la página del mod: descárgalo y "
                  L"extráelo en mods\\ds_music.",
                  L"BakuganSetup.exe was not found. Opening the mod page: download it and extract "
                  L"it into mods\\ds_music."));
        return;
    }
    const std::wstring install_dir =
        (std::filesystem::path(path).parent_path() / L"mods" / L"ds_music").wstring();
    std::wstring exe = std::filesystem::absolute(setup).wstring();
    std::wstring command = L"\"" + exe + L"\" --prepare \"--ds-music=" + DS_MUSIC_PACK_URL +
                           L"\" \"--ds-music-sha256=" + DS_MUSIC_PACK_SHA256 +
                           L"\" \"--ds-music-dir=" + install_dir + L"\"";
    HWND target = window;
    ds_music_busy = true;
    ds_music_detail.clear();
    EnableWindow(GetDlgItem(window, ID_DS_MUSIC_INSTALL), FALSE);
    EnableWindow(GetDlgItem(window, ID_DS_MUSIC), FALSE);
    SetWindowTextW(GetDlgItem(window, ID_DS_MUSIC_INSTALL), S(L"Instalando…", L"Installing…"));
    message(S(L"Descargando música de Nintendo DS…", L"Downloading Nintendo DS soundtrack…"));
    std::thread([command, exe, target] {
        HANDLE read_pipe = nullptr, write_pipe = nullptr;
        SECURITY_ATTRIBUTES sa{sizeof(sa), nullptr, TRUE};
        if (!CreatePipe(&read_pipe, &write_pipe, &sa, 0)) {
            PostMessageW(target, WM_APP_DS_MUSIC_DONE, 1, 0);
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
                if (!PostMessageW(target, WM_APP_DS_MUSIC_PROGRESS, 0, reinterpret_cast<LPARAM>(text)))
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
        PostMessageW(target, WM_APP_DS_MUSIC_DONE, (WPARAM)code, 0);
    }).detach();
}

void toggle_ds_music_pack() {
    if (ds_music_busy)
        return;
    const std::wstring dir = ds_music_directory();
    if (ds_music_track_count(dir) == 0) {
        start_ds_music_install();
        return;
    }
    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
    update_ds_music_status();
    if (ec)
        message(S(L"No se pudo borrar el mod de música de DS: ", L"Could not remove the DS soundtrack mod: ") +
                player::utf8_wide(ec.message()));
    else
        message(S(L"Mod de música de DS eliminado. Se usará la banda sonora original de PS3.",
                  L"DS soundtrack mod removed. The original PS3 soundtrack will be used."));
}

void open_mods_folder() {
    const auto dir = std::filesystem::path(ds_music_directory()).parent_path();
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    ShellExecuteW(window, L"open", dir.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}

std::wstring save_editor_directory() {
    const auto profile_dir = std::filesystem::path(path).parent_path() / L"mods" / L"save_editor";
    std::error_code ec;
    if (std::filesystem::is_directory(profile_dir, ec))
        return profile_dir.wstring();
    const auto local_dir = std::filesystem::path(directory) / L"mods" / L"save_editor";
    if (std::filesystem::is_directory(local_dir, ec))
        return local_dir.wstring();
    const auto parent_dir = std::filesystem::path(directory).parent_path() / L"mods" / L"save_editor";
    if (std::filesystem::is_directory(parent_dir, ec))
        return parent_dir.wstring();
    const auto grand_dir = std::filesystem::path(directory).parent_path().parent_path() / L"mods" / L"save_editor";
    if (std::filesystem::is_directory(grand_dir, ec))
        return grand_dir.wstring();
    return profile_dir.wstring();
}

std::filesystem::path find_save_editor_exe() {
    const std::filesystem::path base(save_editor_directory());
    std::error_code ec;
    for (const auto &cand : {base / L"BakuganSaveEditor" / L"BakuganSaveEditor.exe",
                             base / L"BakuganSaveEditor.exe"}) {
        if (std::filesystem::is_regular_file(cand, ec))
            return cand;
    }
    return {};
}

void update_save_editor_status() {
    const auto exe = find_save_editor_exe();
    const bool installed = !exe.empty();
    if (HWND btn_install = GetDlgItem(window, ID_SAVE_EDITOR_INSTALL); btn_install && !save_editor_busy) {
        SetWindowTextW(btn_install, installed ? S(L"Quitar", L"Remove")
                                              : S(L"Instalar", L"Install"));
    }
    if (HWND btn_launch = GetDlgItem(window, ID_SAVE_EDITOR_LAUNCH); btn_launch && !save_editor_busy) {
        EnableWindow(btn_launch, installed ? TRUE : FALSE);
    }
    HWND lbl = GetDlgItem(window, ID_SAVE_EDITOR_STATUS);
    if (!lbl)
        return;
    std::wstring text;
    if (installed) {
        text = S(L"Estado: instalado en:\n", L"Status: installed in:\n") + exe.wstring();
    } else {
        text = S(L"Estado: no instalado (~11 MB). Pulsa Instalar para descargarlo desde Bakugan-Battle-Brawlers-PS3-Mods.",
                 L"Status: not installed (~11 MB). Press Install to download it from Bakugan-Battle-Brawlers-PS3-Mods.");
    }
    SetWindowTextW(lbl, text.c_str());
}

std::wstring save_editor_progress_text(const std::wstring &line) {
    if (line.find(L"Downloading") != std::wstring::npos) {
        const int percent = (int)std::lround(wcstod(line.c_str() + 9, nullptr) * 100.0);
        return S(L"Descargando editor de partidas… ", L"Downloading save editor… ") + std::to_wstring(percent) + L" %";
    }
    if (line.find(L"Installing") != std::wstring::npos)
        return S(L"Instalando editor de partidas…", L"Installing save editor…");
    if (line.find(L"ready") != std::wstring::npos || line.find(L"already installed") != std::wstring::npos)
        return S(L"Editor de partidas preparado.", L"Save editor ready.");
    return line;
}

void start_save_editor_install() {
    if (save_editor_busy)
        return;
    std::filesystem::path setup;
    for (const auto &candidate : {std::filesystem::path(directory) / L"BakuganSetup.exe",
                                  std::filesystem::path(directory) / L"../BakuganSetup.exe",
                                  std::filesystem::path(directory) / L"../../BakuganSetup.exe"}) {
        if (std::filesystem::exists(candidate)) {
            setup = candidate;
            break;
        }
    }
    if (setup.empty()) {
        ShellExecuteW(window, L"open", SAVE_EDITOR_PACK_PAGE, nullptr, nullptr, SW_SHOWNORMAL);
        message(S(L"No se encontró BakuganSetup.exe. Abriendo la página del editor: descárgalo y "
                  L"extráelo en mods\\save_editor.",
                  L"BakuganSetup.exe was not found. Opening the save editor page: download it and extract "
                  L"it into mods\\save_editor."));
        return;
    }
    const std::wstring install_dir =
        (std::filesystem::path(path).parent_path() / L"mods" / L"save_editor").wstring();
    std::wstring exe = std::filesystem::absolute(setup).wstring();
    std::wstring command = L"\"" + exe + L"\" --prepare \"--save-editor=" + SAVE_EDITOR_PACK_URL +
                           L"\" \"--save-editor-sha256=" + SAVE_EDITOR_PACK_SHA256 +
                           L"\" \"--save-editor-dir=" + install_dir + L"\"";
    HWND target = window;
    save_editor_busy = true;
    save_editor_detail.clear();
    EnableWindow(GetDlgItem(window, ID_SAVE_EDITOR_INSTALL), FALSE);
    EnableWindow(GetDlgItem(window, ID_SAVE_EDITOR_LAUNCH), FALSE);
    SetWindowTextW(GetDlgItem(window, ID_SAVE_EDITOR_INSTALL), S(L"Instalando…", L"Installing…"));
    message(S(L"Descargando editor de partidas…", L"Downloading save editor…"));
    std::thread([command, exe, target] {
        HANDLE read_pipe = nullptr, write_pipe = nullptr;
        SECURITY_ATTRIBUTES sa{sizeof(sa), nullptr, TRUE};
        if (!CreatePipe(&read_pipe, &write_pipe, &sa, 0)) {
            PostMessageW(target, WM_APP_SAVE_EDITOR_DONE, 1, 0);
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
                if (!PostMessageW(target, WM_APP_SAVE_EDITOR_PROGRESS, 0, reinterpret_cast<LPARAM>(text)))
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
        PostMessageW(target, WM_APP_SAVE_EDITOR_DONE, (WPARAM)code, 0);
    }).detach();
}

void toggle_save_editor_pack() {
    if (save_editor_busy)
        return;
    if (find_save_editor_exe().empty()) {
        start_save_editor_install();
        return;
    }
    std::error_code ec;
    std::filesystem::remove_all(save_editor_directory(), ec);
    update_save_editor_status();
    if (ec)
        message(S(L"No se pudo borrar el editor de partidas: ", L"Could not remove the save editor: ") +
                player::utf8_wide(ec.message()));
    else
        message(S(L"Editor de partidas eliminado.", L"Save editor removed."));
}

void launch_save_editor() {
    const auto exe = find_save_editor_exe();
    if (exe.empty()) {
        message(S(L"El editor de partidas aún no está instalado. Pulsa Instalar primero.",
                  L"The save editor is not installed yet. Press Install first."));
        return;
    }
    const std::wstring work_dir = exe.parent_path().wstring();
    HINSTANCE res = ShellExecuteW(window, L"open", exe.c_str(), nullptr, work_dir.c_str(), SW_SHOWNORMAL);
    if (reinterpret_cast<INT_PTR>(res) <= 32) {
        message(S(L"No se pudo abrir BakuganSaveEditor.exe.", L"Could not launch BakuganSaveEditor.exe."));
    } else {
        message(S(L"Abriendo editor de partidas… (cierra el juego antes de guardar cambios).",
                  L"Opening save editor… (close the game before saving changes)."));
    }
}

std::wstring hd_progress_text(const std::wstring &line) {
    if (line.find(L"Downloading") != std::wstring::npos) {
        const int percent = (int)std::lround(wcstod(line.c_str() + 9, nullptr) * 100.0);
        return S(L"Descargando pack HD… ", L"Downloading HD pack… ") + std::to_wstring(percent) + L" %";
    }
    if (line.find(L"Installing") != std::wstring::npos)
        return S(L"Instalando pack HD…", L"Installing HD pack…");
    if (line.find(L"ready") != std::wstring::npos || line.find(L"already installed") != std::wstring::npos)
        return S(L"Pack HD preparado.", L"HD pack ready.");
    return line;
}

/* The download and the ZIP handling live in BakuganSetup.exe, which the portable
 * release ships next to the launcher. Reusing it keeps one implementation of the
 * SHA-256 check and the path validation. */
void start_hd_install() {
    if (hd_busy)
        return;
    std::filesystem::path setup;
    for (const auto &candidate : {std::filesystem::path(directory) / L"BakuganSetup.exe",
                                  std::filesystem::path(directory) / L"../BakuganSetup.exe",
                                  std::filesystem::path(directory) / L"../../BakuganSetup.exe"}) {
        if (std::filesystem::exists(candidate)) {
            setup = candidate;
            break;
        }
    }
    if (setup.empty()) {
        ShellExecuteW(window, L"open", HD_PACK_PAGE, nullptr, nullptr, SW_SHOWNORMAL);
        message(S(L"No se encontró BakuganSetup.exe. Abriendo la página del pack HD: descárgalo y "
                  L"extráelo en assets\\hd_textures.",
                  L"BakuganSetup.exe was not found. Opening the HD pack page: download it and extract "
                  L"it into assets\\hd_textures."));
        return;
    }
    std::wstring exe = std::filesystem::absolute(setup).wstring();
    std::wstring command = L"\"" + exe + L"\" --prepare \"--hd-textures=" + HD_PACK_URL +
                           L"\" \"--hd-textures-sha256=" + HD_PACK_SHA256 +
                           L"\" \"--hd-textures-dir=" + hd_texture_directory() + L"\"";
    HWND target = window;
    hd_busy = true;
    hd_detail.clear();
    EnableWindow(GetDlgItem(window, ID_HD_INSTALL), FALSE);
    EnableWindow(GetDlgItem(window, ID_HD_TEX), FALSE);
    SetWindowTextW(GetDlgItem(window, ID_HD_INSTALL), S(L"Instalando…", L"Installing…"));
    message(S(L"Descargando pack HD…", L"Downloading HD pack…"));
    std::thread([command, exe, target] {
        HANDLE read_pipe = nullptr, write_pipe = nullptr;
        SECURITY_ATTRIBUTES sa{sizeof(sa), nullptr, TRUE};
        if (!CreatePipe(&read_pipe, &write_pipe, &sa, 0)) {
            PostMessageW(target, WM_APP_HD_DONE, 1, 0);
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
                if (!PostMessageW(target, WM_APP_HD_PROGRESS, 0, reinterpret_cast<LPARAM>(text)))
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
        PostMessageW(target, WM_APP_HD_DONE, (WPARAM)code, 0);
    }).detach();
}

void toggle_hd_pack() {
    if (hd_busy)
        return;
    if (!hd_pack_installed()) {
        start_hd_install();
        return;
    }
    std::error_code ec;
    std::filesystem::remove_all(hd_texture_directory(), ec);
    std::error_code legacy_ec;
    std::filesystem::remove_all(legacy_hd_texture_directory(), legacy_ec);
    update_hd_button();
    if (ec)
        message(S(L"No se pudo borrar el pack HD: ", L"Could not remove the HD pack: ") + player::utf8_wide(ec.message()));
    else
        message(S(L"Pack HD eliminado. Se usarán las texturas originales.",
                  L"HD pack removed. The original textures will be used."));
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

void start_update_check(HWND target) {
    std::thread([target] {
        std::wstring tag = fetch_latest_release_tag();
        if (tag.empty() || !is_newer_version(tag, CURRENT_VERSION))
            return;
        auto *payload = new std::wstring(std::move(tag));
        if (!PostMessageW(target, WM_APP_UPDATE_AVAILABLE, 0, reinterpret_cast<LPARAM>(payload)))
            delete payload;
    }).detach();
}

void open_update_page() {
    if (available_update_tag.empty())
        return;
    const std::wstring url = std::wstring(RELEASE_TAG_BASE) + available_update_tag;
    ShellExecuteW(window, L"open", url.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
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
        ShowWindow(c.hwnd, c.tab_group == target ? SW_SHOW : SW_HIDE);
    }
    sync_update_notice();
    if (tab == LauncherTab::Mods) {
        update_ds_music_status();
        update_save_editor_status();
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
    for (const auto &c : controls) {
        const HFONT control_font =
            (c.hwnd == pc_controls || c.hwnd == update_info) && emphasis_font ? emphasis_font : font;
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

void launch() {
    if (!save_settings())
        return;
    std::filesystem::path elf;
    wchar_t vfs[32768];
    DWORD n = GetEnvironmentVariableW(L"PS3_VFS_ROOT", vfs, 32768);
    if (n && n < 32768)
        elf = std::filesystem::path(vfs) / L"PS3_GAME/USRDIR/EBOOT.elf";
    for (const auto &candidate : {std::filesystem::path(directory) / L"../../game/PS3_GAME/USRDIR/EBOOT.elf",
                                  std::filesystem::path(directory) / L"game/PS3_GAME/USRDIR/EBOOT.elf"})
        if (!std::filesystem::exists(elf) && std::filesystem::exists(candidate))
            elf = candidate;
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
    }
    elf = std::filesystem::absolute(elf).lexically_normal();
    if (elf.parent_path().filename() != L"USRDIR" ||
        elf.parent_path().parent_path().filename() != L"PS3_GAME") {
        message(S(L"EBOOT.elf debe estar dentro de PS3_GAME/USRDIR.",
                  L"EBOOT.elf must be inside PS3_GAME/USRDIR."));
        return;
    }
    /* Payload ships both builds; an installed copy keeps the regional one. */
    const std::filesystem::path exe =
        game_executable(region_is_us(elf.parent_path().parent_path().parent_path().wstring()));
    if (!std::filesystem::exists(exe)) {
        message(S(L"No se encuentra el ejecutable del juego junto al launcher.",
                  L"The game executable was not found next to the launcher."));
        return;
    }
    apply_environment(config, path);
    SetEnvironmentVariableW(L"PS3_WINDOW_MONITOR", L"primary");
    SetEnvironmentVariableW(L"PS3_PLAYER_CONFIG", path.c_str());
    SetEnvironmentVariableW(L"PS3_VFS_ROOT", elf.parent_path().parent_path().parent_path().c_str());
    SetEnvironmentVariableW(L"PS3_TITLE", L"Bakugan: Battle Brawlers");
    std::wstring command = L"\"" + exe.wstring() + L"\" \"" + elf.wstring() + L"\"";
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
    PROCESS_INFORMATION process{};
    BOOL started = CreateProcessW(exe.c_str(), command.data(), nullptr, nullptr,
                                  log != INVALID_HANDLE_VALUE, 0, nullptr, directory.c_str(),
                                  &startup, &process);
    if (!started) {
        DWORD error = GetLastError();
        if (log != INVALID_HANDLE_VALUE) CloseHandle(log);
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
    label(S(L"Idioma del launcher", L"Launcher language"), 710, 35, 254);
    combo(ID_UI_LANG, 710, 57, 254,
          {S(L"Automático (Windows)", L"Automatic (Windows)"), L"Español", L"English"});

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
    add(L"BUTTON", S(L"Texturas HD", L"HD textures"), ID_HD_TEX, 32, 383, 150, 24,
        BS_AUTOCHECKBOX | WS_TABSTOP);
    add(L"BUTTON", S(L"Instalar", L"Install"), ID_HD_INSTALL, 188, 381, 112, 26, WS_TABSTOP);

    label(S(L"Filtro anisotrópico", L"Anisotropic filter"), 32, 429, 131);
    combo(ID_ANISO, 168, 425, 132, {L"1×", L"2×", L"4×", L"8×", L"16×"});
    label(S(L"Antialiasing", L"Antialiasing"), 32, 469, 131);
    combo(ID_AA_MODE, 168, 465, 132, {L"SMAA", S(L"Desactivado", L"Off")});
    label(S(L"Sesgo LOD", L"LOD bias"), 32, 509, 131);
    combo(ID_LOD_BIAS, 168, 505, 132, {L"0", L"-0.25", L"-0.5", L"-1"});
    label(S(L"Color", L"Colour"), 32, 549, 131);
    combo(ID_GRADE, 168, 545, 132, {S(L"Original", L"Original"), S(L"Vivo", L"Vivid"), L"Anime"});

    add(L"STATIC", L"", ID_UPDATE_INFO, 32, 620, 268, 54);
    add(L"BUTTON", S(L"Descargar actualización", L"Download update"), ID_UPDATE_OPEN, 32, 682, 268, 36, WS_TABSTOP);

    label(S(L"Controles", L"Controls"), 348, 136, 136);
    add(L"BUTTON",
        S(L"Cambiar a presionar una vez para controlar el Bakugan",
          L"Press once to steer Bakugan (toggle R2)"),
        ID_TOGGLE_STEER, 490, 132, 478, 30, BS_AUTOCHECKBOX | WS_TABSTOP);
    label(S(L"Idioma del juego", L"Game language"), 348, 173, 112);
    if (region_is_ntscu())
        combo(ID_LANG, 465, 169, 163,
              {S(L"Automático", L"Automatic"), L"English", L"Français"});
    else
        combo(ID_LANG, 465, 169, 163,
              {S(L"Automático", L"Automatic"), L"Español", L"English",
               L"Français", L"Deutsch", L"Italiano", L"Nederlands", L"Svenska"});
    label(S(L"Mando", L"Controller"), 646, 173, 103);
    combo(ID_DEVICE, 751, 169, 217, {S(L"Buscando mandos…", L"Searching for controllers…")});
    label(S(L"Perfil Sixaxis", L"Sixaxis profile"), 348, 213, 112);
    combo(ID_SIXAXIS_PROFILE, 465, 209, 163,
          {S(L"Suave / Preciso", L"Smooth / Precise"), S(L"Estándar (por defecto)", L"Standard (default)"),
           S(L"Rápido", L"Fast"), S(L"Personalizado", L"Custom")});
    label(S(L"Modo Sixaxis", L"Sixaxis mode"), 646, 213, 103);
    combo(ID_MOTION_MODE, 751, 209, 217,
          {S(L"Híbrido (Auto)", L"Hybrid (Auto)"), S(L"Solo sensores", L"Sensors only"),
           S(L"Solo stick R", L"Right stick only")});
    label(S(L"Iconos de J1", L"P1 button icons"), 348, 253, 115);
    combo(ID_BUTTON_PROMPTS, 465, 249, 163,
          {S(L"Automático", L"Auto"), L"PlayStation", L"Xbox", L"Nintendo",
           prompt_style_display_name(ButtonPromptStyle::KeyboardMouse)});
    label(S(L"Mapeo a editar", L"Mapping to edit"), 646, 253, 103);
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
    label(S(L"Mods de audio y contenido", L"Audio and content mods"), 36, 140, 420);
    add(L"BUTTON",
        S(L"Usar música de Nintendo DS (desmarcado: banda sonora original de PS3)",
          L"Use Nintendo DS music (unchecked: original PS3 soundtrack)"),
        ID_DS_MUSIC, 36, 188, 660, 28, BS_AUTOCHECKBOX | WS_TABSTOP);
    add(L"BUTTON", S(L"Instalar", L"Install"), ID_DS_MUSIC_INSTALL, 712, 186, 128, 32, WS_TABSTOP);
    add(L"STATIC",
        S(L"Sustituye los temas de menú, mapa, tienda, parque, Mi Habitación, arenas y jingles por sus versiones de Nintendo DS.\n"
          L"También unifica la música completa en todos los menús (Issue #12). Las voces dobladas y efectos SFX no se modifican.",
          L"Replaces menu, map, shop, park, My Room, battle arena and jingle tracks with their Nintendo DS versions.\n"
          L"Also plays the full loop across all menus (Issue #12). Voice acting and SFX remain untouched."),
        0, 36, 224, 900, 48);
    add(L"STATIC", L"", ID_DS_MUSIC_STATUS, 36, 284, 900, 68);

    label(S(L"Editor de partidas (Save Editor 1.1)", L"Save Editor (v1.1)"), 36, 376, 420);
    add(L"STATIC",
        S(L"Edita tu PLAYER.BIN local (BP, Bakugan, estadísticas, cartas y desbloqueos completos) con copia de seguridad automática.\n"
          L"Cierra el juego antes de aplicar cambios en tu partida.",
          L"Edits your local PLAYER.BIN (BP, Bakugan, stats, cards and full unlocks) with automatic backups.\n"
          L"Close the game before applying changes to your save."),
        0, 36, 408, 900, 44);
    add(L"STATIC", L"", ID_SAVE_EDITOR_STATUS, 36, 460, 900, 48);
    add(L"BUTTON", S(L"Abrir editor", L"Open editor"), ID_SAVE_EDITOR_LAUNCH, 36, 518, 168, 34, WS_TABSTOP);
    add(L"BUTTON", S(L"Instalar", L"Install"), ID_SAVE_EDITOR_INSTALL, 218, 518, 128, 34, WS_TABSTOP);

    add(L"BUTTON", S(L"Abrir carpeta de mods", L"Open mods folder"), ID_MODS_OPEN_DIR, 36, 580, 220, 34, WS_TABSTOP);

    current_build_tab = -1;
    status = add(L"STATIC",
                 S(L"Haz clic en un botón del mando para editar su asignación.",
                   L"Click a controller button to edit its binding."),
                 0, 24, 806, 608, 42);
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
            SetTextColor((HDC)wp, RGB(237, 191, 113));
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
            const bool is_primary =
                wp == ID_PLAY || wp == ID_UPDATE_OPEN ||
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
        } else if (id == ID_TOGGLE_STEER && HIWORD(wp) == BN_CLICKED) {
            config.toggle_steer_rolling = checked(ID_TOGGLE_STEER);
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
        else if (id == ID_DS_MUSIC && HIWORD(wp) == BN_CLICKED) {
            config.ds_music = checked(ID_DS_MUSIC);
            update_ds_music_status();
            if (!config.ds_music)
                message(S(L"Banda sonora original de PS3 seleccionada. Pulsa Guardar o Jugar para aplicarlo.",
                          L"Original PS3 soundtrack selected. Press Save or Play to apply it."));
            else if (ds_music_track_count(ds_music_directory()) == 0)
                message(S(L"El mod de música de DS aún no está instalado: pulsa Instalar para descargarlo.",
                          L"The DS soundtrack mod is not installed yet: press Install to download it."));
            else
                message(S(L"Banda sonora de Nintendo DS activada. Pulsa Guardar o Jugar para aplicarlo.",
                          L"Nintendo DS soundtrack enabled. Press Save or Play to apply it."));
        } else if (id == ID_DS_MUSIC_INSTALL)
            toggle_ds_music_pack();
        else if (id == ID_SAVE_EDITOR_INSTALL)
            toggle_save_editor_pack();
        else if (id == ID_SAVE_EDITOR_LAUNCH)
            launch_save_editor();
        else if (id == ID_MODS_OPEN_DIR)
            open_mods_folder();
        else if (id == ID_UPDATE_OPEN)
            open_update_page();
        else if (id == ID_UI_LANG && HIWORD(wp) == CBN_SELCHANGE) {
            read_controls();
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
    case WM_APP_HD_PROGRESS: {
        std::unique_ptr<std::wstring> line(reinterpret_cast<std::wstring *>(lp));
        if (line) {
            const bool progress = line->rfind(L"progress ", 0) == 0;
            if (!progress)
                hd_detail = *line;
            message(progress ? hd_progress_text(*line) : *line);
        }
        return 0;
    }
    case WM_APP_HD_DONE: {
        const int code = (int)wp;
        hd_busy = false;
        EnableWindow(GetDlgItem(window, ID_HD_INSTALL), TRUE);
        EnableWindow(GetDlgItem(window, ID_HD_TEX), TRUE);
        update_hd_button();
        if (code == 0) {
            /* Consolidate: the pack now lives under the profile's mods folder. */
            std::error_code legacy_ec;
            std::filesystem::remove_all(legacy_hd_texture_directory(), legacy_ec);
            check(ID_HD_TEX, true);
            config.hd_textures = true;
            message(S(L"Pack HD instalado. Marca «Texturas HD» y pulsa Jugar.",
                      L"HD pack installed. Tick \"HD textures\" and press Play."));
        } else {
            const std::wstring detail =
                hd_detail.empty() ? std::wstring(S(L"error desconocido", L"unknown error")) : hd_detail;
            message(S(L"No se pudo instalar el pack HD: ", L"Could not install the HD pack: ") + detail);
        }
        return 0;
    }
    case WM_APP_DS_MUSIC_PROGRESS: {
        std::unique_ptr<std::wstring> line(reinterpret_cast<std::wstring *>(lp));
        if (line) {
            const bool progress = line->rfind(L"progress ", 0) == 0;
            if (!progress)
                ds_music_detail = *line;
            message(progress ? ds_music_progress_text(*line) : *line);
        }
        return 0;
    }
    case WM_APP_DS_MUSIC_DONE: {
        const int code = (int)wp;
        ds_music_busy = false;
        EnableWindow(GetDlgItem(window, ID_DS_MUSIC_INSTALL), TRUE);
        EnableWindow(GetDlgItem(window, ID_DS_MUSIC), TRUE);
        update_ds_music_status();
        if (code == 0) {
            check(ID_DS_MUSIC, true);
            config.ds_music = true;
            message(S(L"Mod de música de DS instalado. Pulsa Guardar o Jugar para usarlo.",
                      L"DS soundtrack mod installed. Press Save or Play to use it."));
        } else {
            const std::wstring detail =
                ds_music_detail.empty() ? std::wstring(S(L"error desconocido", L"unknown error")) : ds_music_detail;
            message(S(L"No se pudo instalar la música de DS: ", L"Could not install the DS soundtrack: ") + detail);
        }
        return 0;
    }
    case WM_APP_SAVE_EDITOR_PROGRESS: {
        std::unique_ptr<std::wstring> line(reinterpret_cast<std::wstring *>(lp));
        if (line) {
            const bool progress = line->rfind(L"progress ", 0) == 0;
            if (!progress)
                save_editor_detail = *line;
            message(progress ? save_editor_progress_text(*line) : *line);
        }
        return 0;
    }
    case WM_APP_SAVE_EDITOR_DONE: {
        const int code = (int)wp;
        save_editor_busy = false;
        EnableWindow(GetDlgItem(window, ID_SAVE_EDITOR_INSTALL), TRUE);
        update_save_editor_status();
        if (code == 0) {
            message(S(L"Editor de partidas instalado. Pulsa «Abrir editor» para iniciarlo.",
                      L"Save editor installed. Press \"Open editor\" to launch it."));
        } else {
            const std::wstring detail =
                save_editor_detail.empty() ? std::wstring(S(L"error desconocido", L"unknown error"))
                                           : save_editor_detail;
            message(S(L"No se pudo instalar el editor de partidas: ", L"Could not install the save editor: ") + detail);
        }
        return 0;
    }
    case WM_APP_UPDATE_AVAILABLE: {
        std::unique_ptr<std::wstring> tag(reinterpret_cast<std::wstring *>(lp));
        if (!tag || tag->empty())
            return 0;
        available_update_tag = *tag;
        sync_update_notice();
        const std::wstring prompt =
            S(L"Hay una nueva actualización disponible (", L"A new update is available (") +
            available_update_tag + S(L", actual v", L", current v") + CURRENT_VERSION +
            S(L").\n\n¿Quieres abrir la página de descarga en GitHub?",
              L").\n\nDo you want to open the download page on GitHub?");
        if (MessageBoxW(window, prompt.c_str(),
                        S(L"Actualización disponible", L"Update available"),
                        MB_YESNO | MB_ICONINFORMATION) == IDYES) {
            open_update_page();
        }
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
    apply_environment(config, path);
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
    bool play_mode = false;
    std::wstring data_arg, game_arg;
    if (argv) {
        for (int i = 1; i < argc; ++i) {
            const std::wstring arg = argv[i];
            if (arg == L"--play")
                play_mode = true;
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
    const bool recomp_managed = !data_arg.empty() || GetEnvironmentVariableW(L"RECOMPLAUNCHER_DATA", nullptr, 0) != 0;
    /* RecompLauncher passes --data; resolve player.ini inside that profile. */
    if (!data_arg.empty())
        _wputenv_s(L"RECOMPLAUNCHER_DATA", data_arg.c_str());
    path = player::config_path();
    std::wstring error;
    player::load(config, path, &error);
    if (play_mode) {
        const int code = play_headless(argc, argv, game_arg);
        LocalFree(argv);
        return code;
    }
    LocalFree(argv);
    launcher_theme::initialize(directory);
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
    if (!recomp_managed)
        start_update_check(hwnd);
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
    return 0;
}
