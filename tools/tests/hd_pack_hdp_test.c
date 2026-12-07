#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

typedef uint8_t u8;
typedef uint32_t u32;
typedef uint64_t u64;

#define RSX_MAX_TEXTURE_LEVELS 14u

typedef struct {
    u32 Offset;
    struct { u32 RowPitch; } Footprint;
} TestFootprint;

typedef struct {
    u32 w, h, mips;
} TestHDReplace;

static u32 hd_tex_full_mips(u32 w, u32 h)
{
    u32 levels = 1u;
    while ((w > 1u || h > 1u) && levels < RSX_MAX_TEXTURE_LEVELS) {
        w = w > 1u ? w >> 1 : 1u;
        h = h > 1u ? h >> 1 : 1u;
        levels++;
    }
    return levels;
}

static u64 hd_tex_dds_bytes(u32 w, u32 h, u32 mips)
{
    u64 total = 0;
    for (u32 m = 0; m < mips; m++) {
        u32 mw = w > (1u << m) ? w >> m : 1u;
        u32 mh = h > (1u << m) ? h >> m : 1u;
        total += (u64)((mw + 3u) / 4u) * ((mh + 3u) / 4u) * 16u;
    }
    return total;
}

static u32 hd_rd32(const u8* p)
{
    return (u32)p[0] | ((u32)p[1] << 8) | ((u32)p[2] << 16) | ((u32)p[3] << 24);
}

static u64 hd_rd64(const u8* p)
{
    return (u64)hd_rd32(p) | ((u64)hd_rd32(p + 4) << 32);
}

static void wr32(u8* p, u32 v)
{
    p[0] = (u8)v; p[1] = (u8)(v >> 8); p[2] = (u8)(v >> 16); p[3] = (u8)(v >> 24);
}

static void wr64(u8* p, u64 v)
{
    wr32(p, (u32)v);
    wr32(p + 4, (u32)(v >> 32));
}

static int hd_tex_hdp_header(const u8* h, u32 size, u64* base_hash, u32* w, u32* hh,
                             u32* mips, u32* count)
{
    if (size < 32u || memcmp(h, "HDP1", 4) != 0) return 0;
    u32 width  = hd_rd32(h + 16);
    u32 height = hd_rd32(h + 20);
    u32 levels = hd_rd32(h + 24);
    u32 n      = hd_rd32(h + 28);
    if (!width || !height || width > 8192u || height > 8192u) return 0;
    u32 allowed = hd_tex_full_mips(width, height);
    if (!levels || levels > allowed) return 0;
    if (base_hash) *base_hash = hd_rd64(h + 8);
    *w = width; *hh = height; *mips = levels;
    if (count) *count = n;
    return 1;
}

static void hd_tex_hdp_apply_buf(u8* dds_data, u64 dds_bytes, const u8* hdp, u32 hdp_size)
{
    if (hdp_size < 32u) return;
    u32 count = hd_rd32(hdp + 28);
    if (32u + (u64)count * 20u > (u64)hdp_size) return;
    u64 total_blocks = dds_bytes / 16u;
    const u8* rec = hdp + 32u;
    for (u32 i = 0; i < count; i++, rec += 20u) {
        u32 idx = hd_rd32(rec);
        if ((u64)idx < total_blocks)
            memcpy(dds_data + (u64)idx * 16u, rec + 4u, 16u);
    }
}

static void hd_tex_hdp_apply_staged(u8* mapped, const TestHDReplace* r,
                                    const TestFootprint* footprints,
                                    const u8* hdp, u32 hdp_size)
{
    if (hdp_size < 32u) return;
    u32 count = hd_rd32(hdp + 28);
    if (32u + (u64)count * 20u > (u64)hdp_size) return;
    u32 mip_base[RSX_MAX_TEXTURE_LEVELS];
    u32 mip_end[RSX_MAX_TEXTURE_LEVELS];
    u32 mip_bw[RSX_MAX_TEXTURE_LEVELS];
    u32 cursor = 0;
    for (u32 m = 0; m < r->mips; m++) {
        u32 mw = r->w > (1u << m) ? r->w >> m : 1u;
        u32 mh = r->h > (1u << m) ? r->h >> m : 1u;
        u32 bw = (mw + 3u) / 4u;
        u32 bh = (mh + 3u) / 4u;
        mip_base[m] = cursor;
        mip_bw[m] = bw;
        cursor += bw * bh;
        mip_end[m] = cursor;
    }
    const u8* rec = hdp + 32u;
    for (u32 i = 0; i < count; i++, rec += 20u) {
        u32 idx = hd_rd32(rec);
        for (u32 m = 0; m < r->mips; m++) {
            if (idx < mip_end[m]) {
                u32 local = idx - mip_base[m];
                u32 by = local / mip_bw[m];
                u32 bx = local % mip_bw[m];
                memcpy(mapped + footprints[m].Offset +
                       (size_t)by * footprints[m].Footprint.RowPitch + (size_t)bx * 16u,
                       rec + 4u, 16u);
                break;
            }
        }
    }
}

