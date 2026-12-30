#include "d3d12_probe_renderer.h"
#include "../arena_effects.h"
#include "../port_region.h"
#include "d3d12_char_renderer.h"
#include "mc_bridge.h"
#include "skeleton_retarget.h"

#ifdef _WIN32

#include "rsx_d3d12_backend.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include "femc_player.h"
#include <d3d12.h>
#include <d3dcompiler.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <set>
#include <bitset>
#include <map>
#include <vector>
#include "editor_icons.h"

extern "C" unsigned cellGcm_flip_request_count();

namespace bakugan::native_char {

namespace {

struct ProbeVertex {
    float pos[3];
    float color[4];
};

struct alignas(16) ProbeConstants {
    float mvp[16];
    float vp_posscale[4];
    float vp_posoffset[4];
};

constexpr const char *kProbeHlsl = R"HLSL(
cbuffer ProbeCB : register(b0) {
    float4 mvp_row0;
    float4 mvp_row1;
    float4 mvp_row2;
    float4 mvp_row3;
    float4 vp_posscale;
    float4 vp_posoffset;
};

struct VSIn {
    float3 pos   : POSITION;
    float4 color : COLOR;
};

struct VSOut {
    float4 pos   : SV_POSITION;
    float4 color : COLOR;
};

VSOut VSMain(VSIn vin) {
    VSOut o;
    float4 p = float4(vin.pos, 1.0);
    float4 clip;
    clip.x = dot(mvp_row0, p);
    clip.y = dot(mvp_row1, p);
    clip.z = dot(mvp_row2, p);
    clip.w = dot(mvp_row3, p);
    /* Match RSX backend's exact GL->D3D12 Z remap from vp_cb */
    clip.xyz = clip.xyz * vp_posscale.xyz + clip.w * vp_posoffset.xyz;
    o.pos = clip;
    o.color = vin.color;
    return o;
}

float4 PSMain(VSOut pin) : SV_TARGET {
    return pin.color;
}
)HLSL";

void append_box(std::vector<ProbeVertex> &verts,
                float x0, float y0, float z0,
                float x1, float y1, float z1,
                float r, float g, float b, float a) {
    auto add_quad = [&](const float p0[3], const float p1[3],
                        const float p2[3], const float p3[3], float shade) {
        const float cr = r * shade, cg = g * shade, cb = b * shade;
        const ProbeVertex v0{{p0[0], p0[1], p0[2]}, {cr, cg, cb, a}};
        const ProbeVertex v1{{p1[0], p1[1], p1[2]}, {cr, cg, cb, a}};
        const ProbeVertex v2{{p2[0], p2[1], p2[2]}, {cr, cg, cb, a}};
        const ProbeVertex v3{{p3[0], p3[1], p3[2]}, {cr, cg, cb, a}};
        verts.push_back(v0); verts.push_back(v1); verts.push_back(v2);
        verts.push_back(v0); verts.push_back(v2); verts.push_back(v3);
    };
    const float c000[3] = {x0, y0, z0};
    const float c100[3] = {x1, y0, z0};
    const float c110[3] = {x1, y1, z0};
    const float c010[3] = {x0, y1, z0};
    const float c001[3] = {x0, y0, z1};
    const float c101[3] = {x1, y0, z1};
    const float c111[3] = {x1, y1, z1};
    const float c011[3] = {x0, y1, z1};

    add_quad(c001, c101, c111, c011, 1.00f); /* +Z */
    add_quad(c100, c000, c010, c110, 0.72f); /* -Z */
    add_quad(c101, c100, c110, c111, 0.88f); /* +X */
    add_quad(c000, c001, c011, c010, 0.65f); /* -X */
    add_quad(c011, c111, c110, c010, 1.00f); /* +Y */
    add_quad(c000, c100, c101, c001, 0.55f); /* -Y */
}

std::vector<ProbeVertex> build_probe_geometry() {
    std::vector<ProbeVertex> v;
    v.reserve(512);
    /* Experimentally verified from Bakugan WVP (c[8..11]): 1 world unit = 10 cm,
     * Hero feet at Y=0 (ndc.y=-0.756), head at Y~15.5 (ndc.y=+0.69), camera w~25.9.
     * 1) Magenta 3x3x3 cube (~30 cm) right beside MC torso (+X=3.5..6.5, Y=6.5..9.5). */
    append_box(v,  3.5f, 6.5f, -1.5f,  6.5f,  9.5f, 1.5f, 1.0f, 0.0f, 1.0f, 1.0f);
    /* 2) RGB XYZ axes from feet origin (0,0,0), 0.25 units thick: */
    append_box(v,  0.0f, -0.12f, -0.12f, 6.0f,   0.12f,  0.12f, 1.0f, 0.1f, 0.1f, 1.0f); /* +X Red */
    append_box(v, -0.12f,  0.0f, -0.12f, 0.12f, 15.5f,   0.12f, 0.1f, 1.0f, 0.1f, 1.0f); /* +Y Green */
    append_box(v, -0.12f, -0.12f,  0.0f, 0.12f,  0.12f,  6.0f,  0.1f, 0.35f, 1.0f, 1.0f); /* +Z Blue */
    /* 3) Foot anchor cross + marker at (0,0,0) in bright yellow-white. */
    append_box(v, -2.5f, 0.0f, -0.25f, 2.5f, 0.3f,  0.25f, 1.0f, 0.95f, 0.2f, 1.0f);
    append_box(v, -0.25f, 0.0f, -2.5f, 0.25f, 0.3f, 2.5f,  1.0f, 0.95f, 0.2f, 1.0f);
    append_box(v, -0.45f, 0.0f, -0.45f, 0.45f, 0.9f, 0.45f, 1.0f, 1.0f, 1.0f, 1.0f);
    return v;
}

bool is_finite_mat4(const float *m) {
    float max_abs = 0.0f;
    for (int i = 0; i < 16; ++i) {
        if (!std::isfinite(m[i])) return false;
        const float a = std::fabs(m[i]);
        if (a > max_abs) max_abs = a;
    }
    return max_abs > 1e-4f && max_abs < 1e7f;
}

/* Score a 4x4 block in RSX VP constants as a perspective MVP/ViewProj matrix.
 * In RSX shaders (dp4 clip.x, pos, c[k+0] .. dp4 clip.w, pos, c[k+3]), row 3
 * is the perspective W row (typically non-zero spatial entries + translation). */
float score_mvp_candidate(const float *m) {
    if (!is_finite_mat4(m)) return -1.0f;
    /* Row 3 (clip.w) should have non-zero direction (not (0,0,0,1) affine) or
     * if affine, check column 3 for transposed perspective. */
    const float r3_xyz = std::fabs(m[12]) + std::fabs(m[13]) + std::fabs(m[14]);
    const float c3_xyz = std::fabs(m[3]) + std::fabs(m[7]) + std::fabs(m[11]);
    const float diag = std::fabs(m[0]) + std::fabs(m[5]) + std::fabs(m[10]);
    if (diag < 1e-4f) return -1.0f;
    /* Prefer row-major perspective (r3_xyz in [0.1, 4.0], m[15] != 0). */
    if (r3_xyz > 0.05f && r3_xyz < 10.0f && std::fabs(m[15]) > 0.1f) {
        return 10.0f + std::min(r3_xyz, 2.0f);
    }
    /* Transposed perspective (column-major): */
    if (c3_xyz > 0.05f && c3_xyz < 10.0f && std::fabs(m[15]) > 0.1f) {
        return 5.0f;
    }
    return -1.0f;
}

struct ProbeRenderer {
    ID3D12Device *device = nullptr;
    ID3D12RootSignature *root_sig = nullptr;
    ID3D12PipelineState *pso_less = nullptr;
    ID3D12PipelineState *pso_greater = nullptr;
    ID3D12Resource *vb = nullptr;
    D3D12_VERTEX_BUFFER_VIEW vbv{};
    UINT vertex_count = 0;
    bool ready = false;
    D3D12CharRenderer char_renderer;
    FemcPlayer modular_char;
    SkeletonRetargeter retargeter;
    McBoneTable cached_mc_bones{};
    float skin_palette[kMaxMcBones][16]{};
    uint32_t last_valid_skin_count = 0;
    bool glb_ready = false;
    bool modular_ready = false;
    bool skin_scene_logged = false;
    bool deep_skin_dumped = false;
    uint32_t zero_probe_log_count = 0;

