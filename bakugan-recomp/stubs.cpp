/*
 * ps3recomp game project -- game-specific hooks and overrides.
 *
 * main.cpp is the runner and is game-agnostic. This file is where a port puts
 * everything that is not: the PRX loading hook it must answer, overrides for
 * firmware functions the HLE library gets wrong for this title, and patches
 * over recompiled code.
 *
 * It starts out as the empty version of all of that, which is what a game with
 * no lifted PRX and no overrides needs.
 */

#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <chrono>
#include <cstdio>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <cstdlib>
#include <cmath>
#include <mutex>
#include <unordered_map>
#include "ppu_recomp.h"
#include "cutscene_pacing.h"
#include "arena_effects.h"
#include "port_region.h"
#ifdef BAKUGAN_LAN_BUILD
#include "bakugan_ui_assets.h"
#include "online_overlay.h"
#include "rsx_d3d12_backend.h"
#endif
#include "cellPad.h"
#include "input_bridge.h"
#include "input_context.h"
#include "portrait_patch.h"
#include "store_patch.h"

/* BLUS30356 moved every function after the recompiled 0x2B412C function down
 * by 0x70 bytes, so the US lift names them func_<US VA>. Alias the EU names
 * used by the hooks below; docs/NTSCU_BLUS30356.md has the verified map. */
#if BAKUGAN_REGION_IS_NTSCU
#  define func_002E3930 func_002E38C0
#  define func_002EFB10 func_002EFAA0
#  define func_003FED28 func_003FECB8
#  define func_0040FF88 func_0040FF18
#  define func_004439C8 func_00443958
#  define func_0047F2B4 func_0047F244
#  define func_004FFDB0 func_004FFD40
#endif

extern "C" void ppu_register_function(uint64_t, void (*)(ppu_context*));
extern "C" void ps3_hle_register_ctx(uint32_t, const char*, void (*)(ppu_context*));
extern "C" unsigned cellGcm_flip_request_count();
extern "C" int rsx_d3d12_backend_video_active(void);
extern "C" uint32_t rsx_d3d12_backend_render_scale(void);
#if defined(_WIN32) && !BAKUGAN_REGION_IS_NTSCU
extern "C" void rsx_d3d12_backend_set_shadow_gap_repair(uint32_t zeta, int (*active)(void));
#endif
extern "C" uint64_t ppu_guest_call(uint32_t, uint64_t, uint64_t, uint64_t, uint64_t,
                                  uint64_t, uint64_t, uint64_t, uint64_t);
extern "C" uint64_t ppu_guest_call_ct(uint32_t, uint32_t, uint64_t, uint64_t, uint64_t, uint64_t,
                                     uint64_t, uint64_t, uint64_t, uint64_t);

static void trace_pad_report(ppu_context* ctx)
{
    const auto port = static_cast<u32>(ctx->gpr[3]);
    const auto data = static_cast<u32>(ctx->gpr[4]);
    const auto result = cellPadGetData(port, reinterpret_cast<CellPadData*>(static_cast<uintptr_t>(data)));
    ctx->gpr[3] = static_cast<int64_t>(result);
    if (result != CELL_OK || !data || port >= CELL_PAD_MAX_PORT_NUM)
        return;

    const u32 len = vm_read32(data + offsetof(CellPadData, len));
    const u16 buttons = vm_read16(data + offsetof(CellPadData, button) + CELL_PAD_BTN_OFFSET_DIGITAL1 * sizeof(u16)) &
                        (CELL_PAD_CTRL_START | CELL_PAD_CTRL_SELECT);
    static thread_local u16 previous[CELL_PAD_MAX_PORT_NUM][2]{};
    auto& last = previous[port][len != 0];
    if (last != buttons) {
        last = buttons;
        fprintf(stderr, "[PAUSE PAD] flip=%u port=%u len=%u buttons=%#x\n",
                cellGcm_flip_request_count(), port, len, static_cast<unsigned>(buttons));
    }
}

static int pause_trace_on()
{
    static int on = -1;
    if (on < 0) on = getenv("BAKUGAN_PAUSE_TRACE") ? 1 : 0;
    return on;
}

/* Last state of App::Game::CPauseTask: 0 is the one-shot init, 1 the closed
 * state that polls Start, 2+ the opening/open menu. Start handling only runs
 * while the menu is closed, so the extra bits cannot toggle an already-open
 * menu. The flag starts false so the very first press is covered even before
 * the pause task has ever been observed. */
static volatile bool pause_menu_open = false;

/* CPauseTask requires held AND pressed to be exactly 0x800 in the same poll.
 * The pad update clears pressed on its next run, so keeping only pressed alive
 * for one update still loses a tap whenever the poll lands after the release
 * (held is already 0). Arm this pending edge on the real press and inject both
 * bits right before the pause task polls; the task consumes it or it expires. */
struct PauseStartLatch {
    u32 pad = 0;
    u32 until_flip = 0;
    bool pending = false;
};
static PauseStartLatch pause_start;

static void enter_context(player::GameInputContext context);

/* CPauseTask (func_00114CB4, state 0) opens only when both pad queries return
 * 0x800: held (func_002A65C8 -> pad+0x10) and pressed (func_002A78B8 ->
 * pad+0x14). The pad update writes pressed for a single update, so the pause
 * task can read the pad object after that update and miss it. Arm the pending
 * pair above and keep pressed for one extra update; no other button or field
 * is touched. */
static void pad_update_start_pressed(ppu_context* ctx)
{
    const auto pad = static_cast<u32>(ctx->gpr[3]);
    static unsigned latch[CELL_PAD_MAX_PORT_NUM]{};
    const unsigned slot = static_cast<unsigned>(vm_read32(pad + 4)) % CELL_PAD_MAX_PORT_NUM;

    const u32 previous = vm_read32(pad + 0x0c);
    func_002E3930(ctx);
    const u32 held = vm_read32(pad + 0x0c);
    const u32 pressed = vm_read32(pad + 0x14);
    const u32 flip = cellGcm_flip_request_count();

    if ((pressed & 0x800) && !pause_menu_open) {
        pause_start.pad = pad;
        pause_start.until_flip = flip + 10; /* ~330 ms at 30 FPS */
        pause_start.pending = true;
    }
    if ((pressed & 0x800) && !pause_menu_open)
        latch[slot] = 2;
    if (latch[slot] && !pause_menu_open) {
        vm_write32(pad + 0x14, pressed | 0x800);
        latch[slot]--;
    }

    if (!pause_trace_on())
        return;

    /* Invocation proof: the xref-based hook only fires if the guest dispatches
     * this method through the function table. */
    static unsigned calls;
    if (calls < 3 || (calls % 600) == 0)
        fprintf(stderr, "[PAUSE GUEST] flip=%u call=%u slot=%u len=%u d1=%#x\n",
                cellGcm_flip_request_count(), calls, vm_read32(pad + 0x04),
                vm_read32(pad + 0x1ac), vm_read16(pad + 0x1b4));
    calls++;

    constexpr u32 pause_buttons = 0xc00;
    if ((previous ^ held) & pause_buttons)
        fprintf(stderr, "[PAUSE GUEST] flip=%u slot=%u held=%#x pressed=%#x released=%#x repeat=%#x\n",
                cellGcm_flip_request_count(), vm_read32(pad + 0x04), held & pause_buttons,
                pressed & pause_buttons, vm_read32(pad + 0x18) & pause_buttons,
                vm_read32(pad + 0x1c) & pause_buttons);

    if (pressed & 0x800) {
        const u32 toc = static_cast<u32>(ctx->gpr[2]);
        const u32 obj = vm_read32(vm_read32(toc - 0x3810));
        if (obj) {
            const u32 vt = vm_read32(obj);
            const u32 opd1 = vm_read32(vt + 0x20);
            const u32 opd2 = vm_read32(vt + 0x24);
            const u32 app = vm_read32(vm_read32(toc - 0x3814));
            const u8 count = vm_read8(app + 0x22dd);
            const u32 entry0 = app + 0x1b90;
            const u8 conn0 = vm_read8(entry0 + 0x9c);
            const u8 port0 = vm_read8(entry0 + 0x97);
            const auto a = ppu_guest_call(opd1, obj, 0, 0, 0, 0, 0, 0, 0);
            const auto b = ppu_guest_call(opd2, obj, 0, 0, 0, 0, 0, 0, 0);
            fprintf(stderr, "[PAUSE INPUT] flip=%u obj=%08X vt=%08X opd=%08X/%08X players=%u p0conn=%u p0port=%u a=%#llx b=%#llx\n",
                    cellGcm_flip_request_count(), obj, vt, opd1, opd2, count, conn0, port0,
                    static_cast<unsigned long long>(a), static_cast<unsigned long long>(b));
        }
    }
}

/* func_00114CB4 is the first virtual method of App::Game::CPauseTask (vtable
 * 0x686078 -> OPD 0x69C150 -> 0x00114CB4). It runs only while the pause menu
 * task is alive, so an update after a Start edge proves the menu was really
 * created -- independently of whether its frames become visible. */
static void trace_pause_task(ppu_context* ctx)
{
    static u32 last_flip = ~0u;
    static u32 last_state = ~0u;
    const u32 flip = cellGcm_flip_request_count();
    const auto self = static_cast<u32>(ctx->gpr[3]);
    const u32 state = vm_read32(self + 0x14);
    const bool was_open = state >= 2;
    pause_menu_open = was_open;

    /* The pad update only writes pressed for the update that contains the
     * physical edge. Re-inject the Start pair for the pending tap right before
     * the poll, so a poll that arrives after the release still sees held and
     * pressed together. Write exactly 0x800: CPauseTask compares held for
     * equality, and the pad update mirrors the right stick (and therefore the
     * Sixaxis tilt) into the analog-direction bits of held, which otherwise
     * blocks the menu whenever the controller is moving. */
    if (pause_start.pending) {
        if (state <= 1 && static_cast<int32_t>(flip - pause_start.until_flip) <= 0) {
            const u32 pad = pause_start.pad;
            vm_write32(pad + 0x10, 0x800);
            vm_write32(pad + 0x14, 0x800);
        } else {
            pause_start.pending = false;
        }
    }
    /* An open pause menu owns the pointer and the click routing again. */
    if (state >= 2) {
        bakugan_input_update_pause_prompts();
        if (bakugan_input_pc_mouse_enabled())
            enter_context(player::GameInputContext::Menu);
    }
    if (pause_trace_on() &&
        (last_flip == ~0u || flip - last_flip > 20 || state != last_state)) {
        fprintf(stderr, "[PAUSE TASK] flip=%u state=%u object=%08X\n",
                flip, state, self);
    }
    last_flip = flip;
    last_state = state;
    func_00114CB4(ctx);
    const u32 after = vm_read32(self + 0x14);
    pause_menu_open = after >= 2;
    if (was_open || after >= 2)
        pause_start.pending = false;
}

void bakugan_install_pause_trace()
{
    ppu_register_function(bakugan::port_va(0x002E3930u), pad_update_start_pressed);
    ppu_register_function(0x00114CB4, trace_pause_task);
    if (!pause_trace_on())
        return;
    ps3_hle_register_ctx(0x8B72CDA1, "cellPadGetData", trace_pad_report);
}

static bakugan::PortraitPatchCache s_portrait_cache;
static std::mutex s_model_attr_mtx;
static std::unordered_map<uint32_t, uint8_t> s_model_obj_attr;

static bool model_trace_on()
{
    static const bool on = std::getenv("BAKUGAN_MODEL_TRACE") != nullptr;
    return on;
}

