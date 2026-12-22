#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include "challenge_mode.h"
#include "port_region.h"

extern "C" uint8_t *vm_base;
extern "C" void ppu_register_function(uint64_t, void (*)(ppu_context *));

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace bakugan {

bool NuzlockeTracker::is_lost(uint32_t species, uint32_t attr) const {
    return std::find(lost.begin(), lost.end(), LostBakugan{species, attr}) != lost.end();
}

bool NuzlockeTracker::mark_lost(uint32_t species, uint32_t attr) {
    if (is_leonidas_species(species) || is_lost(species, attr))
        return false;
    lost.push_back({species, attr});
    return true;
}

void NuzlockeTracker::reset_match_locks() {
    locked_ = {};
    used_since_lock_ = {};
}

void NuzlockeTracker::on_miss_or_ringout(uint32_t slot) {
    if (slot >= 3u)
        return;
    locked_[slot] = true;
    used_since_lock_[slot] = false;
    // If all 3 slots ended up locked simultaneously, release the cycle.
    if (locked_[0] && locked_[1] && locked_[2])
        reset_match_locks();
}

void NuzlockeTracker::on_slot_used(uint32_t slot) {
    if (slot >= 3u)
        return;
    used_since_lock_[slot] = true;
    bool all_others_used = true;
    for (uint32_t i = 0; i < 3u; ++i) {
        if (!locked_[i] && !used_since_lock_[i])
            all_others_used = false;
    }
    if (all_others_used)
        reset_match_locks();
}

bool NuzlockeTracker::can_select_slot(uint32_t slot) const {
    return slot < 3u && !locked_[slot];
}

bool NuzlockeTracker::save_sidecar(const std::wstring &path) const {
    if (path.empty())
        return false;
    std::error_code ec;
    const auto parent = std::filesystem::path(path).parent_path();
    if (!parent.empty())
        std::filesystem::create_directories(parent, ec);

    std::ostringstream oss;
    oss << "{\n"
        << "  \"format\": 1,\n"
        << "  \"mode\": \"" << challenge_mode_name(mode) << "\",\n"
        << "  \"seed\": " << seed << ",\n"
        << "  \"lost_bakugan\": [";
    for (size_t i = 0; i < lost.size(); ++i) {
        if (i > 0)
            oss << ", ";
        oss << "{\"species\": " << lost[i].species << ", \"attr\": " << lost[i].attr << "}";
    }
    oss << "]\n}\n";
    const std::string json = oss.str();

    const std::wstring tmp = path + L".tmp";
    {
        std::ofstream out(std::filesystem::path(tmp), std::ios::binary | std::ios::trunc);
        if (!out)
            return false;
        out.write(json.data(), static_cast<std::streamsize>(json.size()));
        out.flush();
        if (!out)
            return false;
    }
    if (!MoveFileExW(tmp.c_str(), path.c_str(),
                     MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        DeleteFileW(tmp.c_str());
        return false;
    }
    return true;
}

static bool parse_u32_after(const std::string &src, const char *key, size_t start, uint32_t &out) {
    const size_t pos = src.find(key, start);
    if (pos == std::string::npos)
        return false;
    size_t i = pos + std::strlen(key);
    while (i < src.size() && (src[i] == ' ' || src[i] == '\t' || src[i] == ':' || src[i] == '"'))
        ++i;
    char *end = nullptr;
    unsigned long v = std::strtoul(src.c_str() + i, &end, 10);
    if (end == src.c_str() + i)
        return false;
    out = static_cast<uint32_t>(v);
    return true;
}

bool NuzlockeTracker::load_sidecar(const std::wstring &path) {
    std::ifstream in(std::filesystem::path(path), std::ios::binary);
    if (!in)
        return false;
    std::ostringstream oss;
    oss << in.rdbuf();
    const std::string text = oss.str();

    const size_t mode_pos = text.find("\"mode\"");
    if (mode_pos != std::string::npos) {
        const size_t colon = text.find(':', mode_pos);
        const size_t q1 = colon != std::string::npos ? text.find('"', colon) : std::string::npos;
        const size_t q2 = q1 != std::string::npos ? text.find('"', q1 + 1) : std::string::npos;
        if (q1 != std::string::npos && q2 != std::string::npos)
            mode = parse_challenge_mode(text.substr(q1 + 1, q2 - q1 - 1));
    }
    parse_u32_after(text, "\"seed\"", 0, seed);

    lost.clear();
    size_t cursor = text.find("\"lost_bakugan\"");
    while (cursor != std::string::npos) {
        const size_t sp_key = text.find("\"species\"", cursor);
        if (sp_key == std::string::npos)
            break;
        uint32_t sp = 0, attr = 0;
        if (!parse_u32_after(text, "\"species\"", sp_key, sp))
            break;
        if (!parse_u32_after(text, "\"attr\"", sp_key, attr))
            break;
        if (!is_leonidas_species(sp) && !is_lost(sp, attr))
            lost.push_back({sp, attr});
        cursor = sp_key + 9u;
    }
    return true;
}

static NuzlockeTracker g_tracker;
static std::wstring g_sidecar_path;
static uint32_t g_last_battle_self = 0;
static uint32_t g_last_bp = 0;
static bool g_have_last_bp = false;
static uint32_t g_rng_state = 0;
static HMODULE g_plugin_module = nullptr;
static const challenge_plugin::PluginApi *g_plugin = nullptr;
static challenge_plugin::HostApi g_host_api{};

static uint32_t challenge_host_port_va(uint32_t eu_va) {
    return bakugan::port_va(eu_va);
}

static bool try_load_challenge_plugin(const std::wstring &data_root, uint8_t *vm, size_t vm_sz) {
    g_plugin = nullptr;
    std::vector<std::filesystem::path> candidates;
    if (!data_root.empty())
        candidates.emplace_back(std::filesystem::path(data_root) / L"mods" / L"challenge_mode" / L"BakuganChallenge.dll");
    wchar_t exe_buf[MAX_PATH]{};
    const DWORD n = GetModuleFileNameW(nullptr, exe_buf, MAX_PATH);
    if (n > 0 && n < MAX_PATH) {
        const auto exe_dir = std::filesystem::path(exe_buf).parent_path();
        candidates.emplace_back(exe_dir / L"mods" / L"challenge_mode" / L"BakuganChallenge.dll");
        candidates.emplace_back(exe_dir / L"bundled_mods" / L"challenge_mode" / L"BakuganChallenge.dll");
    }
    std::error_code ec;
    for (const auto &dll : candidates) {
        if (!std::filesystem::is_regular_file(dll, ec))
            continue;
        HMODULE mod = LoadLibraryW(dll.c_str());
        if (!mod)
            continue;
        auto getter = reinterpret_cast<challenge_plugin::GetApiFn>(
            GetProcAddress(mod, "bakugan_challenge_api"));
        const challenge_plugin::PluginApi *api = getter ? getter() : nullptr;
        if (!api || api->api_version != challenge_plugin::kApiVersion) {
            FreeLibrary(mod);
            continue;
        }
        g_plugin_module = mod;
        g_plugin = api;
        g_host_api = {};
        g_host_api.api_version = challenge_plugin::kApiVersion;
        g_host_api.is_ntscu = BAKUGAN_REGION_IS_NTSCU ? 1u : 0u;
        g_host_api.vm_base = vm;
        g_host_api.vm_size = vm_sz;
        g_host_api.register_ppu_hook = &ppu_register_function;
        g_host_api.port_va = &challenge_host_port_va;
        std::printf("[challenge] loaded external BakuganChallenge.dll (api v%u)\n", api->api_version);
        return true;
    }
    return false;
}

static std::wstring utf8_to_wide_path(const char *text) {
    if (!text || !*text)
        return {};
    int n = MultiByteToWideChar(CP_UTF8, 0, text, -1, nullptr, 0);
    UINT cp = CP_UTF8;
    if (n <= 1) {
        cp = CP_ACP;
        n = MultiByteToWideChar(cp, 0, text, -1, nullptr, 0);
    }
    if (n <= 1)
        return {};
    std::wstring out(static_cast<size_t>(n - 1), L'\0');
    MultiByteToWideChar(cp, 0, text, -1, out.data(), n);
    std::replace(out.begin(), out.end(), L'/', L'\\');
    return out;
}

static bool is_sidecar_filename(const std::wstring &name) {
    return _wcsicmp(name.c_str(), L"challenge_mode.json") == 0 ||
           _wcsicmp(name.c_str(), L"challenge_mode.json.tmp") == 0;
}

static bool find_next_free_slot_dir(const std::filesystem::path &parent_dir,
                                    const std::string &src_dir_name,
                                    std::string &out_dir_name,
                                    std::filesystem::path &out_path) {
    const size_t len = src_dir_name.size();
    if (parent_dir.empty() || len < 3 || len >= 32)
        return false;
    if (src_dir_name[len - 3] != '-' ||
        src_dir_name[len - 2] < '0' || src_dir_name[len - 2] > '9' ||
        src_dir_name[len - 1] < '0' || src_dir_name[len - 1] > '9')
        return false;

    const std::string base = src_dir_name.substr(0, len - 2);
    for (int i = 0; i < 100; ++i) {
        char cand[32]{};
        std::snprintf(cand, sizeof(cand), "%s%02d", base.c_str(), i);
        if (std::strlen(cand) >= 32)
            return false;
        const std::filesystem::path cand_path = parent_dir / cand;
        std::error_code ec;
        if (!std::filesystem::exists(cand_path, ec) && !ec) {
            out_dir_name = cand;
            out_path = cand_path;
            return true;
        }
    }
    return false;
}

ChallengeMode read_slot_challenge_mode(const std::wstring &slot_dir) {
    if (slot_dir.empty())
        return ChallengeMode::Normal;
    NuzlockeTracker tmp;
    if (!tmp.load_sidecar(slot_dir + L"\\challenge_mode.json"))
        return ChallengeMode::Normal;
    return tmp.mode;
}

bool clone_save_slot_for_mode(const std::wstring &src_slot_dir,
                              const std::string &src_dir_name,
                              ChallengeMode target_mode,
                              uint32_t seed,
                              std::string &out_new_dir_name,
                              std::wstring &out_new_slot_dir) {
    if (src_slot_dir.empty())
        return false;
    const std::filesystem::path src_path(src_slot_dir);
    std::filesystem::path dst_path;
    std::string new_name;
    if (!find_next_free_slot_dir(src_path.parent_path(), src_dir_name, new_name, dst_path))
        return false;

    std::error_code ec;
    if (!std::filesystem::create_directories(dst_path, ec) || ec)
        return false;

    for (const auto &entry : std::filesystem::directory_iterator(src_path, ec)) {
        if (ec) {
            std::filesystem::remove_all(dst_path, ec);
            return false;
        }
        if (!entry.is_regular_file(ec) || ec)
            continue;
        const std::wstring fname = entry.path().filename().wstring();
        if (is_sidecar_filename(fname))
            continue;
        std::filesystem::copy_file(entry.path(), dst_path / fname,
                                   std::filesystem::copy_options::overwrite_existing, ec);
        if (ec) {
            std::filesystem::remove_all(dst_path, ec);
            return false;
        }
    }

    if (target_mode != ChallengeMode::Normal) {
        NuzlockeTracker stamp;
        stamp.mode = target_mode;
        stamp.seed = seed;
        if (!stamp.save_sidecar((dst_path / L"challenge_mode.json").wstring())) {
            std::filesystem::remove_all(dst_path, ec);
            return false;
        }
    }

    out_new_dir_name = std::move(new_name);
    out_new_slot_dir = dst_path.wstring();
    return true;
}

bool allocate_fresh_slot_for_mode(const std::wstring &src_slot_dir,
                                  const std::string &src_dir_name,
                                  ChallengeMode target_mode,
                                  uint32_t seed,
                                  std::string &out_new_dir_name,
                                  std::wstring &out_new_slot_dir) {
    if (src_slot_dir.empty())
        return false;
    const std::filesystem::path src_path(src_slot_dir);
    std::filesystem::path dst_path;
    std::string new_name;
    if (!find_next_free_slot_dir(src_path.parent_path(), src_dir_name, new_name, dst_path))
        return false;

    std::error_code ec;
    if (!std::filesystem::create_directories(dst_path, ec) || ec)
        return false;

    if (target_mode != ChallengeMode::Normal) {
        NuzlockeTracker stamp;
        stamp.mode = target_mode;
        stamp.seed = seed;
        if (!stamp.save_sidecar((dst_path / L"challenge_mode.json").wstring())) {
            std::filesystem::remove_all(dst_path, ec);
            return false;
        }
    }

    out_new_dir_name = std::move(new_name);
    out_new_slot_dir = dst_path.wstring();
    return true;
}

void challenge_bind_slot(const std::wstring &slot_dir) {
    g_sidecar_path = slot_dir.empty() ? L"" : (slot_dir + L"\\challenge_mode.json");
    if (g_tracker.mode == ChallengeMode::Normal || g_sidecar_path.empty())
        return;

    const ChallengeMode active = g_tracker.mode;
    const uint32_t fallback_seed = g_tracker.seed;
    NuzlockeTracker tmp;
    if (tmp.load_sidecar(g_sidecar_path) && tmp.mode == active) {
        g_tracker.lost = std::move(tmp.lost);
        if (tmp.seed != 0u)
            g_tracker.seed = tmp.seed;
        g_rng_state = g_tracker.seed;
    } else {
        g_tracker.lost.clear();
        g_tracker.seed = fallback_seed;
        g_rng_state = g_tracker.seed;
        g_tracker.save_sidecar(g_sidecar_path);
    }
}

void challenge_on_savedata_complete(int is_save, const char *dir_name, const char *save_path) {
    if (g_plugin && g_plugin->on_savedata_complete) {
        g_plugin->on_savedata_complete(is_save, dir_name, save_path);
        return;
    }
    (void)dir_name;
    const std::wstring slot_dir = utf8_to_wide_path(save_path);
    if (slot_dir.empty())
        return;
    if (is_save != 0) {
        if (g_tracker.mode != ChallengeMode::Normal) {
            g_sidecar_path = slot_dir + L"\\challenge_mode.json";
            g_tracker.save_sidecar(g_sidecar_path);
        }
    } else {
        challenge_bind_slot(slot_dir);
    }
}

void challenge_init(const std::wstring &data_root, uint8_t *vm_base, size_t vm_size) {
    const char *mode_env = std::getenv("PS3_CHALLENGE_MODE");
    const ChallengeMode requested = (mode_env && *mode_env)
                                        ? parse_challenge_mode(mode_env)
                                        : ChallengeMode::Normal;
    uint32_t seed = 0;
    if (const char *seed_env = std::getenv("PS3_CHALLENGE_SEED"); seed_env && *seed_env)
        seed = static_cast<uint32_t>(std::strtoul(seed_env, nullptr, 10));

    g_tracker = {};
    g_tracker.mode = requested;
    g_tracker.seed = seed ? seed : static_cast<uint32_t>(GetTickCount64() ^ 0x5A17C9E3u);
    g_rng_state = g_tracker.seed;
    g_sidecar_path = data_root.empty() ? L"" : (data_root + L"\\challenge_mode.json");

    if (requested == ChallengeMode::Normal)
        return;

    if (try_load_challenge_plugin(data_root, vm_base, vm_size)) {
        if (g_plugin->init)
            g_plugin->init(data_root.c_str(), &g_host_api, static_cast<int>(g_tracker.mode), g_tracker.seed);
        return;
    }

    const bool had_sidecar = !g_sidecar_path.empty() && g_tracker.load_sidecar(g_sidecar_path);
    if (had_sidecar) {
        g_tracker.mode = requested;
        if (seed != 0u)
            g_tracker.seed = seed;
        g_rng_state = g_tracker.seed;
    } else if (!g_sidecar_path.empty()) {
        std::fprintf(stderr,
                     "[challenge] warning: no sidecar found for mode=%s; creating %ls\n",
                     challenge_mode_name(requested), g_sidecar_path.c_str());
        g_tracker.save_sidecar(g_sidecar_path);
    }

    if (apply_challenge_store_patch(vm_base, vm_size, g_tracker.mode, g_tracker.seed)) {
        std::printf("[challenge] mode=%s seed=%u store patched (prices 2x, cap=%u)\n",
                    challenge_mode_name(g_tracker.mode), g_tracker.seed, kChallengeUpgradeCap);
    }
}

void challenge_observe_battle_tick(uint32_t battle_self, uint32_t app_va, uint32_t save_va) {
    if (g_plugin && g_plugin->on_battle_tick) {
        g_plugin->on_battle_tick(battle_self, app_va, save_va);
        return;
    }
    const ChallengeMode mode = g_tracker.mode;
    if (mode == ChallengeMode::Normal || !vm_base || !battle_self || !app_va || !save_va)
        return;

    auto rd32 = [](uint32_t ea) { return detail::read_be32(vm_base + ea); };
    auto rd16 = [](uint32_t ea) -> uint16_t {
        return static_cast<uint16_t>((static_cast<uint16_t>(vm_base[ea]) << 8) | vm_base[ea + 1]);
    };
    auto rd8 = [](uint32_t ea) { return vm_base[ea]; };
    auto wr32 = [](uint32_t ea, uint32_t v) { detail::write_be32(vm_base + ea, v); };
    auto wr16 = [](uint32_t ea, uint16_t v) {
        vm_base[ea] = static_cast<uint8_t>((v >> 8) & 0xFFu);
        vm_base[ea + 1] = static_cast<uint8_t>(v & 0xFFu);
    };
    auto wr8 = [](uint32_t ea, uint8_t v) { vm_base[ea] = v; };

    // On entering a new battle instance: reset rotation locks & apply Hard rival boost.
    if (battle_self != g_last_battle_self) {
        g_last_battle_self = battle_self;
        g_tracker.reset_match_locks();
        g_last_bp = rd32(save_va + 0x2E44u);
        g_have_last_bp = true;

        const uint32_t baku_table = rd32(app_va + 0x1B74u);
        if (baku_table >= 0x10000u && baku_table < 0xF0000000u) {
            for (uint32_t p = 0; p < 4u; ++p) {
                const uint32_t p_rec = app_va + 0x1B90u + p * 0xA0u;
                const bool is_cpu = rd8(p_rec + 0x9Cu) != 0u;
                const uint32_t hand_ptr = rd32(p_rec + 0x4u);
                if (hand_ptr < 0x10000u || hand_ptr >= 0xF0000000u)
                    continue;
                for (uint32_t s = 0; s < 3u; ++s) {
                    const uint32_t baku_id = rd8(hand_ptr + s);
                    const uint32_t entry = baku_table + baku_id * 20u;
                    const uint32_t sp = rd32(entry + 0x0u);
                    if (sp >= 90u)
                        continue;
                    if (is_cpu && is_hard_rules(mode)) {
                        const uint32_t g = rd16(entry + 0x8u);
                        if (g > 0u && g < 5000u)
                            wr16(entry + 0x8u, static_cast<uint16_t>(std::min<uint32_t>(9999u, g + g / 5u)));
                        for (uint32_t st = 0; st < 5u; ++st) {
                            const uint32_t v = rd8(entry + 0xBu + st);
                            wr8(entry + 0xBu + st, static_cast<uint8_t>(std::min<uint32_t>(100u, v + 10u)));
                        }
                    } else if (!is_cpu && is_randomlock_rules(mode)) {
                        // Randomlock: assign a seeded battle attribute (0..5).
                        const uint32_t rand_attr = splitmix32(g_rng_state) % 6u;
                        wr32(entry + 0x4u, rand_attr);
                    }
                }
            }
        }
        return;
    }

    // Hard: halve positive BP awards earned during battle.
    if (is_hard_rules(mode)) {
        const uint32_t cur_bp = rd32(save_va + 0x2E44u);
        if (g_have_last_bp && cur_bp > g_last_bp) {
            const uint32_t delta = cur_bp - g_last_bp;
            const uint32_t adjusted = g_last_bp + (delta / 2u);
            wr32(save_va + 0x2E44u, adjusted);
            g_last_bp = adjusted;
        } else {
            g_last_bp = cur_bp;
        }
        g_have_last_bp = true;
    }
}

void challenge_install_hooks() {
    if (g_plugin && g_plugin->install_hooks)
        g_plugin->install_hooks(&g_host_api);
}

const challenge_plugin::PluginApi *challenge_loaded_plugin() {
    return g_plugin;
}

ChallengeMode challenge_active_mode() {
    return g_tracker.mode;
}

uint32_t challenge_active_seed() {
    return g_tracker.seed;
}

NuzlockeTracker &challenge_tracker() {
    return g_tracker;
}

} // namespace bakugan
