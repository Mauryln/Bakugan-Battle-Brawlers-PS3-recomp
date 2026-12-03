/* hd_scan_offline - inventory the game's own texture archive.
 *
 * Walks D00.BIN (PAA table) + D00.ARC (payloads, 16-byte aligned), handles the
 * containers the title uses (PAR\x02 texture banks, "segs" deflate wrappers and
 * the 12-pair model containers that embed PARs), and for every GTF computes the
 * same content hash the D3D12 backend uses (ui_tex_content_hash), decodes it
 * with the toolkit's own layout code and writes a PNG keyed by that hash.
 *
 * Independent from the runtime: no guest memory, no D3D12. The parity gate
 * (>=95% of the runtime dump hashes present here) is what says the layout and
 * format interpretation match the runtime's.
 *
 * Build (clang-cl):
 *   clang-cl /std:c++20 /O2 /EHsc hd_scan_offline.cpp rsx_texture_layout.c
 */
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <unordered_set>
#include <vector>

#include "rsx_texture_layout.h"

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"
#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"

namespace {

constexpr size_t kGtfHeader = 0x28;
constexpr uint32_t kMaxDim = 4096;
constexpr int kMaxDepth = 4;

uint32_t be32(const uint8_t* p)
{
    return (uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) |
           (uint32_t(p[2]) << 8) | uint32_t(p[3]);
}

uint16_t be16(const uint8_t* p)
{
    return uint16_t((uint32_t(p[0]) << 8) | p[1]);
}

uint64_t fnv1a64(uint64_t h, const uint8_t* p, size_t n)
{
    for (size_t i = 0; i < n; ++i) {
        h ^= uint64_t(p[i]);
        h *= 0x100000001B3ULL;
    }
    return h;
}

/* Same arithmetic as ui_tex_content_hash() in rsx_d3d12_backend.c: the 12-byte
 * little-endian (w, h, base_format) prefix, then level 0 only. */
uint64_t content_hash(const uint8_t* src, uint32_t w, uint32_t h, const rsx_tex_layout* tl)
{
    uint8_t hdr[12];
    const uint32_t bf = tl->base_format;
    hdr[0] = uint8_t(w);       hdr[1] = uint8_t(w >> 8);
    hdr[2] = uint8_t(w >> 16); hdr[3] = uint8_t(w >> 24);
    hdr[4] = uint8_t(h);       hdr[5] = uint8_t(h >> 8);
    hdr[6] = uint8_t(h >> 16); hdr[7] = uint8_t(h >> 24);
    hdr[8] = uint8_t(bf);      hdr[9] = uint8_t(bf >> 8);
    hdr[10] = uint8_t(bf >> 16); hdr[11] = uint8_t(bf >> 24);
    uint64_t hval = fnv1a64(0xcbf29ce484222325ULL, hdr, sizeof hdr);
    if (!tl->compressed && !tl->swizzled) {
        const uint32_t tight = w * tl->bytes_per_texel;
        for (uint32_t y = 0; y < h; ++y)
            hval = fnv1a64(hval, src + size_t(y) * tl->row_bytes, tight);
    } else if (tl->compressed) {
        const uint32_t tight = ((w + 3u) / 4u) * tl->block_bytes;
        for (uint32_t by = 0; by < tl->rows; ++by)
            hval = fnv1a64(hval, src + size_t(by) * tl->row_bytes, tight);
    } else {
        hval = fnv1a64(hval, src, tl->face_bytes);
    }
    return hval;
}

bool read_file(const std::string& path, std::vector<uint8_t>& out, size_t limit)
{
    std::ifstream f(path, std::ios::binary | std::ios::ate);
    if (!f) return false;
    const std::streamoff sz = f.tellg();
    if (sz <= 0 || size_t(sz) > limit) return false;
    out.resize(size_t(sz));
    f.seekg(0, std::ios::beg);
    f.read(reinterpret_cast<char*>(out.data()), sz);
    return f.gcount() == sz;
}

bool printable(const uint8_t* p, size_t n)
{
    size_t i = 0;
    for (; i < n && p[i]; ++i)
        if (p[i] < 0x20 || p[i] > 0x7e) return false;
    return i > 0;
}

/* "segs": chunked raw-deflate container (tools/build_naga_assets.py
 * decompress_segs). Chunk table at +16, 8 bytes each: zsize, usize, offset|zlib. */
bool segs_decompress(const uint8_t* src, size_t len, std::vector<uint8_t>& out)
{
    if (len < 16 || std::memcmp(src, "segs", 4) != 0) return false;
    const uint16_t chunks = be16(src + 6);
    const uint32_t uncomp = be32(src + 8);
    if (chunks == 0 || chunks > 8192 || uncomp > (256u << 20)) return false;
    out.clear();
    out.reserve(uncomp);
    for (uint16_t i = 0; i < chunks; ++i) {
        const size_t e = 16u + size_t(i) * 8u;
        if (e + 8u > len) return false;
        uint32_t zsz = be16(src + e);
        const uint32_t usz = be16(src + e + 2);
        const uint32_t off = be32(src + e + 4);
        if (zsz == 0) zsz = 0x10000u;
        const size_t at = off & ~1u;
        if (at + zsz > len) return false;
        if (off & 1u) {
            int produced = 0;
            char* raw = stbi_zlib_decode_malloc_guesssize_headerflag(
                reinterpret_cast<const char*>(src + at), int(zsz),
                int(usz ? usz : 0x10000u), &produced, 0);
            if (!raw) return false;
            out.insert(out.end(), raw, raw + produced);
            std::free(raw);
        } else {
            out.insert(out.end(), src + at, src + at + zsz);
        }
    }
    return out.size() == uncomp;
}

struct Options {
    std::string game_dir = "game/PS3_GAME/USRDIR";
    std::string out_dir = "diagnostics/hd_offline";
    bool write_png = true;
    bool invert_ln = false;
    bool blob = false;
    size_t max_png = 0;
    uint32_t pitch = 0;
};

struct Scanner {
    const Options& opt;
    FILE* manifest = nullptr;
    std::unordered_set<uint64_t> seen;
    size_t entries = 0, pars = 0, gtfs = 0, pngs = 0, dupes = 0, skipped = 0, segs = 0;

