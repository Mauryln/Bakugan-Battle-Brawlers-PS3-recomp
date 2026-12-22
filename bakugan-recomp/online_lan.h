#pragma once
#include "online_input_ipc.h"
#include "online_lobby.h"
#include <array>
#include <cstdint>
#include <string>

namespace lobby {
enum class UiMode { Local, Host, Guest };

struct UiSeat {
    bool occupied = false;
    bool active = false;
    std::string label;
    std::string fingerprint;
};

struct UiPending {
    bool active = false;
    uint64_t id = 0;
    std::string label;
    std::string fingerprint;
};

struct UiSnapshot {
    UiMode mode = UiMode::Local;
    HostState host_state = HostState::Local;
    GuestState guest_state = GuestState::Cerrado;
    std::string room_code;        // Short 6-char visual code (safe to show on stream)
    std::string invite_clipboard; // Full BKL1-... only for clipboard copy, never drawn
    std::string status;
    std::string host_fingerprint;
    UiPending pending;
    std::array<UiSeat, 4> seats;  // J1..J4
    bool embedded_stream = false;
    bool is_public = true;
    std::string match_status = "selecting"; // "selecting" | "in_battle"
    bool firebase_synced = false;
    bool firewall_checked = false;
    bool firewall_ok = true;
    bool upnp_mapped = false;
    bool cgnat_suspected = false;
    std::string net_status;
};

bool test_lan_transport(bool forks);
bool hosting();
bool desktop_mode();
uintptr_t focused_game(unsigned long pid);
bool admitted();
bool start_host(online::Room &room, const std::wstring &data);
void stop_host();
int join_lan(const std::wstring &data);

// In-game UI API (zero console, zero external Moonlight window, non-blocking snapshots).
UiSnapshot ui_snapshot();
bool ui_start_host(online::Room &room, const std::wstring &data,
                   const std::string &bind_ip = "", bool is_public = true);
void ui_stop_host();
void ui_decide_request(uint64_t request_id, bool approve);
void ui_kick_seat(int port);
bool ui_start_guest(const std::wstring &data, const std::string &invite,
                    const std::string &label, uintptr_t embed_hwnd);
void ui_stop_guest();
void ui_close_all();
void ui_set_host_in_arena(bool in_arena);
void ui_set_host_match_status(bool in_battle);
void ui_refresh_host_firewall();
void ui_set_guest_streaming_callback(void (*cb)(bool active));
std::wstring sunshine_exe_path();
}
