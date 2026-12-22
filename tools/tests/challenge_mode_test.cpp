#define NOMINMAX
#include <windows.h>
#include <cassert>
#ifdef NDEBUG
#error Challenge tests require assertions
#endif
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <vector>

#include "plugin.cpp"

struct ppu_context {
    uint64_t gpr[32]{};
};

static bakugan::Task hooks[bakugan::kRandomlockHookCount];
static void capture(uint64_t va, bakugan::Task task) {
    for (unsigned i = 0; i < bakugan::kRandomlockHookCount; ++i)
        if (va == bakugan::addresses[i])
            hooks[i] = task;
}

static uint32_t ntscu_port_va(uint32_t eu) {
    if (eu < 0x2B412Cu || eu < 0x2B47E0u)
        return eu;
    if (eu < 0x64C400u)
        return eu - 0x70u;
    if (eu < 0x67A3C0u)
        return eu - 0x80u;
    return eu;
}

static unsigned grants;
static void native_store(ppu_context *ctx) {
    using namespace bakugan;
    const auto task = reg(ctx, 3);
    if (vm_read32(task + 0x370) != 2)
        return;
    ++grants;
    auto card = vm_read16(task + 0x37E);
    assert(vm_read16(kCardTable + card * 24 + 20) == 550);
    vm_base[current_save() + 0x458 + 0x26F0 + 0x14 + card] = 1;
}

