// Follow the custom-name path of 483EE4 without editing the game's save names.
static void extra_label(ppu_context* ctx, uint32_t self, unsigned actor)
{
    auto call = *ctx;
    const uint32_t sp = uint32_t(ctx->gpr[1]) - 0x1A0;
    call.gpr[1] = sp;
    vm_write64(sp, ctx->gpr[1]);
    const char* label = actor == bakugan::extras::Alice ? "ALICE" : "HAL-G";
    for (unsigned i = 0; i <= 5; ++i) vm_write16(sp + 0xA0 + 2*i, label[i]);
    std::memcpy(vm_base + sp + 0x110, vm_base + self + 0x70, 64);
    std::memcpy(vm_base + sp + 0xC0, vm_base + self + 0xC0, 16);
    vm_write64(sp + 0x70, vm_read32(self + 0xD0));
    vm_write64(sp + 0x78, vm_read32(self + 0xD4));
    for (unsigned i : {0x80, 0x88, 0x90}) vm_write64(sp + i, 1);
    vm_write64(sp + 0x98, UINT64_MAX);
    call.gpr[3] = 1;
    call.gpr[4] = sp + 0xA0;
    call.gpr[5] = 0x3F;
    call.gpr[6] = 0x40;
    call.gpr[7] = 0x20;
    call.gpr[8] = 1;
    call.gpr[9] = sp + 0x110;
    call.gpr[10] = sp + 0xC0;
    call.fpr[1] = call.fpr[2] = std::bit_cast<float>(vm_read32(kModuleToc - 0x1598));
    func_002A3958(&call);
    extra_drain(&call);
}

template<bool portrait>
static void extra_panel(ppu_context* ctx)
{
    using namespace bakugan::extras;
    const auto original = portrait ? func_0048423C : func_00483B00;
    const uint32_t self = uint32_t(ctx->gpr[3]), list = uint32_t(ctx->gpr[4]);
    if (!enabled || ctx->gpr[2] != kModuleToc || !valid_guest_ptr(self) ||
        !valid_guest_ptr(list)) return original(ctx);
    const auto root = vm_read32(list + 12);
    if (!valid_guest_ptr(root)) return original(ctx);
    const auto table = vm_read32(root + 4);
    if (!valid_guest_ptr(table)) return original(ctx);
    const auto work = vm_read32(table + 4 * vm_read16(self + 10));
    if (!valid_guest_ptr(work)) return original(ctx);
    const auto records = vm_read32(work + 12);
    const auto slot = vm_read8(self + (portrait ? 0xF9 : 0xF8));
    const auto player = vm_read8(work + 0x11 + vm_read32(self + 0xF4) + 4 * slot);
    if (player >= 4 || !valid_guest_ptr(records)) return original(ctx);
    const auto actor = extra_display(records, player);
    if (!actor || actor > HalG)
        return original(ctx);

    if (portrait) vm_write8(self + 0xDA, 1);
    if (ppu_guest_call_ct(0x42430, kModuleToc, self + 0xDC, list, self, work,
                          work + 8, self + 0x30, self + 0xB0, 0) & 255) {
        if (portrait) {
            // Only the sprite timeline has frames 18/19. Never index the
            // guest deck or unlock array with a portrait frame.
            vm_write32(self + 0x18, std::bit_cast<uint32_t>(float(17 + actor)));
            const auto layer = vm_read32(self + 0x24);
            if (valid_guest_ptr(layer)) {
                const auto pose = vm_read32(layer + 4);
                if (valid_guest_ptr(pose)) vm_write16(pose + 0x14, 0xFFFF);
            }
            vm_write8(self + 0x2D, 255);
            vm_write8(self + 0x2C, 0);
        }
        ppu_guest_call_ct(0x2BCF28, kModuleToc, self, list, 1, 1, 0, 0, 0, 0);
        if (!portrait) extra_label(ctx, self, actor);
    }
    ctx->gpr[3] = 0;
}
