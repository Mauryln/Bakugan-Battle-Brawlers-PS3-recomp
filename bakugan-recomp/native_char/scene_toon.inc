// CGB material_fp.par 1254/1255. Several non-toon programs share the
// byte count, so verify all three patch offsets before interpreting fp_k.
if (dr && dr->native_char_tag && s_scene_pass.inspect_material && literals >= 54) {
    const u32 key = (dr->fp_addr >> 4) & 255u;
    const u32 *offsets = s_fp_const_offsets[key].offsets;
    const u32 span = s_fp_const_offsets[key].span;
    if (s_fp_const_offsets[key].fp_addr == dr->fp_addr) {
        if (literals == 54 && span == 0xa90 && offsets[7] == 0x180 &&
            offsets[23] == 0x470 && offsets[44] == 0x8e0) dr->scene_toon = 1254;
        if (literals == 59 && span == 0xcf0 && offsets[4] == 0x120 &&
            offsets[27] == 0x6a0 && offsets[50] == 0xb50) dr->scene_toon = 1255;
    }
}
