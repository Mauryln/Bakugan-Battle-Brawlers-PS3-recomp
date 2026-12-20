#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <windowsx.h>
#include <objidl.h>
#include <gdiplus.h>

#include "online_overlay.h"
#include "bakugan_ui_assets.h"
#include "input_bridge.h"
#include "player_config.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <mutex>

extern bool bakugan_online_start_host();
extern void bakugan_online_stop_all();
extern HWND bakugan_overlay_hwnd();

namespace bakugan::online_ui {

// --- Localization ---

UiLang resolve_ui_language(const char *ps3_lang_env, unsigned short win_primary_lang) {
    if (ps3_lang_env && *ps3_lang_env) {
        if (_stricmp(ps3_lang_env, "es") == 0 || std::strcmp(ps3_lang_env, "3") == 0) return UiLang::Es;
        if (_stricmp(ps3_lang_env, "fr") == 0 || std::strcmp(ps3_lang_env, "2") == 0) return UiLang::Fr;
        if (_stricmp(ps3_lang_env, "de") == 0 || std::strcmp(ps3_lang_env, "4") == 0) return UiLang::De;
        if (_stricmp(ps3_lang_env, "it") == 0 || std::strcmp(ps3_lang_env, "5") == 0) return UiLang::It;
        if (_stricmp(ps3_lang_env, "nl") == 0 || std::strcmp(ps3_lang_env, "6") == 0) return UiLang::Nl;
        if (_stricmp(ps3_lang_env, "sv") == 0 || std::strcmp(ps3_lang_env, "14") == 0) return UiLang::Sv;
        if (_stricmp(ps3_lang_env, "en") == 0 || _stricmp(ps3_lang_env, "en-us") == 0 ||
            _stricmp(ps3_lang_env, "en-gb") == 0 || std::strcmp(ps3_lang_env, "1") == 0 ||
            std::strcmp(ps3_lang_env, "18") == 0) {
            return UiLang::En;
        }
    }
    switch (win_primary_lang) {
        case LANG_SPANISH: return UiLang::Es;
        case LANG_FRENCH: return UiLang::Fr;
        case LANG_GERMAN: return UiLang::De;
        case LANG_ITALIAN: return UiLang::It;
        case LANG_DUTCH: return UiLang::Nl;
        case LANG_SWEDISH: return UiLang::Sv;
        default: return UiLang::En;
    }
}

namespace {
constexpr UiText kTextEn = {
    L"MULTIPLAYER",
    L"Play Battle Arena online with friends.",
    L"MULTIPLAYER",
    L"CREATE ROOM",
    L"JOIN ROOM",
    L"BACK",
    L"MULTIPLAYER ROOM (HOST)",
    L"Room code: ",
    L"Status: ",
    L"Starting...",
    L"The full BKL1 invite is private: use Copy Invite (never shown on screen).",
    L"Join request from ",
    L"\nFingerprint: ",
    L"APPROVE",
    L"REJECT",
    L"COPY INVITE",
    L"GO TO BATTLE ARENA",
    L"KICK P2",
    L"CLOSE ROOM",
    L"JOIN ROOM",
    L"Invite: [PRIVATE \u2022\u2022\u2022\u2022\u2022\u2022\u2022\u2022\u2022\u2022\u2022\u2022]",
    L"Invite: (empty - press Paste)",
    L"Player: ",
    L"Your fingerprint: ",
    L"CANCEL",
    L"PASTE INVITE",
    L"CONNECT",
    L"ROOM ",
    L"COPY",
    L"CLOSE ROOM",
    L"P",
    L" Free",
    L"Guest",
    L"D-Pad/Stick: Move   \u00D7: Confirm   \u25CB: Back",
    L"D-Pad/Stick: Move   \u00D7: Confirm   \u25A1: Copy Invite   \u25CB: Close",
    L"D-Pad/Stick: Move   \u00D7: Confirm   \u25A1: Paste Invite   \u25CB: Back",
    L"SELECT: Bar   \u25A1: Copy   \u25CB: Exit Bar",
    "Clipboard is empty",
    "Invite pasted (private)",
    "Paste a BKL1 invite first",
    "Could not start room (Sunshine missing or port busy)",
    "BKL1 invite copied to clipboard",
    "Invite not available yet",
    "Could not start guest connection",
};

constexpr UiText kTextEs = {
    L"MULTIJUGADOR",
    L"Juega Arena de batalla online con amigos.",
    L"MULTIJUGADOR",
    L"CREAR SALA",
    L"UNIRSE A SALA",
    L"VOLVER",
    L"SALA MULTIJUGADOR (ANFITRION)",
    L"Codigo de sala: ",
    L"Estado: ",
    L"Iniciando...",
    L"La invitacion completa BKL1 es privada: usa Copiar invitacion (nunca se muestra en pantalla).",
    L"Solicitud de ",
    L"\nHuella: ",
    L"APROBAR",
    L"RECHAZAR",
    L"COPIAR INVITACION",
    L"IR A ARENA DE BATALLA",
    L"EXPULSAR J2",
    L"CERRAR SALA",
    L"UNIRSE A SALA",
    L"Invitacion: [PRIVADA \u2022\u2022\u2022\u2022\u2022\u2022\u2022\u2022\u2022\u2022\u2022\u2022]",
    L"Invitacion: (vacia - pulsa Pegar)",
    L"Jugador: ",
    L"Tu huella: ",
    L"CANCELAR",
    L"PEGAR INVITACION",
    L"CONECTAR",
    L"SALA ",
    L"COPIAR",
    L"CERRAR SALA",
    L"J",
    L" Libre",
    L"Invitado",
    L"Cruceta/Stick: Mover   \u00D7: Aceptar   \u25CB: Volver",
    L"Cruceta/Stick: Mover   \u00D7: Aceptar   \u25A1: Copiar invitacion   \u25CB: Cerrar",
    L"Cruceta/Stick: Mover   \u00D7: Aceptar   \u25A1: Pegar invitacion   \u25CB: Volver",
    L"SELECT: Barra   \u25A1: Copiar   \u25CB: Salir barra",
    "Portapapeles vacio",
    "Invitacion pegada (privada)",
    "Pega una invitacion BKL1 primero",
    "No se pudo iniciar la sala (falta Sunshine o puerto ocupado)",
    "Invitacion BKL1 copiada al portapapeles",
    "Invitacion aun no disponible",
    "No se pudo iniciar la conexion de invitado",
};

UiText make_labeled_en(const wchar_t *label, const wchar_t *desc) {
    UiText t = kTextEn;
    t.main_menu_label = label;
    t.main_menu_desc = desc;
    t.mode_title = label;
    return t;
}

const UiText kTextFr = make_labeled_en(L"MULTIJOUEUR", L"Jouez a l'Arene de combat en ligne avec des amis.");
const UiText kTextDe = make_labeled_en(L"MEHRSPIELER", L"Spiele Kampfarena online mit Freunden.");
const UiText kTextIt = make_labeled_en(L"MULTIGIOCATORE", L"Gioca nell'Arena di battaglia online con gli amici.");
const UiText kTextNl = make_labeled_en(L"MULTIPLAYER", L"Speel Gevechtsarena online met vrienden.");
const UiText kTextSv = make_labeled_en(L"FLERSPELARE", L"Spela Stridsarena online med vanner.");
} // namespace

const UiText &ui_text(UiLang lang) {
    switch (lang) {
        case UiLang::Es: return kTextEs;
        case UiLang::Fr: return kTextFr;
        case UiLang::De: return kTextDe;
        case UiLang::It: return kTextIt;
        case UiLang::Nl: return kTextNl;
        case UiLang::Sv: return kTextSv;
        default: return kTextEn;
    }
}

// --- PadRepeater ---

PadNavEvents PadRepeater::step(uint16_t buttons, uint8_t lx, uint8_t ly, uint64_t now_ms) {
    uint16_t cur = buttons & kNavMask;
    if (ly < 64) cur |= kBtnUp;
    else if (ly > 192) cur |= kBtnDown;
    if (lx < 64) cur |= kBtnLeft;
    else if (lx > 192) cur |= kBtnRight;

    const uint16_t pressed = uint16_t(cur & ~prev_);
    prev_ = cur;

    PadNavEvents ev{};
    ev.confirm    = (pressed & kBtnCross) != 0;
    ev.back       = (pressed & kBtnCircle) != 0;
    ev.shortcut   = (pressed & kBtnSquare) != 0;
    ev.toggle_bar = (pressed & kBtnSelect) != 0;

    constexpr uint16_t kDirOrder[4] = {kBtnUp, kBtnDown, kBtnLeft, kBtnRight};
    uint16_t new_dir = 0;
    for (uint16_t d : kDirOrder) {
        if (pressed & d) { new_dir = d; break; }
    }
    if (new_dir) {
        held_dir_ = new_dir;
        next_repeat_ms_ = now_ms + kRepeatDelayMs;
        ev.up    = new_dir == kBtnUp;
        ev.down  = new_dir == kBtnDown;
        ev.left  = new_dir == kBtnLeft;
        ev.right = new_dir == kBtnRight;
    } else if (held_dir_ && (cur & held_dir_)) {
        if (now_ms >= next_repeat_ms_) {
            next_repeat_ms_ = now_ms + kRepeatRateMs;
            ev.up    = held_dir_ == kBtnUp;
            ev.down  = held_dir_ == kBtnDown;
            ev.left  = held_dir_ == kBtnLeft;
            ev.right = held_dir_ == kBtnRight;
        }
    } else {
        held_dir_ = 0;
        next_repeat_ms_ = 0;
    }
    return ev;
}

// --- Pure Controller state machine ---

void Controller::set_language(UiLang lang) {
    if (lang_ == lang) return;
    const bool was_default = (guest_label_ == "Guest" || guest_label_ == "Invitado");
    lang_ = lang;
    if (was_default) guest_label_ = (lang == UiLang::Es) ? "Invitado" : "Guest";
}

void Controller::return_to_main_menu(int restore_row) {
    screen_ = Screen::MainMenuEntry;
    arena_bar_focused_ = false;
    arena_auto_focused_ = false;
    selected_ = 0;
    restore_row_ = (restore_row >= 0 && restore_row <= 4) ? restore_row : kMultiplayerMenuRow;
    toast_.clear();
}

void Controller::open_mode_select() {
    screen_ = Screen::ModeSelect;
    selected_ = 0;
    arena_bar_focused_ = false;
    arena_auto_focused_ = false;
    toast_.clear();
}

void Controller::on_host_start_failed(std::string msg) {
    screen_ = Screen::ModeSelect;
    selected_ = 0;
    arena_dispatch_ = false;
    toast_ = std::move(msg);
}

int Controller::item_count(const lobby::UiSnapshot &snap) const {
    switch (screen_) {
        case Screen::ModeSelect: return 3; // Create, Join, Back
        case Screen::HostLobby:
            if (snap.pending.active) return 2; // Approve, Reject
            return snap.seats[1].occupied ? 4 : 3; // Copy, Enter Arena, [Kick P2], Close
        case Screen::GuestJoin:
            return snap.mode == lobby::UiMode::Guest && snap.guest_state != lobby::GuestState::Cerrado
                       ? 1 // Cancel
                       : 3; // Paste invite, Connect, Back
        case Screen::ArenaBar:
            if (snap.pending.active) return 3; // Approve, Reject, Close
            return 2; // Copy invite, Close
        default: return 0;
    }
}

HitRect Controller::button_rect(int idx, const lobby::UiSnapshot &snap) const {
    if (screen_ == Screen::ModeSelect) {
        return {430.0f, 260.0f + idx * 72.0f, 420.0f, 56.0f};
    }
    if (screen_ == Screen::HostLobby) {
        if (snap.pending.active) {
            return {410.0f + idx * 240.0f, 468.0f, 220.0f, 52.0f};
        }
        const int n = item_count(snap);
        const float start_y = n == 4 ? 404.0f : 428.0f;
        return {430.0f, start_y + idx * 54.0f, 420.0f, 44.0f};
    }
    if (screen_ == Screen::GuestJoin) {
        if (snap.mode == lobby::UiMode::Guest && snap.guest_state != lobby::GuestState::Cerrado) {
            return {490.0f, 466.0f, 300.0f, 50.0f};
        }
        return {430.0f, 376.0f + idx * 60.0f, 420.0f, 48.0f};
    }
    if (screen_ == Screen::ArenaBar) {
        if (snap.pending.active) {
            return {760.0f + idx * 165.0f, 16.0f, 155.0f, 34.0f};
        }
        return {920.0f + idx * 168.0f, 16.0f, 158.0f, 34.0f};
    }
    return {};
}

Action Controller::sync(bool on_main_menu, int /*main_menu_row*/, bool on_chara_select,
                        const lobby::UiSnapshot &snap) {
    if (snap.mode == lobby::UiMode::Guest && snap.embedded_stream) {
        screen_ = Screen::GuestStreaming;
        return Action::None;
    }
    if (screen_ == Screen::GuestStreaming && (!snap.embedded_stream || snap.mode == lobby::UiMode::Local)) {
        screen_ = on_main_menu ? Screen::MainMenuEntry : Screen::Hidden;
        selected_ = 0;
        return Action::None;
    }
    if (on_chara_select) {
        if (snap.mode == lobby::UiMode::Host) {
            seen_arena_ = true;
            screen_ = Screen::ArenaBar;
            if (snap.pending.active) {
                if (!arena_bar_focused_) {
                    arena_bar_focused_ = true;
                    arena_auto_focused_ = true;
                    selected_ = 0;
                }
            } else if (arena_auto_focused_) {
                arena_bar_focused_ = false;
                arena_auto_focused_ = false;
                selected_ = 0;
            }
            const int n = item_count(snap);
            if (n > 0 && selected_ >= n) selected_ = 0;
        } else if (!is_modal()) {
            screen_ = Screen::Hidden;
            arena_bar_focused_ = false;
            arena_auto_focused_ = false;
        }
        return Action::None;
    }
    if (on_main_menu) {
        // Returning from Arena selector to Main Menu auto-closes the active host room.
        if (seen_arena_ && snap.mode == lobby::UiMode::Host) {
            seen_arena_ = false;
            return_to_main_menu(kMultiplayerMenuRow);
            return Action::StopAll;
        }
        if (screen_ == Screen::Hidden || screen_ == Screen::ArenaBar) {
            screen_ = Screen::MainMenuEntry;
            arena_bar_focused_ = false;
            arena_auto_focused_ = false;
            selected_ = 0;
        }
        if (screen_ == Screen::HostLobby && snap.mode == lobby::UiMode::Local) {
            return_to_main_menu(kMultiplayerMenuRow);
        }
        const int n = item_count(snap);
        if (n > 0 && selected_ >= n) selected_ = n - 1;
        return Action::None;
    }
    if (!is_modal()) {
        screen_ = Screen::Hidden;
        arena_bar_focused_ = false;
        arena_auto_focused_ = false;
    }
    return Action::None;
}

Action Controller::on_up(const lobby::UiSnapshot &snap) {
    if (screen_ == Screen::MainMenuEntry) return Action::None;
    if (screen_ == Screen::ArenaBar && !(arena_bar_focused_ || snap.pending.active))
        return Action::None;
    const int n = item_count(snap);
    if (n > 0) selected_ = (selected_ + n - 1) % n;
    return Action::None;
}

Action Controller::on_down(const lobby::UiSnapshot &snap) {
    if (screen_ == Screen::MainMenuEntry) return Action::None;
    if (screen_ == Screen::ArenaBar && !(arena_bar_focused_ || snap.pending.active))
        return Action::None;
    const int n = item_count(snap);
    if (n > 0) selected_ = (selected_ + 1) % n;
    return Action::None;
}

Action Controller::on_left(const lobby::UiSnapshot &snap) {
    if ((screen_ == Screen::HostLobby && snap.pending.active) ||
        (screen_ == Screen::ArenaBar && (arena_bar_focused_ || snap.pending.active))) {
        const int n = item_count(snap);
        if (n > 0) selected_ = (selected_ + n - 1) % n;
    }
    return Action::None;
}

Action Controller::on_right(const lobby::UiSnapshot &snap) {
    if ((screen_ == Screen::HostLobby && snap.pending.active) ||
        (screen_ == Screen::ArenaBar && (arena_bar_focused_ || snap.pending.active))) {
        const int n = item_count(snap);
        if (n > 0) selected_ = (selected_ + 1) % n;
    }
    return Action::None;
}

Action Controller::on_shortcut(const lobby::UiSnapshot &snap) {
    if (screen_ == Screen::HostLobby && !snap.pending.active) return Action::CopyInvite;
    if (screen_ == Screen::ArenaBar && !snap.pending.active) return Action::CopyInvite;
    if (screen_ == Screen::GuestJoin) {
        const bool connecting = snap.mode == lobby::UiMode::Guest &&
                                snap.guest_state != lobby::GuestState::Cerrado;
        if (!connecting) return Action::PasteInvite;
    }
    return Action::None;
}

void Controller::on_toggle_arena_bar(const lobby::UiSnapshot &snap) {
    if (screen_ != Screen::ArenaBar) return;
    if (snap.pending.active) {
        arena_bar_focused_ = true;
        return;
    }
    arena_bar_focused_ = !arena_bar_focused_;
    arena_auto_focused_ = false;
    selected_ = 0;
}

Action Controller::on_accept(const lobby::UiSnapshot &snap) {
    if (screen_ == Screen::ModeSelect) {
        if (selected_ == 0) {
            // Start host in background and auto-dispatch straight to Battle Arena (MenuDispatch 1).
            arena_dispatch_ = true;
            screen_ = Screen::Hidden;
            selected_ = 0;
            toast_.clear();
            return Action::StartHost;
        }
        if (selected_ == 1) {
            screen_ = Screen::GuestJoin;
            selected_ = 0;
            toast_.clear();
            return Action::None;
        }
        return_to_main_menu(kMultiplayerMenuRow);
        return Action::None;
    }
    if (screen_ == Screen::HostLobby) {
        if (snap.pending.active) {
            return selected_ == 0 ? Action::ApproveRequest : Action::RejectRequest;
        }
        const bool has_j2 = snap.seats[1].occupied;
        if (selected_ == 0) return Action::CopyInvite;
        if (selected_ == 1) {
            arena_dispatch_ = true;
            screen_ = Screen::Hidden;
            return Action::EnterArena;
        }
        if (has_j2 && selected_ == 2) return Action::KickJ2;
        return_to_main_menu(kMultiplayerMenuRow);
        return Action::StopAll;
    }
    if (screen_ == Screen::GuestJoin) {
        const bool connecting = snap.mode == lobby::UiMode::Guest &&
                                snap.guest_state != lobby::GuestState::Cerrado;
        if (connecting) {
            return_to_main_menu(kMultiplayerMenuRow);
            return Action::StopAll;
        }
        if (selected_ == 0) return Action::PasteInvite;
        if (selected_ == 1) {
            if (guest_invite_.empty()) {
                toast_ = ui_text(lang_).toast_invite_required;
                return Action::None;
            }
            return Action::StartGuest;
        }
        return_to_main_menu(kMultiplayerMenuRow);
        return Action::StopAll;
    }
    if (screen_ == Screen::ArenaBar) {
        if (!(arena_bar_focused_ || snap.pending.active)) return Action::None;
        if (snap.pending.active) {
            if (selected_ == 0) return Action::ApproveRequest;
            if (selected_ == 1) return Action::RejectRequest;
            arena_bar_focused_ = false;
            arena_auto_focused_ = false;
            screen_ = Screen::Hidden;
            return Action::StopAll;
        }
        if (selected_ == 0) return Action::CopyInvite;
        arena_bar_focused_ = false;
        arena_auto_focused_ = false;
        screen_ = Screen::Hidden;
        return Action::StopAll;
    }
    return Action::None;
}

Action Controller::on_back(const lobby::UiSnapshot &snap) {
    if (screen_ == Screen::ModeSelect) {
        return_to_main_menu(kMultiplayerMenuRow);
        return Action::None;
    }
    if (screen_ == Screen::HostLobby) {
        if (snap.pending.active) return Action::RejectRequest;
        return_to_main_menu(kMultiplayerMenuRow);
        return Action::StopAll;
    }
    if (screen_ == Screen::GuestJoin || screen_ == Screen::GuestStreaming) {
        return_to_main_menu(kMultiplayerMenuRow);
        return Action::StopAll;
    }
    if (screen_ == Screen::ArenaBar && (arena_bar_focused_ || snap.pending.active)) {
        if (snap.pending.active) return Action::RejectRequest;
        arena_bar_focused_ = false;
        arena_auto_focused_ = false;
        return Action::None;
    }
    return Action::None;
}

Action Controller::step_pad(const PadNavEvents &ev, int /*main_menu_row*/, const lobby::UiSnapshot &snap) {
    if (screen_ == Screen::Hidden || screen_ == Screen::MainMenuEntry) return Action::None;
    if (screen_ == Screen::ArenaBar) {
        if (ev.toggle_bar) { on_toggle_arena_bar(snap); return Action::None; }
        if (ev.shortcut) return on_shortcut(snap);
        if (!(arena_bar_focused_ || snap.pending.active)) return Action::None;
        if (ev.left || ev.up) return on_left(snap);
        if (ev.right || ev.down) return on_right(snap);
        if (ev.confirm) return on_accept(snap);
        if (ev.back) return on_back(snap);
        return Action::None;
    }
    if (ev.shortcut) return on_shortcut(snap);
    if (ev.up) return on_up(snap);
    if (ev.down) return on_down(snap);
    if (ev.left) return on_left(snap);
    if (ev.right) return on_right(snap);
    if (ev.confirm) return on_accept(snap);
    if (ev.back) return on_back(snap);
    return Action::None;
}

void Controller::on_hover(float lx, float ly, const lobby::UiSnapshot &snap) {
    if (screen_ == Screen::MainMenuEntry) return;
    const int n = item_count(snap);
    for (int i = 0; i < n; ++i) {
        if (button_rect(i, snap).contains(lx, ly)) {
            selected_ = i;
            if (screen_ == Screen::ArenaBar) arena_bar_focused_ = true;
            return;
        }
    }
}

Action Controller::on_click(float lx, float ly, const lobby::UiSnapshot &snap) {
    if (screen_ == Screen::MainMenuEntry) return Action::None;
    const int n = item_count(snap);
    for (int i = 0; i < n; ++i) {
        if (button_rect(i, snap).contains(lx, ly)) {
            selected_ = i;
            if (screen_ == Screen::ArenaBar) arena_bar_focused_ = true;
            return on_accept(snap);
        }
    }
    return Action::None;
}

// --- Runtime GDI+ rendering & Win32/clipboard integration ---

namespace {
std::mutex g_mtx;
Controller g_ctrl;
PadRepeater g_pad;
std::atomic<unsigned> g_main_menu_flip{0};
std::atomic<int> g_main_menu_row{0};
std::atomic<unsigned> g_chara_select_flip{0};
std::atomic<bool> g_modal{false};
std::atomic<bool> g_visible{false};
std::atomic<bool> g_blocks_guest{false};
std::atomic<int> g_restore_row{-1};
std::atomic<bool> g_arena_dispatch{false};
bool g_was_capturing = false;
bool g_release_guard = false;
uint64_t g_release_deadline_ms = 0;
float g_last_mouse_x = -1.0f;
float g_last_mouse_y = -1.0f;

std::wstring to_wide(const std::string &s) {
    if (s.empty()) return {};
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0);
    std::wstring w(size_t(n), L'\0');
    if (n > 0) MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), w.data(), n);
    return w;
}

