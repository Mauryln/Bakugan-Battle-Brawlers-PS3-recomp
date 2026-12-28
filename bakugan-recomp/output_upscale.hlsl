#define SMAA_EDGE_THRESHOLD 0.10
#ifndef SMAA_LEGACY
#define SMAA_LEGACY 0
#endif
Texture2D<float4> input_color : register(t0);
Texture2D<float4> aux_texture : register(t1);
SamplerState clamp_sampler : register(s0);
cbuffer FsrConstants : register(b0) {
    uint4 viewport_sizes; // xy = fitted output, zw = input
    uint4 viewport_origin;
    uint4 grading;        // x=saturation y=contrast z=gamma w=enable
    uint4 post;           // x=deband/dither enable, y=battlefield, z=active flips
};
float3 apply_grade(float3 c) {
    float sat = asfloat(grading.x), con = asfloat(grading.y);
    float gam = asfloat(grading.z), on  = asfloat(grading.w);
    if (on <= 0.0) return c;
    float l = dot(c, float3(0.2126, 0.7152, 0.0722));
    c = lerp(float3(l, l, l), c, sat);
    c = (c - 0.5) * con + 0.5;
    c = pow(saturate(c), gam);
    return saturate(c);
}
float3 apply_dither(float3 c, float2 p) {
    if (asfloat(post.x) <= 0.0) return c;
    /* Interleaved gradient noise: stable, cheap, no texture fetch. */
    float n = frac(52.9829189 * frac(dot(p, float2(0.06711056, 0.00583715))));
    return saturate(c + (n - 0.5) / 255.0);
}
float2 fitted_uv(float2 p) {
    /* vkd3d-shader miscompiles the implicit uint2/float2 mix in
     * (p - viewport_origin.xy) / float2(viewport_sizes.xy): when the 16:9
     * content rect is offset inside a wider target, the output comes out
     * black (NVIDIA) or stretched with missing UI (RADV). Convert both
     * cbuffer fields to float2 explicitly before the arithmetic. */
    float2 origin = float2(viewport_origin.xy);
    float2 size = float2(viewport_sizes.xy);
    return (p - origin) / size;
}

float3 smaa_load(int2 p, int2 sz) {
    int2 c = clamp(p, int2(0, 0), sz - 1);
    return input_color.Load(int3(c, 0)).rgb;
}
float smaa_luma3(float3 c) { return dot(c, float3(0.2126, 0.7152, 0.0722)); }

float2 smaa_edge_load(int2 p, int2 sz) {
    if (p.x < 0 || p.y < 0 || p.x >= sz.x || p.y >= sz.y)
        return float2(0.0, 0.0);
    return input_color.Load(int3(p, 0)).rg;
}

float smaa_horiz_weight(int2 edge_px, int2 sz, bool below_edge) {
    if (smaa_edge_load(edge_px, sz).g < 0.5)
        return 0.0;
    int d_l = 0, d_r = 0;
    [unroll] for (int i = 1; i <= 7; ++i) {
        if (smaa_edge_load(edge_px + int2(-i, 0), sz).g > 0.5) d_l = i; else break;
    }
    [unroll] for (int j = 1; j <= 7; ++j) {
        if (smaa_edge_load(edge_px + int2(j, 0), sz).g > 0.5) d_r = j; else break;
    }
    int lx = edge_px.x - d_l;
    int rx = edge_px.x + d_r + 1;
    bool up_l = smaa_edge_load(int2(lx, edge_px.y - 1), sz).r > 0.5;
    bool dn_l = smaa_edge_load(int2(lx, edge_px.y), sz).r > 0.5;
    bool up_r = smaa_edge_load(int2(rx, edge_px.y - 1), sz).r > 0.5;
    bool dn_r = smaa_edge_load(int2(rx, edge_px.y), sz).r > 0.5;
    float len = float(d_l + d_r + 1);
    if (d_l < d_r) {
        bool want = below_edge ? (dn_l && !up_l) : (up_l && !dn_l);
#if SMAA_LEGACY
        return want ? 0.5 * max(0.0, 1.0 - (2.0 * float(d_l) + 1.0) / len) : 0.0;
#else
        /* A one-pixel staircase must move a full half texel: the blend pass
         * applies `weight * texel`, so 0.25 left every 45-degree outline half
         * corrected. Also covers the len == 1 special case without a branch. */
        return want ? 0.5 * max(0.0, 1.0 - float(2 * d_l) / len) : 0.0;
#endif
    }
    if (d_r < d_l) {
        bool want = below_edge ? (dn_r && !up_r) : (up_r && !dn_r);
#if SMAA_LEGACY
        return want ? 0.5 * max(0.0, 1.0 - (2.0 * float(d_r) + 1.0) / len) : 0.0;
#else
        return want ? 0.5 * max(0.0, 1.0 - float(2 * d_r) / len) : 0.0;
#endif
    }
#if SMAA_LEGACY
    if (len == 1.0 && ((up_l && dn_r && !dn_l && !up_r) || (dn_l && up_r && !up_l && !dn_r)))
        return 0.25;
#endif
    return 0.0;
}

