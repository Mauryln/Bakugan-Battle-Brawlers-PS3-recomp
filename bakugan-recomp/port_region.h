#pragma once
#include <cstdint>

/* Region of the lifted executable. The port compiles once per supported disc:
 *   EU = BLES00758 (default)   US = BLUS30356
 * The two builds are the same game with a 0x70-byte layout delta; see
 * docs/NTSCU_BLUS30356.md for the verified address map. */
#if defined(BAKUGAN_NTSCU)
#  define BAKUGAN_REGION_IS_NTSCU 1
#  define BAKUGAN_TITLE_ID "BLUS30356"
#else
#  define BAKUGAN_REGION_IS_NTSCU 0
#  define BAKUGAN_TITLE_ID "BLES00758"
#endif

namespace bakugan {

/* Guest virtual address in the EU ELF -> the same object in the compiled
 * region's ELF.
 *
 * BLUS30356 is the same build as BLES00758 except for one recompiled function
 * at 0x2B412C (US is 0x74 bytes shorter there, and a small function at
 * 0x2B47D4 gains 4 bytes back). Everything between 0x2B47E0 and 0x64C400
 * shifts down by 0x70; the SPU image container (0x64C400..0x67A3C0) is 0x80
 * lower because of its 0x80 alignment; the second PT_LOAD (0x680000 onwards)
 * keeps its addresses. The port never references an address inside
 * 0x2B412C..0x2B47E0, so the mapping is total for the addresses it uses. */
constexpr uint32_t port_va(uint32_t eu)
{
#if BAKUGAN_REGION_IS_NTSCU
    if (eu < 0x2B412Cu)
        return eu;
    if (eu < 0x2B47E0u)
        return eu; /* inside the recompiled function: do not reference */
    if (eu < 0x64C400u)
        return eu - 0x70u;
    if (eu < 0x67A3C0u)
        return eu - 0x80u;
#endif
    return eu;
}

} // namespace bakugan