void copy_to_clipboard(const std::string &text) {
    if (text.empty() || !OpenClipboard(nullptr)) return;
    EmptyClipboard();
    HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE, text.size() + 1);
    if (mem) {
        if (void *p = GlobalLock(mem)) {
            memcpy(p, text.c_str(), text.size() + 1);
            GlobalUnlock(mem);
            SetClipboardData(CF_TEXT, mem);
        }
    }
    CloseClipboard();
}

std::string paste_from_clipboard() {
    std::string out;
    if (!OpenClipboard(nullptr)) return out;
    if (HANDLE h = GetClipboardData(CF_TEXT)) {
        if (const char *p = static_cast<const char *>(GlobalLock(h))) {
            out = p;
            GlobalUnlock(h);
        }
    }
    CloseClipboard();
    while (!out.empty() && (out.back() == '\r' || out.back() == '\n' || out.back() == ' '))
        out.pop_back();
    size_t start = 0;
    while (start < out.size() && (out[start] == ' ' || out[start] == '\t')) ++start;
    return out.substr(start);
}

void publish_atomics(const Controller &ctrl, const lobby::UiSnapshot &snap, bool blocks_guest);

void execute_action(Action act, const lobby::UiSnapshot &snap, UiLang lang) {
    const UiText &t = ui_text(lang);
    switch (act) {
        case Action::StartHost:
            if (bakugan_online_start_host()) {
                g_arena_dispatch.store(true, std::memory_order_release);
                lobby::ui_set_host_in_arena(true);
            } else {
                std::lock_guard<std::mutex> lk(g_mtx);
                g_ctrl.on_host_start_failed(t.toast_host_failed);
                publish_atomics(g_ctrl, snap, true);
            }
            break;
        case Action::StopAll:
            bakugan_online_stop_all();
            break;
        case Action::CopyInvite:
            if (!snap.invite_clipboard.empty()) {
                copy_to_clipboard(snap.invite_clipboard);
                std::lock_guard<std::mutex> lk(g_mtx);
                g_ctrl.set_toast(t.toast_invite_copied);
            } else {
                std::lock_guard<std::mutex> lk(g_mtx);
                g_ctrl.set_toast(t.toast_invite_unavailable);
            }
            break;
        case Action::EnterArena:
            g_arena_dispatch.store(true, std::memory_order_release);
            lobby::ui_set_host_in_arena(true);
            break;
        case Action::ApproveRequest:
            if (snap.pending.active) lobby::ui_decide_request(snap.pending.id, true);
            break;
        case Action::RejectRequest:
            if (snap.pending.active) lobby::ui_decide_request(snap.pending.id, false);
            break;
        case Action::KickJ2:
            lobby::ui_kick_seat(1);
            break;
        case Action::PasteInvite: {
            std::string inv = paste_from_clipboard();
            std::lock_guard<std::mutex> lk(g_mtx);
            g_ctrl.set_guest_invite(std::move(inv));
            break;
        }
        case Action::StartGuest: {
            std::string inv, label;
            {
                std::lock_guard<std::mutex> lk(g_mtx);
                inv = g_ctrl.guest_invite();
                label = g_ctrl.guest_label();
            }
            const auto data_dir = std::filesystem::path(player::config_path()).parent_path().wstring();
            const HWND hwnd = bakugan_overlay_hwnd();
            if (!lobby::ui_start_guest(data_dir, inv, label, reinterpret_cast<uintptr_t>(hwnd))) {
                std::lock_guard<std::mutex> lk(g_mtx);
                g_ctrl.set_toast(t.toast_guest_failed);
            }
            break;
        }
        default: break;
    }
}

