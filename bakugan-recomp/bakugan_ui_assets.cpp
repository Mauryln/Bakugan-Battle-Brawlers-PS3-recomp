#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <objidl.h>
#include <gdiplus.h>

#include "bakugan_ui_assets.h"
#include "extra_players.h"
#include "d00_overlay.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <string_view>
#include <unordered_map>

extern "C" int stbi_zlib_decode_noheader_buffer(char *obuffer, int olen,
                                                const char *ibuffer, int ilen);

namespace bakugan::ui {
namespace {

uint16_t rd_be16(const uint8_t *p) { return uint16_t((uint16_t(p[0]) << 8) | p[1]); }
uint32_t rd_be32(const uint8_t *p) {
    return (uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) | (uint32_t(p[2]) << 8) | p[3];
}

struct GtfInfo {
    int width = 0;
    int height = 0;
    uint8_t base_format = 0;
    const uint8_t *level0 = nullptr;
    size_t level0_size = 0;
};

bool find_par_gtf(const std::vector<uint8_t> &par, std::string_view target_name, GtfInfo &out) {
    if (par.size() < 0x30u || std::memcmp(par.data() + 0x20, "PAR\x02", 4) != 0)
        return false;
    const uint32_t nfiles = rd_be32(par.data() + 0x28);
    if (nfiles == 0 || nfiles > 1024u) return false;
    const size_t name_base = (0x30u + size_t(nfiles) * 4u + 15u) & ~size_t(15u);
    if (name_base + size_t(nfiles) * 32u > par.size()) return false;
    for (uint32_t i = 0; i < nfiles; ++i) {
        const char *nm = reinterpret_cast<const char *>(par.data() + name_base + size_t(i) * 32u);
        const size_t nlen = ::strnlen(nm, 32u);
        if (nlen != target_name.size() || _strnicmp(nm, target_name.data(), nlen) != 0)
            continue;
        const size_t gtf_off = 0x20u + rd_be32(par.data() + 0x30u + size_t(i) * 4u);
        if (gtf_off + 48u > par.size()) return false;
        const uint8_t *g = par.data() + gtf_off;
        if (g[0] != 0x01 || g[1] != 0x04 || g[2] != 0x00 || g[3] != 0x00) return false;
        const uint32_t ntex = rd_be32(g + 8);
        if (ntex != 1) return false;
        const uint32_t toff = rd_be32(g + 16);
        const uint8_t fmt = g[24];
        const uint8_t basef = fmt & 0x9Fu;
        const int w = rd_be16(g + 32);
        const int h = rd_be16(g + 34);
        if (basef != 0x88u || w <= 0 || h <= 0) return false;
        const size_t l0_sz = size_t((w + 3) / 4) * size_t((h + 3) / 4) * 16u;
        const size_t pix_off = gtf_off + toff;
        if (pix_off + l0_sz > par.size()) return false;
        out = {w, h, basef, par.data() + pix_off, l0_sz};
        return true;
    }
    return false;
}

std::string default_lang_suffix() {
    if (const char *env = std::getenv("PS3_LANG"); env && *env) {
        if (_stricmp(env, "pt-br") == 0) return ""; // patched English base
        if (_stricmp(env, "es") == 0 || std::strcmp(env, "3") == 0) return "_spa";
        if (_stricmp(env, "fr") == 0 || std::strcmp(env, "2") == 0) return "_fre";
        if (_stricmp(env, "de") == 0 || std::strcmp(env, "4") == 0) return "_ger";
        if (_stricmp(env, "it") == 0 || std::strcmp(env, "5") == 0) return "_ita";
        if (_stricmp(env, "nl") == 0 || std::strcmp(env, "6") == 0) return "_dut";
        if (_stricmp(env, "sv") == 0 || std::strcmp(env, "14") == 0) return "_swe";
        if (_stricmp(env, "en") == 0 || _stricmp(env, "en-us") == 0 || _stricmp(env, "en-gb") == 0 ||
            std::strcmp(env, "1") == 0 || std::strcmp(env, "18") == 0) {
            return "";
        }
    }
    const LANGID lang = PRIMARYLANGID(GetUserDefaultUILanguage());
    switch (lang) {
        case LANG_SPANISH: return "_spa";
        case LANG_FRENCH: return "_fre";
        case LANG_GERMAN: return "_ger";
        case LANG_ITALIAN: return "_ita";
        case LANG_DUTCH: return "_dut";
        case LANG_SWEDISH: return "_swe";
        default: return "";
    }
}

struct PaaEntry {
    uint32_t arc_off = 0;
    uint32_t arc_size = 0;
};

bool find_paa_entry(const std::vector<uint8_t> &paa, const std::vector<std::string> &candidates,
                    PaaEntry &out) {
    if (paa.size() < 0x24u || std::memcmp(paa.data(), "PAA\0", 4) != 0) return false;
    const uint32_t count = rd_be32(paa.data() + 0x08);
    const uint32_t tbl_off = rd_be32(paa.data() + 0x0C);
    const uint32_t dir_off = rd_be32(paa.data() + 0x10);
    if (count == 0 || size_t(tbl_off) + size_t(count) * 16u > paa.size() ||
        size_t(dir_off) + size_t(count) * 4u > paa.size()) {
        return false;
    }
    for (const auto &want : candidates) {
        for (uint32_t i = 0; i < count; ++i) {
            const uint8_t *ent = paa.data() + tbl_off + size_t(i) * 16u;
            const uint32_t name_off = rd_be32(ent);
            const uint32_t sz = rd_be32(ent + 4);
            if (name_off >= paa.size() || sz == 0 || sz > 32u * 1024u * 1024u) continue;
            const char *nm = reinterpret_cast<const char *>(paa.data() + name_off);
            const size_t nlen = ::strnlen(nm, paa.size() - name_off);
            if (nlen == want.size() && _strnicmp(nm, want.c_str(), nlen) == 0) {
                out.arc_off = rd_be32(paa.data() + dir_off + size_t(i) * 4u);
                out.arc_size = sz;
                return true;
            }
        }
    }
    return false;
}

bool read_arc_entry(const std::filesystem::path &arc_path, const PaaEntry &e, std::vector<uint8_t> &out) {
    std::ifstream f(arc_path, std::ios::binary);
    if (!f.is_open()) return false;
    f.seekg(std::streamoff(e.arc_off));
    out.resize(e.arc_size);
    return bool(f.read(reinterpret_cast<char *>(out.data()), std::streamsize(e.arc_size)));
}

} // namespace

std::vector<uint8_t> decompress_segs(const uint8_t *data, size_t size) {
    if (!data || size == 0) return {};
    if (size < 16u || std::memcmp(data, "segs", 4) != 0)
        return std::vector<uint8_t>(data, data + size);
    const uint16_t count = rd_be16(data + 6);
    const uint32_t total = rd_be32(data + 8);
    std::vector<uint8_t> out;
    if (total > 0 && total <= 64u * 1024u * 1024u) out.reserve(total);
    size_t pos = 16u;
    for (uint16_t i = 0; i < count; ++i) {
        if (pos + 8u > size) return {};
        // PS3 "segs" descriptor order: u16 comp_sz, u16 raw_sz, u32 off (bit 0 = compressed).
        uint32_t comp_sz = rd_be16(data + pos);
        uint32_t raw_sz = rd_be16(data + pos + 2);
        uint32_t off = rd_be32(data + pos + 4);
        pos += 8u;
        const bool is_comp = (off & 1u) != 0;
        off &= ~1u;
        if (raw_sz == 0) raw_sz = 65536u;
        if (comp_sz == 0) comp_sz = 65536u;
        const size_t base = out.size();
        if (is_comp) {
            if (size_t(off) + size_t(comp_sz) > size) return {};
            out.resize(base + raw_sz);
            const int got = stbi_zlib_decode_noheader_buffer(
                reinterpret_cast<char *>(out.data() + base), int(raw_sz),
                reinterpret_cast<const char *>(data + off), int(comp_sz));
            if (got < 0) return {};
            out.resize(base + size_t(got));
        } else {
            if (size_t(off) + size_t(raw_sz) > size) return {};
            out.resize(base + raw_sz);
            std::memcpy(out.data() + base, data + off, raw_sz);
        }
    }
    return out;
}

ImageRgba decode_dxt5_crop(const uint8_t *blocks, int tex_w, int tex_h,
                           int x, int y, int crop_w, int crop_h) {
    ImageRgba img;
    if (!blocks || tex_w <= 0 || tex_h <= 0 || crop_w <= 0 || crop_h <= 0) return img;
    if (x < 0 || y < 0 || x + crop_w > tex_w || y + crop_h > tex_h) return img;
    const int bw = (tex_w + 3) / 4;
    img.width = crop_w;
    img.height = crop_h;
    img.bgra.assign(size_t(crop_w) * size_t(crop_h) * 4u, 0);

    const int bx0 = x / 4, bx1 = (x + crop_w + 3) / 4;
    const int by0 = y / 4, by1 = (y + crop_h + 3) / 4;
    for (int by = by0; by < by1; ++by) {
        for (int bx = bx0; bx < bx1; ++bx) {
            const uint8_t *blk = blocks + (size_t(by) * size_t(bw) + size_t(bx)) * 16u;
            uint8_t apal[8];
            apal[0] = blk[0];
            apal[1] = blk[1];
            if (apal[0] > apal[1]) {
                for (int k = 1; k <= 6; ++k)
                    apal[k + 1] = uint8_t(((7 - k) * int(apal[0]) + k * int(apal[1])) / 7);
            } else {
                for (int k = 1; k <= 4; ++k)
                    apal[k + 1] = uint8_t(((5 - k) * int(apal[0]) + k * int(apal[1])) / 5);
                apal[6] = 0;
                apal[7] = 255;
            }
            uint64_t abits = 0;
            for (int k = 0; k < 6; ++k) abits |= uint64_t(blk[2 + k]) << (8 * k);

            const uint16_t c0 = uint16_t(blk[8]) | (uint16_t(blk[9]) << 8);
            const uint16_t c1 = uint16_t(blk[10]) | (uint16_t(blk[11]) << 8);
            uint8_t pal[4][3];
            pal[0][0] = uint8_t(((c0 >> 11) & 31) * 255 / 31);
            pal[0][1] = uint8_t(((c0 >> 5) & 63) * 255 / 63);
            pal[0][2] = uint8_t((c0 & 31) * 255 / 31);
            pal[1][0] = uint8_t(((c1 >> 11) & 31) * 255 / 31);
            pal[1][1] = uint8_t(((c1 >> 5) & 63) * 255 / 63);
            pal[1][2] = uint8_t((c1 & 31) * 255 / 31);
            for (int k = 0; k < 3; ++k) {
                pal[2][k] = uint8_t((2 * int(pal[0][k]) + int(pal[1][k])) / 3);
                pal[3][k] = uint8_t((int(pal[0][k]) + 2 * int(pal[1][k])) / 3);
            }
            const uint32_t cbits = uint32_t(blk[12]) | (uint32_t(blk[13]) << 8) |
                                   (uint32_t(blk[14]) << 16) | (uint32_t(blk[15]) << 24);
            for (int py = 0; py < 4; ++py) {
                const int gy = by * 4 + py;
                if (gy < y || gy >= y + crop_h) continue;
                for (int px = 0; px < 4; ++px) {
                    const int gx = bx * 4 + px;
                    if (gx < x || gx >= x + crop_w) continue;
                    const int idx = py * 4 + px;
                    const uint8_t a = apal[(abits >> (3 * idx)) & 7u];
                    const uint32_t ci = (cbits >> (2 * idx)) & 3u;
                    uint8_t *dst = img.bgra.data() + (size_t(gy - y) * size_t(crop_w) + size_t(gx - x)) * 4u;
                    dst[0] = uint8_t((uint32_t(pal[ci][2]) * a + 127u) / 255u); // B
                    dst[1] = uint8_t((uint32_t(pal[ci][1]) * a + 127u) / 255u); // G
                    dst[2] = uint8_t((uint32_t(pal[ci][0]) * a + 127u) / 255u); // R
                    dst[3] = a;
                }
            }
        }
    }
    return img;
}

RawAtlasSet load_disc_ui_atlases(const char *vfs_root, const char *lang_hint) {
    RawAtlasSet out;
    if (!vfs_root || !*vfs_root) return out;
    const std::string bin_path = bakugan::resolve_d00_bin_path(vfs_root);
    if (bin_path.empty()) return out;
    std::filesystem::path arc_path(bin_path);
    arc_path.replace_filename("D00.ARC");
    std::error_code ec;
    if (!std::filesystem::is_regular_file(arc_path, ec)) return out;

    std::vector<uint8_t> paa;
    if (!bakugan::d00_detail::read_file_bytes(bin_path, paa)) return out;

    const std::string suffix = (lang_hint && *lang_hint) ? std::string(lang_hint) : default_lang_suffix();
    auto candidates = [&](const char *folder, const char *stem) {
        std::vector<std::string> list;
        if (!suffix.empty()) list.push_back(std::string("spani/") + folder + "/" + stem + suffix + ".dat");
        list.push_back(std::string("spani/") + folder + "/" + stem + ".dat");
        list.push_back(std::string("spani/") + folder + "/" + stem + "_spa.dat");
        return list;
    };

    PaaEntry entry{};
    std::vector<uint8_t> raw;
    if (find_paa_entry(paa, candidates("main", "main"), entry) && read_arc_entry(arc_path, entry, raw)) {
        const auto dec = decompress_segs(raw.data(), raw.size());
        GtfInfo gtf{};
        if (find_par_gtf(dec, "main_256.gtf", gtf) && gtf.width >= 1024 && gtf.height >= 2048) {
            out.menu_bar_blue = decode_dxt5_crop(gtf.level0, gtf.width, gtf.height, 411, 1518, 483, 93);
            out.menu_bar_gray = decode_dxt5_crop(gtf.level0, gtf.width, gtf.height, 404, 1620, 483, 93);
            out.timer_ring_blue = decode_dxt5_crop(gtf.level0, gtf.width, gtf.height, 528, 31, 434, 444);
            out.timer_ring_silver = decode_dxt5_crop(gtf.level0, gtf.width, gtf.height, 536, 1018, 487, 482);
        }
    }
    if (find_paa_entry(paa, candidates("common", "common"), entry) && read_arc_entry(arc_path, entry, raw)) {
        const auto dec = decompress_segs(raw.data(), raw.size());
        GtfInfo gtf{};
        if (find_par_gtf(dec, "common_256.gtf", gtf) && gtf.width >= 256 && gtf.height >= 512) {
            for (int i = 0; i < 4; ++i)
                out.player_badges[i] = decode_dxt5_crop(gtf.level0, gtf.width, gtf.height, 2, 147 + i * 38, 125, 38);
        }
    }
    out.loaded = out.menu_bar_blue.valid() && out.menu_bar_gray.valid();
    return out;
}

static std::unique_ptr<Gdiplus::Bitmap> make_bitmap(const ImageRgba &src) {
    if (!src.valid()) return nullptr;
    auto bmp = std::make_unique<Gdiplus::Bitmap>(src.width, src.height, PixelFormat32bppPARGB);
    if (!bmp || bmp->GetLastStatus() != Gdiplus::Ok) return nullptr;
    Gdiplus::Rect rc(0, 0, src.width, src.height);
    Gdiplus::BitmapData bd{};
    if (bmp->LockBits(&rc, Gdiplus::ImageLockModeWrite, PixelFormat32bppPARGB, &bd) != Gdiplus::Ok)
        return nullptr;
    for (int y = 0; y < src.height; ++y) {
        std::memcpy(static_cast<uint8_t *>(bd.Scan0) + size_t(y) * size_t(bd.Stride),
                    src.bgra.data() + size_t(y) * size_t(src.width) * 4u,
                    size_t(src.width) * 4u);
    }
    bmp->UnlockBits(&bd);
    return bmp;
}

GdiAtlasSet build_gdi_atlases(const RawAtlasSet &raw) {
    GdiAtlasSet out;
    out.menu_bar_blue = make_bitmap(raw.menu_bar_blue);
    out.menu_bar_gray = make_bitmap(raw.menu_bar_gray);
    out.timer_ring_blue = make_bitmap(raw.timer_ring_blue);
    out.timer_ring_silver = make_bitmap(raw.timer_ring_silver);
    for (int i = 0; i < 4; ++i)
        out.player_badges[i] = make_bitmap(raw.player_badges[i]);
    out.loaded = out.menu_bar_blue != nullptr && out.menu_bar_gray != nullptr;
    return out;
}

const wchar_t *main_16_multiplayer_label_for_hash(uint64_t content_hash) {
    switch (content_hash) {
        case 0xaebae7ec12dc387cULL: return L"MULTIPLAYER";     // EN (main.dat)
        case 0x453e68e4dd5ce804ULL: return L"MULTIJUGADOR";    // ES (main_spa.dat)
        case 0x7cd495ca0ecf91bcULL: return L"MULTIJOUEUR";     // FR (main_fre.dat)
        case 0x63451bdfa11bf658ULL: return L"MEHRSPIELER";     // DE (main_ger.dat)
        case 0xc9d9de314c71ae8eULL: return L"MULTIGIOCATORE";  // IT (main_ita.dat)
        case 0x68fe88b702b88ef8ULL: return L"MULTIPLAYER";     // NL (main_dut.dat)
        case 0xac2722e5d01c616bULL: return L"FLERSPELARE";     // SV (main_swe.dat)
        default: return nullptr;
    }
}

namespace {

void decode_dxt5_full_rgba8(const uint8_t *src, uint32_t w, uint32_t h,
                            uint32_t row_bytes, uint32_t rows,
                            std::vector<uint8_t> &rgba) {
    rgba.assign(size_t(w) * size_t(h) * 4u, 0);
    const uint32_t bw = (w + 3u) / 4u;
    const uint32_t bh = (h + 3u) / 4u;
    const uint32_t stride = row_bytes >= bw * 16u ? row_bytes : bw * 16u;
    const uint32_t max_by = rows > 0 && rows < bh ? rows : bh;

    for (uint32_t by = 0; by < max_by; ++by) {
        const uint8_t *row_ptr = src + size_t(by) * size_t(stride);
        for (uint32_t bx = 0; bx < bw; ++bx) {
            const uint8_t *blk = row_ptr + size_t(bx) * 16u;
            uint8_t a_pal[8];
            a_pal[0] = blk[0];
            a_pal[1] = blk[1];
            if (a_pal[0] > a_pal[1]) {
                for (int i = 1; i <= 6; ++i)
                    a_pal[i + 1] = uint8_t(((7 - i) * a_pal[0] + i * a_pal[1]) / 7);
            } else {
                for (int i = 1; i <= 4; ++i)
                    a_pal[i + 1] = uint8_t(((5 - i) * a_pal[0] + i * a_pal[1]) / 5);
                a_pal[6] = 0;
                a_pal[7] = 255;
            }
            uint64_t abits = 0;
            for (int i = 0; i < 6; ++i) abits |= uint64_t(blk[2 + i]) << (8 * i);

            const uint16_t c0 = uint16_t(blk[8] | (uint16_t(blk[9]) << 8));
            const uint16_t c1 = uint16_t(blk[10] | (uint16_t(blk[11]) << 8));
            uint8_t c_pal[4][3];
            auto unpack565 = [](uint16_t c, uint8_t out_rgb[3]) {
                out_rgb[0] = uint8_t(((c >> 11) & 31u) * 255u / 31u);
                out_rgb[1] = uint8_t(((c >> 5) & 63u) * 255u / 63u);
                out_rgb[2] = uint8_t((c & 31u) * 255u / 31u);
            };
            unpack565(c0, c_pal[0]);
            unpack565(c1, c_pal[1]);
            for (int ch = 0; ch < 3; ++ch) {
                c_pal[2][ch] = uint8_t((2u * c_pal[0][ch] + c_pal[1][ch]) / 3u);
                c_pal[3][ch] = uint8_t((c_pal[0][ch] + 2u * c_pal[1][ch]) / 3u);
            }
            const uint32_t cbits = uint32_t(blk[12]) | (uint32_t(blk[13]) << 8) |
                                   (uint32_t(blk[14]) << 16) | (uint32_t(blk[15]) << 24);

            for (uint32_t py = 0; py < 4u; ++py) {
                const uint32_t y = by * 4u + py;
                if (y >= h) continue;
                for (uint32_t px = 0; px < 4u; ++px) {
                    const uint32_t x = bx * 4u + px;
                    if (x >= w) continue;
                    const uint32_t idx = py * 4u + px;
                    const uint8_t a = a_pal[(abits >> (3u * idx)) & 7u];
                    const uint32_t ci = (cbits >> (2u * idx)) & 3u;
                    uint8_t *dst = rgba.data() + (size_t(y) * size_t(w) + size_t(x)) * 4u;
                    dst[0] = c_pal[ci][0];
                    dst[1] = c_pal[ci][1];
                    dst[2] = c_pal[ci][2];
                    dst[3] = a;
                }
            }
        }
    }
}

void ensure_gdiplus_for_patch() {
    static ULONG_PTR s_token = 0;
    if (s_token == 0) {
        Gdiplus::GdiplusStartupInput in;
        Gdiplus::GdiplusStartup(&s_token, &in, nullptr);
    }
}

void render_main_16_row3(std::vector<uint8_t> &rgba, const wchar_t *label) {
    // Row 3 in main_16.gtf occupies y = 135..178 (44px slot, 45px pitch):
    // Left  [0..473]:   unselected solid dark bold italic label.
    // Right [474..947]: selected white-to-silver bold italic label with heavy black outline.
    constexpr int kSlotY = 134;
    constexpr int kSlotW = 948;
    constexpr int kSlotH = 45;
    constexpr int kAtlasW = 1024;

    ensure_gdiplus_for_patch();

    Gdiplus::Bitmap bmp(kSlotW, kSlotH, PixelFormat32bppARGB);
    if (bmp.GetLastStatus() != Gdiplus::Ok) return;
    {
        Gdiplus::Graphics gr(&bmp);
        gr.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        gr.SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAliasGridFit);
        gr.Clear(Gdiplus::Color(0, 0, 0, 0));

        Gdiplus::FontFamily family(L"Arial");
        Gdiplus::StringFormat fmt;
        fmt.SetAlignment(Gdiplus::StringAlignmentNear);
        fmt.SetLineAlignment(Gdiplus::StringAlignmentCenter);
        fmt.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);