static uint32_t lookup_model_obj_attr(uint32_t obj_va)
{
    if (obj_va >= 0x10000u && obj_va < 0xF0000000u) {
        {
            std::lock_guard<std::mutex> lock(s_model_attr_mtx);
            auto it = s_model_obj_attr.find(obj_va);
            if (it != s_model_obj_attr.end() && it->second < 6u)
                return it->second;
        }
        /* Fallback: func_0004F2BC/func_0004F4BC store "_FI"/"_WA"/... at obj + 0x122. */
        if (vm_base && static_cast<uint64_t>(obj_va) + 0x126u <= 0x100000000ULL) {
            const char* tag = reinterpret_cast<const char*>(vm_base + obj_va + 0x122u);
            if (tag[0] == '_' && tag[3] == '\0') {
                const uint32_t attr = bakugan::portrait_detail::parse_attr_code2(tag[1], tag[2]);
                if (attr < 6u)
                    return attr;
            }
        }
    }
    return 0xFFu;
}

template <void (*Orig)(ppu_context*)>
static void hook_model_load_start(ppu_context* ctx)
{
    const uint32_t obj_va = static_cast<uint32_t>(ctx->gpr[3]);
    const uint32_t attr = static_cast<uint32_t>(ctx->gpr[5]);
    const uint32_t sel4 = static_cast<uint32_t>(ctx->gpr[4]);
    if (model_trace_on()) {
        std::fprintf(stderr, "[modeltrace] start obj=%08X attr=%u g4=%u g5=%u\n",
                     obj_va, attr, sel4, attr);
    }
    if (obj_va >= 0x10000u && obj_va < 0xF0000000u && attr < 6u) {
        std::lock_guard<std::mutex> lock(s_model_attr_mtx);
        if (s_model_obj_attr.size() > 1024u)
            s_model_obj_attr.clear();
        s_model_obj_attr[obj_va] = static_cast<uint8_t>(attr);
    }
    Orig(ctx);
    if (model_trace_on() && obj_va >= 0x10000u && obj_va < 0xF0000000u) {
        char tag[5] = {};
        for (uint32_t i = 0; i < 4u; ++i)
            tag[i] = static_cast<char>(vm_read8(obj_va + 0x122u + i));
        size_t map_size = 0;
        {
            std::lock_guard<std::mutex> lock(s_model_attr_mtx);
            map_size = s_model_obj_attr.size();
        }
        std::fprintf(stderr, "[modeltrace] start_done obj=%08X b0=%u b180=%u tag=%s map=%zu\n",
                     obj_va, vm_read32(obj_va + 0xB0u), vm_read32(obj_va + 0x180u),
                     tag, map_size);
    }
}

static void patch_guest_asset_buffer(uint32_t buf_va, uint32_t buf_sz, uint32_t target_attr = 0xFFu)
{
    if (!vm_base || buf_va < 0x10000u || buf_va >= 0xF0000000u)
        return;
    /* 3D model containers (*_2.bin) reach ~4.4 MiB (e.g. Skyress); cap unknown sizes at 8 MiB. */
    const size_t max_len = (buf_sz >= 0x80u && buf_sz <= 0x800000u)
                               ? static_cast<size_t>(buf_sz)
                               : 0x800000u;
    if (static_cast<uint64_t>(buf_va) + max_len > 0x100000000ULL)
        return;
    uint8_t* ptr = vm_base + buf_va;
    if (std::memcmp(ptr, "PAR\x02", 4) == 0) {
        bakugan::patch_bakugan_portrait_par(ptr, max_len, &s_portrait_cache);
        if (target_attr < 6u)
            bakugan::patch_bakugan_model_par_for_attr(ptr, max_len, target_attr);
    } else {
        bakugan::patch_bakugan_model_container(ptr, buf_va, max_len);
        if (target_attr < 6u)
            bakugan::patch_bakugan_model_container_for_attr(ptr, buf_va, max_len, target_attr);
    }
}

static void patch_loader_req_asset(ppu_context* ctx)
{
    const uint32_t req = static_cast<uint32_t>(ctx->gpr[4]);
    if (req < 0x10000u || req >= 0xF0000000u)
        return;
    const uint32_t file_obj = vm_read32(req + 0x12A8u);
    if (file_obj < 0x10000u || file_obj >= 0xF0000000u)
        return;
    const uint32_t obj_va = static_cast<uint32_t>(ctx->gpr[3]);
    const uint32_t buf_va = vm_read32(file_obj + 0x10u);
    const uint32_t buf_sz = vm_read32(file_obj + 0x14u);
    const uint32_t target_attr = lookup_model_obj_attr(obj_va);
    if (model_trace_on()) {
        const uint32_t hdr = (buf_va >= 0x10000u && buf_va < 0xF0000000u) ? vm_read32(buf_va) : 0u;
        std::fprintf(stderr, "[modeltrace] req obj=%08X attr=%u buf=%08X size=%u hdr=%08X\n",
                     obj_va, target_attr, buf_va, buf_sz, hdr);
    }
    patch_guest_asset_buffer(buf_va, buf_sz, target_attr);
}

template <void (*Orig)(ppu_context*)>
static void hook_asset_direct_r4(ppu_context* ctx)
{
    const uint32_t obj_va = static_cast<uint32_t>(ctx->gpr[3]);
    const uint32_t buf_va = static_cast<uint32_t>(ctx->gpr[4]);
    const uint32_t target_attr = lookup_model_obj_attr(obj_va);
    if (model_trace_on()) {
        const uint32_t hdr = (buf_va >= 0x10000u && buf_va < 0xF0000000u) ? vm_read32(buf_va) : 0u;
        std::fprintf(stderr, "[modeltrace] direct obj=%08X attr=%u buf=%08X hdr=%08X\n",
                     obj_va, target_attr, buf_va, hdr);
    }
    patch_guest_asset_buffer(buf_va, 0u, target_attr);
    Orig(ctx);
}

template <void (*Orig)(ppu_context*)>
static void hook_asset_loader_req(ppu_context* ctx)
{
    patch_loader_req_asset(ctx);
    Orig(ctx);
}

static void hook_portrait_par_4FFDB0(ppu_context* ctx)
{
    patch_guest_asset_buffer(static_cast<uint32_t>(ctx->gpr[4]),
                             static_cast<uint32_t>(ctx->gpr[5]));
    func_004FFDB0(ctx);
}

/* Preyas's 6-slot portrait loader (func_0007AEB8) only preloads extra EA/DA slots when
 * Preyas starts as Aquos (attr == 1). When Preyas starts as any other attribute or rolls a
 * different attribute in Attribute Roulette, the target slot is NULL -> blank card + spike.
 * When the initial Preyas 3-pack completes in func_0007A864, enqueue all remaining slots 0..5. */
static void hook_portrait_obj_complete_0007A864(ppu_context* ctx)
{
    const uint32_t obj = static_cast<uint32_t>(ctx->gpr[3]);
    const uint32_t loader = static_cast<uint32_t>(ctx->gpr[4]);
    uint16_t d00_idx = 0xFFFFu;
    uint32_t slot = 0xFFu;
    if (loader >= 0x10000u && loader < 0xF0000000u) {
        const uint32_t file_obj = vm_read32(loader + 0x12A8u);
        if (file_obj >= 0x10000u && file_obj < 0xF0000000u) {
            d00_idx = vm_read16(file_obj + 0x0u);
            slot = vm_read32(file_obj + 0x1Cu);
        }
    }

    func_0007A864(ctx);

    if (obj < 0x10000u || obj >= 0xF0000000u || loader < 0x10000u || loader >= 0xF0000000u)
        return;
    if (slot >= 6u || vm_read8(obj + 0xB1u) != 0u || slot != vm_read8(obj + 0xB0u))
        return;
    const bool is_preyas6 = (d00_idx == static_cast<uint16_t>(0xE44u + slot));
    const bool is_preyas72 = (d00_idx == static_cast<uint16_t>(0xFD0u + slot));
    if (!is_preyas6 && !is_preyas72)
        return;

    const uint16_t base_idx = is_preyas6 ? 0xE44u : 0xFD0u;
    const uint64_t saved_r3 = ctx->gpr[3];
    const uint64_t saved_sp = ctx->gpr[1];
    const uint64_t saved_lr = ctx->lr;
    const uint32_t saved_cr = ctx->cr;
    const uint32_t frame_sp = static_cast<uint32_t>(saved_sp - 0x90u);
    vm_write64(frame_sp, saved_sp);
    ctx->gpr[1] = frame_sp;

    for (uint32_t a = 0; a < 6u; ++a) {
        if (a == slot)
            continue;
        if (slot == 1u && (a == 2u || a == 4u))
            continue;
        if (vm_read16(loader + 0x12BCu) >= 120u)
            break;
        const uint32_t desc_va = frame_sp + 0x70u + a * 6u;
        vm_write16(desc_va + 0u, static_cast<uint16_t>(base_idx + a));
        vm_write16(desc_va + 2u, 0u);
        vm_write16(desc_va + 4u, 0xFFFFu);
        ctx->gpr[3] = loader;
        ctx->gpr[4] = desc_va;
        ctx->gpr[5] = obj;
        ctx->gpr[6] = 1u;
        ctx->gpr[7] = a;
        ctx->gpr[8] = 0u;
        func_00278910(ctx);
    }

    ctx->gpr[1] = saved_sp;
    ctx->gpr[3] = saved_r3;
    ctx->lr = saved_lr;
    ctx->cr = saved_cr;
}

/* CBattleTask (func_00118034) enters state 0x28 right after spawning CMenuRouletteTask
 * (Preyas Attribute Roulette). Populate 0x604B34[0..2] before CMenuRouletteTask runs its
 * state-0 init so slot 0 (left) is Preyas's current attribute and slots 1..2 are two
 * distinct random other attributes. */
static void hook_battle_task_preyas_00118034(ppu_context* ctx)
{
    const uint32_t self = static_cast<uint32_t>(ctx->gpr[3]);
    const bool valid_self = (self >= 0x10000u && self < 0xF0000000u);
    const uint32_t prev_state = valid_self ? vm_read32(self + 0x14u) : 0u;

    func_00118034(ctx);

    if (!valid_self)
        return;
    const uint32_t next_state = vm_read32(self + 0x14u);
    if (prev_state == 0x28u || next_state != 0x28u)
        return;

    const uint32_t toc = static_cast<uint32_t>(ctx->gpr[2]);
    if (toc < 0x10000u || toc >= 0xF0000000u)
        return;
    const uint32_t app_ptr_va = vm_read32(toc - 0x3814u);
    if (app_ptr_va < 0x10000u || app_ptr_va >= 0xF0000000u)
        return;
    const uint32_t app = vm_read32(app_ptr_va);
    const uint32_t player_idx = vm_read32(self + 0x2Cu);
    const uint32_t baku_slot = vm_read32(self + 0x38u);
    if (app < 0x10000u || app >= 0xF0000000u || player_idx >= 4u || baku_slot >= 16u)
        return;

    const uint32_t p_rec = app + 0x1B90u + player_idx * 0xA0u;
    const uint32_t hand_ptr = vm_read32(p_rec + 0x4u);
    const uint32_t baku_table = vm_read32(app + 0x1B74u);
    if (hand_ptr < 0x10000u || hand_ptr >= 0xF0000000u ||
        baku_table < 0x10000u || baku_table >= 0xF0000000u)
        return;

    const uint32_t baku_id = vm_read8(hand_ptr + baku_slot);
    const uint32_t entry = baku_table + baku_id * 20u;
    const uint32_t species = vm_read32(entry + 0x0u);
    const uint32_t cur_attr = vm_read32(entry + 0x4u);
    if ((species != 6u && species != 72u) || cur_attr >= 6u)
        return;

    static uint32_t s_roulette_seq = 0;
    const auto now_ns = static_cast<uint64_t>(
        std::chrono::steady_clock::now().time_since_epoch().count());
    const uint32_t seed = static_cast<uint32_t>(now_ns ^ (now_ns >> 32)) ^
                          cellGcm_flip_request_count() ^
                          (++s_roulette_seq * 0x9E3779B9u);
    const auto attrs = bakugan::choose_preyas_roulette_attrs(cur_attr, seed);
    for (uint32_t i = 0; i < 3u; ++i)
        vm_write32(bakugan::kPreyasRouletteAttrsVa + i * 4u, attrs[i]);
}