void draw_outlined_text(Gdiplus::Graphics &gr, const std::wstring &text,
                        const Gdiplus::RectF &box, float px, Gdiplus::Color fill,
                        Gdiplus::StringAlignment align = Gdiplus::StringAlignmentCenter) {
    Gdiplus::Font font(L"Segoe UI", px, Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
    Gdiplus::StringFormat fmt;
    fmt.SetAlignment(align);
    fmt.SetLineAlignment(Gdiplus::StringAlignmentCenter);
    fmt.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);
    Gdiplus::SolidBrush shadow(Gdiplus::Color(225, 4, 8, 16));
    Gdiplus::RectF sbox = box;
    sbox.X += 1.5f;
    sbox.Y += 1.5f;
    gr.DrawString(text.c_str(), -1, &font, sbox, &fmt, &shadow);
    Gdiplus::SolidBrush brush(fill);
    gr.DrawString(text.c_str(), -1, &font, box, &fmt, &brush);
}

// Game-authentic main menu typography: ALL CAPS, bold-italic, left-aligned, heavy black outline.
void draw_bar_button(Gdiplus::Graphics &gr, const bakugan::ui::GdiAtlasSet &atlases,
                     const Gdiplus::RectF &r, const std::wstring &label, bool selected) {
    Gdiplus::Bitmap *bar = selected ? atlases.menu_bar_blue.get() : atlases.menu_bar_gray.get();
    if (bar) {
        gr.DrawImage(bar, r);
    } else {
        Gdiplus::SolidBrush bg(selected ? Gdiplus::Color(235, 32, 118, 210)
                                        : Gdiplus::Color(220, 44, 52, 68));
        Gdiplus::Pen border(selected ? Gdiplus::Color(255, 130, 215, 255)
                                     : Gdiplus::Color(210, 140, 152, 174), 2.0f);
        gr.FillRectangle(&bg, r);
        gr.DrawRectangle(&border, r);
    }
    draw_outlined_text(gr, label, r, std::max(14.0f, r.Height * 0.42f),
                       selected ? Gdiplus::Color(255, 255, 255, 255)
                                : Gdiplus::Color(240, 224, 232, 245));
}