    void blob(const uint8_t* p, size_t n, const std::string& name, int depth)
    {
        if (!p || n < 4 || depth > kMaxDepth) return;
        if (!std::memcmp(p, "PAR\x02", 4)) {
            par(p, n, name);
        } else if (!std::memcmp(p, "segs", 4)) {
            std::vector<uint8_t> raw;
            if (!segs_decompress(p, n, raw)) { ++skipped; return; }
            ++segs;
            blob(raw.data(), raw.size(), name + ":segs", depth + 1);
        } else if ((be32(p) & 0x7fffffffu) == 0x18u) {
            /* 12-pair model container: each pair is an embedded sub-file. */
            for (uint32_t pair = 0; pair < 12; ++pair) {
                const size_t at = 4u + size_t(pair) * 8u;
                if (at + 8u > n) break;
                const uint32_t sub_off = be32(p + at);
                const uint32_t sub_sz = be32(p + at + 4);
                if (!sub_off || sub_sz < 16u || size_t(sub_off) + sub_sz > n) continue;
                blob(p + sub_off, sub_sz, name + ":p" + std::to_string(pair), depth + 1);
            }
        }
    }

    void par(const uint8_t* p, size_t n, const std::string& name)
    {
        const uint32_t ng = be32(p + 8);
        if (ng == 0 || ng > 4096 || 16u + size_t(ng) * 4u > n) { ++skipped; return; }
        ++pars;
        const size_t names_at = (16u + size_t(ng) * 4u + 15u) & ~size_t(15);
        for (uint32_t k = 0; k < ng; ++k) {
            const uint32_t go = be32(p + 16u + size_t(k) * 4u);
            if (size_t(go) + kGtfHeader > n) { ++skipped; continue; }
            const uint32_t w = be16(p + go + 0x20);
            const uint32_t h = be16(p + go + 0x22);
            const uint32_t pix_off = be32(p + go + 0x10);
            const uint32_t pix_sz = be32(p + go + 0x14);
            const uint8_t fmt = p[go + 0x18];
            const uint8_t mips = p[go + 0x19];
            if (!w || !h || w > kMaxDim || h > kMaxDim || pix_sz == 0) { ++skipped; continue; }
            if (size_t(go) + pix_off + pix_sz > n) { ++skipped; continue; }

            std::string gtf = name + ":";
            if (names_at + size_t(k) * 32u + 32u <= n &&
                printable(p + names_at + size_t(k) * 32u, 32))
                gtf += reinterpret_cast<const char*>(p + names_at + size_t(k) * 32u);
            else
                gtf += std::to_string(k);

            uint32_t layout_fmt = fmt;
            if (opt.invert_ln) layout_fmt ^= 0x20u;
            rsx_tex_layout tl;
            rsx_texture_layout_pitched(layout_fmt, w, h, opt.pitch, &tl);
            if (size_t(go) + pix_off + tl.face_bytes > n) { ++skipped; continue; }

            const uint8_t* pixels = p + go + pix_off;
            uint64_t hash;
            if (opt.blob) {
                uint8_t hdr[12];
                const uint32_t bf = tl.base_format;
                hdr[0] = uint8_t(w);       hdr[1] = uint8_t(w >> 8);
                hdr[2] = uint8_t(w >> 16); hdr[3] = uint8_t(w >> 24);
                hdr[4] = uint8_t(h);       hdr[5] = uint8_t(h >> 8);
                hdr[6] = uint8_t(h >> 16); hdr[7] = uint8_t(h >> 24);
                hdr[8] = uint8_t(bf);      hdr[9] = uint8_t(bf >> 8);
                hdr[10] = uint8_t(bf >> 16); hdr[11] = uint8_t(bf >> 24);
                hash = fnv1a64(0xcbf29ce484222325ULL, hdr, sizeof hdr);
                hash = fnv1a64(hash, pixels, pix_sz);
            } else {
                hash = content_hash(pixels, w, h, &tl);
            }
            ++gtfs;

            if (!seen.insert(hash).second) ++dupes;
            std::fprintf(manifest, "%s\t%016llx\t%u\t%u\t0x%02X\t%u\n",
                         gtf.c_str(), (unsigned long long)hash, w, h, fmt, mips);

            if (!opt.write_png) continue;
            if (opt.max_png && pngs >= opt.max_png) continue;
            std::vector<uint8_t> rgba(size_t(w) * h * 4u);
            rsx_texture_decode(rgba.data(), w * 4u, pixels, w, h, &tl,
                               rsx_texture_argb_is_rgba());
            char path[1024];
            std::snprintf(path, sizeof path, "%s/%016llx_%ux%u_fmt%02X.png",
                          opt.out_dir.c_str(), (unsigned long long)hash, w, h, fmt);
            if (stbi_write_png(path, int(w), int(h), 4, rgba.data(), int(w * 4u)))
                ++pngs;
            else
                std::fprintf(stderr, "[scan] PNG write failed: %s\n", path);
        }
    }
};

} // namespace

