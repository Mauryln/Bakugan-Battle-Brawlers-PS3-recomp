#include "load_profile.h"
#include "d3d12_char_renderer.h"

#ifdef _WIN32

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <d3d12.h>
#include <d3dcompiler.h>
#include "char_upload_batch.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace bakugan::native_char {

namespace {

constexpr uint32_t kMaxSrvSlots = 64u;
constexpr uint32_t kMaxSkinBones = 128u;
constexpr uint32_t kSkinSlotBytes = kMaxSkinBones * 16u * sizeof(float); /* 8192 B (256-B aligned) */
constexpr uint32_t kSkinRingSlots = 64u; /* slot 0 = static identity, slots 1..63 = dynamic frames */

struct alignas(16) CharRootConstants {
    float mvp[16];          /* 16 floats */
    float vp_posscale[4];   /* 4 floats */
    float vp_posoffset[4];  /* 4 floats */
    float model_xform[4];   /* xyz = offset, w = scale */
    float base_color[4];    /* rgba */
    float flags[4];         /* x = alpha_cutoff, y = lighting_mode, z = is_mask, w = skin_enabled */
    float recolor_tint[4];  /* rgb = primary palette color, w = blend strength [0..1] */
    float recolor_sec[4];   /* rgb = free secondary color, w = blend strength [0..1] */
    float eye_tint[4];      /* rgb = iris tint (sclera/pupil protected), w = strength */
    float skin_tint[4];     /* rgb = skin tone multiplier, w = strength */
    float light_dir[4];     /* xyz = model-space normalized light direction, w = packed ambient and diffuse multipliers */
    float mask_params[4];   /* x = body_mask bitfield, y = mat_kind, z = depth bias, w = use recolor mask */
};

constexpr const char *kCharHlsl = R"HLSL(
cbuffer CharCB : register(b0) {
    float4 mvp_row0;
    float4 mvp_row1;
    float4 mvp_row2;
    float4 mvp_row3;
    float4 vp_posscale;
    float4 vp_posoffset;
    float4 model_xform;
    float4 base_color;
    float4 flags;
    float4 recolor_tint;
    float4 recolor_sec;
    float4 eye_tint;
    float4 skin_tint;
    float4 light_dir;
    float4 mask_params;
};

cbuffer SkinCB : register(b1) {
    float4 skin_rows[512]; /* 128 bones x 4 rows (transposed affine 4x4) */
};

Texture2D    g_tex : register(t0);
Texture2D    g_recolor_mask : register(t1);
Texture2D    g_trim : register(t2);
SamplerState g_smp : register(s0);

struct VSIn {
    float3 pos     : POSITION;
    float3 normal  : NORMAL;
    float2 uv      : TEXCOORD0;
    uint4  joints  : BLENDINDICES;
    float4 weights : BLENDWEIGHT;
};

struct VSOut {
    float4 pos      : SV_POSITION;
    float3 normal   : NORMAL;
    float2 uv       : TEXCOORD0;
    float3 bind_pos : TEXCOORD1;
    float strap_slope : TEXCOORD2;
};

void ApplyBone(uint j, float w, float4 p_in, float3 n_in, inout float3 p_acc, inout float3 n_acc) {
    if (w <= 0.0) return;
    uint base = min(j, 127u) * 4u;
    float4 r0 = skin_rows[base + 0u];
    float4 r1 = skin_rows[base + 1u];
    float4 r2 = skin_rows[base + 2u];
    p_acc += w * float3(dot(r0, p_in), dot(r1, p_in), dot(r2, p_in));
    n_acc += w * float3(dot(r0.xyz, n_in), dot(r1.xyz, n_in), dot(r2.xyz, n_in));
}

float3 QunTransform(uint joint, float3 p, float w) {
    uint i = joint * 4;
    float4 v = float4(p, w);
    return float3(dot(skin_rows[i], v), dot(skin_rows[i+1], v), dot(skin_rows[i+2], v));
}

float3 DrapeQun(float3 p, float3 skinned) {
    // MC 2577 has a shared waist and no independent bones for each pleat.
    // Use the leg directions relative to the pelvis so world turns cancel.
    float depth = 76.25 - p.y;
    if (depth < -4.0) return skinned;
    float3 axis = float3(0, -1, 0);
    float3 down = QunTransform(8, axis, 0);
    float3 dl = QunTransform(9, axis, 0) - down;
    float3 dr = QunTransform(16, axis, 0) - down;
    float3 radial = QunTransform(8, float3(p.x, 0, p.z - 1.1), 0);
    float radius = max(length(radial), 1.0);
    float3 dir = radial / radius;
    float motion = max(length(dl), length(dr));

    // Below the knee let the boot carry the hem, even with a planted thigh.
    float calf = max(0.0, depth - 32.0);
    float3 lower = 0;
    if (calf > 0.0) {
        float3 cl = QunTransform(10, axis, 0) - down;
        float3 cr = QunTransform(17, axis, 0) - down;
        float side = dot(dir, dl - dr + (cl - cr) * (calf / 32.0));
        lower = lerp(cr, cl, smoothstep(-0.15, 0.15, side)) * calf;
        motion = max(motion, max(length(cl), length(cr)) * saturate(calf / 8.0));
    }

    // Keep the front and back panels continuous across the stride.
    float side = dot(dir, dl - dr) / max(0.01, length(dl - dr));
    // At the hip a rear pleat still belongs to its own thigh during diagonal steps.
    float own = smoothstep(-6,6,p.x);
    float bias = smoothstep(2,9,abs(p.x)) * (1-smoothstep(20,38,depth));
    float3 delta = lerp(dr, dl, lerp(smoothstep(-0.56, 0.56, side),own,bias));
    float rise = saturate(-dot(delta, down));
    float reach = clamp((depth + 3.0) / (1.0 - 0.65 * rise), 0.0, 34.0);
    // Limit stretch across the leading knee when the thigh is horizontal.
    reach = lerp(reach, min(reach, max(0,depth + 8)), smoothstep(0.8,1.0,rise));
    float3 shift = (delta + down * rise) * reach;
    float slack = max(0.0, radius - lerp(10.0, 16.0, abs(p.x) / radius));
    shift -= dir * min(slack * 0.50, max(0.0, dot(shift, dir)) * 0.5);
    // Keep clearance at the outer thigh where a diagonal stride meets a pleat.
    shift += dir * smoothstep(0.08, 0.55, dot(delta, dir)) * smoothstep(0, 12, depth) * 1.35;
    float3 cloth = QunTransform(8, p, 1) + shift + lower
                 - down * rise * clamp(depth, 0.0, 34.0) * 0.54;
    return lerp(skinned, cloth, smoothstep(0.01, 0.25, motion) * smoothstep(-4, 4, depth));
}

float3 unit_or(float3 v, float3 fallback) {
    float len2 = dot(v, v);
    return (len2 > 1e-12 && len2 < 1e12) ? v * rsqrt(len2) : fallback;
}

// PAL FemC upper legs taper from hip to knee. Correct the panel after
// wind, in the same space as the skinned thigh, including high kicks.
float3 ClearThigh(float3 bind, float3 cloth, uint joint, float side) {
    float3 hip = QunTransform(joint, float3(side * 7.92,76.24,1.11), 1);
    float3 knee = QunTransform(joint, float3(side * 9.52,41.55,4.03), 1);
    float3 axis = unit_or(knee - hip, float3(0,-1,0));
    float3 down = QunTransform(8, float3(0,-1,0), 0);
    float3 swing = axis - down * dot(axis,down);
    float3 radial = QunTransform(8, float3(bind.x,0,bind.z-1.1), 0);
    float3 dir = unit_or(radial, float3(side,0,0));
    float facing = dot(dir,swing);
    float along = clamp(dot(cloth - hip,axis), 0, 34.85);
    float3 offset = cloth - (hip + axis * along);
    float3 outward = unit_or(dir * max(0.4,dot(axis,down)) - down * max(0,facing), -down);
    float clearance = lerp(8.9,5.7,along/34.85);
    float lift = clamp(clearance - dot(offset,outward), 0, 8);
    float weight = smoothstep(-0.95,-0.55,facing) * smoothstep(0.12,0.45,length(swing))
                 * smoothstep(-4,3,76.24-bind.y)
                 * (1-smoothstep(10,16,length(offset)));
    // When the knee reaches hip height the fabric must ride over it.
    float high = smoothstep(0.65,1.08,1-dot(axis,down)) * smoothstep(0.05,0.68,facing);
    float cover = smoothstep(-3,9,76.24-bind.y) * (1-smoothstep(18,39,76.24-bind.y));
    float rise = max(0,dot(cloth-hip,down) + clearance - along * dot(axis,down));
    return cloth + outward * lift * weight * smoothstep(30,46,bind.y)
                 - down * high * cover * min(13,rise);
}

void SkinVertex(VSIn vin, out float3 local_pos, out float3 local_nrm) {
    local_pos = vin.pos;
    if ((mask_params.w == -6.0 || mask_params.w == -7.0) && vin.pos.z < 0.0) {
        float back = smoothstep(103.0, 105.0, vin.pos.y) * (1.0 - smoothstep(110.0, 113.0, vin.pos.y))
                   * (1.0 - smoothstep(7.4, 10.1, abs(vin.pos.x)));
        float3 dorsal = normalize(float3(vin.pos.x * 0.05, 0.03, -1.0));
        vin.normal = normalize(lerp(vin.normal, dorsal, back));
    }
    local_nrm = unit_or(vin.normal, float3(0, 0, 1));
    if (flags.w > 0.5) {
        float wsum = vin.weights.x + vin.weights.y + vin.weights.z + vin.weights.w;
        if (wsum > 1e-5) {
            float4 w = vin.weights / wsum;
            float4 p_in = float4(vin.pos, 1.0);
            float3 p_acc = float3(0.0, 0.0, 0.0);
            float3 n_acc = float3(0.0, 0.0, 0.0);
            ApplyBone(vin.joints.x, w.x, p_in, vin.normal, p_acc, n_acc);
            ApplyBone(vin.joints.y, w.y, p_in, vin.normal, p_acc, n_acc);
            ApplyBone(vin.joints.z, w.z, p_in, vin.normal, p_acc, n_acc);
            ApplyBone(vin.joints.w, w.w, p_in, vin.normal, p_acc, n_acc);
            local_pos = mask_params.x == 64.0 ? DrapeQun(vin.pos, p_acc) : p_acc;
            local_nrm = unit_or(n_acc, local_nrm);
        }
    }
    // Project screen left onto the horizontal plane. The sign tags the part,
    // while both hair and cloth follow the same gust.
    float wind = vp_posoffset.w;
    if (wind != 0 && (wind < 0 || mask_params.x == 64.0)) {
        float3 left = unit_or(-float3(mvp_row0.x, 0, mvp_row0.z) * vp_posscale.x, float3(0,0,0));
        if (wind < 0) {
            float free = smoothstep(0, 28, 135 - vin.pos.y);
            float tips = smoothstep(8, 25, length(vin.pos.xz));
            float bend = -wind * free * (2.0 + 10.0 * tips);
            local_pos += left * bend;
            local_pos.y += 0.018 * bend * bend;
        } else {
            float free = smoothstep(0, 36, 80 - vin.pos.y);
            float3 radial = QunTransform(8, float3(vin.pos.x,0,vin.pos.z-1.1), 0);
            float lee = smoothstep(-0.8, 0.65, dot(unit_or(radial, left), left));
            float bend = wind * free * (7.0 * lee);
            local_pos += left * bend;
            local_pos.y += 0.45 * bend * lee;
        }
    }
    if (flags.w > 0.5 && mask_params.x == 64.0 && vin.pos.y < 80.24) {
        local_pos = ClearThigh(vin.pos, local_pos, 9, 1);
        local_pos = ClearThigh(vin.pos, local_pos, 16, -1);
    }
}

VSOut VSMain(VSIn vin) {
    VSOut o;
    float3 local_pos, local_nrm;
    SkinVertex(vin, local_pos, local_nrm);

    float3 p3 = local_pos * model_xform.w + model_xform.xyz;
    float4 p = float4(p3, 1.0);
    float4 clip;
    clip.x = dot(mvp_row0, p);
    clip.y = dot(mvp_row1, p);
    clip.z = dot(mvp_row2, p);
    clip.w = dot(mvp_row3, p);
    clip.xyz = clip.xyz * vp_posscale.xyz + clip.w * vp_posoffset.xyz;
    /* Optional depth bias toward camera (used by diademas/caps so they always sit cleanly over hair). */
    clip.z += mask_params.z * clip.w;
    o.pos = clip;
    o.normal = normalize(local_nrm);
    o.uv = vin.uv;
    o.bind_pos = vin.pos;
    o.strap_slope = 0;
    if (mask_params.w == -1.0 || mask_params.w == -7.0) {
        // Project across both sides of the step at the shoulder blade in Spine2 space.
        float3 right = flags.w > 0.5 ? QunTransform(25, float3(1,0,0), 0) : float3(1,0,0);
        float3 front = flags.w > 0.5 ? QunTransform(25, float3(0,0,1), 0) : float3(0,0,1);
        float dx = dot(mvp_row0.xyz, right);
        if (abs(dx) > 1e-6) o.strap_slope = dot(mvp_row0.xyz, front) / dx;
    }
    return o;
}

VSOut VSOutline(VSIn vin) {
    VSOut o;
    float3 local_pos, local_nrm;
    SkinVertex(vin, local_pos, local_nrm);

    float3 p3 = local_pos * model_xform.w + model_xform.xyz;
    float4 p = float4(p3, 1.0);
    float4 clip;
    clip.x = dot(mvp_row0, p);
    clip.y = dot(mvp_row1, p);
    clip.z = dot(mvp_row2, p);
    clip.w = dot(mvp_row3, p);

    /* Distance-scaled screen-space extrusion along projected normal (constant ~1.8 px ink). */
    float2 cn = float2(dot(mvp_row0.xyz, local_nrm), dot(mvp_row1.xyz, local_nrm));
    float clen = length(cn);
    if (clen > 1e-5) {
        cn /= clen;
        clip.xy += cn * float2(0.5625, 1.0) * (base_color.w * clip.w);
    }
    clip.xyz = clip.xyz * vp_posscale.xyz + clip.w * vp_posoffset.xyz;
    /* Subtle depth bias away from camera so hull never Z-fights with silhouette (+ optional cap bias). */
    clip.z += (flags.y * 0.00018 + mask_params.z) * clip.w;
    if (flags.y > 0.0) clip.z = min(clip.z, clip.w * 0.99999);
    else clip.z = max(clip.z, 0.0);
    o.pos = clip;
    o.normal = normalize(local_nrm);
    o.uv = vin.uv;
    o.bind_pos = vin.pos;
    o.strap_slope = 0;
    return o;
}

bool ShouldDiscardBodyMask(float3 bp, uint mask_bits) {
)HLSL"
#ifdef NATIVE_CHAR_PREVIEW_ONLY
R"HLSL(
    if (mask_bits == 128u) return bp.y < 117.0;
    if (mask_bits == 256u) return length((bp.xy - float2(0.0, 122.7)) / float2(4.6, 3.3)) > 1.0;
    if (mask_bits == 384u) return bp.x < 0.0;
)HLSL"
#endif
R"HLSL(
    if (mask_bits == 0u) return false;
    float ax = abs(bp.x);
    /* Bit 0: TORSO (strictly inside covered chest/mid-back band 96.5..104.5 so cropped/open-back
     * tops like top_05 NEVER expose hollow waist gaps or cut-out shoulder blades). */
    if ((mask_bits & 1u) != 0u && ax <= 10.5 && bp.y >= 96.5 && bp.y <= 104.5) return true;
    /* Bit 1: SHOULDERS (upper arms / sleeves) */
    if ((mask_bits & 2u) != 0u && bp.y >= 98.0 && bp.y <= 115.0 && ax > 11.5 && ax <= 22.0) return true;
    /* Bit 2: WAIST (covered hips/pelvis under skirt/pants; keeps bare midriff >=84 visible) */
    if ((mask_bits & 4u) != 0u && bp.y >= 73.0 && bp.y <= 83.5 && ax <= 15.0) return true;
    /* Bit 3: THIGHS (upper legs under long pants) */
    if ((mask_bits & 8u) != 0u && bp.y >= 48.0 && bp.y <= 73.5) return true;
    /* Bit 4: CALVES (lower legs under tall boots / long pants; keep ankles <22.0 intact) */
    if ((mask_bits & 16u) != 0u && bp.y >= 22.0 && bp.y <= 48.5) return true;
    /* Bit 5: FEET (ankles / shoes) */
    if ((mask_bits & 32u) != 0u && bp.y <= 15.5) return true;
    return false;
}

