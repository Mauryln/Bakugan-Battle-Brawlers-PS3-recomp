#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include "../../bakugan-recomp/online_firebase.h"
#include "../../bakugan-recomp/online_lobby.h"
#include "../../bakugan-recomp/online_mod.h"
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <map>
#include <mutex>
#include <string_view>
#include <thread>
#ifdef BAKUGAN_LAN_BUILD
#include "../../bakugan-recomp/online_lan.h"
#endif
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "Lobby %d: %s\n", __LINE__, #x); return 1; } } while (0)
using namespace lobby;
int main(int argc, char **argv) {
    Host h;
    using H = HostState;
    using G = GuestState;
    Invitation endpoint;
    endpoint.count = 2;
    endpoint.addresses[0] = {192,168,1,42};
    endpoint.addresses[1] = {10,1,2,3};
    endpoint.port = 49040;
    endpoint.host[0] = 11;
    CHECK(!h.invite(endpoint, 100) && h.state() == H::Local);
#ifndef BAKUGAN_LAN_BUILD
    if (argc == 2 && std::string_view(argv[1]) == "--fork-check") {
        std::fputs("Missing BAKUGAN_LAN_SDK\n", stderr);
        return 1;
    }
#else
    _putenv_s("BAKUGAN_LAN_DESKTOP", "");
    _putenv_s("BAKUGAN_LAN_HOST", "");
    online::Room offline;
    CHECK(start_host(offline, {}) && !hosting() && !admitted() && !offline.servers[1].connected());
    _putenv_s("BAKUGAN_LAN_HOST", "127.0.0.1");
    CHECK(!start_host(offline, {}) && !hosting() && !offline.reserved);
    _putenv_s("BAKUGAN_LAN_HOST", "");
    _putenv_s("BAKUGAN_LAN_DESKTOP", "1");
    _putenv_s("BAKUGAN_LAN_HOST", "192.168.1.10");
    CHECK(!start_host(offline, {}) && !hosting() && !focused_game(100));
    _putenv_s("BAKUGAN_LAN_HOST", "");
    _putenv_s("BAKUGAN_LAN_DESKTOP", "");
    CHECK(test_lan_transport(argc == 2 && std::string_view(argv[1]) == "--fork-check"));
#endif
    CHECK(!h.transition(H::Partida));
    CHECK(h.transition(H::Iniciando) && h.transition(H::Esperando));
    auto token = h.invite(endpoint, 100);
    CHECK(token);
    auto text = token->encode();
    CHECK(!Invitation::parse(text, 101, true));
    auto local = *token;
    local.addresses = {LOOPBACK};
    local.count = 1;
    CHECK(local.encode().empty());
    local.desktop = true;
    auto code = local.encode();
    CHECK(!code.empty() && !Invitation::parse(code, 101));
    auto desktop = Invitation::parse(code, 101, true);
    CHECK(desktop && desktop->desktop && desktop->addresses[0] == LOOPBACK);
    CHECK(!Invitation::parse(code, 400, true));
    local.port++;
    CHECK(local.encode().empty());
    local.port--;
    local.addresses[1] = {10,0,0,2};
    local.count = 2;
    CHECK(local.encode().empty());
    auto parsed = Invitation::parse(text, 101);
    CHECK(parsed && parsed->host == token->host && parsed->secret == token->secret &&
          parsed->addresses == endpoint.addresses && parsed->port == endpoint.port);
    CHECK(!Invitation::parse(text, 400));
    CHECK(!Invitation::parse(text.substr(1), 100) && !Invitation::parse(text+"=", 100));
    auto wrong_version = text;
    wrong_version[3] = '2';
    CHECK(!Invitation::parse(wrong_version, 101));
    text[8] = '?';
    CHECK(!Invitation::parse(text, 100));
    CHECK(!private_address({8,8,8,8}) && !private_address({127,0,0,1}));
    CHECK(routable_address({203,0,113,5}) && routable_address({192,168,1,42}));
    CHECK(!routable_address({0,0,0,0}) && !routable_address({127,0,0,1}) &&
          !routable_address({169,254,1,2}) && !routable_address({224,0,0,1}));
    // Direct Internet dual-IP invitation ([public_ip, lan_ip]) encodes and parses cleanly.
    {
        auto pub_inv = *token;
        pub_inv.count = 2;
        pub_inv.addresses = {Address{203,0,113,5}, Address{192,168,1,42}, Address{}, Address{}};
        auto pub_code = pub_inv.encode();
        CHECK(!pub_code.empty());
        auto pub_parsed = Invitation::parse(pub_code, 101);
        CHECK(pub_parsed && pub_parsed->count == 2 &&
              pub_parsed->addresses[0] == (Address{203,0,113,5}) &&
              pub_parsed->addresses[1] == (Address{192,168,1,42}));
    }
    CHECK(!valid_label("\r\nA") && !valid_label("") && !valid_label(std::string(25, 'x')));
    Digest peer{1};
    for (unsigned i = 0; i < ATTEMPTS; ++i) CHECK(!h.request({}, peer, "guest", 101));
    CHECK(!h.request(token->secret, peer, "guest", 101));
    token = h.invite(endpoint, 200);
    auto req = h.request(token->secret, peer, "guest", 201);
    CHECK(req && !h.decide(req->id+1, true, 202));
    CHECK(!h.decide(req->id, false, 202) && !h.request(token->secret, peer, "guest", 203));
    token = h.invite(endpoint, 205);
    req = h.request(token->secret, peer, "guest", 206);
    CHECK(req && !h.decide(req->id, true, 266));
    auto admit = [&](uint8_t who, uint64_t t) -> std::optional<Lease> {
        auto inv = h.invite(endpoint, t);
        if (!inv) return {};
        auto r = h.request(inv->secret, Digest{who}, "same name", t);
        return r ? h.decide(r->id, true, t) : std::nullopt;
    };
    auto a = admit(1, 300);
    CHECK(a && a->port == 1 && !h.allowed(*a));
    CHECK(h.activate(*a, 300) && !h.activate(*a, 301));
    CHECK(!admit(1, 301));
    CHECK(h.disconnect(*a, 302) && !h.allowed(*a) && !h.activate(*a, 303));
    auto b = admit(2, 303);
    CHECK(b && b->port == 2 && h.activate(*b, 303));
    auto c = admit(3, 304);
    CHECK(c && c->port == 3 && h.activate(*c, 304) && !admit(4, 305));
    CHECK(h.transition(H::Seleccion) && h.transition(H::Partida));
    auto again = admit(1, 306);
    CHECK(again && again->port == 1 && again->generation != a->generation && again->session != a->session);
    CHECK(h.activate(*again, 307) && !h.allowed(*a) && !h.invite(endpoint, 308));
    CHECK(h.kick(*b) && !h.allowed(*b) && !admit(4, 309));
    CHECK(h.transition(H::Seleccion) && h.transition(H::Cerrando) && !h.allowed(*again) && !h.allowed(*c));
    h.close();
    CHECK(h.state() == H::Local);
    CHECK(h.transition(H::Iniciando) && h.transition(H::Esperando));
    auto reserved = admit(1, 400);
    CHECK(reserved && h.activate(*reserved, 400) && h.disconnect(*reserved, 401));
    auto next = admit(2, 401 + RESERVE);
    CHECK(next && next->port == reserved->port && next->generation != reserved->generation);
    CHECK(!h.activate(*reserved, 402 + RESERVE));
    h.close();
    CHECK(!h.activate(*next, 402 + RESERVE));
    Guest guest;
    CHECK(!guest.transition(G::Streaming) && guest.transition(G::Solicitando));
    CHECK(guest.transition(G::Aprobado) && guest.transition(G::Streaming));
    CHECK(guest.transition(G::Reconectando) && guest.transition(G::Solicitando));
    CHECK(guest.transition(G::Cerrado) && !guest.transition(G::Streaming));

    // Local loopback HTTP mock server for Firebase RTDB REST tests (never hits real Firebase).
    {
        using namespace bakugan::online_net;
        WSADATA wsa{};
        CHECK(WSAStartup(MAKEWORD(2, 2), &wsa) == 0);
        SOCKET srv = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        CHECK(srv != INVALID_SOCKET);
        sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        addr.sin_port = 0;
        CHECK(bind(srv, reinterpret_cast<sockaddr *>(&addr), sizeof addr) == 0);
        int alen = sizeof addr;
        CHECK(getsockname(srv, reinterpret_cast<sockaddr *>(&addr), &alen) == 0);
        const uint16_t port = ntohs(addr.sin_port);
        CHECK(listen(srv, 8) == 0);

        std::mutex store_mtx;
        std::map<std::string, RoomRecord> store;
        std::atomic<bool> stop_srv{false};
        std::thread srv_thread([&]() {
            while (!stop_srv.load()) {
                fd_set rfds;
                FD_ZERO(&rfds);
                FD_SET(srv, &rfds);
                timeval tv{0, 50000};
                if (select(0, &rfds, nullptr, nullptr, &tv) <= 0) continue;
                SOCKET cli = accept(srv, nullptr, nullptr);
                if (cli == INVALID_SOCKET) continue;
                std::string req;
                char buf[2048];
                DWORD rto = 500;
                setsockopt(cli, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char *>(&rto), sizeof rto);
                size_t content_len = 0, hdr_end = std::string::npos;
                while (true) {
                    int n = recv(cli, buf, sizeof buf, 0);
                    if (n <= 0) break;
                    req.append(buf, size_t(n));
                    if (hdr_end == std::string::npos) {
                        hdr_end = req.find("\r\n\r\n");
                        if (hdr_end != std::string::npos) {
                            size_t cl = req.find("Content-Length:");
                            if (cl == std::string::npos) cl = req.find("content-length:");
                            if (cl != std::string::npos && cl < hdr_end) {
                                content_len = size_t(std::strtoull(req.c_str() + cl + 15, nullptr, 10));
                            }
                        }
                    }
                    if (hdr_end != std::string::npos && req.size() >= hdr_end + 4 + content_len) break;
                }
                std::string method, path, body;
                if (hdr_end != std::string::npos) {
                    size_t sp1 = req.find(' ');
                    size_t sp2 = req.find(' ', sp1 + 1);
                    if (sp1 != std::string::npos && sp2 != std::string::npos) {
                        method = req.substr(0, sp1);
                        path = req.substr(sp1 + 1, sp2 - sp1 - 1);
                    }
                    body = req.substr(hdr_end + 4, content_len);
                }
                std::string resp_body = "null";
                {
                    std::lock_guard<std::mutex> lk(store_mtx);
                    if (path == "/rooms.json" && method == "GET") {
                        if (store.empty()) {
                            resp_body = "null";
                        } else {
                            resp_body = "{";
                            bool first = true;
                            for (const auto &[k, v] : store) {
                                if (!first) resp_body += ",";
                                first = false;
                                resp_body += "\"" + k + "\":" + serialize_room_json(v);
                            }
                            resp_body += "}";
                        }
                    } else if (path.rfind("/rooms/", 0) == 0 && path.size() > 12 &&
                               path.compare(path.size() - 5, 5, ".json") == 0) {
                        std::string id = path.substr(7, path.size() - 12);
                        if (method == "PUT") {
                            RoomRecord rec{};
                            if (parse_room_json(body, rec)) {
                                rec.room_id = id;
                                store[id] = rec;
                                resp_body = serialize_room_json(rec);
                            }
                        } else if (method == "PATCH") {
                            auto it = store.find(id);
                            if (it != store.end()) {
                                RoomRecord patch{};
                                std::string wrapped = "{\"roomId\":\"" + id + "\"," + body.substr(1);
                                if (parse_room_json(wrapped, patch)) {
                                    if (!patch.status.empty()) it->second.status = patch.status;
                                    if (patch.players > 0) it->second.players = patch.players;
                                    if (patch.last_heartbeat > 0) it->second.last_heartbeat = patch.last_heartbeat;
                                }
                                resp_body = serialize_room_json(it->second);
                            }
                        } else if (method == "GET") {
                            auto it = store.find(id);
                            resp_body = (it != store.end()) ? serialize_room_json(it->second) : "null";
                        } else if (method == "DELETE") {
                            store.erase(id);
                            resp_body = "null";
                        }
                    }
                }
                std::string http = "HTTP/1.1 200 OK\r\nContent-Type: application/json\r\n"
                                   "Content-Length: " + std::to_string(resp_body.size()) +
                                   "\r\nConnection: close\r\n\r\n" + resp_body;
                send(cli, http.data(), int(http.size()), 0);
                closesocket(cli);
            }
        });

        FirebaseClient fb("http://127.0.0.1:" + std::to_string(port));
        const int64_t now = 1000000;

        // 1. Register public rooms, a private room, an inactive (>60s) room, and a full (4/4) room.
        RoomRecord pub1{"BAK-AAA1", "public", "selecting", 1, 4, "EU", "BKL1-token-pub1", now - 5};
        RoomRecord pub2{"BAK-AAA2", "public", "selecting", 2, 4, "EU", "BKL1-token-pub2", now - 10};
        RoomRecord priv{"BAK-PRIV", "private", "selecting", 1, 4, "EU", "BKL1-token-priv", now - 3};
        RoomRecord stale{"BAK-OLD1", "public", "selecting", 1, 4, "EU", "BKL1-token-old1", now - 95};
        RoomRecord full{"BAK-FULL", "public", "selecting", 4, 4, "EU", "BKL1-token-full", now - 2};
        int http_code = 0;
        std::string put_err;
        CHECK(fb.put_room(pub1, &put_err, &http_code) && http_code == 200);
        CHECK(fb.put_room(pub2));
        CHECK(fb.put_room(priv));
        CHECK(fb.put_room(stale));
        CHECK(fb.put_room(full));

        // 2. Public filter hides private, inactive (>60s), and full rooms.
        std::vector<RoomRecord> all;
        CHECK(fb.list_rooms(all));
        auto filtered = filter_public_rooms(all, now);
        CHECK(filtered.size() == 2);

        // 3. Private room lookup by roomId still succeeds.
        RoomRecord got_priv{};
        CHECK(fb.get_room("BAK-PRIV", got_priv) && got_priv.invite_token == "BKL1-token-priv");

        // 4. Transition selecting -> in_battle -> selecting (rematch).
        CHECK(fb.patch_room_state("BAK-AAA1", "in_battle", 2, now));
        RoomRecord got1{};
        CHECK(fb.get_room("BAK-AAA1", got1) && got1.status == "in_battle" && got1.players == 2);
        CHECK(fb.list_rooms(all));
        auto qm_busy = pick_quick_match_room(all, now, 12345ULL);
        CHECK(qm_busy && qm_busy->room_id == "BAK-AAA2"); // skips in_battle room

        // Rematch: back to selecting -> Quick Match can pick both BAK-AAA1 and BAK-AAA2 randomly.
        CHECK(fb.patch_room_state("BAK-AAA1", "selecting", 2, now));
        CHECK(fb.list_rooms(all));
        bool saw1 = false, saw2 = false;
        for (uint64_t seed = 1; seed <= 32; ++seed) {
            auto pick = pick_quick_match_room(all, now, seed);
            CHECK(pick.has_value());
            if (pick->room_id == "BAK-AAA1") saw1 = true;
            if (pick->room_id == "BAK-AAA2") saw2 = true;
        }
        CHECK(saw1 && saw2);

        // 5. Delete room on close.
        CHECK(fb.delete_room("BAK-AAA1"));
        CHECK(!fb.get_room("BAK-AAA1", got1));

        // 6. CGNAT detection sanity check.
        CHECK(is_cgnat_or_private_ipv4("100.64.12.34"));
        CHECK(is_cgnat_or_private_ipv4("192.168.1.1"));
        CHECK(!is_cgnat_or_private_ipv4("8.8.8.8"));

        // 6b. Unified one-time Firewall rule builder & idempotent cache check (zero UAC in test).
        {
            const std::wstring sun_a = L"C:\\Bakugan\\Sunshine\\sunshine.exe";
            const std::wstring sun_b = L"D:\\Other\\Sunshine\\sunshine.exe";
            const std::wstring game_a = L"C:\\Bakugan\\BakuganRecomp.exe";
            const auto cmd = build_unified_firewall_netsh_cmd(sun_a, game_a);
            CHECK(cmd.find(L"localport=49040") != std::wstring::npos);
            CHECK(cmd.find(L"localport=49055,49060,49081") != std::wstring::npos);
            CHECK(cmd.find(L"localport=49069-49071") != std::wstring::npos);
            CHECK(cmd.find(L"program=\"C:\\Bakugan\\Sunshine\\sunshine.exe\"") != std::wstring::npos);
            CHECK(cmd.find(L"program=\"C:\\Bakugan\\BakuganRecomp.exe\"") != std::wstring::npos);

            const auto fw_dir = std::filesystem::temp_directory_path() / L"bakugan_fw_test_cache";
            std::error_code ec;
            std::filesystem::remove_all(fw_dir, ec);

            // Missing rules + no cache -> single consolidated command needed.
            auto p1 = plan_unified_firewall_setup(fw_dir.wstring(), sun_a, false, true);
            CHECK(!p1.already_configured && !p1.command_line.empty());

            // Rules already present -> 0 prompts (already_configured=true, empty command) & cached.
            auto p2 = plan_unified_firewall_setup(fw_dir.wstring(), sun_a, true, true);
            CHECK(p2.already_configured && p2.command_line.empty());
            CHECK(firewall_cache_matches(fw_dir.wstring(), sun_a));

            // Subsequent session with same sunshine.exe path -> 0 prompts via cache.
            auto p3 = plan_unified_firewall_setup(fw_dir.wstring(), sun_a, false, true);
            CHECK(p3.already_configured && p3.command_line.empty());

            // Different sunshine.exe path -> cache invalidated, requires one-time update.
            auto p4 = plan_unified_firewall_setup(fw_dir.wstring(), sun_b, false, true);
            CHECK(!p4.already_configured && p4.command_line.find(sun_b) != std::wstring::npos);

            std::filesystem::remove_all(fw_dir, ec);
        }

        // 6c. Optional Online Mod manifest (api_version ABI check) + externalized online_config.ini.
        {
            const auto mod_dir = std::filesystem::temp_directory_path() / L"bakugan_online_mod_test";
            std::error_code ec;
            std::filesystem::remove_all(mod_dir, ec);
            std::filesystem::create_directories(mod_dir / L"runtime" / L"moonbuild" / L"app" / L"release", ec);
            {
                std::ofstream f(mod_dir / L"runtime" / L"moonbuild" / L"app" / L"release" / L"Moonlight.exe");
                f << "stub";
            }
            {
                std::ofstream f(mod_dir / L"mod.json");
                f << "{\"id\":\"online_multiplayer\",\"version\":\"0.9.0-beta\",\"api_version\":1}\n";
            }
            {
                std::ofstream f(mod_dir / L"online_config.ini");
                f << "firebase_url=https://example-test-rtdb.firebaseio.com/\nfirebase_auth=tok123\n";
            }
            _putenv_s("BAKUGAN_FIREBASE_URL", "");
            _putenv_s("BAKUGAN_FIREBASE_AUTH", "");
            _putenv_s("PS3_ONLINE_MOD", "");
            CHECK(!bakugan::online_mod::is_enabled_by_env());
            auto ok_info = bakugan::online_mod::inspect_mod(mod_dir.wstring());
            CHECK(ok_info.installed && ok_info.api_compatible && ok_info.version == "0.9.0-beta");
            CHECK(ok_info.firebase_url == "https://example-test-rtdb.firebaseio.com");
            CHECK(ok_info.firebase_auth == "tok123");

            // Incompatible ABI version must disable mod cleanly.
            {
                std::ofstream f(mod_dir / L"mod.json");
                f << "{\"id\":\"online_multiplayer\",\"version\":\"2.0.0\",\"api_version\":99}\n";
            }
            auto bad_info = bakugan::online_mod::inspect_mod(mod_dir.wstring());
            CHECK(bad_info.installed && !bad_info.api_compatible && bad_info.api_version == 99);
            std::filesystem::remove_all(mod_dir, ec);
        }

        stop_srv = true;
        srv_thread.join();
        closesocket(srv);

        // 7. Offline fallback: unreachable Firebase returns false cleanly without hanging,
        // while direct BKL1-... invitation parsing remains unaffected.
        std::string off_err;
        CHECK(!fb.list_rooms(all, &off_err));
        WSACleanup();
    }

    puts("OnlineLobbyTest OK");
}
