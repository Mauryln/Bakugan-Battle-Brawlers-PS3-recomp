#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <string>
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
};

namespace portrait_detail {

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

inline bool is_dummy_portrait_payload(const uint8_t* pixels, size_t len, size_t kind)
{
    /* Exact FNV-1a 64-bit hashes of BLES00758 "Dummy Data" baku1/baku2/baku3 DXT5 payloads. */
    static constexpr std::array<uint64_t, 3> kDummyHashes = {
        0x4840EEA08A425B26ULL,
        0xC5AB67D6AACA7A49ULL,
        0xD46AF4E2294C87CCULL,
    };
    if (kind >= 3 || len != PortraitPack3::kExpectedSizes[kind])
        return false;
    return fnv1a64(pixels, len) == kDummyHashes[kind];
}

struct ParGtfView {
    uint8_t* pixels = nullptr;
    size_t size = 0;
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
    /* 0xA8 = linear DXT5 (2D portraits), 0x86 = swizzled DXT1 (3D models). */
    if (fmt != expected_fmt || pix_sz == 0)
        return false;
    const size_t abs_pix = static_cast<size_t>(gtf_off) + static_cast<size_t>(pix_off);
    if (abs_pix > par_size || static_cast<size_t>(pix_sz) > par_size - abs_pix)
        return false;
    out.pixels = par + abs_pix;
    out.size = pix_sz;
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

/* Preloads and recolors the 3 missing portrait packs once from D00.BIN/D00.ARC.
 * Returns true if all three target packs are ready for lock-free runtime substitution. */
inline bool load_portrait_patch_cache(const char* vfs_root, PortraitPatchCache& cache)
{
    cache = PortraitPatchCache{};
    if (!vfs_root || !vfs_root[0])
        return false;

    const std::string root(vfs_root);
    const std::string bin_path = root + "/PS3_GAME/USRDIR/D00.BIN";
    const std::string arc_path = root + "/PS3_GAME/USRDIR/D00.ARC";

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
        if (std::strncmp(name0, "baku1_56_WA.gtf", 32) == 0)
            src = &cache->manion_aquos;
        else if (std::strncmp(name0, "baku1_56_DA.gtf", 32) == 0)
            src = &cache->manion_darkus;
        else if (std::strncmp(name0, "baku1_50_WI.gtf", 32) == 0)
            src = &cache->terrorclaw_ventus;
        else
            return 0;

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

    return patched;
}

} // namespace bakugan