float4 PSMain(VSOut pin, bool isFront : SV_IsFrontFace) : SV_TARGET {
    uint mask_bits = (uint)(mask_params.x + 0.5);
    if (ShouldDiscardBodyMask(pin.bind_pos, mask_bits)) {
        discard;
    }

    // Bits 2..5 store the active atlas cell (4x4 for mouth, 4x2 when bit 512 is set).
    uint material = (uint)(mask_params.y + 0.5);
    uint cell = (material >> 2) & 15u;
    bool hair = (material & 64u) != 0u;
    bool bandAccessory = (material & 128u) != 0u;
    bool cell4x2 = (material & 512u) != 0u;
    bool femc = (material & 2048u) != 0u;
    bool smile = (material & 4096u) != 0u;
    bool isMayu = (material & 1024u) != 0u;
    float piping = 0.0;
    float fabricWeight = 0.0;
    float2 uv = pin.uv;
    if (cell4x2 || (material & 3u) == 3u) {
        float2 cell_step = cell4x2 ? float2(0.25, 0.50) : float2(0.25, 0.25);
        uint tw, th;
        g_tex.GetDimensions(tw, th);
        float2 pad = float2(0.5 / max(tw, 1u), 0.5 / max(th, 1u));
        float2 local_uv = pin.uv;
        if (femc && (material & 3u) == 3u && cell == 6u) {
            // Lift the corners only on the open smile. Keep the lip centre and speech cells fixed.
            float side = saturate(abs(local_uv.x - 0.125) * 9.0);
            local_uv.y += 0.064 * side * side;
            local_uv.x = 0.125 + (local_uv.x - 0.125) * 0.90;
        }
        if (femc && isMayu && cell == 2u)
            local_uv.y += 0.032 * smoothstep(0.05, 0.19, local_uv.x) - 0.012;
        local_uv = clamp(local_uv, pad, cell_step - pad);
        uv = local_uv + float2(cell & 3u, cell >> 2) * cell_step;
    }
    float4 tex = g_tex.Sample(g_smp, uv);
    float4 col = tex * base_color;

    if (flags.z > 0.5 && col.a < flags.x) {
        discard;
    }

    int mat_kind = material & 3u;
    // Leg and instep swatches share the body atlas midtone, including the overlap.
    if (mat_kind == 1 && pin.bind_pos.y < 78.0)
        col.rgb = lerp(col.rgb, float3(243,207,192) / 255.0, 0.86);
    // Match the opaque skin around facial decals before applying the selected tint.
    bool faceSkin = (mat_kind == 1 || mat_kind == 3) && pin.bind_pos.y > 118.0 &&
                    pin.bind_pos.z > 6.0 && abs(pin.bind_pos.x) < 9.5;
    if (faceSkin) {
        float peach = smoothstep(0.79, 0.92, col.r) * smoothstep(0.66, 0.78, col.g)
                    * smoothstep(0.07, 0.13, col.r - col.b);
        col.rgb = lerp(col.rgb, float3(243,207,192) / 255.0, peach);
    }
    /* Hito 7A: Dynamic color channels with material protection:
     *   mat_kind 0 = garment/hair/cap (primary + free secondary color)
     *   mat_kind 1 = skin / face mask (skin_tint multiplier only; never garment-recolored)
     *   mat_kind 2 = eye (iris-only tint; white sclera & dark pupil/outline protected)
     *   mat_kind 3 = mouth (skin background follows skin_tint; lipstick/teeth protected) */
    if (mask_params.w == -3.0 || mask_params.w == -4.0) {
        // Chan Lee's gold fasteners share triangles with the red backing.
        // Resolve the fabric per texel even on the edges of a trim triangle.
        uint w, h;
        g_tex.GetDimensions(w, h);
        float3 dye = g_tex.Load(int3(int2(frac(pin.uv) * float2(w, h)), 0)).rgb;
        bool fabric = dye.r > dye.g + 0.12 && dye.g < 0.53 && dye.b < 0.55;
        if (fabric || (dye.r > 0.95 && dye.g < 0.87 && dye.b > 0.96)) {
            float3 bp = pin.bind_pos;
            bool secondary = mask_params.w == -4.0;
            if (bp.y > 92.0) {
                // Torso, stand collar and detached sleeves have shared UVs.
                secondary = abs(bp.x) > 14.0 || bp.y > 116.5 || bp.y < 99.0;
            } else if (bp.y > 24.0) {
                // Both faces of the hanging panel occupy the lower left atlas.
                float2 atlas = frac(pin.uv) * float2(w, h);
                secondary = bp.y > 81.5 || (bp.y > 39.0 && abs(bp.x) < 8.6 && bp.z > 6.0) || (atlas.x < 256.0 && atlas.y > 233.0);
            }
            float4 tint = secondary ? recolor_sec : recolor_tint;
            fabricWeight = tint.w;
            col.rgb = lerp(col.rgb, tint.rgb * (0.38 + 0.74 * dye.r), tint.w);
        } else if (dye.g > 0.72 && dye.b < 0.62) {
            col.rgb = dye;
        }
    } else if (mask_params.w == -1.0) {
        fabricWeight = 1.0;
        // The strap islands have their own continuous geometry and UV range.
        if (pin.uv.y < 0.60) {
            col.rgb = recolor_sec.rgb;
        } else {
            float3 bp = pin.bind_pos;
            // Wrap a whole number of repeats around the elliptical torso, using
            // the undeformed position so the print cannot slide between poses.
            float depth = bp.z - 2.1;
            float arc = asin(clamp(bp.x / 8.1, -0.99, 0.99));
            float angle = lerp(atan2(bp.x, depth * 1.36),
                               depth > 0.0 ? arc : (bp.x < 0.0 ? -3.14159265 : 3.14159265) - arc,
                               smoothstep(1.4, 4.3, abs(depth)));
            float2 tile = float2(angle * (16.0 / 6.2831853), (bp.y - 99.55) / 3.05);
            float radial = length(frac(tile + 0.5) - 0.5);
            float aa = clamp(fwidth(radial) * 0.5, 0.009, 0.075);
            float dot_mask = 1.0 - smoothstep(0.425 - aa, 0.425 + aa, radial);
            float hem = lerp(104.3, 105.85, smoothstep(-3.5, 6.5, bp.z));
            if (bp.y > hem + 1.55 || bp.y < 94.5) discard;
            float seam = min(hem - bp.y, bp.y - 94.7);
            float3 band_color = recolor_sec.rgb * 0.96;
            col.rgb = lerp(band_color, recolor_tint.rgb, dot_mask * smoothstep(-0.05, 0.05, seam));
            col.rgb *= 1.0 - 0.42 * (1.0 - smoothstep(0.015, 0.09, abs(seam)));
        }
    } else if (mask_params.w > 0.5) {
        // Use exact texel ownership even at a filtered fabric/trim boundary.
        // Yellow follows the material on shared UVs. Alpha zero stores a
        // fixed donor swatch for hair accessories with collapsed UVs.
        uint mw, mh;
        g_recolor_mask.GetDimensions(mw, mh);
        int2 pixel = int2(frac(pin.uv) * float2(mw, mh));
        float4 mask = g_recolor_mask.Load(int3(pixel, 0));
        float3 coverage = mask.rgb;
        // Neutral cloth samples suppress baked-in shading under the dye.
        // A=192 selects the boot leather. A=157..191 encodes neutral fabric
        // with a baked pleat value. A=0 and A=255 retain the other mask modes.
        uint fabric = (uint)round(mask.a * 255.0);
        if (fabric == 192u)
            col.rgb = float3(232,169,117) / 255.0;
        else if (fabric >= 157u && fabric <= 191u)
            col.rgb = float3(246,246,249) / 255.0 * (1.0 - (191.0 - fabric) * 0.015);
        if (mask.a < 0.5) {
            col.rgb = mask.rgb;
            coverage = 0;
        } else if (coverage.r > 0.99 && coverage.g > 0.99) {
            // Shared boot UVs can encode the cuff height in the blue byte.
            // Bind-space keeps that seam fixed while the leg bends.
            bool secondary = coverage.b > 0.0 ? pin.bind_pos.y >= round(255.0 * coverage.b)
                                              : mask_params.w > 1.5;
            coverage = secondary ? float3(0, 1, 0) : float3(1, 0, 0);
        }
        float lum = saturate(dot(col.rgb, float3(0.299, 0.587, 0.114)));
        float shade = clamp(0.34 + 0.81 * lum, 0.54, 1.12);
        if (mask_params.w > 10.0) {
            // Preserve the mask's fixed trim and skin. Split only dyeable fabric
            // at the garment's projected area median, in undeformed coordinates.
            float cloth = saturate(coverage.r + coverage.g);
            float style = floor(mask_params.w / 256.0);
            float height = mask_params.w - 256.0 * style;
            float edge = style == 1.0 ? 0.0 : (style == 2.0 ? 0.34 * pin.bind_pos.x
                                                             : 0.4 * abs(pin.bind_pos.x));
            float panel = pin.bind_pos.y - edge - height;
            float mix = smoothstep(-0.07, 0.07, panel);
            if (femc && height != 76.0) {
                // Twin edges straddle the actual dye boundary. Fade below pixel resolution.
                float aa = max(0.055, fwidth(panel));
                float raised = 1 - smoothstep(0.04, 0.12 + aa, abs(panel - 0.20));
                float inset = 1 - smoothstep(0.04, 0.14 + aa, abs(panel + 0.08));
                float stitch = 1 - smoothstep(0.02, 0.10 + aa, abs(panel + 0.42));
                float along = atan2(pin.bind_pos.x, pin.bind_pos.z - 1.5) * (72.0 / 6.2831853);
                float thread = smoothstep(0.16, 0.36, abs(frac(along) - 0.5));
                float visible = 1 - smoothstep(0.12, 0.36, fwidth(along));
                piping = cloth * (raised - inset + 0.85 * stitch * thread * visible)
                       * (1 - smoothstep(0.14, 0.65, aa));
            }
            // Keep both shoulder bands continuous across the diagonal halter panel.
            if (style == 2.0 && height == 104.0 && abs(pin.bind_pos.x) > 11.0) mix = 1.0;
            coverage.rg = cloth * float2(mix, 1.0 - mix);
            if (fabric >= 157u && fabric <= 191u)
                shade = 0.48 + 0.56 * lum;
        }
        if (!hair && !bandAccessory) fabricWeight = saturate(coverage.r + coverage.g);
        float3 src = col.rgb;
        col.rgb += coverage.r * recolor_tint.w * (saturate(recolor_tint.rgb * shade) - src)
                 + coverage.g * recolor_sec.w * (saturate(recolor_sec.rgb * shade) - src)
                 + coverage.b * skin_tint.w * (saturate(src * skin_tint.rgb) - src);
    } else if (mat_kind == 0 && recolor_tint.w > 0.01) {
        float lum = dot(col.rgb, float3(0.299, 0.587, 0.114));
        float soft_lum = clamp(lerp(0.46, 0.96, saturate(lum)), 0.46, 0.96);
        float3 target_rgb = recolor_tint.rgb;
        if (recolor_sec.w > 0.01) {
            /* Legacy unsplit materials without an embedded map. */
            float minor_trim = 1.0 - smoothstep(0.28, 0.42, lum);
            float accent_w = saturate(minor_trim) * recolor_sec.w;
            target_rgb = lerp(target_rgb, recolor_sec.rgb, accent_w);
        }
        float3 tinted = target_rgb * ((hair || bandAccessory) ? 0.34 + 0.81 * lum : soft_lum * 0.94 + 0.14);
        col.rgb = lerp(col.rgb, saturate(tinted), recolor_tint.w);
    } else if (mat_kind == 1 && skin_tint.w > 0.01) {
        col.rgb = lerp(col.rgb, saturate(col.rgb * skin_tint.rgb), skin_tint.w);
    } else if (mat_kind == 2 && eye_tint.w > 0.01) {
        float lum = dot(col.rgb, float3(0.299, 0.587, 0.114));
        float cmax = max(col.r, max(col.g, col.b));
        float cmin = min(col.r, min(col.g, col.b));
        float sat = (cmax > 1e-4) ? ((cmax - cmin) / cmax) : 0.0;
        /* Only tint saturated iris pixels; keep white sclera (high lum, low sat) and black pupil untouched. */
        float iris_mask = smoothstep(0.10, 0.22, sat) * smoothstep(0.10, 0.20, lum) * (1.0 - smoothstep(0.76, 0.88, lum));
        float3 tinted = eye_tint.rgb * (clamp(lum, 0.20, 0.85) * 1.25 + 0.08);
        col.rgb = lerp(col.rgb, saturate(tinted), iris_mask * eye_tint.w);
    } else if (mat_kind == 3 && skin_tint.w > 0.01) {
        /* Apply skin_tint only to peach skin background pixels in the mouth atlas, never red lipstick or teeth. */
        float is_peach = smoothstep(0.68, 0.78, col.r) * smoothstep(0.52, 0.62, col.g) * (1.0 - smoothstep(0.24, 0.34, col.r - col.g));
        col.rgb = lerp(col.rgb, saturate(col.rgb * skin_tint.rgb), is_peach * skin_tint.w);
    } else if (isMayu && recolor_tint.w > 0.01) {
        /* Tint fine eyebrows softly with active hair_color without contaminating skin. */
        float lum = dot(col.rgb, float3(0.299, 0.587, 0.114));
        float3 tinted = recolor_tint.rgb * (0.45 + 0.68 * lum);
        col.rgb = lerp(col.rgb, saturate(tinted), recolor_tint.w * 0.78);
    }

    if (femc && mat_kind == 2) {
        // Preserve the catchlights, pupil and whites. Lift the lower iris beneath the lid.
        float chroma = max(col.r, max(col.g, col.b)) - min(col.r, min(col.g, col.b));
        float iris = smoothstep(0.055, 0.18, chroma) * smoothstep(0.08, 0.23, col.g + col.r);
        float lower = 1 - smoothstep(127.2, 129.7, pin.bind_pos.y);
        col.rgb *= lerp(1.0, 0.78 + 0.51 * lower, iris);
        col.rgb = lerp(col.rgb, float3(1,0.90,0.72), 0.12 * iris * lower * lower);
    }
    if (smile && faceSkin) {
        float2 cheek = (float2(abs(pin.bind_pos.x), pin.bind_pos.y) - float2(6.35,125.25)) / float2(2.38,1.03);
        float blush = 1 - smoothstep(0.0, 1.0, dot(cheek,cheek));
        col.rgb *= lerp(float3(1,1,1), float3(1,0.86,0.87), blush);
    }

    // Broad painted shadows stay attached to the undeformed cut, even on mirrored UVs.
    float3 rest = pin.bind_pos;
    float y = rest.y;
    float ax = abs(rest.x);
    float3 surfaceN = unit_or(pin.normal, float3(0, 0, 1));
    bool painted = (material & 256u) != 0u;
    // All hair meshes are double-sided; flip back-face normals so strand linings never fight front-face shadows.
    if (hair && !isFront) surfaceN = -surfaceN;
    if (hair) {
        float phase = atan2(rest.x, rest.z - 2.0);
        float lock = 0.5 + 0.5 * cos(phase * 17.0 + 0.12 * y);
        float stripe = abs(y - 138.4 + 0.67 * cos(phase * 3.0) + 0.32 * lock + 0.26 * sin(phase*8.0));
        float gloss = (1.0 - smoothstep(0.18, 0.64, stripe)) * smoothstep(0.04, 0.49, lock);
        float crown = smoothstep(118.0, 140.0, y);
        float light = 0.82 + 0.16 * crown + (painted ? 0.025 : 0.05 * lock);
        col.rgb *= light * lerp(float3(0.98,0.92,1.02), float3(1.04,1.01,0.99), crown);
        col.rgb = lerp(col.rgb, float3(1.0,0.89,0.76), painted ? 0.0 : 0.26 * gloss);
    } else if (bandAccessory) {
        float silk = smoothstep(0.66,0.96, surfaceN.y);
        col.rgb = lerp(col.rgb, float3(1,0.91,0.77), 0.16 * silk);
    } else if (fabricWeight > 0.0) {
        float occlusion = 0.0;
        float gleam = 0.0;
        float seam = 0.0;
        if (y > 89.0) {
            float chest = 101.8 + 0.045 * (ax-3.7) * (ax-3.7);
            occlusion = 0.52 * (1.0 - smoothstep(0.4, 1.8, abs(y - chest))) * (1.0 - smoothstep(5,8,ax)) * smoothstep(1,4,rest.z);
            occlusion += (1.0 - smoothstep(0,3,abs(ax-11.0))) * (1.0 - smoothstep(1,6,abs(y-108.0)));
            occlusion += (1.0 - smoothstep(3,6,ax)) * smoothstep(110,115,y);
            gleam = 0.42 * (1.0 - smoothstep(0.1,0.77,abs(y-105.5))) * (1.0 - smoothstep(1,3,abs(ax-4)));
            // Follow the side darts up to the sleeve. Leave the polka-dot panel clear.
            if (mask_params.w != -1.0 && y < 103.0) {
                float dart = ax - 6.7 - 0.1 * (y - 98);
                seam = 0.65 * (1.0 - smoothstep(0.04,0.16,abs(dart)));
                gleam += 0.5 * (1.0 - smoothstep(0.04,0.17,abs(dart+0.27)));
            }
            seam = max(seam, 1.0 - smoothstep(0.06,0.18,abs(y-96.0)));
        } else if (y > 38.0 || mask_params.w > 10.0) {
            float angle = atan2(rest.x, rest.z);
            float pleat = cos(14.0 * angle + 0.03*y + 0.43*sin(5.0*angle));
            float flare = (1.0 - smoothstep(74,82,y)) * smoothstep(8,12,length(rest.xz));
            occlusion = 0.82 * flare * smoothstep(0.38,0.80,pleat) + 0.8 * (1.0 - smoothstep(0.2,2.6,abs(y-82.4)));
            gleam = 0.74 * flare * smoothstep(0.7,0.93,-pleat);
            seam = 1.0 - smoothstep(0.07,0.2,abs(y-83.6));
            // The high-waisted shorts have inset pockets instead of skirt folds.
            if (mask_params.w == 256.0 + 76.0) {
                float pocket = abs(y - 74.0 + 0.85 * (ax-8.0));
                float opening = smoothstep(6.0,7.0,ax) * smoothstep(1.0,3.0,rest.z);
                seam = max(seam, opening * (1.0 - smoothstep(0.14,0.3,pocket)));
                seam = max(seam, 1.0 - smoothstep(0.05,0.18,abs(y-62.6)));
                occlusion = 0.65 * (1.0 - smoothstep(0.2,2.6,abs(y-82.4)));
                gleam = opening * (1.0 - smoothstep(0.08,0.25,abs(pocket-0.43)));
            }
        } else {
            float fold = y - 10.5 + 0.19 * rest.z + 0.20 * abs(ax-5.6);
            occlusion = 0.72 * (1.0 - smoothstep(0.25,1.5,abs(fold)));
            gleam = 1.0 - smoothstep(0.1,0.55,abs(fold-1.2));
            seam = 1.0 - smoothstep(0.07,0.22,abs(y-2.45));
        }
        float3 paint = col.rgb * (1.0 - float3(0.16,0.19,0.12) * saturate(occlusion) - 0.26 * seam);
        col.rgb = lerp(col.rgb, lerp(paint, float3(1,0.91,0.81), gleam*0.095), fabricWeight);
    }

    if (painted) {
        // Shared and collapsed UVs cannot distinguish individual folds. Anchor
        // the paint to the undeformed cut, with alpha marking protected trim or hair gloss.
        float center = hair ? 128.0 : (bandAccessory ? 140.0 : (y > 89.0 ? 105.0 : 63.0));
        float2 coord = 0.5 + float2(rest.x / 52.0, (center - y) / 56.0);
        if (center == 63.0 && y < 82.0)
            coord.x = 0.5 + atan2(rest.x, rest.z - 1.5) / 6.2831853;
        float4 detail = g_trim.SampleLevel(g_smp, coord, 0);
        float3 dyed = col.rgb * (detail.rgb * 1.25);
        if (hair) {
            // Ink grazing strands on their own surface, without a second hull.
            float facing = abs(dot(surfaceN, unit_or(mvp_row2.xyz, float3(0,0,1))));
            // The open fringe crosses the crown, where a rim would trace its internal edge.
            dyed *= 1.0 - 0.20 * (1.0 - smoothstep(0.0, 0.13, facing)) * smoothstep(9.5, 13.0, ax);
            if (femc) {
                // Sharpen the artist's strand mask rather than drawing a ring across the crown.
                float glint = smoothstep(0.058, 0.155, detail.a);
                float sweep = y - 138.25 + 0.012 * rest.x * rest.x + 0.22 * cos(2.3 * rest.x);
                float tip = (1 - smoothstep(0.08, 0.42, abs(sweep))) * smoothstep(0.04, 0.14, detail.a);
                dyed = lerp(dyed, float3(1.0,0.85,0.69), 0.32 * detail.a + 0.15 * glint);
                dyed += tip * float3(0.14,0.12,0.105);
            } else {
                dyed = lerp(dyed, float3(1.0,0.88,0.69), detail.a * 0.54);
            }
            detail.a = 0;
        }
        if (rest.z > 1.0 || detail.a < 0.01)
            col.rgb = lerp(dyed, detail.rgb, detail.a);
    }

    if (femc && hair) {
        float crown = smoothstep(116,139,y);
        float shade = 1 - smoothstep(0.04,0.23,dot(surfaceN,light_dir.xyz));
        col.rgb *= lerp(float3(0.87,0.84,0.93),float3(1.035,1.02,1.0),crown);
        col.rgb *= 1 - shade * float3(0.11,0.11,0.085);
        float edge = smoothstep(10,16,ax) * (1 - smoothstep(0.08,0.27,abs(dot(surfaceN,unit_or(mvp_row2.xyz,float3(0,0,1))))));
        col.rgb += edge * saturate(dot(surfaceN,light_dir.xyz)) * float3(0.18,0.135,0.12);
    } else if (femc && fabricWeight > 0) {
        col.rgb *= 1 + 0.32 * min(0,piping);
        col.rgb = lerp(col.rgb, float3(1.0,0.94,0.85), 0.33 * max(0,piping));
    }

    // Join the two strap surfaces with the same fabric on the skin underneath.
    bool back_strap = mask_params.w == -1.0 && pin.uv.y < 0.60 && rest.z < 0;
    if ((back_strap || mask_params.w == -7.0) && rest.z < -0.5 && ax < 8.0 &&
        y > 104.45 && y < 113.0 && abs(pin.strap_slope) < 1.2) {
        float z = -3.6 - 1.04 * smoothstep(106.0, 111.0, y);
        float lateral = abs(rest.x + (rest.z - z) * pin.strap_slope);
        float center = 4.13 + 0.91 * smoothstep(108.0, 113.0, y);
        float taper = smoothstep(104.45, 106.5, y) * (1.0 - smoothstep(111.0, 113.0, y));
        float edge = abs(lateral - center);
        if (back_strap && edge > 1.04 + (1.0 - taper) * 1.45) discard;
        if (!back_strap && edge < 1.04 * taper) {
            col.rgb = recolor_sec.rgb;
            back_strap = true;
        }
    }

    // Continue the donor collars across their open edges on the neck.
    if (mask_params.w == -5.0 || mask_params.w == -6.0) {
        float3 p = pin.bind_pos;
        float ax = abs(p.x);
        if (mask_params.w == -5.0 && p.y >= 114.3 && p.y <= 117.8 && ax < 4.5) {
            col.rgb = recolor_sec.rgb;
            if (p.y > 117.48 || p.y < 114.55) col.rgb *= 0.71;
            if (p.z > 1.2 && ax + abs(p.y - 116.0) * 0.75 < 0.85)
                col.rgb = float3(0.95, 0.83, 0.52);
        }
        if (mask_params.w == -6.0 && p.z < 0.3 && p.y >= 109.3 && p.y <= 116.15) {
            float edge = 3.12 + 0.1 * smoothstep(111.0, 114.0, p.y);
            if (ax < edge) col.rgb = recolor_sec.rgb * (ax > edge - 0.22 ? 0.72 : 1.0);
            if (ax + abs(p.y - 113.7) * 0.74 < 1.1) col.rgb = float3(0.98, 0.85, 0.54);
        }
    }
)HLSL"
#ifdef NATIVE_CHAR_PREVIEW_ONLY
R"HLSL(
    if (mask_bits == 128u) col.rgb = float3(0.66, 0.67, 0.70);
)HLSL"
#endif
R"HLSL(
    // Other mixed-winding materials retain the authored normals.
    float3 n = surfaceN;
    int lmode = (int)(flags.y + 0.5);
    if (lmode == 2) {
        return float4(n * 0.5 + 0.5, 1.0);
    }
    if (lmode == 1) {
        return col;
    }

    /* Hito 6B 2-band Bakugan anime toon shading. */
    float3 ldir = unit_or(light_dir.xyz, normalize(float3(0.30, 0.72, 0.62)));
    float ndl = dot(n, ldir);
    // Ease the hard terminator at the boot bend and overlapping skin pieces.
    bool ankle = y < 22.0 && fabricWeight > 0.0;
    bool legs = y < 78.0 && mat_kind == 1;
    float band = (ankle || legs) ? smoothstep(-0.32, 0.28, ndl) : smoothstep(0.01, 0.115, ndl);
    if (hair) band = 0.32 + 0.68 * smoothstep(-0.56, 0.54, ndl);
    if (femc && fabricWeight > 0 && y > 40) {
        float fold = smoothstep(0.48,0.76,ndl) * (1 - smoothstep(0.77,0.96,ndl));
        col.rgb *= 1 + fabricWeight * (0.09 * fold - 0.085 * (1 - band));
    }
    if (mat_kind == 1 && ax > 26.0 && rest.z > 15.0)
        band = lerp(band, 0.76, smoothstep(15.0, 19.0, rest.z));
    if (mask_params.w == -7.0 && rest.z < 0.5 && ax < 8.0 && y > 104.0 && y < 111.0)
        band = min(band, smoothstep(109.0, 111.0, y));
    if (back_strap)
        band = smoothstep(109.0, 116.0, y);
    float3 shadow_tint = float3(0.74, 0.755, 0.78);
    float3 lit_tint    = float3(1.03, 1.03, 1.02);
    uint lighting = asuint(light_dir.w);
    uint3 shifts = uint3(0, 5, 10);
    shadow_tint *= float3((lighting >> shifts) & 31u) / 20.0;
    lit_tint *= float3((lighting >> (shifts + 15u)) & 31u) / 20.0;
    // Ambient light can exceed the key on menu stages. Keep the two levels distinct.
    shadow_tint = min(shadow_tint, lit_tint * float3(0.74, 0.755, 0.78));
    float3 shade = lerp(shadow_tint, lit_tint, band);
    if (ankle) shade = lerp(shade, lit_tint, 0.34);
    float3 out_rgb = saturate(col.rgb * shade);
    // Crisp 1px anime contour separating individual fingers against palm (no muddy fingertip ddx or wrist smudge).
    if (mat_kind == 1 && ax > 28.5 && y > 103.5 && y < 112.0) {
        float hand_w = smoothstep(28.5, 29.8, ax);
        float facing = abs(dot(n, unit_or(mvp_row2.xyz, float3(0, 0, 1))));
        float rim_ink = 1.0 - smoothstep(0.02, 0.17, facing);
        float finger_ink = saturate(rim_ink * 0.85) * hand_w;
        out_rgb = lerp(out_rgb, float3(0.10, 0.06, 0.07), finger_ink);
    }
    return float4(out_rgb, col.a);
}

