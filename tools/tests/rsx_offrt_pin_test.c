#define _CRT_SECURE_NO_WARNINGS
#define COBJMACROS
#include <initguid.h>
#include <d3d12.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef uint8_t u8;
typedef uint32_t u32;
typedef uint64_t u64;

#define CHECK(expr) do { if (!(expr)) { fprintf(stderr, "FAIL: %s\n", #expr); exit(1); } } while (0)

#define MAX_OFF_RTS 4
#define MAX_DRAWS 8
#define RT_SRV_BASE 5
#define RSX_MAX_TEXTURES 4
#define PS3_LOG_FIRST(counter, limit) ((counter) < (limit) ? (++(counter), 1) : 0)

typedef struct {
    ID3D12Resource* res;
    ID3D12Resource* up;
    u32 off, w, h, scale, guest_w, guest_h, dxgi, st;
    int used;
    u64 last_used;
} OffRT;

typedef struct {
    int is_vp, is_clear;
    u32 rt_off, rt_mrt[3], rt_w, rt_h, rt_fmt;
    u32 zeta_off, zeta_w, zeta_h, zeta_fmt, depth_key;
    u32 sampled_units;
    struct { int set; u32 raw; } tex[RSX_MAX_TEXTURES];
} D3D12DrawRecord;

static struct {
    ID3D12Device* device;
    ID3D12GraphicsCommandList* cmd_list;
    ID3D12DescriptorHeap* rt_rtv_heap;
    ID3D12DescriptorHeap* srv_heap;
    D3D12_CPU_DESCRIPTOR_HANDLE rt_rtv_heap_cpu_base;
    D3D12_CPU_DESCRIPTOR_HANDLE srv_heap_cpu_base[2];
    u32 vp_parity;
    u32 rtv_descriptor_size, srv_inc, width, height;
    OffRT off_rt[MAX_OFF_RTS];
    D3D12DrawRecord draws[MAX_DRAWS];
    u32 draw_count;
    int window_closed;
} s_d3d;

static u32 g_guest_page_gen[1u << 20];
static u8 g_test_vm[1u << 22];
u8* vm_base = g_test_vm;
static u8 g_upload_buf[24 * 1024 * 1024];

static u32 cellGcmResolveOffset(u32 offset)
{
    if (offset == 0x0eab0000u) return 0;
    if (offset >= 0x00200000u) return 0xFFFFFFFFu;
    return offset ? (offset + 0x00200000u) : 0u;
}

static void render_frame_abort(int close_cmd_list)
{
    (void)close_cmd_list;
    CHECK(0 && "render scale must preserve all requested attachments");
}

static u32 rsx_surface_dxgi(u32 rsx_fmt)
{
    return rsx_fmt == 0x0B ? DXGI_FORMAT_R16G16B16A16_FLOAT : DXGI_FORMAT_R8G8B8A8_UNORM;
}

static unsigned retired;

static int retire_frame_resources(ID3D12Resource** resource, ID3D12Resource** upload)
{
    CHECK(resource && *resource);
    CHECK(upload);
    *resource = NULL;
    *upload = NULL;
    ++retired;
    return 1;
}

typedef struct { ID3D12ResourceVtbl* lpVtbl; } MockRes;
typedef struct { ID3D12DeviceVtbl* lpVtbl; } MockDev;
typedef struct { ID3D12GraphicsCommandListVtbl* lpVtbl; } MockCmd;

static ULONG STDMETHODCALLTYPE mock_release(ID3D12Resource* self) { (void)self; return 0; }
static HRESULT STDMETHODCALLTYPE mock_map(ID3D12Resource* self, UINT sub,
    const D3D12_RANGE* rng, void** data)
{
    (void)self; (void)sub; (void)rng;
    if (data) *data = g_upload_buf;
    return S_OK;
}
static void STDMETHODCALLTYPE mock_unmap(ID3D12Resource* self, UINT sub, const D3D12_RANGE* rng)
{
    (void)self; (void)sub; (void)rng;
}

static ID3D12ResourceVtbl g_res_vtbl = { .Release = mock_release, .Map = mock_map, .Unmap = mock_unmap };
static MockRes g_res_pool[32];
static u32 g_res_next = 0;

static HRESULT STDMETHODCALLTYPE mock_create_res(ID3D12Device* self,
    const D3D12_HEAP_PROPERTIES* hp, D3D12_HEAP_FLAGS hf, const D3D12_RESOURCE_DESC* desc,
    D3D12_RESOURCE_STATES st, const D3D12_CLEAR_VALUE* cv, REFIID iid, void** out)
{
    (void)self; (void)hp; (void)hf; (void)desc; (void)st; (void)cv; (void)iid;
    MockRes* r = &g_res_pool[g_res_next++ & 31u];
    r->lpVtbl = &g_res_vtbl;
    *out = r;
    return S_OK;
}
static void STDMETHODCALLTYPE mock_create_rtv(ID3D12Device* self, ID3D12Resource* r,
    const D3D12_RENDER_TARGET_VIEW_DESC* d, D3D12_CPU_DESCRIPTOR_HANDLE h)
{
    (void)self; (void)r; (void)d; (void)h;
}
static void STDMETHODCALLTYPE mock_create_srv(ID3D12Device* self, ID3D12Resource* r,
    const D3D12_SHADER_RESOURCE_VIEW_DESC* d, D3D12_CPU_DESCRIPTOR_HANDLE h)
{
    (void)self; (void)r; (void)d; (void)h;
}
static void STDMETHODCALLTYPE mock_barrier(ID3D12GraphicsCommandList* self, UINT n,
    const D3D12_RESOURCE_BARRIER* b) { (void)self; (void)n; (void)b; }
