#include "cellSaveData.h"
#include "rl_achievements.h"
#include "sceNpTrophy.h"

#include <array>
#include <atomic>
#include <cstdlib>

namespace {

void report_trophy(u32 id, int earlier)
{
    // RecompLauncher derives Mastered from the non-platinum trophies.
    if (id == 0)
        return;
    // A new guest context can reload the same trophies in this session.
    static std::array<std::atomic_bool, SCE_NP_TROPHY_MAX_NUM_TROPHIES> reported{};
    if (reported[id].exchange(true, std::memory_order_relaxed))
        return;
    if (earlier)
        rl_ach_native_earlier(id);
    else
        rl_ach_native(id);
}

} // namespace

void bakugan_install_trophies()
{
    // BLES00758, NPWR00874_00/TROPCONF.SFM. Each non-platinum ID is required by 0.
    static constexpr auto grades = [] {
        std::array<u8, 57> result{};
        result.fill(SCE_NP_TROPHY_GRADE_BRONZE);
        result[0] = SCE_NP_TROPHY_GRADE_PLATINUM;
        result[7] = result[26] = SCE_NP_TROPHY_GRADE_SILVER;
        result[11] = result[45] = SCE_NP_TROPHY_GRADE_GOLD;
        return result;
    }();

    ps3_trophy_unlock_fn notify = nullptr;
    if (const char* session = std::getenv("RL_SESSION"); session && *session) {
        rl_ach_set_info("bakugan-battle-brawlers-ps3-recomp", BAKUGAN_VERSION);
        if (rl_ach_init("ps3", nullptr, nullptr)) {
            notify = report_trophy;
            ps3_savedata_set_read_callback(rl_ach_save_loaded);
            if (std::getenv("PAD_REPLAY"))
                rl_ach_casual("input_replay");
        }
    }
    ps3_trophy_configure_set("NPWR00874", grades.data(), static_cast<u32>(grades.size()), notify);
}