void draw_panel_box(Gdiplus::Graphics &gr, const Gdiplus::RectF &box, const std::wstring &title) {
    Gdiplus::SolidBrush dim(Gdiplus::Color(150, 4, 8, 16));
    gr.FillRectangle(&dim, 0.0f, 0.0f, 1280.0f, 720.0f);
    Gdiplus::SolidBrush panel(Gdiplus::Color(238, 14, 24, 42));
    Gdiplus::Pen frame(Gdiplus::Color(255, 72, 168, 255), 3.0f);
    gr.FillRectangle(&panel, box);
    gr.DrawRectangle(&frame, box);
    Gdiplus::SolidBrush hdr(Gdiplus::Color(245, 22, 64, 122));
    gr.FillRectangle(&hdr, box.X, box.Y, box.Width, 54.0f);
    draw_outlined_text(gr, title, {box.X + 16.0f, box.Y, box.Width - 32.0f, 54.0f},
                       26.0f, Gdiplus::Color(255, 255, 255, 255));
}

void draw_seat_badges(Gdiplus::Graphics &gr, const bakugan::ui::GdiAtlasSet &atlases,
                      const UiText &t, const lobby::UiSnapshot &snap,
                      float x, float y, float w, float h, float gap) {
    static const Gdiplus::Color kFallback[4] = {
        Gdiplus::Color(235, 36, 118, 210), Gdiplus::Color(235, 200, 54, 54),
        Gdiplus::Color(235, 48, 168, 72),  Gdiplus::Color(235, 214, 166, 36),
    };
    for (int i = 0; i < 4; ++i) {
        Gdiplus::RectF br(x + i * (w + gap), y, w, h);
        const bool occ = snap.seats[i].occupied;
        if (atlases.player_badges[i]) {
            gr.DrawImage(atlases.player_badges[i].get(), br);
        } else {
            Gdiplus::SolidBrush b(occ ? kFallback[i] : Gdiplus::Color(160, 40, 46, 56));
            gr.FillRectangle(&b, br);
        }
        if (!occ) {
            Gdiplus::SolidBrush mask(Gdiplus::Color(150, 12, 16, 24));
            gr.FillRectangle(&mask, br);
        }
        const std::wstring text = occ ? to_wide(snap.seats[i].label)
                                      : (std::wstring(t.seat_prefix) + std::to_wstring(i + 1) + t.seat_free);
        draw_outlined_text(gr, text, {br.X + 4.0f, br.Y, br.Width - 8.0f, br.Height},
                           h * 0.42f, Gdiplus::Color(255, 255, 255, 255));
    }
}

