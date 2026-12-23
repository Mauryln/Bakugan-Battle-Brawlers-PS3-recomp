#pragma once

#include "d00_overlay.h"
#include <algorithm>
#include <array>
#include <filesystem>
#include <string>
#include <utility>
#include <vector>

namespace bakugan::female_mc {

inline bool is_enabled() {
    const std::string value = d00_detail::get_env_string("PS3_MOD_FEMALE_MC");
    if (value.empty()) return false;
    std::string lower;
    for (char c : value)
        lower.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
    return !(lower == "0" || lower == "off" || lower == "false" || lower == "no");
}

inline std::string resolve_dir(const char *vfs_root) {
    std::error_code ec;
    if (const std::string env_dir = d00_detail::get_env_string("PS3_MOD_FEMALE_MC_DIR"); !env_dir.empty()) {
        const std::filesystem::path p(env_dir);
        if (std::filesystem::is_directory(p, ec))
            return p.string();
    }
    std::vector<std::filesystem::path> candidates;
    candidates.emplace_back(std::filesystem::path("bundled_mods") / "female_mc");
    if (const std::string la = d00_detail::get_env_string("LOCALAPPDATA"); !la.empty())
        candidates.emplace_back(std::filesystem::path(la) / "BakuganRecomp" / "mods" / "female_mc");
    if (vfs_root && *vfs_root) {
        const std::filesystem::path vr(vfs_root);
        candidates.emplace_back(vr / "mods" / "female_mc");
        candidates.emplace_back(vr.parent_path() / "mods" / "female_mc");
        candidates.emplace_back(vr.parent_path().parent_path() / "mods" / "female_mc");
    }
    const std::filesystem::path exe_dir = d00_detail::executable_dir();
    if (!exe_dir.empty()) {
        candidates.emplace_back(exe_dir / "bundled_mods" / "female_mc");
        candidates.emplace_back(exe_dir.parent_path() / "bundled_mods" / "female_mc");
        candidates.emplace_back(exe_dir / "mods" / "female_mc");
        candidates.emplace_back(exe_dir.parent_path() / "mods" / "female_mc");
        candidates.emplace_back(exe_dir.parent_path().parent_path() / "mods" / "female_mc");
        candidates.emplace_back(exe_dir.parent_path().parent_path() / "mods" / "female-mc" / "package" / "female_mc");
    }
    for (const auto &candidate : candidates) {
        if (!candidate.empty() && std::filesystem::is_directory(candidate, ec))
            return candidate.string();
    }
    return {};
}

inline bool mount(D00Overlay &archive, const std::string &bin_path, const std::string &mod_dir) {
    using namespace d00_detail;
    if (mod_dir.empty()) return false;
    const std::filesystem::path root(mod_dir);
    std::error_code ec;
    struct Item {
        uint32_t index;
        std::vector<uint8_t> bytes;
    };
    std::vector<Item> items;
    const auto d00_dir = root / "d00";
    if (!std::filesystem::is_directory(d00_dir, ec)) return false;
    for (const auto &entry : std::filesystem::directory_iterator(d00_dir, ec)) {
        if (!entry.is_regular_file(ec)) continue;
        uint32_t index = 0;
        if (!parse_index_filename(entry.path().filename().string(), index)) continue;
        std::vector<uint8_t> bytes;
        if (!read_file_bytes(entry.path(), bytes) || bytes.empty() ||
            bytes.size() > D00Overlay::kVirtualStride)
            return false;
        items.push_back({index, std::move(bytes)});
    }
    static constexpr std::array<const char *, 7> languages = {
        "english", "german", "french", "spanish", "italian", "dutch", "swedish"};
    static constexpr std::array<uint32_t, 7> voice_indices = {
        2131u, 2149u, 2167u, 2185u, 2203u, 2221u, 2239u};
    for (size_t i = 0; i < languages.size(); ++i) {
        const auto path = root / "voices" / languages[i] / "gv_hero.pas";
        std::vector<uint8_t> bytes;
        if (!std::filesystem::is_regular_file(path, ec) || !read_file_bytes(path, bytes) ||
            bytes.empty() || bytes.size() > D00Overlay::kVirtualStride)
            return false;
        items.push_back({voice_indices[i], std::move(bytes)});
    }
    if (items.empty()) return false;
    std::sort(items.begin(), items.end(), [](const Item &a, const Item &b) { return a.index < b.index; });
    for (size_t i = 1; i < items.size(); ++i)
        if (items[i].index == items[i - 1].index) return false;

    std::vector<uint8_t> bin;
    if (archive.active) bin = archive.d00_bin;
    else if (!read_file_bytes(bin_path, bin)) return false;
    if (bin.size() < 0x24u || std::memcmp(bin.data(), "PAA\0", 4) != 0) return false;
    const uint32_t count = read_be32(bin.data() + 0x08u);
    const size_t off_table = 0x20u + static_cast<size_t>(count) * 16u;
    if (!count || off_table + static_cast<size_t>(count) * 4u > bin.size()) return false;
    for (const auto &item : items) {
        if (item.index >= count) return false;
        const uint32_t size = read_be32(bin.data() + 0x20u + static_cast<size_t>(item.index) * 16u + 4u);
        const uint32_t arc = read_be32(bin.data() + off_table + static_cast<size_t>(item.index) * 4u);
        if (arc + size > static_cast<uint64_t>(D00Overlay::kVirtualBase)) return false;
    }
    const uint32_t base_2577 = read_be32(bin.data() + 0x20u + 2577u * 16u);
    if (base_2577 >= bin.size() ||
        std::strcmp(reinterpret_cast<const char *>(bin.data() + base_2577), "player/edit/base.bin") != 0)
        return false;

    struct Placement {
        size_t blob;
        uint32_t inner;
        uint32_t size;
        uint32_t index;
    };
    std::vector<std::vector<uint8_t>> blobs;
    std::vector<Placement> placements;
    std::vector<uint8_t> current;
    size_t current_blob = 0;
    for (const auto &item : items) {
        if (!current.empty() && current.size() + item.bytes.size() > D00Overlay::kVirtualStride) {
            blobs.push_back(std::move(current));
            current.clear();
            ++current_blob;
        }
        placements.push_back({current_blob, static_cast<uint32_t>(current.size()),
                              static_cast<uint32_t>(item.bytes.size()), item.index});
        current.insert(current.end(), item.bytes.begin(), item.bytes.end());
    }
    if (!current.empty()) blobs.push_back(std::move(current));
    if (archive.virtual_files.size() + blobs.size() > D00Overlay::kMaxVirtualEntries) return false;
    if (archive.virtual_arc_end < D00Overlay::kVirtualBase)
        archive.virtual_arc_end = D00Overlay::kVirtualBase;
    const uint64_t blob_base = archive.virtual_arc_end;
    for (const auto &placement : placements) {
        const uint64_t offset = blob_base + placement.blob * D00Overlay::kVirtualStride + placement.inner;
        if (offset + placement.size > 0xFFFFFFFFull) return false;
        write_be32(bin.data() + 0x20u + static_cast<size_t>(placement.index) * 16u + 4u, placement.size);
        write_be32(bin.data() + off_table + static_cast<size_t>(placement.index) * 4u,
                   static_cast<uint32_t>(offset));
    }
    for (auto &blob : blobs) {
        archive.virtual_files.push_back(std::move(blob));
        archive.virtual_arc_end += D00Overlay::kVirtualStride;
    }
    archive.d00_bin = std::move(bin);
    archive.patched_entries += items.size();
    archive.active = true;
    return true;
}

} // namespace bakugan::female_mc
