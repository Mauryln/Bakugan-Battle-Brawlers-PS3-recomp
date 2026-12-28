#include "../../bakugan-recomp/spani_guard.h"

#include <cstdio>
#include <cstdlib>

namespace {

int g_failures = 0;

void check(bool cond, const char *msg) {
    if (!cond) {
        std::fprintf(stderr, "FAIL: %s\n", msg);
        ++g_failures;
    }
}

} // namespace

int main() {
    // Valid SPANI header: section 0 [0x10..0x1000), section 1 [0x1000..0x2000)
    {
        const auto r = bakugan::validate_spani_header(0x2000u, 0x10u, 0x1000u);
        check(r.valid, "valid standard header");
        check(r.section0_size == 0xFF0u, "section0 size");
        check(r.alloc_size == 0x1010u, "alloc size");
    }

    // Valid boundary: empty section 0 (w0 == w1)
    {
        const auto r = bakugan::validate_spani_header(0x400u, 0x20u, 0x20u);
        check(r.valid, "valid w0 == w1");
        check(r.alloc_size == 0x400u, "alloc size when w0 == w1");
    }

    // Valid boundary: section 0 spans entire payload (w1 - w0 == total_size)
    {
        const auto r = bakugan::validate_spani_header(0x100u, 0x10u, 0x110u);
        check(r.valid, "valid diff == total_size");
        check(r.alloc_size == 0u, "alloc size 0");
    }

    // Invalid: truncated buffer (< 8 bytes)
    {
        const auto r = bakugan::validate_spani_header(4u, 0u, 0u);
        check(!r.valid, "reject total_size < 8");
    }

    // Invalid: undecompressed segs container ("segs" = 0x73656773)
    {
        const auto r = bakugan::validate_spani_header(0x20330u, 0x73656773u, 0x00050007u);
        check(!r.valid, "reject undecompressed segs");
    }

    // Invalid: w0 > w1 (causes 32-bit wrap to huge allocation)
    {
        const auto r = bakugan::validate_spani_header(0x1000u, 0x200u, 0x100u);
        check(!r.valid, "reject w0 > w1");
    }

    // Invalid: w1 - w0 > total_size (causes unsigned underflow near 4 GiB)
    {
        const auto r = bakugan::validate_spani_header(0x1000u, 0x10u, 0x2000u);
        check(!r.valid, "reject diff > total_size");
    }

    if (g_failures != 0) {
        std::fprintf(stderr, "spani_guard_test: %d failure(s)\n", g_failures);
        return 1;
    }
    std::printf("PASS spani_guard_test\n");
    return 0;
}