void bakugan_install_portrait_patch(const char* vfs_root)
{
    const bool ok = bakugan::load_portrait_patch_cache(vfs_root, s_portrait_cache);
    /* 2D portrait & direct PAR texture loaders */
    ppu_register_function(bakugan::port_va(0x004FFDB0u), hook_portrait_par_4FFDB0);
    ppu_register_function(0x0007A864, hook_portrait_obj_complete_0007A864);
    ppu_register_function(0x00118034, hook_battle_task_preyas_00118034);
    ppu_register_function(0x0007B9B4, hook_asset_loader_req<func_0007B9B4>);
    ppu_register_function(0x00212AEC, hook_asset_loader_req<func_00212AEC>);
    ppu_register_function(0x00285638, hook_asset_loader_req<func_00285638>);
    /* Track (obj -> requested attribute) on the two ModelTable entry points */
    ppu_register_function(0x0004F2BC, hook_model_load_start<func_0004F2BC>);
    ppu_register_function(0x0004F4BC, hook_model_load_start<func_0004F4BC>);
    /* 3D sphere & battle model container loaders (*_2.bin, *_P_2.bin, *_U_2.bin) */
    ppu_register_function(0x0004F854, hook_asset_direct_r4<func_0004F854>);
    ppu_register_function(0x00050180, hook_asset_direct_r4<func_00050180>);
    ppu_register_function(0x00053C50, hook_asset_direct_r4<func_00053C50>);
    ppu_register_function(0x00054994, hook_asset_direct_r4<func_00054994>);
    ppu_register_function(0x00059DD4, hook_asset_direct_r4<func_00059DD4>);
    ppu_register_function(0x0005A0F8, hook_asset_direct_r4<func_0005A0F8>);
    ppu_register_function(0x00211DBC, hook_asset_direct_r4<func_00211DBC>);
    ppu_register_function(0x00211FD0, hook_asset_direct_r4<func_00211FD0>);
    ppu_register_function(0x0004DDF8, hook_asset_loader_req<func_0004DDF8>);
    ppu_register_function(0x0004D808, hook_asset_loader_req<func_0004D808>);
    ppu_register_function(0x0002CD4C, hook_asset_loader_req<func_0002CD4C>);
    ppu_register_function(0x000A0ED4, hook_asset_loader_req<func_000A0ED4>);
    ppu_register_function(0x0023EAAC, hook_asset_loader_req<func_0023EAAC>);
    ppu_register_function(0x002326E8, hook_asset_loader_req<func_002326E8>);
    printf("[store] portrait + 3D model recolor hooks installed (cache=%s, species=%zu)\n",
           ok ? "ready" : "18-pack-only", s_portrait_cache.species_loaded);
}

/* ---------------------------------------------------------------------------
 * PC control scheme: phase tracking and the Wii pointer
 *
 * The title keeps the Wii pointer manager (Npgf::CHidManagerWii +
 * PointerManager) fully compiled but never enables it, because the PS3 build
 * stubbed the function that turned it on. Driving 0x447C (enabled) and the
 * 1280x720 cursor position at 0x441C/0x4420 lets the untouched menu hit-testing
 * (CPtCursorMgr::Update -> HitTest) follow the host mouse.
 * -----------------------------------------------------------------------*/

static int input_trace_on()
{
    static int on = -1;
    if (on < 0) on = getenv("BAKUGAN_INPUT_TRACE") ? 1 : 0;
    return on;
}

static void trace_pointer_state(ppu_context* ctx, const char* where, bool allowed, bool injected, int port);
static void trace_player_pads(ppu_context* ctx);

/* Guest layout verified against EBOOT.elf. Every lift restores r2 with the same
 * module TOC, so a different value means the hook ran with the wrong context
 * and the derived pointers cannot be trusted. */
static constexpr uint32_t kModuleToc = 0x006BF858u;
static constexpr int kMaxPointerPorts = 4;

/*   TOC - 0x3810 -> Npgf::CHidManagerWii*        (0x006EFEA8)
 *   TOC + 0x25DC -> PointerManager*              (0x006F1700)
 *   TOC - 0x2084 -> app manager -> +0x1C20 icon count
 *   TOC - 0x25C4 -> attribute icon position table (floats at +0x10 + 8*i) */
static uint32_t hid_manager(ppu_context* ctx)
{
    if (static_cast<uint32_t>(ctx->gpr[2]) != kModuleToc)
        return 0;
    return vm_read32(vm_read32(kModuleToc - 0x3810));
}

static uint32_t pointer_manager(ppu_context* ctx)
{
    if (static_cast<uint32_t>(ctx->gpr[2]) != kModuleToc)
        return 0;
    return vm_read32(vm_read32(kModuleToc + 0x25DC));
}

static bool valid_guest_ptr(uint32_t addr);

static uint32_t s_injected_hid_mask = 0;
static uint32_t s_injected_mgr_mask = 0;

static uint32_t pointer_slot(uint32_t mgr, int port)
{
    return mgr + static_cast<uint32_t>(port) * 0x18u;
}

static uint32_t battle_player_record(ppu_context* ctx, uint32_t player_index)
{
    if (static_cast<uint32_t>(ctx->gpr[2]) != kModuleToc || player_index >= kMaxPointerPorts)
        return 0;
    const uint32_t app = vm_read32(vm_read32(kModuleToc - 0x3814));
    if (!valid_guest_ptr(app))
        return 0;
    return app + 0x1B90u + player_index * 0xA0u;
}

static int battle_player_pad_port(ppu_context* ctx, uint32_t player_index)
{
    const uint32_t player = battle_player_record(ctx, player_index);
    return player ? vm_read8(player + 0x97) : -1;
}

static int update_battle_prompt_player(ppu_context* ctx, uint32_t player_index)
{
    const uint32_t player = battle_player_record(ctx, player_index);
    const int port = player ? vm_read8(player + 0x97) : -1;
    // The turn task creates the human shot controller when the CPU flag is zero.
    bakugan_input_update_battle_prompt_port(player && vm_read8(player + 0x9C) == 0 ? port : -1);
    return port;
}

static void clear_pointer_port(ppu_context* ctx, int port)
{
    if (port < 0 || port >= kMaxPointerPorts)
        return;
    const uint32_t bit = 1u << port;
    if (s_injected_hid_mask & bit) {
        const uint32_t hid = hid_manager(ctx);
        if (valid_guest_ptr(hid))
            vm_write8(hid + 0x447Cu + static_cast<uint32_t>(port), 0);
        s_injected_hid_mask &= ~bit;
    }
    if (s_injected_mgr_mask & bit) {
        const uint32_t mgr = pointer_manager(ctx);
        if (valid_guest_ptr(mgr)) {
            const uint32_t slot = pointer_slot(mgr, port);
            vm_write8(slot + 0x12, 0);
            vm_write8(slot + 0x13, 0);
            vm_write8(slot + 0x14, 0);
            vm_write8(slot + 0x15, 0);
        }
        s_injected_mgr_mask &= ~bit;
    }
}

static void clear_other_pointer_ports(ppu_context* ctx, int active_port)
{
    for (int p = 0; p < kMaxPointerPorts; ++p) {
        if (p != active_port)
            clear_pointer_port(ctx, p);
    }
}

static void write_pointer_position(ppu_context* ctx, int port, float x, float y, bool valid = true)
{
    if (port < 0 || port >= kMaxPointerPorts)
        return;
    const uint32_t hid = hid_manager(ctx);
    /* Guard against a bad TOC read in a phase where the manager is not live:
     * a stray write into guest memory is a hard freeze, not a visible error. */
    if (!valid_guest_ptr(hid))
        return;
    const uint32_t xy_off = static_cast<uint32_t>(port) * 8u;
    uint32_t bits = 0;
    std::memcpy(&bits, &x, 4);
    vm_write32(hid + 0x441Cu + xy_off, bits);
    std::memcpy(&bits, &y, 4);
    vm_write32(hid + 0x4420u + xy_off, bits);
    vm_write8(hid + 0x447Cu + static_cast<uint32_t>(port), valid ? 1 : 0);
    s_injected_hid_mask |= (1u << port);
}

/* Npgf::CHidManagerWii stores the cursor in the Wii's mirrored space:
 * GetPointerPixelXY (0x002A6A2C) returns `origin - coordinate` on both axes.
 * BAKUGAN_PC_POINTER_INVERT=x|y|xy|none overrides it for a play test. */
static unsigned invert_mask()
{
    static unsigned mask = [] {
        const char *mode = getenv("BAKUGAN_PC_POINTER_INVERT");
        if (!mode || !*mode) return 3u;
        unsigned value = 0;
        if (strstr(mode, "x")) value |= 1u;
        if (strstr(mode, "y")) value |= 2u;
        return value;
    }();
    return mask;
}

/* Set the Wii pointer position from the host cursor, in the title's 1280x720
 * space, applying the mirroring the game expects. */
static void inject_pointer(ppu_context* ctx, int port, float x, float y, bool valid = true)
{
    const unsigned mask = invert_mask();
    write_pointer_position(ctx, port, (mask & 1u) ? 1280.0f - x : x, (mask & 2u) ? 720.0f - y : y, valid);
}

/* The pointer flag belongs to the game: SetPointerEnabled also sets it for its
 * own buttons, so the host never clears it. */
/* CHidManagerWii::Update advanced the pointer with the left stick. Rewrite the
 * host cursor position afterwards so a frame of stick drift never shows. */
static void pointer_hid_update(ppu_context* ctx)
{
    func_002A6AA0(ctx);
    trace_player_pads(ctx);
    const int kb_port = bakugan_input_pc_mouse_port();
    clear_other_pointer_ports(ctx, kb_port);
    float x = 0.0f, y = 0.0f;
    const bool inject = kb_port >= 0 && bakugan_input_pointer(&x, &y);
    if (inject)
        inject_pointer(ctx, kb_port, x, y, player::pointer_nav_active());
    else if (kb_port >= 0)
        clear_pointer_port(ctx, kb_port);
    trace_pointer_state(ctx, "hid", inject, inject, kb_port);
}

/* PointerManager::Update runs behind a direct call from func_002B4100, so the
 * enable flag and the position go in before that frame wrapper runs. When D-pad
 * navigation is active, keep the visual coordinates live (+0x13/+0x15) while
 * clearing slot+0x12 and hid+0x447C+port afterwards so CPtCursorMgr and selection
 * lists take D-pad input cleanly until the mouse moves again. */
static void pointer_manager_frame(ppu_context* ctx)
{
    const int kb_port = bakugan_input_pc_mouse_port();
    clear_other_pointer_ports(ctx, kb_port);
    const uint32_t mgr = pointer_manager(ctx);
    float x = 0.0f, y = 0.0f;
    const bool inject = valid_guest_ptr(mgr) && kb_port >= 0 &&
                        bakugan_input_pointer(&x, &y);
    if (inject) {
        const uint32_t slot = pointer_slot(mgr, kb_port);
        inject_pointer(ctx, kb_port, x, y, true);
        vm_write8(slot + 0x12, 1); /* enabled */
        vm_write8(slot + 0x14, 0); /* allow the norm/ui refresh */
        if (kb_port > 0)
            vm_write8(slot + 0x16, static_cast<uint8_t>(kb_port));
        s_injected_mgr_mask |= (1u << kb_port);
    } else if (kb_port >= 0) {
        clear_pointer_port(ctx, kb_port);
    }
    func_002B4100(ctx);
    if (inject && !player::pointer_nav_active()) {
        vm_write8(pointer_slot(mgr, kb_port) + 0x12, 0);
        const uint32_t hid = hid_manager(ctx);
        if (valid_guest_ptr(hid))
            vm_write8(hid + 0x447Cu + static_cast<uint32_t>(kb_port), 0);
    }
    trace_pointer_state(ctx, "mgr", inject, inject, kb_port);
}

static struct {
    uint32_t popup;
    uint32_t draw_list;
    uint32_t group_id;
    uint32_t slot;
    uint32_t work;
} s_autosave_cursor{};

