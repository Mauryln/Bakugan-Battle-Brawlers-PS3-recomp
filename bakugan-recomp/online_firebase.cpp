#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <winhttp.h>
#include <shellapi.h>

#include "online_firebase.h"
#include "online_mod.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <random>

namespace bakugan::online_net {
namespace {

struct UpnpMapping {
    std::string control_url;
    std::string service_type;
    uint16_t port = 0;
    std::string proto;
};

std::mutex g_upnp_mtx;
std::vector<UpnpMapping> g_upnp_active;

std::wstring to_wide(const std::string &s) {
    if (s.empty()) return {};
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0);
    std::wstring w(size_t(n), L'\0');
    if (n > 0) MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), w.data(), n);
    return w;
}

std::string json_escape(const std::string &s) {
    std::string out;
    out.reserve(s.size() + 8);
    for (unsigned char c : s) {
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (c >= 32) out.push_back(char(c));
                break;
        }
    }
    return out;
}

size_t skip_ws(const std::string &s, size_t pos) {
    while (pos < s.size() && (s[pos] == ' ' || s[pos] == '\t' || s[pos] == '\r' || s[pos] == '\n'))
        ++pos;
    return pos;
}

bool read_json_string(const std::string &s, size_t &pos, std::string &out) {
    pos = skip_ws(s, pos);
    if (pos >= s.size() || s[pos] != '"') return false;
    ++pos;
    out.clear();
    while (pos < s.size()) {
        char c = s[pos++];
        if (c == '"') return true;
        if (c == '\\' && pos < s.size()) {
            char e = s[pos++];
            switch (e) {
                case '"': out.push_back('"'); break;
                case '\\': out.push_back('\\'); break;
                case '/': out.push_back('/'); break;
                case 'n': out.push_back('\n'); break;
                case 'r': out.push_back('\r'); break;
                case 't': out.push_back('\t'); break;
                default: out.push_back(e); break;
            }
        } else {
            out.push_back(c);
        }
    }
    return false;
}

bool read_json_int64(const std::string &s, size_t &pos, int64_t &out) {
    pos = skip_ws(s, pos);
    if (pos >= s.size()) return false;
    size_t start = pos;
    if (s[pos] == '-') ++pos;
    bool digits = false;
    while (pos < s.size() && s[pos] >= '0' && s[pos] <= '9') {
        digits = true;
        ++pos;
    }
    if (!digits) return false;
    out = std::strtoll(s.substr(start, pos - start).c_str(), nullptr, 10);
    return true;
}

size_t skip_json_value(const std::string &s, size_t pos) {
    pos = skip_ws(s, pos);
    if (pos >= s.size()) return pos;
    if (s[pos] == '"') {
        std::string tmp;
        read_json_string(s, pos, tmp);
        return pos;
    }
    if (s[pos] == '{' || s[pos] == '[') {
        char open = s[pos], close = (open == '{') ? '}' : ']';
        int depth = 0;
        bool in_str = false;
        while (pos < s.size()) {
            char c = s[pos++];
            if (in_str) {
                if (c == '\\' && pos < s.size()) ++pos;
                else if (c == '"') in_str = false;
            } else {
                if (c == '"') in_str = true;
                else if (c == open) ++depth;
                else if (c == close && --depth == 0) return pos;
            }
        }
        return pos;
    }
    while (pos < s.size() && s[pos] != ',' && s[pos] != '}' && s[pos] != ']' &&
           s[pos] != ' ' && s[pos] != '\n' && s[pos] != '\r' && s[pos] != '\t') {
        ++pos;
    }
    return pos;
}

bool parse_url(const std::string &url, bool &https, std::wstring &host,
               INTERNET_PORT &port, std::string &base_path) {
    std::string rest = url;
    if (rest.rfind("https://", 0) == 0) {
        https = true;
        rest = rest.substr(8);
        port = INTERNET_DEFAULT_HTTPS_PORT;
    } else if (rest.rfind("http://", 0) == 0) {
        https = false;
        rest = rest.substr(7);
        port = INTERNET_DEFAULT_HTTP_PORT;
    } else {
        return false;
    }
    size_t slash = rest.find('/');
    std::string hostport = (slash == std::string::npos) ? rest : rest.substr(0, slash);
    base_path = (slash == std::string::npos) ? "" : rest.substr(slash);
    while (!base_path.empty() && base_path.back() == '/') base_path.pop_back();
    size_t colon = hostport.rfind(':');
    std::string host_str = hostport;
    if (colon != std::string::npos) {
        host_str = hostport.substr(0, colon);
        int p = std::atoi(hostport.substr(colon + 1).c_str());
        if (p <= 0 || p > 65535) return false;
        port = static_cast<INTERNET_PORT>(p);
    }
    if (host_str.empty()) return false;
    host = to_wide(host_str);
    return true;
}

