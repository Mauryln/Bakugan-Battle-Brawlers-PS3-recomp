#include "extra_players.h"
#include <bit>
#include <cassert>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include <map>

// Exercise the PAL hooks with isolated records, guarding the original actors.
#define PPU_THREAD_LOCAL thread_local
extern "C" {
thread_local void (*g_trampoline_fn)(void*) = nullptr;
}
struct ppu_context { uint64_t gpr[32]{}, lr{}; double fpr[32]{}; };
constexpr uint32_t kModuleToc = 0x6bf858;
static uint8_t memory[0x700000];
static unsigned originals;
static std::vector<unsigned> requests;
static bool valid_guest_ptr(uint32_t x) { return x >= 0x10000 && x < sizeof memory; }
static uint8_t vm_read8(unsigned x) { return memory[x]; }
static void vm_write8(unsigned x, uint8_t v) { memory[x] = v; }
static void vm_write16(unsigned x, uint16_t v) { memory[x] = v >> 8; memory[x+1] = v; }
static void vm_write32(unsigned x, uint32_t v) { vm_write16(x, v >> 16); vm_write16(x+2, v); }
static void vm_write64(unsigned x, uint64_t v) { vm_write32(x, v >> 32); vm_write32(x+4, v); }
static unsigned vm_read32(unsigned x) {
    return (uint32_t(memory[x]) << 24) | (memory[x+1] << 16) | (memory[x+2] << 8) | memory[x+3];
}
static unsigned cellGcm_flip_request_count() { return 7; }
static void func_001B49D4(ppu_context* c) {
    assert(vm_read8(c->gpr[3] + 0x48 + 2*c->gpr[5]));
    vm_write8(c->gpr[3] + 0x21 + c->gpr[4]*10, c->gpr[5]);
    c->gpr[3] = 1;
}
static void func_001AE0F4(ppu_context*) {}
static void func_000576C0(ppu_context*) { ++originals; }
static void func_00278910(ppu_context* c) { requests.push_back(vm_read32(c->gpr[4]) >> 16); }
static void func_00059694(ppu_context*) {}
static void func_00034838(ppu_context*) {}
static void func_0004D508(ppu_context*) {}
#include "extra_players_hooks.inc"
static unsigned vm_read16(unsigned x) { return vm_read32(x) >> 16; }
static void func_002B5F90(ppu_context* c) { c->gpr[3] = 0; }
static void func_0040B3B8(ppu_context* c) { c->gpr[3] = vm_read32(c->gpr[3] + 0x48); }
static unsigned draws, stock_frames;
static void func_00482D60(ppu_context*) { ++stock_frames; }
static void func_0047FC98(ppu_context*) {}
static unsigned ppu_guest_call_ct(unsigned fn, unsigned, unsigned, unsigned, int, int, int, int, int, int) {
    if (fn == 0x2BCF28) ++draws;
    return 1;
}
#include "extra_players_cursor.inc"
static auto* vm_base = memory;
static std::string label;
static void func_0048423C(ppu_context*) { ++stock_frames; }
static void func_00483B00(ppu_context*) { ++stock_frames; }
static void func_002A3958(ppu_context* c) {
    label.clear();
    for (unsigned i = 0; i < 6; ++i) {
        const auto ch = vm_read16(unsigned(c->gpr[4]) + 2*i);
        if (!ch) break;
        label.push_back(char(ch));
    }
}
#include "extra_players_panel.inc"

namespace bakugan {
constexpr unsigned port_va(unsigned va) { return va; }
namespace online_ui {
static unsigned notifications;
static void notify_chara_select(unsigned) { ++notifications; }
}
namespace ui {
constexpr int patch_main_16_gtf_override = 1, patch_extra_hud = 2;
}
}
static int texture_hook;
static void rsx_d3d12_backend_set_ui_tex_override(int hook) { texture_hook = hook; }
using Hook = void (*)(ppu_context*);
static std::map<unsigned, Hook> hooks;
static void ppu_register_function(unsigned va, Hook hook) { assert(hooks.emplace(va, hook).second); }
static void main_menu_task_update(ppu_context*) {}
static void main_menu_dispatch_guard(ppu_context*) {}
static void func_00194D6C(ppu_context*) {}
static void func_001B6674(ppu_context*) {}
#include "extra_players_selector.inc"

