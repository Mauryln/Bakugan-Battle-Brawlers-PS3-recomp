#pragma once

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <mutex>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

namespace bakugan {

enum class PortraitStyle {
    ManionAquos,
    ManionDarkus,
    TerrorclawVentus,
    ManionAquosFromSubterra,
    ManionDarkusFromSubterra,
};

struct PortraitPack3 {
    static constexpr std::array<size_t, 3> kExpectedSizes = {18496u, 68400u, 24480u};
    std::array<std::vector<uint8_t>, 3> pixels;
    bool ready = false;
};

struct PortraitPatchCache {
    PortraitPack3 manion_aquos;
    PortraitPack3 manion_darkus;
    PortraitPack3 terrorclaw_ventus;
    static constexpr size_t kMaxSpecies = 96u;
    std::array<PortraitPack3, kMaxSpecies> species_base;
    std::array<uint8_t, kMaxSpecies> species_base_attr = [] {
        std::array<uint8_t, kMaxSpecies> a{};
        a.fill(0xFFu);
        return a;
    }();
    size_t species_loaded = 0;
};

namespace portrait_detail {

/* Diagnostic only: BAKUGAN_MODEL_TRACE=1 logs which 3D textures are recolored,
 * skipped by the idempotency set, or left untouched for each model bank. */
inline bool model_trace_enabled()
{
    static const bool enabled = std::getenv("BAKUGAN_MODEL_TRACE") != nullptr;
    return enabled;
}

inline uint32_t read_be32(const uint8_t* p)
{
    return (static_cast<uint32_t>(p[0]) << 24) |
           (static_cast<uint32_t>(p[1]) << 16) |
           (static_cast<uint32_t>(p[2]) << 8) |
           static_cast<uint32_t>(p[3]);
}

inline uint32_t read_le32(const uint8_t* p)
{
    return static_cast<uint32_t>(p[0]) |
           (static_cast<uint32_t>(p[1]) << 8) |
           (static_cast<uint32_t>(p[2]) << 16) |
           (static_cast<uint32_t>(p[3]) << 24);
}

inline void write_le32(uint8_t* p, uint32_t v)
{
    p[0] = static_cast<uint8_t>(v & 0xFFu);
    p[1] = static_cast<uint8_t>((v >> 8) & 0xFFu);
    p[2] = static_cast<uint8_t>((v >> 16) & 0xFFu);
    p[3] = static_cast<uint8_t>((v >> 24) & 0xFFu);
}

inline uint16_t read_le16(const uint8_t* p)
{
    return static_cast<uint16_t>(p[0]) | (static_cast<uint16_t>(p[1]) << 8);
}

inline void write_le16(uint8_t* p, uint16_t v)
{
    p[0] = static_cast<uint8_t>(v & 0xFFu);
    p[1] = static_cast<uint8_t>((v >> 8) & 0xFFu);
}

inline uint64_t fnv1a64(const uint8_t* data, size_t len)
{
    uint64_t h = 0xCBF29CE484222325ULL;
    for (size_t i = 0; i < len; ++i) {
        h ^= data[i];
        h *= 0x100000001B3ULL;
    }
    return h;
}

inline float clamp01(float x)
{
    return x < 0.0f ? 0.0f : (x > 1.0f ? 1.0f : x);
}

inline float smoothstep(float edge0, float edge1, float x)
{
    const float t = clamp01((x - edge0) / (edge1 - edge0));
    return t * t * (3.0f - 2.0f * t);
}

inline void rgb_to_hsv(float r, float g, float b, float& h_deg, float& s, float& v)
{
    const float mx = std::max({r, g, b});
    const float mn = std::min({r, g, b});
    const float d = mx - mn;
    v = mx;
    s = (mx > 1e-6f) ? (d / mx) : 0.0f;
    if (d <= 1e-6f) {
        h_deg = 0.0f;
        return;
    }
    float h = 0.0f;
    if (mx == r)
        h = std::fmod((g - b) / d, 6.0f);
    else if (mx == g)
        h = ((b - r) / d) + 2.0f;
    else
        h = ((r - g) / d) + 4.0f;
    h_deg = h * 60.0f;
    if (h_deg < 0.0f)
        h_deg += 360.0f;
}

inline void hsv_to_rgb(float h_deg, float s, float v, float& r, float& g, float& b)
{
    float h = std::fmod(h_deg, 360.0f);
    if (h < 0.0f)
        h += 360.0f;
    const float c = v * s;
    const float x = c * (1.0f - std::fabs(std::fmod(h / 60.0f, 2.0f) - 1.0f));
    const float m = v - c;
    float r1 = 0.0f, g1 = 0.0f, b1 = 0.0f;
    if (h < 60.0f)       { r1 = c; g1 = x; b1 = 0; }
    else if (h < 120.0f) { r1 = x; g1 = c; b1 = 0; }
    else if (h < 180.0f) { r1 = 0; g1 = c; b1 = x; }
    else if (h < 240.0f) { r1 = 0; g1 = x; b1 = c; }
    else if (h < 300.0f) { r1 = x; g1 = 0; b1 = c; }
    else                 { r1 = c; g1 = 0; b1 = x; }
    r = r1 + m;
    g = g1 + m;
    b = b1 + m;
}

inline uint16_t map_rgb565(uint16_t c565, PortraitStyle style)
{
    float r = static_cast<float>((c565 >> 11) & 31u) / 31.0f;
    float g = static_cast<float>((c565 >> 5) & 63u) / 63.0f;
    float b = static_cast<float>(c565 & 31u) / 31.0f;
    float h_deg = 0.0f, s = 0.0f, v = 0.0f;
    rgb_to_hsv(r, g, b, h_deg, s, v);

    /* Preserve dark ink outlines untouched. */
    if (v < 0.07f)
        return c565;

    switch (style) {
    case PortraitStyle::ManionAquos:
        /* Source: Manion Ventus (56_WI) greens/mint -> Aquos royal blue / ice cyan. */
        if (s >= 0.06f && h_deg >= 55.0f && h_deg <= 205.0f) {
            const float t = smoothstep(75.0f, 165.0f, h_deg);
            const float nh = 198.0f + t * 22.0f;
            const float ns = clamp01(s * (1.16f + 0.14f * t));
            const float nv = clamp01(v * (0.98f + 0.04f * t));
            hsv_to_rgb(nh, ns, nv, r, g, b);
        } else if (s >= 0.12f && (h_deg < 45.0f || h_deg >= 325.0f)) {
            const float nh = (v > 0.55f) ? 46.0f : 192.0f;
            hsv_to_rgb(nh, clamp01(s * 0.95f), v, r, g, b);
        } else {
            r = clamp01(r * 0.94f);
            g = clamp01(g * 0.98f);
            b = clamp01(b * 1.03f);
        }
        break;

    case PortraitStyle::ManionDarkus:
        /* Source: Manion Ventus (56_WI) -> Darkus charcoal + violet/magenta. */
        if (s >= 0.06f && h_deg >= 55.0f && h_deg <= 205.0f) {
            const float is_bright = smoothstep(0.42f, 0.78f, v);
            const float is_teal = smoothstep(130.0f, 175.0f, h_deg);
            const float nh = 270.0f + is_bright * 8.0f + is_teal * 24.0f;
            const float ns = clamp01(s * (0.35f + 0.55f * is_bright + 0.25f * is_teal));
            const float nv = clamp01(v * (0.38f + 0.26f * is_bright + 0.12f * is_teal));
            hsv_to_rgb(nh, ns, nv, r, g, b);
        } else if (s >= 0.12f && (h_deg < 45.0f || h_deg >= 325.0f)) {
            hsv_to_rgb(312.0f, clamp01(std::max(s, 0.70f)), clamp01(v * 0.95f), r, g, b);
        } else {
            const float nv = clamp01(v * 0.46f);
            r = clamp01(nv * 0.95f);
            g = clamp01(nv * 0.86f);
            b = clamp01(nv * 1.06f);
        }
        break;

    case PortraitStyle::TerrorclawVentus:
        /* Source: Terrorclaw Aquos (50_WA) blues/cyan -> Ventus emerald/mint, keeping amber eyes. */
        if (s >= 0.08f && h_deg >= 155.0f && h_deg <= 265.0f) {
            const float t = smoothstep(185.0f, 225.0f, h_deg);
            const float nh = 122.0f + t * 38.0f;
            const float ns = clamp01(s * (0.94f - 0.06f * t));
            const float nv = clamp01(v * (1.02f - 0.10f * t));
            hsv_to_rgb(nh, ns, nv, r, g, b);
        }
        break;

    case PortraitStyle::ManionAquosFromSubterra:
        /* Source: Manion Subterra 3D sphere (56_Manion_P_A_WA) -> Aquos cobalt blue + gold crest. */
        if (s >= 0.08f) {
            if (h_deg >= 90.0f && h_deg <= 165.0f) {
                /* Preserve green eye detail. */
            } else if (h_deg >= 46.0f && h_deg < 90.0f && v > 0.45f) {
                hsv_to_rgb(46.0f, clamp01(s * 0.95f), clamp01(v * 1.04f), r, g, b);
            } else if (h_deg < 55.0f || h_deg >= 340.0f) {
                const float is_hi = smoothstep(0.42f, 0.82f, v);
                const float nh = 222.0f - is_hi * 20.0f;
                const float ns = clamp01(std::max(s * 1.18f, 0.55f * is_hi));
                const float nv = clamp01(v * (1.28f + 0.12f * is_hi));
                hsv_to_rgb(nh, ns, nv, r, g, b);
            }
        }
        break;

    case PortraitStyle::ManionDarkusFromSubterra:
        /* Source: Manion Subterra 3D sphere/battle -> Darkus charcoal + violet/magenta, keeping green eyes. */
        if (s >= 0.06f) {
            if (h_deg >= 90.0f && h_deg <= 165.0f) {
                /* Keep bright green eyes. */
            } else if (h_deg < 70.0f || h_deg >= 335.0f) {
                const float is_bright = smoothstep(0.45f, 0.82f, v);
                const float is_vivid = smoothstep(0.35f, 0.72f, s);
                const float nh = 272.0f + is_vivid * 26.0f;
                const float ns = clamp01(s * (0.35f + 0.50f * is_vivid + 0.15f * is_bright));
                const float nv = clamp01(v * (0.40f + 0.24f * is_bright + 0.14f * is_vivid));
                hsv_to_rgb(nh, ns, nv, r, g, b);
            }
        } else {
            const float nv = clamp01(v * 0.46f);
            r = clamp01(nv * 0.95f);
            g = clamp01(nv * 0.86f);
            b = clamp01(nv * 1.06f);
        }
        break;
    }

    const uint16_t ri = static_cast<uint16_t>(clamp01(r) * 31.0f + 0.5f);
    const uint16_t gi = static_cast<uint16_t>(clamp01(g) * 63.0f + 0.5f);
    const uint16_t bi = static_cast<uint16_t>(clamp01(b) * 31.0f + 0.5f);
    return static_cast<uint16_t>((ri << 11) | (gi << 5) | bi);
}

/* Universal (src_attr -> dst_attr) color remapper for 2D portraits and 3D models.
 * Tuned against native 6-attribute textures (41_Saurus_FI..WI, 00_Dragonoid_FI,
 * 04_Tigrerra_LI, 13_Hydranoid_DA) so recolored Bakugan match native attribute
 * materials, preserve golden/metallic horns & eyes, and keep smooth shadows.
 * Attributes: 0=Pyrus(FI), 1=Aquos(WA), 2=Subterra(EA), 3=Haos(LI), 4=Darkus(DA), 5=Ventus(WI). */
inline uint16_t map_rgb565_attr(uint16_t c565, uint32_t src_attr, uint32_t dst_attr,
                                bool gold_as_accent = false)
{
    if (src_attr == dst_attr || src_attr >= 6u || dst_attr >= 6u)
        return c565;

    const float orig_r = static_cast<float>((c565 >> 11) & 31u) / 31.0f;
    const float orig_g = static_cast<float>((c565 >> 5) & 63u) / 63.0f;
    const float orig_b = static_cast<float>(c565 & 31u) / 31.0f;
    float r = orig_r, g = orig_g, b = orig_b;
    float h_deg = 0.0f, s = 0.0f, v = 0.0f;
    rgb_to_hsv(r, g, b, h_deg, s, v);

    /* Preserve deep cel-shading ink outlines with a smooth ramp (avoids harsh shadow banding).
     * Darkus sources have shaded charcoal armor down to V~0.06, so keep their ink cutoff lower. */
    const float ink_lo = (src_attr == 4u) ? 0.015f : 0.04f;
    const float ink_hi = (src_attr == 4u) ? 0.055f : 0.13f;
    if (v <= ink_lo)
        return c565;
    const float ink_blend = smoothstep(ink_lo, ink_hi, v);

    /* Preserve bright emerald-green eyes on non-Ventus sources (e.g. Dragonoid, Manion, Vladitor, Gorem).
     * Keep the cutoff at 108 deg so Gorem/Hammer Gorem olive shoulders (70..100 deg) still recolor. */
    if (src_attr != 5u && s >= 0.42f && h_deg >= 108.0f && h_deg <= 155.0f && v >= 0.25f)
        return c565;

    bool is_primary = false;
    bool is_gold_detail = false;
    bool is_accent = false;

    switch (src_attr) {
    case 0u: /* Pyrus: crimson shell (H<20 or H>=335), golden horn/trim (20<=H<=66) */
        if (s >= 0.16f && (h_deg < 20.0f || h_deg >= 332.0f))
            is_primary = true;
        else if (s >= 0.28f && h_deg >= 20.0f && h_deg <= 66.0f && v >= 0.25f)
            is_gold_detail = true;
        break;
    case 1u: /* Aquos: cobalt/cyan/purple-indigo shell (155..315, covers Preyas body), golden trim (22..66) */
        if (s >= 0.14f && h_deg >= 155.0f && h_deg <= 315.0f)
            is_primary = true;
        else if (s >= 0.28f && h_deg >= 22.0f && h_deg <= 66.0f && v >= 0.28f)
            is_gold_detail = true;
        else if (s >= 0.24f && (h_deg < 22.0f || h_deg >= 320.0f))
            is_accent = true;
        break;
    case 2u: /* Subterra: ochre/bronze/olive-stone armor (<108 or >=338), narrow bright gold trim (40..56) */
        if (s >= 0.54f && h_deg >= 40.0f && h_deg <= 56.0f && v >= 0.72f)
            is_gold_detail = true;
        else if (s >= 0.12f && (h_deg < 108.0f || h_deg >= 338.0f))
            is_primary = true;
        break;
    case 3u: /* Haos: pearl-white/silver/pale-blue body, golden trim, crimson/purple accents (Tigrerra/Tentaclear) */
        if (s >= 0.26f && h_deg >= 30.0f && h_deg <= 68.0f && v >= 0.28f)
            is_gold_detail = true;
        else if (s >= 0.28f && (h_deg >= 285.0f || h_deg < 28.0f))
            is_accent = true;
        else
            is_primary = true;
        break;
    case 4u: /* Darkus: charcoal + blue-indigo-purple body (Hydranoid/Dual Hydranoid/Vladitor), magenta/crimson accents, gold details */
        if (s >= 0.30f && h_deg >= 32.0f && h_deg <= 66.0f && v >= 0.28f)
            is_gold_detail = true;
        else if (s >= 0.30f && (h_deg >= 305.0f || h_deg < 20.0f) && v >= 0.18f)
            is_accent = true;
        else
            is_primary = true;
        break;
    case 5u: /* Ventus: emerald/teal shell (72..204), golden/warm details (22..68) */
        if (s >= 0.12f && h_deg >= 72.0f && h_deg <= 204.0f)
            is_primary = true;
        else if (s >= 0.28f && h_deg >= 22.0f && h_deg <= 68.0f && v >= 0.28f)
            is_gold_detail = true;
        else if (s >= 0.24f && (h_deg < 22.0f || h_deg >= 325.0f))
            is_accent = true;
        break;
    default:
        break;
    }

    /* Keep golden/metallic details (Dragonoid's horn, claws, crests, trims) golden! */
    if (is_gold_detail) {
        if (!gold_as_accent)
            return c565;
        is_gold_detail = false;
        is_accent = true;
    }

    /* Smooth continuous luminance normalization anchored at 0 (no shadow step or clipping).
     * Works for both dark spheres (V~0.14) and brighter battle monsters (V~0.30..0.85). */
    float lv = v;
    if (src_attr == 4u && dst_attr != 4u)
        lv = clamp01(0.14f * smoothstep(0.015f, 0.08f, v) + std::pow(v, 0.62f) * 0.86f);
    else if (src_attr == 3u && dst_attr != 3u)
        lv = clamp01(std::pow(v, 1.08f) * 0.94f);

    const float ls = (src_attr == 3u || src_attr == 4u)
                         ? clamp01(0.62f + 0.20f * smoothstep(0.16f, 0.75f, lv))
                         : clamp01(std::max(s, 0.56f));

    if (is_primary) {
        const float hi = smoothstep(0.38f, 0.86f, lv);
        switch (dst_attr) {
        case 0u: /* Native Pyrus: rich crimson red (H~358..8, S~0.80, V~0.62) */
            hsv_to_rgb(358.0f + 10.0f * hi, clamp01(ls * 1.06f), clamp01(lv * 0.94f), r, g, b);
            break;
        case 1u: /* Native Aquos: deep cobalt/sapphire blue -> cyan highlight (H~216..196) */
            hsv_to_rgb(216.0f - 20.0f * hi, clamp01(ls * 1.15f), clamp01(lv * 0.92f), r, g, b);
            break;
        case 2u: /* Native Subterra: earthy terracotta/ochre bronze (H~27..35, S~0.64) */
            hsv_to_rgb(27.0f + 8.0f * hi, clamp01(ls * 0.78f), clamp01(lv * 0.96f), r, g, b);
            break;
        case 3u: /* Native Haos: cool pearl-silver (H~202, S~0.15) with smooth shadow curve */
        {
            const float haos_v = clamp01(std::pow(lv, 0.62f) * 0.86f);
            const float haos_s = clamp01(0.18f - 0.06f * hi);
            hsv_to_rgb(202.0f, haos_s, haos_v, r, g, b);
            break;
        }
        case 4u: /* Native Darkus: jet-black charcoal shell + royal purple specular ridges */
        {
            const float ridge = smoothstep(0.62f, 0.92f, lv);
            const float nh = 264.0f + 14.0f * ridge;
            const float ns = clamp01(0.14f + 0.44f * ridge);
            const float nv = clamp01(lv * 0.30f + 0.32f * ridge);
            hsv_to_rgb(nh, ns, nv, r, g, b);
            break;
        }
        case 5u: /* Native Ventus: emerald/teal-green -> seafoam highlight (H~152..178) */
            hsv_to_rgb(150.0f + 26.0f * hi, clamp01(ls * 0.96f), clamp01(lv * 0.94f), r, g, b);
            break;
        }
    } else if (is_accent) {
        switch (dst_attr) {
        case 0u: /* Pyrus warm orange-gold */
            hsv_to_rgb(32.0f, clamp01(std::max(s, 0.74f)), clamp01(lv * 1.02f), r, g, b);
            break;
        case 1u: /* Aquos bright aqua/cyan */
            hsv_to_rgb(183.0f, clamp01(std::max(s, 0.78f)), clamp01(lv * 1.02f), r, g, b);
            break;
        case 2u: /* Subterra warm tan/gold */
            hsv_to_rgb(38.0f, clamp01(std::max(s, 0.62f)), clamp01(lv * 1.00f), r, g, b);
            break;
        case 3u: /* Haos bright gold */
            hsv_to_rgb(50.0f, clamp01(std::max(s, 0.68f)), clamp01(std::pow(lv, 0.70f) * 0.88f), r, g, b);
            break;
        case 4u: /* Darkus royal violet-purple */
            hsv_to_rgb(268.0f, clamp01(std::max(s, 0.58f)), clamp01(0.28f + lv * 0.52f), r, g, b);
            break;
        case 5u: /* Ventus bright mint-teal */
            hsv_to_rgb(176.0f, clamp01(std::max(s, 0.66f)), clamp01(lv * 1.02f), r, g, b);
            break;
        }
    } else {
        /* Subtle neutral harmonization (keeps dark shadows smooth in Haos and trims dark in Darkus). */
        if (dst_attr == 4u && s < 0.25f) {
            const float nv = clamp01(v * 0.36f);
            r = clamp01(nv * 0.94f);
            g = clamp01(nv * 0.88f);
            b = clamp01(nv * 1.06f);
        } else if (dst_attr == 3u && s < 0.25f) {
            const float nv = clamp01(std::pow(lv, 0.68f) * 0.86f);
            r = clamp01(nv * 0.95f);
            g = clamp01(nv * 0.98f);
            b = clamp01(nv * 1.02f);
        }
    }

    r = orig_r + (r - orig_r) * ink_blend;
    g = orig_g + (g - orig_g) * ink_blend;
    b = orig_b + (b - orig_b) * ink_blend;

    const uint16_t ri = static_cast<uint16_t>(clamp01(r) * 31.0f + 0.5f);
    const uint16_t gi = static_cast<uint16_t>(clamp01(g) * 63.0f + 0.5f);
    const uint16_t bi = static_cast<uint16_t>(clamp01(b) * 31.0f + 0.5f);
    return static_cast<uint16_t>((ri << 11) | (gi << 5) | bi);
}

/* Fortress only ships its native Pyrus bundle; for Darkus its golden wing
 * blades/trim must become Darkus violet instead of staying gold. */
inline uint16_t map_rgb565_fortress_darkus(uint16_t c565)
{
    return map_rgb565_attr(c565, 0u, 4u, true);
}

inline bool manion_sphere_wing_block(uint32_t block_index, size_t byte_len)
{
    if (byte_len < 524288u) // 1024x1024 DXT1 sphere level 0
        return false;
    size_t offset = 0;
    size_t level_bytes = 524288u;
    uint32_t grid = 256u;
    while (level_bytes >= 8u && grid >= 1u) {
        const size_t blocks = level_bytes / 8u;
        if (block_index < offset + blocks) {
            const uint32_t local = static_cast<uint32_t>(block_index - offset);
            const uint32_t bx = local % grid;
            const uint32_t by = local / grid;
            const float u = (static_cast<float>(bx) + 0.5f) / static_cast<float>(grid);
            const float v = (static_cast<float>(by) + 0.5f) / static_cast<float>(grid);
            return u >= 0.405f && u <= 0.635f && v >= 0.060f && v <= 0.385f;
        }
        offset += blocks;
        level_bytes /= 4u;
        grid /= 2u;
    }
    return false;
}

/* Manion's EA/Subterra texture has golden wing blades spanning shaded values
 * (hue ~44..64, e.g. h50 s70% v40..80) that the generic Subterra "bright gold"
 * rule only preserves at v>=0.72, leaving them half-recolored. Keep that whole
 * gold range intact only inside the wing blades' UV region, then delegate the
 * rest to the native attribute palette. */
inline uint16_t map_rgb565_manion_from_subterra(uint16_t c565, uint32_t dst_attr,
                                                bool allow_gold)
{
    if (dst_attr == 2u || dst_attr >= 6u)
        return c565;
    if (allow_gold) {
        float r = static_cast<float>((c565 >> 11) & 31u) / 31.0f;
        float g = static_cast<float>((c565 >> 5) & 63u) / 63.0f;
        float b = static_cast<float>(c565 & 31u) / 31.0f;
        float h_deg = 0.0f, s = 0.0f, v = 0.0f;
        rgb_to_hsv(r, g, b, h_deg, s, v);
        if (s >= 0.40f && h_deg >= 44.0f && h_deg <= 64.0f && v >= 0.30f) {
            if (dst_attr == 4u) {
                hsv_to_rgb(268.0f, clamp01(std::max(s, 0.58f)), clamp01(0.28f + v * 0.52f), r, g, b);
                const uint16_t ri = static_cast<uint16_t>(clamp01(r) * 31.0f + 0.5f);
                const uint16_t gi = static_cast<uint16_t>(clamp01(g) * 63.0f + 0.5f);
                const uint16_t bi = static_cast<uint16_t>(clamp01(b) * 31.0f + 0.5f);
                return static_cast<uint16_t>((ri << 11) | (gi << 5) | bi);
            }
            return c565;
        }
    }
    return map_rgb565_attr(c565, 2u, dst_attr);
}

inline const char* attr_code2(uint32_t attr)
{
    static constexpr const char* kCodes[6] = {"FI", "WA", "EA", "LI", "DA", "WI"};
    return attr < 6u ? kCodes[attr] : "??";
}

inline uint32_t parse_attr_code2(char c0, char c1)
{
    const char a = static_cast<char>(std::toupper(static_cast<unsigned char>(c0)));
    const char b = static_cast<char>(std::toupper(static_cast<unsigned char>(c1)));
    if (a == 'F' && b == 'I') return 0u;
    if (a == 'W' && b == 'A') return 1u;
    if (a == 'E' && b == 'A') return 2u;
    if (a == 'L' && b == 'I') return 3u;
    if (a == 'D' && b == 'A') return 4u;
    if (a == 'W' && b == 'I') return 5u;
    return 0xFFu;
}

/* Extracts attribute index from a 3D GTF name such as "00_Dragonoid_P_FI.gtf"
 * or truncated 31-char names like "65_Battle_Ax_Vladitor2_U_03_DA.". */
inline uint32_t parse_attr_from_gtf_name(const char* name)
{
    if (!name || !name[0])
        return 0xFFu;
    const size_t len = ::strnlen(name, 32u);
    size_t end = len;
    for (size_t i = len; i > 0; --i) {
        if (name[i - 1] == '.') {
            end = i - 1;
            break;
        }
    }
    if (end < 3u || name[end - 3u] != '_')
        return 0xFFu;
    return parse_attr_code2(name[end - 2u], name[end - 1u]);
}

/* Skips toon ramps (ramp_*) and normal maps (*_n_* / *_n.*), including DXT1 normal maps. */
inline bool is_non_diffuse_gtf_name(const char* name)
{
    if (!name || !name[0])
        return true;
    const size_t len = ::strnlen(name, 32u);
    char lower[33] = {};
    for (size_t i = 0; i < len; ++i)
        lower[i] = static_cast<char>(std::tolower(static_cast<unsigned char>(name[i])));
    if (std::strncmp(lower, "ramp", 4) == 0)
        return true;
    if (std::strstr(lower, "_n_") != nullptr || std::strstr(lower, "_n.") != nullptr)
        return true;
    return false;
}

/* Parses "baku1_XX_YY.gtf" (3-pack) or "baku1_XX_FI.gtf" (18-pack). */
inline bool parse_baku1_name(const char* name, uint32_t& out_sp, uint32_t& out_attr)
{
    if (!name || std::strncmp(name, "baku1_", 6) != 0)
        return false;
    if (!std::isdigit(static_cast<unsigned char>(name[6])) ||
        !std::isdigit(static_cast<unsigned char>(name[7])) ||
        name[8] != '_') {
        return false;
    }
    out_sp = static_cast<uint32_t>((name[6] - '0') * 10 + (name[7] - '0'));
    out_attr = parse_attr_code2(name[9], name[10]);
    return out_attr < 6u;
}

inline bool is_dummy_portrait_payload(const uint8_t* pixels, size_t len, size_t kind)
{
    /* Exact FNV-1a 64-bit hashes of BLES00758 "Dummy Data" baku1/baku2/baku3 DXT5 payloads.
     * Species 67..82 (PM_* player-owned partner Bakugan) use a second baku1 dummy hash. */
    static constexpr std::array<uint64_t, 3> kDummyHashes = {
        0x4840EEA08A425B26ULL,
        0xC5AB67D6AACA7A49ULL,
        0xD46AF4E2294C87CCULL,
    };
    static constexpr uint64_t kDummyBaku1PmHash = 0x1364EC13E77F2BD4ULL;
    if (kind >= 3 || len != PortraitPack3::kExpectedSizes[kind])
        return false;
    const uint64_t h = fnv1a64(pixels, len);
    if (h == kDummyHashes[kind])
        return true;
    return kind == 0u && h == kDummyBaku1PmHash;
}

struct ParGtfView {
    uint8_t* pixels = nullptr;
    size_t size = 0;
    uint8_t fmt = 0;
};

inline bool get_par_gtf(uint8_t* par, size_t par_size, uint32_t index, uint32_t count,
                        ParGtfView& out, uint8_t expected_fmt = 0xA8u)
{
    if (index >= count)
        return false;
    const size_t off_pos = 16u + static_cast<size_t>(index) * 4u;
    if (off_pos + 4u > par_size)
        return false;
    const uint32_t gtf_off = read_be32(par + off_pos);
    if (static_cast<size_t>(gtf_off) + 0x24u > par_size)
        return false;
    const uint32_t pix_off = read_be32(par + gtf_off + 0x10u);
    const uint32_t pix_sz = read_be32(par + gtf_off + 0x14u);
    const uint8_t fmt = par[gtf_off + 0x18u];
    /* 0xA8 = linear DXT5 (2D portraits); 0x86/0x87/0x88 = swizzled DXT1/DXT3/DXT5 (3D models). */
    const bool fmt_ok = (expected_fmt != 0u)
                            ? (fmt == expected_fmt)
                            : (fmt == 0x86u || fmt == 0x87u || fmt == 0x88u);
    if (!fmt_ok || pix_sz == 0)
        return false;
    const size_t abs_pix = static_cast<size_t>(gtf_off) + static_cast<size_t>(pix_off);
    if (abs_pix > par_size || static_cast<size_t>(pix_sz) > par_size - abs_pix)
        return false;
    out.pixels = par + abs_pix;
    out.size = pix_sz;
    out.fmt = fmt;
    return true;
}

inline bool extract_pack3_from_par(const uint8_t* par, size_t par_size, PortraitPack3& dst)
{
    if (par_size < 0x100u || std::memcmp(par, "PAR\x02", 4) != 0)
        return false;
    if (read_be32(par + 8u) != 3u)
        return false;
    for (size_t k = 0; k < 3; ++k) {
        ParGtfView v{};
        if (!get_par_gtf(const_cast<uint8_t*>(par), par_size, static_cast<uint32_t>(k), 3u, v))
            return false;
        if (v.size != PortraitPack3::kExpectedSizes[k])
            return false;
        dst.pixels[k].assign(v.pixels, v.pixels + v.size);
    }
    dst.ready = true;
    return true;
}

inline bool read_d00_entry(const std::vector<uint8_t>& paa, std::ifstream& arc,
                           const char* target_name, std::vector<uint8_t>& out)
{
    if (paa.size() < 0x20u || std::memcmp(paa.data(), "PAA\x00", 4) != 0)
        return false;
    const uint32_t count = read_be32(paa.data() + 8u);
    const uint32_t table_off = read_be32(paa.data() + 12u);
    if (static_cast<size_t>(table_off) + static_cast<size_t>(count) * 16u > paa.size())
        return false;

    uint64_t arc_off = 0x10ULL;
    for (uint32_t i = 0; i < count; ++i) {
        const uint8_t* ent = paa.data() + table_off + static_cast<size_t>(i) * 16u;
        const uint32_t name_off = read_be32(ent);
        const uint32_t sz = read_be32(ent + 4u);
        if (name_off < paa.size()) {
            const char* name = reinterpret_cast<const char*>(paa.data() + name_off);
            const size_t max_name = paa.size() - name_off;
            if (::strnlen(name, max_name) < max_name && std::strcmp(name, target_name) == 0) {
                arc.clear();
                arc.seekg(static_cast<std::streamoff>(arc_off), std::ios::beg);
                if (!arc)
                    return false;
                out.resize(sz);
                if (sz == 0)
                    return true;
                arc.read(reinterpret_cast<char*>(out.data()), static_cast<std::streamsize>(sz));
                return arc.gcount() == static_cast<std::streamsize>(sz);
            }
        }
        arc_off = (arc_off + static_cast<uint64_t>(sz) + 15ULL) & ~15ULL;
    }
    return false;
}

} // namespace portrait_detail

/* Recolors a linear DXT5 (BC3) buffer in place by remapping each 16-byte block's
 * RGB565 endpoints (bytes 8..11) while leaving alpha (0..7) and indices (12..15) intact. */
inline void recolor_dxt5_rgb565(uint8_t* blocks, size_t byte_len, PortraitStyle style)
{
    for (size_t p = 0; p + 16u <= byte_len; p += 16u) {
        const uint16_t c0 = portrait_detail::read_le16(blocks + p + 8u);
        const uint16_t c1 = portrait_detail::read_le16(blocks + p + 10u);
        portrait_detail::write_le16(blocks + p + 8u, portrait_detail::map_rgb565(c0, style));
        portrait_detail::write_le16(blocks + p + 10u, portrait_detail::map_rgb565(c1, style));
    }
}

/* Recolors a DXT1 (BC1) buffer (including all mip levels) in place, preserving each
 * block's 4-color (c0 > c1) vs 3-color+alpha (c0 <= c1) mode and index semantics. */
inline void recolor_dxt1_rgb565(uint8_t* blocks, size_t byte_len, PortraitStyle style)
{
    for (size_t p = 0; p + 8u <= byte_len; p += 8u) {
        const uint16_t c0 = portrait_detail::read_le16(blocks + p);
        const uint16_t c1 = portrait_detail::read_le16(blocks + p + 2u);
        uint32_t cbits = portrait_detail::read_le32(blocks + p + 4u);
        uint16_t nc0 = portrait_detail::map_rgb565(c0, style);
        uint16_t nc1 = portrait_detail::map_rgb565(c1, style);
        if (c0 > c1) {
            if (nc0 < nc1) {
                std::swap(nc0, nc1);
                cbits ^= 0x55555555u;
            } else if (nc0 == nc1) {
                if (nc0 < 0xFFFFu)
                    ++nc0;
                else if (nc1 > 0u)
                    --nc1;
            }
        } else if (nc0 > nc1) {
            std::swap(nc0, nc1);
            /* In 3-color mode only swap 0<->1; index 2 is symmetric and 3 is transparent. */
            uint32_t swapped = 0;
            for (unsigned k = 0; k < 32u; k += 2u) {
                uint32_t v = (cbits >> k) & 3u;
                if (v == 0u)
                    v = 1u;
                else if (v == 1u)
                    v = 0u;
                swapped |= (v << k);
            }
            cbits = swapped;
        }
        portrait_detail::write_le16(blocks + p, nc0);
        portrait_detail::write_le16(blocks + p + 2u, nc1);
        portrait_detail::write_le32(blocks + p + 4u, cbits);
    }
}

inline void recolor_pack3(PortraitPack3& pack, PortraitStyle style)
{
    if (!pack.ready)
        return;
    for (auto& buf : pack.pixels)
        recolor_dxt5_rgb565(buf.data(), buf.size(), style);
}

inline void recolor_dxt5_rgb565_attr(uint8_t* blocks, size_t byte_len,
                                     uint32_t src_attr, uint32_t dst_attr)
{
    if (src_attr == dst_attr || src_attr >= 6u || dst_attr >= 6u)
        return;
    for (size_t p = 0; p + 16u <= byte_len; p += 16u) {
        const uint16_t c0 = portrait_detail::read_le16(blocks + p + 8u);
        const uint16_t c1 = portrait_detail::read_le16(blocks + p + 10u);
        portrait_detail::write_le16(blocks + p + 8u, portrait_detail::map_rgb565_attr(c0, src_attr, dst_attr));
        portrait_detail::write_le16(blocks + p + 10u, portrait_detail::map_rgb565_attr(c1, src_attr, dst_attr));
    }
}

inline void recolor_dxt1_rgb565_manion_from_subterra(uint8_t* blocks, size_t byte_len,
                                                     uint32_t dst_attr)
{
    if (dst_attr == 2u || dst_attr >= 6u)
        return;
    for (size_t p = 0; p + 8u <= byte_len; p += 8u) {
        const uint16_t c0 = portrait_detail::read_le16(blocks + p);
        const uint16_t c1 = portrait_detail::read_le16(blocks + p + 2u);
        uint32_t cbits = portrait_detail::read_le32(blocks + p + 4u);
        const bool allow_gold = portrait_detail::manion_sphere_wing_block(static_cast<uint32_t>(p / 8u), byte_len);
        uint16_t nc0 = portrait_detail::map_rgb565_manion_from_subterra(c0, dst_attr, allow_gold);
        uint16_t nc1 = portrait_detail::map_rgb565_manion_from_subterra(c1, dst_attr, allow_gold);
        if (c0 > c1) {
            if (nc0 < nc1) {
                std::swap(nc0, nc1);
                cbits ^= 0x55555555u;
            } else if (nc0 == nc1) {
                if (nc0 < 0xFFFFu)
                    ++nc0;
                else if (nc1 > 0u)
                    --nc1;
            }
        } else if (nc0 > nc1) {
            std::swap(nc0, nc1);
            uint32_t swapped = 0;
            for (unsigned k = 0; k < 32u; k += 2u) {
                uint32_t v = (cbits >> k) & 3u;
                if (v == 0u)
                    v = 1u;
                else if (v == 1u)
                    v = 0u;
                swapped |= (v << k);
            }
            cbits = swapped;
        }
        portrait_detail::write_le16(blocks + p, nc0);
        portrait_detail::write_le16(blocks + p + 2u, nc1);
        portrait_detail::write_le32(blocks + p + 4u, cbits);
    }
}

inline void recolor_dxt1_rgb565_fortress_darkus(uint8_t* blocks, size_t byte_len)
{
    for (size_t p = 0; p + 8u <= byte_len; p += 8u) {
        const uint16_t c0 = portrait_detail::read_le16(blocks + p);
        const uint16_t c1 = portrait_detail::read_le16(blocks + p + 2u);
        uint32_t cbits = portrait_detail::read_le32(blocks + p + 4u);
        uint16_t nc0 = portrait_detail::map_rgb565_fortress_darkus(c0);
        uint16_t nc1 = portrait_detail::map_rgb565_fortress_darkus(c1);
        if (c0 > c1) {
            if (nc0 < nc1) {
                std::swap(nc0, nc1);
                cbits ^= 0x55555555u;
            } else if (nc0 == nc1) {
                if (nc0 < 0xFFFFu)
                    ++nc0;
                else if (nc1 > 0u)
                    --nc1;
            }
        } else if (nc0 > nc1) {
            std::swap(nc0, nc1);
            uint32_t swapped = 0;
            for (unsigned k = 0; k < 32u; k += 2u) {
                uint32_t v = (cbits >> k) & 3u;
                if (v == 0u)
                    v = 1u;
                else if (v == 1u)
                    v = 0u;
                swapped |= (v << k);
            }
            cbits = swapped;
        }
        portrait_detail::write_le16(blocks + p, nc0);
        portrait_detail::write_le16(blocks + p + 2u, nc1);
        portrait_detail::write_le32(blocks + p + 4u, cbits);
    }
}

inline void recolor_dxt5_rgb565_fortress_darkus(uint8_t* blocks, size_t byte_len)
{
    for (size_t p = 0; p + 16u <= byte_len; p += 16u) {
        const uint16_t c0 = portrait_detail::read_le16(blocks + p + 8u);
        const uint16_t c1 = portrait_detail::read_le16(blocks + p + 10u);
        portrait_detail::write_le16(blocks + p + 8u,
                                    portrait_detail::map_rgb565_fortress_darkus(c0));
        portrait_detail::write_le16(blocks + p + 10u,
                                    portrait_detail::map_rgb565_fortress_darkus(c1));
    }
}

inline void recolor_dxt1_rgb565_attr(uint8_t* blocks, size_t byte_len,
                                     uint32_t src_attr, uint32_t dst_attr)
{
    if (src_attr == dst_attr || src_attr >= 6u || dst_attr >= 6u)
        return;
    for (size_t p = 0; p + 8u <= byte_len; p += 8u) {
        const uint16_t c0 = portrait_detail::read_le16(blocks + p);
        const uint16_t c1 = portrait_detail::read_le16(blocks + p + 2u);
        uint32_t cbits = portrait_detail::read_le32(blocks + p + 4u);
        uint16_t nc0 = portrait_detail::map_rgb565_attr(c0, src_attr, dst_attr);
        uint16_t nc1 = portrait_detail::map_rgb565_attr(c1, src_attr, dst_attr);
        if (c0 > c1) {
            if (nc0 < nc1) {
                std::swap(nc0, nc1);
                cbits ^= 0x55555555u;
            } else if (nc0 == nc1) {
                if (nc0 < 0xFFFFu)
                    ++nc0;
                else if (nc1 > 0u)
                    --nc1;
            }
        } else if (nc0 > nc1) {
            std::swap(nc0, nc1);
            uint32_t swapped = 0;
            for (unsigned k = 0; k < 32u; k += 2u) {
                uint32_t v = (cbits >> k) & 3u;
                if (v == 0u)
                    v = 1u;
                else if (v == 1u)
                    v = 0u;
                swapped |= (v << k);
            }
            cbits = swapped;
        }
        portrait_detail::write_le16(blocks + p, nc0);
        portrait_detail::write_le16(blocks + p + 2u, nc1);
        portrait_detail::write_le32(blocks + p + 4u, cbits);
    }
}

/* Preloads and recolors the 3 missing portrait packs once from D00.BIN/D00.ARC.
 * Returns true if all three target packs are ready for lock-free runtime substitution. */
inline bool load_portrait_patch_cache(const char* vfs_root, PortraitPatchCache& cache)
{
    cache = PortraitPatchCache{};
    if (!vfs_root || !vfs_root[0])
        return false;

    const std::string root(vfs_root);
    const std::array<std::string, 3> bin_candidates = {
        root + "/PS3_GAME/USRDIR/D00.BIN",
        root + "/USRDIR/D00.BIN",
        root + "/D00.BIN",
    };
    const std::array<std::string, 3> arc_candidates = {
        root + "/PS3_GAME/USRDIR/D00.ARC",
        root + "/USRDIR/D00.ARC",
        root + "/D00.ARC",
    };
    std::string bin_path;
    std::string arc_path;
    for (size_t i = 0; i < bin_candidates.size(); ++i) {
        std::ifstream probe(bin_candidates[i], std::ios::binary);
        if (probe) {
            bin_path = bin_candidates[i];
            arc_path = arc_candidates[i];
            break;
        }
    }
    if (bin_path.empty())
        return false;

    std::ifstream fbin(bin_path, std::ios::binary | std::ios::ate);
    if (!fbin)
        return false;
    const std::streamoff bin_sz = fbin.tellg();
    if (bin_sz <= 0x20 || bin_sz >= 64 * 1024 * 1024)
        return false;
    std::vector<uint8_t> paa(static_cast<size_t>(bin_sz));
    fbin.seekg(0, std::ios::beg);
    fbin.read(reinterpret_cast<char*>(paa.data()), static_cast<std::streamsize>(paa.size()));
    if (fbin.gcount() != static_cast<std::streamsize>(paa.size()))
        return false;

    std::ifstream farc(arc_path, std::ios::binary);
    if (!farc)
        return false;

    std::vector<uint8_t> manion_wi_par;
    std::vector<uint8_t> terror_wa_par;
    const bool got_manion = portrait_detail::read_d00_entry(paa, farc, "texture/bakugan/56_WI.bin", manion_wi_par);
    const bool got_terror = portrait_detail::read_d00_entry(paa, farc, "texture/bakugan/50_WA.bin", terror_wa_par);

    if (got_manion) {
        if (portrait_detail::extract_pack3_from_par(manion_wi_par.data(), manion_wi_par.size(), cache.manion_aquos)) {
            cache.manion_darkus = cache.manion_aquos;
            recolor_pack3(cache.manion_aquos, PortraitStyle::ManionAquos);
            recolor_pack3(cache.manion_darkus, PortraitStyle::ManionDarkus);
        }
    }
    if (got_terror) {
        if (portrait_detail::extract_pack3_from_par(terror_wa_par.data(), terror_wa_par.size(), cache.terrorclaw_ventus))
            recolor_pack3(cache.terrorclaw_ventus, PortraitStyle::TerrorclawVentus);
    }

    /* Single-pass scan of D00.BIN to preload one real canonical 3-pack (baku1/baku2/baku3)
     * per species so any dummy 3-pack loaded later can be recolored lock-free in RAM. */
    if (paa.size() >= 0x20u && std::memcmp(paa.data(), "PAA\x00", 4) == 0) {
        const uint32_t count = portrait_detail::read_be32(paa.data() + 8u);
        const uint32_t table_off = portrait_detail::read_be32(paa.data() + 12u);
        if (static_cast<size_t>(table_off) + static_cast<size_t>(count) * 16u <= paa.size()) {
            uint64_t arc_off = 0x10ULL;
            std::vector<uint8_t> tmp;
            for (uint32_t i = 0; i < count; ++i) {
                const uint8_t* ent = paa.data() + table_off + static_cast<size_t>(i) * 16u;
                const uint32_t name_off = portrait_detail::read_be32(ent);
                const uint32_t sz = portrait_detail::read_be32(ent + 4u);
                if (name_off < paa.size()) {
                    const char* name = reinterpret_cast<const char*>(paa.data() + name_off);
                    const size_t max_name = paa.size() - name_off;
                    const size_t nlen = ::strnlen(name, max_name);
                    /* Match "texture/bakugan/XX_YY.bin" (25 chars). */
                    if (nlen == 25u && std::strncmp(name, "texture/bakugan/", 16) == 0 &&
                        std::isdigit(static_cast<unsigned char>(name[16])) &&
                        std::isdigit(static_cast<unsigned char>(name[17])) &&
                        name[18] == '_' && std::strcmp(name + 21, ".bin") == 0) {
                        const uint32_t sp = static_cast<uint32_t>((name[16] - '0') * 10 + (name[17] - '0'));
                        const uint32_t attr = portrait_detail::parse_attr_code2(name[19], name[20]);
                        if (sp < PortraitPatchCache::kMaxSpecies && attr < 6u &&
                            !cache.species_base[sp].ready && sz >= 0x100u && sz <= 512u * 1024u) {
                            farc.clear();
                            farc.seekg(static_cast<std::streamoff>(arc_off), std::ios::beg);
                            tmp.resize(sz);
                            if (farc && farc.read(reinterpret_cast<char*>(tmp.data()), static_cast<std::streamsize>(sz)) &&
                                farc.gcount() == static_cast<std::streamsize>(sz)) {
                                PortraitPack3 cand{};
                                if (portrait_detail::extract_pack3_from_par(tmp.data(), tmp.size(), cand) &&
                                    !portrait_detail::is_dummy_portrait_payload(cand.pixels[0].data(), cand.pixels[0].size(), 0u) &&
                                    !portrait_detail::is_dummy_portrait_payload(cand.pixels[1].data(), cand.pixels[1].size(), 1u) &&
                                    !portrait_detail::is_dummy_portrait_payload(cand.pixels[2].data(), cand.pixels[2].size(), 2u)) {
                                    cache.species_base[sp] = std::move(cand);
                                    cache.species_base_attr[sp] = static_cast<uint8_t>(attr);
                                    ++cache.species_loaded;
                                }
                            }
                        }
                    }
                }
                arc_off = (arc_off + static_cast<uint64_t>(sz) + 15ULL) & ~15ULL;
            }
        }
    }

    /* Player-owned partner Bakugan (sp 70..82) use full horned partner 3D models (0..14);
     * mirror the corresponding partner portraits so their added attribute cards match. */
    static constexpr std::array<std::pair<uint32_t, uint32_t>, 16> kPmPartnerPairs = {{
        {67u, 0u},  {68u, 0u},  {69u, 0u},
        {70u, 0u},  {71u, 4u},  {72u, 6u},  {73u, 9u},  {74u, 11u}, {75u, 13u},
        {76u, 1u},  {77u, 5u},  {78u, 10u}, {79u, 12u}, {80u, 14u}, {81u, 7u}, {82u, 8u},
    }};
    for (const auto& [pm_sp, partner_sp] : kPmPartnerPairs) {
        if (pm_sp < PortraitPatchCache::kMaxSpecies && partner_sp < PortraitPatchCache::kMaxSpecies &&
            cache.species_base[partner_sp].ready) {
            const bool was_ready = cache.species_base[pm_sp].ready;
            cache.species_base[pm_sp] = cache.species_base[partner_sp];
            cache.species_base_attr[pm_sp] = cache.species_base_attr[partner_sp];
            if (!was_ready)
                ++cache.species_loaded;
        }
    }

    return cache.manion_aquos.ready && cache.manion_darkus.ready && cache.terrorclaw_ventus.ready;
}

/* Recolors wrong-attribute 3D Bakugan textures inside an embedded PAR\x02 bank:
 * - Sphere mode (count=2): 50_Terrorclaw_P_A_WI, 56_Manion_P_A_WA, 56_Manion_P_A_DA
 * - Battle mode (count=5): 56_Manion_U_A_01..04_WA, 56_Manion_U_A_01..04_DA
 * Normal maps (*_n_*), toon ramps (ramp_*), and already-Ventus 50_Cancer_U_A_*_WI
 * are left untouched. Original FNV-1a hashes make repeated calls idempotent. */
inline size_t patch_bakugan_model_par(uint8_t* par, size_t par_size,
                                      bool require_orig_hash = true)
{
    if (!par || par_size < 0x100u || std::memcmp(par, "PAR\x02", 4) != 0)
        return 0;

    const uint32_t count = portrait_detail::read_be32(par + 8u);
    if (count != 2u && count != 5u)
        return 0;

    const size_t name_table = (16u + static_cast<size_t>(count) * 4u + 15u) & ~15u;
    if (name_table + 32u > par_size)
        return 0;

    const char* name0 = reinterpret_cast<const char*>(par + name_table);
    size_t patched = 0;

    auto patch_dxt1_slot = [&](uint32_t idx, uint64_t expected_hash, PortraitStyle style) {
        portrait_detail::ParGtfView v{};
        if (!portrait_detail::get_par_gtf(par, par_size, idx, count, v, 0x86u))
            return;
        if (require_orig_hash && portrait_detail::fnv1a64(v.pixels, v.size) != expected_hash)
            return;
        recolor_dxt1_rgb565(v.pixels, v.size, style);
        ++patched;
    };

    if (count == 2u) {
        if (std::strncmp(name0, "50_Terrorclaw_P_A_WI.gtf", 32) == 0) {
            patch_dxt1_slot(0u, 0x756E6D97C26A689CULL, PortraitStyle::TerrorclawVentus);
        } else if (std::strncmp(name0, "56_Manion_P_A_WA.gtf", 32) == 0) {
            patch_dxt1_slot(0u, 0x6C3818DAE6B741DCULL, PortraitStyle::ManionAquosFromSubterra);
        } else if (std::strncmp(name0, "56_Manion_P_A_DA.gtf", 32) == 0) {
            patch_dxt1_slot(0u, 0x6C3818DAE6B741DCULL, PortraitStyle::ManionDarkusFromSubterra);
        }
        return patched;
    }

    /* Battle mode Manion: index 1 is ramp_*.gtf; diffuse textures are 0, 2, 3, 4. */
    if (std::strncmp(name0, "56_Manion_U_A_03_WA.gtf", 32) == 0) {
        patch_dxt1_slot(0u, 0x22B2D53ECABA4A5CULL, PortraitStyle::ManionAquos);
        patch_dxt1_slot(2u, 0xED701B00C37F74A0ULL, PortraitStyle::ManionAquos);
        patch_dxt1_slot(3u, 0x12B34EC86D6F29BAULL, PortraitStyle::ManionAquos);
        patch_dxt1_slot(4u, 0xF16F6E296714F5E5ULL, PortraitStyle::ManionAquos);
    } else if (std::strncmp(name0, "56_Manion_U_A_03_DA.gtf", 32) == 0) {
        patch_dxt1_slot(0u, 0xE94FD101A8A68AC4ULL, PortraitStyle::ManionDarkusFromSubterra);
        patch_dxt1_slot(2u, 0x8C32C93A19775630ULL, PortraitStyle::ManionDarkusFromSubterra);
        patch_dxt1_slot(3u, 0x09395B4D7026ABE5ULL, PortraitStyle::ManionDarkusFromSubterra);
        patch_dxt1_slot(4u, 0x53AFD9A4066DACF3ULL, PortraitStyle::ManionDarkusFromSubterra);
    }
    return patched;
}

/* Patches embedded sphere/battle PAR\x02 banks (pairs [2] and [8]) inside a 12-pair
 * Bakugan 3D model container (*_2.bin, *_P_2.bin, *_U_2.bin), both before and after
 * func_002B7B80 relocates relative offsets to guest virtual addresses. */
inline size_t patch_bakugan_model_container(uint8_t* buf, uint32_t buf_va, size_t max_len,
                                            bool require_orig_hash = true)
{
    if (!buf || max_len < 0x80u)
        return 0;
    const uint32_t hdr0 = portrait_detail::read_be32(buf);
    if ((hdr0 & 0x7FFFFFFFu) != 0x18u)
        return 0;
    const bool relocated = (hdr0 & 0x80000000u) != 0u;
    size_t patched = 0;
    for (uint32_t pair : {2u, 8u}) {
        const size_t pos = 4u + static_cast<size_t>(pair) * 8u;
        const uint32_t raw_off = portrait_detail::read_be32(buf + pos);
        const uint32_t sz = portrait_detail::read_be32(buf + pos + 4u);
        if (raw_off == 0u || sz < 0x100u)
            continue;
        if (relocated && raw_off < buf_va)
            continue;
        const size_t rel_off = relocated ? static_cast<size_t>(raw_off - buf_va)
                                         : static_cast<size_t>(raw_off);
        if (rel_off < 0x64u || rel_off >= max_len || static_cast<size_t>(sz) > max_len - rel_off)
            continue;
        patched += patch_bakugan_model_par(buf + rel_off, sz, require_orig_hash);
    }
    return patched;
}

/* Universal 3D model PAR\x02 recolorer for a target attribute (0..5).
 * Recolors all diffuse DXT1 (0x86) textures whose filename attribute differs from
 * target_attr, leaving normal maps (*_n_*), toon ramps (ramp_*), and already-matching
 * official variants (e.g. Preyas EA/DA) untouched. Uses a thread-safe set of post-recolor
 * hashes so repeated hook invocations on the same buffer are strictly idempotent. */
inline size_t patch_bakugan_model_par_for_attr(uint8_t* par, size_t par_size,
                                               uint32_t target_attr)
{
    if (!par || par_size < 0x100u || target_attr >= 6u || std::memcmp(par, "PAR\x02", 4) != 0)
        return 0;

    const uint32_t count = portrait_detail::read_be32(par + 8u);
    if (count == 0u || count > 16u)
        return 0;

    const size_t name_table = (16u + static_cast<size_t>(count) * 4u + 15u) & ~15u;
    if (name_table + static_cast<size_t>(count) * 32u > par_size)
        return 0;

    const bool trace = portrait_detail::model_trace_enabled();
    if (trace) {
        std::fprintf(stderr, "[modeltrace] par_begin par=%p target=%u count=%u\n",
                     static_cast<const void*>(par), target_attr, count);
    }

    static std::mutex s_patched_mtx;
    static std::unordered_set<uint64_t> s_patched_hashes;

    size_t patched = 0;
    for (uint32_t idx = 0; idx < count; ++idx) {
        const char* tname = reinterpret_cast<const char*>(par + name_table + static_cast<size_t>(idx) * 32u);
        if (portrait_detail::is_non_diffuse_gtf_name(tname))
            continue;
        uint32_t src_attr = portrait_detail::parse_attr_from_gtf_name(tname);
        /* Vanilla Preyas Subterra/Darkus sphere textures (06_Preyas_P_EA/DA.gtf) are blue
         * Aquos copies; treat them as Aquos so the sphere matches the selected attribute,
         * while leaving Preyas's real EA/DA battle monster textures untouched. */
        if (std::strncmp(tname, "06_Preyas_P_EA.gtf", 32) == 0 ||
            std::strncmp(tname, "06_Preyas_P_DA.gtf", 32) == 0) {
            src_attr = 1u;
        }
        /* Preyas II Diablo's battle monster (*_WA.gtf) is visually red (Pyrus); keep vanilla
         * for Aquos/Pyrus and recolor from red when targeting Subterra/Haos/Darkus/Ventus. */
        if ((std::strncmp(tname, "08_", 3) == 0 || std::strncmp(tname, "82_", 3) == 0) &&
            src_attr == 1u &&
            (std::strstr(tname, "_U_") != nullptr || std::strstr(tname, "_u_") != nullptr)) {
            if (target_attr == 1u)
                continue;
            src_attr = 0u;
        }
        if (src_attr >= 6u || src_attr == target_attr)
            continue;
        portrait_detail::ParGtfView v{};
        if (!portrait_detail::get_par_gtf(par, par_size, idx, count, v, 0u))
            continue;
        const uint64_t pre_hash = portrait_detail::fnv1a64(v.pixels, v.size);
        bool already_patched = false;
        {
            std::lock_guard<std::mutex> lock(s_patched_mtx);
            already_patched = s_patched_hashes.find(pre_hash) != s_patched_hashes.end();
        }
        if (trace) {
            std::fprintf(stderr,
                         "[modeltrace] tex par=%p target=%u name=%.31s src=%u pre=%016llX skip=%d\n",
                         static_cast<const void*>(par), target_attr, tname, src_attr,
                         static_cast<unsigned long long>(pre_hash), already_patched ? 1 : 0);
        }
        if (already_patched)
            continue;
        /* The game's texture manager keys GTF entries by name; all attribute
         * variants share e.g. 00_Dragonoid_P_FI.gtf, so the first upload wins.
         * Rename the recolored entry so each attribute gets its own texture. */
        {
            const size_t len = ::strnlen(tname, 32u);
            size_t end = len;
            for (size_t i = len; i > 0; --i) {
                if (tname[i - 1] == '.') {
                    end = i - 1;
                    break;
                }
            }
            if (end >= 3u && tname[end - 3u] == '_') {
                char* name_mut = const_cast<char*>(tname);
                const char* code = portrait_detail::attr_code2(target_attr);
                if (trace) {
                    std::fprintf(stderr,
                                 "[modeltrace] rename par=%p src=%u target=%u name=%.31s\n",
                                 static_cast<const void*>(par), src_attr, target_attr, tname);
                }
                name_mut[end - 2u] = code[0];
                name_mut[end - 1u] = code[1];
            }
        }
        if (v.fmt == 0x86u) {
            const bool is_fortress = (std::strncmp(tname, "28_Fortress_", 12u) == 0 ||
                                      std::strncmp(tname, "28Fortress_u_", 13u) == 0);
            if (src_attr == 2u && std::strncmp(tname, "56_Manion_", 10u) == 0)
                recolor_dxt1_rgb565_manion_from_subterra(v.pixels, v.size, target_attr);
            else if (src_attr == 0u && target_attr == 4u && is_fortress)
                recolor_dxt1_rgb565_fortress_darkus(v.pixels, v.size);
            else
                recolor_dxt1_rgb565_attr(v.pixels, v.size, src_attr, target_attr);
        } else {
            recolor_dxt5_rgb565_attr(v.pixels, v.size, src_attr, target_attr);
        }
        const uint64_t post_hash = portrait_detail::fnv1a64(v.pixels, v.size);
        {
            std::lock_guard<std::mutex> lock(s_patched_mtx);
            if (s_patched_hashes.size() > 8192u)
                s_patched_hashes.clear();
            s_patched_hashes.insert(post_hash);
        }
        ++patched;
    }
    if (trace) {
        std::fprintf(stderr, "[modeltrace] par_done par=%p target=%u patched=%zu\n",
                     static_cast<const void*>(par), target_attr, patched);
    }
    return patched;
}

inline size_t patch_bakugan_model_container_for_attr(uint8_t* buf, uint32_t buf_va,
                                                     size_t max_len, uint32_t target_attr)
{
    if (!buf || max_len < 0x80u || target_attr >= 6u)
        return 0;
    const uint32_t hdr0 = portrait_detail::read_be32(buf);
    if ((hdr0 & 0x7FFFFFFFu) != 0x18u)
        return 0;
    const bool relocated = (hdr0 & 0x80000000u) != 0u;
    size_t patched = 0;
    for (uint32_t pair : {2u, 8u}) {
        const size_t pos = 4u + static_cast<size_t>(pair) * 8u;
        const uint32_t raw_off = portrait_detail::read_be32(buf + pos);
        const uint32_t sz = portrait_detail::read_be32(buf + pos + 4u);
        if (raw_off == 0u || sz < 0x100u)
            continue;
        if (relocated && raw_off < buf_va)
            continue;
        const size_t rel_off = relocated ? static_cast<size_t>(raw_off - buf_va)
                                         : static_cast<size_t>(raw_off);
        if (rel_off < 0x64u || rel_off >= max_len || static_cast<size_t>(sz) > max_len - rel_off)
            continue;
        patched += patch_bakugan_model_par_for_attr(buf + rel_off, sz, target_attr);
    }
    return patched;
}

/* Patches dummy 2D Bakugan portraits in a loaded PAR\x02 buffer in place.
 * Supports both individual packs (count=3: 56_WA, 56_DA, 50_WI) and combined
 * 6-attribute packs (count=18: 56.bin, 50.bin), and delegates 3D PAR banks. */
inline size_t patch_bakugan_portrait_par(uint8_t* par, size_t par_size,
                                         const PortraitPatchCache* cache,
                                         bool require_dummy_hash = true)
{
    if (!par || par_size < 0x100u || std::memcmp(par, "PAR\x02", 4) != 0)
        return 0;

    const uint32_t count = portrait_detail::read_be32(par + 8u);
    if (count == 2u || count == 5u)
        return patch_bakugan_model_par(par, par_size, require_dummy_hash);
    if (count != 3u && count != 18u)
        return 0;

    const size_t name_table = (16u + static_cast<size_t>(count) * 4u + 15u) & ~15u;
    if (name_table + 32u > par_size)
        return 0;

    const char* name0 = reinterpret_cast<const char*>(par + name_table);
    size_t patched = 0;

    if (count == 3u) {
        if (!cache)
            return 0;
        const PortraitPack3* src = nullptr;
        bool use_generic_recolor = false;
        uint32_t generic_sp = 0xFFu;
        uint32_t generic_src_attr = 0xFFu;
        uint32_t generic_dst_attr = 0xFFu;
        if (std::strncmp(name0, "baku1_56_WA.gtf", 32) == 0) {
            src = &cache->manion_aquos;
        } else if (std::strncmp(name0, "baku1_56_DA.gtf", 32) == 0) {
            src = &cache->manion_darkus;
        } else if (std::strncmp(name0, "baku1_50_WI.gtf", 32) == 0) {
            src = &cache->terrorclaw_ventus;
        } else {
            uint32_t sp = 0;
            uint32_t dst_attr = 0xFFu;
            if (!portrait_detail::parse_baku1_name(name0, sp, dst_attr) ||
                sp >= PortraitPatchCache::kMaxSpecies ||
                !cache->species_base[sp].ready ||
                cache->species_base_attr[sp] >= 6u) {
                return 0;
            }
            src = &cache->species_base[sp];
            generic_sp = sp;
            generic_src_attr = cache->species_base_attr[sp];
            generic_dst_attr = dst_attr;
            use_generic_recolor = true;
        }

        if (!src->ready)
            return 0;

        for (size_t k = 0; k < 3; ++k) {
            portrait_detail::ParGtfView dst{};
            if (!portrait_detail::get_par_gtf(par, par_size, static_cast<uint32_t>(k), 3u, dst))
                continue;
            if (dst.size != src->pixels[k].size())
                continue;
            if (require_dummy_hash && !portrait_detail::is_dummy_portrait_payload(dst.pixels, dst.size, k))
                continue;
            std::memcpy(dst.pixels, src->pixels[k].data(), dst.size);
            if (use_generic_recolor) {
                if (generic_sp == 28u && generic_src_attr == 0u && generic_dst_attr == 4u)
                    recolor_dxt5_rgb565_fortress_darkus(dst.pixels, dst.size);
                else
                    recolor_dxt5_rgb565_attr(dst.pixels, dst.size, generic_src_attr, generic_dst_attr);
            }
            ++patched;
        }
        return patched;
    }

    /* Combined 18-GTF pack: baku1[0..5], baku2[6..11], baku3[12..17] in FI,WA,EA,LI,DA,WI order. */
    auto patch_attr_from_slot = [&](uint32_t src_attr, uint32_t dst_attr, PortraitStyle style) {
        for (size_t k = 0; k < 3; ++k) {
            portrait_detail::ParGtfView src{};
            portrait_detail::ParGtfView dst{};
            const uint32_t sidx = static_cast<uint32_t>(k * 6u + src_attr);
            const uint32_t didx = static_cast<uint32_t>(k * 6u + dst_attr);
            if (!portrait_detail::get_par_gtf(par, par_size, sidx, 18u, src) ||
                !portrait_detail::get_par_gtf(par, par_size, didx, 18u, dst))
                continue;
            if (src.size != dst.size)
                continue;
            if (require_dummy_hash && !portrait_detail::is_dummy_portrait_payload(dst.pixels, dst.size, k))
                continue;
            std::memcpy(dst.pixels, src.pixels, dst.size);
            recolor_dxt5_rgb565(dst.pixels, dst.size, style);
            ++patched;
        }
    };

    if (std::strncmp(name0, "baku1_56_FI.gtf", 32) == 0) {
        patch_attr_from_slot(5u, 1u, PortraitStyle::ManionAquos);  /* WI -> WA */
        patch_attr_from_slot(5u, 4u, PortraitStyle::ManionDarkus); /* WI -> DA */
    } else if (std::strncmp(name0, "baku1_50_FI.gtf", 32) == 0) {
        patch_attr_from_slot(1u, 5u, PortraitStyle::TerrorclawVentus); /* WA -> WI */
    }

    /* Universal fallback for all remaining dummy slots in any 18-GTF baku1..baku3 pack. */
    uint32_t sp18 = 0;
    uint32_t attr0 = 0xFFu;
    if ((require_dummy_hash || patched == 0u) && portrait_detail::parse_baku1_name(name0, sp18, attr0)) {
        const PortraitPack3* pm_override =
            (cache && sp18 >= 67u && sp18 < PortraitPatchCache::kMaxSpecies &&
             cache->species_base[sp18].ready && cache->species_base_attr[sp18] < 6u)
                ? &cache->species_base[sp18]
                : nullptr;
        uint32_t src_attr = pm_override ? cache->species_base_attr[sp18] : 0xFFu;
        if (!pm_override) {
            for (uint32_t a = 0; a < 6u; ++a) {
                bool all_real = true;
                for (size_t k = 0; k < 3; ++k) {
                    portrait_detail::ParGtfView v{};
                    if (!portrait_detail::get_par_gtf(par, par_size, static_cast<uint32_t>(k * 6u + a), 18u, v) ||
                        portrait_detail::is_dummy_portrait_payload(v.pixels, v.size, k)) {
                        all_real = false;
                        break;
                    }
                }
                if (all_real) {
                    src_attr = a;
                    break;
                }
            }
        }
        if (src_attr < 6u) {
            for (uint32_t dst_attr = 0; dst_attr < 6u; ++dst_attr) {
                if (dst_attr == src_attr && !pm_override)
                    continue;
                if (sp18 == 56u && (dst_attr == 1u || dst_attr == 4u))
                    continue;
                if (sp18 == 50u && dst_attr == 5u)
                    continue;
                for (size_t k = 0; k < 3; ++k) {
                    portrait_detail::ParGtfView dst{};
                    const uint32_t didx = static_cast<uint32_t>(k * 6u + dst_attr);
                    if (!portrait_detail::get_par_gtf(par, par_size, didx, 18u, dst))
                        continue;
                    if (require_dummy_hash && !portrait_detail::is_dummy_portrait_payload(dst.pixels, dst.size, k))
                        continue;
                    if (pm_override) {
                        if (dst.size != pm_override->pixels[k].size())
                            continue;
                        std::memcpy(dst.pixels, pm_override->pixels[k].data(), dst.size);
                    } else {
                        portrait_detail::ParGtfView src{};
                        const uint32_t sidx = static_cast<uint32_t>(k * 6u + src_attr);
                        if (!portrait_detail::get_par_gtf(par, par_size, sidx, 18u, src) || src.size != dst.size)
                            continue;
                        std::memcpy(dst.pixels, src.pixels, dst.size);
                    }
                    if (sp18 == 28u && src_attr == 0u && dst_attr == 4u)
                        recolor_dxt5_rgb565_fortress_darkus(dst.pixels, dst.size);
                    else
                        recolor_dxt5_rgb565_attr(dst.pixels, dst.size, src_attr, dst_attr);
                    ++patched;
                }
            }
        }
    }

    return patched;
}

} // namespace bakugan
