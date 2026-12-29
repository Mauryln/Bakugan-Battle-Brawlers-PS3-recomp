// Both mods need the native selector. Local extras must also clear their
// battle identities on return to the menu without changing the My Room row.
static bool selector_online;

static void local_extra_menu_update(ppu_context* ctx)
{
    const auto self = uint32_t(ctx->gpr[3]);
    if (ctx->gpr[2] == kModuleToc && valid_guest_ptr(self) &&
        vm_read32(self) == bakugan::port_va(0x00688DC0u)) {
        note_frontend_menu_active(false);
        if (bakugan::extras::enabled)
            bakugan::extras::reset();
    }
    func_00194D6C(ctx);
}

static void chara_select_task_update(ppu_context* ctx)
{
    constexpr uint32_t selector_vtable = bakugan::port_va(0x00689D08u);
    const uint32_t self = static_cast<uint32_t>(ctx->gpr[3]);
    if (ctx->gpr[2] == kModuleToc && valid_guest_ptr(self) &&
        vm_read32(self) == selector_vtable && vm_read32(self + 0x14) <= 14u) {
#ifdef BAKUGAN_LAN_BUILD
        if (selector_online) bakugan::online_ui::notify_chara_select(cellGcm_flip_request_count());
#endif
        extra_select(ctx, self);
    }
    func_001B6674(ctx);
    if (bakugan::extras::enabled && bakugan::extras::selector == self && self)
        extra_finish(self);
}

static void install_selector_hooks(bool online, bool players)
{
    selector_online = online;
    if (!online && !players) return;
#ifdef BAKUGAN_LAN_BUILD
    rsx_d3d12_backend_set_ui_tex_override(online ? bakugan::ui::patch_main_16_gtf_override
                                                : bakugan::ui::patch_extra_hud);
    ppu_register_function(bakugan::port_va(0x00194D6Cu),
                          online ? main_menu_task_update : local_extra_menu_update);
    ppu_register_function(bakugan::port_va(0x001B6674u), chara_select_task_update);
    if (online)
        ppu_register_function(bakugan::port_va(0x00192830u), main_menu_dispatch_guard);
#else
    rsx_d3d12_backend_set_ui_tex_override(bakugan::ui::patch_extra_hud);
    ppu_register_function(bakugan::port_va(0x00194D6Cu), local_extra_menu_update);
    ppu_register_function(bakugan::port_va(0x001B6674u), chara_select_task_update);
#endif
    if (players) {
        ppu_register_function(bakugan::port_va(0x002B5F90u), extra_move);
        ppu_register_function(bakugan::port_va(0x0040B3B8u), extra_candidate);
        ppu_register_function(bakugan::port_va(0x00482D60u), extra_frame);
        ppu_register_function(bakugan::port_va(0x0047FC98u), extra_badge);
        ppu_register_function(bakugan::port_va(0x0048423Cu), extra_panel<true>);
        ppu_register_function(bakugan::port_va(0x00483B00u), extra_panel<false>);
        ppu_register_function(0x000576C0, extra_player_load);
        ppu_register_function(0x00059694, extra_motion_poll);
    }
}