bool run_hidden_cmd_capture(const std::wstring &cmd_line, DWORD &exit_code,
                            std::string *captured_stdout, DWORD timeout_ms = 2500) {
    HANDLE rpipe = nullptr, wpipe = nullptr;
    SECURITY_ATTRIBUTES sa{sizeof sa, nullptr, TRUE};
    if (captured_stdout) {
        if (!CreatePipe(&rpipe, &wpipe, &sa, 0)) return false;
        SetHandleInformation(rpipe, HANDLE_FLAG_INHERIT, 0);
    }
    STARTUPINFOW si{};
    si.cb = sizeof si;
    si.dwFlags = STARTF_USESHOWWINDOW | (captured_stdout ? STARTF_USESTDHANDLES : 0);
    si.wShowWindow = SW_HIDE;
    if (captured_stdout) {
        si.hStdOutput = wpipe;
        si.hStdError = wpipe;
    }
    PROCESS_INFORMATION pi{};
    std::wstring mutable_cmd = cmd_line;
    const BOOL ok = CreateProcessW(nullptr, mutable_cmd.data(), nullptr, nullptr,
                                   captured_stdout ? TRUE : FALSE, CREATE_NO_WINDOW,
                                   nullptr, nullptr, &si, &pi);
    if (wpipe) CloseHandle(wpipe);
    if (!ok) {
        if (rpipe) CloseHandle(rpipe);
        return false;
    }
    if (captured_stdout && rpipe) {
        captured_stdout->clear();
        char buf[1024];
        DWORD n = 0;
        while (ReadFile(rpipe, buf, sizeof buf, &n, nullptr) && n > 0) {
            captured_stdout->append(buf, n);
            if (captured_stdout->size() > 65536u) break;
        }
        CloseHandle(rpipe);
    }
    WaitForSingleObject(pi.hProcess, timeout_ms);
    exit_code = 1;
    GetExitCodeProcess(pi.hProcess, &exit_code);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return true;
}

std::string to_utf8_lower(const std::wstring &w) {
    if (w.empty()) return {};
    int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), int(w.size()), nullptr, 0, nullptr, nullptr);
    std::string s(size_t(n), '\0');
    if (n > 0) WideCharToMultiByte(CP_UTF8, 0, w.data(), int(w.size()), s.data(), n, nullptr, nullptr);
    for (char &c : s) {
        if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');
        if (c == '/') c = '\\';
    }
    return s;
}

bool check_firewall_rule_exists(const wchar_t *rule_name, const std::wstring &sunshine_exe = L"") {
    DWORD code = 1;
    std::wstring cmd = L"netsh advfirewall firewall show rule name=\"";
    cmd += rule_name;
    cmd += sunshine_exe.empty() ? L"\"" : L"\" verbose";
    std::string output;
    if (!run_hidden_cmd_capture(cmd, code, sunshine_exe.empty() ? nullptr : &output, 2000) || code != 0)
        return false;
    if (sunshine_exe.empty()) return true;
    std::string lower_out = output;
    for (char &c : lower_out) {
        if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');
        if (c == '/') c = '\\';
    }
    return lower_out.find(to_utf8_lower(sunshine_exe)) != std::string::npos;
}

bool firebase_debug_enabled() {
    const char *v = std::getenv("BAKUGAN_FIREBASE_DEBUG");
    return v && *v && std::strcmp(v, "0") != 0;
}

struct WsaGuard {
    bool ok = false;
    WsaGuard() {
        WSADATA d{};
        ok = (WSAStartup(MAKEWORD(2, 2), &d) == 0);
    }
    ~WsaGuard() {
        if (ok) WSACleanup();
    }
};

std::string get_local_lan_ipv4() {
    SOCKET s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (s == INVALID_SOCKET) return {};
    sockaddr_in dst{};
    dst.sin_family = AF_INET;
    dst.sin_port = htons(53);
    inet_pton(AF_INET, "8.8.8.8", &dst.sin_addr);
    std::string out;
    if (connect(s, reinterpret_cast<sockaddr *>(&dst), sizeof dst) == 0) {
        sockaddr_in local{};
        int len = sizeof local;
        if (getsockname(s, reinterpret_cast<sockaddr *>(&local), &len) == 0) {
            char buf[64]{};
            if (inet_ntop(AF_INET, &local.sin_addr, buf, sizeof buf)) out = buf;
        }
    }
    closesocket(s);
    return out;
}

