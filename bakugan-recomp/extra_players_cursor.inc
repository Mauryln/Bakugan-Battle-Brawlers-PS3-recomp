// The PAL navigation graph stores four neighbours per ID at 60B49C.
// IDs 18..22 are player settings and OK. Keep the guest on a legal edge
// index while the extra column is focused and resolve the row per port.
static void extra_move(ppu_context* ctx)
{
    using namespace bakugan::extras;
    const uint32_t cursor = uint32_t(ctx->gpr[3]);
    if (!enabled || !selector || ctx->gpr[2] != kModuleToc) return func_002B5F90(ctx);
    unsigned port = 0;
    while (port < 4 && cursor != selector + 0xA4 + port * 0x58) ++port;
    if (port == 4 || vm_read32(cursor + 4) != bakugan::port_va(0x60B49Cu)) return func_002B5F90(ctx);
    const auto id = vm_read32(cursor + 0x10);
    const unsigned keys = unsigned(ctx->gpr[4]);
    const bool right = keys & 0x88000, left = keys & 0x44000;
    const bool up = keys & 0x11000, down = keys & 0x22000;
    auto& row = column[port];
    if (row && id != extra_edge(row)) row = Base;
    if (!row) {
        if (right && (id == 5 || id == 15)) row = id == 5 ? Alice : HalG;
        else if (left && !right && (id == 16 || id == 17)) row = id == 16 ? Alice : HalG;
        else return func_002B5F90(ctx);
    } else if (right || left) {
        vm_write32(cursor + 0x10, right ? (row == Alice ? 16 : 17) : extra_edge(row));
        row = Base;
        ctx->gpr[3] = 1;
        return;
    } else if (down && row == Alice) {
        row = HalG;
    } else if (up && !down && row == HalG) {
        row = Alice;
    } else {
        if (up || down) row = Base;
        return func_002B5F90(ctx);
    }
    vm_write32(cursor + 0x10, extra_edge(row));
    ctx->gpr[3] = 1;
}

struct ExtraChoice {
    unsigned actor, deck, port;
};
static ExtraChoice pending_choices[4]{};
static uint32_t borrowed_unlock;

// 1B49D4 tests the roster flag even for an extra column. Restore it
// before the next participant is evaluated, including cancelled hovers.
static void restore_extra_unlock()
{
    if (borrowed_unlock) vm_write8(borrowed_unlock, 0);
    borrowed_unlock = 0;
}

// 1B5934 reads the candidate before checking the confirm button. Let the
// guest run its own 1B5E54 validation, lock and port handoff exactly once.
static void extra_candidate(ppu_context* ctx)
{
    using namespace bakugan::extras;
    const uint32_t manager = uint32_t(ctx->gpr[3]);
    const auto caller = ctx->lr;
    func_0040B3B8(ctx);
    if (!enabled || !selector || caller != 0x1B5934) return;
    restore_extra_unlock();
    const unsigned player = unsigned(ctx->gpr[22]) & 255;
    if (player >= 4) return;
    const auto record = selector + 0x20 + 10 * player;
    const unsigned port = vm_read8(record + 4);
    if (port >= 4 || manager != selector + 0x6C + port * 0x58) return;
    auto& row = column[port];
    if (!row || ctx->gpr[3] != extra_edge(row)) {
        row = Base;
        return;
    }
    const auto team = extra_deck(selector, player, row);
    if (team >= 16) {
        ctx->gpr[3] = 23; // No free deck. Never fall through to Random.
        return;
    }
    const auto flag = selector + 0x48 + 2 * team;
    if (!vm_read8(flag)) {
        borrowed_unlock = flag;
        vm_write8(flag, 1);
    }
    pending_choices[player] = {row, team, port};
    ctx->gpr[3] = team;
}

static void extra_finish(uint32_t self)
{
    using namespace bakugan::extras;
    restore_extra_unlock();
    for (unsigned p = 0; p < 4; ++p) {
        const auto choice = pending_choices[p];
        pending_choices[p] = {};
        const auto record = self + 0x20 + 10 * p;
        if (!choice.actor || vm_read8(record + 1) != choice.deck || !vm_read8(record + 5))
            continue;
        column[choice.port] = Base;
        team_for[p] = choice.deck;
        selected[p] = choice.actor;
        printf("[extra-players] confirmed P%u actor=%u team=%u port=%u\n",
               p + 1, choice.actor, choice.deck, choice.port);
    }
}

static uint32_t extra_grid_work(uint32_t item, uint32_t list)
{
    if (!valid_guest_ptr(item) || !valid_guest_ptr(list)) return 0;
    const auto root = vm_read32(list + 12);
    if (!valid_guest_ptr(root)) return 0;
    const auto table = vm_read32(root + 4);
    if (!valid_guest_ptr(table)) return 0;
    const auto work = vm_read32(table + 4 * vm_read16(item + 10));
    return valid_guest_ptr(work) ? work : 0;
}