    /* Env overrides for experimental VP constant verification */
    int vp_slot_override = -1;
    int transpose_override = -1;
    bool clip_test = false;
    bool dump_vp_once = true;
    uint32_t total_frames = 0;

    /* Per-frame state */
    uint32_t frame_counter = 0;
    uint32_t mc_frames_seen = 0;
    uint32_t frame_mc_draws = 0;
    uint32_t frame_opaque = 0;
    uint32_t frame_blend = 0;
    uint32_t frame_shadow = 0;
    uint32_t frame_suppressed = 0;
    uint32_t frame_probe_draws = 0;
    uint32_t last_scene_mc_ea = 0;
    uint32_t last_scene_rt_off = 0;
    uint16_t last_snap_id = 0;
    uint32_t same_snap_run = 0;
    uint16_t frame_orphan_sid = 0;
    std::set<uint32_t> frame_rts;
    std::set<uint32_t> frame_zetas;
    std::set<uint32_t> frame_fps;
    std::set<int> frame_slots;
    std::set<uint64_t> frame_drawn_keys; /* (cplayermodel_ea << 32) | rt_off */

    struct SceneMaterial {
        int cell = -1;
        int eye_cell = -1;
        int brow_cell = -1;
        int face_blend_seen = 0;
        uint32_t light_reg = 0;
        float sun[3]{}, ambient[3]{}, diffuse[3]{};
    };
    std::map<uint64_t, SceneMaterial> materials;
    McDrawSnapshot last_valid_snapshot{};
    SceneMaterial last_material{};
    uint32_t last_frame = 0, last_rt = 0, last_zeta = 0, last_draw = 0;
    uint32_t skipped_owner = 0, mouth_frame = 0, eye_frame = 0, brow_frame = 0, replay_logs = 0;
    uint32_t eye_static_frames = 0, face_log_frame = 0, face_probe_logs = 0;
    std::set<uint64_t> logged_face_probes;
    int last_logged_eye = -1, last_logged_brow = -1, last_logged_mouth = -1;
    uint32_t invalid_snapshots = 0, invalid_cameras = 0;
    bool visual_tag = false;
    bool last_depth_greater = false;
    McDrawSnapshot inspected{};
    float last_view[16]{};
    ProbeConstants last_camera{};

    native_scene_stats pending{};
    std::bitset<kSnapshotRingSize> ring_slots;
    uint32_t display_epoch = 0, valid_epoch = 0;
    std::map<uint32_t, uint32_t> live_draws;

    void clear_color(uint32_t rt) {
        // Only a color clear invalidates the native draw on this target.
        if (auto it = live_draws.find(rt); it != live_draws.end()) {
            pending.draws -= it->second;
            pending.cleared += it->second;
            pending.reason = "stale_clear";
            live_draws.erase(it);
            std::erase_if(frame_drawn_keys, [rt](uint64_t key) { return uint32_t(key) == rt; });
        }
    }

    native_scene_stats capture() {
        if (pending.suppressed && !pending.draws && pending.cleared) pending.reason = "stale_clear";
        if (!pending.draws && !pending.reason && (visual_tag || (recent() && is_tracked_mc(last_valid_snapshot.cplayermodel_ea))))
            pending.reason = visual_tag ? "draw_skipped" : "no_matching_pass";
        pending.ring_used = static_cast<uint32_t>(ring_slots.count());
        auto result = pending;
        pending = {};
        ring_slots.reset();
        live_draws.clear();
        ++display_epoch;
        return result;
    }

    bool recent() const {
        return last_valid_snapshot.bones_valid && display_epoch - valid_epoch <= 2u &&
            (!skipped_owner || skipped_owner == last_valid_snapshot.cplayermodel_ea);
    }

    uint32_t replay_target() const {
        // A complete visual pass can be absent without a FIFO overflow. Bridge
        // at most two display packets. Offscreen batches do not age the pose.
        const auto owner = last_valid_snapshot.cplayermodel_ea;
        if (!modular_ready || visual_tag || !owner || !recent() || !is_tracked_mc(owner)) return ~0u;
        return last_draw;
    }

