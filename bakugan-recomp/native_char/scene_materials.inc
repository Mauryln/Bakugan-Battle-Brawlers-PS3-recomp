u32 missing_index = ~0u;
if (s_scene_pass_ready && s_scene_pass.inspect_material && s_d3d.vp_cb_mapped[s_d3d.vp_parity]) {
    for (u32 d = 0; d < s_d3d.draw_count && d < MAX_DRAWS; ++d) {
        const D3D12DrawRecord* r = &s_d3d.draws[d];
        if (!r->is_vp) continue;
        if (r->is_clear) {
            if ((r->clear_mask & 0xF0u) && s_scene_pass.inspect_clear)
                s_scene_pass.inspect_clear(s_scene_pass.userdata, r->rt_off);
            continue;
        }
        if (!r->cmask || !(r->depth_key & 1u) || !r->native_char_tag || r->vp_cb_slot >= MAX_DRAWS) continue;
        const float* constants = (const void*)vp_cb_data((u32)s_d3d.vp_parity, r->vp_cb_slot);
        const u32 registers = r->vp_cb_bytes / 16u;
        const float* literals = s_d3d.vp_fpcb_mapped[s_d3d.vp_parity];
        const float* fp = r->scene_toon && literals && r->cb_slot < MAX_DRAWS
            ? literals + (u64)r->cb_slot * (VP_FPCB_STRIDE / sizeof(float)) + 20 : NULL;
        u32 tw = r->tex[0].w, th = r->tex[0].h;
        for (u32 u = 0; u < RSX_MAX_TEXTURES; ++u) {
            if (r->tex[u].set && r->tex[u].w == 512u && r->tex[u].h == 256u) {
                tw = 512u;
                th = r->blend ? 257u : 256u;
                break;
            }
        }
        s_scene_pass.inspect_material(s_scene_pass.userdata, r->native_char_tag, r->rt_off,
            r->scene_index_count, tw, th,
            r->scene_uv_reg < registers ? r->scene_uv_reg : 0,
            r->scene_diffuse_reg < registers ? r->scene_diffuse_reg : 0, constants, r->scene_toon, fp);
    }
    // If the current submission has no visual MC marker, find a
    // surviving draw in the same 3D pass, never suppressing its own geometry.
    if (s_scene_pass.missing_draw_index) {
        u32 rt, zeta;
        const float* view;
        const u32 target = s_scene_pass.missing_draw_index(s_scene_pass.userdata, &rt, &zeta, &view);
        if (target != ~0u) {
            u32 best = ~0u;
            for (u32 d = 0; d < s_d3d.draw_count && d < MAX_DRAWS; ++d) {
                const D3D12DrawRecord* r = &s_d3d.draws[d];
                if (r->is_vp && r->is_clear && (r->clear_mask & 0xF0u) && r->rt_off == rt)
                    best = missing_index = ~0u;
                if (!r->is_vp || r->is_clear || r->native_char_tag || !r->cmask ||
                    !(r->depth_key & 1u) || r->rt_off != rt || r->zeta_off != zeta ||
                    r->vp_cb_bytes < 12 * 16 || r->vp_cb_slot >= MAX_DRAWS) continue;
                const u32 distance = d > target ? d - target : target - d;
                if (distance >= best) continue;
                const float* bank = (const void*)vp_cb_data((u32)s_d3d.vp_parity, r->vp_cb_slot);
                if (!memcmp(view, bank + 32, 16 * sizeof(float))) {
                    missing_index = d;
                    best = distance;
                }
            }
        }
    }
}