float4 PSOutline(VSOut pin) : SV_TARGET {
    // The forearm and hand have separate caps. Ink only their outer sides.
    if (mask_params.y == 1 && abs(pin.bind_pos.x) > 26.0 &&
        abs(pin.bind_pos.z - 20.1) < 1.65) discard;
    if (mask_params.w == -7.0 && abs(pin.bind_pos.x) < 12.0 &&
        pin.bind_pos.z < 2.5 && pin.bind_pos.y > 103.0 && pin.bind_pos.y < 112.0) discard;
    // The open back exposes the body's internal shoulder seam.
    if (mask_params.w == -6.0 && pin.bind_pos.z < 0.0 &&
        abs(pin.bind_pos.x) < 8.0 && pin.bind_pos.y > 103.0 && pin.bind_pos.y < 111.0) discard;
    uint mask_bits = (uint)(mask_params.x + 0.5);
    if (ShouldDiscardBodyMask(pin.bind_pos, mask_bits)) {
        discard;
    }
    if (flags.z > 0.5) {
        float a = g_tex.Sample(g_smp, pin.uv).a;
        if (a < flags.x) discard;
    }
    return float4(base_color.rgb, 1.0);
}
)HLSL";

} // namespace

bool apply_scene_light(CharRenderParams &params, const float world[16], const float sun[3],
                       const float ambient[3], const float diffuse[3]) {
    float local[3];
    float length2 = 0;
    for (int i = 0; i < 3; ++i) {
        const float *axis = world + 4 * i;
        const float scale = std::sqrt(axis[0]*axis[0] + axis[1]*axis[1] + axis[2]*axis[2]);
        if (!std::isfinite(scale) || scale < 1e-6f ||
            !std::isfinite(ambient[i]) || !std::isfinite(diffuse[i])) return false;
        local[i] = (axis[0]*sun[0] + axis[1]*sun[1] + axis[2]*sun[2]) / scale;
        length2 += local[i]*local[i];
    }
    if (!std::isfinite(length2) || length2 < 1e-8f) return false;
    const float length = std::sqrt(length2);
    for (int i = 0; i < 3; ++i) {
        params.light_dir[i] = local[i] / length;
        params.ambient[i] = ambient[i];
        params.diffuse[i] = diffuse[i];
    }
    return true;
}