int main(int argc, char **argv) {
    using namespace bakugan;

    assert(parse_challenge_mode("normal") == ChallengeMode::Normal);
    assert(parse_challenge_mode("hard") == ChallengeMode::Hard);
    assert(parse_challenge_mode("nuzlocke") == ChallengeMode::Nuzlocke);
    assert(parse_challenge_mode("randomlock") == ChallengeMode::Randomlock);
    assert(parse_challenge_mode("unknown") == ChallengeMode::Normal);

    assert(is_leonidas_species(62u));
    assert(is_leonidas_species(63u));
    assert(!is_leonidas_species(0u));
    assert(!is_leonidas_species(64u));

    const auto root = std::filesystem::temp_directory_path() /
        (L"challenge-" + std::to_wstring(GetCurrentProcessId()) + L"-" + std::to_wstring(GetTickCount64()));
    assert(std::filesystem::create_directory(root));
    std::vector<uint8_t> vm(0x800000);
    vm_base = vm.data();
    challenge_plugin::HostApi host{1, 0, vm_base, vm.size(), capture, port_va};
    if (argc == 4) {
        for (int i : {2, 3}) {
            auto module = LoadLibraryExA(argv[i], nullptr, LOAD_LIBRARY_AS_IMAGE_RESOURCE);
            auto mapper = (i == 2) ? static_cast<uint32_t (*)(uint32_t)>(port_va) : ntscu_port_va;
            assert(module && resolve(reinterpret_cast<const uint8_t *>(uintptr_t(module) & ~uintptr_t(3)), mapper, true));
            FreeLibrary(module);
        }
        std::puts("PASS: twelve original entries for each EU/US image");
    }
    auto write = [&](uint32_t va, uint32_t value) { detail::write_be32(vm_base + va, value); };
    auto read = [&](uint32_t va) { return detail::read_be32(vm_base + va); };
    for (unsigned i = 0; i < 39; ++i) {
        const auto row = kStoreTableBaseVa + i * 20;
        write(row, i == 38 ? 66 : i);
        write(row + 4, 500);
        for (unsigned a = 0; a < 6; ++a)
            vm[row + 12 + a] = i == 38 ? a == 4 : (is_preyas_family_species(i) ? a == 1 : true);
    }
    write(kUpgradePrices, 500);
    vm[kCardTable + 20] = 1;
    write(kTournamentTable, 0x20000);
    vm[kTournamentTable + 4] = 3;
    write(kTournamentTable + 8, 0x20008);
    write(0x20008 + 12, UINT32_MAX);
    const auto initial = vm;
    init(root.c_str(), &host, 0, 44);
    assert(initial == vm);
    // Verify challenge_rules.ini loading and env override precedence.
    const auto ini_dir = root / L"mods" / L"challenge_mode";
    std::filesystem::create_directories(ini_dir);
    const auto ini_file = ini_dir / L"challenge_rules.ini";
    {
        std::ofstream out(ini_file, std::ios::binary | std::ios::trunc);
        out << "# test config\nai_only = 1\narena = 0\nprices = 0\n";
    }
    _putenv_s("PS3_CHALLENGE_AI_ONLY", "");
    _putenv_s("PS3_CHALLENGE_ARENA", "");
    _putenv_s("PS3_CHALLENGE_PRICES", "");
    init(root.c_str(), &host, 1, 44);
    assert(vm[0x20008 + 9] == 2 && !vm[0x20008 + 1] && !vm[0x20008 + 17]);
    assert(read(kStoreTableBaseVa + 4) == 500 && !challenge_rules().rewards && challenge_rules().cpu);
    // Env var PS3_CHALLENGE_AI_ONLY=0 overrides ai_only=1 in INI; INI arena=0 & prices=0 remain active.
    std::copy(initial.begin(), initial.end(), vm.begin());
    _putenv_s("PS3_CHALLENGE_AI_ONLY", "0");
    init(root.c_str(), &host, 1, 44);
    assert(challenge_rules().cpu && !challenge_rules().arena && !challenge_rules().prices && challenge_rules().rewards);
    assert(read(kStoreTableBaseVa + 4) == 500);
    // Env var PS3_CHALLENGE_PRICES=1 overrides prices=0 in INI.
    std::copy(initial.begin(), initial.end(), vm.begin());
    _putenv_s("PS3_CHALLENGE_PRICES", "1");
    init(root.c_str(), &host, 1, 44);
    assert(challenge_rules().prices && read(kStoreTableBaseVa + 4) == 750);
    std::filesystem::remove(ini_file);
    _putenv_s("PS3_CHALLENGE_PRICES", "");
    std::copy(initial.begin(), initial.end(), vm.begin());
    _putenv_s("PS3_CHALLENGE_AI_ONLY", "1");
    init(root.c_str(), &host, 1, 44);
    assert(vm[0x20008 + 9] == 2 && !vm[0x20008 + 1] && !vm[0x20008 + 17]);
    assert(read(kStoreTableBaseVa + 4) == 500 && !challenge_rules().rewards);
    _putenv_s("PS3_CHALLENGE_AI_ONLY", "0");
    init(root.c_str(), &host, 2, 44);
    assert(vm[0x20008 + 1] == 2);
    assert(read(kStoreTableBaseVa + 38 * 20 + 4) == 750 && read(kUpgradePrices) == 750);
    assert(vm[kCardTable + 20] == 1 && vm[kCardTable + 21] == 128);
    assert(reward_70(1000) == 700 && reward_70(0) == 0);
    unsigned counts[6]{};
    for (unsigned i = 0; i < 39; ++i) {
        unsigned variants = 0;
        for (unsigned a = 0; a < 6; ++a) {
            auto va = kStoreTableBaseVa + i * 20 + 12 + a;
            if (vm[va]) {
                assert(initial[va]);
                ++counts[a];
                ++variants;
            }
        }
        assert(variants == 1);
    }
    for (auto n : counts)
        assert(n == 6 || n == 7);

    constexpr uint32_t save = 0x30000, battle = 0x40020, table = 0x50000, rec = battle + 0x1B70;
    constexpr uint32_t task = 0x60000, actor = 0x61000, enemy = 0x62000;
    vm[battle + 0x22BD] = 2;
    write(battle + 0x1B54, table);
    write(battle + 0x1B58, table + 6 * 20);
    for (unsigned p = 0; p < 2; ++p) {
        const auto hand = 0x70000 + p * 16;
        write(rec + p * 160 + 4, hand);
        write(rec + p * 160 + 8, hand + 3);
        vm[rec + p * 160 + 0x9C] = uint8_t(p);
        for (unsigned i = 0; i < 3; ++i)
            vm[hand + i] = uint8_t(i + 3 * p);
    }
    constexpr auto cpu = table + 60;
    write(table, 4);
    write(table + 4, 2);
    vm[table + 8] = vm[cpu + 8] = 1;
    vm[table + 9] = vm[cpu + 9] = 44;
    vm[cpu + 11] = 15;
    vm[cpu + 12] = 98;
    constexpr uint32_t decks = 0x6DE0C4;
    vm[decks + 0x880] = vm[decks + 0x881] = 1;
    std::copy_n(vm_base + cpu, 60, vm_base + decks + 0x220);
    constexpr unsigned expected[] = {30, 45, 60, 75, 90, 105};
    register_tasks(&host);
    ppu_context app_ctx{};
    app_ctx.gpr[3] = battle - 32;
    original[APP] = [](ppu_context *) {};
    write(battle - 32 + 0x14, 20);
    write(battle - 32 + 0x2520, 1);
    write(task + 0x14, 1);
    for (unsigned repeat = 0; repeat < 30; ++repeat) {
        unsigned t = repeat % 6;
        vm[save + 0x38] = uint8_t(t);
        hooks[APP](&app_ctx);
        battle_tick(task, battle - 32, save);
        for (int frame = 0; frame < 100; ++frame)
            battle_tick(task, battle - 32, save);
        assert((vm[cpu + 8] * 256u + vm[cpu + 9]) == 300 + expected[t]);
        assert(vm[cpu + 11] == 25 && vm[cpu + 12] == 100 && vm[table + 9] == 44);
        assert(active_balance(save).cap == t + 2);
    }

    ppu_context ctx{};
    ctx.gpr[2] = 0x10000;
    write(0x6ECEFC, save);
    write(0x12000, save);
    const auto level = save + 0x474 + 16;
    vm[level] = 6;
    ctx.gpr[3] = save + 0x474;
    assert(!upgrade(save + 0x474));
    ++vm[level];
    assert(upgrade(save + 0x474));
    original[STORE] = native_store;
    register_tasks(&host);
    ctx.gpr[3] = task;
    write(task + 0x20, 2);
    write(task + 0x370, 2);
    vm[task + 0x375] = 6;
    hooks[STORE](&ctx);
    assert(read(task + 0x370) == 1 && !grants);
    write(task + 0x20, 0);
    original[RESULTS_A] = [](ppu_context *) { assert(vm_read32(0x6DE958 + 0xCF8) == 700); };
    write(0x6DE958 + 0xCF8, 1000);
    hooks[RESULTS_A](&ctx);
    assert(read(0x6DE958 + 0xCF8) == 1000);
    write(battle + 0x2164, actor);
    write(battle + 0x2174, enemy);
    vm[enemy + 25] = 1;
    vm[enemy + 24] = 3;
    write(task + 0x14, 0x48);
    write(task + 0x28, 1);
    const auto owned = save + 0x474 + (4 * 6 + 2) * 20;
    write(owned, 4);
    write(owned + 4, 2);
    vm[owned + 8] = 1;
    vm[owned - 1] = vm[owned + 20] = 42;
    const auto deck = save + 0x458 + 0x2844;
    vm[deck + 1] = 26;
    vm[deck + 3] = 12;
    vm[deck + 5] = 18;
    const auto reserve = save + 0x474 + 6 * 20;
    write(reserve, 1);
    vm[reserve + 8] = 1;
    challenge_observe_battle_tick(task, battle - 32, save, 0x10);
    assert(!challenge_tracker().is_lost(4, 2));
    write(task + 0x28, 2);
    challenge_observe_battle_tick(task, battle - 32, save, 0x47);
    assert(!challenge_tracker().is_lost(4, 2));
    write(task + 0x28, 1);
    challenge_observe_battle_tick(task, battle - 32, save, 0x47);
    assert(challenge_tracker().is_lost(4, 2) && !read(owned));
    assert(vm_read16(deck) == 6 && vm_read16(deck + 2) == 12 && vm_read16(deck + 4) == 18);
    ctx.gpr[3] = task;
    ctx.gpr[4] = 4;
    vm[task + 0x37F] = 4;
    vm[task + 0x37B] = 2;
    vm[kStoreTableBaseVa + 4 * 20 + 12 + 2] = 1;
    write(task + 0x370, 2);
    hooks[STORE](&ctx);
    assert(read(task + 0x370) == 1);
    assert(!grants);
    const auto slot = root / "BLES00758-PLAYER-DATA-00";
    challenge_on_savedata_complete(1, "BLES00758-PLAYER-DATA-00", slot.string().c_str());
    challenge_tracker().lost.clear();
    challenge_on_savedata_complete(0, "BLES00758-PLAYER-DATA-00", slot.string().c_str());
    assert(challenge_tracker().is_lost(4, 2));
    assert(vm[owned - 1] == 42 && vm[owned + 20] == 42);
    // Unbound existing Normal slot (has PLAYER.BIN, no challenge_mode.json) must not be silently tagged.
    const auto normal_slot = root / "BLES00758-PLAYER-DATA-09";
    std::filesystem::create_directories(normal_slot);
    {
        std::ofstream(normal_slot / "PLAYER.BIN", std::ios::binary) << "NORMAL_SAVE";
    }
    challenge_on_savedata_complete(1, "BLES00758-PLAYER-DATA-09", normal_slot.string().c_str());
    assert(!std::filesystem::exists(normal_slot / "challenge_mode.json"));
    for (unsigned species : {62u, 63u}) {
        auto va = save + 0x474 + species * 120;
        write(va, species);
        vm[va + 8] = 1;
        assert(!challenge_tracker().remove_defeated(vm_base + save, species, 0));
        assert(read(va) == species);
    }
    // Last reserve is gone. Keep deck references valid without creating stock.
    {
        std::vector<uint8_t> data(0x2E48);
        NuzlockeTracker trial;
        constexpr unsigned fighter = 4 * 6;
        constexpr unsigned leon = 62 * 6;
        constexpr unsigned team = 0x458 + 0x2844;
        data[team + 1] = fighter;
        data[team + 2] = uint8_t(leon >> 8);
        data[team + 3] = uint8_t(leon);
        detail::write_be32(data.data() + 0x474 + fighter * 20, 4);
        data[0x474 + fighter * 20 + 8] = 1;
        const auto original = data;
        assert(!trial.remove_defeated(data.data(), 4, 0));
        assert(trial.lost.empty() && original == data);
        detail::write_be32(data.data() + 0x474 + leon * 20, 62);
        data[0x474 + leon * 20 + 8] = 1;
        assert(trial.remove_defeated(data.data(), 4, 0));
        assert(data[team] == data[team + 2] && data[team + 1] == data[team + 3]);
        assert(data[0x474 + leon * 20 + 8] == 1 && !data[0x474 + fighter * 20 + 8]);
    }
    write(task + 0x14, 0x4A);
    write(task + 0x1C, uint32_t(-3));
    write(task + 0x24, 0x63000);
    write(0x63000, 1);
    write(rec + 20, 0x70100);
    write(rec + 24, 0x70100);
    write(rec + 28, 0x70103);
    challenge_observe_battle_tick(task, battle - 32, save, 0x1A);
    assert(read(rec + 8) == 0x70002 && vm[0x70001] == 2 && vm[0x70100] == 1);
    assert(!challenge_tracker().can_select_slot(1));
    // Leonidas rotates on miss when another Bakugan is in hand, and stays if last in hand.
    g_fighters[0] = {62u, 0u, 0u, 0u};
    write(0x63000, 0);
    challenge_observe_battle_tick(task, battle - 32, save, 0x1A);
    assert(read(rec + 8) == 0x70001 && vm[0x70000] == 2 && vm[0x70101] == 0);
    assert(!challenge_tracker().can_select_slot(0));
    // With only 1 Bakugan left in hand, miss must NOT empty hand (no softlock).
    write(0x63000, 2);
    challenge_observe_battle_tick(task, battle - 32, save, 0x1A);
    assert(read(rec + 8) == 0x70001 && vm[0x70000] == 2);

    std::copy(initial.begin(), initial.end(), vm.begin());
    init(root.c_str(), &host, 3, 44);
    register_tasks(&host);
    for (auto hook : hooks)
        assert(hook);
    assert(active_balance(save).bonus == 30);
    NuzlockeTracker seeded;
    seeded.mode = ChallengeMode::Randomlock;
    seeded.seed = 888;
    assert(seeded.save_sidecar((root / "a" / "challenge_mode.json").wstring()));
    challenge_bind_slot((root / "a").wstring());
    assert(challenge_active_seed() == 888);
    const auto snapshot = vm;
    challenge_bind_slot((root / "b").wstring());
    assert(vm != snapshot);
    challenge_bind_slot((root / "a").wstring());
    assert(vm == snapshot);
    static_assert(kCardOwnership == 0x2B5C);
    static_assert(kCardCount == 191u);
    auto *cards = vm_base + save + kCardOwnership;
    const auto id = replacement_card(vm_base + save, challenge_active_seed(), 23);
    assert(id < kCardCount && id != 23 && id == replacement_card(vm_base + save, 888, 23));
    write(0x6ECEFC, save);
    write(0x12000, save);
    ctx.gpr[3] = task;
    ctx.gpr[4] = 23;
    write(task + 0x20, 1);
    vm[task + 0x37F] = 23;
    write(task + 0x370, 2);
    vm[task + 0x375] = 6;
    write16(kCardTable + 23 * 24 + 20, 550);
    const auto before = vm;
    hooks[STORE](&ctx);
    assert(grants == 1 && cards[id] == 1);
    auto expected_vm = before;
    expected_vm[save + 0x2B5C + id] = 1;
    assert(vm == expected_vm);
    assert(!cards[23] && std::count(cards, cards + kCardCount, 1) == 1);
    assert(!vm[save + 0x2704 + id]);
    // Cards 188..190 are purchasable in Randomlock (aligned with 191-row card table).
    const auto id_hi = replacement_card(vm_base + save, 888, 190);
    assert(id_hi < kCardCount && id_hi != 190 && !cards[id_hi]);
    write16(kCardTable + 190 * 24 + 20, 550);
    write16(task + 0x37E, 190);
    write(task + 0x370, 2);
    hooks[STORE](&ctx);
    assert(grants == 2 && cards[id_hi] == 1);
    std::fill_n(cards, kCardCount, 1);
    assert(replacement_card(vm_base + save, 888, 23) == kCardCount);
    write16(task + 0x37E, 23);
    write(task + 0x370, 2);
    hooks[STORE](&ctx);
    assert(read(task + 0x370) == 1 && grants == 2);

    write(0x6E7280, battle - 32);
    write(battle + 0x1B54, table);
    write(battle + 0x1B58, table + 60);
    write(rec + 4, 0x70000);
    write(rec + 8, 0x70003);
    vm[0x70001] = 1;
    write(table, 4);
    write(table + 20, 63);
    write(task + 0x38, 1);
    write(task + 0x14, 0x1B);
    original[BATTLE] = [](ppu_context *ctx) {
        assert(vm_read32(table) == 4 && vm_read32(table + 20) == 6);
        write32(reg(ctx, 3) + 0x14, 0x28);
    };
    hooks[BATTLE](&ctx);
    assert(read(table + 20) == 63 && read(task + 0x14) == 0x28);
    original[ROULETTE] = [](ppu_context *ctx) { write32(reg(ctx, 3) + 0x14, 6); };

    // Verify BUG-09: func_00042430 overwrites self+0x30..0x6F and self+0xB0..0xBF
    // BEFORE func_002BCF28 draws; frame_task must zero transform+alpha AFTER timeline.
    constexpr uint32_t ui_item = 0x65000, draw_list = 0x66000, groups_vec = 0x66100;
    constexpr uint32_t groups_begin = 0x66200, roulette_obj = 0x66300, app_dt_obj = 0x67000;
    write(0x6F05F4, app_dt_obj);
    write_f32(app_dt_obj + 0xF30, 0.5f);
    write(draw_list + 0xC, groups_vec);
    write(groups_vec + 4, groups_begin);
    write(groups_begin, roulette_obj + 0x20); // work = task + 0x20
    write16(ui_item + 0xA, 0);
    write(ui_item + 0xFC, 1); // col = 1
    write(ui_item + 0x14, 1);
    write_f32(ui_item + 0x18, 2.0f);
    vm[roulette_obj + 0x38] = 1; // confirmed
    write(roulette_obj + 0x34, 1); // selected col == 1
    static bool timeline_ran = false;
    static bool frame_draw_hidden = false;
    static float icon_drawn_frame = -1.0f;
    original[TIMELINE] = [](ppu_context *c) {
        timeline_ran = true;
        const uint32_t mat = reg(c, 8);
        const uint32_t col = reg(c, 9);
        // Simulate func_00042430 overwriting transform matrix and RGBA (1.0f).
        for (unsigned off = 0; off < 0x40; off += 4)
            write_f32(mat + off, 1.0f);
        for (unsigned off = 0; off < 0x10; off += 4)
            write_f32(col + off, 1.0f);
        set_reg(c, 3, 1);
    };
    original[DRAW2D] = [](ppu_context *c) {
        const uint32_t s = reg(c, 3);
        if (s == ui_item) {
            constexpr unsigned z[] = {0x30, 0x34, 0x38, 0x40, 0x44, 0x48, 0xBC};
            frame_draw_hidden = true;
            for (unsigned off : z)
                if (vm_read32(s + off) != 0u)
                    frame_draw_hidden = false;
        } else {
            icon_drawn_frame = vm_read_f32(s + 0x18);
        }
    };
    ppu_context ui_ctx{};
    ui_ctx.gpr[3] = ui_item;
    ui_ctx.gpr[4] = draw_list;
    hooks[FRAME](&ui_ctx);
    assert(timeline_ran && frame_draw_hidden);
    assert(vm_read_f32(ui_item + 0x18) == 11.0f);
    assert(read(roulette_obj + 0x24) == 1 && read(draw_list + 0x10) == 1);
    // Matrix and alpha must be restored after DRAW2D.
    assert(vm_read_f32(ui_item + 0x30) == 1.0f && vm_read_f32(ui_item + 0xBC) == 1.0f);

    // Verify icon_task updates self+0x18 from roulette_va[col] for both {0,1,2} and {3,4,5}.
    constexpr uint32_t icon_item = 0x65200;
    write16(icon_item + 0xA, 0);
    write_f32(icon_item + 0x18, 99.0f);
    for (unsigned base_attr : {0u, 3u}) {
        for (unsigned c = 0; c < 3u; ++c)
            write(roulette_va + c * 4u, base_attr + c);
        for (unsigned c = 0; c < 3u; ++c) {
            write(icon_item + 0xF8, c);
            icon_drawn_frame = -1.0f;
            ui_ctx.gpr[3] = icon_item;
            ui_ctx.gpr[4] = draw_list;
            hooks[ICON](&ui_ctx);
            assert(icon_drawn_frame == float(base_attr + c));
            assert(vm_read_f32(icon_item + 0x18) == 99.0f);
        }
    }
    unsigned attrs = 0;
    for (int n = 0; n < 100; ++n) {
        write(task + 0x14, 2);
        for (int i = 0; i < 36; ++i)
            hooks[ROULETTE](&ctx);
        assert(read(task + 0x14) == 4 && read(task + 0x30) < 6 && vm[task + 0x38] == 1);
        attrs |= 1u << read(task + 0x30);
        hooks[ROULETTE](&ctx);
    }
    assert(attrs == 63);
    vm[rec + 0x9C] = 1;
    write(task + 0x14, 0);
    write(task + 0x34, 1);
    write(roulette_va + 4, 2);
    original[ROULETTE] = [](ppu_context *ctx) {
        write32(reg(ctx, 3) + 0x30, vm_read32(roulette_va + 4));
    };
    hooks[ROULETTE](&ctx);
    assert(read(task + 0x30) < 6 && read(roulette_va + 4) == 2);

    // NuzlockeTracker: Leonidas immunity, loss recording, 3-slot lock cycle, atomic sidecar.
    NuzlockeTracker tr;
    tr.mode = ChallengeMode::Nuzlocke;
    tr.seed = 987654u;
    assert(!tr.mark_lost(62u, 0u));
    assert(!tr.mark_lost(63u, 4u));
    assert(tr.mark_lost(0u, 0u));
    assert(!tr.mark_lost(0u, 0u));
    assert(tr.is_lost(0u, 0u));
    assert(!tr.is_lost(62u, 0u));

    tr.on_miss_or_ringout(0u);
    assert(!tr.can_select_slot(0u));
    assert(tr.can_select_slot(1u));
    assert(tr.can_select_slot(2u));
    tr.on_slot_used(1u);
    assert(!tr.can_select_slot(0u));
    tr.on_slot_used(2u);
    assert(tr.can_select_slot(0u));

    const auto tmp = root / L"bakugan_challenge_test.json";
    std::filesystem::remove(tmp);
    assert(tr.save_sidecar(tmp.wstring()));
    NuzlockeTracker loaded;
    assert(loaded.load_sidecar(tmp.wstring()));
    assert(loaded.mode == ChallengeMode::Nuzlocke);
    assert(loaded.seed == 987654u);
    assert(loaded.lost.size() == 1u && loaded.is_lost(0u, 0u));
    std::filesystem::remove(tmp);

    // Also verify Preyas 2x3 navigation invariants.
    assert(preyas_roulette_initial_idx(1u) == 0u);
    assert(preyas_roulette_initial_idx(3u) == 5u);
    assert(preyas_roulette_step(0u, -1, 0) == 2u);
    assert(preyas_roulette_step(2u, 1, 0) == 0u);
    assert(preyas_roulette_step(0u, 0, 1) == 3u);
    assert(preyas_roulette_step(3u, 0, -1) == 0u);

    if (argc >= 2) {
        // Optional PAL offline table check, no guest execution.
        std::ifstream elf(argv[1], std::ios::binary);
        assert(elf.read(reinterpret_cast<char *>(vm_base + 0x10000), kNagaPatchMinVmSize - 0x10000));
        assert(read(kStoreTableBaseVa + 4) == 20000);
        assert(apply_hidden_bakugan_store_patch(vm_base, vm.size()));
        assert(apply_all_attributes_store_patch(vm_base, vm.size()));
        assert(apply_naga_store_patch(vm_base, vm.size()));
        patch_prices(vm_base);
        assert(read(kStoreTableBaseVa + 4) == 30000);
        assert(read(kStoreTableBaseVa + 38 * 20 + 4) == 750);
        assert(read(kUpgradePrices) == 750 && vm_read16(kCardTable + 20) == 3750);
        ShopVariants shop;
        shop.capture(vm_base);
        shop.distribute(vm_base, 42);
        unsigned totals[6]{};
        for (unsigned i = 0; i < 39; ++i)
            for (unsigned a = 0; a < 6; ++a)
                totals[a] += vm[kStoreTableBaseVa + 20 * i + 12 + a];
        for (unsigned count : totals)
            assert(count == 6 || count == 7);
        patch_story_difficulty(vm_base, vm.size(), challenge_rules());
        unsigned rounds = 0;
        for (unsigned t = 0; t < 6; ++t) {
            const auto entry = kTournamentTable + 12 * t;
            for (unsigned j = 0; j < vm[entry + 4]; ++j) {
                auto row = read(entry + 8) + 28 * j;
                assert(vm[row + 1] == 2);
                for (unsigned p = 4; p < 28; p += 8)
                    if (read(row + p) != UINT32_MAX)
                        assert(vm[row + p + 5] == 2);
                ++rounds;
            }
        }
        assert(rounds == 26);
        std::printf("PASS: PAL static tables, 39 shop rows, 26 rounds\n");
    }
    std::filesystem::remove_all(root);
    std::printf("PASS: balance, store, defeat, rotation, card, DLL, seed, Leonidas, sidecar and Preyas grid\n");
    return 0;
}
