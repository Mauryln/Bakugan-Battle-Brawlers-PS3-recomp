#include "plugin_abi.h"
#include <cstring>

namespace {
const char *translate(const char *english) {
    if (!english)
        return nullptr;
    if (std::strcmp(english, "Settings") == 0)
        return "Configurações";
    if (std::strcmp(english, "Save settings") == 0)
        return "Salvar configurações";
    return nullptr;
}
} // namespace

extern "C" __declspec(dllexport) int bakugan_launcher_plugin_v1(
    const BakuganLauncherHostApi *host, const wchar_t *) {
    if (!host || host->api_version != BAKUGAN_PLUGIN_API_VERSION ||
        !host->register_locale || !host->register_game_language || !host->log)
        return 1;
    host->log(0, "test locale plugin loaded");
    const BakuganLauncherLocale locale{"pt-br", "Português (BR)", &translate};
    const BakuganLauncherLanguage language{"pt-br", "Português (BR)"};
    if (!host->register_locale(&locale) || !host->register_game_language(&language))
        return 2;
    return 0;
}