bool http_raw_request(const std::string &url, const wchar_t *method,
                      const std::wstring &extra_headers, const std::string &body,
                      std::string &response, int *status_code) {
    bool https = false;
    std::wstring host;
    INTERNET_PORT port = 80;
    std::string path;
    if (!parse_url(url, https, host, port, path)) return false;
    if (path.empty()) path = "/";

    HINTERNET hSession = WinHttpOpen(L"BakuganOnline/1.0",
                                     WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                                     WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!hSession) return false;
    WinHttpSetTimeouts(hSession, 1200, 1200, 1500, 1500);
    HINTERNET hConnect = WinHttpConnect(hSession, host.c_str(), port, 0);
    if (!hConnect) {
        WinHttpCloseHandle(hSession);
        return false;
    }
    std::wstring wpath = to_wide(path);
    DWORD flags = https ? WINHTTP_FLAG_SECURE : 0;
    HINTERNET hRequest = WinHttpOpenRequest(hConnect, method, wpath.c_str(), nullptr,
                                            WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, flags);
    if (!hRequest) {
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        return false;
    }
    BOOL ok = WinHttpSendRequest(hRequest,
                                 extra_headers.empty() ? WINHTTP_NO_ADDITIONAL_HEADERS : extra_headers.c_str(),
                                 extra_headers.empty() ? 0 : DWORD(extra_headers.size()),
                                 body.empty() ? WINHTTP_NO_REQUEST_DATA : const_cast<char *>(body.data()),
                                 DWORD(body.size()), DWORD(body.size()), 0);
    if (ok) ok = WinHttpReceiveResponse(hRequest, nullptr);
    if (ok) {
        DWORD sc = 0, sc_sz = sizeof sc;
        WinHttpQueryHeaders(hRequest, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                            WINHTTP_HEADER_NAME_BY_INDEX, &sc, &sc_sz, WINHTTP_NO_HEADER_INDEX);
        if (status_code) *status_code = int(sc);
        response.clear();
        DWORD avail = 0;
        while (WinHttpQueryDataAvailable(hRequest, &avail) && avail > 0) {
            size_t old_sz = response.size();
            response.resize(old_sz + avail);
            DWORD read = 0;
            if (!WinHttpReadData(hRequest, response.data() + old_sz, avail, &read)) break;
            response.resize(old_sz + read);
            if (response.size() > 1024u * 1024u) break;
        }
    }
    WinHttpCloseHandle(hRequest);
    WinHttpCloseHandle(hConnect);
    WinHttpCloseHandle(hSession);
    return ok == TRUE;
}

bool discover_upnp_igd(std::string &control_url, std::string &service_type) {
    SOCKET s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (s == INVALID_SOCKET) return false;
    DWORD timeout = 650;
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char *>(&timeout), sizeof timeout);

    sockaddr_in dst{};
    dst.sin_family = AF_INET;
    dst.sin_port = htons(1900);
    inet_pton(AF_INET, "239.255.255.250", &dst.sin_addr);

    static const char kSearch[] =
        "M-SEARCH * HTTP/1.1\r\n"
        "HOST: 239.255.255.250:1900\r\n"
        "MAN: \"ssdp:discover\"\r\n"
        "MX: 1\r\n"
        "ST: urn:schemas-upnp-org:device:InternetGatewayDevice:1\r\n\r\n";

    sendto(s, kSearch, int(sizeof(kSearch) - 1), 0, reinterpret_cast<sockaddr *>(&dst), sizeof dst);
    char buf[2048]{};
    int n = recv(s, buf, sizeof(buf) - 1, 0);
    closesocket(s);
    if (n <= 0) return false;

    std::string resp(buf, size_t(n));
    std::string loc;
    size_t pos = 0;
    while (pos < resp.size()) {
        size_t eol = resp.find("\r\n", pos);
        std::string line = (eol == std::string::npos) ? resp.substr(pos) : resp.substr(pos, eol - pos);
        if (line.size() > 9 && _strnicmp(line.c_str(), "location:", 9) == 0) {
            loc = line.substr(9);
            while (!loc.empty() && (loc.front() == ' ' || loc.front() == '\t')) loc.erase(loc.begin());
            break;
        }
        if (eol == std::string::npos) break;
        pos = eol + 2;
    }
    if (loc.empty()) return false;

    std::string xml;
    int sc = 0;
    if (!http_raw_request(loc, L"GET", L"", "", xml, &sc) || sc < 200 || sc >= 300) return false;

    static const char *kServices[] = {
        "urn:schemas-upnp-org:service:WANIPConnection:1",
        "urn:schemas-upnp-org:service:WANIPConnection:2",
        "urn:schemas-upnp-org:service:WANPPPConnection:1",
    };
    for (const char *svc : kServices) {
        size_t idx = xml.find(svc);
        if (idx == std::string::npos) continue;
        size_t cu0 = xml.find("<controlURL>", idx);
        size_t cu1 = (cu0 == std::string::npos) ? std::string::npos : xml.find("</controlURL>", cu0);
        if (cu0 != std::string::npos && cu1 != std::string::npos) {
            std::string rel = xml.substr(cu0 + 12, cu1 - (cu0 + 12));
            service_type = svc;
            if (rel.rfind("http://", 0) == 0 || rel.rfind("https://", 0) == 0) {
                control_url = rel;
            } else {
                size_t scheme_end = loc.find("://");
                size_t host_end = (scheme_end == std::string::npos)
                    ? std::string::npos : loc.find('/', scheme_end + 3);
                std::string origin = (host_end == std::string::npos) ? loc : loc.substr(0, host_end);
                if (!rel.empty() && rel.front() != '/') origin.push_back('/');
                control_url = origin + rel;
            }
            return true;
        }
    }
    return false;
}

