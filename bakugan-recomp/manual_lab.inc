// Included by stubs.cpp. No per-frame branch in the offline dispatcher.
#include "cellSaveData.h"

void register_manual_probes();
void bakugan_manual_release_input();

namespace manual_lab {
using bakugan::port_va;
constexpr uint32_t STRIDE = 0x3660;
constexpr uint32_t IMAGE = 0x3670;
constexpr uint32_t LOADER = 0x68C5B8;
constexpr uint32_t SELECTOR = 0x689D08;
constexpr uint32_t MAIN_MENU = 0x688DC0;
constexpr uint32_t REQUEST = 0x681800;
constexpr uint32_t LIMIT = 2048;
static FILE* log_file;
static char sources[2][128];
static bool creating_b;
static std::atomic<uint64_t> active_loader;
static std::atomic<bool> arena;

static bool range(uint32_t ptr, uint32_t size)
{
    return valid_guest_ptr(ptr) && size <= 0x40000000u - ptr &&
           (!ppu_vm_size || uint64_t(ptr) + size <= ppu_vm_size);
}

static bool instance(uint32_t ptr, uint32_t vt, uint32_t size)
{
    return !(ptr & 3) && range(ptr, size) && vm_read32(ptr) == port_va(vt);
}

// Check the loaded disc, including the regional code delta, before arming.
static bool layout_matches()
{
    constexpr uint32_t methods[][2] = {
        {0x688DD4, 0x194D6C}, {0x688DF4, 0x46E488}, {0x688DF8, 0x46E2C8},
        {0x688E4C, 0x46E7F8}, {0x688E50, 0x46E638}, {0x688ECC, 0x46F070},
        {0x688ED0, 0x46EEB0}, {0x689D1C, 0x1B6674}, {0x68C5CC, 0x20CEA4},
        {0x689CE8, 0x47DF28}, {0x689CEC, 0x47E118}, {0x689C70, 0x47E268},
        {0x689CC0, 0x47DF6C}, {0x689CC4, 0x47DFB0}, {0x681808, 0x18CB0},
        {0x689FE8, 0x47F2B4}, {0x685BD4, 0x0FDFC8},
    };
    for (const auto& method : methods) {
        const uint32_t opd = vm_read32(port_va(method[0]));
        if (!range(opd, 8) || vm_read32(opd) != port_va(method[1]) ||
            vm_read32(opd + 4) != kModuleToc) return false;
    }
    return true;
}

static uint32_t manager()
{
    const uint32_t base = vm_read32(kModuleToc - 0x7E5C);
    return range(base, 0x88) ? base + 0x50 : 0;
}

static uint32_t bank(uint32_t index)
{
    const uint32_t mgr = manager();
    if (!mgr || index >= 10) return 0;
    const uint32_t inner = vm_read32(mgr);
    if (!range(inner, 12)) return 0;
    const uint32_t base = vm_read32(inner + 8);
    return range(base, 0x60 + 10 * STRIDE) ? base + 0x60 + index * STRIDE : 0;
}

static int player(uint32_t value)
{
    return value < 4 ? int(value) : -1;
}

// Deduplicate polling without coalescing separate transfers to the same bank.
static void event(const char* task, uint32_t self, int state, int port = -1, int slot = -1,
                  int index = -1, uint32_t dst = 0, uint32_t size = 0, bool poll = false)
{
    struct Sample {
        const char* task;
        uint32_t self;
        int state, port, slot, index;
        uint32_t dst;
        bool operator==(const Sample&) const = default;
    };
    static std::mutex lock;
    static Sample samples[64]{};
    static unsigned next, count;
    std::lock_guard guard(lock);
    if (count >= LIMIT) return;
    if (poll) {
        Sample current{task, self, state, port, slot, index, dst};
        Sample* prev = nullptr;
        for (auto& s : samples)
            if (s.task == task && s.self == self && s.index == index) {
                prev = &s;
                break;
            }
        if (prev && *prev == current) return;
        if (!prev) prev = &samples[next++ % 64];
        *prev = current;
    }
    ++count;
    fprintf(log_file, "task=%s@%08X state=%d port=%d slot=%d bank=%d dst=%08X size=%u\n",
            task, self, state, port, slot, index, dst, size);
    fflush(log_file);
}

static void menu_item(uint32_t obj, bool creating)
{
    if (!range(obj, 0x10C)) return;
    const uint32_t vt = vm_read32(obj);
    const bool base = vt == port_va(0x688DF0);
    const bool item = vt == port_va(0x688E48);
    if (!base && !item && vt != port_va(0x688EC8)) return;
    const uint32_t action = obj + (base ? 0x104 : 0xF4);
    if (!instance(action, 0x688E20, 8)) return;
    const uint32_t row = vm_read32(action + 4);
    if (row < 5)
        event(base ? "CMenuBaseItem" : item ? "CMenuItem" : "CCursorItem",
              obj, creating ? int(row) : 10 + int(row), -1, -1, -1, 0, 0, true);
}

static void observe_banks(uint32_t self)
{
    for (unsigned i = 0; i < 4; ++i) {
        const uint32_t dst = bank(i);
        if (!dst) return;
        int flags = (vm_read8(dst + 0x2A) != 0) | ((vm_read8(dst + 0x362E) != 0) << 1);
        event("Bank", self, flags, -1, -1, i, dst, STRIDE, true);
    }
}

static int pick_manual(int, const CellSaveDataSlotInfo* slots, int count, int,
                       const char*, char* out, size_t capacity)
{
    bakugan_manual_release_input();
    if (count != 1 || !slots || !slots[0].dirName[0]) return 0;
    snprintf(out, capacity, "%s", slots[0].dirName);
    return 1;
}

// The load runs on another guest thread. Resolve the original userdata chain
// on that request, never change the process-wide root between players.
static void list_load(ppu_context* ctx)
{
    auto& r = ctx->gpr;
    const uint32_t user = uint32_t(r[10]);
    const uint64_t binding = active_loader.load();
    const uint32_t loader = uint32_t(binding);
    const char* root = nullptr;
    int port = -1, slot = -1;
    const bool manual = arena.load();
    if (manual) {
        root = ""; // Empty guest list through funcList, then the normal picker cancel branch.
        const uint32_t mgr = manager();
        const uint32_t op = mgr ? vm_read32(mgr + 0x28) : 0;
        int status = -1;
        if (ctx->gpr[2] == kModuleToc && instance(loader, LOADER, 0xE4) &&
            vm_read32(loader + 0x14) == 1) {
            port = player(vm_read32(loader + 0xCC));
            slot = player(vm_read32(loader + 0xC8));
            if (!mgr || vm_read32(mgr + 0xC) != 5 || !range(op, 0x120) ||
                vm_read32(op + 0x118) != 1 || vm_read32(op) != user)
                status = -2;
            else if (!instance(user, REQUEST, 0x98) || ctx->lr != port_va(0x18EAC) ||
                     r[6] != vm_read32(kModuleToc - 0x7E84) ||
                     r[7] != vm_read32(kModuleToc - 0x7E80) || r[8] != vm_read32(kModuleToc - 0x7E7C))
                status = -3;
            else if (port < 0 || port >= 2 || slot < 0 ||
                     uint32_t(binding >> 32) != uint32_t(port * 4 + slot))
                status = -4;
            else if (creating_b && port == 0) {
                // The only source here is the freshly created session's own save.
                root = nullptr;
                status = 1;
            }
            else if (!sources[port][0])
                status = 0;
            else {
                root = sources[port];
                status = 1;
            }
        }
        event("ListLoad2", loader, status, port, slot);
    }
    const s32 result = ps3_savedata_list_load_at(root, root ? pick_manual : nullptr, uint32_t(r[3]),
        reinterpret_cast<CellSaveDataSetList*>(uintptr_t(r[4])),
        reinterpret_cast<CellSaveDataSetBuf*>(uintptr_t(r[5])),
        reinterpret_cast<CellSaveDataListCallback>(uintptr_t(r[6])),
        reinterpret_cast<CellSaveDataStatCallback>(uintptr_t(r[7])),
        reinterpret_cast<CellSaveDataFileCallback>(uintptr_t(r[8])),
        uint32_t(r[9]), reinterpret_cast<void*>(uintptr_t(user)));
    if (manual) event("ListLoad2Result", loader, result, port, slot);
    r[3] = uint64_t(int64_t(result));
}

static void probe(ppu_context* ctx, uint32_t va, void (*original)(ppu_context*))
{
    const uint32_t self = uint32_t(ctx->gpr[3]);
    const uint32_t arg = uint32_t(ctx->gpr[4]);
    if (ctx->gpr[2] != kModuleToc || !range(self, 4)) {
        original(ctx);
        return;
    }
    if (va == 0x194D6C || va == 0x192830) {
        if (instance(self, MAIN_MENU, 0xB8)) {
            arena = false;
            active_loader = 0;
            const uint32_t state = vm_read32(self + 0x14);
            const uint32_t row = vm_read32(self + 0x1C);
            if (state <= 10) {
                event("CMainMenuTask", self, state, -1, -1, -1, 0, 0, true);
                const uint32_t count = vm_read32(self + 0x9C);
                const uint32_t current = vm_read32(self + 0x88);
                if (count > 0 && count <= 16 && current < count) {
                    event("MenuCount", self, int(count), -1, -1, -1, 0, 0, true);
                    event("MenuCursor", self, int(current), -1, -1, -1, 0, 0, true);
                }
                event(va == 0x192830 ? "MenuDispatch" : "MenuChoice", self,
                      row < 5 ? int(row) : -1, -1, -1, -1, 0, 0, va != 0x192830);
            }
        }
    } else if (va == 0x2BE214) {
        menu_item(arg, true);
    } else if (va >= 0x46E2C8 && va <= 0x46F070) {
        menu_item(self, false);
    } else if (va == 0x1B6674 || va == 0x1B529C) {
        if (instance(self, SELECTOR, 0x2F8)) {
            const uint32_t state = va == 0x1B6674 ? vm_read32(self + 0x14) : vm_read8(self + 0x2CD);
            const int port = player(vm_read8(self + 0x2CE));
            const int slot = port < 0 ? -1 : player(vm_read8(self + 0x24 + 10 * port));
            if (state <= (va == 0x1B6674 ? 14u : 7u)) {
                arena = true;
                event(va == 0x1B6674 ? "CCharaSelectTask" : "SelectAction", self, state,
                      port, slot, -1, 0, 0, true);
            }
        }
    } else if (va == 0x20D6C4) {
        active_loader = 0;
        const int port = player(uint32_t(ctx->gpr[8]));
        const int slot = player(uint32_t(ctx->gpr[6]));
        const bool selector = ctx->lr == port_va(0x1B5824) && arg >= 0x2F4 &&
            instance(arg - 0x2F4, SELECTOR, 0x2F8) && port >= 0 &&
            vm_read8(arg - 0x2F4 + 0x2CE) == port && slot >= 0 &&
            vm_read8(arg - 0x2F4 + 0x24 + 10 * port) == slot;
        original(ctx);
        if (selector && instance(self, LOADER, 0xE4) && vm_read32(self + 0x18) == arg &&
            player(vm_read32(self + 0xCC)) == port && player(vm_read32(self + 0xC8)) == slot) {
            event("LoadCtor", self, 0, port, slot);
            active_loader = (uint64_t(port * 4 + slot) << 32) | self;
        }
        return;
    } else if (va == 0x20CEA4 && instance(self, LOADER, 0xE4)) {
        const uint32_t state = vm_read32(self + 0x14);
        if (state <= 6) {
            event("CBACharacterLoadTask", self, state, player(vm_read32(self + 0xCC)),
                  player(vm_read32(self + 0xC8)), -1, 0, 0, true);
            observe_banks(self);
            if (state == 6 && uint32_t(active_loader.load()) == self) active_loader = 0;
        }
    } else if (va == 0x47E268 && instance(self, 0x689C68, 0x1C)) {
        const uint32_t state = vm_read32(self + 0x14);
        if (state <= 3)
            event("CSelectSaveWaitTask", self, state, -1, player(vm_read8(self + 0x18)), -1, 0, 0, true);
    } else if (arena && (va == 0x47DF28 || va == 0x47E118 || va == 0x47DF6C || va == 0x47DFB0)) {
        const bool full = va == 0x47DF28 || va == 0x47E118;
        const bool into = va == 0x47DF28 || va == 0x47DF6C;
        if (instance(self, full ? 0x689CE0 : 0x689CB8, 9)) {
            const uint32_t i = va == 0x47E118 ? 0 : vm_read8(self + 8);
            const uint32_t n = full ? 0x35F0 : 0x74;
            const uint32_t buf = vm_read32(self + 4);
            if (i < 10 && range(arg, 0xA0 + i * STRIDE + n) && range(buf, n))
                event(full ? "CSelectSaveDataCallBack" : "OpenState", self, into, -1, -1,
                      i, into ? arg + 0xA0 + i * STRIDE : buf, n);
        }
    } else if (arena && va == 0x1A220 && self == manager() && arg < 10) {
        original(ctx);
        const uint32_t dst = bank(arg);
        if (dst && uint32_t(ctx->gpr[3]) == dst)
            event("BankAccess", self, 1, -1, -1, arg, dst, STRIDE, true);
        return;
    } else if (arena && va == 0x20C8D8 && range(self, 0xC8)) {
        original(ctx);
        for (unsigned i = 0; i < 4; ++i) {
            const uint32_t dst = bank(i);
            if (dst) {
                const bool published = vm_read32(self + 0xB4 + i * 4) == dst + 0xB4;
                event("BankPublish", self, published, -1, -1, i, self + 0xB4 + i * 4, 4, true);
            }
        }
        return;
    } else if (arena && (va == 0x1EF50 || va == 0x1EABC) && range(self, 0x120) &&
               instance(vm_read32(self), REQUEST, 0x98)) {
        const uint32_t image = vm_read32(self + 0x10);
        const uint32_t i = vm_read32(self + 0x118) != 0;
        const bool valid = range(image, IMAGE) && vm_read32(image) == 0x424B4E00 &&
                           vm_read16(image + 4) == 5 && vm_read32(image + 8) == IMAGE;
        if (va == 0x1EF50) {
            event("BKNCheck", self, valid, -1, -1, i, 0, IMAGE);
        } else if (valid && bank(i)) {
            const uint32_t dst = bank(i);
            original(ctx);
            event("BKNBody", self, !memcmp(vm_base + dst, vm_base + image + 16, STRIDE),
                  -1, -1, i, dst, STRIDE);
            return;
        }
    }
    original(ctx);
}
} // namespace manual_lab