static void STDMETHODCALLTYPE mock_copy_tex(ID3D12GraphicsCommandList* self,
    const D3D12_TEXTURE_COPY_LOCATION* dst, UINT dx, UINT dy, UINT dz,
    const D3D12_TEXTURE_COPY_LOCATION* src, const D3D12_BOX* box)
{
    (void)self; (void)dst; (void)dx; (void)dy; (void)dz; (void)src; (void)box;
}

static ID3D12DeviceVtbl g_dev_vtbl = {
    .CreateCommittedResource = mock_create_res,
    .CreateRenderTargetView = mock_create_rtv,
    .CreateShaderResourceView = mock_create_srv,
};
static ID3D12GraphicsCommandListVtbl g_cmd_vtbl = {
    .ResourceBarrier = mock_barrier,
    .CopyTextureRegion = mock_copy_tex,
};
static MockDev g_dev = { &g_dev_vtbl };
static MockCmd g_cmd = { &g_cmd_vtbl };

#include "offrt_pin.inc"

int main(void)
{
    s_d3d.device = (ID3D12Device*)&g_dev;
    s_d3d.cmd_list = (ID3D12GraphicsCommandList*)&g_cmd;
    s_d3d.rt_rtv_heap = (ID3D12DescriptorHeap*)1;
    s_d3d.srv_heap = (ID3D12DescriptorHeap*)1;
    s_d3d.rtv_descriptor_size = 32;
    s_d3d.srv_inc = 32;
    s_d3d.width = 1280;
    s_d3d.height = 720;

    /* Frame 1: fill all 4 offscreen RTs (0x010000 is the portrait written once). */
    for (u32 i = 0; i < 4; i++) {
        s_d3d.draws[i] = (D3D12DrawRecord){
            .is_vp = 1, .rt_off = 0x00010000u * (i + 1u), .rt_w = 64, .rt_h = 64, .rt_fmt = 5
        };
    }
    s_d3d.draw_count = 4;
    off_rt_prepass();
    CHECK(off_rt_find(0x00010000u) == 0);
    /* All-zero guest RTs rely on D3D12 zero-init and skip staging buffers. */
    CHECK(s_d3d.off_rt[0].up == NULL);

    /* Frame 2: only sample 0x010000 while updating 0x020000 and introducing 0x050000. */
    s_d3d.draws[0] = (D3D12DrawRecord){
        .is_vp = 1, .rt_off = 0x00020000u, .rt_w = 64, .rt_h = 64, .rt_fmt = 5,
        .sampled_units = 1u, .tex = { { .set = 1, .raw = 0x00010000u } }
    };
    s_d3d.draws[1] = (D3D12DrawRecord){
        .is_vp = 1, .rt_off = 0x00050000u, .rt_w = 64, .rt_h = 64, .rt_fmt = 5
    };
    s_d3d.draw_count = 2;
    off_rt_prepass();
    CHECK(off_rt_find(0x00010000u) == 0);
    CHECK(off_rt_find(0x00050000u) == 2);

    /* Frame 3: sample 0x010000 indirectly through a resolve alias at 0x00100000,
     * bump raw offset page (must NOT invalidate), then introduce 0x060000. */
    s_rt_alias[0].dst = 0x00100000u;
    s_rt_alias[0].src = 0x00010000u;
    s_rt_alias[0].gen = 1u;
    s_rt_alias_n = 1;
    g_guest_page_gen[0x00100000u >> 12] = 99u;
    CHECK(off_rt_alias_find(0x00100000u) == 0);

    s_d3d.draws[0] = (D3D12DrawRecord){
        .is_vp = 1, .rt_off = 0x00020000u, .rt_w = 64, .rt_h = 64, .rt_fmt = 5,
        .sampled_units = 1u, .tex = { { .set = 1, .raw = 0x00100000u } }
    };
    s_d3d.draws[1] = (D3D12DrawRecord){
        .is_vp = 1, .rt_off = 0x00060000u, .rt_w = 64, .rt_h = 64, .rt_fmt = 5
    };
    s_d3d.draw_count = 2;
    off_rt_prepass();
    CHECK(off_rt_find(0x00010000u) == 0);
    CHECK(off_rt_find(0x00060000u) == 3);
    CHECK(retired == 2);

    /* Resolved guest EA write invalidates the alias immediately. */
    g_guest_page_gen[cellGcmResolveOffset(0x00100000u) >> 12] = 2u;
    CHECK(off_rt_alias_find(0x00100000u) == -1);

    s_scene_scale = 200;
    s_d3d.draw_count = 1;
    s_d3d.draws[0] = (D3D12DrawRecord){
        .is_vp = 1, .rt_off = BAKUGAN_SCENE_COLOR_OFFSET, .rt_w = BAKUGAN_SCENE_WIDTH,
        .rt_h = BAKUGAN_SCENE_HEIGHT, .zeta_off = 0x0f200000u, .zeta_w = BAKUGAN_SCENE_WIDTH,
        .zeta_h = BAKUGAN_SCENE_HEIGHT, .zeta_fmt = 2, .depth_key = 1
    };
    const u8 guest_pixel[] = {4, 1, 2, 3};
    memcpy(g_test_vm, guest_pixel, sizeof guest_pixel);
    check_scene_scale_layout();
    off_rt_prepass();
    const int scene = off_rt_find(BAKUGAN_SCENE_COLOR_OFFSET);
    CHECK(scene >= 0 && s_d3d.off_rt[scene].scale == 200);
    CHECK(s_d3d.off_rt[scene].w == 2240 && s_d3d.off_rt[scene].h == 1168);
    CHECK(off_rt_scale(0, BAKUGAN_SCENE_WIDTH, BAKUGAN_SCENE_HEIGHT) == 100);
    CHECK(off_rt_scale(BAKUGAN_SCENE_COLOR_OFFSET, BAKUGAN_SCENE_WIDTH, 720) == 100);
    const u32 pitch = (2240 * 4 + 255) & ~255u;
    const u8 rgba_pair[] = {1, 2, 3, 4, 1, 2, 3, 4};
    CHECK(memcmp(g_upload_buf, rgba_pair, sizeof rgba_pair) == 0);
    CHECK(memcmp(g_upload_buf + pitch, rgba_pair, sizeof rgba_pair) == 0);
    const u32 guest_end = BAKUGAN_SCENE_COLOR_OFFSET + BAKUGAN_SCENE_WIDTH * BAKUGAN_SCENE_HEIGHT * 4;
    CHECK(off_rt_containing(guest_end - 1) == scene);
    CHECK(off_rt_containing(guest_end) == -1);
    s_d3d.draw_count = 2;
    s_d3d.draws[1] = s_d3d.draws[0];
    s_d3d.draws[1].rt_off = 0;
    check_scene_scale_layout();
    CHECK(s_scene_scale == 100);

    s_render_scale = 300;
    s_d3d.draw_count = 4;
    s_d3d.draws[1] = (D3D12DrawRecord){.is_vp = 1, .rt_off = 0x02100000u, .rt_w = 640, .rt_h = 360};
    s_d3d.draws[2] = (D3D12DrawRecord){.is_vp = 1, .rt_off = 0x019e0000u, .rt_w = 1280, .rt_h = 720};
    s_d3d.draws[3] = (D3D12DrawRecord){.is_vp = 1, .rt_off = 0x024f0000u, .rt_w = 512, .rt_h = 512};
    off_rt_prepass();
    const OffRT* scene_3x = &s_d3d.off_rt[scene];
    CHECK(scene_3x->w == 3360 && scene_3x->h == 1752);
    const u8 rgba_triple[] = {1, 2, 3, 4, 1, 2, 3, 4, 1, 2, 3, 4};
    const u32 pitch_3x = (3360 * 4 + 255) & ~255u;
    for (u32 y = 0; y < 3; ++y)
        CHECK(memcmp(g_upload_buf + y * pitch_3x, rgba_triple, sizeof rgba_triple) == 0);
    CHECK(off_rt_containing(guest_end - 1) == scene && off_rt_containing(guest_end) == -1);
    const int half = off_rt_find(0x02100000u), full = off_rt_find(0x019e0000u), square = off_rt_find(0x024f0000u);
    CHECK(half >= 0 && s_d3d.off_rt[half].w == 1920 && s_d3d.off_rt[half].h == 1080);
    CHECK(full >= 0 && s_d3d.off_rt[full].w == 3840 && s_d3d.off_rt[full].h == 2160);
    CHECK(square >= 0 && s_d3d.off_rt[square].w == 1536 && s_d3d.off_rt[square].h == 1536);


    s_render_scale = 150;
    s_d3d.draws[3].rt_fmt = 0x0B;
    off_rt_prepass();
    CHECK(scene_3x->w == 1680 && scene_3x->h == 876);
    CHECK(s_d3d.off_rt[full].w == 1920 && s_d3d.off_rt[full].h == 1080);
    CHECK(s_d3d.off_rt[square].w == 512 && s_d3d.off_rt[square].h == 512);
    CHECK(off_rt_containing(guest_end - 1) == scene && off_rt_containing(guest_end) == -1);

    puts("PASS: offscreen RT pinning, guest alias identity, scene SSAA and 4K post-processing targets");
    return 0;
}