/* CRootTask opens message 0xE47 before Title. The CPopupOK constructor stores
 * its message at self+0x84; self+0x80 is a different argument. CPointerDraw
 * reads a style index from its group's work record, so use the menu factory
 * to install the cursor's own work instead of sharing the popup's group. */
static void autosave_popup_update(ppu_context* ctx)
{
    const uint32_t popup = static_cast<uint32_t>(ctx->gpr[3]);
    const bool opening = ctx->gpr[2] == kModuleToc &&
                         popup >= 0x00010000u && popup < 0x40000000u &&
                         bakugan_input_pc_mouse_enabled() &&
                         vm_read32(popup + 0x14) == 0 &&
                         vm_read32(popup + 0x84) == 0xE47;
    func_000411A0(ctx);
    if (!opening || s_autosave_cursor.popup || vm_read32(popup + 0x14) != 1)
        return;

    const uint32_t common = vm_read32(vm_read32(kModuleToc - 0x7818));
    const uint32_t ui = vm_read32(vm_read32(kModuleToc - 0x76D0));
    if (!common || !ui || !vm_read8(common + 0x18))
        return;
    const uint32_t draw_list = vm_read32(ui + 0x18);
    const uint32_t groups = draw_list ? vm_read32(draw_list + 0xC) : 0;
    if (!groups)
        return;

    const uint32_t first = vm_read32(groups + 0x4);
    const uint32_t end = vm_read32(groups + 0x8);
    /* Sys2d draws in group order before comparing item priority. Put the
     * cursor after CPopupOK's backdrop and controls, keeping the native alpha. */
    const uint32_t cursor_group = vm_read32(popup + 0x90) + 1;
    if (!first || end < first || cursor_group >= (end - first) / sizeof(uint32_t))
        return;
    const uint32_t slot = first + sizeof(uint32_t) * cursor_group;
    if (vm_read32(slot) != 0)
        return;

    /* Use the menu's cursor style and resource family for the popup too. */
    ppu_guest_call_ct(0x000489EC, kModuleToc, common, cursor_group, 0, 2, 0, 0, 0, 0);
    const uint32_t work = common + 0x2C;
    if (vm_read32(slot) == work) {
        s_autosave_cursor = {popup, draw_list, cursor_group, slot, work};
        if (input_trace_on())
            fprintf(stderr, "[input] autosave cursor installed in group %u\n", cursor_group);
    }
}

static void autosave_popup_close(ppu_context* ctx)
{
    if (ctx->gpr[2] == kModuleToc && s_autosave_cursor.popup == ctx->gpr[3] &&
        s_autosave_cursor.popup != 0) {
        const auto group = s_autosave_cursor;
        s_autosave_cursor = {};
        if (vm_read32(group.slot) == group.work) {
            vm_write32(group.slot, 0);
            ppu_guest_call_ct(bakugan::port_va(0x002BE41Cu), kModuleToc, group.draw_list, group.group_id, 0, 0, 0, 0, 0, 0);
        }
    }
    func_0003E64C(ctx);
}

/* CPointerDraw's virtual callback selects the sprite and calls the base draw
 * path. Its per-item visibility byte is set by the original after checking
 * PointerManager's draw and validity flags. Menus without this item won't
 * publish a draw even when the pointer is enabled for hit-testing. Suppress the
 * publication while the native video plane is active so J1 state stays clean
 * while the backend/bridge hides the OS cursor during cinematics. */
static void pointer_draw_frame(ppu_context* ctx)
{
    const uint32_t self = static_cast<uint32_t>(ctx->gpr[3]);
    const int kb_port = bakugan_input_pc_mouse_port();
    const bool kb_cursor = ctx->gpr[2] == kModuleToc &&
                           valid_guest_ptr(self) &&
                           kb_port >= 0 &&
                           vm_read8(self + 0xDB) == static_cast<uint8_t>(kb_port);
    const unsigned flip = kb_cursor ? cellGcm_flip_request_count() + 1 : 0;
    func_0040FF88(ctx);
    if (kb_cursor && vm_read8(self + 0xDA) != 0 && !rsx_d3d12_backend_video_active())
        player::publish_pointer_draw(flip);
}

static constexpr uint32_t kPointerDrawVtable = 0x00682D28u;
static constexpr uint32_t kPriorityItemVtable = 0x00690730u;
static constexpr uint32_t kHostCursorGroup = 0x7Eu;
static constexpr uint32_t kBattleCursorGroup = 0x3Fu;

static struct {
    bool active;
    uint32_t draw_list;
    uint32_t group_id;
    uint32_t slot;
    uint32_t work;
} s_host_cursor{};

static bool valid_guest_ptr(uint32_t addr)
{
    return addr >= 0x00010000u && addr < 0x40000000u;
}

static void teardown_host_cursor(uint32_t draw_list)
{
    if (!s_host_cursor.active)
        return;
    const auto cur = s_host_cursor;
    s_host_cursor = {};
    if (valid_guest_ptr(cur.slot) && vm_read32(cur.slot) == cur.work)
        vm_write32(cur.slot, 0);
    if (cur.draw_list == draw_list && valid_guest_ptr(draw_list))
        ppu_guest_call_ct(bakugan::port_va(0x002BE41Cu), kModuleToc, cur.draw_list, cur.group_id, 0, 0, 0, 0, 0, 0);
    if (input_trace_on())
        fprintf(stderr, "[input] host cursor removed from group 0x%X\n", cur.group_id);
}

/* CSys2dManager::Update (0x002A1150, zero direct calls) runs after UI tasks.
 * Ensures J1 is created when a scene omits CPointerDraw, recovers
 * PointerManager if a task cleared +0x12/+0x15 mid-frame, and temporarily lifts
 * a lower native cursor group above covering Sys2d groups (except Battle 0x3F
 * which sits intentionally under CS2d_Fade in 0x40). */
static void sys2d_update_frame(ppu_context* ctx)
{
    const uint32_t ui = static_cast<uint32_t>(ctx->gpr[3]);
    if (ctx->gpr[2] != kModuleToc || !valid_guest_ptr(ui)) {
        func_002A1150(ctx);
        return;
    }
    const int kb_port = bakugan_input_pc_mouse_port();
    clear_other_pointer_ports(ctx, kb_port);
    const uint32_t draw_list = vm_read32(ui + 0x18);
    if (!valid_guest_ptr(draw_list)) {
        func_002A1150(ctx);
        return;
    }
    const uint32_t items_vec = vm_read32(draw_list + 0x8);
    const uint32_t groups_vec = vm_read32(draw_list + 0xC);
    if (!valid_guest_ptr(items_vec) || !valid_guest_ptr(groups_vec)) {
        func_002A1150(ctx);
        return;
    }

    const uint32_t groups_begin = vm_read32(groups_vec + 0x4);
    const uint32_t groups_end = vm_read32(groups_vec + 0x8);
    if (!valid_guest_ptr(groups_begin) || groups_end < groups_begin) {
        func_002A1150(ctx);
        return;
    }
    const uint32_t group_count = (groups_end - groups_begin) / sizeof(uint32_t);

    const uint32_t items_begin = vm_read32(items_vec + 0x4);
    const uint32_t items_end = vm_read32(items_vec + 0x8);
    if (items_end < items_begin || (items_end > items_begin && !valid_guest_ptr(items_begin))) {
        func_002A1150(ctx);
        return;
    }
    const uint32_t item_count = (items_end - items_begin) / sizeof(uint32_t);
    const uint32_t max_items = vm_read32(draw_list + 0x14);

    bool host_ptr_items_found = false;
    bool native_ptr_found = false;
    uint32_t native_kb_group = UINT32_MAX;
    uint32_t max_non_ptr_group = 0;

    for (uint32_t addr = items_begin; addr < items_end; addr += sizeof(uint32_t)) {
        const uint32_t item = vm_read32(addr);
        if (!valid_guest_ptr(item) || vm_read8(item + 0x8) == 0)
            continue;
        const uint32_t vt = vm_read32(item);
        const uint32_t grp = vm_read16(item + 0xA);
        if (vt == kPointerDrawVtable) {
            if (s_host_cursor.active && grp == s_host_cursor.group_id) {
                host_ptr_items_found = true;
            } else {
                native_ptr_found = true;
                if (kb_port >= 0 && vm_read8(item + 0xDB) == static_cast<uint8_t>(kb_port) &&
                    native_kb_group == UINT32_MAX)
                    native_kb_group = grp;
            }
            continue;
        }
        if (vt == kPriorityItemVtable && s_host_cursor.active && grp == s_host_cursor.group_id)
            continue;
        if (grp > max_non_ptr_group)
            max_non_ptr_group = grp;
    }

    if (s_host_cursor.active && (s_host_cursor.draw_list != draw_list || !host_ptr_items_found)) {
        if (valid_guest_ptr(s_host_cursor.slot) && vm_read32(s_host_cursor.slot) == s_host_cursor.work)
            vm_write32(s_host_cursor.slot, 0);
        s_host_cursor = {};
    }

    float px = 0.0f, py = 0.0f;
    const bool pointer_active = kb_port >= 0 && bakugan_input_pointer(&px, &py);
    const bool video_active = rsx_d3d12_backend_video_active() != 0;
    const bool sys2d_enabled = vm_read8(draw_list + 0x1) == 0;
    const uint32_t common = vm_read32(vm_read32(kModuleToc - 0x7818));
    const bool common_ready = valid_guest_ptr(common) && vm_read8(common + 0x18) != 0;
    const bool want_cursor = pointer_active && !video_active && sys2d_enabled && common_ready;

    if (s_host_cursor.active && (native_ptr_found || !want_cursor)) {
        teardown_host_cursor(draw_list);
    } else if (!s_host_cursor.active && want_cursor && !native_ptr_found &&
               kHostCursorGroup < group_count && item_count + 5 <= max_items) {
        const uint32_t slot = groups_begin + sizeof(uint32_t) * kHostCursorGroup;
        if (vm_read32(slot) == 0) {
            const uint8_t prev_common_group = vm_read8(common + 0x48);
            ppu_guest_call_ct(0x000489EC, kModuleToc, common, kHostCursorGroup, 0, 2, 0, 0, 0, 0);
            vm_write8(common + 0x48, prev_common_group);
            const uint32_t work = common + 0x2C;
            if (vm_read32(slot) == work) {
                s_host_cursor = {true, draw_list, kHostCursorGroup, slot, work};
                if (input_trace_on())
                    fprintf(stderr, "[input] host cursor installed in group 0x%X\n", kHostCursorGroup);
            }
        }
    }

    if (want_cursor && (native_ptr_found || s_host_cursor.active)) {
        const uint32_t mgr = pointer_manager(ctx);
        if (valid_guest_ptr(mgr)) {
            const uint32_t slot = pointer_slot(mgr, kb_port);
            if (kb_port > 0)
                vm_write8(slot + 0x16, static_cast<uint8_t>(kb_port));
            if (vm_read8(slot + 0x15) == 0 || vm_read8(slot + 0x13) == 0) {
                inject_pointer(ctx, kb_port, px, py, true);
                vm_write8(slot + 0x12, 1);
                vm_write8(slot + 0x14, 0);
                s_injected_mgr_mask |= (1u << kb_port);
                ppu_guest_call_ct(bakugan::port_va(0x002B7458u), kModuleToc, mgr, 0, 0, 0, 0, 0, 0, 0);
                if (!player::pointer_nav_active()) {
                    vm_write8(slot + 0x12, 0);
                    const uint32_t hid = hid_manager(ctx);
                    if (valid_guest_ptr(hid))
                        vm_write8(hid + 0x447Cu + static_cast<uint32_t>(kb_port), 0);
                }
            }
        }
    }

    uint32_t lift_slot = 0;
    uint32_t lifted_items[8]{};
    uint32_t lifted_count = 0;
    if (want_cursor && native_ptr_found && !s_host_cursor.active &&
        native_kb_group < kBattleCursorGroup && max_non_ptr_group > native_kb_group &&
        kHostCursorGroup < group_count) {
        const uint32_t cand_slot = groups_begin + sizeof(uint32_t) * kHostCursorGroup;
        const uint32_t orig_work = vm_read32(groups_begin + sizeof(uint32_t) * native_kb_group);
        if (vm_read32(cand_slot) == 0 && valid_guest_ptr(orig_work)) {
            for (uint32_t addr = items_begin; addr < items_end && lifted_count < 8; addr += sizeof(uint32_t)) {
                const uint32_t item = vm_read32(addr);
                if (!valid_guest_ptr(item) || vm_read8(item + 0x8) == 0)
                    continue;
                const uint32_t vt = vm_read32(item);
                if (vm_read16(item + 0xA) == native_kb_group &&
                    (vt == kPointerDrawVtable || vt == kPriorityItemVtable)) {
                    lifted_items[lifted_count++] = item;
                }
            }
            if (lifted_count > 0) {
                lift_slot = cand_slot;
                vm_write32(lift_slot, orig_work);
                for (uint32_t i = 0; i < lifted_count; ++i)
                    vm_write16(lifted_items[i] + 0xA, static_cast<uint16_t>(kHostCursorGroup));
            }
        }
    }

    func_002A1150(ctx);

    if (lift_slot) {
        vm_write32(lift_slot, 0);
        const uint32_t post_vec = vm_read32(draw_list + 0x8);
        if (valid_guest_ptr(post_vec)) {
            const uint32_t post_begin = vm_read32(post_vec + 0x4);
            const uint32_t post_end = vm_read32(post_vec + 0x8);
            if (post_end >= post_begin && (post_end == post_begin || valid_guest_ptr(post_begin))) {
                for (uint32_t addr = post_begin; addr < post_end; addr += sizeof(uint32_t)) {
                    const uint32_t item = vm_read32(addr);
                    for (uint32_t i = 0; i < lifted_count; ++i) {
                        if (item == lifted_items[i] && vm_read16(item + 0xA) == kHostCursorGroup) {
                            vm_write16(item + 0xA, static_cast<uint16_t>(native_kb_group));
                            break;
                        }
                    }
                }
            }
        }
    }
}

