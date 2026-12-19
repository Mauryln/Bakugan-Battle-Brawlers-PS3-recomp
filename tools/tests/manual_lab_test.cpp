// Synthetic guest. No game executable, assets, window or physical save needed.
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <string>
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "port_region.h"
#include "cellSaveData.h"
#include "ps3emu/guest_call.h"

struct ppu_context {
    uint64_t gpr[32]{}, lr{};
};
constexpr uint32_t kModuleToc = 0x6BF858;
extern "C" {
uint32_t ppu_vm_size = 0x800000;
uint8_t* vm_base;
ps3_guest_caller_fn g_ps3_guest_caller;
int g_resv_store_active;
uint32_t g_ww_lo, g_ww_hi;
void ppu_resv_break_store(uint64_t) {}
void ps3_ww_report_inline(uint32_t, uint64_t, int) {}
void ps3_guest_stamp(uint32_t, uint32_t) {}
int spu_coh_is_reserved(uint32_t) { return 0; }
void spu_lockline_lock() {}
void spu_lockline_unlock() {}
void spu_coh_notify_write(uint32_t) {}
}
static bool valid_guest_ptr(uint32_t p) { return p >= 0x10000 && p < 0x40000000; }
static uint8_t vm_read8(uint32_t p) { return vm_base[p]; }
static uint16_t vm_read16(uint32_t p) { return uint16_t(vm_base[p] * 256 + vm_base[p + 1]); }
static uint32_t vm_read32(uint32_t p) { return (uint32_t(vm_read16(p)) << 16) | vm_read16(p + 2); }
static void put(uint32_t p, uint32_t n)
{
    for (int i = 3; i >= 0; --i, n >>= 8) vm_base[p + i] = uint8_t(n);
}
static void check(bool ok)
{
    if (!ok) std::abort();
}
static int calls;
static void original(ppu_context*) { ++calls; }
static void ppu_register_function(uint64_t, void (*)(ppu_context*)) { ++calls; }
static void ctx_battle_turn(ppu_context*) {}
static void chara_icon_item_update(ppu_context*) {}
static uint32_t battle_player_record(ppu_context*, uint32_t) { return 0; }
extern "C" void ps3_hle_register_ctx(uint32_t, const char*, void (*)(ppu_context*)) { ++calls; }
void register_manual_probes() { ++calls; }
static std::string sequence;
void bakugan_manual_release_input() { sequence += 'R'; }
static int cancel_picker(int, const CellSaveDataSlotInfo*, int, int, const char*, char*, size_t)
{
    bakugan_manual_release_input();
    return 0;
}
constexpr uint32_t LIST = 0x11000, BUF = 0x12000, PAYLOAD = 0x90000;
static unsigned listed;
static bool empty_rejected;
static void guest(uint32_t opd, uint64_t result, uint64_t get, uint64_t set,
                  uint64_t, uint64_t, uint64_t, uint64_t, uint64_t)
{
    if (opd == 0x10100) {
        sequence += 'L';
        listed = vm_read32(get + 4);
        check(listed <= 1 && vm_read32(get) == listed);
        if (!listed && empty_rejected) put(result, uint32_t(CELL_SAVEDATA_CBRESULT_ERR_NODATA));
    } else if (opd == 0x10200) {
        sequence += 'S';
    } else {
        check(opd == 0x10300);
        sequence += 'F';
        if (vm_read32(get)) {
            check(vm_read32(get) == 0x3670);
            put(result, CELL_SAVEDATA_CBRESULT_OK_LAST);
        } else {
            put(set, CELL_SAVEDATA_FILEOP_READ);
            put(set + 8, CELL_SAVEDATA_FILETYPE_NORMALFILE);
            put(set + 28, 0x14000);
            put(set + 36, 0x3670);
            put(set + 40, 0x3670);
            put(set + 44, PAYLOAD);
        }
    }
}
#include "manual_lab.inc"

