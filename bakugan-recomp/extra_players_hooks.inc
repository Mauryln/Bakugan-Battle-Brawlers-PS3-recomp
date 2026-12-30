extern "C" PPU_THREAD_LOCAL void (*g_trampoline_fn)(void*);
static void extra_drain(ppu_context* call)
{
    while (auto next = g_trampoline_fn) {
        g_trampoline_fn = nullptr;
        next(call);
    }
}

static unsigned extra_deck(uint32_t self, unsigned player, unsigned actor)
{
    using namespace bakugan::extras;
    // PAL roster IDs select the deck and attribute. Motion sources live
    // separately in fighters[]. Never substitute another unlocked deck.
    const unsigned team = actor == Alice ? 5 : 15;
    for (unsigned p = 0; p < 4; ++p) {
        if (p != player && vm_read8(self + 0x21 + 10 * p) == team) return 16;
    }
    return team;
}

static unsigned extra_edge(unsigned actor)
{
    return actor == bakugan::extras::Alice ? 5 : 15;
}

// The port can transfer from a human to a CPU record on the same tick.
// Only the current unlocked record follows the cursor.
static unsigned extra_display(uint32_t records, unsigned player)
{
    using namespace bakugan::extras;
    const auto record = records + player * 10;
    const unsigned actor = selected[player].load();
    if (actor && vm_read8(record + 1) == team_for[player]) return actor;
    if (!selector || records != selector + 0x20 || vm_read8(record + 5)) return Base;
    const unsigned port = vm_read8(record + 4);
    if (port >= 4 || !column[port]) return Base;
    return vm_read32(selector + 0xB4 + port * 0x58) == extra_edge(column[port])
        ? column[port] : Base;
}

// PAL selector stores four 10-byte records. Extra identities live outside the
// guest arrays so the original 16-entry icon and unlock tables stay in bounds.
static void extra_select(ppu_context* ctx, uint32_t self)
{
    using namespace bakugan::extras;
    if (!enabled) return;
    const auto state = vm_read32(self + 0x14);
    if (state != 3) {
        // Keep the locked choices visible during OK confirmation.
        last_flip = state >= 4 && state <= 6 ? cellGcm_flip_request_count() : 0;
        selector = 0;
        available = 0;
        request = 0;
        return;
    }
    last_flip = cellGcm_flip_request_count();
    if (selector != self) {
        selector = self;
        for (auto& row : column) row = Base;
    }
    unsigned mask = 0;
    for (unsigned p = 0; p < 4; ++p) {
        if (vm_read8(self + 0x24 + 10 * p) < 4) mask |= 1u << p;
        if (selected[p] && vm_read8(self + 0x21 + 10 * p) != team_for[p]) {
            selected[p] = Base;
            owners[p] = 0;
        }
    }
    available = mask;
    if (!mask) return;
    if (!(mask & (1u << focus.load()))) focus = std::countr_zero(mask);
    const unsigned command = request.exchange(0);
    if (!command) return;
    const unsigned player = command >> 8;
    const unsigned actor = command & 255;
    if (player >= 4 || !(mask & (1u << player))) return;
    const auto record = self + 0x20 + 10 * player;
    if (actor == Base || selected[player] == actor) {
        selected[player] = Base;
        vm_write8(record + 5, 0);
        owners[player] = 0;
        return;
    }
    if (actor > HalG || vm_read8(record + 4) >= 4) return;
    const unsigned port = vm_read8(record + 4);
    const auto team = extra_deck(self, player, actor);
    if (team < 16) {
        auto call = *ctx;
        call.gpr[3] = self;
        call.gpr[4] = player;
        call.gpr[5] = team;
        const auto flag = self + 0x48 + 2 * team;
        const auto unlocked = vm_read8(flag);
        if (!unlocked) vm_write8(flag, 1);
        func_001B49D4(&call);
        extra_drain(&call);
        if (!unlocked) vm_write8(flag, 0);
        if (!(call.gpr[3] & 255) || vm_read8(record + 1) != team) return;
        vm_write8(record + 5, 1);
        call.gpr[3] = self;
        call.gpr[4] = player;
        call.gpr[5] = 0;
        func_001AE0F4(&call);
        extra_drain(&call);
        column[port] = Base;
        team_for[player] = team;
        selected[player] = actor;

        printf("[extra-players] P%u actor=%u team=%u\n", player + 1, actor, team);
        return;
    }
}

