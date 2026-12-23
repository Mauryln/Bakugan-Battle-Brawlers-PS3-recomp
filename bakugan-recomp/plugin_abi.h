#pragma once

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define BAKUGAN_PLUGIN_API_VERSION 1u
#define BAKUGAN_LAUNCHER_PLUGIN_ENTRY "bakugan_launcher_plugin_v1"

/* Colours use 0x00RRGGBB. */
typedef struct BakuganThemePalette {
    uint32_t base;
    uint32_t panel;
    uint32_t field;
    uint32_t border;
    uint32_t text;
    uint32_t muted;
    uint32_t accent;
    uint32_t highlight;
    uint32_t header_start;
    uint32_t header_end;
    uint32_t primary;
    uint32_t primary_hover;
    uint32_t primary_pressed;
    uint32_t secondary_hover;
    uint32_t secondary_pressed;
    uint32_t selected;
    uint32_t disabled_text;
} BakuganThemePalette;

typedef struct BakuganLauncherTheme {
    const char *id;
    const char *name;
    const BakuganThemePalette *palette;
} BakuganLauncherTheme;

typedef struct BakuganLauncherLocale {
    const char *code;
    const char *label;
    /* Returns UTF-8 for the canonical English string, or NULL/empty to fall back. */
    const char *(*translate)(const char *english);
} BakuganLauncherLocale;

typedef struct BakuganLauncherLanguage {
    const char *code;
    const char *label;
} BakuganLauncherLanguage;

typedef struct BakuganLauncherHostApi {
    uint32_t api_version;
    uint32_t struct_size;
    const char *host_version;
    void (*log)(int level, const char *message);
    int (*register_theme)(const BakuganLauncherTheme *theme);
    int (*register_locale)(const BakuganLauncherLocale *locale);
    int (*register_game_language)(const BakuganLauncherLanguage *language);
} BakuganLauncherHostApi;

typedef int (*BakuganLauncherPluginInitFn)(const BakuganLauncherHostApi *host,
                                           const wchar_t *mod_dir);

#ifdef __cplusplus
}
#endif
