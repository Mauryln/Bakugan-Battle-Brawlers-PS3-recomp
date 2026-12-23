#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include "rules.h"
#include <algorithm>
#include <bit>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace bakugan {

static uint8_t *vm_base;
static uint32_t roulette_va;
static bool new_match = true;
static uint32_t last_state = UINT32_MAX;

bool NuzlockeTracker::is_lost(uint32_t species, uint32_t attr) const {
    return std::find(lost.begin(), lost.end(), LostBakugan{species, attr}) != lost.end();
}

bool NuzlockeTracker::mark_lost(uint32_t species, uint32_t attr) {
    if (species > 66 || attr >= 6 || is_leonidas_species(species) || is_lost(species, attr))
        return false;
    lost.push_back({species, attr});
    return true;
}

bool NuzlockeTracker::remove_defeated(uint8_t *save, uint32_t species, uint32_t attr) {
    if (!save || species > 66 || attr >= 6 || is_leonidas_species(species))
        return false;
    // func_00251D84 indexes the roster by species, not by shop row.
    auto *entry = save + 0x474u + (species * 6u + attr) * 20u;
    if (detail::read_be32(entry) != species || detail::read_be32(entry + 4) != attr ||
        !(entry[8] || entry[9]) || is_lost(species, attr))
        return false;
    // The story deck loader (002454C0) dereferences roster IDs without
    // checking for an empty record. Follow the six-deck walk at 002199AC.
    const auto defeated = species * 6u + attr;
    constexpr unsigned none = UINT32_MAX;
    std::array<unsigned, 6> replacements;
    replacements.fill(none);
    for (unsigned deck = 0; deck < 6; ++deck) {
        const auto *slots = save + 0x458 + 0x2844 + deck * 0x4C;
        auto slot_id = [slots](unsigned i) {
            return unsigned(slots[i * 2]) * 256 + slots[i * 2 + 1];
        };
        if (slot_id(0) != defeated && slot_id(1) != defeated && slot_id(2) != defeated)
            continue;
        unsigned survivor = none;
        for (unsigned id = 0; id < 67 * 6; ++id) {
            const auto *reserve = save + 0x474 + id * 20;
            if (id / 6 == species || !(reserve[8] || reserve[9]) ||
                detail::read_be32(reserve) != id / 6 || detail::read_be32(reserve + 4) != id % 6 ||
                is_lost(id / 6, id % 6))
                continue;
            if (id / 6 != slot_id(0) / 6 && id / 6 != slot_id(1) / 6 && id / 6 != slot_id(2) / 6) {
                replacements[deck] = id;
                break;
            }
            if (survivor == none || is_leonidas_species(id / 6))
                survivor = id;
        }
        // With fewer than three species left, reuse an owned reference.
        // Never create a new inventory item or save a dangling deck index.
        if (replacements[deck] == none)
            replacements[deck] = survivor;
        if (replacements[deck] == none)
            return false;
    }
    if (!mark_lost(species, attr))
        return false;
    for (unsigned deck = 0; deck < 6; ++deck) {
        const auto id = replacements[deck];
        if (id == none)
            continue;
        for (unsigned i = 0; i < 3; ++i) {
            auto *p = save + 0x458 + 0x2844 + deck * 0x4C + i * 2;
            if (unsigned(p[0]) * 256 + p[1] == defeated) {
                p[0] = uint8_t(id >> 8);
                p[1] = uint8_t(id);
            }
        }
    }
    std::fill_n(entry, 20, 0);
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
        mark_lost(sp, attr);
        cursor = sp_key + 9u;
    }
    return true;
}

static NuzlockeTracker g_tracker;
static std::wstring g_sidecar_path;
static ChallengeRules g_rules{};
static uint32_t g_decks = 0;
static ShopVariants g_shop;
static uint32_t g_boot_seed;
struct Fighter {
    uint32_t species = UINT32_MAX;
    uint32_t attr = UINT32_MAX;
    uint32_t player = UINT32_MAX;
    uint32_t slot = UINT32_MAX;
};
static std::array<Fighter, 256> g_fighters;
static size_t g_size = 0;
static uint32_t g_pending_battle = 0;

const ChallengeRules &challenge_rules() { return g_rules; }

static bool parse_bool_text(std::string_view raw, bool &out) {
    auto trim = [](std::string_view s) {
        while (!s.empty() && std::isspace(static_cast<unsigned char>(s.front())))
            s.remove_prefix(1);
        while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back())))
            s.remove_suffix(1);
        return s;
    };
    raw = trim(raw);
    if (raw.empty())
        return false;
    std::string low;
    low.reserve(raw.size());
    for (char c : raw)
        low.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
    if (low == "1" || low == "true" || low == "on" || low == "yes") {
        out = true;
        return true;
    }
    if (low == "0" || low == "false" || low == "off" || low == "no") {
        out = false;
        return true;
    }
    return false;
}

