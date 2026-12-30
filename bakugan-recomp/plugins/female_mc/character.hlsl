// BakuganFemC shader ABI 1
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

// ABI 1: signed Ventus tick, zero outside Ventus. Hair uses a negative tick.
float gust(float t) {
    float g = 0.5 + 0.5 * sin(1.62 * t);
    return g * g * g * smoothstep(0, 0.45, t);
}

float pressure(float tick) {
    float t = (abs(tick) - 1) / 30;
    float lag = tick < 0 ? 0.085 : 0.15;
    float p = 0.32 * gust(t) + 0.46 * gust(t - lag) + 0.22 * gust(t - 2 * lag);
    return sign(tick) * p * (0.94 + 0.06 * sin(9 * t - lag * 10));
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
    float wind = vp_posoffset.w != 0 ? pressure(vp_posoffset.w) : 0;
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
#ifdef NATIVE_CHAR_PREVIEW_ONLY
    if (mask_bits == 128u) return bp.y < 117.0;
    if (mask_bits == 256u) return length((bp.xy - float2(0.0, 122.7)) / float2(4.6, 3.3)) > 1.0;
    if (mask_bits == 384u) return bp.x < 0.0;
#endif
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
#ifdef NATIVE_CHAR_PREVIEW_ONLY
    if (mask_bits == 128u) col.rgb = float3(0.66, 0.67, 0.70);
#endif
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