static void extra_player_load(ppu_context* ctx)
{
    using namespace bakugan::extras;
    const auto player = ctx->gpr[24];
    const auto self = uint32_t(ctx->gpr[3]);
    if (!enabled || ctx->lr != 0xBFDE8 || ctx->gpr[2] != kModuleToc ||
        player >= 4 || !valid_guest_ptr(self) || uint32_t(ctx->gpr[5]) != UINT32_MAX) {
        func_000576C0(ctx);
        return;
    }
    owners[player] = 0;
    const unsigned actor = selected[player].load();
    if (!actor || actor > HalG) {
        func_000576C0(ctx);
        return;
    }
    const auto& fighter = fighters[actor];
    owners[player] = self;
    // Mirror 576C0 -> 5757C with explicit D00 numbers. Alice has a duplicate
    // model where the regular 907 + 3 * index layout expects an animation.
    vm_write32(self + 0xB0, fighter.motion);
    vm_write8(self + 0x57E, 0);
    vm_write8(self + 0xBC, 0);
    vm_write8(self + 0xBF, 0);
    vm_write32(self + 0x94, 0);
    auto call = *ctx;
    call.gpr[1] -= 0xB0;
    vm_write64(call.gpr[1], ctx->gpr[1]);
    auto enqueue = [&](unsigned index, unsigned type, unsigned mode, unsigned offset) {
        const auto desc = uint32_t(call.gpr[1] + offset);
        vm_write16(desc, uint16_t(index));
        vm_write16(desc + 2, 0);
        vm_write16(desc + 4, uint16_t(mode));
        call.gpr[3] = vm_read32(vm_read32(kModuleToc - 0x72B0));
        call.gpr[4] = desc;
        call.gpr[5] = self;
        call.gpr[6] = 1;
        call.gpr[7] = type;
        call.gpr[8] = 0;
        func_00278910(&call);
        extra_drain(&call);
    };
    const auto bundle = actor == Alice && ventus && wind_pack ? first + 68 : fighter.bundle;
    enqueue(bundle, 3, 2, 0x7C);
    enqueue(fighter.model, 4, 0xFFFF, 0x70);
    ctx->gpr[3] = call.gpr[3];
    printf("[extra-players] P%u bundle=%u model=%u motion=%u\n",
           unsigned(player + 1), bundle, fighter.model, fighter.motion);
}

extern "C" void bakugan_extra_player_load(ppu_context* ctx)
{
    extra_player_load(ctx);
}

static void extra_motion_poll(ppu_context* ctx)
{
    using namespace bakugan::extras;
    const auto self = uint32_t(ctx->gpr[3]);
    if (enabled && ctx->gpr[2] == kModuleToc && valid_guest_ptr(self) &&
        vm_read32(self + 0x94) == 2 && vm_read8(self + 0x57D) == 2) {
        for (unsigned p = 0; p < 4; ++p) {
            if (owners[p] != self) continue;
            const auto actor = selected[p].load();
            const unsigned move = vm_read32(self + 0x574);
            if ((actor == Alice || actor == HalG) && move < 33) {
                // 59694 submits this request at 598B8. Only the object
                // belonging to this participant receives the private file.
                const auto target = first + (actor == HalG ? 35 : ventus && wind_pack ? 69 : 2) + move;
                if (vm_read32(self + 0x578) != target) {
                    vm_write32(self + 0x578, target);
                    printf("[extra-players] P%u actor=%u motion=%u\n", p + 1, actor, move);
                }
            }
            break;
        }
    }
    func_00059694(ctx);
}