    void inspect_material(uint32_t tag, uint32_t rt, uint32_t count, uint32_t width,
                          uint32_t height, uint32_t uv, uint32_t diffuse, const float *bank,
                          uint32_t toon, const float *fp) {
        if (tag_pass_kind(tag) == PASS_SHADOW) return;
        // A marker whose ring slot was recycled cannot veto the same-view fallback.
        if (!tag_snapshot_id(tag)) return;
        ring_slots.set(tag_snapshot_id(tag) & (kSnapshotRingSize - 1u));
        if (inspected.seq != tag_snapshot_id(tag) && !read_snapshot(tag, inspected)) return;
        // A tagged owner is still active even when this sample lacks bones.
        if (rt == last_rt && inspected.cplayermodel_ea == last_valid_snapshot.cplayermodel_ea &&
            recent()) valid_epoch = display_epoch;
        if (rt == last_rt && (inspected.cplayermodel_ea != last_valid_snapshot.cplayermodel_ea ||
            (inspected.world_valid && inspected.bones_valid && inspected.bone_table_gen))) visual_tag = true;
        // D00[2577] facial atlases all use 512x256 textures on slot 0 (often bound on tex[1] behind 128x4 toon ramp).
        // Verified index counts:
        //   mouth (4x4): vanilla 216, female_mc split 53 + 163 (= 216)
        //   eye   (4x2): vanilla 209/207, female_mc split 40 + 169 (= 209) & 23 + 184 (= 207)
        //   brow  (4x2): remaining 512x256 slot-0 draws (8 + 225, 31 + 203)
        const bool is_face_tex = width == 512 && (height == 256 || height == 257) && uv;
        const bool mouth = is_face_tex && (height == 256 || count == 216 || count == 53 || count == 163);
        const bool eye_shape = is_face_tex && !mouth &&
            (count == 209 || count == 207 || count == 40 || count == 169 || count == 23 || count == 184);
        if (face_probe_logs < 40u && is_face_tex) {
            const uint64_t sig = (uint64_t(uint16_t(inspected.slot)) << 48) |
                                 (uint64_t(height & 0xFFFu) << 36) |
                                 (uint64_t(count & 0xFFFu) << 24) |
                                 (uint64_t(uv & 0xFFFu) << 12) |
                                 uint64_t(int(std::round(bank[4 * uv + 2] * 4)) & 15) |
                                 (uint64_t(int(std::round(bank[4 * uv + 3] * 4)) & 15) << 4);
            if (logged_face_probes.insert(sig).second) {
                const float *v = bank + 4 * uv;
                diag_log("[NATIVE_FACE_PROBE] slot=%d w=%u h=%u count=%u uv=%u v=(%.3f %.3f %.3f %.3f)\n",
                         inspected.slot, width, height, count, uv, v[0], v[1], v[2], v[3]);
                ++face_probe_logs;
            }
        }
        if (!is_face_tex && !diffuse && !fp) return;
        auto &mat = materials[(uint64_t(inspected.cplayermodel_ea) << 32) | rt];
        if (is_face_tex && inspected.slot == 0) {
            // VP MAD texCoord.xy * textureParameter.xy + textureParameter.zw
            const float *v = bank + 4 * uv;
            if (std::abs(v[0] - 1) < 0.01f && std::abs(v[1] - 1) < 0.01f) {
                const float x4 = v[2] * 4, y4 = v[3] * 4, y2 = v[3] * 2;
                const bool valid4x4 = std::abs(x4 - std::round(x4)) < 0.01f && std::abs(y4 - std::round(y4)) < 0.01f &&
                                      std::abs(x4) <= 3 && std::abs(y4) <= 3;
                const bool valid4x2 = std::abs(x4 - std::round(x4)) < 0.01f && std::abs(y2 - std::round(y2)) < 0.01f &&
                                      std::abs(x4) <= 3 && std::abs(y2) <= 1;
                if (mouth || (valid4x4 && !valid4x2)) {
                    if (valid4x4) {
                        mat.cell = (int(std::round(x4)) & 3) + 4 * (int(std::round(y4)) & 3);
                    }
                } else if (valid4x2) {
                    const int c4x2 = (int(std::round(x4)) & 3) + 4 * (int(std::round(y2)) & 1);
                    if (eye_shape) mat.eye_cell = c4x2;
                    else mat.brow_cell = c4x2;
                }
            }
        }
        if (mat.light_reg >= 1254 || (!fp && (!diffuse || mat.light_reg))) return;
        // The toon FP patches dirLightsParam[0], ambientColor and
        // dirLightsParam[2] inline. Other lit VPs use c16/c18 and ka/kd.
        const float white[] = {1.f, 1.f, 1.f};
        const bool shadow = toon == 1255;
        const float *dir = fp ? fp + (shadow ? 4 : 7) * 4 : bank + 16 * 4;
        const float *rgb = fp ? fp + (shadow ? 50 : 44) * 4 : bank + 18 * 4;
        const float *kd = fp ? white : bank + diffuse * 4;
        const float *ka = fp ? fp + (shadow ? 27 : 23) * 4 : kd - 4;
        float norm = 0, energy = 0;
        for (int i = 0; i < 3; ++i) {
            norm += dir[i] * dir[i];
            for (float v : {rgb[i], ka[i], kd[i]})
                if (!(v >= 0 && v <= 4)) return;
            energy += rgb[i] * kd[i];
        }
        if (!(norm > 0.8f && norm < 1.2f && energy > 0.01f)) return;
        mat.light_reg = fp ? toon : diffuse;
        for (int i = 0; i < 3; ++i) {
            mat.sun[i] = dir[i];
            mat.ambient[i] = std::clamp(0.75f + 0.35f * ka[i], 0.7f, 1.2f);
            mat.diffuse[i] = std::clamp(0.65f + 0.35f * (ka[i] + rgb[i] * kd[i]), 0.7f, 1.25f);
        }
    }

    void flush_frame_diag() {
        if (mode() == 6 && (invalid_snapshots || invalid_cameras || skipped_owner ||
            (visual_tag && !frame_probe_draws))) {
            diag_log("[NATIVE_CHAR][L8] frame=%u visual=%d fifo_owner=%08X invalid_snap=%u invalid_vp=%u draws=%u\n",
                     total_frames, visual_tag, skipped_owner, invalid_snapshots, invalid_cameras, frame_probe_draws);
        }
        ++total_frames;
        if (frame_mc_draws > 0) {
            ++mc_frames_seen;
            const bool should_log = (mc_frames_seen <= 5u) || ((mc_frames_seen % 120u) == 0u);
            if (should_log) {
                const PipelineStats st = get_pipeline_stats();
                diag_log(
                    "[NATIVE_CHAR][STAGE5:D3D12] frame=%u mc_draws=%u (op=%u bl=%u sh=%u) "
                    "probe_draws=%u suppressed=%u slots=%zu rts=%zu zetas=%zu fps=%zu | "
                    "ppu(load=%llu int=%llu mc=%llu pa=%llu rnd=%llu/%llu emit=%llu skip=%llu) "
                    "rsx(beg=%llu end=%llu)\n",
                    frame_counter, frame_mc_draws, frame_opaque, frame_blend, frame_shadow,
                    frame_probe_draws, frame_suppressed,
                    frame_slots.size(), frame_rts.size(), frame_zetas.size(), frame_fps.size(),
                    (unsigned long long)st.load_calls, (unsigned long long)st.integrate_calls,
                    (unsigned long long)st.tracked_mc_models, (unsigned long long)st.tracked_pa_models,
                    (unsigned long long)st.render_calls_mc, (unsigned long long)st.render_calls_total,
                    (unsigned long long)st.markers_emitted, (unsigned long long)st.markers_skipped,
                    (unsigned long long)st.rsx_begin_seen, (unsigned long long)st.rsx_end_seen);
            }
        } else if (total_frames == 60u || (total_frames % 300u) == 0u) {
            const PipelineStats st = get_pipeline_stats();
            diag_log(
                "[NATIVE_CHAR][HEARTBEAT] frames=%u mc_draws=0 | "
                "ppu(load=%llu int=%llu mc=%llu pa=%llu rnd=%llu/%llu emit=%llu skip=%llu) "
                "rsx(beg=%llu end=%llu)\n",
                total_frames,
                (unsigned long long)st.load_calls, (unsigned long long)st.integrate_calls,
                (unsigned long long)st.tracked_mc_models, (unsigned long long)st.tracked_pa_models,
                (unsigned long long)st.render_calls_mc, (unsigned long long)st.render_calls_total,
                (unsigned long long)st.markers_emitted, (unsigned long long)st.markers_skipped,
                (unsigned long long)st.rsx_begin_seen, (unsigned long long)st.rsx_end_seen);
        }
    }

    void reset_frame(uint32_t fi) {
        if (!modular_ready && mode() == 6) modular_ready = modular_char.poll_ready();
        flush_frame_diag();
        materials.clear();
        inspected.seq = 0;
        visual_tag = false;
        invalid_snapshots = invalid_cameras = 0;
        skipped_owner = mode() == 6 ? take_skipped_visual_owner() : 0;
        if (skipped_owner) {
            ++pending.suppressed;
            pending.reason = "begin_headroom";
        }
        frame_counter = fi;
        frame_mc_draws = 0;
        frame_opaque = 0;
        frame_blend = 0;
        frame_shadow = 0;
        frame_suppressed = 0;
        frame_probe_draws = 0;
        last_snap_id = 0;
        same_snap_run = 0;
        frame_orphan_sid = 0;
        frame_rts.clear();
        frame_zetas.clear();
        frame_fps.clear();
        frame_slots.clear();
        frame_drawn_keys.clear();
    }

    void preload_modular() {
        const char *path = std::getenv("NATIVE_CHAR_MANIFEST");
        modular_char.preload(path && *path ? path : "assets/female_mc/character.json",
                             path && *path && (!BAKUGAN_REGION_IS_NTSCU ||
                                 mods::femc_supports_us(std::filesystem::path(path).parent_path())));
    }