void manual_probe(ppu_context* ctx, uint32_t va, void (*original)(ppu_context*))
{
    manual_lab::probe(ctx, va, original);
}

bool bakugan_prepare_manual_lab()
{
    using namespace manual_lab;
    const char* flag = getenv("BAKUGAN_MANUAL_TRACE");
    if (!flag || !strcmp(flag, "0")) return true;
    const char* root = getenv("PS3_GAMEDATA_ROOT");
    constexpr char prefix[] = "diagnostics/manual-";
    if (strcmp(flag, "1") || !root || strncmp(root, prefix, sizeof(prefix) - 1)) return false;
    const char* id = root + sizeof(prefix) - 1;
    if (strlen(id) != 32 || strspn(id, "0123456789abcdef") != 32) return false;
    char path[128];
    snprintf(path, sizeof path, "%s/%s.ready", root, BAKUGAN_TITLE_ID);
    FILE* ready = fopen(path, "rb");
    if (!ready) return false;
    const int mode = fgetc(ready);
    fclose(ready);
    if ((mode != 'A' && mode != 'B' && mode != 'C') || !layout_matches()) return false;
    creating_b = mode == 'C';
    if (mode == 'A') snprintf(sources[0], sizeof sources[0], "%s/A", root);
    if (mode != 'C') snprintf(sources[1], sizeof sources[1], "%s/B", root);
    snprintf(path, sizeof path, "%s/manual.log", root);
    log_file = fopen(path, "wbx");
    if (!log_file) return false;
    event("ManualLab", 0, creating_b ? 2 : int(mode == 'A'));
    return true;
}