static void radial_gamepad_left_stick(unsigned port, uint32_t out)
{
    static const bool replay = [] {
        const char* path = getenv("PAD_REPLAY");
        return path && *path;
    }();
    if (!bakugan_input_gamepad_owns_port(port) || (port == 0 && replay))
        return;

    const uint32_t manager = vm_read32(vm_read32(kModuleToc + 0x2240));
    if (!valid_guest_ptr(manager))
        return;
    const uint32_t pads = vm_read32(manager + 4);
    if (!valid_guest_ptr(pads))
        return;
    const uint32_t pad = vm_read32(pads + port * sizeof(uint32_t));
    if (!valid_guest_ptr(pad) || vm_read32(pad + 4) != port || !vm_read8(pad + 8))
        return;

    // Keep the guest's CellPadData sample in sync with its buttons. Applying
    // manager+0x20 per axis (0x2E3930) changes angles and costs diagonal speed.
    constexpr uint32_t buttons = 0x1AC + offsetof(CellPadData, button);
    const uint16_t raw_x = vm_read16(pad + buttons + CELL_PAD_BTN_OFFSET_ANALOG_LEFT_X * sizeof(uint16_t));
    const uint16_t raw_y = vm_read16(pad + buttons + CELL_PAD_BTN_OFFSET_ANALOG_LEFT_Y * sizeof(uint16_t));
    const float deadzone = std::bit_cast<float>(vm_read32(manager + 0x20));
    float x = 0.0f, y = 0.0f;
    if (player::shape_radial_gamepad_stick(raw_x, raw_y, deadzone, x, y)) {
        vm_write32(out, std::bit_cast<uint32_t>(x));
        vm_write32(out + 4, std::bit_cast<uint32_t>(y));
    }
}

/* The aiming camera (0xF2948) and Shooting Battle (0x17CFDC) read this stick.
 * Override only those samples so their native camera and R2 logic can
 * consume the corrected vector. */
static void battle_left_stick(ppu_context* ctx)
{
    const bool title_toc = ctx->gpr[2] == kModuleToc;
    const bool aiming = title_toc && ctx->lr == 0x000F294C && ctx->gpr[3] == ctx->gpr[1] + 0x70;
    const bool shooting = title_toc && ctx->lr == 0x0017CFE0 && ctx->gpr[3] == ctx->gpr[1] + 0x78;
    const uint32_t out = static_cast<uint32_t>(ctx->gpr[3]);
    const unsigned port = static_cast<unsigned>(ctx->gpr[5]);
    func_002A7788(ctx);
    if (aiming) {
        radial_gamepad_left_stick(port, out);
        return;
    }
    if (!shooting)
        return;

    const int kb_port = bakugan_input_pc_mouse_port();
    if (kb_port < 0 || port != static_cast<unsigned>(kb_port)) {
        radial_gamepad_left_stick(port, out);
        return;
    }

    float mx = 0.0f, my = 0.0f;
    if (!bakugan_input_pointer(&mx, &my))
        return;

    const uint32_t app = vm_read32(vm_read32(kModuleToc - 0x2084));
    const uint32_t table = vm_read32(kModuleToc - 0x25C4);
    if (!valid_guest_ptr(app) || !valid_guest_ptr(table))
        return;

    constexpr float diagonal = 0.70710678f;
    // The native angle sectors start at +/-180 degrees for icon 0 and
    // descend by 45 degrees. The table lists the right-hand icon first.
    constexpr std::array<std::array<float, 2>, 8> directions{{
        {-1.0f, 0.0f}, {-diagonal, diagonal}, {0.0f, 1.0f}, {diagonal, diagonal},
        {1.0f, 0.0f}, {diagonal, -diagonal}, {0.0f, -1.0f}, {-diagonal, -diagonal},
    }};
    const uint32_t count = vm_read32(app + 0x1C20);
    if (count == 0 || count > directions.size())
        return;

    int best = -1;
    // Logical 1280x720 positions from the same table the guest uses to place
    // the reticle. Keep the hit radius below half the nearest icon spacing.
    float best_distance_sq = 64.0f * 64.0f;
    for (uint32_t i = 0; i < count; ++i) {
        const float dx = std::bit_cast<float>(vm_read32(table + 0x10 + i * 8)) - mx;
        const float dy = std::bit_cast<float>(vm_read32(table + 0x14 + i * 8)) - my;
        const float distance_sq = dx * dx + dy * dy;
        if (distance_sq < best_distance_sq) {
            best_distance_sq = distance_sq;
            best = static_cast<int>(i);
        }
    }

    const auto direction = best < 0 ? std::array{0.0f, 0.0f} : directions[static_cast<size_t>(best)];
    vm_write32(out, std::bit_cast<uint32_t>(direction[0]));
    vm_write32(out + 4, std::bit_cast<uint32_t>(direction[1]));
    if (input_trace_on()) {
        static thread_local int last = -1;
        if (last != best) {
            last = best;
            fprintf(stderr, "[input] shoot icon=%d cursor=%.0f,%.0f\n",
                    best, static_cast<double>(mx), static_cast<double>(my));
        }
    }
}

static int duel_human_port(uint32_t player)
{
    return valid_guest_ptr(player) && vm_read8(player + 0x9C) == 0
        ? static_cast<int>(vm_read8(player + 0x97)) : -1;
}

static void update_duel_prompt_context(uint32_t duel)
{
    if (!valid_guest_ptr(duel))
        return;
    bakugan_input_update_duel_prompt_ports(duel_human_port(vm_read32(duel + 0x2C)),
                                         duel_human_port(vm_read32(duel + 0x30)));
}

static void update_duel_card_prompts(ppu_context* ctx)
{
    const uint32_t self = static_cast<uint32_t>(ctx->gpr[3]);
    if (ctx->gpr[2] != kModuleToc || !valid_guest_ptr(self))
        return;
    const uint32_t app_slot = vm_read32(kModuleToc - 0x2AFC);
    if (!valid_guest_ptr(app_slot))
        return;
    const uint32_t app = vm_read32(app_slot);
    if (!valid_guest_ptr(app))
        return;
    const uint32_t first = vm_read32(app + 0x2184);
    const uint32_t second = vm_read32(app + 0x2194);
    if (!valid_guest_ptr(first) || !valid_guest_ptr(second))
        return;

    // The card screens use the same player-index order as guest helper 0014B41C.
    const uint32_t first_index = vm_read8(first + 0x19);
    const uint32_t second_index = vm_read8(second + 0x19);
    const auto [left, right] = std::minmax(first_index, second_index);
    if (left == right || right >= kMaxPointerPorts)
        return;
    bakugan_input_update_duel_prompt_ports(duel_human_port(battle_player_record(ctx, left)),
                                         duel_human_port(battle_player_record(ctx, right)));
}

static void ctx_ability_card_prompts(ppu_context* ctx)
{
    update_duel_card_prompts(ctx);
    func_00157CC4(ctx);
}

static void ctx_gate_card_prompts(ppu_context* ctx)
{
    update_duel_card_prompts(ctx);
    func_0015D668(ctx);
}

static void update_minigame_prompts(ppu_context* ctx)
{
    const uint32_t self = static_cast<uint32_t>(ctx->gpr[3]);
    // All three minigames keep a pointer to the same ordered duel context.
    if (ctx->gpr[2] == kModuleToc && valid_guest_ptr(self))
        update_duel_prompt_context(vm_read32(self + 0x20));
}

static void shoot_battle_frame(ppu_context* ctx)
{
    update_minigame_prompts(ctx);
    if (bakugan_input_pc_mouse_enabled())
        enter_context(player::GameInputContext::ShootingBattle);
    func_0017E270(ctx);
}

static void enter_context(player::GameInputContext context)
{
    const unsigned flip = cellGcm_flip_request_count();
    if (input_trace_on()) {
        const player::GameInputContext previous = player::current_context(flip);
        if (previous != context)
            fprintf(stderr, "[input] context %s -> %s flip=%u\n",
                    player::context_name(previous), player::context_name(context), flip);
    }
    player::publish_context(context, flip);
}

/* Trace helper: once per second, show what the game thinks about the pointer. */
static void trace_pointer_state(ppu_context* ctx, const char* where, bool allowed, bool injected, int port)
{
    if (!input_trace_on())
        return;
    static unsigned last_flip = ~0u;
    const unsigned flip = cellGcm_flip_request_count();
    if (flip != ~0u && last_flip != ~0u && flip - last_flip < 60)
        return;
    last_flip = flip;
    const uint32_t mgr = pointer_manager(ctx);
    const uint32_t hid = hid_manager(ctx);
    const int trace_port = (port >= 0 && port < kMaxPointerPorts) ? port : 0;
    const uint32_t slot = valid_guest_ptr(mgr) ? pointer_slot(mgr, trace_port) : 0;
    float x = 0.0f, y = 0.0f;
    const bool valid = bakugan_input_pointer(&x, &y);
    fprintf(stderr,
            "[input] ptr %s port=%d ctx=%s valid=%d allowed=%d injected=%d "
            "mgr12=%u mgr13=%u mgr14=%u mgr15=%u hid447C=%u j1_drawn=%d pos=%.0f,%.0f\n",
            where, port, player::context_name(player::current_context(flip)), valid ? 1 : 0,
            allowed ? 1 : 0, injected ? 1 : 0,
            slot ? vm_read8(slot + 0x12) : 99u,
            slot ? vm_read8(slot + 0x13) : 99u,
            slot ? vm_read8(slot + 0x14) : 99u,
            slot ? vm_read8(slot + 0x15) : 99u,
            valid_guest_ptr(hid) ? vm_read8(hid + 0x447Cu + static_cast<uint32_t>(trace_port)) : 99u,
            player::pointer_drawn(flip) ? 1 : 0, x, y);
}

