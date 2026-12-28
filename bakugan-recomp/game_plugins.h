#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace bakugan::game_plugins {

struct PluginStatus {
    std::string id;
    std::string version;
    std::string dll;
    bool loaded = false;
    std::string error;
};

struct InitOptions {
    std::filesystem::path data_root;
    std::filesystem::path exe_dir;
    std::string host_version;
    std::string title_id;
    bool is_ntscu = false;
    uint8_t *vm_base = nullptr;
    size_t vm_size = 0;
    std::string vfs_root;
    std::string disabled_plugins_csv;
    bool arena_continua_opt_in = false;
};

void initialize(const InitOptions &opts);
void shutdown();
const std::vector<PluginStatus> &statuses();

} // namespace bakugan::game_plugins