static void install_manual_lab()
{
    if (!manual_lab::log_file) return;
    register_manual_probes();
    ps3_hle_register_ctx(0x1DFBFDD6, "cellSaveDataListLoad2", manual_lab::list_load);
    // Keep the two existing input overrides as the actual implementations.
    ppu_register_function(bakugan::port_va(0x47F2B4), [](ppu_context* ctx) {
        using namespace manual_lab;
        const uint32_t self = uint32_t(ctx->gpr[3]);
        if (arena && ctx->gpr[2] == kModuleToc && instance(self, 0x689FE8, 0x119)) {
            const int owner = manual_lab::player(vm_read8(self + 0x118));
            static std::atomic<unsigned> observed;
            if (owner >= 0 && !(observed.fetch_or(1u << owner) & (1u << owner)))
                event("CharaIcon", self, 0, owner);
        }
        chara_icon_item_update(ctx);
    });
    ppu_register_function(bakugan::port_va(0x0FDFC8), [](ppu_context* ctx) {
        using namespace manual_lab;
        const uint32_t self = uint32_t(ctx->gpr[3]);
        if (arena && ctx->gpr[2] == kModuleToc && instance(self, 0x685BC0, 0xB0)) {
            const int slot = manual_lab::player(vm_read32(self + 0xAC));
            const uint32_t rec = slot < 0 ? 0 : battle_player_record(ctx, uint32_t(slot));
            if (range(rec, 0xA0))
                event("BattleTurn", self, vm_read8(rec + 0x9C) != 0, manual_lab::player(vm_read8(rec + 0x97)),
                      slot, -1, rec, 0xA0, true);
        }
        ctx_battle_turn(ctx);
    });
}