// 34838 loads the portrait list before the stage requests the 3D models.
// 34570 reads species and attribute from a separate 24-byte copy.
static void extra_naga_hand(uint32_t arena, uint32_t portraits)
{
    using namespace bakugan::extras;
    constexpr uint32_t params = bakugan::port_va(0x5FB2A0u);
    if (!enabled || !valid_guest_ptr(arena) || vm_read32(params) != 470) return;
    const unsigned count = vm_read8(arena + 0x22BD);
    const auto table = vm_read32(arena + 0x1B54), end = vm_read32(arena + 0x1B58);
    if (count > 4 || !valid_guest_ptr(table) || end <= table ||
        end - table > 64*20 || (end - table) % 20) return;
    for (unsigned p = 0; p < count; ++p) {
        const auto record = arena + 0x1B70 + p * 0xA0;
        if (selected[p] != HalG || team_for[p] != 15 || vm_read8(record + 0x91) != 15) continue;
        const auto hand = vm_read32(record + 4);
        if (!valid_guest_ptr(hand) || vm_read32(record + 8) != hand + 3) continue;
        uint32_t entry = 0;
        for (unsigned i = 0; i < 3; ++i) {
            const unsigned id = vm_read8(hand + i);
            if (id >= (end - table) / 20) return;
            entry = table + 20 * id;
            if (vm_read32(entry) == 66) return;
        }
        // 8F584 appends records in hand order, not by global ball ID.
        // The last word is the owner's deck and must survive the copy.
        uint32_t portrait = 0;
        if (valid_guest_ptr(portraits)) {
            const auto begin = vm_read32(portraits + 8), limit = vm_read32(portraits + 12);
            if (valid_guest_ptr(begin) && limit > begin && limit - begin <= 64 * 24 &&
                (limit - begin) % 24 == 0) {
                unsigned slot = 0;
                for (auto icon = begin; icon < limit; icon += 24) {
                    if (vm_read32(icon + 20) != 15 || ++slot != 3) continue;
                    if (vm_read32(icon) == vm_read32(entry) &&
                        vm_read32(icon + 4) == vm_read32(entry + 4)) portrait = icon;
                    break;
                }
            }
        }
        vm_write32(entry, 66);
        vm_write32(entry + 4, 4);
        vm_write16(entry + 8, uint16_t(vm_read32(params)));
        for (unsigned i = 0; i < 5; ++i)
            vm_write8(entry + 11 + i, vm_read8(params + 4 + i));
        if (portrait) {
            for (unsigned offset = 0; offset < 20; offset += 4)
                vm_write32(portrait + offset, vm_read32(entry + offset));
        }
        printf("[extra-players] Naga portrait=%s\n", portrait ? "66_DA" : "unmatched");
        printf("[extra-players] P%u Hal-G slot 3 Naga Darkus\n", p + 1);
    }
}

void extra_portrait_load(ppu_context* ctx)
{
    if (ctx->lr == 0xBFBF8 && ctx->gpr[2] == kModuleToc) {
        const auto arena = uint32_t(ctx->gpr[29]);
        if (valid_guest_ptr(arena)) {
            bakugan::extras::ventus = vm_read8(arena + 0x22C3) == bakugan::arena::VENTUS;
            extra_naga_hand(arena, uint32_t(ctx->gpr[3]));
        }
    }
    func_00034838(ctx);
}

// The native camera follows the deck at 12A39C, 13809C and 13FD34.
// Duplicate PEN names can have different curves. Preserve the variant.
void extra_camera_load(ppu_context* ctx)
{
    using namespace bakugan::extras;
    const unsigned id = unsigned(ctx->gpr[4]);
    if (enabled && ctx->gpr[2] == kModuleToc) {
        unsigned target = id;
        if (actor_for_deck(5) == Alice) {
            if (id >= 1708 && id <= 1721) {
                const unsigned shot = id - 1708;
                constexpr unsigned moves[] = {1, 2, 2, 2, 2, 15, 16, 21, 17, 20, 19, 18, 28, 9};
                target = (from_jewls(moves[shot]) ? 1820 : 1834) + shot;
            } else if (id >= 1909 && id <= 1913) {
                const unsigned shot = id - 1909;
                target = (from_jewls(shot == 4 ? 28 : 10 + shot) ? 1949 : 1954) + shot;
            } else if (id == 1979) target = from_jewls(27) ? 1987 : 1988;
            else if (id == 1997 || id == 2014) target = id + (from_jewls(23) ? 8 : 9);
        }
        if (actor_for_deck(15) == HalG) {
            if (id >= 1848 && id <= 1861) target = id - 112;
            else if (id >= 1959 && id <= 1963) target = id - 40;
            else if (id == 1989 || id == 2007 || id == 2024) target = id - 8;
            if (wind_pack && target != id) {
                for (unsigned i = 0; i < std::size(klaus_shots); ++i) {
                    if (target != klaus_shots[i]) continue;
                    target = camera_base + i;
                    break;
                }
            }
        }
        if (target != id) {
            ctx->gpr[4] = target;
            printf("[extra-players] camera %u -> %u\n", id, target);
        }
    }
    func_0004D508(ctx);
}