        // Slight horizontal stretch (1.12x) to match the wide sci-fi typography of BATTLE ARENA / OPTIONS.
        const size_t len = std::wcslen(label);
        const float font_px = len > 12 ? 30.0f : 33.0f;
        const float stretch_x = len > 12 ? 1.05f : 1.12f;

        auto draw_col = [&](float origin_x, bool selected) {
            gr.SetClip(Gdiplus::RectF(origin_x, 0.0f, 474.0f, float(kSlotH)));
            Gdiplus::GraphicsPath path;
            path.AddString(label, -1, &family, Gdiplus::FontStyleBoldItalic, font_px,
                           Gdiplus::RectF(0.0f, 1.0f, 460.0f / stretch_x, float(kSlotH) - 2.0f), &fmt);
            Gdiplus::Matrix xform;
            xform.Translate(origin_x + 3.0f, 0.0f);
            xform.Scale(stretch_x, 1.0f);
            path.Transform(&xform);

            if (!selected) {
                // Unselected MainMenu labels (STORY, BATTLE ARENA, TUTORIAL, OPTIONS) have
                // a dark fill framed by a crisp white outer contour.
                Gdiplus::Pen glow(Gdiplus::Color(115, 255, 255, 255), 6.5f);
                glow.SetLineJoin(Gdiplus::LineJoinRound);
                gr.DrawPath(&glow, &path);

                Gdiplus::Pen outline(Gdiplus::Color(255, 245, 248, 255), 4.4f);
                outline.SetLineJoin(Gdiplus::LineJoinRound);
                gr.DrawPath(&outline, &path);

                Gdiplus::SolidBrush black(Gdiplus::Color(255, 10, 12, 16));
                gr.FillPath(&black, &path);
            } else {
                // Soft outer dark shadow + crisp thick black outline + bright metallic white fill.
                Gdiplus::Pen glow(Gdiplus::Color(150, 0, 0, 0), 7.5f);
                glow.SetLineJoin(Gdiplus::LineJoinRound);
                gr.DrawPath(&glow, &path);

                Gdiplus::Pen outline(Gdiplus::Color(255, 0, 0, 0), 4.6f);
                outline.SetLineJoin(Gdiplus::LineJoinRound);
                gr.DrawPath(&outline, &path);

                Gdiplus::LinearGradientBrush fill(
                    Gdiplus::PointF(0.0f, 4.0f), Gdiplus::PointF(0.0f, float(kSlotH) - 4.0f),
                    Gdiplus::Color(255, 255, 255, 255), Gdiplus::Color(255, 212, 220, 232));
                gr.FillPath(&fill, &path);
            }
            gr.ResetClip();
        };