void draw_main_menu_desc_text(Gdiplus::Graphics &gr, const wchar_t *desc) {
    // Draw only the clean localized text over the game's native bottom gradient (no extra black box).
    const HitRect &d = Controller::kDescBarRect;
    draw_outlined_text(gr, desc, {d.x - 30.0f, d.y - 2.0f, d.w + 60.0f, d.h + 4.0f},
                       22.0f, Gdiplus::Color(255, 255, 255, 255));
}

void publish_atomics(const Controller &ctrl, const lobby::UiSnapshot &snap, bool blocks_guest) {
    g_modal.store(ctrl.is_modal(), std::memory_order_relaxed);
    g_visible.store(ctrl.is_visible(), std::memory_order_relaxed);
    g_blocks_guest.store(blocks_guest, std::memory_order_relaxed);
    (void)snap;
}

UiLang active_ui_language() {
    return resolve_ui_language(std::getenv("PS3_LANG"),
                               static_cast<unsigned short>(PRIMARYLANGID(GetUserDefaultUILanguage())));
}
} // namespace

void notify_main_menu(unsigned flip, int cursor_row) {
    g_main_menu_flip.store(flip, std::memory_order_relaxed);
    g_main_menu_row.store(cursor_row, std::memory_order_relaxed);
}

void notify_chara_select(unsigned flip) {
    g_chara_select_flip.store(flip, std::memory_order_relaxed);
}