float smaa_vert_weight(int2 edge_px, int2 sz, bool right_of_edge) {
    if (smaa_edge_load(edge_px, sz).r < 0.5)
        return 0.0;
    int d_u = 0, d_d = 0;
    [unroll] for (int i = 1; i <= 7; ++i) {
        if (smaa_edge_load(edge_px + int2(0, -i), sz).r > 0.5) d_u = i; else break;
    }
    [unroll] for (int j = 1; j <= 7; ++j) {
        if (smaa_edge_load(edge_px + int2(0, j), sz).r > 0.5) d_d = j; else break;
    }
    int ty = edge_px.y - d_u;
    int by = edge_px.y + d_d + 1;
    bool lf_t = smaa_edge_load(int2(edge_px.x - 1, ty), sz).g > 0.5;
    bool rt_t = smaa_edge_load(int2(edge_px.x, ty), sz).g > 0.5;
    bool lf_b = smaa_edge_load(int2(edge_px.x - 1, by), sz).g > 0.5;
    bool rt_b = smaa_edge_load(int2(edge_px.x, by), sz).g > 0.5;
    float len = float(d_u + d_d + 1);
    if (d_u < d_d) {
        bool want = right_of_edge ? (rt_t && !lf_t) : (lf_t && !rt_t);
#if SMAA_LEGACY
        return want ? 0.5 * max(0.0, 1.0 - (2.0 * float(d_u) + 1.0) / len) : 0.0;
#else
        return want ? 0.5 * max(0.0, 1.0 - float(2 * d_u) / len) : 0.0;
#endif
    }
    if (d_d < d_u) {
        bool want = right_of_edge ? (rt_b && !lf_b) : (lf_b && !rt_b);
#if SMAA_LEGACY
        return want ? 0.5 * max(0.0, 1.0 - (2.0 * float(d_d) + 1.0) / len) : 0.0;
#else
        return want ? 0.5 * max(0.0, 1.0 - float(2 * d_d) / len) : 0.0;
#endif
    }
#if SMAA_LEGACY
    if (len == 1.0 && ((lf_t && rt_b && !rt_t && !lf_b) || (rt_t && lf_b && !lf_t && !rt_b)))
        return 0.25;
#endif
    return 0.0;
}

