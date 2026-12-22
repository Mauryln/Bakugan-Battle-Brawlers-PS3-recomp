#pragma once

#include <cstddef>
#include <cstdint>

struct ppu_context;

namespace bakugan::challenge_plugin {

inline constexpr uint32_t kApiVersion = 1u;

struct HostApi {
    uint32_t api_version;
    uint32_t is_ntscu;
    uint8_t *vm_base;
    size_t vm_size;
    void (*register_ppu_hook)(uint64_t guest_va, void (*fn)(ppu_context *));
    uint32_t (*port_va)(uint32_t eu_va);
};

struct PluginApi {
    uint32_t api_version;
    void (*init)(const wchar_t *data_root, const HostApi *host, int mode, uint32_t seed);
    void (*install_hooks)(const HostApi *host);
    void (*on_battle_tick)(uint32_t battle_self, uint32_t app_va, uint32_t save_va);
    // Return 1 to block upgrade, 0 to allow normal upgrade.
    int (*on_upgrade_check)(uint32_t entry_va);
    // Return 1 if plugin handled/blocked the store tx (and set ctx->gpr[3]), 0 to run original.
    int (*on_store_tx)(ppu_context *ctx, uint32_t mode_task);
    void (*on_savedata_complete)(int is_save, const char *dir_name, const char *save_path);
};

using GetApiFn = const PluginApi *(*)(void);

} // namespace bakugan::challenge_plugin
