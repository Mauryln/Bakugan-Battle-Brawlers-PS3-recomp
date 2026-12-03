#include "cellSaveData.h"
#include "cellSysutil.h"
#include "ps3emu/endian.h"
#include "ps3emu/guest_call.h"
#include "rl_achievements.h"
#include "sceNpTrophy.h"

#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <vector>

#define CHECK(condition) do {                                                  \
    if (!(condition)) {                                                       \
        std::fprintf(stderr, "line %d: %s\n", __LINE__, #condition);             \
        std::exit(1);                                                         \
    }                                                                         \
} while (0)

alignas(16) static std::array<u8, 65536> guest_memory;
static std::vector<u64> statuses;
static void (*savedata_read)();

extern "C" {
u8* vm_base = guest_memory.data();
u32 ppu_vm_size = static_cast<u32>(guest_memory.size());
int g_resv_store_active;
u32 g_ww_lo, g_ww_hi;
void ppu_resv_break_store(u64) {}
void ps3_ww_report_inline(u32, u64, int) {}
int spu_coh_is_reserved(u32) { return 0; }
void spu_coh_notify_write(u32) {}
void cellMsgDialog_tick() {}
void np_psnr_pump() {}
const char* cellGame_get_title_id() { return "BLES00758"; }
void vm_write8(u64 address, u8 value) { guest_memory.at(address) = value; }
void vm_write32(u64 address, u32 value)
{
    const u32 be = ps3_bswap32(value);
    CHECK(address <= guest_memory.size() - sizeof(be));
    std::memcpy(vm_base + address, &be, sizeof(be));
}
void spu_lockline_lock() {}
void spu_lockline_unlock() {}
void ps3_savedata_set_read_callback(void (*callback)()) { savedata_read = callback; }
}

void bakugan_install_trophies();

template <typename T> T* guest(u32 ea)
{
    return reinterpret_cast<T*>(static_cast<uintptr_t>(ea));
}

static void trophy_status(u32 opd, u64 context, u64 status, u64 completed, u64 total,
                          u64 arg, u64, u64, u64)
{
    CHECK(opd == 0x300 && (context == 1 || context == 2) && arg == 0xcafe);
    CHECK(completed == 0 && total == 0);
    statuses.push_back(status);
}

int main()
{
    const char* root = std::getenv("PS3_GAMEDATA_ROOT");
    CHECK(root && *root);
    bakugan_install_trophies();
    if (std::getenv("RL_SESSION")) {
        CHECK(savedata_read);
        savedata_read();
    }
    std::memcpy(vm_base + 0x100, "NPWR00874", 10);
    g_ps3_guest_caller = trophy_status;
    CHECK(sceNpTrophyInit(nullptr, 0, 0, 0) == CELL_OK);
    const auto open_context = [](s32 context) {
        CHECK(sceNpTrophyCreateContext(guest<SceNpTrophyContext>(0x200),
              guest<SceNpCommunicationId>(0x100), nullptr, 0) == CELL_OK);
        CHECK(sceNpTrophyCreateHandle(guest<SceNpTrophyHandle>(0x204)) == CELL_OK);
        CHECK(vm_base[0x203] == context && vm_base[0x207] == context);
        CHECK(sceNpTrophyRegisterContext(context, context, 0x300, 0xcafe, 0) == CELL_OK);
        CHECK((statuses == std::vector<u64>{SCE_NP_TROPHY_STATUS_INSTALLED}));
        CHECK(cellSysutilCheckCallback() == CELL_OK);
        CHECK(cellSysutilCheckCallback() == CELL_OK);
        CHECK((statuses == std::vector<u64>{SCE_NP_TROPHY_STATUS_INSTALLED,
                                           SCE_NP_TROPHY_STATUS_PROCESSING_COMPLETE}));
        statuses.clear();
    };

    open_context(1);
    CHECK(sceNpTrophyGetGameInfo(1, 1, guest<SceNpTrophyGameDetails>(0x1000), nullptr) == CELL_OK);
    CHECK(vm_base[0x1003] == 57 && vm_base[0x1007] == 1 && vm_base[0x100b] == 2 &&
          vm_base[0x100f] == 2 && vm_base[0x1013] == 52);
    CHECK(sceNpTrophyUnlockTrophy(1, 1, 0, nullptr) == SCE_NP_TROPHY_ERROR_PLATINUM_CANNOT_UNLOCK);
    CHECK(sceNpTrophyUnlockTrophy(1, 1, 57, nullptr) == SCE_NP_TROPHY_ERROR_INVALID_ARGUMENT);
    CHECK(sceNpTrophyUnlockTrophy(1, 1, 7, nullptr) == SCE_NP_TROPHY_ERROR_ALREADY_UNLOCKED);
    if (std::getenv("BAKUGAN_TEST_PLATINUM")) {
        vm_base[0x20b] = 0xff;
        CHECK(sceNpTrophyUnlockTrophy(1, 1, 11, guest<SceNpTrophyId>(0x208)) == CELL_OK);
        CHECK(vm_base[0x20b] == 0);
        CHECK(sceNpTrophyTerm() == CELL_OK);
        return 0;
    }

    open_context(2);
    CHECK(sceNpTrophyUnlockTrophy(1, 1, 11, guest<SceNpTrophyId>(0x208)) == CELL_OK);
    CHECK(vm_base[0x208] == 0xff && vm_base[0x20b] == 0xff);
    CHECK(sceNpTrophyUnlockTrophy(1, 1, 11, nullptr) == SCE_NP_TROPHY_ERROR_ALREADY_UNLOCKED);

    const auto temp = std::filesystem::path(root) / "trophies/NPWR00874.json.tmp";
    CHECK(std::filesystem::create_directory(temp));
    CHECK(sceNpTrophyUnlockTrophy(2, 2, 26, nullptr) == SCE_NP_TROPHY_ERROR_PROCESSING);
    CHECK(std::filesystem::remove(temp));
    CHECK(sceNpTrophyUnlockTrophy(2, 2, 26, nullptr) == CELL_OK);
    CHECK(sceNpTrophyDestroyContext(1) == CELL_OK && sceNpTrophyDestroyHandle(1) == CELL_OK);
    open_context(1);
    CHECK(sceNpTrophyGetTrophyUnlockState(1, 1, guest<SceNpTrophyFlagArray>(0x220),
          guest<u32>(0x230)) == CELL_OK);
    CHECK(vm_base[0x223] == 0x80 && vm_base[0x222] == 0x08 && vm_base[0x220] == 0x04);
    CHECK(vm_base[0x233] == 57);
    CHECK(sceNpTrophyTerm() == CELL_OK);
    if (savedata_read)
        rl_ach_shutdown();
}