bool upnp_soap_action(const std::string &control_url, const std::string &service_type,
                      const std::string &action, const std::string &inner_xml,
                      std::string &response) {
    std::string body =
        "<?xml version=\"1.0\"?>"
        "<s:Envelope xmlns:s=\"http://schemas.xmlsoap.org/soap/envelope/\" "
        "s:encodingStyle=\"http://schemas.xmlsoap.org/soap/encoding/\">"
        "<s:Body><u:" + action + " xmlns:u=\"" + service_type + "\">" +
        inner_xml + "</u:" + action + "></s:Body></s:Envelope>";
    std::wstring hdrs = L"Content-Type: text/xml; charset=\"utf-8\"\r\nSOAPACTION: \"" +
                        to_wide(service_type) + L"#" + to_wide(action) + L"\"\r\n";
    int sc = 0;
    return http_raw_request(control_url, L"POST", hdrs, body, response, &sc) && sc >= 200 && sc < 300;
}

} // namespace

int64_t unix_now_sec() {
    using namespace std::chrono;
    return duration_cast<seconds>(system_clock::now().time_since_epoch()).count();
}

std::string generate_room_id() {
    static constexpr char kChars[] = "23456789ABCDEFGHJKLMNPQRSTUVWXYZ";
    std::random_device rd;
    std::mt19937_64 rng(rd() ^ (uint64_t(GetTickCount64()) << 16));
    std::string id = "BAK-";
    for (int i = 0; i < 4; ++i) {
        id.push_back(kChars[rng() % (sizeof(kChars) - 1)]);
    }
    return id;
}

std::string default_firebase_base_url() {
    if (const char *env = std::getenv("BAKUGAN_FIREBASE_URL"); env && *env) {
        std::string url(env);
        while (!url.empty() && url.back() == '/') url.pop_back();
        return url;
    }
    return bakugan::online_mod::inspect_mod().firebase_url;
}

std::string default_firebase_auth_token() {
    if (const char *env = std::getenv("BAKUGAN_FIREBASE_AUTH"); env && *env) {
        return std::string(env);
    }
    return bakugan::online_mod::inspect_mod().firebase_auth;
}

std::string serialize_room_json(const RoomRecord &r) {
    std::string j = "{";
    j += "\"app\":\"" + std::string(kOnlineAppSignature) + "\",";
    j += "\"roomId\":\"" + json_escape(r.room_id) + "\",";
    j += "\"visibility\":\"" + json_escape(r.visibility) + "\",";
    j += "\"status\":\"" + json_escape(r.status) + "\",";
    j += "\"players\":" + std::to_string(r.players) + ",";
    j += "\"maxPlayers\":" + std::to_string(r.max_players) + ",";
    j += "\"region\":\"" + json_escape(r.region) + "\",";
    j += "\"inviteToken\":\"" + json_escape(r.invite_token) + "\",";
    j += "\"lastHeartbeat\":" + std::to_string(r.last_heartbeat);
    j += "}";
    return j;
}

bool parse_room_json(const std::string &json, RoomRecord &out) {
    size_t pos = skip_ws(json, 0);
    if (pos >= json.size() || json[pos] != '{') return false;
    ++pos;
    RoomRecord rec{};
    bool any_field = false;
    while (pos < json.size()) {
        pos = skip_ws(json, pos);
        if (pos >= json.size() || json[pos] == '}') {
            if (pos < json.size()) ++pos;
            break;
        }
        std::string key;
        if (!read_json_string(json, pos, key)) return false;
        pos = skip_ws(json, pos);
        if (pos >= json.size() || json[pos] != ':') return false;
        ++pos;
        pos = skip_ws(json, pos);
        if (key == "roomId") { if (!read_json_string(json, pos, rec.room_id)) return false; any_field = true; }
        else if (key == "visibility") { if (!read_json_string(json, pos, rec.visibility)) return false; any_field = true; }
        else if (key == "status") { if (!read_json_string(json, pos, rec.status)) return false; any_field = true; }
        else if (key == "region") { if (!read_json_string(json, pos, rec.region)) return false; any_field = true; }
        else if (key == "inviteToken") { if (!read_json_string(json, pos, rec.invite_token)) return false; any_field = true; }
        else if (key == "players") { int64_t v = 0; if (!read_json_int64(json, pos, v)) return false; rec.players = int(v); any_field = true; }
        else if (key == "maxPlayers") { int64_t v = 0; if (!read_json_int64(json, pos, v)) return false; rec.max_players = int(v); any_field = true; }
        else if (key == "lastHeartbeat") { int64_t v = 0; if (!read_json_int64(json, pos, v)) return false; rec.last_heartbeat = v; any_field = true; }
        else { pos = skip_json_value(json, pos); }
        pos = skip_ws(json, pos);
        if (pos < json.size() && json[pos] == ',') ++pos;
    }
    if (!any_field || rec.room_id.empty()) return false;
    out = std::move(rec);
    return true;
}