    int init(ID3D12Device *dev, ID3D12CommandQueue *queue) {
        device = dev;
        if (const char *e = std::getenv("NATIVE_CHAR_VP_SLOT"); e && *e)
            vp_slot_override = std::atoi(e);
        if (const char *e = std::getenv("NATIVE_CHAR_TRANSPOSE"); e && *e)
            transpose_override = std::atoi(e);
        if (const char *e = std::getenv("NATIVE_CHAR_CLIP_TEST"); e && std::atoi(e) != 0)
            clip_test = true;

        if (mode() == 6) {
            preload_modular(); // Also covers backend recreation.
            modular_char.start_gpu(dev, queue);
            ready = true;
            return 0; // The diagnostic probe pipeline is unused in modular mode.
        }

        /* Compile embedded HLSL */
        ID3DBlob *vs_blob = nullptr;
        ID3DBlob *ps_blob = nullptr;
        ID3DBlob *err_blob = nullptr;
        HRESULT hr = D3DCompile(kProbeHlsl, std::strlen(kProbeHlsl), "native_char_probe.hlsl",
                                nullptr, nullptr, "VSMain", "vs_5_0", 0, 0, &vs_blob, &err_blob);
        if (FAILED(hr)) {
            std::fprintf(stderr, "[NATIVE_CHAR] VS compile failed: %s\n",
                         err_blob ? static_cast<const char *>(err_blob->GetBufferPointer()) : "unknown");
            if (err_blob) err_blob->Release();
            return -1;
        }
        if (err_blob) { err_blob->Release(); err_blob = nullptr; }

        hr = D3DCompile(kProbeHlsl, std::strlen(kProbeHlsl), "native_char_probe.hlsl",
                        nullptr, nullptr, "PSMain", "ps_5_0", 0, 0, &ps_blob, &err_blob);
        if (FAILED(hr)) {
            std::fprintf(stderr, "[NATIVE_CHAR] PS compile failed: %s\n",
                         err_blob ? static_cast<const char *>(err_blob->GetBufferPointer()) : "unknown");
            if (err_blob) err_blob->Release();
            vs_blob->Release();
            return -1;
        }
        if (err_blob) { err_blob->Release(); err_blob = nullptr; }

        /* Root signature: 24 x 32-bit root constants at b0 (zero descriptor heaps needed). */
        D3D12_ROOT_PARAMETER param{};
        param.ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
        param.Constants.ShaderRegister = 0;
        param.Constants.RegisterSpace = 0;
        param.Constants.Num32BitValues = sizeof(ProbeConstants) / 4u;
        param.ShaderVisibility = D3D12_SHADER_VISIBILITY_VERTEX;

        D3D12_ROOT_SIGNATURE_DESC rs_desc{};
        rs_desc.NumParameters = 1;
        rs_desc.pParameters = &param;
        rs_desc.Flags = D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT;

        ID3DBlob *rs_blob = nullptr;
        hr = D3D12SerializeRootSignature(&rs_desc, D3D_ROOT_SIGNATURE_VERSION_1, &rs_blob, &err_blob);
        if (FAILED(hr)) {
            if (err_blob) err_blob->Release();
            vs_blob->Release();
            ps_blob->Release();
            return -1;
        }
        hr = device->CreateRootSignature(0, rs_blob->GetBufferPointer(), rs_blob->GetBufferSize(),
                                         IID_PPV_ARGS(&root_sig));
        rs_blob->Release();
        if (FAILED(hr)) {
            vs_blob->Release();
            ps_blob->Release();
            return -1;
        }

        D3D12_INPUT_ELEMENT_DESC layout[2]{};
        layout[0] = {"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0,
                     D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0};
        layout[1] = {"COLOR", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 12,
                     D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0};

        auto make_pso = [&](D3D12_COMPARISON_FUNC depth_func, ID3D12PipelineState **out_pso) -> HRESULT {
            D3D12_GRAPHICS_PIPELINE_STATE_DESC pd{};
            pd.pRootSignature = root_sig;
            pd.VS = {vs_blob->GetBufferPointer(), vs_blob->GetBufferSize()};
            pd.PS = {ps_blob->GetBufferPointer(), ps_blob->GetBufferSize()};
            pd.BlendState.RenderTarget[0].RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
            pd.SampleMask = UINT_MAX;
            pd.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
            pd.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
            pd.RasterizerState.DepthClipEnable = TRUE;
            pd.DepthStencilState.DepthEnable = TRUE;
            pd.DepthStencilState.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ALL;
            pd.DepthStencilState.DepthFunc = depth_func;
            pd.InputLayout = {layout, 2};
            pd.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
            pd.NumRenderTargets = 1;
            pd.RTVFormats[0] = DXGI_FORMAT_R8G8B8A8_UNORM;
            pd.DSVFormat = DXGI_FORMAT_D24_UNORM_S8_UINT;
            pd.SampleDesc.Count = 1;
            return device->CreateGraphicsPipelineState(&pd, IID_PPV_ARGS(out_pso));
        };

        hr = make_pso(D3D12_COMPARISON_FUNC_LESS_EQUAL, &pso_less);
        if (SUCCEEDED(hr)) hr = make_pso(D3D12_COMPARISON_FUNC_GREATER_EQUAL, &pso_greater);
        vs_blob->Release();
        ps_blob->Release();
        if (FAILED(hr)) {
            shutdown();
            return -1;
        }

        /* Upload static procedural probe geometry */
        const std::vector<ProbeVertex> verts = build_probe_geometry();
        vertex_count = static_cast<UINT>(verts.size());
        const UINT vb_bytes = vertex_count * static_cast<UINT>(sizeof(ProbeVertex));

        D3D12_HEAP_PROPERTIES hp{};
        hp.Type = D3D12_HEAP_TYPE_UPLOAD;
        D3D12_RESOURCE_DESC rd{};
        rd.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
        rd.Width = vb_bytes;
        rd.Height = 1;
        rd.DepthOrArraySize = 1;
        rd.MipLevels = 1;
        rd.SampleDesc.Count = 1;
        rd.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;

        hr = device->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &rd,
                                             D3D12_RESOURCE_STATE_GENERIC_READ, nullptr,
                                             IID_PPV_ARGS(&vb));
        if (FAILED(hr)) {
            shutdown();
            return -1;
        }
        void *mapped = nullptr;
        D3D12_RANGE rr{0, 0};
        if (SUCCEEDED(vb->Map(0, &rr, &mapped))) {
            std::memcpy(mapped, verts.data(), vb_bytes);
            vb->Unmap(0, nullptr);
        }
        vbv.BufferLocation = vb->GetGPUVirtualAddress();
        vbv.SizeInBytes = vb_bytes;
        vbv.StrideInBytes = sizeof(ProbeVertex);

        ready = true;
        const int m = mode();
        if (m == 4 || m == 5) {
            if (char_renderer.init(dev, queue)) {
                std::string glb_path = "assets/native_character/runo_test.glb";
                if (const char *env_glb = std::getenv("NATIVE_CHAR_GLB"); env_glb && *env_glb) {
                    glb_path = env_glb;
                }
                std::string err;
                if (char_renderer.load_glb(glb_path, err)) {
                    glb_ready = true;
                    retargeter.set_glb_skeleton(char_renderer.model());
                    diag_log("[NATIVE_CHAR][STAGE1:GLB] loaded '%s' prims=%zu tex=%zu bones=%zu h=%.2f scale=%.3f\n",
                             glb_path.c_str(),
                             char_renderer.model().primitives.size(),
                             char_renderer.model().textures.size(),
                             char_renderer.model().bones.size(),
                             char_renderer.model().height(),
                             char_renderer.auto_game_scale());
                } else {
                    diag_log("[NATIVE_CHAR][STAGE1:GLB] FAILED '%s': %s (fallback to original MC)\n",
                             glb_path.c_str(), err.c_str());
                }
            }
        }
        diag_log("[NATIVE_CHAR][STAGE1:D3D12] probe renderer ready (verts=%u mode=%d glb_ready=%d modular_ready=%d)\n",
                 vertex_count, m, glb_ready ? 1 : 0, modular_ready ? 1 : 0);
        return 0;
    }