static void ctx_duel_prompts(ppu_context* ctx)
{
    const uint32_t self = static_cast<uint32_t>(ctx->gpr[3]);
    // The parent lays out the two combatants in display order.
    if (ctx->gpr[2] == kModuleToc && valid_guest_ptr(self))
        update_duel_prompt_context(self + 0x20);
    func_00177958(ctx);
}

static void ctx_battle_turn(ppu_context* ctx)
{
    const uint32_t self = static_cast<uint32_t>(ctx->gpr[3]);
    if (valid_guest_ptr(self)) {
        // The turn spans the CPU camera and the handoff from aiming to flight
        // and rolling, even when no human input task is being updated.
        bakugan::arena::last_action.store(cellGcm_flip_request_count(), std::memory_order_relaxed);
        const uint32_t player_index = vm_read32(self + 0xAC);
        // The turn update indexes the player table with +0xAC before
        // creating the card placement and launch tasks.
        update_battle_prompt_player(ctx, player_index);
        // States 0x0F (enter rolling) and 0x10 (active rolling) are the only
        // states in func_000FDFC8 that invoke func_000C8104.
        const uint32_t state = vm_read32(self + 0x14);
        if (state == 0x0Fu || state == 0x10u) {
            const int port = duel_human_port(battle_player_record(ctx, player_index));
            if (port >= 0 && port < player::kMaxPlayerPorts)
                player::publish_rolling_port(port, cellGcm_flip_request_count());
            else
                player::clear_rolling_ports();
        } else {
            player::clear_rolling_ports();
        }
    }
    func_000FDFC8(ctx);
}

template <void (*Original)(ppu_context*)>
static void ctx_battle_menu_prompts(ppu_context* ctx)
{
    const uint32_t self = static_cast<uint32_t>(ctx->gpr[3]);
    if (valid_guest_ptr(self)) {
        // CMenu2TakuTask, CMenuDoubleStandTask, CMenuLastBattleTask and
        // CMenuRouletteTask (Preyas attribute roulette) all keep their
        // owning player index at +0x2C.
        update_battle_prompt_player(ctx, vm_read32(self + 0x2C));
    }
    Original(ctx);
}

static void ctx_aiming(ppu_context* ctx)
{
    bakugan::arena::last_action.store(cellGcm_flip_request_count(), std::memory_order_relaxed);
    const uint32_t self = static_cast<uint32_t>(ctx->gpr[3]);
    const int port = valid_guest_ptr(self) ? update_battle_prompt_player(ctx, vm_read32(self + 0x30)) : -1;
    const int kb_port = bakugan_input_pc_mouse_port();
    if (kb_port >= 0 && port == kb_port) {
        enter_context(player::GameInputContext::Aiming);
    }
    func_000F2EC4(ctx);
}

static void ctx_rolling(ppu_context* ctx)
{
    bakugan::arena::last_action.store(cellGcm_flip_request_count(), std::memory_order_relaxed);
    const uint32_t self = static_cast<uint32_t>(ctx->gpr[3]);
    const int port = valid_guest_ptr(self) ? update_battle_prompt_player(ctx, vm_read32(self + 0x24)) : -1;
    const int kb_port = bakugan_input_pc_mouse_port();
    if (kb_port >= 0 && port == kb_port) {
        enter_context(player::GameInputContext::Rolling);
    }
    func_000E0484(ctx);
}

/* The tray uses the linear cursor at self+0x1A8. Supply the hovered index
 * after the empty PS3 pointer hit test, then let the task commit it and
 * process Cross. Its later preview query runs after the cursor is validated. */
static void tray_cursor_index(ppu_context* ctx)
{
    const uint32_t cursor = static_cast<uint32_t>(ctx->gpr[3]);
    func_003FED28(ctx);
    const bool navigation = ctx->lr == 0x000E7150; // E708C keeps the pad port in r26.
    const bool preview = ctx->lr == 0x000E65C8; // E6490 inherits the pad port in r20.
    const int kb_port = bakugan_input_pc_mouse_port();
    if ((!navigation && !preview) || ctx->gpr[2] != kModuleToc ||
        kb_port < 0 || ctx->gpr[navigation ? 26 : 20] != static_cast<uint64_t>(kb_port) ||
        !valid_guest_ptr(cursor))
        return;

    const uint32_t self = static_cast<uint32_t>(ctx->gpr[31]);
    if (!valid_guest_ptr(self) || vm_read32(self + 0x14) != 5 ||
        vm_read32(self + 0x58) != UINT32_MAX || cursor != self + 0x1A8 ||
        vm_read32(self + 0x190) != cursor)
        return;

    const uint32_t count = vm_read32(cursor + 0x0C);
    if (count == 0 || count > 3)
        return;

    if (preview) {
        // CS2d_KariTypeBody resolves the attribute through this slot. An
        // invalid slot falls back to the cached type/attribute from last time.
        if (ctx->gpr[3] < count)
            vm_write32(self + 0x78, static_cast<uint32_t>(ctx->gpr[3]));
        return;
    }

    float px = 0.0f;
    if (!player::pointer_nav_active() || !bakugan_input_pointer(&px, nullptr))
        return;

    // The native slot buttons split the tray at the midpoints between the
    // projected centers, using only X. Projection is already in screen space.
    // Reserve aligned space in a guest frame for the 16-byte output vector.
    const uint64_t sp = ctx->gpr[1];
    const uint32_t frame = static_cast<uint32_t>(sp - 0x90);
    const uint32_t position = frame + 0x70;
    vm_write64(frame, sp);
    ctx->gpr[1] = frame;
    uint32_t best = UINT32_MAX;
    float best_distance = 1280.0f;
    for (uint32_t slot = 0; slot < count; ++slot) {
        const uint64_t projected = ppu_guest_call_ct(0x000E1DE8, kModuleToc, self + 0x1E0,
                                                    position, slot, 0, 0, 0, 0, 0);
        if (projected == 0)
            continue;
        const float distance = std::abs(std::bit_cast<float>(vm_read32(position)) - px);
        if (distance < best_distance) {
            best_distance = distance;
            best = slot;
        }
    }
    ctx->gpr[1] = sp;

    if (best != UINT32_MAX) {
        vm_write8(cursor + 0x18, 1);
        ctx->gpr[3] = best;
        if (input_trace_on() && best != static_cast<uint32_t>(ctx->gpr[28]))
            fprintf(stderr, "[input] bakugan_tray slot=%u cursor_x=%.0f\n", best, static_cast<double>(px));
    }
}

static void ctx_throw(ppu_context* ctx)
{
    const uint32_t self = static_cast<uint32_t>(ctx->gpr[3]);
    const uint32_t state = valid_guest_ptr(self) ? vm_read32(self + 0x14) : 0;
    if (state != 4 && state != 5)
        bakugan::arena::last_action.store(cellGcm_flip_request_count(), std::memory_order_relaxed);
    const int port = valid_guest_ptr(self) ? update_battle_prompt_player(ctx, vm_read32(self + 0x34)) : -1;
    const int kb_port = bakugan_input_pc_mouse_port();
    if (kb_port >= 0 && port == kb_port) {
        enter_context(state == 4 || state == 5 ? player::GameInputContext::BakuganTray
                                               : player::GameInputContext::PowerAndThrow);
    }
    func_000E8C68(ctx);
}

static void ctx_power(ppu_context* ctx)
{
    update_minigame_prompts(ctx);
    // Published for pad-only players too: the input bridge opens the Sixaxis
    // shake window from this context when the keyboard/mouse port is absent.
    enter_context(player::GameInputContext::PowerBattle);
    func_0017A0B4(ctx);
}

static void ctx_sync(ppu_context* ctx)
{
    update_minigame_prompts(ctx);
    enter_context(player::GameInputContext::SyncBattle);
    func_00186100(ctx);
}

static void ctx_arena(ppu_context* ctx)
{
    const uint32_t arg5 = static_cast<uint32_t>(ctx->gpr[5]);
    const int port = valid_guest_ptr(arg5) ? update_battle_prompt_player(ctx, vm_read32(arg5 + 0x34)) : -1;
    const int kb_port = bakugan_input_pc_mouse_port();
    if (kb_port >= 0 && port == kb_port) {
        enter_context(player::GameInputContext::ArenaCardSelect);
    }
    func_004439C8(ctx);
}

/* CHidManagerWii::SetPointerEnabled (vt+0xC4) is the title saying "this screen
 * uses the pointer": the arena highlight and the aiming Return button both go
 * through it. Following it keeps the host cursor in absolute mode exactly for
 * those screens, without guessing task names. */
static void ctx_pointer_enabled(ppu_context* ctx)
{
    func_002A64AC(ctx);
    const int port = static_cast<int>(ctx->gpr[4]);
    const int kb_port = bakugan_input_pc_mouse_port();
    const uint32_t hid = hid_manager(ctx);
    if (kb_port < 0 || port != kb_port || !valid_guest_ptr(hid))
        return;
    /* Only non-battle screens switch the mouse to absolute mode from here; the
     * aiming phase also enables the pointer for its Return button and must
     * keep mouse-look. */
    const player::GameInputContext now = player::current_context(cellGcm_flip_request_count());
    if (now != player::GameInputContext::Menu && now != player::GameInputContext::ArenaCardSelect)
        return;
    const bool on = vm_read8(hid + 0x447Cu + static_cast<uint32_t>(kb_port)) != 0;
    enter_context(on ? player::GameInputContext::ArenaCardSelect
                     : player::GameInputContext::Menu);
}

static thread_local uint32_t s_active_bakugan_cursor_mgr = 0;

/* CGameBakuganTask drives the separate Bakugan list without registering Sys2d
 * hit items in its CPtTableCursorMgr, so pointer mode always invalidates the
 * cursor. Track its active selection tick here so bakugan_cursor_mgr_update
 * can resolve the hovered Bakugan slot right before ConfirmCheck runs. */
static void bakugan_select_update_impl(ppu_context* ctx, uint32_t self)
{
    const uint32_t prev_mgr = s_active_bakugan_cursor_mgr;
    if (valid_guest_ptr(self) && vm_read32(self + 0x160) == 3u) {
        const int kb_port = bakugan_input_pc_mouse_port();
        if (kb_port >= 0 && battle_player_pad_port(ctx, vm_read32(self + 0x140)) == kb_port)
            enter_context(player::GameInputContext::Menu);
        if (vm_read32(self + 0x194) == 0xFFFFFFFFu) {
            const uint32_t cursor_mgr = vm_read32(self + 0x14);
            if (valid_guest_ptr(cursor_mgr))
                s_active_bakugan_cursor_mgr = cursor_mgr;
        }
    }
    func_00112288(ctx);
    s_active_bakugan_cursor_mgr = prev_mgr;
}

static void bakugan_select_update(ppu_context* ctx)
{
    bakugan_select_update_impl(ctx, static_cast<uint32_t>(ctx->gpr[3]));
}

static void bakugan_select_task_thunk(ppu_context* ctx)
{
    const uint32_t self = static_cast<uint32_t>(ctx->gpr[3] - 0x14Cu);
    ctx->gpr[3] = self;
    bakugan_select_update_impl(ctx, self);
}

