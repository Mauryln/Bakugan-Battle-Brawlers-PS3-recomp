#pragma once

#include <cstdint>
#include <filesystem>
#include <string>

namespace arena31::overlay {

bool prepare(const std::filesystem::path& mod_dir, const std::string& vfs_root,
             const std::filesystem::path& merge_female_dir, uint32_t& mask, std::string& error);
bool read_mask(const std::filesystem::path& mod_dir, uint32_t& mask);

} // namespace arena31::overlay
