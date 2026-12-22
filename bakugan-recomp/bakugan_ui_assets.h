#pragma once
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace Gdiplus {
class Bitmap;
}

namespace bakugan::ui {

// Pure decoded BGRA image (row-major, premultiplied alpha) extracted at runtime
// from the player's own D00.BIN/D00.ARC. Kept independent of GDI+ so unit tests
// can validate PAA/segs/PAR/GTF/DXT5 extraction headlessly.
struct ImageRgba {
    int width = 0;
    int height = 0;
    std::vector<uint8_t> bgra; // width * height * 4 (premultiplied BGRA)
    bool valid() const { return width > 0 && height > 0 && bgra.size() == size_t(width) * size_t(height) * 4u; }
};

struct RawAtlasSet {
    ImageRgba menu_bar_blue;
    ImageRgba menu_bar_gray;
    ImageRgba timer_ring_blue;
    ImageRgba timer_ring_silver;
    ImageRgba player_badges[4]; // J1 blue, J2 red, J3 green, J4 yellow
    bool loaded = false;
};

// Decompress a PS3 "segs" container using raw deflate (RFC 1951).
std::vector<uint8_t> decompress_segs(const uint8_t *data, size_t size);

// Decode a rectangular region of a DXT5 (RSX base format 0x88) texture to premultiplied BGRA.
ImageRgba decode_dxt5_crop(const uint8_t *blocks, int tex_w, int tex_h,
                           int x, int y, int crop_w, int crop_h);

// Extract menu/common UI sprites from the disc dump under vfs_root (PAL or NTSC-U).
RawAtlasSet load_disc_ui_atlases(const char *vfs_root, const char *lang_hint = nullptr);

struct GdiAtlasSet {
    std::unique_ptr<Gdiplus::Bitmap> menu_bar_blue;
    std::unique_ptr<Gdiplus::Bitmap> menu_bar_gray;
    std::unique_ptr<Gdiplus::Bitmap> timer_ring_blue;
    std::unique_ptr<Gdiplus::Bitmap> timer_ring_silver;
    std::unique_ptr<Gdiplus::Bitmap> player_badges[4];
    bool loaded = false;
};

GdiAtlasSet build_gdi_atlases(const RawAtlasSet &raw);

// Returns localized "MULTIPLAYER" label if content_hash matches one of the 7
// main_16.gtf language atlases, or nullptr otherwise.
const wchar_t *main_16_multiplayer_label_for_hash(uint64_t content_hash);

// Runtime RSX texture override callback: decodes the guest's 1024x1024 DXT5
// main_16.gtf to RGBA8 and replaces only the Row 3 ("MY ROOM" / "MI SALA")
// unselected + selected label slots with localized "MULTIPLAYER".
const uint8_t *patch_main_16_gtf_override(uint64_t content_hash, uint32_t w, uint32_t h,
                                          uint32_t base_format, const uint8_t *src,
                                          uint32_t row_bytes, uint32_t rows);
const uint8_t *patch_extra_hud(uint64_t content_hash, uint32_t w, uint32_t h,
                                          uint32_t base_format, const uint8_t *src,
                                          uint32_t row_bytes, uint32_t rows);

} // namespace bakugan::ui