bool D3D12CharRenderer::create_pipeline(const char *shader) {
    if (!shader) shader = kCharHlsl;
#ifdef NATIVE_CHAR_PREVIEW_ONLY
    const D3D_SHADER_MACRO defines[] = {{"NATIVE_CHAR_PREVIEW_ONLY", "1"}, {nullptr, nullptr}};
#else
    const D3D_SHADER_MACRO *defines = nullptr;
#endif
    LoadProfile timer;
    ID3DBlob *vs_blob = nullptr;
    ID3DBlob *ps_blob = nullptr;
    ID3DBlob *vs_out_blob = nullptr;
    ID3DBlob *ps_out_blob = nullptr;
    ID3DBlob *err_blob = nullptr;
    auto compile_shader = [&](const char *entry, const char *target, ID3DBlob **out_blob) -> bool {
        HRESULT r = D3DCompile(shader, std::strlen(shader), "native_char.hlsl",
                               defines, nullptr, entry, target, 0, 0, out_blob, &err_blob);
        if (FAILED(r)) {
            std::fprintf(stderr, "[NATIVE_CHAR] %s compile failed: %s\n", entry,
                         err_blob ? static_cast<const char *>(err_blob->GetBufferPointer()) : "unknown");
            if (err_blob) { err_blob->Release(); err_blob = nullptr; }
            return false;
        }
        if (err_blob) { err_blob->Release(); err_blob = nullptr; }
        return true;
    };
    if (!compile_shader("VSMain", "vs_5_0", &vs_blob) ||
        !compile_shader("PSMain", "ps_5_0", &ps_blob) ||
        !compile_shader("VSOutline", "vs_5_0", &vs_out_blob) ||
        !compile_shader("PSOutline", "ps_5_0", &ps_out_blob)) {
        if (vs_blob) vs_blob->Release();
        if (ps_blob) ps_blob->Release();
        if (vs_out_blob) vs_out_blob->Release();
        if (ps_out_blob) ps_out_blob->Release();
        return false;
    }
    HRESULT hr = S_OK;

    timer.mark("hlsl");
    /* Root signature:
     *   param 0 = CharRootConstants (b0)
     *   param 1 = SRV table (t0)
     *   param 2 = Root CBV for 128-bone skin palette (b1, VS only)
     *   param 3 = optional recolor mask (t1), white fallback when unused
     *   static linear wrap sampler at s0. */
    D3D12_DESCRIPTOR_RANGE srv_range{};
    srv_range.RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
    srv_range.NumDescriptors = 1;
    srv_range.BaseShaderRegister = 0;
    srv_range.OffsetInDescriptorsFromTableStart = D3D12_DESCRIPTOR_RANGE_OFFSET_APPEND;

    D3D12_ROOT_PARAMETER params[4]{};
    params[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
    params[0].Constants.ShaderRegister = 0;
    params[0].Constants.Num32BitValues = sizeof(CharRootConstants) / 4u;
    params[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;

    params[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
    params[1].DescriptorTable.NumDescriptorRanges = 1;
    params[1].DescriptorTable.pDescriptorRanges = &srv_range;
    params[1].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;

    params[2].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
    params[2].Descriptor.ShaderRegister = 1;
    params[2].Descriptor.RegisterSpace = 0;
    params[2].ShaderVisibility = D3D12_SHADER_VISIBILITY_VERTEX;

    D3D12_DESCRIPTOR_RANGE mask_range = srv_range;
    mask_range.BaseShaderRegister = 1;
    mask_range.NumDescriptors = 2;
    params[3] = params[1];
    params[3].DescriptorTable.pDescriptorRanges = &mask_range;

    D3D12_STATIC_SAMPLER_DESC smp{};
    smp.Filter = D3D12_FILTER_MIN_MAG_MIP_LINEAR;
    smp.AddressU = D3D12_TEXTURE_ADDRESS_MODE_WRAP;
    smp.AddressV = D3D12_TEXTURE_ADDRESS_MODE_WRAP;
    smp.AddressW = D3D12_TEXTURE_ADDRESS_MODE_WRAP;
    smp.ComparisonFunc = D3D12_COMPARISON_FUNC_NEVER;
    smp.MaxLOD = D3D12_FLOAT32_MAX;
    smp.ShaderRegister = 0;
    smp.ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;

    D3D12_ROOT_SIGNATURE_DESC rs_desc{};
    rs_desc.NumParameters = 4;
    rs_desc.pParameters = params;
    rs_desc.NumStaticSamplers = 1;
    rs_desc.pStaticSamplers = &smp;
    rs_desc.Flags = D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT;

    ID3DBlob *rs_blob = nullptr;
    hr = D3D12SerializeRootSignature(&rs_desc, D3D_ROOT_SIGNATURE_VERSION_1, &rs_blob, &err_blob);
    if (FAILED(hr)) {
        if (err_blob) err_blob->Release();
        vs_blob->Release();
        ps_blob->Release();
        vs_out_blob->Release();
        ps_out_blob->Release();
        return false;
    }
    hr = device_->CreateRootSignature(0, rs_blob->GetBufferPointer(), rs_blob->GetBufferSize(),
                                      IID_PPV_ARGS(&root_sig_));
    rs_blob->Release();
    if (FAILED(hr)) {
        vs_blob->Release();
        ps_blob->Release();
        vs_out_blob->Release();
        ps_out_blob->Release();
        return false;
    }

    D3D12_INPUT_ELEMENT_DESC layout[5]{};
    layout[0] = {"POSITION",     0, DXGI_FORMAT_R32G32B32_FLOAT,    0, offsetof(GltfVertex, pos),
                 D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0};
    layout[1] = {"NORMAL",       0, DXGI_FORMAT_R32G32B32_FLOAT,    0, offsetof(GltfVertex, normal),
                 D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0};
    layout[2] = {"TEXCOORD",     0, DXGI_FORMAT_R32G32_FLOAT,       0, offsetof(GltfVertex, uv),
                 D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0};
    layout[3] = {"BLENDINDICES", 0, DXGI_FORMAT_R16G16B16A16_UINT,  0, offsetof(GltfVertex, joints),
                 D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0};
    layout[4] = {"BLENDWEIGHT",  0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, offsetof(GltfVertex, weights),
                 D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0};

    auto make_pso = [&](D3D12_COMPARISON_FUNC dfunc, bool blend, bool wire, bool outline, bool nocull,
                        ID3D12PipelineState **out_pso) -> HRESULT {
        D3D12_GRAPHICS_PIPELINE_STATE_DESC pd{};
        pd.pRootSignature = root_sig_;
        if (outline) {
            pd.VS = {vs_out_blob->GetBufferPointer(), vs_out_blob->GetBufferSize()};
            pd.PS = {ps_out_blob->GetBufferPointer(), ps_out_blob->GetBufferSize()};
        } else {
            pd.VS = {vs_blob->GetBufferPointer(), vs_blob->GetBufferSize()};
            pd.PS = {ps_blob->GetBufferPointer(), ps_blob->GetBufferSize()};
        }
        pd.BlendState.RenderTarget[0].RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
        if (blend) {
            pd.BlendState.RenderTarget[0].BlendEnable = TRUE;
            pd.BlendState.RenderTarget[0].SrcBlend = D3D12_BLEND_SRC_ALPHA;
            pd.BlendState.RenderTarget[0].DestBlend = D3D12_BLEND_INV_SRC_ALPHA;
            pd.BlendState.RenderTarget[0].BlendOp = D3D12_BLEND_OP_ADD;
            pd.BlendState.RenderTarget[0].SrcBlendAlpha = D3D12_BLEND_ONE;
            pd.BlendState.RenderTarget[0].DestBlendAlpha = D3D12_BLEND_INV_SRC_ALPHA;
            pd.BlendState.RenderTarget[0].BlendOpAlpha = D3D12_BLEND_OP_ADD;
        }
        pd.SampleMask = UINT_MAX;
        pd.RasterizerState.FillMode = wire ? D3D12_FILL_MODE_WIREFRAME : D3D12_FILL_MODE_SOLID;
        /* glTF 2.0 uses CCW front faces:
         *   - Closed body/skin pass: CULL_MODE_BACK
         *   - Open cloth/hair pass: CULL_MODE_NONE (hides black outline inside open sleeves/skirt)
         *   - Outline pass: CULL_MODE_FRONT (inverted hull extruded along normal) */
        if (wire || nocull) pd.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
        else if (outline) pd.RasterizerState.CullMode = D3D12_CULL_MODE_FRONT;
        else pd.RasterizerState.CullMode = D3D12_CULL_MODE_BACK;
        pd.RasterizerState.FrontCounterClockwise = TRUE;
        pd.RasterizerState.DepthClipEnable = TRUE;
        pd.DepthStencilState.DepthEnable = TRUE;
        pd.DepthStencilState.DepthWriteMask = blend ? D3D12_DEPTH_WRITE_MASK_ZERO : D3D12_DEPTH_WRITE_MASK_ALL;
        pd.DepthStencilState.DepthFunc = dfunc;
        pd.InputLayout = {layout, 5};
        pd.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
        pd.NumRenderTargets = 1;
        pd.RTVFormats[0] = DXGI_FORMAT_R8G8B8A8_UNORM;
        pd.DSVFormat = DXGI_FORMAT_D24_UNORM_S8_UINT;
        pd.SampleDesc.Count = 1;
        return device_->CreateGraphicsPipelineState(&pd, IID_PPV_ARGS(out_pso));
    };

    hr = make_pso(D3D12_COMPARISON_FUNC_LESS_EQUAL, false, false, false, false, &pso_opaque_less_);
    if (SUCCEEDED(hr)) hr = make_pso(D3D12_COMPARISON_FUNC_GREATER_EQUAL, false, false, false, false, &pso_opaque_greater_);
    if (SUCCEEDED(hr)) hr = make_pso(D3D12_COMPARISON_FUNC_LESS_EQUAL, false, false, false, true, &pso_opaque_nocull_less_);
    if (SUCCEEDED(hr)) hr = make_pso(D3D12_COMPARISON_FUNC_GREATER_EQUAL, false, false, false, true, &pso_opaque_nocull_greater_);
    if (SUCCEEDED(hr)) hr = make_pso(D3D12_COMPARISON_FUNC_LESS_EQUAL, true, false, false, false, &pso_blend_less_);
    if (SUCCEEDED(hr)) hr = make_pso(D3D12_COMPARISON_FUNC_GREATER_EQUAL, true, false, false, false, &pso_blend_greater_);
    if (SUCCEEDED(hr)) hr = make_pso(D3D12_COMPARISON_FUNC_LESS_EQUAL, false, false, true, false, &pso_outline_less_);
    if (SUCCEEDED(hr)) hr = make_pso(D3D12_COMPARISON_FUNC_GREATER_EQUAL, false, false, true, false, &pso_outline_greater_);
    if (SUCCEEDED(hr)) hr = make_pso(D3D12_COMPARISON_FUNC_LESS_EQUAL, false, true, false, true, &pso_wireframe_);
    vs_blob->Release();
    ps_blob->Release();
    vs_out_blob->Release();
    ps_out_blob->Release();
    if (FAILED(hr)) {
        shutdown();
        return false;
    }

    timer.mark("pso");
    return true;
}

bool D3D12CharRenderer::init(ID3D12Device *device, ID3D12CommandQueue *queue,
                             const D3D12CharRenderer *shared, const char *shader) {
    if (!device || !queue) return false;
    device_ = device;
    queue_ = queue;

    if (shared) {
        if (!shared->pipeline_ready_ || shared->device_ != device) return false;
        auto retain = [](auto *object) { object->AddRef(); return object; };
        root_sig_ = retain(shared->root_sig_);
        pso_opaque_less_ = retain(shared->pso_opaque_less_);
        pso_opaque_greater_ = retain(shared->pso_opaque_greater_);
        pso_opaque_nocull_less_ = retain(shared->pso_opaque_nocull_less_);
        pso_opaque_nocull_greater_ = retain(shared->pso_opaque_nocull_greater_);
        pso_blend_less_ = retain(shared->pso_blend_less_);
        pso_blend_greater_ = retain(shared->pso_blend_greater_);
        pso_outline_less_ = retain(shared->pso_outline_less_);
        pso_outline_greater_ = retain(shared->pso_outline_greater_);
        pso_wireframe_ = retain(shared->pso_wireframe_);
    } else if (!create_pipeline(shader)) {
        return false;
    }

    HRESULT hr;
    D3D12_DESCRIPTOR_HEAP_DESC hd{};
    hd.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
    hd.NumDescriptors = kMaxSrvSlots + 1;
    hd.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
    hr = device_->CreateDescriptorHeap(&hd, IID_PPV_ARGS(&srv_heap_));
    if (FAILED(hr)) {
        shutdown();
        return false;
    }
    srv_inc_ = device_->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);

    /* Persistently mapped ring buffer for 128-bone GPU skinning palette (b1).
     * Slot 0 is pre-filled with 128 identity matrices for unskinned draws. */
    {
        D3D12_HEAP_PROPERTIES hp{};
        hp.Type = D3D12_HEAP_TYPE_UPLOAD;
        D3D12_RESOURCE_DESC rd{};
        rd.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
        rd.Width = static_cast<UINT64>(kSkinSlotBytes) * kSkinRingSlots;
        rd.Height = 1;
        rd.DepthOrArraySize = 1;
        rd.MipLevels = 1;
        rd.SampleDesc.Count = 1;
        rd.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
        hr = device_->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &rd,
                                              D3D12_RESOURCE_STATE_GENERIC_READ, nullptr,
                                              IID_PPV_ARGS(&skin_cb_));
        if (FAILED(hr)) {
            shutdown();
            return false;
        }
        D3D12_RANGE rr{0, 0};
        if (FAILED(skin_cb_->Map(0, &rr, reinterpret_cast<void **>(&skin_cb_mapped_)))) {
            shutdown();
            return false;
        }
        std::memset(skin_cb_mapped_, 0, kSkinSlotBytes);
        auto *id_mats = reinterpret_cast<float *>(skin_cb_mapped_);
        for (uint32_t b = 0; b < kMaxSkinBones; ++b) {
            id_mats[b * 16u + 0u] = 1.0f;
            id_mats[b * 16u + 5u] = 1.0f;
            id_mats[b * 16u + 10u] = 1.0f;
            id_mats[b * 16u + 15u] = 1.0f;
        }
        skin_ring_idx_ = 1u;
    }

    pipeline_ready_ = true;
    return true;
}

void D3D12CharRenderer::release_model_resources() {
    model_loaded_ = false;
    gpu_prims_.clear();
    if (vb_) { vb_->Release(); vb_ = nullptr; }
    if (ib_) { ib_->Release(); ib_ = nullptr; }
    for (ID3D12Resource *r : tex_resources_) {
        if (r) r->Release();
    }
    tex_resources_.clear();
    vb_bytes_ = 0;
    ib_bytes_ = 0;
}

void D3D12CharRenderer::shutdown() {
    release_model_resources();
    pipeline_ready_ = false;
    if (skin_cb_) {
        if (skin_cb_mapped_) { skin_cb_->Unmap(0, nullptr); skin_cb_mapped_ = nullptr; }
        skin_cb_->Release();
        skin_cb_ = nullptr;
    }
    if (srv_heap_) { srv_heap_->Release(); srv_heap_ = nullptr; }
    if (pso_wireframe_) { pso_wireframe_->Release(); pso_wireframe_ = nullptr; }
    if (pso_outline_greater_) { pso_outline_greater_->Release(); pso_outline_greater_ = nullptr; }
    if (pso_outline_less_) { pso_outline_less_->Release(); pso_outline_less_ = nullptr; }
    if (pso_blend_greater_) { pso_blend_greater_->Release(); pso_blend_greater_ = nullptr; }
    if (pso_blend_less_) { pso_blend_less_->Release(); pso_blend_less_ = nullptr; }
    if (pso_opaque_nocull_greater_) { pso_opaque_nocull_greater_->Release(); pso_opaque_nocull_greater_ = nullptr; }
    if (pso_opaque_nocull_less_) { pso_opaque_nocull_less_->Release(); pso_opaque_nocull_less_ = nullptr; }
    if (pso_opaque_greater_) { pso_opaque_greater_->Release(); pso_opaque_greater_ = nullptr; }
    if (pso_opaque_less_) { pso_opaque_less_->Release(); pso_opaque_less_ = nullptr; }
    if (root_sig_) { root_sig_->Release(); root_sig_ = nullptr; }
    device_ = nullptr;
    queue_ = nullptr;
}

bool D3D12CharRenderer::upload_model_to_gpu(CharUploadBatch &batch, std::string &err) {
    LoadProfile timer;
    release_model_resources();
    if (!pipeline_ready_) { err = "D3D12CharRenderer not initialized"; return false; }

    /* Pack all primitives into one VB and one IB */
    std::vector<GltfVertex> all_verts;
    std::vector<uint32_t> all_indices;
    for (const auto &prim : model_.primitives) {
        if (prim.vertices.empty() || prim.indices.empty()) continue;
        GpuPrimitive gp{};
        gp.base_vertex = static_cast<int32_t>(all_verts.size());
        gp.first_index = static_cast<uint32_t>(all_indices.size());
        gp.index_count = static_cast<uint32_t>(prim.indices.size());
        gp.material_index = prim.material_index;
        // Resolve embedded <base image name>_mask once, independently of material splits.
        if (gp.material_index >= 0 && static_cast<size_t>(gp.material_index) < model_.materials.size()) {
            const int base = model_.materials[gp.material_index].base_color_tex;
            if (base >= 0 && static_cast<size_t>(base) < model_.textures.size() &&
                !model_.textures[base].name.empty()) {
                const auto name = model_.textures[base].name + "_mask";
                for (size_t i = 0; i < model_.textures.size() && i + 1 < kMaxSrvSlots; ++i) {
                    if (model_.textures[i].name == name) {
                        gp.mask_slot = static_cast<uint32_t>(i + 1);
                        break;
                    }
                }
            }
        }
        all_verts.insert(all_verts.end(), prim.vertices.begin(), prim.vertices.end());
        const size_t idx_start = all_indices.size();
        all_indices.insert(all_indices.end(), prim.indices.begin(), prim.indices.end());
        /* Align triangle winding (CCW) to authored outward vertex normals so inverted-hull
         * outlines (CULL_MODE_FRONT) never fire on CW-wound front faces from PS3 tri-strips. */
        const size_t vcount = prim.vertices.size();
        for (size_t t = idx_start; t + 2 < all_indices.size(); t += 3) {
            const uint32_t i0 = all_indices[t];
            const uint32_t i1 = all_indices[t + 1];
            const uint32_t i2 = all_indices[t + 2];
            if (i0 >= vcount || i1 >= vcount || i2 >= vcount) continue;
            const GltfVertex &v0 = prim.vertices[i0];
            const GltfVertex &v1 = prim.vertices[i1];
            const GltfVertex &v2 = prim.vertices[i2];
            const float e1x = v1.pos[0] - v0.pos[0], e1y = v1.pos[1] - v0.pos[1], e1z = v1.pos[2] - v0.pos[2];
            const float e2x = v2.pos[0] - v0.pos[0], e2y = v2.pos[1] - v0.pos[1], e2z = v2.pos[2] - v0.pos[2];
            const float cx = e1y * e2z - e1z * e2y;
            const float cy = e1z * e2x - e1x * e2z;
            const float cz = e1x * e2y - e1y * e2x;
            const float nx = v0.normal[0] + v1.normal[0] + v2.normal[0];
            const float ny = v0.normal[1] + v1.normal[1] + v2.normal[1];
            const float nz = v0.normal[2] + v1.normal[2] + v2.normal[2];
            if (cx * nx + cy * ny + cz * nz < 0.0f) {
                std::swap(all_indices[t + 1], all_indices[t + 2]);
            }
        }
        gpu_prims_.push_back(gp);
    }
    if (all_verts.empty() || all_indices.empty()) {
        err = "No drawable vertices/indices in GLB";
        return false;
    }

    auto make_upload_buf = [&](const void *src, uint32_t bytes, ID3D12Resource **out_res) -> bool {
        D3D12_HEAP_PROPERTIES hp{};
        hp.Type = D3D12_HEAP_TYPE_UPLOAD;
        D3D12_RESOURCE_DESC rd{};
        rd.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
        rd.Width = bytes;
        rd.Height = 1;
        rd.DepthOrArraySize = 1;
        rd.MipLevels = 1;
        rd.SampleDesc.Count = 1;
        rd.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
        if (FAILED(device_->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &rd,
                                                    D3D12_RESOURCE_STATE_GENERIC_READ, nullptr,
                                                    IID_PPV_ARGS(out_res))))
            return false;
        void *mapped = nullptr;
        D3D12_RANGE rr{0, 0};
        if (FAILED((*out_res)->Map(0, &rr, &mapped))) return false;
        std::memcpy(mapped, src, bytes);
        (*out_res)->Unmap(0, nullptr);
        return true;
    };

    vb_bytes_ = static_cast<uint32_t>(all_verts.size() * sizeof(GltfVertex));
    ib_bytes_ = static_cast<uint32_t>(all_indices.size() * sizeof(uint32_t));
    if (!make_upload_buf(all_verts.data(), vb_bytes_, &vb_) ||
        !make_upload_buf(all_indices.data(), ib_bytes_, &ib_)) {
        release_model_resources();
        err = "Failed to create D3D12 vertex/index buffers";
        return false;
    }

    auto *cmd = batch.commands.Get();
    auto upload_rgba = [&](uint32_t slot, uint32_t w, uint32_t h, const uint8_t *rgba) -> bool {
        if (slot >= kMaxSrvSlots) return false;
        D3D12_HEAP_PROPERTIES hp_def{};
        hp_def.Type = D3D12_HEAP_TYPE_DEFAULT;
        D3D12_RESOURCE_DESC td{};
        td.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
        td.Width = w;
        td.Height = h;
        td.DepthOrArraySize = 1;
        td.MipLevels = 1;
        td.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        td.SampleDesc.Count = 1;
        td.Layout = D3D12_TEXTURE_LAYOUT_UNKNOWN;

        ID3D12Resource *tex = nullptr;
        if (FAILED(device_->CreateCommittedResource(&hp_def, D3D12_HEAP_FLAG_NONE, &td,
                                                    D3D12_RESOURCE_STATE_COPY_DEST, nullptr,
                                                    IID_PPV_ARGS(&tex))))
            return false;

        D3D12_PLACED_SUBRESOURCE_FOOTPRINT fp{};
        UINT num_rows = 0;
        UINT64 row_size = 0, total_bytes = 0;
        device_->GetCopyableFootprints(&td, 0, 1, 0, &fp, &num_rows, &row_size, &total_bytes);

        D3D12_HEAP_PROPERTIES hp_up{};
        hp_up.Type = D3D12_HEAP_TYPE_UPLOAD;
        D3D12_RESOURCE_DESC bd{};
        bd.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
        bd.Width = total_bytes;
        bd.Height = 1;
        bd.DepthOrArraySize = 1;
        bd.MipLevels = 1;
        bd.SampleDesc.Count = 1;
        bd.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;

        ID3D12Resource *stg = nullptr;
        if (FAILED(device_->CreateCommittedResource(&hp_up, D3D12_HEAP_FLAG_NONE, &bd,
                                                    D3D12_RESOURCE_STATE_GENERIC_READ, nullptr,
                                                    IID_PPV_ARGS(&stg)))) {
            tex->Release();
            return false;
        }
        uint8_t *mapped = nullptr;
        D3D12_RANGE rr{0, 0};
        if (SUCCEEDED(stg->Map(0, &rr, reinterpret_cast<void **>(&mapped)))) {
            for (UINT y = 0; y < num_rows; ++y) {
                std::memcpy(mapped + fp.Offset + static_cast<size_t>(y) * fp.Footprint.RowPitch,
                            rgba + static_cast<size_t>(y) * w * 4u, w * 4u);
            }
            stg->Unmap(0, nullptr);
        } else {
            stg->Release();
            tex->Release();
            return false;
        }

        D3D12_TEXTURE_COPY_LOCATION dst_loc{};
        dst_loc.pResource = tex;
        dst_loc.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
        dst_loc.SubresourceIndex = 0;

        D3D12_TEXTURE_COPY_LOCATION src_loc{};
        src_loc.pResource = stg;
        src_loc.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
        src_loc.PlacedFootprint = fp;
        cmd->CopyTextureRegion(&dst_loc, 0, 0, 0, &src_loc, nullptr);

        D3D12_RESOURCE_BARRIER bar{};
        bar.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        bar.Transition.pResource = tex;
        bar.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
        bar.Transition.StateBefore = D3D12_RESOURCE_STATE_COPY_DEST;
        bar.Transition.StateAfter = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
        cmd->ResourceBarrier(1, &bar);

        D3D12_SHADER_RESOURCE_VIEW_DESC sd{};
        sd.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
        sd.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        sd.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
        sd.Texture2D.MipLevels = 1;
        D3D12_CPU_DESCRIPTOR_HANDLE cpu_h = srv_heap_->GetCPUDescriptorHandleForHeapStart();
        cpu_h.ptr += static_cast<SIZE_T>(slot) * srv_inc_;
        device_->CreateShaderResourceView(tex, &sd, cpu_h);

        tex_resources_.push_back(tex);
        batch.staging.emplace_back().Attach(stg);
        return true;
    };

    const uint8_t white_px[4] = {255, 255, 255, 255};
    if (!upload_rgba(0, 1, 1, white_px)) {
        err = "Failed to upload fallback texture";
        return false;
    }
    for (size_t ti = 0; ti < model_.textures.size(); ++ti) {
        const auto &t = model_.textures[ti];
        if (!upload_rgba(static_cast<uint32_t>(ti + 1), t.width, t.height, t.rgba.data())) {
            err = "Failed to upload texture " + t.name;
            return false;
        }
    }
    // Keep the second SRV valid even when the final mask has no detail map.
    auto tail = srv_heap_->GetCPUDescriptorHandleForHeapStart();
    tail.ptr += tex_resources_.size() * srv_inc_;
    device_->CreateShaderResourceView(tex_resources_[0], nullptr, tail);
    timer.mark("stage");
    model_loaded_ = true;
    return true;
}