std::vector<RoomRecord> parse_rooms_map_json(const std::string &json) {
    std::vector<RoomRecord> rooms;
    size_t pos = skip_ws(json, 0);
    if (pos >= json.size() || json[pos] != '{') return rooms;
    ++pos;
    while (pos < json.size()) {
        pos = skip_ws(json, pos);
        if (pos >= json.size() || json[pos] == '}') break;
        std::string key;
        if (!read_json_string(json, pos, key)) break;
        pos = skip_ws(json, pos);
        if (pos >= json.size() || json[pos] != ':') break;
        ++pos;
        pos = skip_ws(json, pos);
        size_t val_start = pos;
        size_t val_end = skip_json_value(json, pos);
        if (val_start < json.size() && json[val_start] == '{' && val_end > val_start) {
            RoomRecord rec{};
            if (parse_room_json(json.substr(val_start, val_end - val_start), rec)) {
                if (rec.room_id.empty()) rec.room_id = key;
                rooms.push_back(std::move(rec));
            }
        }
        pos = skip_ws(json, val_end);
        if (pos < json.size() && json[pos] == ',') ++pos;
    }
    return rooms;
}

std::vector<RoomRecord> filter_public_rooms(const std::vector<RoomRecord> &all,
                                            int64_t now_sec,
                                            int64_t max_age_sec) {
    std::vector<RoomRecord> out;
    for (const auto &r : all) {
        if (!r.is_public()) continue;
        if (!r.has_slot()) continue;
        if (r.last_heartbeat <= 0 || (now_sec - r.last_heartbeat) > max_age_sec) continue;
        out.push_back(r);
    }
    // Sort available ("selecting") rooms first, then most recent heartbeat.
    std::sort(out.begin(), out.end(), [](const RoomRecord &a, const RoomRecord &b) {
        if (a.is_selecting() != b.is_selecting()) return a.is_selecting() > b.is_selecting();
        return a.last_heartbeat > b.last_heartbeat;
    });
    return out;
}

std::optional<RoomRecord> pick_quick_match_room(const std::vector<RoomRecord> &all,
                                                int64_t now_sec,
                                                uint64_t seed,
                                                int64_t max_age_sec) {
    std::vector<RoomRecord> eligible;
    for (const auto &r : all) {
        if (!r.is_public() || !r.is_selecting() || !r.has_slot()) continue;
        if (r.invite_token.empty()) continue;
        if (r.last_heartbeat <= 0 || (now_sec - r.last_heartbeat) > max_age_sec) continue;
        eligible.push_back(r);
    }
    if (eligible.empty()) return std::nullopt;
    std::mt19937_64 rng(seed != 0 ? seed : (std::random_device{}() ^ uint64_t(GetTickCount64())));
    return eligible[rng() % eligible.size()];
}

FirebaseClient::FirebaseClient(std::string base_url, std::string auth_token)
    : base_url_(std::move(base_url)), auth_token_(std::move(auth_token)) {
    while (!base_url_.empty() && base_url_.back() == '/') base_url_.pop_back();
}

bool FirebaseClient::request(const wchar_t *method, const std::string &path,
                             const std::string &body, std::string &response,
                             int *status_code, std::string *err) const {
    if (status_code) *status_code = 0;
    if (base_url_.empty()) {
        if (err) *err = "Firebase no configurado (online_config.ini)";
        return false;
    }
    bool https = false;
    std::wstring host;
    INTERNET_PORT port = 443;
    std::string base_path;
    if (!parse_url(base_url_, https, host, port, base_path)) {
        if (err) *err = "URL de Firebase invalida";
        return false;
    }

    HINTERNET hSession = WinHttpOpen(L"BakuganRecomp/1.0",
                                     WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                                     WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!hSession) {
        const DWORD we = GetLastError();
        if (err) *err = "WinHttpOpen err=" + std::to_string(we);
        return false;
    }
    WinHttpSetTimeouts(hSession, 3000, 3000, 3000, 4000);

    HINTERNET hConnect = WinHttpConnect(hSession, host.c_str(), port, 0);
    if (!hConnect) {
        const DWORD we = GetLastError();
        WinHttpCloseHandle(hSession);
        if (err) *err = "WinHttpConnect err=" + std::to_string(we);
        return false;
    }

    std::string full_path = base_path + path;
    if (!auth_token_.empty()) {
        full_path += (full_path.find('?') == std::string::npos ? "?auth=" : "&auth=") + auth_token_;
    }
    std::wstring wpath = to_wide(full_path);
    DWORD flags = https ? WINHTTP_FLAG_SECURE : 0;
    HINTERNET hRequest = WinHttpOpenRequest(hConnect, method, wpath.c_str(), nullptr,
                                            WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, flags);
    if (!hRequest) {
        const DWORD we = GetLastError();
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        if (err) *err = "WinHttpOpenRequest err=" + std::to_string(we);
        return false;
    }

    const wchar_t *hdr = body.empty() ? WINHTTP_NO_ADDITIONAL_HEADERS
                                      : L"Content-Type: application/json\r\n";
    DWORD hdr_len = body.empty() ? 0 : DWORD(std::wcslen(hdr));
    const char *fail_stage = nullptr;
    DWORD winerr = 0;
    BOOL ok = WinHttpSendRequest(hRequest, hdr, hdr_len,
                                 body.empty() ? WINHTTP_NO_REQUEST_DATA : const_cast<char *>(body.data()),
                                 DWORD(body.size()), DWORD(body.size()), 0);
    if (!ok) {
        fail_stage = "WinHttpSendRequest";
        winerr = GetLastError();
    } else {
        ok = WinHttpReceiveResponse(hRequest, nullptr);
        if (!ok) {
            fail_stage = "WinHttpReceiveResponse";
            winerr = GetLastError();
        }
    }
    int sc = 0;
    if (ok) {
        DWORD code = 0, sz = sizeof code;
        WinHttpQueryHeaders(hRequest, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                            WINHTTP_HEADER_NAME_BY_INDEX, &code, &sz, WINHTTP_NO_HEADER_INDEX);
        sc = int(code);
        if (status_code) *status_code = sc;
        response.clear();
        DWORD avail = 0;
        while (WinHttpQueryDataAvailable(hRequest, &avail) && avail > 0) {
            size_t old_sz = response.size();
            response.resize(old_sz + avail);
            DWORD read = 0;
            if (!WinHttpReadData(hRequest, response.data() + old_sz, avail, &read)) break;
            response.resize(old_sz + read);
            if (response.size() > 2u * 1024u * 1024u) break;
        }
    } else if (err) {
        *err = std::string(fail_stage ? fail_stage : "WinHTTP") +
               " err=" + std::to_string(winerr);
    }

    WinHttpCloseHandle(hRequest);
    WinHttpCloseHandle(hConnect);
    WinHttpCloseHandle(hSession);
    if (firebase_debug_enabled() || !ok || sc < 200 || sc >= 300) {
        std::fprintf(stderr, "[FIREBASE] %ls %s -> HTTP %d%s%s\n",
                     method, path.c_str(), sc,
                     winerr ? " " : "",
                     winerr ? (std::string(fail_stage ? fail_stage : "err") + "=" + std::to_string(winerr)).c_str() : "");
    }
    if (!ok) return false;
    if (sc < 200 || sc >= 300) {
        if (err) *err = "Firebase HTTP " + std::to_string(sc);
        return false;
    }
    return true;
}