static void extra_frame(ppu_context* ctx)
{
    using namespace bakugan::extras;
    const auto item = uint32_t(ctx->gpr[3]), list = uint32_t(ctx->gpr[4]);
    if (!enabled || !selector || ctx->gpr[2] != kModuleToc) return func_00482D60(ctx);
    const auto work = extra_grid_work(item, list);
    if (!work || vm_read8(work + 8) != 2 || vm_read32(work + 12) != selector + 0x20)
        return func_00482D60(ctx);
    const unsigned player = vm_read32(item + 0xDC);
    if (player >= 4) return func_00482D60(ctx);
    const auto actor = extra_display(selector + 0x20, player);
    const auto stack = vm_read32(item + 0x24);
    if (!actor || !valid_guest_ptr(stack)) return func_00482D60(ctx);
    const auto pose = vm_read32(stack + 4);
    if (!valid_guest_ptr(pose) || vm_read32(stack + 8) < pose + 96 ||
        vm_read16(pose + 0x2C) != 54) return func_00482D60(ctx);

    // 482D60 submits immediately. Resolve the layer BEFORE submitting the
    // single sprite of group 50, otherwise the edge frame is drawn too.
    const auto record = selector + 0x20 + 10 * player;
    const unsigned phase = vm_read8(record + 5);
    const auto clock = vm_read32(kModuleToc - 0x15B0);
    const auto timer = valid_guest_ptr(clock) ? vm_read32(clock) : 0;
    const float dt = valid_guest_ptr(timer) ? std::bit_cast<float>(vm_read32(timer + 0xF30)) : 1.f;
    auto advance = [&](uint32_t entry) {
        if (vm_read32(entry + 4) == 2) return;
        const float frame = std::bit_cast<float>(vm_read32(entry + 8));
        vm_write32(entry + 8, std::bit_cast<uint32_t>(frame + dt));
    };
    if (vm_read8(pose + 0x2F) != 17 + actor) {
        vm_write32(pose + 0x38, 0);
        vm_write32(pose + 0x50, 0);
    }
    vm_write32(item + 0xE4, extra_edge(actor));
    vm_write8(item + 0xDA, phase != 3);
    if (phase == 1 || phase == 3) {
        vm_write32(pose + 0x50, phase == 1 ? vm_read32(kModuleToc - 0x150C) : 0);
        vm_write32(pose + 0x48, phase == 1);
    } else {
        if (phase == 2 && vm_read32(pose + 0x4C) != 2) vm_write8(record + 7, 1);
        advance(pose + 0x48);
    }
    advance(pose + 0x30);
    vm_write8(pose + 0x2F, uint8_t(17 + actor));
    vm_write8(item + 0x2C, 0);
    vm_write8(item + 0x2D, 0);
    ppu_guest_call_ct(0x2BCF28, kModuleToc, item, list, 1, 1, 0, 0, 0, 0);
    ctx->gpr[3] = 0;
}


// The P1/CPU badges use the deck number in the stock menu. Keep their
// timeline and colour, but move their anchor from the borrowed deck.
static void extra_badge(ppu_context* ctx)
{
    using namespace bakugan::extras;
    const auto item = uint32_t(ctx->gpr[3]), list = uint32_t(ctx->gpr[4]);
    if (!enabled || !selector || !valid_guest_ptr(item) || ctx->gpr[2] != kModuleToc)
        return func_0047FC98(ctx);
    const auto id = vm_read8(item + 0x10C);
    unsigned player = 0;
    while (player < 4 && (!selected[player] || team_for[player] != id)) ++player;
    if (player == 4 || id >= 16) return func_0047FC98(ctx);
    const auto work = extra_grid_work(item, list);
    if (!work || vm_read32(work + 12) != selector + 0x20) return func_0047FC98(ctx);
    const auto record = selector + 0x20 + player * 10;
    const unsigned actor = extra_display(selector + 0x20, player);
    if (!actor || vm_read8(record + 1) != id) return func_0047FC98(ctx);
    unsigned index = 0;
    while (index < 16 && vm_read32(0x60B52C + index * 4) != id) ++index;
    if (index == 16) return func_0047FC98(ctx);
    if (ppu_guest_call_ct(0x42430, kModuleToc, item + 0xDC, list, item, work,
                          work + 8, item + 0x30, item + 0xB0, 0) & 255) {
        constexpr int x[] = {384, 469, 555, 640, 726, 811, 897, 982};
        const float dx = tile_x(actor) - (x[index % 8] - (index >= 8 ? 12 : 0));
        const float dy = tile_y(actor) - (index >= 8 ? 520.f : 439.f);
        const auto tx = vm_read32(item + 0x60), ty = vm_read32(item + 0x64);
        vm_write32(item + 0x60, std::bit_cast<uint32_t>(std::bit_cast<float>(tx) + dx));
        vm_write32(item + 0x64, std::bit_cast<uint32_t>(std::bit_cast<float>(ty) + dy));
        const auto badge = player + (vm_read8(record + 3) ? 3 : 0);
        vm_write32(item + 0x108, badge);
        vm_write32(item + 0x18, std::bit_cast<uint32_t>(float(badge)));
        ppu_guest_call_ct(0x2BCF28, kModuleToc, item, list, 1, 1, 0, 0, 0, 0);
        vm_write32(item + 0x60, tx);
        vm_write32(item + 0x64, ty);
    }
    ctx->gpr[3] = 0;
}