void open_mode_select_from_main_menu() {
    const auto snap = lobby::ui_snapshot();
    std::lock_guard<std::mutex> lk(g_mtx);
    g_ctrl.open_mode_select();
    g_pad.reset();
    g_was_capturing = true;
    g_release_guard = true;
    g_release_deadline_ms = GetTickCount64() + 350;
    publish_atomics(g_ctrl, snap, true);
}

bool consume_arena_dispatch_request() {
    return g_arena_dispatch.exchange(false, std::memory_order_acq_rel);
}

int consume_main_menu_restore_row() {
    return g_restore_row.exchange(-1, std::memory_order_acq_rel);
}

bool overlay_is_modal() { return g_modal.load(std::memory_order_relaxed); }
bool overlay_is_visible() { return g_visible.load(std::memory_order_relaxed); }
bool overlay_blocks_guest_input() { return g_blocks_guest.load(std::memory_order_relaxed); }

void overlay_tick_and_render(Gdiplus::Graphics &gr, int width, int height,
                             const bakugan::ui::GdiAtlasSet &atlases,
                             unsigned flip, bool allow_input) {
    const unsigned mm_flip = g_main_menu_flip.load(std::memory_order_relaxed);
    const unsigned cs_flip = g_chara_select_flip.load(std::memory_order_relaxed);
    const bool on_mm = mm_flip != 0 && (flip - mm_flip) <= 8u;
    const bool on_cs = cs_flip != 0 && (flip - cs_flip) <= 8u;
    const int mm_row = g_main_menu_row.load(std::memory_order_relaxed);
    const auto snap = lobby::ui_snapshot();
    const UiLang lang = active_ui_language();
    const UiText &t = ui_text(lang);

    ps3_host_pad_report rep{};
    rep.lx = rep.ly = rep.rx = rep.ry = 128;
    const bool have_pad = allow_input && bakugan_input_j1_pad_snapshot(&rep);
    const uint64_t now_ms = GetTickCount64();

    Action sync_act = Action::None;
    Action pad_act = Action::None;
    Screen scr = Screen::Hidden;
    int sel = 0;
    bool bar_focused = false;
    std::string toast, guest_label;
    bool has_inv = false;
    {
        std::lock_guard<std::mutex> lk(g_mtx);
        g_ctrl.set_language(lang);
        sync_act = g_ctrl.sync(on_mm, mm_row, on_cs, snap);

        if (have_pad) {
            const PadNavEvents ev = g_pad.step(rep.buttons, rep.lx, rep.ly, now_ms);
            if (!g_release_guard) {
                pad_act = g_ctrl.step_pad(ev, mm_row, snap);
            }
        } else {
            g_pad.reset();
        }

        const int rr = g_ctrl.consume_restore_row();
        if (rr >= 0) g_restore_row.store(rr, std::memory_order_release);

        const bool now_capturing = g_ctrl.captures_guest_input(snap);
        if (g_was_capturing && !now_capturing) {
            g_release_guard = true;
            g_release_deadline_ms = now_ms + 500;
        }
        g_was_capturing = now_capturing;
        if (g_release_guard) {
            if (!have_pad || PadRepeater::is_neutral(rep.buttons, rep.lx, rep.ly) ||
                now_ms >= g_release_deadline_ms) {
                g_release_guard = false;
            }
        }

        scr = g_ctrl.screen();
        sel = g_ctrl.selected();
        bar_focused = g_ctrl.arena_bar_focused() || snap.pending.active;
        toast = g_ctrl.toast();
        guest_label = g_ctrl.guest_label();
        has_inv = g_ctrl.has_invite();
        publish_atomics(g_ctrl, snap, now_capturing || g_release_guard);
    }
    if (sync_act != Action::None) execute_action(sync_act, snap, lang);
    if (pad_act != Action::None) execute_action(pad_act, snap, lang);
    if (scr == Screen::Hidden || scr == Screen::GuestStreaming || width <= 0 || height <= 0) return;

    gr.SetSmoothingMode(Gdiplus::SmoothingModeHighQuality);
    gr.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
    gr.SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAliasGridFit);
    gr.ScaleTransform(float(width) / 1280.0f, float(height) / 720.0f);

    if (scr == Screen::MainMenuEntry) {
        if (mm_row == Controller::kMultiplayerMenuRow) {
            draw_main_menu_desc_text(gr, t.main_menu_desc);
        }
    } else if (scr == Screen::ModeSelect) {
        draw_panel_box(gr, {360.0f, 174.0f, 560.0f, 360.0f}, t.mode_title);
        if (!toast.empty()) {
            draw_outlined_text(gr, to_wide(toast), {376.0f, 232.0f, 528.0f, 26.0f},
                               16.0f, Gdiplus::Color(255, 255, 160, 140));
        }
        const wchar_t *labels[3] = {t.create_room, t.join_room, t.back};
        for (int i = 0; i < 3; ++i) {
            draw_bar_button(gr, atlases, {430.0f, 260.0f + i * 72.0f, 420.0f, 56.0f},
                            labels[i], sel == i);
        }
        draw_outlined_text(gr, t.pad_legend_modal, {376.0f, 488.0f, 528.0f, 30.0f},
                           14.0f, Gdiplus::Color(220, 185, 212, 240));
    } else if (scr == Screen::HostLobby) {
        draw_panel_box(gr, {260.0f, 88.0f, 760.0f, 568.0f}, t.host_title);
        const std::wstring header = std::wstring(t.room_code_prefix) +
                                    to_wide(snap.room_code.empty() ? "------" : snap.room_code) +
                                    L"   |   " + t.status_prefix +
                                    (snap.status.empty() ? std::wstring(t.starting) : to_wide(snap.status));
        draw_outlined_text(gr, header, {284.0f, 156.0f, 712.0f, 36.0f}, 20.0f,
                           Gdiplus::Color(255, 220, 238, 255));
        draw_seat_badges(gr, atlases, t, snap, 290.0f, 208.0f, 166.0f, 44.0f, 12.0f);
        draw_outlined_text(gr, t.privacy_note, {284.0f, 270.0f, 712.0f, 32.0f}, 16.0f,
                           Gdiplus::Color(220, 178, 206, 238));
        if (!toast.empty()) {
            draw_outlined_text(gr, to_wide(toast), {284.0f, 310.0f, 712.0f, 30.0f}, 18.0f,
                               Gdiplus::Color(255, 140, 245, 170));
        }
        if (snap.pending.active) {
            Gdiplus::SolidBrush box(Gdiplus::Color(235, 26, 46, 78));
            Gdiplus::Pen pen(Gdiplus::Color(255, 255, 208, 72), 2.5f);
            Gdiplus::RectF pr(320.0f, 356.0f, 640.0f, 186.0f);
            gr.FillRectangle(&box, pr);
            gr.DrawRectangle(&pen, pr);
            const std::wstring req = std::wstring(t.request_from) + to_wide(snap.pending.label) +
                                     t.fingerprint_prefix + to_wide(snap.pending.fingerprint);
            draw_outlined_text(gr, req, {340.0f, 368.0f, 600.0f, 82.0f}, 20.0f,
                               Gdiplus::Color(255, 255, 244, 196));
            draw_bar_button(gr, atlases, {410.0f, 468.0f, 220.0f, 52.0f}, t.approve, sel == 0);
            draw_bar_button(gr, atlases, {650.0f, 468.0f, 220.0f, 52.0f}, t.reject, sel == 1);
        } else {
            const bool has_j2 = snap.seats[1].occupied;
            const float y0 = has_j2 ? 404.0f : 428.0f;
            int idx = 0;
            draw_bar_button(gr, atlases, {430.0f, y0 + idx * 54.0f, 420.0f, 44.0f}, t.copy_invite, sel == idx); ++idx;
            draw_bar_button(gr, atlases, {430.0f, y0 + idx * 54.0f, 420.0f, 44.0f}, t.enter_arena, sel == idx); ++idx;
            if (has_j2) {
                draw_bar_button(gr, atlases, {430.0f, y0 + idx * 54.0f, 420.0f, 44.0f}, t.kick_j2, sel == idx); ++idx;
            }
            draw_bar_button(gr, atlases, {430.0f, y0 + idx * 54.0f, 420.0f, 44.0f}, t.close_room, sel == idx);
        }
        draw_outlined_text(gr, t.pad_legend_host, {284.0f, 620.0f, 712.0f, 28.0f},
                           14.0f, Gdiplus::Color(220, 185, 212, 240));
    } else if (scr == Screen::GuestJoin) {
        draw_panel_box(gr, {300.0f, 112.0f, 680.0f, 496.0f}, t.guest_title);
        const std::wstring inv_line = has_inv ? t.invite_private : t.invite_empty;
        draw_outlined_text(gr, inv_line, {330.0f, 190.0f, 620.0f, 36.0f}, 20.0f,
                           Gdiplus::Color(255, 220, 238, 255));
        draw_outlined_text(gr, std::wstring(t.player_prefix) + to_wide(guest_label),
                           {330.0f, 236.0f, 620.0f, 36.0f}, 20.0f,
                           Gdiplus::Color(255, 255, 255, 255));
        const std::wstring st = !snap.status.empty() ? to_wide(snap.status) : to_wide(toast);
        if (!st.empty()) {
            draw_outlined_text(gr, st, {330.0f, 282.0f, 620.0f, 36.0f}, 18.0f,
                               Gdiplus::Color(255, 160, 232, 255));
        }
        if (!snap.host_fingerprint.empty()) {
            draw_outlined_text(gr, std::wstring(t.your_fingerprint_prefix) + to_wide(snap.host_fingerprint),
                               {330.0f, 322.0f, 620.0f, 34.0f}, 18.0f,
                               Gdiplus::Color(255, 255, 232, 150));
        }
        const bool connecting = snap.mode == lobby::UiMode::Guest &&
                                snap.guest_state != lobby::GuestState::Cerrado;
        if (connecting) {
            draw_bar_button(gr, atlases, {490.0f, 466.0f, 300.0f, 50.0f}, t.cancel, true);
        } else {
            draw_bar_button(gr, atlases, {430.0f, 376.0f, 420.0f, 48.0f}, t.paste_invite, sel == 0);
            draw_bar_button(gr, atlases, {430.0f, 436.0f, 420.0f, 48.0f}, t.connect, sel == 1);
            draw_bar_button(gr, atlases, {430.0f, 496.0f, 420.0f, 48.0f}, t.back, sel == 2);
        }
        draw_outlined_text(gr, t.pad_legend_guest, {320.0f, 568.0f, 640.0f, 28.0f},
                           14.0f, Gdiplus::Color(220, 185, 212, 240));
    } else if (scr == Screen::ArenaBar) {
        Gdiplus::SolidBrush bar(Gdiplus::Color(215, 12, 20, 36));
        Gdiplus::Pen edge(bar_focused ? Gdiplus::Color(255, 255, 212, 84)
                                      : Gdiplus::Color(230, 72, 168, 255),
                          bar_focused ? 2.5f : 2.0f);
        gr.FillRectangle(&bar, 14.0f, 8.0f, 1252.0f, 50.0f);
        gr.DrawRectangle(&edge, 14.0f, 8.0f, 1252.0f, 50.0f);
        draw_outlined_text(gr, std::wstring(t.arena_room_prefix) + to_wide(snap.room_code),
                           {24.0f, 12.0f, 150.0f, 42.0f}, 18.0f,
                           Gdiplus::Color(255, 160, 224, 255), Gdiplus::StringAlignmentNear);
        draw_seat_badges(gr, atlases, t, snap, 180.0f, 15.0f, 128.0f, 36.0f, 8.0f);
        if (snap.pending.active) {
            draw_bar_button(gr, atlases, {760.0f, 16.0f, 155.0f, 34.0f}, t.approve, bar_focused && sel == 0);
            draw_bar_button(gr, atlases, {925.0f, 16.0f, 155.0f, 34.0f}, t.reject, bar_focused && sel == 1);
            draw_bar_button(gr, atlases, {1090.0f, 16.0f, 155.0f, 34.0f}, t.arena_close, bar_focused && sel == 2);
        } else {
            draw_bar_button(gr, atlases, {920.0f, 16.0f, 158.0f, 34.0f}, t.arena_copy, bar_focused && sel == 0);
            draw_bar_button(gr, atlases, {1088.0f, 16.0f, 158.0f, 34.0f}, t.arena_close, bar_focused && sel == 1);
        }
        draw_outlined_text(gr, t.pad_legend_arena, {690.0f, 60.0f, 570.0f, 22.0f},
                           13.0f, Gdiplus::Color(235, 220, 238, 255), Gdiplus::StringAlignmentFar);
    }
}

