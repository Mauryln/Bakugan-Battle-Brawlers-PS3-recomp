/* Decode on demand only for an exact editor atlas match. */
const u8 *(*editor_icons)(u64 hash, u32 side, const u8 *src, const void *layout,
                          void (*decode)(u8 *, const u8 *, u32, const void *));
/* Inspect material constants before a replacement draws the whole model. */
void (*inspect_material)(void* userdata, u32 tag, u32 rt, u32 count,
                         u32 width, u32 height, u32 uv_reg, u32 diffuse_reg,
                         const float* constants, u32 toon, const float* literals);
u32 (*missing_draw_index)(void* userdata, u32* rt, u32* zeta, const float** view);

void (*color_clear)(void* userdata, u32 rt);
native_scene_stats (*capture)(void* userdata);
void (*presented)(native_scene_stats stats, u32 flip_id, u32 deferred);
void (*inspect_clear)(void* userdata, u32 rt);