int main(int argc, char** argv)
{
    Options opt;
    for (int i = 1; i < argc; ++i) {
        const char* a = argv[i];
        if (!std::strcmp(a, "--game-dir") && i + 1 < argc) opt.game_dir = argv[++i];
        else if (!std::strcmp(a, "--out") && i + 1 < argc) opt.out_dir = argv[++i];
        else if (!std::strcmp(a, "--no-png")) opt.write_png = false;
        else if (!std::strcmp(a, "--invert-ln")) opt.invert_ln = true;
        else if (!std::strcmp(a, "--blob")) opt.blob = true;
        else if (!std::strcmp(a, "--max-png") && i + 1 < argc) opt.max_png = size_t(std::strtoull(argv[++i], nullptr, 10));
        else if (!std::strcmp(a, "--pitch") && i + 1 < argc) opt.pitch = uint32_t(std::strtoul(argv[++i], nullptr, 0));
        else {
            std::fprintf(stderr,
                "usage: %s [--game-dir DIR] [--out DIR] [--no-png] [--invert-ln]"
                " [--max-png N] [--blob] [--pitch N]\n", a);
            return 2;
        }
    }

    const std::string bin_path = opt.game_dir + "/D00.BIN";
    const std::string arc_path = opt.game_dir + "/D00.ARC";
    std::vector<uint8_t> paa;
    if (!read_file(bin_path, paa, 256u << 20)) {
        std::fprintf(stderr, "[scan] cannot read %s\n", bin_path.c_str());
        return 1;
    }
    if (paa.size() < 0x20 || std::memcmp(paa.data(), "PAA\0", 4) != 0) {
        std::fprintf(stderr, "[scan] %s is not a PAA table\n", bin_path.c_str());
        return 1;
    }
    const uint32_t count = be32(paa.data() + 8);
    const uint32_t table = be32(paa.data() + 12);
    if (size_t(table) + size_t(count) * 16u > paa.size()) {
        std::fprintf(stderr, "[scan] PAA table out of range\n");
        return 1;
    }

    std::ifstream arc(arc_path, std::ios::binary);
    if (!arc) {
        std::fprintf(stderr, "[scan] cannot read %s\n", arc_path.c_str());
        return 1;
    }
    arc.seekg(0, std::ios::end);
    const uint64_t arc_size = uint64_t(arc.tellg());
    arc.seekg(0, std::ios::beg);

    std::filesystem::create_directories(opt.out_dir);
    const std::string manifest_path = opt.out_dir + "/manifest.tsv";
    Scanner sc{opt};
    sc.manifest = std::fopen(manifest_path.c_str(), "w");
    if (!sc.manifest) {
        std::fprintf(stderr, "[scan] cannot write %s\n", manifest_path.c_str());
        return 1;
    }
    std::fprintf(sc.manifest, "name\thash\tw\th\tfmt\tmips\n");

    std::vector<uint8_t> payload;
    uint64_t arc_off = 0x10;
    for (uint32_t i = 0; i < count; ++i) {
        const uint8_t* ent = paa.data() + table + size_t(i) * 16u;
        const uint32_t name_off = be32(ent);
        const uint32_t size = be32(ent + 4);
        if (name_off >= paa.size()) continue;
        const char* name = reinterpret_cast<const char*>(paa.data() + name_off);
        const size_t max_name = paa.size() - name_off;
        const bool named = strnlen(name, max_name) < max_name;
        ++sc.entries;

        if (size == 0 || arc_off + size > arc_size) {
            arc_off = (arc_off + size + 15ULL) & ~15ULL;
            continue;
        }
        payload.resize(size);
        arc.seekg(std::streamoff(arc_off), std::ios::beg);
        arc.read(reinterpret_cast<char*>(payload.data()), size);
        if (arc.gcount() == std::streamsize(size))
            sc.blob(payload.data(), payload.size(), named ? std::string(name) : std::string("-"), 0);
        arc_off = (arc_off + size + 15ULL) & ~15ULL;
    }
    std::fclose(sc.manifest);

    std::printf("[scan] entries=%zu par=%zu segs=%zu gtf=%zu unique=%zu dupes=%zu "
                "skipped=%zu png=%zu\n",
                sc.entries, sc.pars, sc.segs, sc.gtfs, sc.seen.size(), sc.dupes,
                sc.skipped, sc.pngs);
    std::printf("[scan] manifest: %s\n", manifest_path.c_str());
    return 0;
}
