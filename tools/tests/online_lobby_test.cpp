#include "../../bakugan-recomp/online_lobby.h"
#include <cstdio>
#include <string_view>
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
    puts("OnlineLobbyTest OK");
}