static bool env_override(const char *key, bool &target) {
    const auto *v = std::getenv(key);
    if (!v || !*v)
        return false;
    if (std::strcmp(v, "0") == 0) {
        target = false;
        return true;
    }
    if (std::strcmp(v, "1") == 0) {
        target = true;
        return true;
    }
    bool parsed = false;
    if (parse_bool_text(v, parsed)) {
        target = parsed;
        return true;
    }
    return false;
}

static std::filesystem::path find_rules_ini_path(const wchar_t *data_root) {
    std::error_code ec;
    if (data_root && *data_root) {
        const auto p = std::filesystem::path(data_root) / L"mods" / L"challenge_mode" / L"challenge_rules.ini";
        if (std::filesystem::is_regular_file(p, ec))
            return p;
    }
    HMODULE self_mod = nullptr;
    if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                               GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           reinterpret_cast<LPCWSTR>(&find_rules_ini_path), &self_mod) &&
        self_mod) {
        wchar_t dll_buf[MAX_PATH]{};
        const DWORD n = GetModuleFileNameW(self_mod, dll_buf, MAX_PATH);
        if (n > 0 && n < MAX_PATH) {
            const auto p = std::filesystem::path(dll_buf).parent_path() / L"challenge_rules.ini";
            if (std::filesystem::is_regular_file(p, ec))
                return p;
        }
    }
    return {};
}

static void load_rules_ini(const wchar_t *data_root, ChallengeRules &rules, bool &ai_only) {
    const auto ini_path = find_rules_ini_path(data_root);
    if (ini_path.empty())
        return;
    std::ifstream in(ini_path, std::ios::binary);
    if (!in)
        return;
    std::string line;
    bool first_line = true;
    while (std::getline(in, line)) {
        if (first_line) {
            first_line = false;
            if (line.size() >= 3 && static_cast<unsigned char>(line[0]) == 0xEF &&
                static_cast<unsigned char>(line[1]) == 0xBB &&
                static_cast<unsigned char>(line[2]) == 0xBF)
                line.erase(0, 3);
        }
        const size_t comment = line.find_first_of("#;");
        if (comment != std::string::npos)
            line.erase(comment);
        std::string_view sv(line);
        while (!sv.empty() && std::isspace(static_cast<unsigned char>(sv.front())))
            sv.remove_prefix(1);
        while (!sv.empty() && std::isspace(static_cast<unsigned char>(sv.back())))
            sv.remove_suffix(1);
        if (sv.empty() || sv.front() == '[')
            continue;
        const size_t eq = sv.find('=');
        if (eq == std::string_view::npos)
            continue;
        std::string_view k = sv.substr(0, eq);
        while (!k.empty() && std::isspace(static_cast<unsigned char>(k.back())))
            k.remove_suffix(1);
        std::string key;
        key.reserve(k.size());
        for (char c : k)
            key.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
        bool val = false;
        if (!parse_bool_text(sv.substr(eq + 1), val))
            continue;
        if (key == "ai_only") ai_only = val;
        else if (key == "cpu") rules.cpu = val;
        else if (key == "arena") rules.arena = val;
        else if (key == "power") rules.power = val;
        else if (key == "stats") rules.stats = val;
        else if (key == "upgrades") rules.upgrades = val;
        else if (key == "prices") rules.prices = val;
        else if (key == "rewards") rules.rewards = val;
    }
}

static uint32_t g_rng_state = 0;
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
    std::wstring out(static_cast<size_t>(n), L'\0');
    MultiByteToWideChar(cp, 0, text, -1, out.data(), n);
    out.pop_back();
    std::replace(out.begin(), out.end(), L'/', L'\\');
    return out;
}

void challenge_bind_slot(const std::wstring &slot_dir) {
    g_sidecar_path = slot_dir.empty() ? L"" : (slot_dir + L"\\challenge_mode.json");
    if (g_tracker.mode == ChallengeMode::Normal || g_sidecar_path.empty())
        return;

    const ChallengeMode active = g_tracker.mode;
    new_match = true;
    last_state = UINT32_MAX;
    const uint32_t fallback_seed = g_boot_seed;
    NuzlockeTracker tmp;
    g_tracker.lost.clear();
    g_tracker.seed = g_rng_state = fallback_seed;
    if (tmp.load_sidecar(g_sidecar_path)) {
        if (tmp.mode != active) {
            std::fprintf(stderr, "[challenge] refused mismatched slot metadata\n");
        } else {
            g_tracker.lost = std::move(tmp.lost);
            if (tmp.seed != 0u)
                g_tracker.seed = g_rng_state = tmp.seed;
        }
    }
    if (is_nuzlocke_rules(active) && vm_base && g_size >= kTournamentTable + 72)
        g_shop.distribute(vm_base, g_tracker.seed);
}