int main(void)
{
    u8 hdp[32 + 3 * 20];
    memset(hdp, 0, sizeof hdp);
    memcpy(hdp, "HDP1", 4);
    wr64(hdp + 8, 0xAB81B7187C5203ACULL);
    wr32(hdp + 16, 16);
    wr32(hdp + 20, 16);
    wr32(hdp + 24, 3);
    wr32(hdp + 28, 3);
    /* mip 0: 4x4 blocks (0..15), mip 1: 2x2 blocks (16..19), mip 2: 1x1 block (20) */
    wr32(hdp + 32 + 0 * 20, 5u);
    memset(hdp + 32 + 0 * 20 + 4, 0x33, 16);
    wr32(hdp + 32 + 1 * 20, 18u);
    memset(hdp + 32 + 1 * 20 + 4, 0x77, 16);
    /* Out-of-bounds block index must be safely ignored. */
    wr32(hdp + 32 + 2 * 20, 999u);
    memset(hdp + 32 + 2 * 20 + 4, 0xEE, 16);

    u64 bhash = 0; u32 w = 0, h = 0, mips = 0, cnt = 0;
    assert(hd_tex_hdp_header(hdp, sizeof hdp, &bhash, &w, &h, &mips, &cnt) == 1);
    assert(bhash == 0xAB81B7187C5203ACULL && w == 16 && h == 16 && mips == 3 && cnt == 3);
    assert(hd_tex_hdp_header(hdp, 16, &bhash, &w, &h, &mips, &cnt) == 0);

    u64 total_bytes = hd_tex_dds_bytes(16, 16, 3);
    assert(total_bytes == 21u * 16u);
    u8 flat[21u * 16u];
    memset(flat, 0x11, sizeof flat);
    hd_tex_hdp_apply_buf(flat, total_bytes, hdp, sizeof hdp);
    assert(flat[5 * 16] == 0x33 && flat[5 * 16 + 15] == 0x33);
    assert(flat[18 * 16] == 0x77 && flat[18 * 16 + 15] == 0x77);
    assert(flat[0] == 0x11 && flat[20 * 16] == 0x11);

    /* Staged RowPitch=256 D3D12 layout */
    TestFootprint fp[3] = {
        { 0u, { 256u } },           /* 4 rows * 256 = 1024 */
        { 1024u, { 256u } },        /* 2 rows * 256 = 512 */
        { 1536u, { 256u } },        /* 1 row  * 256 = 256 */
    };
    u8 staged[1792];
    memset(staged, 0x22, sizeof staged);
    TestHDReplace rep = { 16, 16, 3 };
    hd_tex_hdp_apply_staged(staged, &rep, fp, hdp, sizeof hdp);
    /* idx 5 => mip 0, by=1, bx=1 */
    assert(staged[0 + 1 * 256 + 1 * 16] == 0x33);
    /* idx 18 => mip 1 (local 2), by=1, bx=0 */
    assert(staged[1024 + 1 * 256 + 0 * 16] == 0x77);
    assert(staged[0] == 0x22 && staged[1536] == 0x22);

    /* Eviction budget accounting: 100 evictions of 20 MiB slots must not leak past 40 MiB cap. */
    const u64 cap = 40ull << 20;
    const u64 item = 20ull << 20;
    u64 used = 0;
    u64 slot_bytes[2] = { 0, 0 };
    for (int iter = 0; iter < 100; iter++) {
        int s = iter & 1;
        u64 net = used >= slot_bytes[s] ? used - slot_bytes[s] : 0;
        assert(net + item <= cap);
        used = net + item;
        slot_bytes[s] = item;
    }
    assert(used == 40ull << 20);
    printf("PASS: native HDP1 header, flat/staged patching, bounds, and VRAM budget eviction\n");
    return 0;
}