    void shutdown() {
        modular_ready = false;
        last_valid_snapshot = {};
        modular_char.shutdown();
        glb_ready = false;
        char_renderer.shutdown();
        ready = false;
        if (vb) { vb->Release(); vb = nullptr; }
        if (pso_greater) { pso_greater->Release(); pso_greater = nullptr; }
        if (pso_less) { pso_less->Release(); pso_less = nullptr; }
        if (root_sig) { root_sig->Release(); root_sig = nullptr; }
        device = nullptr;
    }

    /* Multiply two 4x4 row-vector matrices: out = A * B. */
    static void mul_rowvec4x4(const float a[16], const float b[16], float out[16]) {
        for (int r = 0; r < 4; ++r) {
            for (int c = 0; c < 4; ++c) {
                out[r * 4 + c] =
                    a[r * 4 + 0] * b[0 * 4 + c] +
                    a[r * 4 + 1] * b[1 * 4 + c] +
                    a[r * 4 + 2] * b[2 * 4 + c] +
                    a[r * 4 + 3] * b[3 * 4 + c];
            }
        }
    }

    bool extract_mvp(const rsx_d3d12_scene_draw_ctx *ctx, const McDrawSnapshot *snap,
                     bool apply_world, ProbeConstants &cb) {
        if (!ctx->vp_cb_cpu || ctx->vp_cb_floats < 16u * 4u) return false;

        /* Experimentally verified from Bakugan MC VP_CB dump:
         *   c[0..3]  = View (row-vector)
         *   c[4..7]  = Projection
         *   c[8..11] = ViewProjection (row-vector -> transpose for dp4 rows)
         *   c[12..15] = Ortho2D */
        const int chosen_slot = (vp_slot_override >= 0) ? vp_slot_override : 8;
        const bool do_transpose = (transpose_override >= 0) ? (transpose_override != 0) : true;
        if (chosen_slot < 0 || uint32_t(chosen_slot) > (ctx->vp_cb_floats - 16u) / 4u) return false;
        const float *vp_src = ctx->vp_cb_cpu + chosen_slot * 4;
        if (!is_finite_mat4(vp_src)) return false;

        /* Combine MC's live World matrix (from root_node+0x180) with ViewProjection
         * so position, rotation, and per-scene scale work identically in editor AND battle. */
        float combined_rowvec[16];
        bool used_world = false;
        if (apply_world && snap && snap->world_valid) {
            mul_rowvec4x4(snap->world_mat, vp_src, combined_rowvec);
            if (!is_finite_mat4(combined_rowvec)) return false;
            used_world = true;
        }
        if (!used_world) {
            std::memcpy(combined_rowvec, vp_src, 16 * sizeof(float));
        }

        /* Standard OpenGL/RSX clip Z [-w, +w] -> D3D12 clip Z [0, +w] remap. */
        const float z_scale[4]  = {1.0f, 1.0f, 0.5f, 1.0f};
        const float z_offset[4] = {0.0f, 0.0f, 0.5f, 0.0f};

        /* Log once per scene transition (new CPlayerModel instance or new RT). */
        const uint32_t cur_mc = snap ? snap->cplayermodel_ea : 0u;
        const bool scene_changed = (cur_mc != last_scene_mc_ea || ctx->rt_off != last_scene_rt_off);
        if ((dump_vp_once || scene_changed) && ctx->has_color && ctx->has_depth) {
            dump_vp_once = false;
            last_scene_mc_ea = cur_mc;
            last_scene_rt_off = ctx->rt_off;
            skin_scene_logged = false;
            diag_log(
                "[NATIVE_CHAR][SCENE] mc=0x%08X draw=%u vs=%d fp=0x%X rt=0x%X zeta=0x%X "
                "vp=(%.0f,%.0f %.0fx%.0f) c=%d used_world=%d\n",
                cur_mc, ctx->draw_index, ctx->vs_idx, ctx->fp_addr, ctx->rt_off, ctx->zeta_off,
                ctx->viewport_x, ctx->viewport_y, ctx->viewport_w, ctx->viewport_h,
                chosen_slot, used_world ? 1 : 0);
            if (snap && snap->world_valid) {
                const float *wm = snap->world_mat;
                const float sx = std::sqrt(wm[0]*wm[0] + wm[1]*wm[1] + wm[2]*wm[2]);
                const float sy = std::sqrt(wm[4]*wm[4] + wm[5]*wm[5] + wm[6]*wm[6]);
                const float sz = std::sqrt(wm[8]*wm[8] + wm[9]*wm[9] + wm[10]*wm[10]);
                diag_log("  World_MC scale=(%.4f,%.4f,%.4f) pos=(%.3f,%.3f,%.3f)\n",
                         sx, sy, sz, wm[12], wm[13], wm[14]);
            } else {
                diag_log("  World_MC: unavailable (fallback to ViewProjection only)\n");
            }
            for (int c = 8; c < 12; ++c) {
                const float *v = ctx->vp_cb_cpu + c * 4;
                diag_log("  c[%2d] = (%9.4f, %9.4f, %9.4f, %9.4f)\n",
                         c, v[0], v[1], v[2], v[3]);
            }
            const float *m = combined_rowvec;
            auto proj_log = [&](const char *label, float x, float y, float z) {
                const float cx = m[0]*x + m[4]*y + m[8]*z + m[12];
                const float cy = m[1]*x + m[5]*y + m[9]*z + m[13];
                const float cz = m[2]*x + m[6]*y + m[10]*z + m[14];
                const float cw = m[3]*x + m[7]*y + m[11]*z + m[15];
                const float rx = cx * z_scale[0] + cw * z_offset[0];
                const float ry = cy * z_scale[1] + cw * z_offset[1];
                const float rz = cz * z_scale[2] + cw * z_offset[2];
                const float iw = (std::fabs(cw) > 1e-6f) ? (1.0f / cw) : 0.0f;
                diag_log("  proj %s -> ndc=(%.3f, %.3f, %.3f) w=%.3f %s\n",
                         label, rx * iw, ry * iw, rz * iw, cw,
                         (cw > 0.0f && std::fabs(rx*iw) <= 1.0f && std::fabs(ry*iw) <= 1.0f &&
                          rz*iw >= 0.0f && rz*iw <= 1.0f) ? "[IN_VIEW]" : "[OUT_OF_VIEW]");
            };
            const float head_y = used_world ? 155.0f : 15.5f;
            proj_log("feet(0,0,0)", 0.0f, 0.0f, 0.0f);
            proj_log("head", 0.0f, head_y, 0.0f);
        }

        if (do_transpose) {
            for (int r = 0; r < 4; ++r)
                for (int c = 0; c < 4; ++c)
                    cb.mvp[r * 4 + c] = combined_rowvec[c * 4 + r];
        } else {
            std::memcpy(cb.mvp, combined_rowvec, 16 * sizeof(float));
        }
        std::memcpy(cb.vp_posscale, z_scale, 4 * sizeof(float));
        std::memcpy(cb.vp_posoffset, z_offset, 4 * sizeof(float));
        return true;
    }