bool FirebaseClient::put_room(const RoomRecord &r, std::string *err, int *http_status) const {
    std::string resp;
    int sc = 0;
    const bool ok = request(L"PUT", "/rooms/" + r.room_id + ".json", serialize_room_json(r), resp, &sc, err);
    if (http_status) *http_status = sc;
    return ok;
}

bool FirebaseClient::patch_room_state(const std::string &room_id, const std::string &status,
                                      int players, int64_t heartbeat, std::string *err,
                                      int *http_status) const {
    std::string body = "{\"status\":\"" + json_escape(status) +
                       "\",\"players\":" + std::to_string(players) +
                       ",\"lastHeartbeat\":" + std::to_string(heartbeat) + "}";
    std::string resp;
    int sc = 0;
    const bool ok = request(L"PATCH", "/rooms/" + room_id + ".json", body, resp, &sc, err);
    if (http_status) *http_status = sc;
    return ok;
}

bool FirebaseClient::delete_room(const std::string &room_id, std::string *err,
                                 int *http_status) const {
    if (room_id.empty()) return true;
    std::string resp;
    int sc = 0;
    const bool ok = request(L"DELETE", "/rooms/" + room_id + ".json", "", resp, &sc, err);
    if (http_status) *http_status = sc;
    return ok;
}

bool FirebaseClient::get_room(const std::string &room_id, RoomRecord &out, std::string *err,
                              int *http_status) const {
    std::string resp;
    int sc = 0;
    const bool ok = request(L"GET", "/rooms/" + room_id + ".json", "", resp, &sc, err);
    if (http_status) *http_status = sc;
    if (!ok) return false;
    size_t p = skip_ws(resp, 0);
    if (resp.compare(p, 4, "null") == 0) {
        if (err) *err = "Sala no encontrada";
        return false;
    }
    if (!parse_room_json(resp, out)) {
        if (err) *err = "Respuesta de sala invalida";
        return false;
    }
    return true;
}

bool FirebaseClient::list_rooms(std::vector<RoomRecord> &out, std::string *err,
                                int *http_status) const {
    std::string resp;
    int sc = 0;
    const bool ok = request(L"GET", "/rooms.json", "", resp, &sc, err);
    if (http_status) *http_status = sc;
    if (!ok) return false;
    out.clear();
    size_t p = skip_ws(resp, 0);
    if (resp.compare(p, 4, "null") == 0) return true;
    out = parse_rooms_map_json(resp);
    return true;
}

bool is_cgnat_or_private_ipv4(const std::string &ip) {
    unsigned a = 0, b = 0, c = 0, d = 0;
    if (std::sscanf(ip.c_str(), "%u.%u.%u.%u", &a, &b, &c, &d) != 4) return false;
    if (a == 100u && b >= 64u && b <= 127u) return true; // RFC 6598 CGNAT 100.64.0.0/10
    if (a == 10u) return true;
    if (a == 172u && b >= 16u && b <= 31u) return true;
    if (a == 192u && b == 168u) return true;
    return false;
}