bool overlay_handle_window_msg(unsigned msg, unsigned long long wp, long long lp,
                               int content_x, int content_y, int content_w, int content_h) {
    if (!overlay_is_visible() || content_w <= 0 || content_h <= 0) return false;
    const auto snap = lobby::ui_snapshot();
    const UiLang lang = active_ui_language();
    Action act = Action::None;
    bool consumed = false;
    {
        std::lock_guard<std::mutex> lk(g_mtx);
        g_ctrl.set_language(lang);
        const bool modal = g_ctrl.is_modal();
        if (msg == WM_MOUSEMOVE || msg == WM_LBUTTONDOWN) {
            const float lx = float(GET_X_LPARAM(lp) - content_x) * 1280.0f / float(content_w);
            const float ly = float(GET_Y_LPARAM(lp) - content_y) * 720.0f / float(content_h);
            if (msg == WM_MOUSEMOVE) {
                if (std::fabs(lx - g_last_mouse_x) > 0.5f || std::fabs(ly - g_last_mouse_y) > 0.5f) {
                    g_last_mouse_x = lx;
                    g_last_mouse_y = ly;
                    g_ctrl.on_hover(lx, ly, snap);
                }
                consumed = modal;
            } else {
                act = g_ctrl.on_click(lx, ly, snap);
                consumed = modal || act != Action::None;
            }
        } else if (msg == WM_KEYDOWN) {
            if (wp == VK_ESCAPE) {
                if (modal || g_ctrl.arena_bar_focused()) {
                    act = g_ctrl.on_back(snap);
                    consumed = true;
                }
            } else if (modal || (g_ctrl.screen() == Screen::ArenaBar && (g_ctrl.arena_bar_focused() || snap.pending.active))) {
                if (wp == VK_UP) act = g_ctrl.on_up(snap);
                else if (wp == VK_DOWN) act = g_ctrl.on_down(snap);
                else if (wp == VK_LEFT) act = g_ctrl.on_left(snap);
                else if (wp == VK_RIGHT) act = g_ctrl.on_right(snap);
                else if (wp == VK_RETURN || wp == VK_SPACE) act = g_ctrl.on_accept(snap);
                else if (wp == VK_BACK && g_ctrl.screen() == Screen::GuestJoin) g_ctrl.append_label_char('\b');
                consumed = true;
            }
        } else if (msg == WM_CHAR && g_ctrl.screen() == Screen::GuestJoin) {
            if (wp >= 32 && wp < 127) g_ctrl.append_label_char(char(wp));
            consumed = true;
        }
        const int rr = g_ctrl.consume_restore_row();
        if (rr >= 0) g_restore_row.store(rr, std::memory_order_release);
        const bool now_capturing = g_ctrl.captures_guest_input(snap);
        if (g_was_capturing && !now_capturing) {
            g_release_guard = true;
            g_release_deadline_ms = GetTickCount64() + 500;
        }
        g_was_capturing = now_capturing;
        publish_atomics(g_ctrl, snap, now_capturing || g_release_guard);
    }
    if (act != Action::None) execute_action(act, snap, lang);
    return consumed;
}

void overlay_shutdown() {
    bakugan_online_stop_all();
    g_modal.store(false, std::memory_order_relaxed);
    g_visible.store(false, std::memory_order_relaxed);
    g_blocks_guest.store(false, std::memory_order_relaxed);
    g_restore_row.store(-1, std::memory_order_relaxed);
    g_was_capturing = false;
    g_release_guard = false;
    g_pad.reset();
}

} // namespace bakugan::online_ui
