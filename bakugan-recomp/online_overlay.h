#pragma once
#include "online_lan.h"
#include "online_firebase.h"
#include <cstdint>
#include <string>
#include <vector>

namespace Gdiplus {
class Graphics;
}

namespace bakugan::ui {
struct GdiAtlasSet;
}

namespace bakugan::online_ui {

enum class OverlayLayer { None, OnlinePassive, OnlineModal, ExitDialog, SaveData };

constexpr OverlayLayer pick_active_layer(bool savedata_active, bool exit_active,
                                         bool online_modal, bool online_passive) {
    if (savedata_active) return OverlayLayer::SaveData;
    if (exit_active) return OverlayLayer::ExitDialog;
    if (online_modal) return OverlayLayer::OnlineModal;
    if (online_passive) return OverlayLayer::OnlinePassive;
    return OverlayLayer::None;
}

constexpr bool layer_blocks_guest_input(OverlayLayer layer) {
    return layer == OverlayLayer::SaveData || layer == OverlayLayer::ExitDialog ||
           layer == OverlayLayer::OnlineModal;
}

enum class UiLang { En, Es, Fr, De, It, Nl, Sv, PtBr };

UiLang resolve_ui_language(const char *ps3_lang_env, unsigned short win_primary_lang);

struct UiText {
    const wchar_t *main_menu_label;
    const wchar_t *main_menu_desc;
    const wchar_t *mode_title;
    const wchar_t *create_room;
    const wchar_t *join_room;
    const wchar_t *back;
    const wchar_t *host_title;
    const wchar_t *room_code_prefix;
    const wchar_t *status_prefix;
    const wchar_t *starting;
    const wchar_t *privacy_note;
    const wchar_t *request_from;
    const wchar_t *fingerprint_prefix;
    const wchar_t *approve;
    const wchar_t *reject;
    const wchar_t *copy_invite;
    const wchar_t *enter_arena;
    const wchar_t *kick_j2;
    const wchar_t *close_room;
    const wchar_t *guest_title;
    const wchar_t *invite_private;
    const wchar_t *invite_empty;
    const wchar_t *player_prefix;
    const wchar_t *your_fingerprint_prefix;
    const wchar_t *cancel;
    const wchar_t *paste_invite;
    const wchar_t *connect;
    const wchar_t *arena_room_prefix;
    const wchar_t *arena_copy;
    const wchar_t *arena_close;
    const wchar_t *seat_prefix;
    const wchar_t *seat_free;
    const wchar_t *default_guest_label;
    const wchar_t *pad_legend_modal;
    const wchar_t *pad_legend_host;
    const wchar_t *pad_legend_guest;
    const wchar_t *pad_legend_arena;
    const char *toast_clipboard_empty;
    const char *toast_invite_pasted;
    const char *toast_invite_required;
    const char *toast_host_failed;
    const char *toast_invite_copied;
    const char *toast_invite_unavailable;
    const char *toast_guest_failed;
};

const UiText &ui_text(UiLang lang);

enum class Screen {
    Hidden,
    MainMenuEntry,
    ModeSelect,
    FirewallConfirm,
    JoinMenu,
    PublicRooms,
    HostLobby,
    GuestJoin,
    GuestStreaming,
    ArenaBar,
};

enum class Action {
    None,
    StartHost,
    ConfirmFirewallAndStartHost,
    StopAll,
    CopyInvite,
    EnterArena,
    ApproveRequest,
    RejectRequest,
    KickJ2,
    PasteInvite,
    StartGuest,
    RefreshPublicRooms,
    QuickMatch,
    JoinPublicSelected,
    AllowFirewall,
    ArenaTimerExpired,
};

struct HitRect {
    float x = 0, y = 0, w = 0, h = 0; // Logical 1280x720 coordinates
    bool contains(float lx, float ly) const {
        return lx >= x && lx <= x + w && ly >= y && ly <= y + h;
    }
};

struct EmbeddedRect {
    int x = 0, y = 0, w = 0, h = 0;
    bool operator==(const EmbeddedRect &) const = default;
};

// Pure 16:9 centered viewport calculation in parent client coordinates.
EmbeddedRect compute_embedded_rect_16_9(int client_w, int client_h);

struct PadNavEvents {
    bool up = false;
    bool down = false;
    bool left = false;
    bool right = false;
    bool confirm = false;
    bool back = false;
    bool shortcut = false;   // SQUARE: copy/paste invite
    bool toggle_bar = false; // SELECT: toggle ArenaBar focus
};

// Edge-triggered semantic PS3 pad reader with soft directional auto-repeat.
class PadRepeater {
public:
    static constexpr uint16_t kBtnSelect = 1u << 0;
    static constexpr uint16_t kBtnUp     = 1u << 4;
    static constexpr uint16_t kBtnRight  = 1u << 5;
    static constexpr uint16_t kBtnDown   = 1u << 6;
    static constexpr uint16_t kBtnLeft   = 1u << 7;
    static constexpr uint16_t kBtnCircle = 1u << 13;
    static constexpr uint16_t kBtnCross  = 1u << 14;
    static constexpr uint16_t kBtnSquare = 1u << 15;
    static constexpr uint16_t kNavMask   = kBtnSelect | kBtnUp | kBtnRight | kBtnDown |
                                           kBtnLeft | kBtnCircle | kBtnCross | kBtnSquare;