void challenge_on_savedata_complete(int is_save, const char *dir_name, const char *save_path) {
    if (!dir_name || !std::strstr(dir_name, "-PLAYER-DATA-"))
        return;
    const std::wstring slot_dir = utf8_to_wide_path(save_path);
    if (slot_dir.empty())
        return;
    if (is_save != 0) {
        if (g_tracker.mode != ChallengeMode::Normal) {
            const std::wstring target_sidecar = slot_dir + L"\\challenge_mode.json";
            std::error_code ec;
            const bool has_sidecar = std::filesystem::is_regular_file(target_sidecar, ec);
            if (has_sidecar) {
                NuzlockeTracker existing;
                if (existing.load_sidecar(target_sidecar) && existing.mode != g_tracker.mode) {
                    std::fprintf(stderr, "[challenge] refused to overwrite metadata for another mode\n");
                    return;
                }
            } else {
                const bool has_player_bin =
                    std::filesystem::is_regular_file(std::filesystem::path(slot_dir) / L"PLAYER.BIN", ec);
                const bool same_bound =
                    !g_sidecar_path.empty() && _wcsicmp(g_sidecar_path.c_str(), target_sidecar.c_str()) == 0;
                if (has_player_bin && !same_bound) {
                    std::fprintf(stderr,
                                 "[challenge] warning: refusing to tag unbound existing Normal slot %s as %s\n",
                                 dir_name, challenge_mode_name(g_tracker.mode));
                    return;
                }
            }
            g_sidecar_path = target_sidecar;
            if (!g_tracker.save_sidecar(g_sidecar_path))
                std::fprintf(stderr, "[challenge] failed to persist slot %s\n", dir_name);
        }
    } else {
        challenge_bind_slot(slot_dir);
    }
}

static void init(const wchar_t *data_root, const challenge_plugin::HostApi *host, int mode, uint32_t seed) {
    if (!host || host->api_version != 1 || !host->port_va || !host->vm_base ||
        host->vm_size < 0x700000 || mode < 1 || mode > 3)
        return;
    vm_base = host->vm_base;
    const auto vm_size = host->vm_size;
    shop_va = host->port_va(0x624920);
    kCardTable = host->port_va(0x5FB438);
    kUpgradePrices = shop_va + 0x314;
    roulette_va = host->port_va(0x604B34);
    const auto requested = static_cast<ChallengeMode>(mode);
    g_tracker = {};
    g_rules = {};
    g_pending_battle = 0;
    new_match = true;
    last_state = UINT32_MAX;
    g_decks = 0;
    g_tracker.mode = requested;
    g_tracker.seed = seed ? seed : static_cast<uint32_t>(GetTickCount64() ^ 0x5A17C9E3u);
    if (!g_tracker.seed)
        g_tracker.seed = 1;
    g_boot_seed = g_tracker.seed;
    g_rng_state = g_tracker.seed;
    g_sidecar_path.clear();

    g_size = vm_size;
    g_rules = {true, true, true, true, true, true, true};
    bool ai_only = false;
    load_rules_ini(data_root, g_rules, ai_only);
    env_override("PS3_CHALLENGE_CPU", g_rules.cpu);
    env_override("PS3_CHALLENGE_ARENA", g_rules.arena);
    env_override("PS3_CHALLENGE_POWER", g_rules.power);
    env_override("PS3_CHALLENGE_STATS", g_rules.stats);
    env_override("PS3_CHALLENGE_UPGRADES", g_rules.upgrades);
    env_override("PS3_CHALLENGE_PRICES", g_rules.prices);
    env_override("PS3_CHALLENGE_REWARDS", g_rules.rewards);
    env_override("PS3_CHALLENGE_AI_ONLY", ai_only);
    if (requested == ChallengeMode::Hard && ai_only) {
        g_rules = {true, false, false, false, false, false, false};
    }
    if (g_rules.prices)
        patch_prices(vm_base);
    patch_story_difficulty(vm_base, vm_size, g_rules);
    if (is_nuzlocke_rules(g_tracker.mode)) {
        g_shop.capture(vm_base);
        g_shop.distribute(vm_base, g_tracker.seed);
    }
}

Balance active_balance(uint32_t save) {
    const uint32_t t = save >= 0x10000 && uint64_t(save) + 0x38 < g_size ? vm_base[save + 0x38] : 0;
    auto b = tournament_balance(t);
    if (!g_rules.power)
        b.bonus = 0;
    if (!g_rules.stats)
        b.stats = 0;
    if (!g_rules.upgrades)
        b.cap = 10;
    return b;
}

uint32_t challenge_random_attribute() {
    return splitmix32(g_rng_state) % 6;
}

static bool range(uint32_t va, size_t bytes) {
    return va >= 0x10000 && va < 0xF0000000u && uint64_t(va) + bytes <= g_size;
}

