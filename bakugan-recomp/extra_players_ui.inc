#include "extra_players.h"

namespace bakugan::extras {
static bool visible(unsigned flip)
{
    const auto last = last_flip.load();
    return enabled && last && flip - last <= 8 && !online_ui::overlay_is_visible();
}

static bool input(unsigned msg, unsigned long long wp, long long lp,
                  const rsx_d3d12_output_rect& rect)
{
    if (!enabled || !available || !visible(cellGcm_flip_request_count())) return false;
    unsigned item;
    if (msg == WM_KEYDOWN && wp >= VK_F6 && wp <= VK_F8) {
        if (lp & (1LL << 30)) return true;
        item = unsigned(wp - VK_F6);
    } else if (msg == WM_LBUTTONDOWN && rect.width && rect.height) {
        const float x = (GET_X_LPARAM(lp) - float(rect.x)) * 1280.f / rect.width;
        const float y = (GET_Y_LPARAM(lp) - float(rect.y)) * 1280.f / rect.width;
        item = hit_tile(x, y);
        if (!item) return false;
    } else return false;
    const auto p = focus.load();
    if (!item) {
        for (unsigned i = 1; i <= 4; ++i) {
            const unsigned next = (p + i) % 4;
            if (available & (1u << next)) {
                focus = next;
                break;
            }
        }
    } else {
        request = (p << 8) | item;
    }
    return true;
}
}
