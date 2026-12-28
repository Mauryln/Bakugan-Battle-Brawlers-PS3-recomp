#pragma once

#include <cstdint>

namespace bakugan {

struct SpaniHeaderCheck {
    bool valid = false;
    uint32_t w0 = 0;
    uint32_t w1 = 0;
    uint32_t section0_size = 0;
    uint32_t alloc_size = 0;
    const char *reason = "ok";
};

/* Validates the 2-word SPANI header consumed by CSpaniFile::Load (0x002A0C0C),
 * which computes alloc_size = total_size - (w1 - w0) without bounds checks. */
inline SpaniHeaderCheck validate_spani_header(uint32_t total_size, uint32_t w0, uint32_t w1) {
    SpaniHeaderCheck out{};
    out.w0 = w0;
    out.w1 = w1;
    if (total_size < 8u) {
        out.reason = "total_size<8";
        return out;
    }
    if (w0 == 0x73656773u) { // "segs" compressed container still undecompressed
        out.reason = "undecompressed_segs";
        out.alloc_size = total_size - (w1 - w0);
        return out;
    }
    if (w0 > w1) {
        out.reason = "w0>w1";
        out.alloc_size = total_size - (w1 - w0);
        return out;
    }
    const uint32_t diff = w1 - w0;
    out.section0_size = diff;
    if (diff > total_size) {
        out.reason = "diff>total_size";
        out.alloc_size = total_size - diff;
        return out;
    }
    out.alloc_size = total_size - diff;
    out.valid = true;
    return out;
}

} // namespace bakugan