static void bakugan_cursor_mgr_update(ppu_context* ctx)
{
    const uint32_t cursor_mgr = static_cast<uint32_t>(ctx->gpr[3]);
    const uint8_t port = static_cast<uint8_t>(ctx->gpr[4]);
    func_0003D2C0(ctx);
    const int kb_port = bakugan_input_pc_mouse_port();
    if (cursor_mgr == 0 || cursor_mgr != s_active_bakugan_cursor_mgr ||
        kb_port < 0 || port != static_cast<uint8_t>(kb_port) || !player::pointer_nav_active())
        return;

    const uint32_t head = vm_read32(cursor_mgr + 0x14);
    if (!valid_guest_ptr(head) || vm_read32(head) != head)
        return;

    float px = 0.0f, py = 0.0f;
    if (!bakugan_input_pointer(&px, &py))
        return;

    const uint32_t cursor = vm_read32(cursor_mgr + 0x20);
    if (!valid_guest_ptr(cursor))
        return;
    const int count = static_cast<int>(vm_read32(cursor + 0x14));
    if (count <= 0 || count > 8)
        return;

    const int slot = player::pick_bakugan_slot(px, py, count);
    if (slot < 0 || slot >= count)
        return;

    const int prev_idx = static_cast<int>(vm_read32(cursor_mgr + 0x2C));
    const int prev_mode = static_cast<int>(vm_read32(cursor_mgr + 0x28));
    const bool changed = (prev_mode == 2 || slot != prev_idx);
    vm_write8(cursor + 0x18, 1);
    vm_write32(cursor + 0x10, static_cast<uint32_t>(slot));
    vm_write8(cursor_mgr + 0x34, changed ? 1 : 0);
    vm_write32(cursor_mgr + 0x30, static_cast<uint32_t>(slot));
    vm_write32(cursor_mgr + 0x24, 1);
    if (changed && input_trace_on()) {
        fprintf(stderr, "[input] bakugan_select count=%d slot=%d cursor=%.0f,%.0f\n",
                count, slot, px, py);
    }
}

/* CCharaIconItem::Update (0x0047F2B4) returns early with +0xDA=0 for copies
 * with owner (+0x118) != 0 so copies 1..3 do not overdraw copy 0. That skips
 * func_00042430 and func_002BCF28, leaving the world matrix (+0x70), color
 * (+0xC0) and frame (+0x18) uninitialized so HitTest fails for J2-J4 pointers.
 * Update the mouse port's copy while keeping +0xDA=0 to suppress drawing. */
static void chara_icon_item_update(ppu_context* ctx)
{
    const uint32_t self = static_cast<uint32_t>(ctx->gpr[3]);
    const uint32_t draw_list = static_cast<uint32_t>(ctx->gpr[4]);
    const int kb_port = bakugan_input_pc_mouse_port();
    if (ctx->gpr[2] != kModuleToc || !valid_guest_ptr(self) || !valid_guest_ptr(draw_list) ||
        kb_port <= 0 || vm_read8(self + 0x118) != static_cast<uint8_t>(kb_port)) {
        func_0047F2B4(ctx);
        return;
    }

    vm_write8(self + 0xDA, 0);
    const uint32_t groups_vec = vm_read32(draw_list + 0xC);
    const uint32_t groups_begin = valid_guest_ptr(groups_vec) ? vm_read32(groups_vec + 0x4) : 0;
    if (!valid_guest_ptr(groups_begin)) {
        ctx->gpr[3] = 0;
        return;
    }
    const uint32_t work = vm_read32(groups_begin + static_cast<uint32_t>(vm_read16(self + 0xA)) * sizeof(uint32_t));
    if (!valid_guest_ptr(work)) {
        ctx->gpr[3] = 0;
        return;
    }

    const uint64_t ok = ppu_guest_call_ct(
        0x00042430, kModuleToc,
        self + 0xEC, draw_list, self, work, work + 8, self + 0x30, self + 0xB0, 0);
    if ((ok & 0xFFu) != 0) {
        const float frame = static_cast<float>(static_cast<int32_t>(vm_read32(self + 0xE8)));
        vm_write32(self + 0x18, std::bit_cast<uint32_t>(frame));
        vm_write8(self + 0xDA, 0);
        ppu_guest_call_ct(bakugan::port_va(0x002BCF28u), kModuleToc, self, draw_list, 1, 1, 0, 0, 0, 0);
    }
    ctx->gpr[3] = 0;
}

/* The title's only rumble driver: CHidManagerWii::vibrate(port, small, large)
 * through vtable[27]. Trace it so a silent pad can be told apart from a title
 * that never asks for vibration. */
static void trace_vibrate_call(ppu_context* ctx)
{
    static unsigned calls = 0;
    if (input_trace_on() && (calls++ % 8u) == 0u) {
        const uint32_t self = static_cast<uint32_t>(ctx->gpr[3]);
        const uint32_t slot = static_cast<uint32_t>(ctx->gpr[4]) & 3u;
        const uint32_t levels = vm_read32(kModuleToc - 0x5A80);
        float level = 0.0f;
        if (valid_guest_ptr(levels)) {
            const uint32_t bits = vm_read32(levels + slot * 4u);
            std::memcpy(&level, &bits, sizeof level);
        }
        fprintf(stderr, "[input] vibrate port=%u gate=%u slot=%u level=%.3f\n",
                valid_guest_ptr(self) ? vm_read8(self + 0x97) : 99u,
                valid_guest_ptr(self) ? vm_read8(self + 0x9C) : 99u,
                slot, level);
    }
    func_00094768(ctx);
}

/* Once per second in battle, show what the title thinks about each human pad:
 * +0x97 pad port and +0x9C turn flag. */
static void trace_player_pads(ppu_context* ctx)
{
    static unsigned last_flip = 0;
    const unsigned flip = cellGcm_flip_request_count();
    if (!input_trace_on() || flip - last_flip < 30u)
        return;
    last_flip = flip;
    if (ctx->gpr[2] != kModuleToc ||
        player::current_context(cellGcm_flip_request_count()) == player::GameInputContext::Menu)
        return;
    const uint32_t app = vm_read32(vm_read32(kModuleToc - 0x3814));
    if (!valid_guest_ptr(app))
        return;
    fprintf(stderr, "[input] players:");
    for (int i = 0; i < kMaxPointerPorts; ++i) {
        const uint32_t rec = app + 0x1B90u + static_cast<uint32_t>(i) * 0xA0u;
        fprintf(stderr, " p%d(port=%u gate=%u)", i + 1, vm_read8(rec + 0x97),
                vm_read8(rec + 0x9C));
    }
    fprintf(stderr, "\n");
}

static void title_screen_update(ppu_context* ctx)
{
    // BLES00758 CTitleTask, vtable slot +0x14. State 3 polls the
    // "Press ... to continue" prompt before starting the transition out.
    constexpr uint32_t title_vtable = 0x006894B0u;
    constexpr uint32_t wait_for_continue = 3;
    const uint32_t self = static_cast<uint32_t>(ctx->gpr[3]);
    const bool is_title = ctx->gpr[2] == kModuleToc && valid_guest_ptr(self) &&
                          vm_read32(self) == title_vtable;
    if (is_title && vm_read32(self + 0x14) == wait_for_continue &&
        bakugan_input_exit_selection() != player::ExitDialog::Closed) {
        // The title increments this timer before launching the attract movie.
        // Suspend that countdown while the dialog owns the controls.
        const uint32_t idle_frames = vm_read32(self + 0x34);
        if (idle_frames)
            vm_write32(self + 0x34, idle_frames - 1);
    }
    func_0019CFF4(ctx);
    if (is_title)
        bakugan_input_observe_title_screen(vm_read32(self + 0x14) == wait_for_continue);
}

#ifdef BAKUGAN_LAN_BUILD
static void main_menu_task_update(ppu_context* ctx)
{
    constexpr uint32_t main_menu_vtable = bakugan::port_va(0x00688DC0u);
    const uint32_t self = static_cast<uint32_t>(ctx->gpr[3]);
    const bool is_menu = ctx->gpr[2] == kModuleToc && valid_guest_ptr(self) &&
                         vm_read32(self) == main_menu_vtable;
    if (!is_menu) {
        func_00194D6C(ctx);
        return;
    }

    const uint32_t state = vm_read32(self + 0x14u);
    // Always unlock native Row 3 (MY ROOM -> MULTIPLAYER) and hide its lock icon
    // (CMenuGroupWork at self+0x38, locked[5] at +0x19 -> Row 3 at self+0x54).
    if (state >= 1u) {
        vm_write8(self + 0x54u, 0);
    }

    const uint32_t cursor_mgr = self + 0x58u;
    const uint32_t cursor = vm_read32(cursor_mgr + 0x20u);
    const bool cursor_ok = valid_guest_ptr(cursor) && vm_read32(cursor + 0x0Cu) == 5u;

    if (state == 4u && cursor_ok) {
        if (bakugan::online_ui::consume_arena_dispatch_request()) {
            // Trigger original Battle Arena transition (MenuDispatch row 1).
            vm_write8(cursor + 0x18u, 1);
            vm_write32(cursor + 0x04u, 1u);
            vm_write32(self + 0x1Cu, 1u);
            func_00192830(ctx);
            return;
        }

        const int restore = bakugan::online_ui::consume_main_menu_restore_row();
        if (restore >= 0 && restore <= 4) {
            vm_write8(cursor + 0x18u, 1);
            vm_write32(cursor + 0x04u, static_cast<uint32_t>(restore));
            vm_write32(cursor_mgr + 0x2Cu, restore == 3 ? 0u : 3u);
            vm_write32(cursor_mgr + 0x30u, static_cast<uint32_t>(restore));
            vm_write8(cursor_mgr + 0x34u, 0);
        }

        const uint32_t help_slot = vm_read32(kModuleToc - 0x1CF0u);
        const uint32_t help_mgr = valid_guest_ptr(help_slot) ? vm_read32(help_slot) : 0u;
        const uint32_t ptr_slot = vm_read32(kModuleToc - 0x1CF8u);
        const uint32_t ptr_mgr = valid_guest_ptr(ptr_slot) ? vm_read32(ptr_slot) : 0u;
        const uint8_t saved_ptr_en = valid_guest_ptr(ptr_mgr) ? vm_read8(ptr_mgr + 0x12u) : 0u;
        const uint8_t saved_help_st = valid_guest_ptr(help_mgr) ? vm_read8(help_mgr + 0x68u) : 0u;

        if (bakugan::online_ui::overlay_is_modal()) {
            vm_write8(cursor_mgr + 0x34u, 0);
        }

        // func_00194D6C dispatches state 4 via tail-call trampoline to func_001932A8;
        // call func_001932A8 directly so Row 3 confirm is intercepted synchronously.
        func_001932A8(ctx);
        vm_write8(self + 0x54u, 0);

        // Intercept native Confirm on Row 3 (pad, keyboard, or mouse): cancel
        // the My Room transition cleanly and open the Multiplayer modal instead.
        if (vm_read32(self + 0x14u) == 5u && vm_read32(self + 0x1Cu) == 3u) {
            vm_write32(self + 0x14u, 4u);
            vm_write32(self + 0x1Cu, 0xFFFFFFFFu);
            vm_write8(self + 0x40u, 2);
            vm_write8(cursor_mgr + 0x34u, 0);
            if (valid_guest_ptr(ptr_mgr)) vm_write8(ptr_mgr + 0x12u, saved_ptr_en);
            if (valid_guest_ptr(help_mgr)) vm_write8(help_mgr + 0x68u, saved_help_st);
            bakugan::online_ui::open_mode_select_from_main_menu();
        }

        int cur_row = static_cast<int>(vm_read32(cursor + 0x04u));
        if (cur_row < 0) cur_row = 0;
        if (cur_row > 4) cur_row = 4;

        // Hide guest "My Room" bottom help text on Row 3 so our localized
        // Multiplayer description draws cleanly over the native bottom bar.
        if (cur_row == bakugan::online_ui::Controller::kMultiplayerMenuRow &&
            valid_guest_ptr(help_mgr)) {
            const uint8_t hst = vm_read8(help_mgr + 0x81u);
            if (hst != 0 && hst != 4) {
                vm_write8(help_mgr + 0x81u, 4);
                vm_write8(help_mgr + 0x82u, 0);
                vm_write8(help_mgr + 0x83u, 0);
            }
        }

        bakugan::online_ui::notify_main_menu(cellGcm_flip_request_count(), cur_row);
        return;
    }

    func_00194D6C(ctx);
    if (vm_read32(self + 0x14u) >= 1u) {
        vm_write8(self + 0x54u, 0);
    }
}