bool D3D12CharRenderer::load_glb(const std::string &path, std::string &err) {
    GltfModel loaded;
    if (!load_gltf_model(path, loaded, err)) return false;
    model_ = std::move(loaded);
    CharUploadBatch batch;
    if (!batch.begin(device_) || !upload_model_to_gpu(batch, err) || !batch.submit(queue_)) {
        release_model_resources();
        if (err.empty()) err = "GLB upload failed";
        return false;
    }
    loaded_path_ = path;
    std::error_code ec;
    last_mtime_ = std::filesystem::last_write_time(path, ec);
    has_mtime_ = !ec;
    return true;
}

bool D3D12CharRenderer::check_hot_reload() {
    if (!has_mtime_ || loaded_path_.empty()) return false;
    std::error_code ec;
    const auto cur = std::filesystem::last_write_time(loaded_path_, ec);
    if (ec || cur == last_mtime_) return false;
    std::string err;
    if (load_glb(loaded_path_, err)) {
        std::fprintf(stderr, "[NATIVE_CHAR] Hot-reloaded GLB: %s\n", loaded_path_.c_str());
        return true;
    }
    return false;
}

float D3D12CharRenderer::auto_game_scale() const {
    const float h = model_.height();
    /* Bakugan world units are decimeters (Hero ~15.5 units).
     * PS3 donor GLBs are in cm (~152 units -> 0.1f); standard Blender meters (~1.52 -> 10.0f). */
    if (h > 40.0f) return 0.1f;
    if (h > 0.2f && h < 4.0f) return 10.0f;
    return 1.0f;
}