    static constexpr uint64_t kRepeatDelayMs = 360;
    static constexpr uint64_t kRepeatRateMs  = 140;

    static bool is_neutral(uint16_t buttons, uint8_t lx, uint8_t ly) {
        return (buttons & kNavMask) == 0 && lx >= 80 && lx <= 176 && ly >= 80 && ly <= 176;
    }

    void reset() {
        prev_ = 0;
        held_dir_ = 0;
        next_repeat_ms_ = 0;
    }

    // Prime prev_ with currently held buttons/axes so opening a modal never re-triggers
    // the button that opened it, while allowing immediate navigation on the next press.
    void prime(uint16_t buttons, uint8_t lx = 128, uint8_t ly = 128) {
        uint16_t cur = buttons & kNavMask;
        if (ly < 64) cur |= kBtnUp;
        else if (ly > 192) cur |= kBtnDown;
        if (lx < 64) cur |= kBtnLeft;
        else if (lx > 192) cur |= kBtnRight;
        prev_ = cur;
        held_dir_ = 0;
        next_repeat_ms_ = 0;
    }

    PadNavEvents step(uint16_t buttons, uint8_t lx, uint8_t ly, uint64_t now_ms);

private:
    uint16_t prev_ = 0;
    uint16_t held_dir_ = 0;
    uint64_t next_repeat_ms_ = 0;
};

// Pure state machine for the native in-game Multiplayer UI (zero Win32/D3D12/socket deps).
class Controller {
public:
    // Native Row 3 (MY ROOM -> MULTIPLAYER) and native bottom description band.
    static constexpr int kMultiplayerMenuRow = 3;
    static constexpr HitRect kDescBarRect{250.0f, 622.0f, 780.0f, 28.0f};
    // Online-only CCharaSelectTask HUD layout (left margin, clear of 1P/CPU2 cards, portraits, OK).
    static constexpr int kArenaTimerDurationSec = 90;
    static constexpr int kArenaTimerWarningSec = 15;
    static constexpr HitRect kArenaTimerRect{26.0f, 18.0f, 92.0f, 92.0f};
    static constexpr HitRect kArenaCodePlateRect{18.0f, 250.0f, 206.0f, 44.0f};

    static std::string format_room_code_plate(const std::string &room_code) {
        return "CODE: " + (room_code.empty() ? std::string("BAK-----") : room_code);
    }

    UiLang language() const { return lang_; }
    void set_language(UiLang lang);

    Screen screen() const { return screen_; }
    int selected() const { return selected_; }
    bool host_is_public() const { return host_public_; }
    void toggle_host_visibility() { host_public_ = !host_public_; }
    bool firewall_prompt_needed() const { return firewall_prompt_needed_; }
    void set_firewall_prompt_needed(bool needed) { firewall_prompt_needed_ = needed; }
    bool host_in_battle() const { return host_in_battle_; }
    bool arena_bar_focused() const { return arena_bar_focused_; }
    bool arena_timer_active() const { return arena_timer_active_; }
    int arena_timer_remaining_sec() const { return arena_timer_remaining_sec_; }
    bool arena_timer_warning() const {
        return arena_timer_active_ && arena_timer_remaining_sec_ < kArenaTimerWarningSec;
    }
    bool arena_timer_expired() const { return arena_timer_expired_; }
    bool is_modal() const {
        return screen_ == Screen::ModeSelect || screen_ == Screen::FirewallConfirm ||
               screen_ == Screen::JoinMenu || screen_ == Screen::PublicRooms ||
               screen_ == Screen::HostLobby || screen_ == Screen::GuestJoin ||
               screen_ == Screen::GuestStreaming;
    }
    bool is_visible() const { return screen_ != Screen::Hidden; }
    bool should_mute_local_audio() const { return screen_ == Screen::GuestStreaming; }
    bool should_pause_local_render() const { return screen_ == Screen::GuestStreaming; }
    bool captures_guest_input(const lobby::UiSnapshot &snap) const {
        return is_modal() ||
               (screen_ == Screen::ArenaBar && (arena_bar_focused_ || snap.pending.active));
    }
    bool pending_arena_dispatch() const { return arena_dispatch_; }
    bool consume_arena_dispatch() {
        const bool v = arena_dispatch_;
        arena_dispatch_ = false;
        return v;
    }
    int consume_restore_row() {
        const int v = restore_row_;
        restore_row_ = -1;
        return v;
    }
    const std::string &guest_invite() const { return guest_invite_; }
    const std::string &guest_label() const { return guest_label_; }
    const std::string &toast() const { return toast_; }
    bool has_invite() const { return !guest_invite_.empty(); }