float4 vs_main(uint id : SV_VertexID) : SV_Position {
    float2 p = float2((id << 1) & 2, id & 2);
    return float4(p.x * 2 - 1, 1 - p.y * 2, 0, 1);
}
float4 smaa_edge_main(float4 p : SV_Position) : SV_Target {
    int2 ip = int2(p.xy);
    int2 sz = int2(viewport_sizes.zw);
    float3 c  = smaa_load(ip, sz);
    float3 cl = smaa_load(ip + int2(-1, 0), sz);
    float3 ct = smaa_load(ip + int2(0, -1), sz);
    float L = smaa_luma3(c), Ll = smaa_luma3(cl), Lt = smaa_luma3(ct);
    float2 dl = abs(float2(L - Ll, L - Lt));
    /* Luma alone misses colour-only edges (a warm rim light on a dark
     * model). Half the chroma delta keeps shading noise out. */
    float2 dc = 0.5 * abs(float2(
        max(abs(c.r - cl.r), max(abs(c.g - cl.g), abs(c.b - cl.b))),
        max(abs(c.r - ct.r), max(abs(c.g - ct.g), abs(c.b - ct.b)))));
    float2 delta = max(dl, dc);
    float2 edges = step(SMAA_EDGE_THRESHOLD, delta);
    if (dot(edges, float2(1.0, 1.0)) == 0.0) return float4(0.0, 0.0, 0.0, 1.0);
    float3 cr = smaa_load(ip + int2(1, 0), sz);
    float3 cb = smaa_load(ip + int2(0, 1), sz);
    float3 cl2 = smaa_load(ip + int2(-2, 0), sz);
    float3 ct2 = smaa_load(ip + int2(0, -2), sz);
    float max_delta = max(max(delta.x, delta.y),
        max(max(abs(L - smaa_luma3(cr)), abs(L - smaa_luma3(cb))),
            max(abs(Ll - smaa_luma3(cl2)), abs(Lt - smaa_luma3(ct2)))));
    edges *= step(max_delta, 2.0 * delta);
    return float4(edges, 0.0, 1.0);
}
float4 smaa_weight_main(float4 p : SV_Position) : SV_Target {
    int2 ip = int2(p.xy);
    int2 sz = int2(viewport_sizes.zw);
    float w_top = smaa_horiz_weight(ip, sz, true);
    float w_bot = smaa_horiz_weight(ip + int2(0, 1), sz, false);
    float w_left = smaa_vert_weight(ip, sz, true);
    float w_right = smaa_vert_weight(ip + int2(1, 0), sz, false);
    return float4(w_top, w_bot, w_left, w_right);
}
float4 smaa_blend_main(float4 p : SV_Position) : SV_Target {
    /* record_scene_aa renders into the 16:9 internal scene target at
     * {0, 0, input_width, input_height} (viewport_sizes.zw), never the
     * letterboxed swapchain rect. Using fitted_uv() here shifted/clipped
     * the 3D scene on 21:9 monitors and mismatched display resolutions. */
    float2 size = float2(viewport_sizes.zw);
    float2 uv = p.xy / size;
    int2 ip = clamp(int2(p.xy), int2(0, 0), int2(viewport_sizes.zw) - 1);
    float4 w = aux_texture.Load(int3(ip, 0));
    if (dot(w, float4(1.0, 1.0, 1.0, 1.0)) < 1e-5)
        return float4(apply_dither(apply_grade(input_color.SampleLevel(clamp_sampler, uv, 0).rgb), p.xy), 1.0);
    float2 texel = 1.0 / float2(viewport_sizes.zw);
    float2 offset = float2(0.0, 0.0);
    if (max(w.r, w.g) > max(w.b, w.a))
        offset.y = (w.r > w.g ? -w.r : w.g) * texel.y;
    else
        offset.x = (w.b > w.a ? -w.b : w.a) * texel.x;
    return float4(apply_dither(apply_grade(input_color.SampleLevel(clamp_sampler, uv + offset, 0).rgb), p.xy), 1.0);
}
float4 smaa_scene_blend_main(float4 p : SV_Position) : SV_Target {
    int2 sz = int2(viewport_sizes.zw);
    float2 uv = p.xy / float2(sz);
    int2 ip = min(int2(p.xy), sz - 1);
    float4 w = aux_texture.Load(int3(ip, 0));
    if (dot(w, float4(1.0, 1.0, 1.0, 1.0)) < 1e-5)
        return input_color.Load(int3(ip, 0));
    float2 texel = 1.0 / float2(sz);
    float2 offset = float2(0.0, 0.0);
    if (max(w.r, w.g) > max(w.b, w.a))
        offset.y = (w.r > w.g ? -w.r : w.g) * texel.y;
    else
        offset.x = (w.b > w.a ? -w.b : w.a) * texel.x;
    return float4(input_color.SampleLevel(clamp_sampler, uv + offset, 0).rgb, 1.0);
}
// Screen-space weather, evaluated once on the guest scene, before the HUD.
// Use height units for round droplets and grains at every raster size.
float2 arena_hash(float2 cell) {
    float3 h = frac(cell.xyx * float3(0.1031, 0.1030, 0.0973));
    h += dot(h, h.yzx + 33.33);
    return frac((h.xx + h.yz) * h.zy);
}