int main()
{
    using namespace bakugan::extras;
    ppu_context c;
    c.gpr[1] = 0x50000;
    c.gpr[2] = kModuleToc;
    constexpr unsigned menu = 0x10000;
    vm_write32(menu + 0x14, 3);
    for (unsigned p = 0; p < 4; ++p) {
        vm_write8(menu + 0x24 + p*10, p);
        vm_write8(menu + 0x21 + p*10, p < 2 ? 16 : (p == 2 ? 7 : 10));
    }
    assert(extra_deck(menu, 0, Alice) == 5 && extra_deck(menu, 1, HalG) == 15);
    vm_write8(menu + 0x48 + 2*14, 1);
    assert(hit_tile(1067, 439) == Alice && hit_tile(1055, 520) == HalG);
    assert(!hit_tile(990, 473) && !hit_tile(1020, 433) && !hit_tile(1098, 600));
    // PC input registers before the archive is mounted. Exercise local-only
    // selection through the registered task, not by calling extra_select.
    install_selector_hooks(false, false);
    assert(hooks.empty());
    for (bool players : {false, true}) {
        install_selector_hooks(true, players);
        assert(hooks.contains(0x1B6674) && hooks.contains(0x192830));
        assert(hooks.contains(0x2B5F90) == players && texture_hook == 1);
        hooks.clear();
    }
    install_selector_hooks(false, true);
    assert(!hooks.contains(0x192830) && texture_hook == 2);
    enabled = true;
    vm_write32(menu, 0x689D08);
    c.gpr[3] = menu;
    hooks.at(0x1B6674)(&c);
    assert(selector == menu && available && !bakugan::online_ui::notifications);
    const unsigned cursor = menu + 0xA4;
    vm_write32(cursor + 4, 0x60B49C);
    vm_write32(cursor + 0x10, 5);
    auto move = [&](unsigned keys, unsigned row, unsigned id) {
        c.gpr[3] = cursor;
        c.gpr[4] = keys;
        hooks.at(0x2B5F90)(&c);
        assert(column[0] == row && vm_read32(cursor + 0x10) == id);
    };
    move(0x8000, Alice, 5);
    move(0x2000, HalG, 15);
    move(0x8000, Base, 17);
    move(0x4000, HalG, 15);
    move(0x1000, Alice, 5);
    auto candidate = [&](unsigned player, unsigned actor, bool confirm) {
        assert(extra_display(menu + 0x20, player) == actor);
        constexpr unsigned item = 0x31000, list = 0x32000, work = 0x33000;
        vm_write32(list + 12, list + 0x100);
        vm_write32(list + 0x104, list + 0x200);
        vm_write32(list + 0x200, work);
        vm_write32(work + 12, menu + 0x20);
        vm_write8(work + 8, 2);
        vm_write32(item + 0xDC, player);
        vm_write32(item + 0x24, item + 0x200);
        vm_write32(item + 0x204, item + 0x300);
        vm_write32(item + 0x208, item + 0x360);
        vm_write16(item + 0x32C, 54);
        c.gpr[3] = item;
        c.gpr[4] = list;
        draws = 0;
        extra_frame(&c);
        assert(draws == 1 && !stock_frames && vm_read8(item + 0x32F) == 17 + actor);
        constexpr unsigned panel = 0x34000;
        vm_write8(work + 0x11, player);
        c.gpr[3] = panel;
        extra_panel<true>(&c);
        assert(std::bit_cast<float>(vm_read32(panel + 0x18)) == float(17 + actor));
        c.gpr[3] = panel;
        extra_panel<false>(&c);
        assert(label == (actor == Alice ? "ALICE" : "HAL-G"));
        c.lr = 0x1B5934;
        c.gpr[22] = player;
        c.gpr[3] = menu + 0x6C;
        hooks.at(0x40B3B8)(&c);
        const auto team = c.gpr[3];
        assert(team == (actor == Alice ? 5 : 15));
        if (confirm) {
            c.gpr[3] = menu;
            c.gpr[4] = player;
            c.gpr[5] = team;
            func_001B49D4(&c);
            vm_write8(menu + 0x25 + player*10, 1);
            vm_write8(menu + 0x24 + player*10, 255);
            if (!player) vm_write8(menu + 0x2E, 0);
        }
        extra_finish(menu);
        assert(!vm_read8(menu + 0x48 + 2*team));
        assert(selected[player] == (confirm ? actor : Base));
        extra_select(&c, menu);
    };
    candidate(0, Alice, false);
    move(0x4000, Base, 5);
    assert(extra_display(menu + 0x20, 0) == Base);
    move(0x8000, Alice, 5);
    candidate(0, Alice, true);
    assert(!column[0] && extra_display(menu + 0x20, 1) == Base);
    move(0x8000, Alice, 5);
    move(0x2000, HalG, 15);
    candidate(1, HalG, true);
    assert(selected[0] == Alice && selected[1] == HalG);
    extra_select(&c, menu);
    assert(vm_read8(menu + 0x21) == 5 && vm_read8(menu + 0x2B) == 15);
    assert(extra_deck(menu, 2, Alice) == 16 && extra_deck(menu, 3, HalG) == 16);
    constexpr unsigned arena = 0x80000, hand = 0x90000, table = 0xA0000;
    const auto p2 = arena + 0x1B70 + 0xA0;
    vm_write8(arena + 0x22BD, 2);
    vm_write32(arena + 0x1B54, table);
    vm_write32(arena + 0x1B58, table + 120);
    vm_write8(p2 + 0x91, 15);
    vm_write32(p2 + 4, hand);
    vm_write32(p2 + 8, hand + 3);
    for (unsigned i = 0; i < 3; ++i) vm_write8(hand+i, 3+i);
    constexpr unsigned portraits = 0xB0000, icons = 0xC0000;
    vm_write32(portraits+8, icons);
    vm_write32(portraits+12, icons + 6*24);
    // Portrait rows use deck order even if the hand references other IDs.
    for (unsigned i = 0; i < 3; ++i) vm_write32(icons+24*i+20, 15);
    vm_write32(table+100, 50);
    vm_write32(icons+48, 50);
    vm_write32(icons+120, 50);
    vm_write8(arena+0x22C3, 3);
    c.lr = 0xBFBF8;
    c.gpr[29] = arena;
    c.gpr[3] = portraits;
    extra_portrait_load(&c);
    assert(vm_read32(table+100) == 50);
    vm_write32(0x5FB2A0, 470);
    vm_write8(0x5FB2A4, 40);
    extra_portrait_load(&c);
    assert(ventus && vm_read32(icons+48) == 66 && vm_read32(icons+52) == 4);
    assert(vm_read16(icons+56) == 470 && vm_read32(icons+68) == 15);
    assert(vm_read32(icons+120) == 50);
    assert(vm_read32(icons+96) == 0);
    wind_pack = false;
    assert(vm_read32(table+100) == 66 && vm_read32(table+104) == 4);
    assert(vm_read16(table+108) == 470 && vm_read8(table+111) == 40);
    assert(vm_read32(table+80) == 0 && vm_read32(table+60) == 0);
    auto camera = [&](unsigned id) {
        c.gpr[4] = id;
        extra_camera_load(&c);
        return c.gpr[4];
    };
    assert(camera(1997) == 2006 && camera(1714) == 1840);
    for (unsigned m = 0; m < 33; ++m)
        if (m == 2 || (m >= 9 && m <= 21) || m == 23 || m == 24 || m >= 28)
            jewls_moves |= uint64_t(1) << m;
    constexpr unsigned alice_shots[] = {
        1834, 1821, 1822, 1823, 1824, 1825, 1826, 1827, 1828, 1829, 1830,
        1831, 1832, 1833, 1949, 1950, 1951, 1952, 1953, 1988, 2005, 2022
    };
    for (unsigned i = 0; i < 14; ++i) {
        assert(camera(1708+i) == alice_shots[i]);
        assert(camera(1848+i) == 1736+i);
    }
    for (unsigned i = 0; i < 5; ++i) {
        assert(camera(1909+i) == alice_shots[14+i]);
        assert(camera(1959+i) == 1919+i);
    }
    assert(camera(1979) == alice_shots[19] && camera(1997) == alice_shots[20]);
    assert(camera(2014) == alice_shots[21] && camera(1914) == 1914);
    assert(camera(1989) == 1981 && camera(2007) == 1999 && camera(2024) == 2016);
    assert(camera(1638) == 1638 && camera(1834) == 1834 && camera(1736) == 1736);
    wind_pack = true;
    for (unsigned i = 0; i < 14; ++i) assert(camera(1848+i) == camera_base+i);
    for (unsigned i = 0; i < 5; ++i) assert(camera(1959+i) == camera_base+14+i);
    assert(camera(1989) == camera_base+19 && camera(2007) == camera_base+20);
    assert(camera(2024) == camera_base+21 && camera(1736) == 1736);
    // The frame animation can finish while the deck remains assigned.
    vm_write8(menu + 0x25, 0);
    vm_write8(menu + 0x2F, 0);
    extra_select(&c, menu);
    assert(extra_display(menu + 0x20, 0) == Alice);
    assert(extra_display(menu + 0x20, 1) == HalG);
    vm_write32(menu + 0x14, 4);
    extra_select(&c, menu);
    assert(selected[0] == Alice && selected[1] == HalG);
    assert(vm_read8(menu + 0x35) == 7 && vm_read8(menu + 0x3F) == 10);
    for (unsigned p = 0; p < 4; ++p) {
        const unsigned obj = 0x20000 + p*0x1000;
        c.gpr[24] = p;
        c.gpr[3] = obj;
        c.gpr[5] = UINT32_MAX;
        c.lr = 0xBFDE8;
        extra_player_load(&c);
        c.gpr[3] = obj;
        vm_write32(obj + 0x94, 2);
        vm_write8(obj + 0x57D, 2);
        for (unsigned m = 0; m < 33; ++m) {
            const auto id = (p%2 ? 3045 : 3274) + m;
            vm_write32(obj + 0x574, m);
            vm_write32(obj + 0x578, p < 2 && m == 1 ? 2820 : id);
            extra_motion_poll(&c);
            assert(vm_read32(obj + 0x578) == (p < 2 ? (p ? 5592 : 5626) + m : id));
        }
        if (p < 2) assert(vm_read32(obj + 0xB0) == (p ? 7 : 14));
    }
    assert((requests == std::vector<unsigned>{5625, 962, 5558, 956}));
    assert(originals == 2);
    vm_write32(menu + 0x14, 3);
    vm_write8(menu + 0x21, 16);
    vm_write8(menu + 0x24, 0);
    extra_select(&c, menu);
    assert(selected[0] == Base && selected[1] == HalG);
    request = Alice;
    extra_select(&c, menu);
    assert(selected[0] == Alice && !vm_read8(menu + 0x48 + 2*5));
    vm_write32(menu, 0x688DC0);
    c.gpr[3] = menu;
    hooks.at(0x194D6C)(&c);
    assert(!selector && !available);
    assert(selected[0] == Base && !owners[1]);
    assert(camera(1708) == 1708 && camera(1848) == 1848);
    puts("Four-player routing OK");
}