bool D3D12CharRenderer::draw(ID3D12GraphicsCommandList *cmd, const CharRenderParams &params) {
    if (!is_ready() || !cmd) return false;
    bool emitted = false;

    ID3D12DescriptorHeap *heaps[] = {srv_heap_};
    cmd->SetGraphicsRootSignature(root_sig_);
    cmd->SetDescriptorHeaps(1, heaps);

    /* Upload bone palette into next ring slot if skinned; otherwise bind slot 0 (identity). */
    const bool use_skin = (params.skin_matrices != nullptr && params.skin_bone_count > 0u &&
                           skin_cb_ != nullptr && skin_cb_mapped_ != nullptr);
    uint32_t skin_slot = 0u;
    if (use_skin) {
        skin_slot = skin_ring_idx_;
        skin_ring_idx_ = (skin_ring_idx_ + 1u < kSkinRingSlots) ? (skin_ring_idx_ + 1u) : 1u;
        uint8_t *dst = skin_cb_mapped_ + static_cast<size_t>(skin_slot) * kSkinSlotBytes;
        const uint32_t n_copy = std::min(params.skin_bone_count, kMaxSkinBones);
        std::memcpy(dst, params.skin_matrices, static_cast<size_t>(n_copy) * 16u * sizeof(float));
        if (n_copy < kMaxSkinBones) {
            /* Pad remaining unused slots with identity from slot 0. */
            std::memcpy(dst + static_cast<size_t>(n_copy) * 16u * sizeof(float),
                        skin_cb_mapped_ + static_cast<size_t>(n_copy) * 16u * sizeof(float),
                        static_cast<size_t>(kMaxSkinBones - n_copy) * 16u * sizeof(float));
        }
    }
    if (skin_cb_) {
        cmd->SetGraphicsRootConstantBufferView(
            2, skin_cb_->GetGPUVirtualAddress() + static_cast<UINT64>(skin_slot) * kSkinSlotBytes);
    }

    cmd->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

    D3D12_VERTEX_BUFFER_VIEW vbv{};
    vbv.BufferLocation = vb_->GetGPUVirtualAddress();
    vbv.SizeInBytes = vb_bytes_;
    vbv.StrideInBytes = sizeof(GltfVertex);
    cmd->IASetVertexBuffers(0, 1, &vbv);

    D3D12_INDEX_BUFFER_VIEW ibv{};
    ibv.BufferLocation = ib_->GetGPUVirtualAddress();
    ibv.SizeInBytes = ib_bytes_;
    ibv.Format = DXGI_FORMAT_R32_UINT;
    cmd->IASetIndexBuffer(&ibv);

    const D3D12_GPU_DESCRIPTOR_HANDLE gpu_base = srv_heap_->GetGPUDescriptorHandleForHeapStart();

    auto is_open_cloth_or_hair = [](const GltfMaterial *mat) -> bool {
        if (!mat) return false;
        if (mat->double_sided) return true;
        return mat->name.find("wear") != std::string::npos ||
               mat->name.find("hair") != std::string::npos ||
               mat->name.find("cloth") != std::string::npos ||
               mat->name.find("skirt") != std::string::npos ||
               mat->name.find("top") != std::string::npos;
    };

    cmd->SetGraphicsRootDescriptorTable(3, gpu_base);
    auto draw_pass = [&](bool blend_pass) {
        ID3D12PipelineState *cur_pso = nullptr;
        for (const auto &gp : gpu_prims_) {
            const GltfMaterial *mat = (gp.material_index >= 0 &&
                static_cast<size_t>(gp.material_index) < model_.materials.size())
                ? &model_.materials[static_cast<size_t>(gp.material_index)] : nullptr;
            const bool is_blend = mat && mat->alpha_mode == GLTF_ALPHA_BLEND;
            if (is_blend != blend_pass) continue;

            ID3D12PipelineState *pso = nullptr;
            if (params.wireframe) {
                pso = pso_wireframe_;
            } else if (blend_pass) {
                pso = params.depth_greater ? pso_blend_greater_ : pso_blend_less_;
            } else if (is_open_cloth_or_hair(mat)) {
                pso = params.depth_greater ? pso_opaque_nocull_greater_ : pso_opaque_nocull_less_;
            } else {
                pso = params.depth_greater ? pso_opaque_greater_ : pso_opaque_less_;
            }
            if (pso != cur_pso) {
                cmd->SetPipelineState(pso);
                cur_pso = pso;
            }

            CharRootConstants cb{};
            std::memcpy(cb.mvp, params.mvp, 16 * sizeof(float));
            std::memcpy(cb.vp_posscale, params.vp_posscale, 4 * sizeof(float));
            std::memcpy(cb.vp_posoffset, params.vp_posoffset, 4 * sizeof(float));
            // Only xyz participate in the viewport transform. Share w across both passes.
            cb.vp_posoffset[3] = params.wind_bend;
            cb.model_xform[0] = params.model_offset[0];
            cb.model_xform[1] = params.model_offset[1];
            cb.model_xform[2] = params.model_offset[2];
            cb.model_xform[3] = params.model_scale;
            if (mat) {
                std::memcpy(cb.base_color, mat->base_color, 4 * sizeof(float));
                cb.flags[0] = mat->alpha_cutoff;
                cb.flags[2] = (mat->alpha_mode == GLTF_ALPHA_MASK) ? 1.0f : 0.0f;
            } else {
                cb.base_color[0] = cb.base_color[1] = cb.base_color[2] = cb.base_color[3] = 1.0f;
                cb.flags[0] = 0.5f;
                cb.flags[2] = 0.0f;
            }
            cb.flags[1] = static_cast<float>(params.lighting_mode);
            cb.flags[3] = use_skin ? 1.0f : 0.0f;

            /* Classify material for protected dynamic color routing:
             *   1 = skin/face mask, 2 = eye, 3 = mouth, 0 = garment/hair/cap (except metallic/gem trims). */
            const bool is_skin_mat = mat && mat->name.find("skin") != std::string::npos;
            if (params.skip_skin_primitives && is_skin_mat) continue;
            const bool is_face_mat = mat && (mat->name.find("Face") != std::string::npos ||
                                             mat->name.find("face") != std::string::npos);
            const bool is_eye_mat = mat && mat->name.find("eye") != std::string::npos;
            const bool is_mouth_mat = mat && mat->name.find("mouth") != std::string::npos;
            const bool is_protected_trim = mat && (
                mat->name == "mat_hair_ribbon" ||
                mat->name.find("_trim") != std::string::npos ||
                mat->name.find("mayu") != std::string::npos ||
                mat->name.find("buckle") != std::string::npos ||
                mat->name.find("item") != std::string::npos ||
                mat->name.find("gem") != std::string::npos ||
                mat->name.find("star") != std::string::npos ||
                mat->name.find("metal") != std::string::npos ||
                mat->name.find("gold") != std::string::npos);
            const bool is_explicit_main = mat && mat->name.find("_main") != std::string::npos;
            const bool is_explicit_sec  = mat && mat->name.find("_sec")  != std::string::npos;
            int mat_kind = 0;
            if (is_skin_mat || is_face_mat) mat_kind = 1;
            else if (is_eye_mat) mat_kind = 2;
            else if (is_mouth_mat) mat_kind = 3;

            cb.mask_params[0] = is_skin_mat ? static_cast<float>(params.body_mask) : 0.0f;
            if (params.femc_skirt && !is_skin_mat) cb.mask_params[0] = 64.0f;
#ifdef NATIVE_CHAR_PREVIEW_ONLY
            using Icon = CharRenderParams::Icon;
            if (params.icon == Icon::Head && !is_skin_mat) continue;
            if ((params.icon == Icon::Bottom || params.icon == Icon::Shoes) && is_skin_mat) continue;
            if (params.icon == Icon::Head) cb.mask_params[0] = 128.0f;
            if (params.icon == Icon::Mouth) cb.mask_params[0] = 256.0f;
            if (params.icon == Icon::Shoes) cb.mask_params[0] = 384.0f;
#endif
            // Bits 2..5 are the mouth cell. Keep surface flags above them.
            int material = mat_kind;
            if (params.femc_finish) {
                material |= 2048;
                if (params.eye_shape_cell == 2) material |= 4096;
            }
            if (mat && !is_protected_trim) {
                if (mat->name.starts_with("mat_hair_")) material |= 64;
                if (mat->name.starts_with("Diadema_")) material |= 128;
            }
            cb.mask_params[1] = static_cast<float>(material);
            cb.mask_params[2] = (params.depth_greater ? params.depth_bias : -params.depth_bias);

            cb.recolor_tint[0] = cb.recolor_tint[1] = cb.recolor_tint[2] = 1.0f;
            cb.recolor_tint[3] = 0.0f;
            cb.recolor_sec[0] = cb.recolor_sec[1] = cb.recolor_sec[2] = 1.0f;
            cb.recolor_sec[3] = 0.0f;
            const uint32_t mask_slot = mat_kind == 0 && !is_protected_trim && gp.mask_slot < tex_resources_.size()
                ? gp.mask_slot : 0;
            cb.mask_params[3] = mask_slot ? (is_explicit_sec ? 2.0f : 1.0f) : 0.0f;
            if (mask_slot) {
                // Share the mask control word to stay within the D3D12 root signature limit.
                if (params.panel_height > 10.0f)
                    cb.mask_params[3] = params.panel_height + 256.0f * params.panel_style;
                std::memcpy(cb.recolor_tint, params.recolor_tint, sizeof(cb.recolor_tint));
                std::memcpy(cb.recolor_sec, params.recolor_sec, sizeof(cb.recolor_sec));
            } else if (mat_kind == 0 && !is_protected_trim) {
                if (is_explicit_main) {
                    if (params.recolor_tint[3] > 0.01f) {
                        std::memcpy(cb.recolor_tint, params.recolor_tint, 4 * sizeof(float));
                    }
                } else if (is_explicit_sec) {
                    if (params.recolor_sec[3] > 0.01f) {
                        std::memcpy(cb.recolor_tint, params.recolor_sec, 4 * sizeof(float));
                    }
                } else if (params.recolor_tint[3] > 0.01f) {
                    /* shortcut: legacy luminance fallback for mat_wear_00..05 until Lotes 3-4 split materials */
                    std::memcpy(cb.recolor_tint, params.recolor_tint, 4 * sizeof(float));
                    std::memcpy(cb.recolor_sec, params.recolor_sec, 4 * sizeof(float));
                }
            }
            if (mat && mat->base_color_tex >= 0 &&
                static_cast<size_t>(mat->base_color_tex) < model_.textures.size() &&
                model_.textures[mat->base_color_tex].name == "10_Chan_Lee_wear" &&
                (is_explicit_main || is_explicit_sec || mat->name == "mat_wear_trim")) {
                cb.mask_params[3] = is_explicit_sec ? -4.0f : -3.0f;
                std::memcpy(cb.recolor_tint, params.recolor_tint, sizeof(cb.recolor_tint));
                std::memcpy(cb.recolor_sec, params.recolor_sec, sizeof(cb.recolor_sec));
            } else if (params.jenny_fabric && (is_explicit_main || is_explicit_sec) && mask_slot) {
                cb.mask_params[3] = -1.0f;
            } else if (params.jenny_fabric && is_skin_mat) {
                cb.mask_params[3] = -7.0f;
                std::memcpy(cb.recolor_sec, params.recolor_sec, sizeof(cb.recolor_sec));
            } else if (params.collar != CharRenderParams::Collar::None && is_skin_mat) {
                cb.mask_params[3] = params.collar == CharRenderParams::Collar::Jewls ? -5.0f : -6.0f;
                std::memcpy(cb.recolor_sec, params.recolor_sec, sizeof(cb.recolor_sec));
            }
            std::memcpy(cb.eye_tint, params.eye_tint, 4 * sizeof(float));
            D3D12_GPU_DESCRIPTOR_HANDLE mask_handle = gpu_base;
            // The optional _trim follows the mask or base. SRV zero is white, so slots start at one.
            uint32_t detail_base = mask_slot;
            if (mat && mat_kind == 0 && !is_protected_trim && mat->base_color_tex >= 0) {
                const auto base = static_cast<size_t>(mat->base_color_tex);
                const size_t next = mask_slot ? mask_slot : base + 1;
                if (base < model_.textures.size() && next < model_.textures.size() &&
                    model_.textures[next].name.ends_with("_trim") &&
                    model_.textures[next].name == model_.textures[base].name + "_trim") {
                    detail_base = static_cast<uint32_t>(next);
                    cb.mask_params[1] += 256.0f;
                }
            }
            mask_handle.ptr += static_cast<UINT64>(detail_base) * srv_inc_;
            cmd->SetGraphicsRootDescriptorTable(3, mask_handle);
            std::memcpy(cb.skin_tint, params.skin_tint, 4 * sizeof(float));
            cb.light_dir[0] = params.light_dir[0];
            cb.light_dir[1] = params.light_dir[1];
            cb.light_dir[2] = params.light_dir[2];
            // The root signature already costs 64 DWORDs. Pack two RGB triplets
            // into the spare lane, with 20 representing exact neutral gain.
            uint32_t lighting = 0;
            for (unsigned i = 0; i < 3; ++i) {
                auto gain = [](float x) {
                    return static_cast<uint32_t>(std::clamp(x, 0.5f, 1.5f) * 20.f + 0.5f);
                };
                lighting |= gain(params.ambient[i]) << (5 * i);
                lighting |= gain(params.diffuse[i]) << (15 + 5 * i);
            }
            std::memcpy(&cb.light_dir[3], &lighting, sizeof(lighting));
            const bool is_mayu_mat = mat && mat->name.find("mayu") != std::string::npos;
            if (is_mayu_mat && params.hair_tint[3] > 0.01f) {
                std::memcpy(cb.recolor_tint, params.hair_tint, 4 * sizeof(float));
            }
            if (mat_kind == 3) {
                cb.mask_params[1] += 4.f * (params.mouth_cell & 15u);
            } else if (is_face_mat) {
                cb.mask_params[1] += 4.f * (params.eye_shape_cell & 7u) + 512.f;
            } else if (is_mayu_mat) {
                cb.mask_params[1] += 4.f * (params.brow_cell & 7u) + 512.f + 1024.f;
            }
            uint32_t tex_slot = 0;
            if (mat && mat->base_color_tex >= 0 &&
                static_cast<size_t>(mat->base_color_tex + 1) < tex_resources_.size()) {
                tex_slot = static_cast<uint32_t>(mat->base_color_tex + 1);
            }
            if (mat && params.eye_tex_override > 0 &&
                static_cast<size_t>(params.eye_tex_override) < tex_resources_.size() &&
                mat->name.find("edit_eye") != std::string::npos) {
                tex_slot = static_cast<uint32_t>(params.eye_tex_override);
            } else if (mat && params.mouth_tex_override > 0 &&
                static_cast<size_t>(params.mouth_tex_override) < tex_resources_.size() &&
                mat->name.find("edit_mouth") != std::string::npos) {
                tex_slot = static_cast<uint32_t>(params.mouth_tex_override);
            }
            D3D12_GPU_DESCRIPTOR_HANDLE h = gpu_base;
            h.ptr += static_cast<UINT64>(tex_slot) * srv_inc_;

            cmd->SetGraphicsRoot32BitConstants(0, sizeof(CharRootConstants) / 4u, &cb, 0);
            cmd->SetGraphicsRootDescriptorTable(1, h);
            cmd->DrawIndexedInstanced(gp.index_count, 1, gp.first_index, gp.base_vertex, 0);
            emitted |= gp.index_count != 0;
        }
    };

    auto draw_outline_pass = [&]() {
        if (params.wireframe || !params.enable_outline || params.outline_width <= 0.0f) return;
        ID3D12PipelineState *pso = params.depth_greater ? pso_outline_greater_ : pso_outline_less_;
        if (!pso) return;
        cmd->SetPipelineState(pso);

        for (const auto &gp : gpu_prims_) {
            const GltfMaterial *mat = (gp.material_index >= 0 &&
                static_cast<size_t>(gp.material_index) < model_.materials.size())
                ? &model_.materials[static_cast<size_t>(gp.material_index)] : nullptr;
            // Both sides of an open strand are visible. An inverted hull would
            // draw its black interior across the opposite face at grazing angles.
            if (mat && mat->double_sided && mat->name.starts_with("mat_hair_")) continue;
            // Inverted hulls on open, double-sided panels ink the inside seams.
            if (params.panel_height > 0 && mat && mat->double_sided &&
                !(gp.mask_slot && gp.mask_slot < model_.textures.size() &&
                  model_.textures[gp.mask_slot].name.ends_with("_trim"))) continue;
            /* Never outline alpha-blended decals (face overlays, eyebrows, buckles) or eyes/mouth. */
            if (mat && mat->alpha_mode == GLTF_ALPHA_BLEND) continue;
            if (mat && (mat->name.find("eye") != std::string::npos ||
                        mat->name.find("mouth") != std::string::npos)) continue;

            CharRootConstants cb{};
            std::memcpy(cb.mvp, params.mvp, 16 * sizeof(float));
            std::memcpy(cb.vp_posscale, params.vp_posscale, 4 * sizeof(float));
            std::memcpy(cb.vp_posoffset, params.vp_posoffset, 4 * sizeof(float));
            // Only xyz participate in the viewport transform. Share w across both passes.
            cb.vp_posoffset[3] = params.wind_bend;
            cb.model_xform[0] = params.model_offset[0];
            cb.model_xform[1] = params.model_offset[1];
            cb.model_xform[2] = params.model_offset[2];
            cb.model_xform[3] = params.model_scale;
            /* Hito 6B: Crisp Bakugan anime ink + constant screen-space NDC extrusion width (~1.8 px). */
            cb.base_color[0] = 0.06f;
            cb.base_color[1] = 0.05f;
            cb.base_color[2] = 0.07f;
            cb.base_color[3] = 0.0035f * params.outline_width;
            if (params.jenny_fabric) cb.mask_params[3] = -7.0f;
            if (params.collar == CharRenderParams::Collar::Alice) cb.mask_params[3] = -6.0f;
            cb.flags[0] = mat ? mat->alpha_cutoff : 0.5f;
            cb.flags[1] = params.depth_greater ? -1.0f : 1.0f;
            cb.flags[2] = (mat && mat->alpha_mode == GLTF_ALPHA_MASK) ? 1.0f : 0.0f;
            cb.flags[3] = use_skin ? 1.0f : 0.0f;
            const bool is_skin_mat = mat && mat->name.find("skin") != std::string::npos;
            if (params.skip_skin_primitives && is_skin_mat) continue;
            cb.mask_params[1] = is_skin_mat ? 1.0f : 0.0f;
            cb.mask_params[0] = is_skin_mat ? static_cast<float>(params.body_mask) : 0.0f;
            if (params.femc_skirt && !is_skin_mat) cb.mask_params[0] = 64.0f;
#ifdef NATIVE_CHAR_PREVIEW_ONLY
            using Icon = CharRenderParams::Icon;
            if (params.icon == Icon::Head && !is_skin_mat) continue;
            if ((params.icon == Icon::Bottom || params.icon == Icon::Shoes) && is_skin_mat) continue;
            if (params.icon == Icon::Head) cb.mask_params[0] = 128.0f;
            if (params.icon == Icon::Mouth) cb.mask_params[0] = 256.0f;
            if (params.icon == Icon::Shoes) cb.mask_params[0] = 384.0f;
#endif
            cb.mask_params[2] = (params.depth_greater ? params.depth_bias : -params.depth_bias);

            uint32_t tex_slot = 0;
            if (mat && mat->base_color_tex >= 0 &&
                static_cast<size_t>(mat->base_color_tex + 1) < tex_resources_.size()) {
                tex_slot = static_cast<uint32_t>(mat->base_color_tex + 1);
            }
            if (mat && params.eye_tex_override > 0 &&
                static_cast<size_t>(params.eye_tex_override) < tex_resources_.size() &&
                mat->name.find("edit_eye") != std::string::npos) {
                tex_slot = static_cast<uint32_t>(params.eye_tex_override);
            } else if (mat && params.mouth_tex_override > 0 &&
                static_cast<size_t>(params.mouth_tex_override) < tex_resources_.size() &&
                mat->name.find("edit_mouth") != std::string::npos) {
                tex_slot = static_cast<uint32_t>(params.mouth_tex_override);
            }
            D3D12_GPU_DESCRIPTOR_HANDLE h = gpu_base;
            h.ptr += static_cast<UINT64>(tex_slot) * srv_inc_;

            cmd->SetGraphicsRoot32BitConstants(0, sizeof(CharRootConstants) / 4u, &cb, 0);
            cmd->SetGraphicsRootDescriptorTable(1, h);
            cmd->DrawIndexedInstanced(gp.index_count, 1, gp.first_index, gp.base_vertex, 0);
        }
    };

    draw_pass(false);
    draw_outline_pass();
    draw_pass(true);
    return emitted;
}

} // namespace bakugan::native_char

#endif