float4 arena_scene(float2 uv, bool aa) {
    float2 size = float2(viewport_sizes.zw);
    float2 aspect = float2(size.x / size.y, 1);
    float2 p = (uv - 0.5) * aspect;
    float t = float(post.z) / 30.0;
    float fade = smoothstep(0.0, 0.45, t);
    float2 bend = 0;
    float3 light = 0;
    float shade = 0;
    float edge = smoothstep(0.09, 0.51, length(uv - 0.5));

    [branch] if (post.y == 1) {
        // Pyrus: rising ribbons of hot air, strongest above the ground.
        float phase = t * 1.13 + p.x * 1.5;
        float wave = 0.28 + 0.72 * pow(saturate(0.5 + 0.5 * sin(phase)), 3.0);
        float heat = wave * smoothstep(-0.42, 0.35, p.y) * (0.35 + 0.65 * edge);
        float curl = sin(p.x * 19 + p.y * 9 + t * 2.1);
        bend = heat * float2(0.0045 * sin(p.y * 63 + 2.6 * curl + t * 5.5),
                             0.0022 * sin(p.x * 51 + p.y * 25 + t * 4.7 + curl));
        light = heat * float3(0.039, 0.014, 0.002);
    } else if (post.y == 2) {
        // Aquos: staggered impacts, convex refraction and a falling meniscus.
        [unroll] for (int layer = 0; layer < 2; ++layer) {
            float scale = layer == 0 ? 3.6 : 7.7;
            float2 grid = p * scale + float2(28.3, 11.7) * (layer + 1);
            float2 cell = floor(grid);
            float clock = t * 0.26 + arena_hash(cell).x;
            float2 seed = arena_hash(cell + floor(clock) * 17.71);
            float age = frac(clock);
            float burst = step(0.55, seed.x);
            float life = smoothstep(0.0, 0.012, age) * (1 - smoothstep(0.32, 0.54, age));
            float2 hit = frac(grid) - (float2(0.29, 0.22) + seed * float2(0.42, 0.21));
            float fall = pow(saturate((age - 0.055) * 2.0), 1.65) * 0.41;
            float2 q = hit - float2(0, fall);
            q.x += 0.014 * sin(hit.y * 27 + seed.y * 18) * smoothstep(0, 0.08, hit.y);
            q.y *= 1.0 - age * 0.48;
            float radius = (0.052 + seed.x * 0.093) * (1 + 0.32 * exp(-age * 30));
            radius *= 1 - burst * 0.57 * smoothstep(0.012, 0.07, age);
            float2 n = q / radius;
            float r = length(n);
            float mask = life * smoothstep(0.05, 0.26, length(p)) * step(0.48, seed.y);
            // A spreading impact ring breaks into beads, then drains down the glass.
            float impact = saturate(age * 12);
            float ring = (1 - smoothstep(0.003, 0.023, abs(length(hit) - 0.05 - 0.19 * impact)))
                         * mask * (1 - impact);
            bend += hit * ring * 0.35 / scale;
            light += ring * float3(0.31, 0.41, 0.47);
            if (layer == 0 && burst > 0 && mask > 0) {
                [unroll] for (int k = 0; k < 4; ++k) {
                    float angle = seed.y * 8 + k * 1.57;
                    float2 bead = hit - float2(cos(angle), sin(angle)) * (0.07 + 0.14 * impact);
                    bead.y -= age * age * (1.3 + k * 0.55);
                    float drop = mask * (1 - smoothstep(0.11, 0.25, age))
                               * (1 - smoothstep(0.012, 0.028, length(bead)));
                    bend -= bead * drop * 0.18;
                    shade += drop * 0.34;
                    light += drop * saturate(0.36 - bead.y * 27) * float3(0.6, 0.8, 1);
                }
            }
            float trail = mask * burst * smoothstep(0, 0.035, hit.y)
                        * smoothstep(0, 0.03, fall - hit.y);
            float stream = trail * (1 - smoothstep(0.009, 0.026, abs(q.x)));
            bend.x -= stream * q.x / scale;
            shade += stream * 0.22;
            light += stream * saturate(0.35 - 24 * q.x) * float3(0.28, 0.39, 0.47);
            float lens = mask * (1 - smoothstep(0.88, 1.0, r));
            float rim = mask * (1 - smoothstep(0.02, 0.13, abs(r - 0.89)));
            float glint = 1 - smoothstep(0.045, 0.22, length(n + float2(0.32, 0.55)));
            bend -= q / scale * (0.55 * lens + 0.32 * rim);
            shade += 0.12 * lens + 0.22 * rim;
            light += float3(0.74, 0.93, 1.0) *
                     (lens * (0.06 + 0.52 * glint) + rim * saturate(-n.y) * 0.46);
        }
    } else if (post.y == 3) {
        // Ventus: curved, tapered streaks in successive gusts.
        float gust = pow(saturate(0.5 + 0.5 * sin(1.62 * t - 1.1 * p.x)), 3.0);
        float wind = p.y + p.x * 0.18 + 0.042 * sin(4 * p.x - t * 3.1 + p.y * 5);
        float streaks = 0;
        [unroll] for (int i = 0; i < 2; ++i) {
            float2 g = float2(p.x * 1.38 - t * (2.2 + 0.45 * i), wind * (12 + 7 * i) + 3.1 * i);
            float2 seed = arena_hash(floor(g));
            float2 q = frac(g) - float2(0.5, 0.18 + seed.y * 0.64);
            float taper = saturate(1 - abs(q.x) * 2.2);
            streaks += taper * (1 - smoothstep(0.0, 0.016 + 0.063 * seed.x, abs(q.y)));
        }
        float strength = gust * (0.35 + edge * 0.65);
        bend.y = 0.0023 * strength * sin(wind * 52 - t * 5);
        light = float3(0.68, 1.0, 0.91) * strength * (0.035 + 0.32 * streaks);
    } else if (post.y == 4) {
        // Subterra: wind-borne grit in three depth planes.
        float dust = smoothstep(-0.4, 0.8, sin(t * 1.37 - p.x * 2.8));
        float density = dust * (0.24 + 0.76 * edge);
        [unroll] for (int j = 0; j < 3; ++j) {
            float2 g = (p + float2(-0.15, 0.085) * t * (1 + j * 0.42)) * (22 - j * 6);
            g.y += 0.24 * sin(g.x * 0.55 + t * 1.6);
            float2 seed = arena_hash(floor(g));
            float2 q = frac(g) - 0.15 - 0.7 * seed;
            float r = max(abs(q.x + q.y * 0.36), abs(q.y * 1.4 - q.x * 0.23));
            float grain = density * step(0.76, seed.x) * (1 - smoothstep(0.012, 0.045 + 0.04 * seed.y, r));
            shade += grain * 0.78;
            light += float3(0.65, 0.39, 0.14) * grain * (0.32 + 0.68 * seed.y);
        }
        float veil = density * smoothstep(0.0, 0.5, p.y);
        shade += veil * 0.15;
        light += veil * float3(0.13, 0.08, 0.035);
    } else if (post.y == 5) {
        // Haos: stagger small golden glints away from the reticle.
        float2 grid = p * 3.4 + 8.5;
        float2 cell = floor(grid);
        float clock = t * 0.36 + arena_hash(cell).x;
        float2 seed = arena_hash(cell + floor(clock) * 9.73);
        float pulse = smoothstep(0, 0.09, frac(clock)) * (1 - smoothstep(0.09, 0.34, frac(clock)));
        float2 d = abs(frac(grid) - (0.32 + 0.36 * seed) + float2(0, 0.15 * (frac(clock) - 0.15)));
        float halo = exp(-dot(d, d) * 66);
        float rays = exp(-d.x * 9 - d.y * 125) + exp(-d.y * 14 - d.x * 90);
        light = float3(1, 0.91, 0.59) * pulse * smoothstep(0.12, 0.31, length(p))
              * (0.24 * halo + 1.55 * rays);
    } else if (post.y == 6) {
        // Keep the peripheral shadow while a circular aperture closes and reopens.
        float close = 0.5 - 0.5 * cos(t * 0.78539816);
        // Leave room for the player below and left of the aiming reticle.
        float radius = lerp(0.93, 0.35, close);
        float aperture = smoothstep(radius - 0.045, radius + 0.095,
                                    length(p - float2(-0.11, 0.105)));
        float vignette = smoothstep(0.38, 1.24, length(uv * 2 - 1));
        shade = lerp(0.46 * vignette, 0.985, aperture * close);
        light = shade * float3(0.055, 0.012, 0.093) * (1 - close * 0.9);
    }

    float2 sample_uv = uv + fade * bend / aspect;
    if (aa) {
        int2 ip = clamp(int2(sample_uv * size), 0, int2(size) - 1);
        float4 w = aux_texture.Load(int3(ip, 0));
        if (max(w.r, w.g) > max(w.b, w.a))
            sample_uv.y += (w.r > w.g ? -w.r : w.g) / size.y;
        else
            sample_uv.x += (w.b > w.a ? -w.b : w.a) / size.x;
    }
    float4 scene = input_color.SampleLevel(clamp_sampler, sample_uv, 0);
    return float4(scene.rgb * (1 - fade * saturate(shade)) + fade * light, scene.a);
}
float4 arena_smaa_main(float4 p : SV_Position) : SV_Target {
    return arena_scene(p.xy / float2(viewport_sizes.zw), true);
}
float4 arena_main(float4 p : SV_Position) : SV_Target {
    return arena_scene(p.xy / float2(viewport_sizes.zw), false);
}
float4 copy_main(float4 p : SV_Position) : SV_Target {
    float2 uv = fitted_uv(p.xy);
    return float4(apply_dither(apply_grade(input_color.SampleLevel(clamp_sampler, uv, 0).rgb), p.xy), 1.0);
}
