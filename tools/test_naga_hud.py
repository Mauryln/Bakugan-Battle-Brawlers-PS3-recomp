"""Exercise the real HUD wrappers against a small PAL guest-memory fixture."""
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
PREFIX = r"""
#include <array>
#include <bit>
#include <cassert>
#include <cstdio>
#include <cstdint>
#include <vector>
#include <unordered_map>

struct ppu_context {
    uint64_t gpr[32]{};
    double fpr[32]{};
    uint64_t lr{};
};
static constexpr uint32_t kModuleToc = 0x6BF858;
static std::array<uint8_t, 64> s_naga_gained_attr;
static std::unordered_map<uint32_t, uint32_t> mem;
static bool valid_guest_ptr(uint32_t p) { return p >= 0x10000 && p < 0x40000000; }
static uint32_t vm_read32(uint32_t p) { return mem[p]; }
static uint16_t vm_read16(uint32_t p) { return uint16_t(mem[p]); }
static uint8_t vm_read8(uint32_t p) { return uint8_t(mem[p]); }
static void vm_write32(uint32_t p, uint32_t x) { mem[p] = x; }
static std::vector<float> draws, offsets;
void func_0009575C_orig(ppu_context* ctx) { ctx->gpr[3] = 1 << 4; }
void func_0003242C_orig(ppu_context*) {}
void func_000AFC88_orig(ppu_context*) {}
void func_002BBAE8_orig(ppu_context* ctx) { draws.push_back(float(ctx->fpr[1])); }
void func_002BCF28_orig(ppu_context* ctx) {
    uint32_t p = uint32_t(ctx->gpr[3]);
    draws.push_back(std::bit_cast<float>(mem[p+0x18]));
    offsets.push_back(std::bit_cast<float>(mem[p+0x60]));
    offsets.push_back(std::bit_cast<float>(mem[p+0x64]));
    offsets.push_back(std::bit_cast<float>(mem[p+0x30]));
    mem[p+0x14] = 3;
    ctx->gpr[3] = 0;
}
"""
CASES = r"""
int main() {
    constexpr uint32_t icon=0x10000, list=0x20000, work=0x30000, hud=0x40000;
    constexpr uint32_t app=0x50000, table=0x60000, a=0x70000, b=0x80000;
    constexpr uint32_t stand=0xaa6cc, gate=0xa36a4, battle=0xa4140;
    mem[kModuleToc-0x59f0]=0x6e7280;
    mem[0x6e7280]=app;
    mem[kModuleToc-0x28b0]=0x6e75b4;
    mem[0x6e75b4]=hud;
    mem[list+12]=list+128;
    mem[list+132]=list+256;
    mem[app+0x1b74]=table;
    mem[table+60]=66;
    mem[table+80]=6;
    mem[app+0x2184]=a;
    mem[app+0x2194]=b;
    mem[a+0x18]=3;
    mem[b+0x18]=4;
    mem[a+0x19]=1;
    mem[b+0x19]=0;
    mem[work+9]=3;
    mem[work+10]=4;
    s_naga_gained_attr.fill(255);
    auto draw = [&](uint32_t lr, uint32_t record, float frame, std::vector<float> expected) {
        draws.clear();
        offsets.clear();
        ppu_context ctx{};
        ctx.gpr[2]=kModuleToc;
        ctx.gpr[3]=icon;
        ctx.gpr[4]=list;
        ctx.lr=lr;
        const uint32_t group = lr==0x3fb698 ? 27 : lr==stand ? 0x3a : record==hud+0x7a4 ? 11 : 10;
        mem[icon+10]=group;
        mem[list+256+group*4]=record;
        mem[icon+0x18]=std::bit_cast<uint32_t>(frame);
        mem[icon+0x14]=9;
        mem[icon+0x30]=std::bit_cast<uint32_t>(1.f);
        mem[icon+0x60]=std::bit_cast<uint32_t>(210.f);
        mem[icon+0x64]=std::bit_cast<uint32_t>(528.f);
        func_002BCF28(&ctx);
        assert(mem[icon+0x60]==std::bit_cast<uint32_t>(210.f));
        assert(mem[icon+0x64]==std::bit_cast<uint32_t>(528.f));
        if (draws.size()==2) {
            const float x = lr==0x3fb698 ? 183.f : 219.f;
            assert((offsets==std::vector<float>{x,520,0.6f,202,536,0.6f}));
        }
        assert(draws==expected);
        assert(mem[icon+0x30]==std::bit_cast<uint32_t>(1.f));
        assert(mem[icon+0x18]==std::bit_cast<uint32_t>(frame));
        if (draws.size()==2) assert(mem[icon+0x14]==9);
    };
    draw(stand,work,4,{4});
    s_naga_gained_attr[3]=0;
    draw(stand,work,4,{0,4});
    mem[icon+0xdc]=1;
    draw(stand,work,4,{4});
    ppu_context ctx{};
    ctx.gpr[2]=kModuleToc;
    ctx.gpr[15]=app+32;
    ctx.gpr[16]=60;
    ctx.gpr[7]=13;
    ctx.gpr[8]=0x90000;
    ctx.lr=0xbbdf0;
    ctx.fpr[1]=4;
    draws.clear();
    func_002BBAE8(&ctx);
    assert((draws==std::vector<float>{0,4}));
    func_0009575C(&ctx);
    assert(ctx.gpr[3]==17);
    for (auto type : {gate,battle}) {
        draw(type,hud+0x7a4,0,{0,4});
        draw(type,hud+0x780,4,{4});
        draw(type,work,4,{4});
    }
    // The actual portrait uses a separate copy, keyed by panel, not G-Power.
    auto bind = [&](uint32_t lr, uint32_t panel, uint32_t id) {
        ctx.lr=lr;
        ctx.gpr[3]=panel;
        ctx.gpr[4]=id;
        func_0003242C(&ctx);
        mem[panel+0x24]=mem[table+20*id];
    };
    constexpr uint32_t portrait=0x3fb698, left=hud+0x8b0, right=hud+0x904;
    mem[icon+0xd8]=7;
    mem[icon+0x11c]=right;
    bind(0xb76a0,right,3);
    for (int attr=0; attr<6; ++attr) {
        s_naga_gained_attr[3]=attr;
        if (attr==4)
            draw(portrait,work,4,{4});
        else
            draw(portrait,work,4,{float(attr),4});
    }
    bind(0xb785c,left,4);
    bind(0xb7878,right,3);
    s_naga_gained_attr[3]=1;
    draw(portrait,work,4,{1,4});
    draw(0x3fbb60,work,4,{4});
    mem[icon+0x11c]=left;
    draw(portrait,work,1,{1});
    bind(0xb74d8,left+168,3);
    bind(0xb74f4,right+168,4);
    mem[icon+0x11c]=left+168;
    draw(portrait,work,4,{1,4});
    mem[icon+0x11c]=right+168;
    draw(portrait,work,1,{1});
    // Second landing: Aquos opponent on the left, Naga on the right.
    // The native frame may be either the original Darkus or the chosen Aquos.
    mem[work+9]=4;
    mem[work+10]=3;
    s_naga_gained_attr[3]=1;
    mem[icon+0xdc]=0;
    draw(stand,work,1,{1});
    mem[icon+0xdc]=1;
    draw(stand,work,4,{1,4});
    draw(stand,work,1,{1,4});
    draw(battle,hud+0x780,1,{1});
    draw(battle,hud+0x7a4,1,{1,4});
    draw(0xa4274,hud+0x7a4,1,{1}); // G-Power digit
    // The minigame has already translated the HUD side into a battle slot.
    constexpr uint32_t minigame=0x15a968;
    for (int attr=0; attr<6; ++attr) {
        s_naga_gained_attr[3]=attr;
        mem[icon+0x104]=0;
        if (attr==4)
            draw(minigame,work,4,{4});
        else
            draw(minigame,work,float(attr),{float(attr),4});
        mem[icon+0x104]=1;
        draw(minigame,work,float(attr),{float(attr)});
    }
    s_naga_gained_attr[3]=0;
    mem[a+0x19]=0;
    mem[b+0x19]=1;
    mem[table+80]=66;
    s_naga_gained_attr[4]=2;
    draw(minigame,work,2,{2,4});
    mem[icon+0x104]=0;
    draw(minigame,work,0,{0,4});
    mem[icon+0x108]=1;
    draw(minigame,work,0,{0});
    mem[icon+0x108]=0;
    mem[icon+0x104]=2;
    draw(minigame,work,0,{0});
    draw(battle,hud+0x780,0,{0,4});
    draw(battle,hud+0x7a4,2,{2,4});
    s_naga_gained_attr[3]=4;
    draw(battle,hud+0x780,4,{4});
    s_naga_gained_attr[3]=255;
    draw(battle,hud+0x780,4,{4});
    draw(0x68eb48,work,4,{4});
}
"""


def main():
    source = (ROOT / "bakugan-recomp/stubs.cpp").read_text(encoding="utf-8")
    first = source.index("static uint8_t naga_gained_attr_for_battle_slot(")
    last = source.index("/* Battle attack sequence", first)
    with tempfile.TemporaryDirectory() as work:
        test = Path(work) / "hud.cpp"
        test.write_text(PREFIX + source[first:last] + CASES, encoding="utf-8")
        subprocess.run(["clang-cl", "/std:c++20", "/EHsc", "/nologo", test.name],
                       cwd=work, check=True)
        subprocess.run([str(test.with_suffix(".exe"))], cwd=work, check=True)
    print("PASS: landing portraits, icon offsets, STAND, tray, Gate, battle, reversed sides, two Nagas, single attributes")


if __name__ == "__main__":
    main()