std::string discover_public_ipv4() {
    std::string resp;
    int sc = 0;
    if (http_raw_request("https://api.ipify.org/", L"GET", L"", "", resp, &sc) &&
        sc >= 200 && sc < 300) {
        while (!resp.empty() && (resp.back() == '\r' || resp.back() == '\n' || resp.back() == ' '))
            resp.pop_back();
        unsigned a = 0, b = 0, c = 0, d = 0;
        if (std::sscanf(resp.c_str(), "%u.%u.%u.%u", &a, &b, &c, &d) == 4 &&
            a <= 255u && b <= 255u && c <= 255u && d <= 255u &&
            !is_cgnat_or_private_ipv4(resp)) {
            return resp;
        }
    }
    return {};
}

NetCheckResult check_host_network(bool try_upnp, const std::wstring &sunshine_exe,
                                  const std::wstring &cache_dir) {
    WsaGuard wsa;
    NetCheckResult res{};
    res.checked = true;
    res.firewall_ok = firewall_rules_installed(sunshine_exe) ||
                      (!cache_dir.empty() && firewall_cache_matches(cache_dir, sunshine_exe));

    if (try_upnp) {
        std::string ctrl, svc;
        if (discover_upnp_igd(ctrl, svc)) {
            std::string ext_resp;
            if (upnp_soap_action(ctrl, svc, "GetExternalIPAddress", "", ext_resp)) {
                size_t p0 = ext_resp.find("<NewExternalIPAddress>");
                size_t p1 = (p0 == std::string::npos) ? std::string::npos
                                                      : ext_resp.find("</NewExternalIPAddress>", p0);
                if (p0 != std::string::npos && p1 != std::string::npos) {
                    res.external_ip = ext_resp.substr(p0 + 22, p1 - (p0 + 22));
                    res.cgnat_suspected = is_cgnat_or_private_ipv4(res.external_ip);
                }
            }
            const std::string lan_ip = get_local_lan_ipv4();
            if (!lan_ip.empty()) {
                // Real Bakugan Online ports: ADMISSION=49040 TCP + STREAM=49060 (-5,0,+21 TCP / +9..+11 UDP).
                static const struct { uint16_t port; const char *proto; } kPorts[] = {
                    {49040, "TCP"},
                    {49055, "TCP"}, {49060, "TCP"}, {49081, "TCP"},
                    {49069, "UDP"}, {49070, "UDP"}, {49071, "UDP"},
                };
                int mapped = 0;
                std::lock_guard<std::mutex> lk(g_upnp_mtx);
                for (const auto &pm : kPorts) {
                    std::string inner =
                        "<NewRemoteHost></NewRemoteHost>"
                        "<NewExternalPort>" + std::to_string(pm.port) + "</NewExternalPort>"
                        "<NewProtocol>" + std::string(pm.proto) + "</NewProtocol>"
                        "<NewInternalPort>" + std::to_string(pm.port) + "</NewInternalPort>"
                        "<NewInternalClient>" + lan_ip + "</NewInternalClient>"
                        "<NewEnabled>1</NewEnabled>"
                        "<NewPortMappingDescription>BakuganOnline</NewPortMappingDescription>"
                        "<NewLeaseDuration>3600</NewLeaseDuration>";
                    std::string map_resp;
                    if (upnp_soap_action(ctrl, svc, "AddPortMapping", inner, map_resp)) {
                        g_upnp_active.push_back({ctrl, svc, pm.port, pm.proto});
                        ++mapped;
                    }
                }
                res.upnp_mapped = mapped > 0;
            }
        }
    }

    res.summary = std::string("FW:") + (res.firewall_ok ? "OK" : "Falta") +
                  " | UPnP:" + (res.upnp_mapped ? "OK" : "No");
    if (res.cgnat_suspected) res.summary += " | CGNAT (usa Tailscale/ZeroTier)";
    return res;
}

std::wstring build_unified_firewall_netsh_cmd(const std::wstring &sunshine_exe,
                                              const std::wstring &game_exe) {
    auto fmt_prog = [](const std::wstring &exe) {
        if (exe.empty()) return std::wstring{};
        std::wstring p = L" program=\"";
        for (wchar_t ch : exe) {
            if (ch != L'"') p.push_back(ch == L'/' ? L'\\' : ch);
        }
        p += L"\"";
        return p;
    };
    const std::wstring sun_prog = fmt_prog(sunshine_exe);
    const std::wstring host_prog = fmt_prog(game_exe);
    // Single consolidated elevation command: replace stale rules and bind the real
    // ADMISSION (49040 TCP) and STREAM (49055,49060,49081 TCP + 49069-49071 UDP) ports
    // to their executables so Windows Defender Firewall never pops up separate prompts.
    return L"/c netsh advfirewall firewall delete rule name=\"Bakugan Admission TCP\" >nul 2>&1 & "
           L"netsh advfirewall firewall delete rule name=\"Bakugan Sunshine TCP\" >nul 2>&1 & "
           L"netsh advfirewall firewall delete rule name=\"Bakugan Sunshine UDP\" >nul 2>&1 & "
           L"netsh advfirewall firewall add rule name=\"Bakugan Admission TCP\" dir=in action=allow "
           L"protocol=TCP localport=49040" + host_prog + L" enable=yes & "
           L"netsh advfirewall firewall add rule name=\"Bakugan Sunshine TCP\" dir=in action=allow "
           L"protocol=TCP localport=49055,49060,49081" + sun_prog + L" enable=yes & "
           L"netsh advfirewall firewall add rule name=\"Bakugan Sunshine UDP\" dir=in action=allow "
           L"protocol=UDP localport=49069-49071" + sun_prog + L" enable=yes";
}