static void scale_hands(uint32_t battle, uint32_t save) {
    if (!range(battle, 0x22E0))
        return;
    auto read = [](uint32_t addr) { return detail::read_be32(vm_base + addr); };
    const auto start = read(battle + 0x1B54), end = read(battle + 0x1B58);
    const unsigned players = vm_base[battle + 0x22BD];
    if (!players || players > 4 || !range(g_decks, 0x890) || end <= start || end - start > 256 * 20 ||
        !range(start, end - start) || (end - start) % 20)
        return;
    std::array<bool, 256> cpu{}, human{};
    for (unsigned p = 0; p < players; ++p) {
        const auto rec = battle + 0x1B70 + p * 0xA0;
        const auto hand = read(rec + 4), last = read(rec + 8);
        if (last <= hand || last - hand > 6 || !range(hand, last - hand))
            return;
        auto &seen = vm_base[rec + 0x9C] ? cpu : human;
        for (auto slot = hand; slot < last; ++slot) {
            const auto id = vm_base[slot];
            if (id * 20u >= end - start)
                return;
            seen[id] = true;
            const auto row = start + id * 20u;
            auto sp = read(row);
            // Battle uses partner-model aliases, the inventory uses base IDs.
            constexpr uint8_t partner[] = {0, 4, 6, 9, 11, 13, 1, 5, 10, 12, 14, 7, 8};
            if (sp >= 70 && sp <= 82)
                sp = partner[sp - 70];
            g_fighters[id] = {sp, read(row + 4), p, slot - hand};
        }
    }
    const auto b = active_balance(save);
    for (unsigned id = 0; id < (end - start) / 20; ++id) {
        if (!cpu[id] || human[id] || (!b.bonus && !b.stats))
            continue;
        const auto &fighter = g_fighters[id];
        const auto source = g_decks + fighter.player * 0x220 + fighter.slot * 20;
        const auto dest = start + id * 20;
        if (read(source) == read(dest) && (source < start || source >= end))
            scale_cpu(vm_base + dest, vm_base + source, b);
    }
    g_pending_battle = 0;
}

void challenge_begin_battle(uint32_t battle, uint32_t save, uint32_t decks) {
    g_decks = decks;
    g_fighters = {};
    g_tracker.reset_match_locks();
    g_pending_battle = battle;
    scale_hands(battle, save);
}

static void observe_result(uint32_t self, uint32_t battle, uint32_t save, uint32_t prev) {
    auto read = [](uint32_t va) { return detail::read_be32(vm_base + va); };
    const auto state = read(self + 0x14);
    if (state == prev)
        return;
    // 00118834 spawns CBattleWinnerTask using side +28. Side 2 is a draw.
    if ((prev == 0x46 || prev == 0x47) && state == 0x48 &&
        read(self + 0x28) < 2 && range(save, 0x2E48)) {
        const auto winner = read(self + 0x28);
        const auto win = read(battle + 0x2164 + winner * 16);
        const auto lose = read(battle + 0x2164 + (1 - winner) * 16);
        if (!range(win, 26) || !range(lose, 26) || vm_base[lose + 25] != 0 ||
            vm_base[win + 25] == 0 || vm_base[win + 25] >= vm_base[battle + 0x22BD] ||
            vm_base[battle + 0x1B70 + 0x9C] != 0)
            return;
        const auto &f = g_fighters[vm_base[lose + 24]];
        if (f.player == 0 && f.slot < 3 && g_tracker.remove_defeated(vm_base + save, f.species, f.attr))
            std::printf("[challenge] lost species=%u attr=%u\n", f.species, f.attr);
    }
    // 000FF7C4 returns -3 for a throw without a gate. 0011D734 enters 4A.
    if (prev != 0x1A || read(self + 0x2C) != 0)
        return;
    const auto shot = read(self + 0x24);
    if (!range(shot, 4) || read(shot) >= 256)
        return;
    const auto id = read(shot);
    const auto &f = g_fighters[id];
    const auto rec = battle + 0x1B70;
    if (f.player != 0 || f.slot >= 3 || vm_base[rec + 0x9C])
        return;
    if (state != 0x4A || read(self + 0x1C) != uint32_t(-3)) {
        if (int32_t(read(self + 0x1C)) >= 0)
            g_tracker.on_slot_used(f.slot);
        return;
    }
    // Use the same active/used vectors as 0011B2F4. Never resize guest
    // storage or leave the player with an empty hand outside native cleanup.
    const auto hand = read(rec + 4), end = read(rec + 8);
    const auto used = read(rec + 0x14), tail = read(rec + 0x18), cap = read(rec + 0x1C);
    if (end == hand + 1) {
        g_tracker.reset_match_locks();
        return;
    }
    if (end <= hand || end - hand > 3 || !range(hand, end - hand) ||
        tail < used || tail >= cap || tail - used >= 3 || !range(used, tail - used + 1))
        return;
    auto *item = std::find(vm_base + hand, vm_base + end, id);
    if (item == vm_base + end || std::find(vm_base + used, vm_base + tail, id) != vm_base + tail)
        return;
    g_tracker.on_miss_or_ringout(f.slot);
    std::move(item + 1, vm_base + end, item);
    detail::write_be32(vm_base + rec + 8, end - 1);
    vm_base[tail] = uint8_t(id);
    detail::write_be32(vm_base + rec + 0x18, tail + 1);
}

