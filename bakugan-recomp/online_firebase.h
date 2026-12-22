#pragma once
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace bakugan::online_net {

inline constexpr int64_t kRoomHeartbeatIntervalSec = 22;
inline constexpr int64_t kRoomStaleTimeoutSec = 60;
inline constexpr const char *kOnlineAppSignature = "bakugan-recomp-v1";

struct RoomRecord {
    std::string room_id;      // e.g. "BAK-7Q2K"
    std::string visibility;   // "public" | "private"
    std::string status;       // "selecting" | "in_battle"
    int players = 1;
    int max_players = 4;
    std::string region;       // "EU" | "US"
    std::string invite_token; // Full "BKL1-..." token
    int64_t last_heartbeat = 0;

    bool is_public() const { return visibility == "public"; }
    bool is_selecting() const { return status == "selecting"; }
    bool has_slot() const { return players < max_players; }
};

struct NetCheckResult {
    bool checked = false;
    bool firewall_ok = false;
    bool upnp_mapped = false;
    bool cgnat_suspected = false;
    std::string external_ip;
    std::string summary;
};

int64_t unix_now_sec();
std::string generate_room_id();
std::string default_firebase_base_url();
std::string default_firebase_auth_token();

// Pure JSON & matchmaking helpers (zero network dependency, directly unit-tested).
std::string serialize_room_json(const RoomRecord &r);
bool parse_room_json(const std::string &json, RoomRecord &out);
std::vector<RoomRecord> parse_rooms_map_json(const std::string &json);

// Public room browser filter: hides inactive (>60s), private, and full rooms;
// retains both "selecting" (available) and "in_battle" (busy) so the UI shows status.
std::vector<RoomRecord> filter_public_rooms(const std::vector<RoomRecord> &all,
                                            int64_t now_sec,
                                            int64_t max_age_sec = kRoomStaleTimeoutSec);

// Quick Match selector: picks randomly among active public rooms in "selecting" with open slots.
std::optional<RoomRecord> pick_quick_match_room(const std::vector<RoomRecord> &all,
                                                int64_t now_sec,
                                                uint64_t seed = 0,
                                                int64_t max_age_sec = kRoomStaleTimeoutSec);

// Native WinHTTP REST client for Firebase Realtime Database (supports https:// and http://).
class FirebaseClient {
public:
    explicit FirebaseClient(std::string base_url = default_firebase_base_url(),
                            std::string auth_token = default_firebase_auth_token());

    const std::string &base_url() const { return base_url_; }
    bool configured() const { return !base_url_.empty(); }

    bool put_room(const RoomRecord &r, std::string *err = nullptr, int *http_status = nullptr) const;
    bool patch_room_state(const std::string &room_id, const std::string &status,
                          int players, int64_t heartbeat, std::string *err = nullptr,
                          int *http_status = nullptr) const;
    bool delete_room(const std::string &room_id, std::string *err = nullptr,
                     int *http_status = nullptr) const;
    bool get_room(const std::string &room_id, RoomRecord &out, std::string *err = nullptr,
                  int *http_status = nullptr) const;
    bool list_rooms(std::vector<RoomRecord> &out, std::string *err = nullptr,
                    int *http_status = nullptr) const;

private:
    std::string base_url_;
    std::string auth_token_;
    bool request(const wchar_t *method, const std::string &path,
                 const std::string &body, std::string &response,
                 int *status_code, std::string *err) const;
};

// Host-only Firewall / UPnP / CGNAT helpers (never invoked for guests or offline local play).
struct FirewallPlan {
    bool already_configured = false;
    std::wstring sunshine_path;
    std::wstring command_line; // Single cmd.exe /c netsh command, empty if already_configured
};

bool is_cgnat_or_private_ipv4(const std::string &ip);
std::string discover_public_ipv4();
NetCheckResult check_host_network(bool try_upnp, const std::wstring &sunshine_exe = L"",
                                  const std::wstring &cache_dir = L"");
std::wstring build_unified_firewall_netsh_cmd(const std::wstring &sunshine_exe,
                                              const std::wstring &game_exe = L"");
bool firewall_rules_installed(const std::wstring &sunshine_exe);
bool firewall_cache_matches(const std::wstring &cache_dir, const std::wstring &sunshine_exe);
void save_firewall_cache(const std::wstring &cache_dir, const std::wstring &sunshine_exe);
FirewallPlan plan_unified_firewall_setup(const std::wstring &cache_dir,
                                         const std::wstring &sunshine_exe,
                                         bool rules_present_override = false,
                                         bool use_override = false);
bool apply_unified_firewall_uac(const std::wstring &cache_dir, const std::wstring &sunshine_exe);
bool remove_unified_firewall_uac(const std::wstring &cache_dir);
bool request_firewall_rules_uac();
void cleanup_upnp_mappings();

} // namespace bakugan::online_net
