dr->scene_toon = dr->scene_uv_reg = dr->scene_diffuse_reg = 0;
if (dr->native_char_tag && s_scene_pass.inspect_material) {
    /* CGB variants relocate uniforms. Match the texcoord MAD and
     * directional diffuse MAD by operand, never by a cached VS index. */
    u32 start = st->transform_program_start * 16u;
    if (start >= st->vp_ucode_bytes) start = 0;
    for (u32 off = start; off + 16 <= st->vp_ucode_bytes; off += 16) {
        u32 op[4];
        memcpy(op, st->vp_ucode + off, sizeof(op));
        const u32 reg = (op[1] >> 12) & 1023u;
        if (((op[1] >> 22) & 31u) == 4u && reg < 468u) {
            const u32 a = ((op[1] & 255u) << 9) | (op[2] >> 23);
            const u32 b = (op[2] >> 6) & 0x1ffffu;
            const u32 c = ((op[2] & 63u) << 11) | (op[3] >> 21);
            // Only XY feed the atlas. Cg emits both XYXY/ZWZW and
            // XYXX/ZWZZ when other components are unused.
            if (((op[1] >> 8) & 15u) == 8 &&
                ((a == 0x1102 && b == 0x1103 && c == 0xbb03) ||
                 (a == 0x1002 && b == 0x1003 && c == 0xba03)))
                dr->scene_uv_reg = reg;
            if ((reg == 465 || reg == 466) && b == 0x1803 && (a & 3u) == 1 && (c & 3u) == 1)
                dr->scene_diffuse_reg = reg;
        }
        if (op[3] & 1u) break;
    }
}