void challenge_observe_battle_tick(uint32_t self, uint32_t app, uint32_t save, uint32_t prev) {
    if (g_pending_battle && g_pending_battle == app + 0x20)
        scale_hands(g_pending_battle, save);
    if (is_nuzlocke_rules(g_tracker.mode) && !g_pending_battle &&
        range(g_decks, 0x890) && vm_base[g_decks + 0x880] == 1 && vm_base[g_decks + 0x881] == 1 &&
        range(self, 0x40) && range(app, 0x2300))
        observe_result(self, app + 0x20, save, prev);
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


using Task = void (*)(ppu_context *);
enum TaskId {
    STORE, RESULTS_A, RESULTS_B, RESULTS_C, RESULTS_D, APP,
    BATTLE, ROULETTE, FRAME, ICON,
    TIMELINE, DRAW2D, COUNT
};
static constexpr unsigned kRandomlockHookCount = ICON + 1;
static constexpr uint32_t addresses[COUNT] = {
    0x25ABD4, 0x21A798, 0x227EF8, 0x230638, 0x245CF4, 0x8C9E8,
    0x118034, 0xC6234, 0xC4E50, 0xC4B28,
    0x42430, 0x2BCF28
};
static std::array<Task, COUNT> original;

// Only the register prefix is part of our view of the host context.
static uint32_t reg(ppu_context *ctx, unsigned index) {
    uint64_t value;
    std::memcpy(&value, reinterpret_cast<uint8_t *>(ctx) + index * 8, 8);
    return uint32_t(value);
}

static void set_reg(ppu_context *ctx, unsigned index, uint64_t value) {
    std::memcpy(reinterpret_cast<uint8_t *>(ctx) + index * 8, &value, 8);
}

static uint32_t vm_read32(uint32_t a) { return detail::read_be32(vm_base + a); }
static float vm_read_f32(uint32_t a) { return std::bit_cast<float>(vm_read32(a)); }
static uint16_t vm_read16(uint32_t a) { return uint16_t(vm_base[a] * 256 + vm_base[a + 1]); }
static uint8_t vm_read8(uint32_t a) { return vm_base[a]; }
static void write32(uint32_t a, uint32_t v) { detail::write_be32(vm_base + a, v); }
static void write_f32(uint32_t a, float v) { write32(a, std::bit_cast<uint32_t>(v)); }
static void write16(uint32_t a, uint16_t v) {
    vm_base[a] = uint8_t(v >> 8);
    vm_base[a + 1] = uint8_t(v);
}
static uint32_t current_save() { return vm_read32(0x6ECEFC); }

static int upgrade(uint32_t entry) {
    return g_rules.upgrades && (!range(entry, 20) ||
        vm_base[entry + 16] >= active_balance(current_save()).cap);
}

static bool challenge_can_buy(uint32_t task, uint32_t id, uint32_t save)
{
    using namespace bakugan;
    const auto mode = challenge_active_mode();
    if (mode == ChallengeMode::Normal)
        return true;
    if (!range(save, 0x2E48) || !range(task, 0x380))
        return false;
    switch (vm_read32(task + 0x20u)) {
    case 0: {
        if (!is_nuzlocke_rules(mode))
            return true;
        const uint32_t attr = vm_read8(task + 0x37Bu);
        if (id >= 39 || attr >= 6)
            return false;
        const uint32_t row = shop_va + id * 20u;
        const auto species = vm_read32(row);
        if (species > 66 || (id == 38 && species != 66) || !vm_read8(row + 12u + attr))
            return false;
        // A cloned save may already own a different attribute from this seed.
        for (unsigned a = 0; a < 6; ++a) {
            const auto entry = save + 0x474 + (species * 6 + a) * 20;
            if (challenge_tracker().is_lost(species, a) || vm_read16(entry + 8))
                return false;
        }
        return true;
    }
    case 1:
        return !is_randomlock_rules(mode) ||
               replacement_card(vm_base + save, g_tracker.seed, id) < kCardCount;
    case 2:
        return !challenge_rules().upgrades ||
               (id < 83u * 6 && vm_read8(save + 0x474u + id * 20u + 0x10u) < active_balance(save).cap);
    default:
        return true;
    }
}

static int store_tx(ppu_context *ctx, uint32_t task) {
    const auto save = current_save();
    const auto id = uint16_t(reg(ctx, 4));
    if (!challenge_can_buy(task, id, save)) {
        set_reg(ctx, 3, 0);
        return 1;
    }
    if (is_randomlock_rules(g_tracker.mode) && vm_read32(task + 0x20) == 1)
        set_reg(ctx, 4, replacement_card(vm_base + save, g_tracker.seed, id));
    return 0;
}

// 25ABD4 calls both debit and grant directly. Cancel through its existing
// dialog branch before debit, or redirect its single native grant.
static void store_task(ppu_context *ctx) {
    const auto task = reg(ctx, 3);
    if (!range(task, 0x450) || vm_base[task + 0x375] != 6 || vm_read32(task + 0x370) != 2 ||
        int16_t(vm_read16(task + 0x37E)) < 0)
        return original[STORE](ctx);
    const auto id = vm_read16(task + 0x37E);
    const auto save = current_save();
    if (!challenge_can_buy(task, id, save)) {
        write32(task + 0x370, 1);
        return original[STORE](ctx);
    }
    if (!is_randomlock_rules(g_tracker.mode) || vm_read32(task + 0x20) != 1)
        return original[STORE](ctx);
    const auto target = replacement_card(vm_base + save, g_tracker.seed, id);
    if (target >= kCardCount) {
        write32(task + 0x370, 1);
        return original[STORE](ctx);
    }
    const auto price = kCardTable + target * 24 + 20;
    const auto old = vm_read16(price);
    write16(price, vm_read16(kCardTable + id * 24 + 20));
    write16(task + 0x37E, uint16_t(target));
    original[STORE](ctx);
    write16(price, old);
    if (vm_read16(task + 0x37E) == target)
        write16(task + 0x37E, id);
}

static bool in_result;
template<TaskId id>
static void result_task(ppu_context *ctx) {
    if (in_result)
        return original[id](ctx);
    in_result = true;
    new_match = true;
    constexpr uint32_t award = 0x6DE958 + 0xCF8;
    const auto bp = vm_read32(award);
    const auto scaled = g_rules.rewards ? reward_70(bp) : bp;
    write32(award, scaled);
    original[id](ctx);
    if (vm_read32(award) == scaled)
        write32(award, bp);
    in_result = false;
}

// State 20 consumes the last countdown tick immediately before 0009C0A4
// rebuilds both hands in place. The rematch may reuse all guest addresses.
static void app_task(ppu_context *ctx) {
    const auto app = reg(ctx, 3);
    if (range(app, 0x2524) && vm_read32(app + 0x14) == 20 && vm_read32(app + 0x2520) == 1)
        new_match = true;
    original[APP](ctx);
}

static void battle_tick(uint32_t self, uint32_t app, uint32_t save) {
    if ((!g_rules.power && !g_rules.stats && !is_nuzlocke_rules(g_tracker.mode)) ||
        !range(app, 0x2300) || !range(self, 0x40))
        return;
    const auto state = vm_read32(self + 0x14);
    if (new_match || (!state && last_state != 0)) {
        challenge_begin_battle(app + 32, save, 0x6DE0C4);
        new_match = false;
    }
    challenge_observe_battle_tick(self, app, save, last_state);
    last_state = state;
}

static uint32_t landing_entry(uint32_t self, uint32_t app, uint32_t state) {
    if (!range(app, 0x2300) || (state != 0x1A && state != 0x1B && state != 0x2F))
        return 0;
    const auto p = vm_read32(self + 0x2C);
    if (p >= 4)
        return 0;
    const auto rec = app + 0x1B90 + p * 160;
    const auto hand = vm_read32(rec + 4), end = vm_read32(rec + 8);
    const auto table = vm_read32(app + 0x1B74), limit = vm_read32(app + 0x1B78);
    if (end <= hand || end - hand > 6 || !range(hand, end - hand) ||
        limit <= table || limit - table > 5120 || !range(table, limit - table))
        return 0;
    const auto shot = vm_read32(self + 0x24), slot = vm_read32(self + 0x38);
    const auto id = state == 0x1A && range(shot, 4) ? vm_read32(shot) :
                    slot < end - hand ? unsigned(vm_base[hand + slot]) : 256u;
    return id < (limit - table) / 20 ? table + id * 20 : 0;
}

// Randomlock replaces the host's Preyas/Naga task only in this preset.
static void battle_task(ppu_context *ctx) {
    const auto self = reg(ctx, 3), app = vm_read32(0x6E7280);
    if (!range(self, 0x40))
        return original[BATTLE](ctx);
    const auto prev = vm_read32(self + 0x14);
    const auto row = landing_entry(self, app, prev);
    const auto species = row ? vm_read32(row) : 0;
    if (row)
        write32(row, 6);
    original[BATTLE](ctx);
    if (row && vm_read32(row) == 6)
        write32(row, species);
    if (!prev && last_state != 0)
        new_match = true;
    last_state = prev;
    battle_tick(self, app, current_save());
}

static unsigned ticks;
static std::array<uint32_t, 3> columns;
static void roulette_task(ppu_context *ctx) {
    const auto self = reg(ctx, 3), app = vm_read32(0x6E7280);
    if (!range(self, 0x40) || !range(app, 0x2300))
        return original[ROULETTE](ctx);
    const auto player = vm_read32(self + 0x2C);
    const auto state = vm_read32(self + 0x14);
    if (player >= 4)
        return original[ROULETTE](ctx);
    if (vm_base[app + 0x1B90 + player * 160 + 0x9C]) {
        const auto col = vm_read32(self + 0x34);
        if (col >= 3 || state >= 6)
            return original[ROULETTE](ctx);
        const auto cell = roulette_va + col * 4, old = vm_read32(cell);
        write32(cell, challenge_random_attribute());
        original[ROULETTE](ctx);
        write32(cell, old);
        return;
    }
    if (state == 2 || state == 3) {
        if (!ticks)
            for (unsigned i = 0; i < 3; ++i)
                columns[i] = vm_read32(roulette_va + i * 4);
        ++ticks;
        const auto choice = ticks < 36 ? (ticks / 3) % 6 : challenge_random_attribute();
        for (unsigned i = 0; i < 3; ++i)
            write32(roulette_va + i * 4, choice / 3 * 3 + i);
        write32(self + 0x34, choice % 3);
        if (ticks == 36) {
            write32(self + 0x30, choice);
            vm_base[self + 0x38] = 1;
            write32(self + 0x14, 4);
        }
        return;
    }
    original[ROULETTE](ctx);
    if (ticks && (state == 0 || vm_read32(self + 0x14) >= 6)) {
        for (unsigned i = 0; i < 3; ++i)
            write32(roulette_va + i * 4, columns[i]);
        ticks = 0;
    }
}

static bool read_roulette_work(uint32_t self, uint32_t draw_list, uint32_t &out_work) {
    const uint32_t groups_vec = vm_read32(draw_list + 0xC);
    if (!range(groups_vec, 8))
        return false;
    const uint32_t groups_begin = vm_read32(groups_vec + 4);
    const uint32_t slot_off = uint32_t(vm_read16(self + 0xA)) * 4u;
    if (!range(groups_begin, slot_off + 4u))
        return false;
    out_work = vm_read32(groups_begin + slot_off);
    return true;
}

static void frame_task(ppu_context *ctx) {
    const auto self = reg(ctx, 3);
    const auto draw_list = reg(ctx, 4);
    uint32_t work = 0;
    if (!original[TIMELINE] || !original[DRAW2D] ||
        !range(self, 0x100) || !range(draw_list, 0x14) ||
        !read_roulette_work(self, draw_list, work) || work < 0x20 || !range(work - 0x20, 0x3C))
        return original[FRAME](ctx);
    const uint32_t task = work - 0x20;
    const uint32_t col = vm_read32(self + 0xFC);
    const bool confirmed = vm_read8(task + 0x38) != 0;
    const uint32_t app_slot = vm_read32(0x6F05F4);
    const float dt = range(app_slot, 0xF34) ? vm_read_f32(app_slot + 0xF30) : (1.0f / 30.0f);
    // Mirror func_000C4E50's native timeline progression before func_00042430 so
    // confirm reaches self+0x14 == 2 and releases work+4 cleanly.
    if (!confirmed) {
        if (vm_read32(self + 0x14) != 2)
            write_f32(self + 0x18, vm_read_f32(self + 0x18) + dt);
    } else if (vm_read32(task + 0x34) != col) {
        write32(self + 0x18, 0);
    } else {
        constexpr float kConfirmStart = 11.0f;
        const float cur = vm_read_f32(self + 0x18);
        if (cur < kConfirmStart) {
            write_f32(self + 0x18, kConfirmStart);
            write32(work + 4, 1);
            write32(draw_list + 0x10, 1);
        } else if (vm_read32(self + 0x14) != 2) {
            write_f32(self + 0x18, cur + dt);
            write32(work + 4, 1);
            write32(draw_list + 0x10, 1);
        }
    }
    set_reg(ctx, 3, self + 0xDC);
    set_reg(ctx, 4, draw_list);
    set_reg(ctx, 5, self);
    set_reg(ctx, 6, work);
    set_reg(ctx, 7, work + 8);
    set_reg(ctx, 8, self + 0x30);
    set_reg(ctx, 9, self + 0xB0);
    original[TIMELINE](ctx);
    if ((reg(ctx, 3) & 0xFFu) != 0) {
        // Hide the mini-Preyas holding-frame sprite AFTER func_00042430 writes
        // the transform matrix and RGBA color, then invoke func_002BCF28 so
        // the confirm animation completes without rendering the frame.
        constexpr unsigned offsets[] = {0x30, 0x34, 0x38, 0x40, 0x44, 0x48, 0xBC};
        uint32_t saved[std::size(offsets)];
        for (unsigned i = 0; i < std::size(offsets); ++i) {
            saved[i] = vm_read32(self + offsets[i]);
            write32(self + offsets[i], 0);
        }
        set_reg(ctx, 3, self);
        set_reg(ctx, 4, draw_list);
        set_reg(ctx, 5, 1);
        set_reg(ctx, 6, 1);
        original[DRAW2D](ctx);
        for (unsigned i = 0; i < std::size(offsets); ++i)
            write32(self + offsets[i], saved[i]);
    }
    set_reg(ctx, 3, 0);
}

static void icon_task(ppu_context *ctx) {
    const auto self = reg(ctx, 3);
    const auto draw_list = reg(ctx, 4);
    uint32_t work = 0;
    if (!original[TIMELINE] || !original[DRAW2D] ||
        !range(self, 0xFC) || !range(draw_list, 0x10) ||
        !read_roulette_work(self, draw_list, work))
        return original[ICON](ctx);
    const uint32_t col = vm_read32(self + 0xF8);
    if (col >= 3u)
        return original[ICON](ctx);
    const uint32_t arg6 = (work && work != 0x20) ? work : 0;
    const uint32_t arg7 = work ? (work + 8) : 0x28;
    set_reg(ctx, 3, self + 0xDC);
    set_reg(ctx, 4, draw_list);
    set_reg(ctx, 5, self);
    set_reg(ctx, 6, arg6);
    set_reg(ctx, 7, arg7);
    set_reg(ctx, 8, self + 0x30);
    set_reg(ctx, 9, self + 0xB0);
    original[TIMELINE](ctx);
    if ((reg(ctx, 3) & 0xFFu) != 0) {
        const uint32_t attr = vm_read32(roulette_va + col * 4u);
        const uint32_t saved_frame = vm_read32(self + 0x18);
        if (attr < 6u)
            write_f32(self + 0x18, static_cast<float>(attr));
        set_reg(ctx, 3, self);
        set_reg(ctx, 4, draw_list);
        set_reg(ctx, 5, 1);
        set_reg(ctx, 6, 1);
        original[DRAW2D](ctx);
        write32(self + 0x18, saved_frame);
    }
    set_reg(ctx, 3, 0);
}


// ABI 1 registers a replacement but does not return the original. Read the
// port's immutable func_entry table, checking every name and both sections
// before registering anything. No code or dispatch table is patched here.
static bool resolve(const uint8_t *image, uint32_t (*map_va)(uint32_t) = nullptr, bool offline = false) {
    const auto dos = reinterpret_cast<const IMAGE_DOS_HEADER *>(image);
    if (!dos || dos->e_magic != IMAGE_DOS_SIGNATURE)
        return false;
    const auto nt = reinterpret_cast<const IMAGE_NT_HEADERS64 *>(image + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE || nt->FileHeader.Machine != IMAGE_FILE_MACHINE_AMD64)
        return false;
    const auto base = offline ? nt->OptionalHeader.ImageBase : reinterpret_cast<uintptr_t>(image);
    const auto section = IMAGE_FIRST_SECTION(nt);
    uint32_t text = 0, text_end = 0, data = 0, end = 0;
    for (unsigned i = 0; i < nt->FileHeader.NumberOfSections; ++i) {
        const auto &sec = section[i];
        const auto start = sec.VirtualAddress;
        if (uint64_t(start) + sec.Misc.VirtualSize > nt->OptionalHeader.SizeOfImage)
            return false;
        if (!std::memcmp(sec.Name, ".text", 6) && (sec.Characteristics & IMAGE_SCN_MEM_EXECUTE)) {
            text = start;
            text_end = start + sec.Misc.VirtualSize;
        }
        if (!std::memcmp(sec.Name, ".rdata", 7)) {
            data = start;
            end = start + sec.Misc.VirtualSize;
        }
    }
    if (!text || !data)
        return false;
    struct Entry { uint64_t va, function, name; };
    constexpr unsigned indices[COUNT] = {
        4611, 3944, 4060, 4133, 4401, 1311,
        2254, 1725, 1722, 1718,
        626, 5855
    };
    for (size_t off = data; off + sizeof(Entry) * 5856 <= end; off += 8) {
        Entry row;
        std::memcpy(&row, image + off, sizeof(row));
        if (row.va != 0x10200)
            continue;
        std::array<Task, COUNT> found{};
        for (unsigned i = 0; i < COUNT; ++i) {
            std::memcpy(&row, image + off + indices[i] * sizeof(row), sizeof(row));
            const uint32_t va = map_va ? map_va(addresses[i]) : addresses[i];
            char name[14];
            std::snprintf(name, sizeof(name), "func_%08X", va);
            if (row.va != va || row.function < base + text || row.function >= base + text_end ||
                row.name < base + data || row.name > base + end - sizeof(name) ||
                std::memcmp(image + (row.name - base), name, sizeof(name)))
                break;
            found[i] = reinterpret_cast<Task>(row.function);
        }
        if (found.back()) {
            if (!offline)
                original = found;
            return true;
        }
    }
    return false;
}

static void register_tasks(const challenge_plugin::HostApi *host) {
    constexpr Task hooks[kRandomlockHookCount] = {
        store_task, result_task<RESULTS_A>, result_task<RESULTS_B>,
        result_task<RESULTS_C>, result_task<RESULTS_D>, app_task,
        battle_task, roulette_task, frame_task, icon_task
    };
    if (!g_rules.power && !g_rules.stats && !g_rules.upgrades && !g_rules.rewards &&
        !is_nuzlocke_rules(g_tracker.mode))
        return;
    const unsigned count = is_randomlock_rules(g_tracker.mode) ? kRandomlockHookCount : BATTLE;
    for (unsigned i = 0; i < count; ++i)
        host->register_ppu_hook(addresses[i], hooks[i]);
}

static void install(const challenge_plugin::HostApi *host) {
    if (!host || !host->register_ppu_hook || !host->port_va || !vm_base)
        return;
    if (!resolve(reinterpret_cast<const uint8_t *>(GetModuleHandleW(nullptr)), host->port_va)) {
        std::fprintf(stderr, "[challenge] unsupported PPU table, task hooks unavailable\n");
        return;
    }
    register_tasks(host);
    std::printf("[challenge] mod 1.1, verified PPU table, mode=%s\n", challenge_mode_name(g_tracker.mode));
}

extern "C" __declspec(dllexport) const challenge_plugin::PluginApi *bakugan_challenge_api() {
    static_assert(challenge_plugin::kApiVersion == 1);
    static const challenge_plugin::PluginApi api{
        1, init, install, battle_tick, upgrade, store_tx, challenge_on_savedata_complete
    };
    return &api;
}
} // namespace bakugan