    int record_draw(const rsx_d3d12_scene_draw_ctx *ctx) {
        const int m = mode();
        if (m == 0) return 0;

        McDrawSnapshot snap{};
        bool have_snap = read_snapshot(ctx->native_char_tag, snap);
        const uint8_t pass = tag_pass_kind(ctx->native_char_tag);

        const bool missing_marker = ctx->native_char_tag == 0;
        bool held = false;
        if (m == 6 && pass != PASS_SHADOW && (!have_snap || !snap.world_valid || !snap.bones_valid || !snap.bone_table_gen)) {
            if (!missing_marker) {
                ++invalid_snapshots;
                pending.reason = have_snap ? "empty_skin" : "no_snapshot";
            }
            const bool same_view = ctx->vp_cb_cpu && ctx->vp_cb_floats >= 48 &&
                std::memcmp(last_view, ctx->vp_cb_cpu + 32, sizeof(last_view)) == 0;
            // Untagged calls are issued only by scene_materials.inc after
            // replay_target and an exact camera/RT/depth match.
            if (recent() && ctx->rt_off == last_rt && ctx->zeta_off == last_zeta &&
                (have_snap ? snap.cplayermodel_ea == last_valid_snapshot.cplayermodel_ea : same_view)) {
                snap = last_valid_snapshot;
                held = have_snap = true;
            } else if (!have_snap || !snap.world_valid) {
                return 0;
            }
        }
        ++frame_mc_draws;
        if (pass == PASS_OPAQUE) ++frame_opaque;
        else if (pass == PASS_BLEND) ++frame_blend;
        else if (pass == PASS_SHADOW) {
            ++frame_shadow;
            if (m == 6) return 0; // Keep the guest shadow draw and all its original state.
        }
        frame_rts.insert(ctx->rt_off);
        frame_zetas.insert(ctx->zeta_off);
        frame_fps.insert(ctx->fp_addr);
        if (have_snap) frame_slots.insert(snap.slot);

        if (m == 1) {
            /* Hito 2A: diagnostics only; also dump VP + World once per scene */
            if (ctx->has_color && ctx->has_depth) {
                ProbeConstants dummy{};
                extract_mvp(ctx, have_snap ? &snap : nullptr, true, dummy);
            }
            return 0;
        }

        /* Safety invariant 1: never suppress original MC if renderer / GLB / modular is not ready. */
        if (!ready) return 0;
        if ((m == 4 || m == 5) && !glb_ready) return 0;
        if (m == 6 && !modular_ready) {
            pending.reason = "not_ready";
            return 0;
        }

        /* Safety invariant 2: never suppress 2D UI / display composite passes (no depth). */
        if (!ctx->has_depth && ctx->rt_off == 0) return 0;

        if (missing_marker && (!held || !ctx->has_depth || !ctx->has_color)) return 0;

        /* Safety invariant 3: orphan-tag run guard. A single pa::CModel piece emits
         * at most ~60 draws; >128 consecutive draws with the same snapshot_id proves an
         * unclosed FIFO marker -> ignore that orphan sid only, keeping valid MC draws alive. */
        const uint16_t sid = tag_snapshot_id(ctx->native_char_tag);
        if (sid == frame_orphan_sid && sid != 0u) return 0;
        if (sid == last_snap_id) {
            ++same_snap_run;
        } else {
            last_snap_id = sid;
            same_snap_run = 1;
        }
        if (same_snap_run > 128u) {
            if (frame_orphan_sid != sid) {
                frame_orphan_sid = sid;
                pending.reason = "orphan";
                diag_log("[NATIVE_CHAR][GUARD] orphan tag sid=%u (>128 draws) -> ignoring sid for frame %u\n",
                         static_cast<unsigned>(sid), frame_counter);
            }
            return 0;
        }

        /* Check matrix validity BEFORE suppressing in Mode 3/5/6 (safe fallback to original MC). */
        const bool want_world = (m == 4 || m == 5 || m == 6) && have_snap && snap.world_valid;
        ProbeConstants cb{};
        // A held world transform must stay paired with its camera.
        if (held) cb = last_camera;
        bool mvp_ok = held || extract_mvp(ctx, have_snap ? &snap : nullptr, want_world, cb);
        if (m == 6 && mvp_ok && cb.mvp[12] == 0 && cb.mvp[13] == 0 &&
            cb.mvp[14] == 0 && cb.mvp[15] == 0) mvp_ok = false;
        if (!mvp_ok && ctx->has_color && ctx->has_depth) {
            ++invalid_cameras;
            pending.reason = "invalid_camera";
            if (m != 6 || pass == PASS_SHADOW || !recent() || !have_snap ||
                last_rt != ctx->rt_off || last_zeta != ctx->zeta_off ||
                last_valid_snapshot.cplayermodel_ea != snap.cplayermodel_ea) return 0;
            // Keep the camera and pose from the same frame. A replay must not
            // extend the lifetime of either when the next frame is also bad.
            cb = last_camera;
            snap = last_valid_snapshot;
            held = mvp_ok = true;
        }

        // A zero-area pass must not consume the only draw for this owner/RT.
        if (m == 6 && (!ctx->has_color || !ctx->has_depth)) {
            if (!pending.draws) pending.reason = "no_color_depth";
            return 0;
        }
        if (m == 6 && (!(ctx->viewport_w >= 1) || !(ctx->viewport_h >= 1))) {
            pending.reason = "scissor_empty";
            return 0;
        }
        int action = 0;
        if (m == 3) {
            action |= RSX_SCENE_ACTION_SUPPRESS;
            ++frame_suppressed;
        } else if (!missing_marker && m == 5 && pass != PASS_SHADOW) {
            /* Hito 6B/7A: in Mode 5, preserve the MC's native ground shadow pass (PASS_SHADOW)
             * while suppressing all MC visual draws (including wrist mobile slot 22). */
            action |= RSX_SCENE_ACTION_SUPPRESS;
            ++frame_suppressed;
        }

        /* Draw native geometry once per (MC instance, render target) on color+depth passes. */
        if (ctx->has_color && ctx->has_depth && pass != PASS_SHADOW && mvp_ok) {
            const uint32_t owner_id = have_snap ? snap.cplayermodel_ea : 1u;
            const uint64_t dedup_key = (static_cast<uint64_t>(owner_id) << 32) | ctx->rt_off;
            if (frame_drawn_keys.insert(dedup_key).second) {
                auto *cmd = static_cast<ID3D12GraphicsCommandList *>(ctx->command_list);
                /* depth_key bits [2..4] carry RSX depth func - 0x200: 1=LESS, 3=LEQUAL, 4=GREATER, 6=GEQUAL */
                const uint32_t dfunc = (ctx->depth_key >> 2) & 0x7u;
                const bool greater = missing_marker ? last_depth_greater : (dfunc == 4u || dfunc == 6u);
                if (m == 6) {
                    if (have_snap && snap.bones_valid && snap.bone_table_gen != 0u &&
                        cached_mc_bones.generation != snap.bone_table_gen) {
                        McBoneTable tbl{};
                        if (get_mc_bone_table(snap.bone_table_gen, tbl)) {
                            cached_mc_bones = tbl;
                        }
                    }
                    bool matching_table = snap.bones_valid && snap.bone_table_gen &&
                        cached_mc_bones.generation == snap.bone_table_gen;
                    if (!matching_table && recent() && last_rt == ctx->rt_off && last_zeta == ctx->zeta_off &&
                        owner_id == last_valid_snapshot.cplayermodel_ea &&
                        cached_mc_bones.generation == last_valid_snapshot.bone_table_gen) {
                        snap = last_valid_snapshot;
                        cb = last_camera;
                        held = matching_table = true;
                    }
                    CharRenderParams cp{};
                    std::memcpy(cp.mvp, cb.mvp, 16 * sizeof(float));
                    std::memcpy(cp.vp_posscale, cb.vp_posscale, 4 * sizeof(float));
                    std::memcpy(cp.vp_posoffset, cb.vp_posoffset, 4 * sizeof(float));
                    if (want_world) {
                        const float glb_to_cm = (modular_char.body_height() < 4.0f) ? 100.0f : 1.0f;
                        cp.model_scale = glb_to_cm;
                    } else {
                        cp.model_scale = modular_char.auto_game_scale();
                    }
                    cp.model_offset[0] = cp.model_offset[1] = cp.model_offset[2] = 0.0f;
                    cp.wireframe = false;
                    cp.depth_greater = held ? last_depth_greater : greater;
                    cp.lighting_mode = 0;
                    cp.enable_outline = true;
                    cp.outline_width = 1.0f;
                    const uint32_t flip = cellGcm_flip_request_count();
                    const uint32_t field = want_world ? bakugan::arena::active_field(flip) : 0;
                    if (field == bakugan::arena::VENTUS)
                        cp.ventus_frame = bakugan::arena::ventus_frame.load(std::memory_order_relaxed);
                    auto mat = held ? last_material : materials[dedup_key];
                    const bool same_owner = last_rt == ctx->rt_off && last_valid_snapshot.cplayermodel_ea == owner_id;
                    if (!held && mat.cell >= 0) mouth_frame = total_frames;
                    if (mat.cell < 0 && total_frames - mouth_frame <= 1 && same_owner) mat.cell = last_material.cell;
                    if (!held && mat.eye_cell >= 0) eye_frame = total_frames;
                    if (mat.eye_cell < 0 && total_frames - eye_frame <= 1 && same_owner) mat.eye_cell = last_material.eye_cell;
                    if (!held && mat.brow_cell >= 0) brow_frame = total_frames;
                    if (mat.brow_cell < 0 && total_frames - brow_frame <= 1 && same_owner) mat.brow_cell = last_material.brow_cell;

                    const char *eye_src = mat.eye_cell >= 0 ? "guest_uv" : "fallback_idle";
                    const char *brow_src = mat.brow_cell >= 0 ? "guest_uv" : "fallback_idle";
                    const char *mouth_src = mat.cell >= 0 ? "guest_uv" : "fallback_idle";
                    int eff_eye = mat.eye_cell >= 0 ? mat.eye_cell : 0;
                    if (mat.eye_cell >= 0 && mat.eye_cell != last_material.eye_cell) {
                        eye_static_frames = 0;
                    } else {
                        ++eye_static_frames;
                    }
                    // Natural deterministic idle blink (~0.15s every ~3.5s at 30fps) when scene sends no eye changes.
                    if (eff_eye == 0 && eye_static_frames > 60u) {
                        const uint32_t phase = total_frames % 105u;
                        if (phase < 5u) {
                            eff_eye = 1;
                            eye_src = "fallback_idle";
                        }
                    }
                    cp.mouth_cell = mat.cell >= 0 ? static_cast<uint32_t>(mat.cell) : 0u;
                    cp.eye_shape_cell = static_cast<uint32_t>(eff_eye & 7);
                    cp.brow_cell = mat.brow_cell >= 0 ? static_cast<uint32_t>(mat.brow_cell & 7) : 0u;
                    if (eff_eye != last_logged_eye || int(cp.brow_cell) != last_logged_brow ||
                        int(cp.mouth_cell) != last_logged_mouth || (total_frames - face_log_frame) >= 60u) {
                        diag_log("[NATIVE_FACE] frame=%u eye=%u(%s) brow=%u(%s) mouth=%u(%s)\n",
                                 total_frames, cp.eye_shape_cell, eye_src, cp.brow_cell, brow_src, cp.mouth_cell, mouth_src);
                        last_logged_eye = eff_eye;
                        last_logged_brow = static_cast<int>(cp.brow_cell);
                        last_logged_mouth = static_cast<int>(cp.mouth_cell);
                        face_log_frame = total_frames;
                    }
                    // A missing or invalid stage key leaves the model-facing default intact.
                    const bool scene_lit = want_world && mat.light_reg &&
                        apply_scene_light(cp, snap.world_mat, mat.sun, mat.ambient, mat.diffuse);
                    if ((held && (total_frames - last_frame == 1u) && replay_logs++ < 12u) ||
                        mc_frames_seen < 5 || mat.cell != last_material.cell ||
                        mat.light_reg != last_material.light_reg) {
                        diag_log("[NATIVE_CHAR][L8] frame=%u draw=%u held=%d missing=%d mouth=%d light_source=%u model_light=(%.2f %.2f %.2f)\n",
                                 total_frames, ctx->draw_index, held, missing_marker, mat.cell, scene_lit ? mat.light_reg : 0u,
                                 cp.light_dir[0], cp.light_dir[1], cp.light_dir[2]);
                    }
                    if (!matching_table) pending.reason = "empty_skin";
                    const McSelectors sel = decode_mc_selectors(snap.selectors);
                    if (!modular_char.draw(cmd, cp, sel, &snap, matching_table ? &cached_mc_bones : nullptr, flip, field)) {
                        frame_drawn_keys.erase(dedup_key);
                        pending.reason = "draw_skipped";
                        return 0;
                    }
                    ++pending.draws;
                    ++live_draws[ctx->rt_off];
                    pending.held += held;
                    if (held && !pending.reason) pending.reason = missing_marker ? "no_marker" : "empty_skin";
                    if (!held && snap.world_valid && matching_table) {
                        last_valid_snapshot = snap;
                        last_camera = cb;
                        last_depth_greater = greater;
                        last_frame = total_frames;
                        valid_epoch = display_epoch;
                        last_draw = ctx->draw_index;
                        last_rt = ctx->rt_off;
                        last_zeta = ctx->zeta_off;
                        last_material = mat;
                        std::memcpy(last_view, ctx->vp_cb_cpu + 32, sizeof(last_view));
                    }
                } else if (m == 4 || m == 5) {
                    CharRenderParams cp{};
                    std::memcpy(cp.mvp, cb.mvp, 16 * sizeof(float));
                    std::memcpy(cp.vp_posscale, cb.vp_posscale, 4 * sizeof(float));
                    std::memcpy(cp.vp_posoffset, cb.vp_posoffset, 4 * sizeof(float));
                    if (want_world) {
                        /* World_MC already converts MC centimeters -> scene world units!
                         * So cm-scale GLBs (height > 40) use scale 1.0; meter GLBs use 100.0. */
                        const float glb_to_cm = (char_renderer.model().height() < 4.0f) ? 100.0f : 1.0f;
                        cp.model_scale = glb_to_cm;
                        cp.model_offset[0] = (m == 4) ? 65.0f : 0.0f; /* 65 cm beside MC */
                    } else {
                        cp.model_scale = char_renderer.auto_game_scale();
                        cp.model_offset[0] = (m == 4) ? 6.5f : 0.0f;
                    }
                    cp.model_offset[1] = 0.0f;
                    cp.model_offset[2] = 0.0f;
                    cp.wireframe = false;
                    cp.depth_greater = greater;
                    cp.lighting_mode = 0;
                    cp.enable_outline = true;
                    cp.outline_width = 1.0f;
                    /* Transform fixed world-space key light into MC model space via World_MC^T
                     * so cel-shading reacts dynamically to character rotation in battle & editor. */
                    if (want_world && have_snap && snap.world_valid) {
                        const float sun[3] = {0.32f, 0.72f, 0.61f};
                        const float *w = snap.world_mat;
                        float lx = w[0]*sun[0] + w[1]*sun[1] + w[2]*sun[2];
                        float ly = w[4]*sun[0] + w[5]*sun[1] + w[6]*sun[2];
                        float lz = w[8]*sun[0] + w[9]*sun[1] + w[10]*sun[2];
                        const float ll = std::sqrt(lx*lx + ly*ly + lz*lz);
                        if (ll > 1e-5f) {
                            cp.light_dir[0] = lx / ll;
                            cp.light_dir[1] = ly / ll;
                            cp.light_dir[2] = lz / ll;
                        }
                    }

                    bool have_fresh_skin = false;
                    if (want_world && have_snap && snap.bones_valid && snap.bone_table_gen != 0u) {
                        if (retargeter.bound_generation() != snap.bone_table_gen) {
                            McBoneTable tbl{};
                            if (get_mc_bone_table(snap.bone_table_gen, tbl)) {
                                cached_mc_bones = tbl;
                                retargeter.bind_mc_bones(cached_mc_bones);
                                skin_scene_logged = false;
                            }
                        }
                        uint32_t skin_count = 0u;
                        if (retargeter.bound_generation() == snap.bone_table_gen &&
                            retargeter.compute_skin_palette(snap, skin_palette, skin_count) &&
                            skin_count > 0u) {
                            last_valid_skin_count = skin_count;
                            have_fresh_skin = true;
                            if (!skin_scene_logged) {
                                skin_scene_logged = true;
                                const RetargetStats &st = retargeter.stats();
                                diag_log("[NATIVE_CHAR][SKIN] mc=0x%08X rt=0x%X glb_bones=%u mc_bones=%u "
                                         "mapped_direct=%u inherited=%u rejected=%u\n",
                                         snap.cplayermodel_ea, ctx->rt_off,
                                         st.glb_bones, st.mc_bones,
                                         st.mapped_direct, st.inherited, st.rejected_runtime);
                            }
                            /* Dump full bone matrices once when in a visible 3D scene (vp > 800px). */
                            if (!deep_skin_dumped && ctx->viewport_w >= 800.0f) {
                                deep_skin_dumped = true;
                                retargeter.dump_deep_diagnostics(cached_mc_bones, snap, skin_palette);
                            }
                        }
                    }
                    if (have_fresh_skin || (want_world && last_valid_skin_count > 0u)) {
                        cp.skin_matrices = &skin_palette[0][0];
                        cp.skin_bone_count = last_valid_skin_count;
                    }

                    char_renderer.draw(cmd, cp);
                } else {
                    cmd->SetGraphicsRootSignature(root_sig);
                    cmd->SetPipelineState(greater ? pso_greater : pso_less);
                    cmd->SetGraphicsRoot32BitConstants(0, sizeof(ProbeConstants) / 4u, &cb, 0);
                    cmd->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
                    cmd->IASetVertexBuffers(0, 1, &vbv);
                    cmd->DrawInstanced(vertex_count, 1, 0, 0);
                }
                action |= RSX_SCENE_ACTION_DREW;
                ++frame_probe_draws;
            }
            // A duplicate may suppress only after an actual body draw survived the last clear.
            if (m == 6 && !missing_marker && frame_drawn_keys.contains(dedup_key)) {
                ++pending.suppressed;
                ++frame_suppressed;
                action |= RSX_SCENE_ACTION_SUPPRESS;
            }
        }
        return action;
    }
};