static void main_menu_dispatch_guard(ppu_context* ctx)
{
    constexpr uint32_t main_menu_vtable = bakugan::port_va(0x00688DC0u);
    const uint32_t self = static_cast<uint32_t>(ctx->gpr[3]);
    if (ctx->gpr[2] == kModuleToc && valid_guest_ptr(self) &&
        vm_read32(self) == main_menu_vtable && vm_read32(self + 0x1Cu) == 3u) {
        vm_write32(self + 0x14u, 4u);
        vm_write32(self + 0x1Cu, 0xFFFFFFFFu);
        vm_write8(self + 0x40u, 2);
        bakugan::online_ui::open_mode_select_from_main_menu();
        return;
    }
    func_00192830(ctx);
}

static void chara_select_task_update(ppu_context* ctx)
{
    constexpr uint32_t selector_vtable = bakugan::port_va(0x00689D08u);
    const uint32_t self = static_cast<uint32_t>(ctx->gpr[3]);
    if (ctx->gpr[2] == kModuleToc && valid_guest_ptr(self) &&
        vm_read32(self) == selector_vtable && vm_read32(self + 0x14) <= 14u) {
        bakugan::online_ui::notify_chara_select(cellGcm_flip_request_count());
    }
    func_001B6674(ctx);
}
#endif

#include "manual_lab.inc"

void bakugan_install_pc_input()
{
    ppu_register_function(0x0019CFF4, title_screen_update);
#ifdef BAKUGAN_LAN_BUILD
    rsx_d3d12_backend_set_ui_tex_override(bakugan::ui::patch_main_16_gtf_override);
    ppu_register_function(bakugan::port_va(0x00194D6Cu), main_menu_task_update);
    ppu_register_function(bakugan::port_va(0x00192830u), main_menu_dispatch_guard);
    ppu_register_function(bakugan::port_va(0x001B6674u), chara_select_task_update);
#endif
    ppu_register_function(0x00094768, trace_vibrate_call);
    ppu_register_function(0x002A6AA0, pointer_hid_update);
    ppu_register_function(0x002B4100, pointer_manager_frame);
    ppu_register_function(0x000411A0, autosave_popup_update);
    ppu_register_function(0x0003E64C, autosave_popup_close);
    ppu_register_function(bakugan::port_va(0x0040FF88u), pointer_draw_frame);
    ppu_register_function(0x002A1150, sys2d_update_frame);
    ppu_register_function(bakugan::port_va(0x0047F2B4u), chara_icon_item_update);
    ppu_register_function(0x002A64AC, ctx_pointer_enabled);
    ppu_register_function(bakugan::port_va(0x004452A4u), bakugan_select_task_thunk);
    ppu_register_function(0x00112288, bakugan_select_update);
    ppu_register_function(0x0003D2C0, bakugan_cursor_mgr_update);
    ppu_register_function(bakugan::port_va(0x003FED28u), tray_cursor_index);
    ppu_register_function(0x0017E270, shoot_battle_frame);
    ppu_register_function(0x002A7788, battle_left_stick);
    ppu_register_function(0x000FDFC8, ctx_battle_turn);
    ppu_register_function(0x000C1A70, ctx_battle_menu_prompts<func_000C1A70>);
    ppu_register_function(0x000C3478, ctx_battle_menu_prompts<func_000C3478>);
    ppu_register_function(0x000C44C0, ctx_battle_menu_prompts<func_000C44C0>);
    ppu_register_function(0x000C6234, ctx_battle_menu_prompts<func_000C6234>);
    ppu_register_function(0x00157CC4, ctx_ability_card_prompts);
    ppu_register_function(0x0015D668, ctx_gate_card_prompts);
    ppu_register_function(0x00177958, ctx_duel_prompts);
    ppu_register_function(0x000F2EC4, ctx_aiming);
    ppu_register_function(0x000E0484, ctx_rolling);
    ppu_register_function(0x000E8C68, ctx_throw);
    ppu_register_function(0x0017A0B4, ctx_power);
    ppu_register_function(0x00186100, ctx_sync);
    ppu_register_function(bakugan::port_va(0x004439C8u), ctx_arena);
    install_manual_lab();
}

static std::atomic<uint64_t> s_cutscene_tick{0};

bool bakugan::realtime_cutscene_active()
{
    const uint32_t flip = cellGcm_flip_request_count();
    const uint64_t tick = s_cutscene_tick.load(std::memory_order_relaxed);
    // The task publishes before the next flip. Allow for that flip and one
    // queued frame, then stop limiting as soon as the task stops updating.
    return tick && flip - static_cast<uint32_t>(tick - 1) <= 2 &&
           !rsx_d3d12_backend_video_active();
}

static void cutscene_task_update(ppu_context* ctx)
{
    const auto task = static_cast<uint32_t>(ctx->gpr[3]);
    // CutScene::CCutSceneTask drives the real-time timeline in states 0..3.
    // Its last state can still draw a fade before the task retires.
    constexpr uint32_t kCutSceneTaskVtable = bakugan::port_va(0x0068D8B0u);
    if (ctx->gpr[2] == kModuleToc && valid_guest_ptr(task) &&
        vm_read32(task) == kCutSceneTaskVtable && vm_read32(task + 0x14) <= 3)
        s_cutscene_tick.store(uint64_t{cellGcm_flip_request_count()} + 1, std::memory_order_relaxed);
    func_0024433C(ctx);
}

static void trace_boot_movies(ppu_context* ctx)
{
    const uint32_t self = (uint32_t)ctx->gpr[3];
    static uint32_t previous = ~0u;
    const uint32_t state = vm_read32(self + 0x14);
    if (state != previous) {
        fprintf(stderr, "[movie] boot sequence self=0x%08X state=%u\n", self, state);
        previous = state;
    }
    func_0019B8C4(ctx);
}

static void trace_movie_enter(ppu_context* ctx)
{
    fprintf(stderr, "[movie] enter self=0x%08X asset=0x%08X player=0x%08X\n",
            (uint32_t)ctx->gpr[3], vm_read32(ctx->gpr[3] + 0x2c),
            vm_read32(ctx->gpr[3] + 0x34));
    func_002AA48C(ctx);
    fprintf(stderr, "[movie] enter returned r3=0x%08X\n", (uint32_t)ctx->gpr[3]);
}

#include "ps3emu/ps3types.h"
#include "ps3emu/error_codes.h"

/* ---------------------------------------------------------------------------
 * PRX loading
 *
 * main.cpp calls this once, after the lifted function table is registered and
 * vm_base is live, before the game runs. A title that lifts a real system PRX
 * -- libsre, which is cellSpurs and cellSync -- loads its image into guest RAM
 * here and registers its exports. Most ports never need to: the HLE library
 * answers those modules instead.
 * -----------------------------------------------------------------------*/

/* ShadowLightDirection (EU 0x2EFB10 / US 0x2EFAA0) packs the 4-tap PCF step
 * into .w as filter_texels / guest_shadow_width (1024). Scale it to match the
 * enlarged host shadow map (1536 at 1080p, 2048 at 1440p, 4096 at 4K) with a
 * slight overlap (~1.65 host texels on default 1.4) so edges stay crisp
 * without exposing raw texel stair-stepping or 4-tap ghosting. */
static void shadow_light_dir_scaled_pcf(ppu_context* ctx)
{
    constexpr uint32_t kShadowMgrTocOffset = BAKUGAN_REGION_IS_NTSCU ? 0x2FB4u : 0x2FB8u;
    const uint32_t render_scale = rsx_d3d12_backend_render_scale();
    const uint32_t shadow_scale = (render_scale >= 300u) ? 400u : render_scale;
    if (shadow_scale <= 100u || ((1024u * shadow_scale + 50u) / 100u) > 4096u || !vm_base) {
        func_002EFB10(ctx);
        return;
    }
    const uint32_t toc = static_cast<uint32_t>(ctx->gpr[2]);
    const uint32_t slot = (toc >= 0x10000u && toc < 0xF0000000u)
                              ? vm_read32(toc + kShadowMgrTocOffset) : 0u;
    const uint32_t mgr = (slot >= 0x10000u && slot < 0xF0000000u) ? vm_read32(slot) : 0u;
    const uint32_t gfx = (mgr >= 0x10000u && mgr < 0xF0000000u) ? vm_read32(mgr + 0x5398u) : 0u;
    if (gfx < 0x10000u || gfx >= 0xF0000000u) {
        func_002EFB10(ctx);
        return;
    }
    const uint32_t filter_ea = gfx + 0xC10u + 0x20u;
    const uint32_t raw = vm_read32(filter_ea);
    float radius = 0.0f;
    std::memcpy(&radius, &raw, sizeof(radius));
    if (!std::isfinite(radius) || radius <= 0.0f) {
        func_002EFB10(ctx);
        return;
    }
    const float factor = std::min(1.0f, 118.0f / static_cast<float>(shadow_scale));
    const float scaled = radius * factor;
    uint32_t patched = 0u;
    std::memcpy(&patched, &scaled, sizeof(patched));
    vm_write32(filter_ea, patched);
    func_002EFB10(ctx);
    vm_write32(filter_ea, raw);
    static bool logged = false;
    if (!logged) {
        logged = true;
        fprintf(stderr, "[SHADOW] PCF filter step scaled for %u%% shadow map (radius %.3f -> %.3f guest texels)\n",
                shadow_scale, radius, scaled);
    }
}

extern "C" void ps3_load_prx_modules(void)
{
    ppu_register_function(bakugan::port_va(0x0024433Cu), cutscene_task_update);
#if defined(_WIN32) && !BAKUGAN_REGION_IS_NTSCU
    rsx_d3d12_backend_set_shadow_gap_repair(0x0F100000u, []() -> int {
        return bakugan::realtime_cutscene_active();
    });
#endif
    ppu_register_function(bakugan::port_va(0x002EFB10u), shadow_light_dir_scaled_pcf);
    if (getenv("BAKUGAN_VIDEO_TRACE"))
    {
        ppu_register_function(0x002AA48C, trace_movie_enter);
        ppu_register_function(0x0019B8C4, trace_boot_movies);
    }
}

/* ---------------------------------------------------------------------------
 * Example: Override a specific NID
 *
 * The module system resolves function imports by NID.  To replace a default
 * HLE stub with custom logic, register your function at init time.
 * -----------------------------------------------------------------------*/

/*
 * Example: override cellGcmSetFlipMode (NID 0xA53D12AE) to force vsync.
 *
 *   static void my_cellGcmSetFlipMode(u32 mode)
 *   {
 *       printf("[hook] cellGcmSetFlipMode: forcing VSYNC (was %u)\n", mode);
 *       // Force vsync regardless of what the game requested
 *       cellGcmSetFlipMode(CELL_GCM_DISPLAY_VSYNC);
 *   }
 *
 * Then in your init code:
 *
 *   ps3::modules::override_nid(0xA53D12AE,
 *       reinterpret_cast<void*>(my_cellGcmSetFlipMode));
 */

/* ---------------------------------------------------------------------------
 * Example: Hook into module loading
 *
 * You can intercept cellSysmoduleLoadModule to perform custom actions
 * when a particular module is loaded.
 * -----------------------------------------------------------------------*/

/*
 *   static s32 my_loadmodule_hook(u16 id)
 *   {
 *       printf("[hook] Module 0x%04X loaded\n", id);
 *
 *       if (id == CELL_SYSMODULE_AUDIO) {
 *           // Perform custom audio backend initialization
 *           init_my_audio_backend();
 *       }
 *
 *       // Call the original implementation
 *       return cellSysmoduleLoadModule(id);
 *   }
 */

/* ---------------------------------------------------------------------------
 * Game-specific patches
 *
 * Sometimes you need to patch recompiled code at specific addresses.
 * Use the patch system to modify behavior without editing generated code.
 * -----------------------------------------------------------------------*/

/*
 *   // Skip an integrity check at guest address 0x00812FA0
 *   ps3::patches::nop_range(0x00812FA0, 0x00812FB0);
 *
 *   // Replace a function call with a direct return
 *   ps3::patches::force_return(0x009A1000, 0);  // return 0
 */