    void set_guest_invite(std::string inv) {
        const UiText &t = ui_text(lang_);
        guest_invite_ = std::move(inv);
        toast_ = guest_invite_.empty() ? t.toast_clipboard_empty : t.toast_invite_pasted;
    }
    void set_guest_label(std::string label) {
        if (!label.empty() && label.size() <= 24) guest_label_ = std::move(label);
    }
    void append_label_char(char c) {
        if (c == '\b') {
            if (!guest_label_.empty()) guest_label_.pop_back();
            return;
        }
        if (c >= 32 && c < 127 && guest_label_.size() < 24) guest_label_.push_back(c);
    }
    void set_toast(std::string msg) { toast_ = std::move(msg); }
    void set_public_rooms(std::vector<bakugan::online_net::RoomRecord> rooms) {
        public_rooms_ = std::move(rooms);
        if (selected_ >= int(public_rooms_.size()) + 2) selected_ = 0;
    }
    const std::vector<bakugan::online_net::RoomRecord> &public_rooms() const { return public_rooms_; }
    const bakugan::online_net::RoomRecord *selected_public_room() const {
        if (screen_ != Screen::PublicRooms || selected_ < 0 || selected_ >= int(public_rooms_.size()))
            return nullptr;
        return &public_rooms_[size_t(selected_)];
    }

    // Synchronize screen with guest task state (CMainMenuTask / CCharaSelectTask) and lobby snapshot.
    // Returns Action::StopAll if returning to Main Menu from Arena must auto-close the room,
    // or Action::ArenaTimerExpired once when the 90s online selection countdown reaches 0 on Host.
    Action sync(bool on_main_menu, int main_menu_row, bool on_chara_select,
                const lobby::UiSnapshot &snap, uint64_t now_ms = 0);

    // Navigation inputs (pad / keyboard).
    Action on_up(const lobby::UiSnapshot &snap);
    Action on_down(const lobby::UiSnapshot &snap);
    Action on_left(const lobby::UiSnapshot &snap);
    Action on_right(const lobby::UiSnapshot &snap);
    Action on_accept(const lobby::UiSnapshot &snap);
    Action on_back(const lobby::UiSnapshot &snap);
    Action on_shortcut(const lobby::UiSnapshot &snap);
    void on_toggle_arena_bar(const lobby::UiSnapshot &snap);

    // Open Multiplayer modal when the native Main Menu confirms Row 3 (MY ROOM -> MULTIPLAYER).
    void open_mode_select();
    void on_host_start_failed(std::string msg);
    Action step_pad(const PadNavEvents &ev, int main_menu_row, const lobby::UiSnapshot &snap);

    // Pointer in logical 1280x720 coordinates.
    void on_hover(float lx, float ly, const lobby::UiSnapshot &snap);
    Action on_click(float lx, float ly, const lobby::UiSnapshot &snap);

private:
    UiLang lang_ = UiLang::En;
    Screen screen_ = Screen::Hidden;
    int selected_ = 0;
    bool arena_bar_focused_ = false;
    bool arena_auto_focused_ = false;
    bool seen_arena_ = false;
    bool host_in_battle_ = false;
    bool host_public_ = true;
    bool firewall_prompt_needed_ = false;
    bool arena_dispatch_ = false;
    bool arena_timer_active_ = false;
    uint64_t arena_timer_start_ms_ = 0;
    int arena_timer_remaining_sec_ = kArenaTimerDurationSec;
    bool arena_timer_expired_ = false;
    int restore_row_ = -1;
    std::vector<bakugan::online_net::RoomRecord> public_rooms_;
    std::string guest_invite_;
    std::string guest_label_ = "Guest";
    std::string toast_;

    int item_count(const lobby::UiSnapshot &snap) const;
    HitRect button_rect(int idx, const lobby::UiSnapshot &snap) const;
    void return_to_main_menu(int restore_row);
};

// Runtime integration hooks used by savedata_overlay.cpp and stubs.cpp.
void notify_main_menu(unsigned flip, int cursor_row);
void notify_chara_select(unsigned flip);
void open_mode_select_from_main_menu();
bool consume_arena_dispatch_request();
int consume_main_menu_restore_row();
bool overlay_is_modal();
bool overlay_is_visible();
bool overlay_blocks_guest_input();
// Direct J1 semantic pad feed from input_bridge.cpp (called BEFORE guest-input muting).
void overlay_feed_j1_pad(uint16_t buttons, uint8_t lx, uint8_t ly, uint64_t now_ms);
void overlay_tick_and_render(Gdiplus::Graphics &gr, int width, int height,
                             const bakugan::ui::GdiAtlasSet &atlases,
                             unsigned flip, bool allow_input);
bool overlay_handle_window_msg(unsigned msg, unsigned long long wp, long long lp,
                               int content_x, int content_y, int content_w, int content_h);
void sync_embedded_guest_child(void *parent_hwnd);
void set_guest_streaming_runtime(bool active);
void overlay_shutdown();

} // namespace bakugan::online_ui