        draw_col(0.0f, false);
        draw_col(474.0f, true);
    }

    Gdiplus::Rect rc(0, 0, kSlotW, kSlotH);
    Gdiplus::BitmapData bd{};
    if (bmp.LockBits(&rc, Gdiplus::ImageLockModeRead, PixelFormat32bppARGB, &bd) != Gdiplus::Ok)
        return;

    for (int y = 0; y < kSlotH; ++y) {
        const uint8_t *src_row = static_cast<const uint8_t *>(bd.Scan0) + size_t(y) * size_t(bd.Stride);
        uint8_t *dst_row = rgba.data() + size_t(kSlotY + y) * size_t(kAtlasW) * 4u;
        for (int x = 0; x < kSlotW; ++x) {
            // Convert straight BGRA (GDI+ ARGB) -> straight RGBA8 (DXGI_FORMAT_R8G8B8A8_UNORM).
            dst_row[x * 4 + 0] = src_row[x * 4 + 2];
            dst_row[x * 4 + 1] = src_row[x * 4 + 1];
            dst_row[x * 4 + 2] = src_row[x * 4 + 0];
            dst_row[x * 4 + 3] = src_row[x * 4 + 3];
        }
    }
    bmp.UnlockBits(&bd);
}

} // namespace

const uint8_t *patch_extra_hud(uint64_t, uint32_t w, uint32_t h,
                                          uint32_t base_format, const uint8_t *src,
                                          uint32_t row_bytes, uint32_t rows) {
    if (w != 1024u || h != 1024u || base_format != 0x88u || !src)
        return nullptr;
    // game.dat, g_256_3.gtf. The same block identifies the HUD atlas in
    // all eight PAL layouts. Only replace the occupied 150x150 UV cells.
    static constexpr uint8_t hud_block[] = {
        255,255,0,0,0,0,0,0,236,106,163,24,128,92,39,1,
        255,255,0,0,0,0,0,0,10,123,163,24,87,47,0,0
    };
    if (extras::enabled && row_bytes >= 4096 && rows >= 256 &&
        !std::memcmp(src + 16*row_bytes + 160, hud_block, sizeof hud_block)) {
        static thread_local std::vector<uint8_t> hud;
        static thread_local std::vector<uint8_t> icons[3];
        constexpr unsigned x[] = {0,150,300,0,150,150,300,0,300,0,150,300,0,150,300,540};
        constexpr unsigned y[] = {0,0,0,190,190,430,430,590,190,430,590,590,750,750,750,16};
        hud.clear();
        for (unsigned team = 0; team < 16; ++team) {
            const auto actor = extras::actor_for_deck(team);
            if (!actor || actor > extras::HalG) continue;
            auto& icon = icons[actor];
            if (icon.empty()) {
                const auto dir = d00_detail::get_env_string("PS3_EXTRA_PLAYERS");
                d00_detail::read_file_bytes(std::filesystem::path(dir) / "selector" /
                    (actor == extras::Alice ? "alice.rgba" : "hal_g.rgba"), icon);
            }
            if (icon.size() != 150*150*4) continue;
            if (hud.empty()) decode_dxt5_full_rgba8(src, w, h, row_bytes, rows, hud);
            for (unsigned row = 0; row < 150; ++row)
                std::memcpy(hud.data() + ((y[team]+row)*1024+x[team])*4, icon.data()+row*600, 600);
        }
        return hud.empty() ? nullptr : hud.data();
    }
    return nullptr;
}

const uint8_t *patch_main_16_gtf_override(uint64_t content_hash, uint32_t w, uint32_t h,
                                          uint32_t base_format, const uint8_t *src,
                                          uint32_t row_bytes, uint32_t rows) {
    if (w != 1024u || h != 1024u || base_format != 0x88u || !src)
        return nullptr;
    if (const auto* hud = patch_extra_hud(content_hash, w, h, base_format, src, row_bytes, rows))
        return hud;
    const wchar_t *label = main_16_multiplayer_label_for_hash(content_hash);
    if (!label)
        return nullptr;

    static std::mutex s_mtx;
    static std::unordered_map<uint64_t, std::vector<uint8_t>> s_cache;
    std::lock_guard<std::mutex> lk(s_mtx);
    auto it = s_cache.find(content_hash);
    if (it != s_cache.end())
        return it->second.data();

    std::vector<uint8_t> rgba;
    decode_dxt5_full_rgba8(src, w, h, row_bytes, rows, rgba);
    render_main_16_row3(rgba, label);
    auto [ins, ok] = s_cache.emplace(content_hash, std::move(rgba));
    return ins->second.data();
}

} // namespace bakugan::ui
