#include "plugin_abi.h"

namespace {

constexpr BakuganThemePalette kTokyoNight{
    0x16161E, 0x1F2335, 0x24283B, 0x3B4261, 0xC0CAF5, 0x9AA5CE,
    0x7AA2F7, 0x7DCFFF, 0x1F2335, 0x16161E, 0x3D59A1, 0x4C6FC9,
    0x2F457F, 0x2A3050, 0x22283F, 0x2D3F75, 0x565F89,
};

constexpr BakuganThemePalette kTokyoNightStorm{
    0x24283B, 0x1F2335, 0x292E42, 0x3B4261, 0xC0CAF5, 0x9AA5CE,
    0x7AA2F7, 0xBB9AF7, 0x2A2F45, 0x1A1B26, 0x3D59A1, 0x4C6FC9,
    0x2F457F, 0x2F3554, 0x262B44, 0x33467E, 0x565F89,
};

} // namespace

extern "C" __declspec(dllexport) int bakugan_launcher_plugin_v1(
    const BakuganLauncherHostApi *host, const wchar_t *) {
    if (!host || host->api_version != BAKUGAN_PLUGIN_API_VERSION || !host->register_theme)
        return 1;
    const BakuganLauncherTheme themes[] = {
        {"tokyo_night", "Tokyo Night", &kTokyoNight},
        {"tokyo_night_storm", "Tokyo Night Storm", &kTokyoNightStorm},
    };
    for (const auto &theme : themes) {
        if (!host->register_theme(&theme))
            return 2;
    }
    return 0;
}
