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
#include <thread>

extern bool bakugan_online_start_host(bool is_public);
extern void bakugan_online_stop_all();
extern HWND bakugan_overlay_hwnd();
extern "C" void cellAudio_set_host_muted(int muted);
extern "C" void rsx_d3d12_backend_set_render_paused(int paused);

namespace bakugan::online_ui {

// --- Localization ---

UiLang resolve_ui_language(const char *ps3_lang_env, unsigned short win_primary_lang) {
    if (ps3_lang_env && *ps3_lang_env) {
        if (_stricmp(ps3_lang_env, "pt-br") == 0 || std::strcmp(ps3_lang_env, "17") == 0) return UiLang::PtBr;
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
const UiText kTextPtBr = make_labeled_en(L"MULTIPLAYER", L"Jogue na Arena de Batalha online com amigos.");
} // namespace

const UiText &ui_text(UiLang lang) {
    switch (lang) {
        case UiLang::Es: return kTextEs;
        case UiLang::Fr: return kTextFr;
        case UiLang::De: return kTextDe;
        case UiLang::It: return kTextIt;
        case UiLang::Nl: return kTextNl;
        case UiLang::Sv: return kTextSv;
        case UiLang::PtBr: return kTextPtBr;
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
        case Screen::ModeSelect: return 4;      // Visibility toggle, Create, Join, Back
        case Screen::FirewallConfirm: return 2; // Allow & Create Room, Cancel
        case Screen::JoinMenu: return 4;        // Public Rooms, Private Room, Quick Match, Back
        case Screen::PublicRooms: return int(std::min<size_t>(public_rooms_.size(), 5u)) + 2; // Rooms..., Refresh, Back
        case Screen::HostLobby:
            if (snap.pending.active) return 2; // Approve, Reject
            return snap.seats[1].occupied ? 4 : 3; // Copy, Enter Arena, [Kick P2], Close
        case Screen::GuestJoin:
            return snap.mode == lobby::UiMode::Guest && snap.guest_state != lobby::GuestState::Cerrado
                       ? 1 // Cancel
                       : 3; // Paste ID/BKL1, Connect, Back
        case Screen::ArenaBar:
            if (snap.mode != lobby::UiMode::Host) return 0;
            if (snap.pending.active) return 3; // Approve, Reject, Close
            return (snap.firewall_checked && !snap.firewall_ok) ? 3 : 2; // [Allow FW], Copy invite, Close
        default: return 0;
    }
}

HitRect Controller::button_rect(int idx, const lobby::UiSnapshot &snap) const {
    if (screen_ == Screen::ModeSelect || screen_ == Screen::JoinMenu) {
        return {420.0f, 246.0f + idx * 62.0f, 440.0f, 50.0f};
    }
    if (screen_ == Screen::FirewallConfirm) {
        return {380.0f + idx * 270.0f, 412.0f, 250.0f, 52.0f};
    }
    if (screen_ == Screen::PublicRooms) {
        const int nrooms = int(std::min<size_t>(public_rooms_.size(), 5u));
        if (idx < nrooms) {
            return {310.0f, 188.0f + idx * 54.0f, 660.0f, 46.0f};
        }
        const int fidx = idx - nrooms;
        return {390.0f + fidx * 260.0f, 492.0f, 240.0f, 48.0f};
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
        if (snap.pending.active || (snap.firewall_checked && !snap.firewall_ok)) {
            return {760.0f + idx * 165.0f, 16.0f, 155.0f, 34.0f};
        }
        return {920.0f + idx * 168.0f, 16.0f, 158.0f, 34.0f};
    }
    return {};
}

Action Controller::sync(bool on_main_menu, int /*main_menu_row*/, bool on_chara_select,
                        const lobby::UiSnapshot &snap, uint64_t now_ms) {
    auto reset_arena_timer = [&]() {
        arena_timer_active_ = false;
        arena_timer_start_ms_ = 0;
        arena_timer_remaining_sec_ = kArenaTimerDurationSec;
        arena_timer_expired_ = false;
    };

    if (snap.mode == lobby::UiMode::Guest && snap.embedded_stream) {
        reset_arena_timer();
        screen_ = Screen::GuestStreaming;
        return Action::None;
    }
    if (screen_ == Screen::GuestStreaming && (!snap.embedded_stream || snap.mode == lobby::UiMode::Local)) {
        reset_arena_timer();
        screen_ = on_main_menu ? Screen::MainMenuEntry : Screen::Hidden;
        selected_ = 0;
        return Action::None;
    }
    const bool online_active =
        (snap.mode == lobby::UiMode::Host) ||
        (snap.mode == lobby::UiMode::Guest && snap.guest_state != lobby::GuestState::Cerrado);
    if (on_chara_select) {
        if (online_active) {
            if (snap.mode == lobby::UiMode::Host) {
                seen_arena_ = true;
                host_in_battle_ = false;
            }
            screen_ = Screen::ArenaBar;
            Action timer_act = Action::None;
            if (!arena_timer_active_) {
                arena_timer_active_ = true;
                arena_timer_start_ms_ = now_ms;
                arena_timer_remaining_sec_ = kArenaTimerDurationSec;
                arena_timer_expired_ = false;
            } else {
                const uint64_t elapsed_ms =
                    (now_ms >= arena_timer_start_ms_) ? (now_ms - arena_timer_start_ms_) : 0ULL;
                const int elapsed_sec = int(elapsed_ms / 1000ULL);
                arena_timer_remaining_sec_ = std::max(0, kArenaTimerDurationSec - elapsed_sec);
                if (arena_timer_remaining_sec_ == 0 && !arena_timer_expired_) {
                    arena_timer_expired_ = true;
                    if (snap.mode == lobby::UiMode::Host) {
                        timer_act = Action::ArenaTimerExpired;
                    }
                }
            }
            if (snap.mode == lobby::UiMode::Host) {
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
            } else {
                arena_bar_focused_ = false;
                arena_auto_focused_ = false;
                selected_ = 0;
            }
            return timer_act;
        }
        // Offline Battle Arena (Row 1): never initialize or draw online HUD/timer.
        reset_arena_timer();
        if (!is_modal()) {
            screen_ = Screen::Hidden;
            arena_bar_focused_ = false;
            arena_auto_focused_ = false;
        }
        return Action::None;
    }
    reset_arena_timer();
    if (on_main_menu) {
        host_in_battle_ = false;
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
    // Left CCharaSelectTask while hosting (entering Battle) -> mark room in_battle.
    if (seen_arena_ && snap.mode == lobby::UiMode::Host) {
        host_in_battle_ = true;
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
    if (screen_ == Screen::ModeSelect && selected_ == 0) {
        toggle_host_visibility();
        return Action::None;
    }
    if (screen_ == Screen::PublicRooms || screen_ == Screen::FirewallConfirm ||
        (screen_ == Screen::HostLobby && snap.pending.active) ||
        (screen_ == Screen::ArenaBar && (arena_bar_focused_ || snap.pending.active))) {
        const int n = item_count(snap);
        if (n > 0) selected_ = (selected_ + n - 1) % n;
    }
    return Action::None;
}

Action Controller::on_right(const lobby::UiSnapshot &snap) {
    if (screen_ == Screen::ModeSelect && selected_ == 0) {
        toggle_host_visibility();
        return Action::None;
    }
    if (screen_ == Screen::PublicRooms || screen_ == Screen::FirewallConfirm ||
        (screen_ == Screen::HostLobby && snap.pending.active) ||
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
            toggle_host_visibility();
            return Action::None;
        }
        if (selected_ == 1) {
            if (firewall_prompt_needed_) {
                screen_ = Screen::FirewallConfirm;
                selected_ = 0;
                toast_.clear();
                return Action::None;
            }
            // Start host in background and auto-dispatch straight to Battle Arena (MenuDispatch 1).
            arena_dispatch_ = true;
            screen_ = Screen::Hidden;
            selected_ = 0;
            toast_.clear();
            return Action::StartHost;
        }
        if (selected_ == 2) {
            screen_ = Screen::JoinMenu;
            selected_ = 0;
            toast_.clear();
            return Action::None;
        }
        return_to_main_menu(kMultiplayerMenuRow);
        return Action::None;
    }
    if (screen_ == Screen::FirewallConfirm) {
        if (selected_ == 0) {
            firewall_prompt_needed_ = false;
            arena_dispatch_ = true;
            screen_ = Screen::Hidden;
            selected_ = 0;
            toast_.clear();
            return Action::ConfirmFirewallAndStartHost;
        }
        screen_ = Screen::ModeSelect;
        selected_ = 1;
        toast_.clear();
        return Action::None;
    }
    if (screen_ == Screen::JoinMenu) {
        if (selected_ == 0) {
            screen_ = Screen::PublicRooms;
            selected_ = 0;
            toast_ = (lang_ == UiLang::Es) ? "Buscando salas publicas..." : "Loading public rooms...";
            return Action::RefreshPublicRooms;
        }
        if (selected_ == 1) {
            screen_ = Screen::GuestJoin;
            selected_ = 0;
            toast_.clear();
            return Action::None;
        }
        if (selected_ == 2) {
            toast_ = (lang_ == UiLang::Es) ? "Buscando partida rapida..." : "Searching for Quick Match...";
            return Action::QuickMatch;
        }
        screen_ = Screen::ModeSelect;
        selected_ = 2;
        toast_.clear();
        return Action::None;
    }
    if (screen_ == Screen::PublicRooms) {
        const int nrooms = int(std::min<size_t>(public_rooms_.size(), 5u));
        if (selected_ < nrooms) {
            const auto &r = public_rooms_[size_t(selected_)];
            if (!r.is_selecting() || !r.has_slot()) {
                toast_ = (lang_ == UiLang::Es) ? "Sala ocupada (en combate)" : "Room busy (in battle)";
                return Action::None;
            }
            guest_invite_ = r.invite_token;
            screen_ = Screen::GuestJoin;
            selected_ = 0;
            return Action::JoinPublicSelected;
        }
        if (selected_ == nrooms) {
            toast_ = (lang_ == UiLang::Es) ? "Actualizando salas..." : "Refreshing rooms...";
            return Action::RefreshPublicRooms;
        }
        screen_ = Screen::JoinMenu;
        selected_ = 0;
        toast_.clear();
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
        const bool show_fw = snap.firewall_checked && !snap.firewall_ok;
        if (show_fw && selected_ == 0) return Action::AllowFirewall;
        const int copy_idx = show_fw ? 1 : 0;
        if (selected_ == copy_idx) return Action::CopyInvite;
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
    if (screen_ == Screen::FirewallConfirm) {
        screen_ = Screen::ModeSelect;
        selected_ = 1;
        toast_.clear();
        return Action::None;
    }
    if (screen_ == Screen::JoinMenu) {
        screen_ = Screen::ModeSelect;
        selected_ = 2;
        toast_.clear();
        return Action::None;
    }
    if (screen_ == Screen::PublicRooms) {
        screen_ = Screen::JoinMenu;
        selected_ = 0;
        toast_.clear();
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
std::atomic<bool> g_pad_fed_by_bridge{false};
std::atomic<bool> g_guest_streaming_rt{false};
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
        case Action::StartHost: {
            bool is_pub = true;
            {
                std::lock_guard<std::mutex> lk(g_mtx);
                is_pub = g_ctrl.host_is_public();
            }
            if (bakugan_online_start_host(is_pub)) {
                g_arena_dispatch.store(true, std::memory_order_release);
                lobby::ui_set_host_in_arena(true);
            } else {
                std::lock_guard<std::mutex> lk(g_mtx);
                g_ctrl.on_host_start_failed(t.toast_host_failed);
                publish_atomics(g_ctrl, snap, true);
            }
            break;
        }
        case Action::ConfirmFirewallAndStartHost: {
            bool is_pub = true;
            {
                std::lock_guard<std::mutex> lk(g_mtx);
                is_pub = g_ctrl.host_is_public();
            }
            const auto data_dir = std::filesystem::path(player::config_path()).parent_path().wstring();
            const std::wstring sun_exe = lobby::sunshine_exe_path();
            std::thread([is_pub, data_dir, sun_exe, snap, lang]() {
                // Apply unified TCP + UDP + program="<sunshine.exe>" rules BEFORE launching Sunshine.
                bakugan::online_net::apply_unified_firewall_uac(data_dir, sun_exe);
                if (bakugan_online_start_host(is_pub)) {
                    g_arena_dispatch.store(true, std::memory_order_release);
                    lobby::ui_set_host_in_arena(true);
                } else {
                    std::lock_guard<std::mutex> lk(g_mtx);
                    g_ctrl.on_host_start_failed(ui_text(lang).toast_host_failed);
                    publish_atomics(g_ctrl, snap, true);
                }
            }).detach();
            break;
        }
        case Action::AllowFirewall:
            std::thread([]() {
                const auto data_dir = std::filesystem::path(player::config_path()).parent_path().wstring();
                const std::wstring sun_exe = lobby::sunshine_exe_path();
                if (bakugan::online_net::apply_unified_firewall_uac(data_dir, sun_exe)) {
                    lobby::ui_refresh_host_firewall();
                }
            }).detach();
            break;
        case Action::RefreshPublicRooms:
            std::thread([lang]() {
                bakugan::online_net::FirebaseClient fb;
                std::vector<bakugan::online_net::RoomRecord> all;
                std::string err;
                const bool ok = fb.list_rooms(all, &err);
                auto filtered = ok ? bakugan::online_net::filter_public_rooms(
                                         all, bakugan::online_net::unix_now_sec())
                                   : std::vector<bakugan::online_net::RoomRecord>{};
                std::lock_guard<std::mutex> lk(g_mtx);
                g_ctrl.set_public_rooms(std::move(filtered));
                if (!ok) {
                    g_ctrl.set_toast(lang == UiLang::Es
                        ? "Sin conexion a Firebase (usa sala privada BKL1)"
                        : "Firebase unreachable (use Private BKL1 token)");
                } else if (g_ctrl.public_rooms().empty()) {
                    g_ctrl.set_toast(lang == UiLang::Es
                        ? "No hay salas publicas activas"
                        : "No active public rooms found");
                } else {
                    g_ctrl.set_toast("");
                }
            }).detach();
            break;
        case Action::QuickMatch:
            std::thread([lang]() {
                bakugan::online_net::FirebaseClient fb;
                std::vector<bakugan::online_net::RoomRecord> all;
                std::string err;
                if (!fb.list_rooms(all, &err)) {
                    std::lock_guard<std::mutex> lk(g_mtx);
                    g_ctrl.set_toast(lang == UiLang::Es
                        ? "Firebase no disponible (usa BKL1 directo)"
                        : "Firebase unavailable (use direct BKL1)");
                    return;
                }
                auto pick = bakugan::online_net::pick_quick_match_room(
                    all, bakugan::online_net::unix_now_sec());
                if (!pick) {
                    std::lock_guard<std::mutex> lk(g_mtx);
                    g_ctrl.set_toast(lang == UiLang::Es
                        ? "No hay salas publicas disponibles"
                        : "No available public rooms");
                    return;
                }
                std::string label;
                {
                    std::lock_guard<std::mutex> lk(g_mtx);
                    g_ctrl.set_guest_invite(pick->invite_token);
                    g_ctrl.set_toast((lang == UiLang::Es ? "Conectando a " : "Joining ") + pick->room_id + "...");
                    label = g_ctrl.guest_label();
                }
                const auto data_dir = std::filesystem::path(player::config_path()).parent_path().wstring();
                const HWND hwnd = bakugan_overlay_hwnd();
                if (!lobby::ui_start_guest(data_dir, pick->invite_token, label, reinterpret_cast<uintptr_t>(hwnd))) {
                    std::lock_guard<std::mutex> lk(g_mtx);
                    g_ctrl.set_toast(ui_text(lang).toast_guest_failed);
                } else {
                    lobby::ui_set_guest_streaming_callback(set_guest_streaming_runtime);
                }
            }).detach();
            break;
        case Action::JoinPublicSelected:
        case Action::StartGuest: {
            std::string inv, label;
            {
                std::lock_guard<std::mutex> lk(g_mtx);
                inv = g_ctrl.guest_invite();
                label = g_ctrl.guest_label();
            }
            const auto data_dir = std::filesystem::path(player::config_path()).parent_path().wstring();
            const HWND hwnd = bakugan_overlay_hwnd();
            // If the player pasted a short roomId (e.g. BAK-XXXX), resolve via Firebase;
            // direct BKL1-... tokens work 100% offline with zero Firebase dependency.
            if (inv.rfind("BKL1-", 0) != 0) {
                std::thread([inv, label, data_dir, hwnd, lang]() {
                    bakugan::online_net::FirebaseClient fb;
                    bakugan::online_net::RoomRecord rec{};
                    std::string err;
                    if (!fb.get_room(inv, rec, &err) || rec.invite_token.empty()) {
                        std::lock_guard<std::mutex> lk(g_mtx);
                        g_ctrl.set_toast(lang == UiLang::Es
                            ? "Sala no encontrada (o pega token BKL1-...)"
                            : "Room not found (or paste BKL1-... token)");
                        return;
                    }
                    if (!lobby::ui_start_guest(data_dir, rec.invite_token, label, reinterpret_cast<uintptr_t>(hwnd))) {
                        std::lock_guard<std::mutex> lk(g_mtx);
                        g_ctrl.set_toast(ui_text(lang).toast_guest_failed);
                    } else {
                        lobby::ui_set_guest_streaming_callback(set_guest_streaming_runtime);
                    }
                }).detach();
                break;
            }
            if (!lobby::ui_start_guest(data_dir, inv, label, reinterpret_cast<uintptr_t>(hwnd))) {
                std::lock_guard<std::mutex> lk(g_mtx);
                g_ctrl.set_toast(t.toast_guest_failed);
            } else {
                lobby::ui_set_guest_streaming_callback(set_guest_streaming_runtime);
            }
            break;
        }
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
        case Action::ArenaTimerExpired: {
            // Safe host hook at 0s: surface a clear visual notice without stalling the menu.
            std::fprintf(stderr, "[ONLINE] Selection timer reached 0s (room=%s)\n",
                         snap.room_code.c_str());
            std::lock_guard<std::mutex> lk(g_mtx);
            g_ctrl.set_toast(lang == UiLang::Es
                ? "Tiempo agotado (0s): confirma tus personajes"
                : "Time up (0s): confirm your characters");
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

void draw_circular_timer(Gdiplus::Graphics &gr, const bakugan::ui::GdiAtlasSet &atlases,
                         const HitRect &hr, int remaining_sec, bool warning) {
    const Gdiplus::RectF box(hr.x, hr.y, hr.w, hr.h);
    const float inset = hr.w * 0.09f;
    const Gdiplus::RectF inner(hr.x + inset, hr.y + inset, hr.w - inset * 2.0f, hr.h - inset * 2.0f);

    // Dark translucent circular backing so the countdown stays crisp over any arena background.
    Gdiplus::SolidBrush disk(warning ? Gdiplus::Color(225, 42, 10, 14)
                                     : Gdiplus::Color(215, 8, 16, 30));
    gr.FillEllipse(&disk, inner);

    // Real game metallic rings from main_256.gtf (fallback ring only when disc atlases are absent).
    if (atlases.timer_ring_silver) {
        gr.DrawImage(atlases.timer_ring_silver.get(), box);
    }
    if (!warning && atlases.timer_ring_blue) {
        const float bi = hr.w * 0.04f;
        gr.DrawImage(atlases.timer_ring_blue.get(),
                     Gdiplus::RectF(hr.x + bi, hr.y + bi, hr.w - bi * 2.0f, hr.h - bi * 2.0f));
    }
    if (!atlases.timer_ring_silver && !atlases.timer_ring_blue) {
        Gdiplus::Pen outer_rim(warning ? Gdiplus::Color(255, 245, 110, 64)
                                       : Gdiplus::Color(245, 180, 212, 240), 4.0f);
        gr.DrawEllipse(&outer_rim, inner);
    }

    // Monotonic progress arc around the bezel (amber/crimson below 15s, cyan/blue otherwise).
    const float frac = std::clamp(float(remaining_sec) / float(Controller::kArenaTimerDurationSec), 0.0f, 1.0f);
    const Gdiplus::Color arc_col = warning
        ? (remaining_sec <= 5 ? Gdiplus::Color(255, 245, 58, 66) : Gdiplus::Color(255, 255, 168, 48))
        : Gdiplus::Color(255, 86, 206, 255);
    const float ai = hr.w * 0.11f;
    const Gdiplus::RectF arc_box(hr.x + ai, hr.y + ai, hr.w - ai * 2.0f, hr.h - ai * 2.0f);
    if (frac > 0.0f) {
        Gdiplus::Pen arc_pen(arc_col, 4.5f);
        arc_pen.SetStartCap(Gdiplus::LineCapRound);
        arc_pen.SetEndCap(Gdiplus::LineCapRound);
        gr.DrawArc(&arc_pen, arc_box, -90.0f, 360.0f * frac);
    } else if (warning) {
        Gdiplus::Pen exp_pen(Gdiplus::Color(255, 245, 58, 66), 4.0f);
        gr.DrawEllipse(&exp_pen, arc_box);
    }

    // Centered bold countdown number with crisp dark contour.
    const std::wstring num = std::to_wstring(std::max(0, remaining_sec));
    const Gdiplus::Color txt_col = warning
        ? (remaining_sec <= 5 ? Gdiplus::Color(255, 255, 112, 112) : Gdiplus::Color(255, 255, 208, 104))
        : Gdiplus::Color(255, 255, 255, 255);
    draw_outlined_text(gr, num, {hr.x, hr.y + 1.0f, hr.w, hr.h}, 34.0f, txt_col);
}

void draw_room_code_plate(Gdiplus::Graphics &gr, const bakugan::ui::GdiAtlasSet &atlases,
                          const HitRect &hr, const std::string &room_code) {
    const Gdiplus::RectF r(hr.x, hr.y, hr.w, hr.h);
    // Dark translucent fill behind the cutout frame so "CODE: BAK-XXXX" always pops cleanly.
    Gdiplus::SolidBrush back(Gdiplus::Color(218, 10, 18, 34));
    gr.FillRectangle(&back, r.X + 6.0f, r.Y + 5.0f, r.Width - 12.0f, r.Height - 10.0f);
    Gdiplus::Bitmap *plate = atlases.menu_bar_blue ? atlases.menu_bar_blue.get()
                                                   : atlases.menu_bar_gray.get();
    if (plate) {
        gr.DrawImage(plate, r);
    } else {
        Gdiplus::Pen rim(Gdiplus::Color(255, 116, 198, 255), 2.5f);
        gr.DrawRectangle(&rim, r);
    }
    const std::wstring label = to_wide(Controller::format_room_code_plate(room_code));
    draw_outlined_text(gr, label, {r.X + 10.0f, r.Y, r.Width - 20.0f, r.Height},
                       18.0f, Gdiplus::Color(255, 245, 250, 255));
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
    ps3_host_pad_report rep{};
    rep.lx = rep.ly = rep.rx = rep.ry = 128;
    const bool have_pad = bakugan_input_j1_pad_snapshot(&rep);
    const auto data_dir = std::filesystem::path(player::config_path()).parent_path().wstring();
    const std::wstring sun_exe = lobby::sunshine_exe_path();
    const bool cached = bakugan::online_net::firewall_cache_matches(data_dir, sun_exe);
    {
        std::lock_guard<std::mutex> lk(g_mtx);
        g_ctrl.open_mode_select();
        g_ctrl.set_firewall_prompt_needed(!cached);
        // Prime with Cross + currently held pad state so opening never double-confirms,
        // while D-Pad / Stick / Circle work immediately with zero deadzone.
        g_pad.prime(uint16_t((have_pad ? rep.buttons : 0u) | PadRepeater::kBtnCross),
                    have_pad ? rep.lx : 128u, have_pad ? rep.ly : 128u);
        g_was_capturing = true;
        g_release_guard = false;
        g_release_deadline_ms = 0;
        publish_atomics(g_ctrl, snap, true);
    }
    if (!cached && !sun_exe.empty()) {
        std::thread([data_dir, sun_exe]() {
            const auto plan = bakugan::online_net::plan_unified_firewall_setup(data_dir, sun_exe);
            std::lock_guard<std::mutex> lk(g_mtx);
            g_ctrl.set_firewall_prompt_needed(!plan.already_configured);
        }).detach();
    }
}

void overlay_feed_j1_pad(uint16_t buttons, uint8_t lx, uint8_t ly, uint64_t now_ms) {
    g_pad_fed_by_bridge.store(true, std::memory_order_relaxed);
    if (!overlay_is_visible()) return;
    const auto snap = lobby::ui_snapshot();
    const UiLang lang = active_ui_language();
    const int mm_row = g_main_menu_row.load(std::memory_order_relaxed);
    Action pad_act = Action::None;
    {
        std::lock_guard<std::mutex> lk(g_mtx);
        g_ctrl.set_language(lang);
        const PadNavEvents ev = g_pad.step(buttons, lx, ly, now_ms);
        if (!g_release_guard) {
            pad_act = g_ctrl.step_pad(ev, mm_row, snap);
        }
        const int rr = g_ctrl.consume_restore_row();
        if (rr >= 0) g_restore_row.store(rr, std::memory_order_release);
        const bool now_capturing = g_ctrl.captures_guest_input(snap);
        if (g_was_capturing && !now_capturing) {
            g_release_guard = true;
            g_release_deadline_ms = now_ms + 400;
        }
        g_was_capturing = now_capturing;
        if (g_release_guard) {
            if (PadRepeater::is_neutral(buttons, lx, ly) || now_ms >= g_release_deadline_ms) {
                g_release_guard = false;
            }
        }
        publish_atomics(g_ctrl, snap, now_capturing || g_release_guard);
    }
    if (pad_act != Action::None) execute_action(pad_act, snap, lang);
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
    bool host_public = true;
    bool in_battle = false;
    std::string toast, guest_label;
    bool has_inv = false;
    int timer_sec = Controller::kArenaTimerDurationSec;
    bool timer_warn = false;
    bool timer_active = false;
    std::vector<bakugan::online_net::RoomRecord> pub_rooms;
    {
        std::lock_guard<std::mutex> lk(g_mtx);
        g_ctrl.set_language(lang);
        sync_act = g_ctrl.sync(on_mm, mm_row, on_cs, snap, now_ms);

        if (!g_pad_fed_by_bridge.load(std::memory_order_relaxed)) {
            if (have_pad) {
                const PadNavEvents ev = g_pad.step(rep.buttons, rep.lx, rep.ly, now_ms);
                if (!g_release_guard) {
                    pad_act = g_ctrl.step_pad(ev, mm_row, snap);
                }
            } else {
                g_pad.reset();
            }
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
        host_public = g_ctrl.host_is_public();
        in_battle = g_ctrl.host_in_battle();
        timer_active = g_ctrl.arena_timer_active();
        timer_sec = g_ctrl.arena_timer_remaining_sec();
        timer_warn = g_ctrl.arena_timer_warning();
        toast = g_ctrl.toast();
        guest_label = g_ctrl.guest_label();
        has_inv = g_ctrl.has_invite();
        if (scr == Screen::PublicRooms) pub_rooms = g_ctrl.public_rooms();
        publish_atomics(g_ctrl, snap, now_capturing || g_release_guard);
    }
    if (snap.mode == lobby::UiMode::Host) {
        lobby::ui_set_host_match_status(in_battle);
    }
    if (sync_act != Action::None) execute_action(sync_act, snap, lang);
    if (pad_act != Action::None) execute_action(pad_act, snap, lang);
    set_guest_streaming_runtime(scr == Screen::GuestStreaming);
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
        draw_panel_box(gr, {350.0f, 154.0f, 580.0f, 404.0f}, t.mode_title);
        if (!toast.empty()) {
            draw_outlined_text(gr, to_wide(toast), {370.0f, 212.0f, 540.0f, 26.0f},
                               16.0f, Gdiplus::Color(255, 255, 160, 140));
        }
        const std::wstring vis_label = (lang == UiLang::Es)
            ? (host_public ? L"VISIBILIDAD: PUBLICA" : L"VISIBILIDAD: PRIVADA")
            : (host_public ? L"VISIBILITY: PUBLIC" : L"VISIBILITY: PRIVATE");
        const std::wstring labels[4] = {vis_label, t.create_room, t.join_room, t.back};
        for (int i = 0; i < 4; ++i) {
            draw_bar_button(gr, atlases, {420.0f, 246.0f + i * 62.0f, 440.0f, 50.0f},
                            labels[i], sel == i);
        }
        draw_outlined_text(gr, t.pad_legend_modal, {370.0f, 514.0f, 540.0f, 30.0f},
                           14.0f, Gdiplus::Color(220, 185, 212, 240));
    } else if (scr == Screen::FirewallConfirm) {
        draw_panel_box(gr, {310.0f, 184.0f, 660.0f, 344.0f},
                       lang == UiLang::Es ? L"PERMISOS DE RED (UNA SOLA VEZ)" : L"NETWORK PERMISSIONS (ONE-TIME)");
        const wchar_t *body = lang == UiLang::Es
            ? L"Se anadiran en un unico paso las reglas de Firewall para juego online\n"
              L"(TCP 49040, 49055, 49060, 49081 y UDP 49069-49071).\n"
              L"No se volvera a pedir permiso en futuras sesiones."
            : L"Unified Firewall rules for online play will be added once\n"
              L"(TCP 49040, 49055, 49060, 49081 and UDP 49069-49071).\n"
              L"You will not be prompted again in future sessions.";
        draw_outlined_text(gr, body, {336.0f, 256.0f, 608.0f, 134.0f},
                           18.0f, Gdiplus::Color(255, 224, 240, 255));
        draw_bar_button(gr, atlases, {380.0f, 412.0f, 250.0f, 52.0f},
                        lang == UiLang::Es ? L"ACEPTAR" : L"ALLOW", sel == 0);
        draw_bar_button(gr, atlases, {650.0f, 412.0f, 250.0f, 52.0f},
                        lang == UiLang::Es ? L"CANCELAR" : L"CANCEL", sel == 1);
        draw_outlined_text(gr, t.pad_legend_modal, {340.0f, 482.0f, 600.0f, 28.0f},
                           14.0f, Gdiplus::Color(220, 185, 212, 240));
    } else if (scr == Screen::JoinMenu) {
        draw_panel_box(gr, {350.0f, 154.0f, 580.0f, 404.0f}, t.join_room);
        if (!toast.empty()) {
            draw_outlined_text(gr, to_wide(toast), {370.0f, 212.0f, 540.0f, 26.0f},
                               16.0f, Gdiplus::Color(255, 160, 232, 255));
        }
        const wchar_t *labels[4] = {
            lang == UiLang::Es ? L"SALAS PUBLICAS" : L"PUBLIC ROOMS",
            lang == UiLang::Es ? L"SALA PRIVADA (ID / BKL1)" : L"PRIVATE ROOM (ID / BKL1)",
            lang == UiLang::Es ? L"PARTIDA RAPIDA" : L"QUICK MATCH",
            t.back,
        };
        for (int i = 0; i < 4; ++i) {
            draw_bar_button(gr, atlases, {420.0f, 246.0f + i * 62.0f, 440.0f, 50.0f},
                            labels[i], sel == i);
        }
        draw_outlined_text(gr, t.pad_legend_modal, {370.0f, 514.0f, 540.0f, 30.0f},
                           14.0f, Gdiplus::Color(220, 185, 212, 240));
    } else if (scr == Screen::PublicRooms) {
        draw_panel_box(gr, {270.0f, 100.0f, 740.0f, 470.0f},
                       lang == UiLang::Es ? L"SALAS PUBLICAS" : L"PUBLIC ROOMS");
        if (!toast.empty()) {
            draw_outlined_text(gr, to_wide(toast), {290.0f, 158.0f, 700.0f, 26.0f},
                               16.0f, Gdiplus::Color(255, 255, 224, 140));
        }
        const int nrooms = int(std::min<size_t>(pub_rooms.size(), 5u));
        for (int i = 0; i < nrooms; ++i) {
            const auto &r = pub_rooms[size_t(i)];
            const std::wstring st_txt = r.is_selecting()
                ? (lang == UiLang::Es ? L"DISPONIBLE" : L"AVAILABLE")
                : (lang == UiLang::Es ? L"EN COMBATE" : L"IN BATTLE");
            const std::wstring row_txt = to_wide(r.room_id) + L"   |   " +
                std::to_wstring(r.players) + L"/" + std::to_wstring(r.max_players) +
                L"   |   " + st_txt;
            draw_bar_button(gr, atlases, {310.0f, 188.0f + i * 54.0f, 660.0f, 46.0f},
                            row_txt, sel == i);
        }
        draw_bar_button(gr, atlases, {390.0f, 492.0f, 240.0f, 48.0f},
                        lang == UiLang::Es ? L"ACTUALIZAR" : L"REFRESH", sel == nrooms);
        draw_bar_button(gr, atlases, {650.0f, 492.0f, 240.0f, 48.0f},
                        t.back, sel == nrooms + 1);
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
        // 1. Top-left circular 90s countdown timer (main_256.gtf metallic rings).
        if (timer_active) {
            draw_circular_timer(gr, atlases, Controller::kArenaTimerRect, timer_sec, timer_warn);
        }
        // 2. Mid-left beveled metallic room code plate ("CODE: BAK-XXXX").
        draw_room_code_plate(gr, atlases, Controller::kArenaCodePlateRect, snap.room_code);

        // 3. Discreet top-right Host action strip (copy / approve / FW / close) — clear of cards & title.
        if (snap.mode == lobby::UiMode::Host) {
            if (snap.pending.active) {
                draw_bar_button(gr, atlases, {760.0f, 16.0f, 155.0f, 34.0f}, t.approve, bar_focused && sel == 0);
                draw_bar_button(gr, atlases, {925.0f, 16.0f, 155.0f, 34.0f}, t.reject, bar_focused && sel == 1);
                draw_bar_button(gr, atlases, {1090.0f, 16.0f, 155.0f, 34.0f}, t.arena_close, bar_focused && sel == 2);
            } else if (snap.firewall_checked && !snap.firewall_ok) {
                draw_bar_button(gr, atlases, {760.0f, 16.0f, 155.0f, 34.0f},
                                lang == UiLang::Es ? L"PERMITIR FW" : L"ALLOW FW", bar_focused && sel == 0);
                draw_bar_button(gr, atlases, {925.0f, 16.0f, 155.0f, 34.0f}, t.arena_copy, bar_focused && sel == 1);
                draw_bar_button(gr, atlases, {1090.0f, 16.0f, 155.0f, 34.0f}, t.arena_close, bar_focused && sel == 2);
            } else {
                draw_bar_button(gr, atlases, {920.0f, 16.0f, 158.0f, 34.0f}, t.arena_copy, bar_focused && sel == 0);
                draw_bar_button(gr, atlases, {1088.0f, 16.0f, 158.0f, 34.0f}, t.arena_close, bar_focused && sel == 1);
            }
            if (!snap.net_status.empty()) {
                draw_outlined_text(gr, to_wide(snap.net_status), {760.0f, 52.0f, 486.0f, 20.0f},
                                   12.0f,
                                   snap.cgnat_suspected ? Gdiplus::Color(255, 255, 208, 120)
                                                        : Gdiplus::Color(225, 190, 220, 245),
                                   Gdiplus::StringAlignmentFar);
            }
            draw_outlined_text(gr, t.pad_legend_arena, {760.0f, 70.0f, 486.0f, 20.0f},
                               12.0f, Gdiplus::Color(220, 210, 232, 255), Gdiplus::StringAlignmentFar);
            if (!toast.empty()) {
                draw_outlined_text(gr, to_wide(toast), {760.0f, 90.0f, 486.0f, 22.0f},
                                   13.0f, Gdiplus::Color(255, 255, 220, 120), Gdiplus::StringAlignmentFar);
            }
        }
    }
}

EmbeddedRect compute_embedded_rect_16_9(int client_w, int client_h) {
    if (client_w <= 0 || client_h <= 0) return {};
    int w = client_w;
    int h = (w * 9) / 16;
    if (h > client_h) {
        h = client_h;
        w = (h * 16) / 9;
    }
    return {(client_w - w) / 2, (client_h - h) / 2, w, h};
}

void sync_embedded_guest_child(void *parent_hwnd_void) {
    HWND parent = reinterpret_cast<HWND>(parent_hwnd_void);
    if (!parent || !IsWindow(parent)) return;
    RECT rc{};
    if (!GetClientRect(parent, &rc)) return;
    const EmbeddedRect r = compute_embedded_rect_16_9(rc.right - rc.left, rc.bottom - rc.top);
    if (r.w <= 0 || r.h <= 0) return;
    for (HWND child = GetWindow(parent, GW_CHILD); child; child = GetWindow(child, GW_HWNDNEXT)) {
        if (!IsWindow(child)) continue;
        LONG_PTR style = GetWindowLongPtrW(child, GWL_STYLE);
        if ((style & (WS_CAPTION | WS_THICKFRAME | WS_POPUP | WS_BORDER | WS_DLGFRAME)) != 0 ||
            (style & WS_CHILD) == 0) {
            style &= ~(WS_CAPTION | WS_THICKFRAME | WS_MINIMIZEBOX | WS_MAXIMIZEBOX |
                       WS_SYSMENU | WS_POPUP | WS_BORDER | WS_DLGFRAME);
            style |= WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS;
            SetWindowLongPtrW(child, GWL_STYLE, style);
        }
        SetWindowPos(child, nullptr, r.x, r.y, r.w, r.h,
                     SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
    }
}

void set_guest_streaming_runtime(bool active) {
    const bool prev = g_guest_streaming_rt.exchange(active, std::memory_order_acq_rel);
    if (prev != active) {
        cellAudio_set_host_muted(active ? 1 : 0);
        rsx_d3d12_backend_set_render_paused(active ? 1 : 0);
    }
    if (active) {
        sync_embedded_guest_child(bakugan_overlay_hwnd());
    }
}

bool overlay_handle_window_msg(unsigned msg, unsigned long long wp, long long lp,
                               int content_x, int content_y, int content_w, int content_h) {
    if (g_guest_streaming_rt.load(std::memory_order_acquire) &&
        (msg == WM_SIZE || msg == WM_MOVE || msg == WM_WINDOWPOSCHANGED ||
         msg == WM_EXITSIZEMOVE || msg == WM_DPICHANGED)) {
        sync_embedded_guest_child(bakugan_overlay_hwnd());
        return false;
    }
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
    set_guest_streaming_runtime(false);
    lobby::ui_set_guest_streaming_callback(nullptr);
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