bool firewall_rules_installed(const std::wstring &sunshine_exe) {
    return check_firewall_rule_exists(L"Bakugan Admission TCP") &&
           check_firewall_rule_exists(L"Bakugan Sunshine TCP", sunshine_exe) &&
           check_firewall_rule_exists(L"Bakugan Sunshine UDP", sunshine_exe);
}

bool firewall_cache_matches(const std::wstring &cache_dir, const std::wstring &sunshine_exe) {
    if (cache_dir.empty() || sunshine_exe.empty()) return false;
    std::ifstream in(std::filesystem::path(cache_dir) / L"online_firewall.cfg");
    if (!in.is_open()) return false;
    std::string stored;
    std::getline(in, stored);
    while (!stored.empty() && (stored.back() == '\r' || stored.back() == '\n')) stored.pop_back();
    return !stored.empty() && stored == to_utf8_lower(sunshine_exe);
}

void save_firewall_cache(const std::wstring &cache_dir, const std::wstring &sunshine_exe) {
    if (cache_dir.empty() || sunshine_exe.empty()) return;
    std::error_code ec;
    std::filesystem::create_directories(cache_dir, ec);
    std::ofstream out(std::filesystem::path(cache_dir) / L"online_firewall.cfg", std::ios::trunc);
    if (out.is_open()) out << to_utf8_lower(sunshine_exe) << '\n';
}

FirewallPlan plan_unified_firewall_setup(const std::wstring &cache_dir,
                                         const std::wstring &sunshine_exe,
                                         bool rules_present_override,
                                         bool use_override) {
    FirewallPlan plan{};
    plan.sunshine_path = sunshine_exe;
    const bool present = use_override ? rules_present_override : firewall_rules_installed(sunshine_exe);
    if (present) {
        if (!cache_dir.empty() && !sunshine_exe.empty()) save_firewall_cache(cache_dir, sunshine_exe);
        plan.already_configured = true;
        return plan;
    }
    if (!cache_dir.empty() && firewall_cache_matches(cache_dir, sunshine_exe)) {
        plan.already_configured = true;
        return plan;
    }
    plan.already_configured = false;
    wchar_t self_exe[MAX_PATH]{};
    DWORD n = GetModuleFileNameW(nullptr, self_exe, MAX_PATH);
    std::wstring game_exe = (n > 0 && n < MAX_PATH) ? std::wstring(self_exe, n) : std::wstring{};
    plan.command_line = build_unified_firewall_netsh_cmd(sunshine_exe, game_exe);
    return plan;
}

bool apply_unified_firewall_uac(const std::wstring &cache_dir, const std::wstring &sunshine_exe) {
    const FirewallPlan plan = plan_unified_firewall_setup(cache_dir, sunshine_exe);
    if (plan.already_configured) return true;
    SHELLEXECUTEINFOW sei{};
    sei.cbSize = sizeof sei;
    sei.fMask = SEE_MASK_NOCLOSEPROCESS;
    sei.lpVerb = L"runas";
    sei.lpFile = L"cmd.exe";
    sei.lpParameters = plan.command_line.c_str();
    sei.nShow = SW_HIDE;
    if (!ShellExecuteExW(&sei)) return false;
    if (sei.hProcess) {
        WaitForSingleObject(sei.hProcess, 10000);
        CloseHandle(sei.hProcess);
    }
    const bool ok = firewall_rules_installed(sunshine_exe);
    if (ok) save_firewall_cache(cache_dir, sunshine_exe);
    return ok;
}

bool remove_unified_firewall_uac(const std::wstring &cache_dir) {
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
    if (!ShellExecuteExW(&sei)) return false;
    if (sei.hProcess) {
        WaitForSingleObject(sei.hProcess, 8000);
        CloseHandle(sei.hProcess);
    }
    if (!cache_dir.empty()) {
        std::error_code ec;
        std::filesystem::remove(std::filesystem::path(cache_dir) / L"online_firewall.cfg", ec);
    }
    return true;
}

bool request_firewall_rules_uac() {
    return apply_unified_firewall_uac(L"", L"");
}

void cleanup_upnp_mappings() {
    std::vector<UpnpMapping> copy;
    {
        std::lock_guard<std::mutex> lk(g_upnp_mtx);
        copy.swap(g_upnp_active);
    }
    for (const auto &m : copy) {
        std::string inner =
            "<NewRemoteHost></NewRemoteHost>"
            "<NewExternalPort>" + std::to_string(m.port) + "</NewExternalPort>"
            "<NewProtocol>" + m.proto + "</NewProtocol>";
        std::string resp;
        upnp_soap_action(m.control_url, m.service_type, "DeletePortMapping", inner, resp);
    }
}

} // namespace bakugan::online_net
