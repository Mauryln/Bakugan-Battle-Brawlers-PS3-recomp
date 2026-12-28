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

#define BAKUGAN_GAME_PLUGIN_API_VERSION 1u
#define BAKUGAN_GAME_PLUGIN_ENTRY "bakugan_game_plugin_v1"

typedef struct BakuganGameHostApi {
    uint32_t api_version;
    uint32_t struct_size;
    const char *host_version;
    const char *title_id;
    int is_ntscu;
    uint8_t *vm_base;
    size_t vm_size;
    const char *vfs_root;
    const wchar_t *data_root;
    void (*log)(int level, const char *message);
    int (*set_d00_overlay_dir)(const char *dir_utf8);
    int (*read_player_ini)(const wchar_t *section, const wchar_t *key,
                           wchar_t *out, size_t out_cap);
} BakuganGameHostApi;

typedef int (*BakuganGamePluginInitFn)(const BakuganGameHostApi *host,
                                       const wchar_t *mod_dir);

#ifdef __cplusplus
}
#endif