ProbeRenderer g_probe;

int cb_initialize(void *ud, void *device, void *queue) {
    return static_cast<ProbeRenderer *>(ud)->init(
        static_cast<ID3D12Device *>(device),
        static_cast<ID3D12CommandQueue *>(queue));
}

void cb_begin_frame(void *ud, uint32_t frame_index) {
    static_cast<ProbeRenderer *>(ud)->reset_frame(frame_index);
}

int cb_record_draw(void *ud, const rsx_d3d12_scene_draw_ctx *ctx) {
    return static_cast<ProbeRenderer *>(ud)->record_draw(ctx);
}

void cb_shutdown(void *ud) {
    static_cast<ProbeRenderer *>(ud)->shutdown();
}

} // namespace

void register_d3d12_scene_pass() {
    if (mode() == 0) return;
    rsx_d3d12_scene_pass pass{};
    pass.userdata = &g_probe;
    pass.initialize = cb_initialize;
    pass.begin_frame = cb_begin_frame;
    pass.record_draw = cb_record_draw;
    if (mode() == 6) {
        g_probe.preload_modular();
        pass.editor_icons = [](uint64_t hash, uint32_t side, const uint8_t *src, const void *layout, DecodeEditor decode) {
            return g_probe.modular_char.icons(hash, side, src, layout, decode);
        };
        pass.inspect_clear = [](void *ud, uint32_t rt) {
            auto &p = *static_cast<ProbeRenderer *>(ud);
            if (rt == p.last_rt) p.visual_tag = false;
        };
        pass.color_clear = [](void *ud, uint32_t rt) { static_cast<ProbeRenderer *>(ud)->clear_color(rt); };
        pass.capture = [](void *ud) { return static_cast<ProbeRenderer *>(ud)->capture(); };
        pass.presented = [](native_scene_stats stats, uint32_t flip, uint32_t deferred) {
            // DXGI has one owner. Never inspect producer state on the present worker.
            static uint64_t last_ms = 0, presented = 0, missed = 0, events = 0;
            ++presented;
            const bool blank = stats.suppressed && !stats.draws;
            missed += blank;
            const auto now = GetTickCount64();
            const bool event = blank || stats.reason || stats.held;
            if ((event && ++events <= 20) || (blank && missed <= 20) || now - last_ms >= 1000) {
                if (now - last_ms >= 1000) last_ms = now;
                diag_log("[NATIVE_FLICKER] presented=%llu suppressed_without_draw=%llu flip=%u "
                         "suppressed=%u draw_count=%u ring_used=%u flip_deferred=%u held=%u cleared=%u "
                         "skip_reason=%s\n", (unsigned long long)presented, (unsigned long long)missed,
                         flip, stats.suppressed, stats.draws, stats.ring_used, deferred, stats.held,
                         stats.cleared, stats.reason ? stats.reason : (blank ? "draw_skipped" : "none"));
            }
        };
        pass.inspect_material = [](void *ud, uint32_t tag, uint32_t rt, uint32_t count,
                                   uint32_t w, uint32_t h, uint32_t uv, uint32_t kd, const float *bank,
                                   uint32_t toon, const float *fp) {
            static_cast<ProbeRenderer *>(ud)->inspect_material(tag, rt, count, w, h, uv, kd, bank, toon, fp);
        };
        pass.missing_draw_index = [](void *ud, uint32_t *rt, uint32_t *zeta, const float **view) -> uint32_t {
            const auto &p = *static_cast<ProbeRenderer *>(ud);
            const auto target = p.replay_target();
            if (target == ~0u) return ~0u;
            *rt = p.last_rt;
            *zeta = p.last_zeta;
            *view = p.last_view;
            return target;
        };
    }
    pass.shutdown = cb_shutdown;
    if (rsx_d3d12_backend_set_scene_pass(&pass) != 0) {
        std::fprintf(stderr, "[NATIVE_CHAR] Failed to register rsx_d3d12_scene_pass\n");
    }
}

} // namespace bakugan::native_char

#else

namespace bakugan::native_char {
void register_d3d12_scene_pass() {}
} // namespace bakugan::native_char

#endif