int main()
{
    using namespace manual_lab;
    namespace fs = std::filesystem;
    vm_base = static_cast<uint8_t*>(VirtualAlloc(nullptr, ppu_vm_size, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
    check(vm_base && cellSaveData_set_scratch_region(0x100000, 0x20000) == 0);
    const auto path = fs::temp_directory_path() / ("manual-fixture-" + std::to_string(GetCurrentProcessId()));
    check(fs::create_directory(path));
    _putenv_s("PS3_GAMEDATA_ROOT", path.string().c_str());
    _putenv_s("PS3_SAVEDATA_CHOICE", "");
    _putenv_s("PS3_SAVEDATA_HIDE_LOAD", "");
    for (int i = 0; i < 2; ++i) {
        auto root = path / (i ? "B" : "A");
        auto dir = root / (BAKUGAN_TITLE_ID "-PLAYER-DATA-0" + std::to_string(i));
        check(fs::create_directories(dir));
        std::ofstream(dir / "PARAM.SFO").put('X');
        std::ofstream(dir / "PLAYER.BIN", std::ios::binary) << std::string(0x3670, i ? 'B' : 'A');
        check(root.string().size() < sizeof sources[i]);
        strcpy(sources[i], root.string().c_str());
    }
    put(BUF, 4);
    put(BUF + 4, 4);
    put(BUF + 32, 1024);
    put(BUF + 36, 0x15000);
    strcpy(reinterpret_cast<char*>(vm_base + 0x14000), "PLAYER.BIN");
    g_ps3_guest_caller = guest;
    ps3_savedata_set_chooser(cancel_picker);
    auto cancel = cellSaveDataListLoad2(0, (CellSaveDataSetList*)LIST, (CellSaveDataSetBuf*)BUF,
        (CellSaveDataListCallback)0x10100, (CellSaveDataStatCallback)0x10200,
        (CellSaveDataFileCallback)0x10300, 0, nullptr);
    const auto cancelled = sequence;
    check(cancel == 1 && cancelled == "LR");
    install_manual_lab();
    check(!calls);
    log_file = tmpfile();
    check(log_file != nullptr);
    ppu_context ctx;
    auto& r = ctx.gpr;
    constexpr uint32_t menu = 0x20000, loader = 0x30000, op = 0x40000, user = 0x50000;
    constexpr uint32_t mgr = 0x60000, select = 0x70000, cb = 0x80000;
    r[3] = menu;
    put(menu, MAIN_MENU);
    manual_probe(&ctx, 0x194D6C, original);
    r[2] = kModuleToc;
    r[3] = ppu_vm_size - 4;
    manual_probe(&ctx, 0x194D6C, original);
    r[3] = select;
    manual_probe(&ctx, 0x194D6C, original);
    check(calls == 3 && ftell(log_file) == 0);
    r[3] = menu;
    put(menu + 0x9C, 5);
    put(menu + 0x88, 3);
    for (int i = 0; i < 100; ++i) manual_probe(&ctx, 0x194D6C, original);
    check(calls == 103);
    put(select, SELECTOR);
    r[3] = select;
    manual_probe(&ctx, 0x1B6674, original);
    put(kModuleToc - 0x7E5C, mgr - 0x50);
    put(mgr + 0x28, op);
    put(mgr + 0xC, 5);
    put(op, user);
    put(op + 0x118, 1);
    put(user, REQUEST);
    put(loader, LOADER);
    put(loader + 0x14, 1);
    put(loader + 0x18, select + 0x2F4);
    put(kModuleToc - 0x7E84, 0x10100);
    put(kModuleToc - 0x7E80, 0x10200);
    put(kModuleToc - 0x7E7C, 0x10300);
    sources[0][0] = 0;
    auto load = [&](int port, int slot, bool stale = false) {
        sequence.clear();
        memset(vm_base + PAYLOAD, '-', IMAGE);
        vm_base[select + 0x2CE] = uint8_t(port);
        vm_base[select + 0x24 + 10 * port] = uint8_t(slot);
        put(loader + 0xCC, port);
        put(loader + 0xC8, slot);
        r[3] = loader;
        r[4] = select + 0x2F4;
        r[6] = slot;
        r[8] = port;
        ctx.lr = 0x1B5824;
        manual_probe(&ctx, 0x20D6C4, original);
        ctx.lr = 0x18EAC;
        r[3] = 0;
        r[4] = LIST;
        r[5] = BUF;
        r[6] = 0x10100;
        r[7] = 0x10200;
        r[8] = 0x10300;
        r[10] = stale ? user + 4 : user;
        list_load(&ctx);
        if (r[3] == cancel)
            check(sequence == cancelled && !listed && vm_base[PAYLOAD] == '-');
        else
            check(r[3] == 0 && sequence == "LRSFF" && listed == 1);
        check(vm_base[PAYLOAD + IMAGE - 1] == vm_base[PAYLOAD]);
        return vm_base[PAYLOAD];
    };
    check(load(0, 0) == '-' && load(1, 1) == 'B' && load(0, 0) == '-');
    empty_rejected = true;
    check(load(0, 0) == '-' && load(1, 1) == 'B');
    empty_rejected = false;
    strcpy(sources[0], (path / "A").string().c_str());
    check(load(1, 0) == 'B' && load(0, 1) == 'A');
    check(load(1, 1, true) == '-' && load(2, 2) == '-');
    check(load(0, 0) == 'A' && load(1, 1) == 'B');
    put(cb, 0x689CE0);
    put(cb + 4, 0xA0000);
    vm_base[cb + 8] = 1;
    r[3] = cb;
    r[4] = 0x90000;
    manual_probe(&ctx, 0x47DF28, original);
    manual_probe(&ctx, 0x47E118, original);
    for (unsigned i = 0; i < LIMIT + 5; ++i) event("Poll", 0, 0);
    rewind(log_file);
    char line[256];
    unsigned rows = 0, cursors = 0;
    bool into = false, out = false;
    while (fgets(line, sizeof line, log_file)) {
        ++rows;
        if (strstr(line, "MenuCursor@00020000 state=3")) ++cursors;
        into |= strstr(line, "bank=1 dst=00093700 size=13808") != nullptr;
        out |= strstr(line, "bank=0 dst=000A0000 size=13808") != nullptr;
    }
    check(rows == LIMIT && cursors == 1 && into && out);
    fclose(log_file);
    fs::remove_all(path);
    VirtualFree(vm_base, 0, MEM_RELEASE);
    puts("ManualLabTest OK");
}
