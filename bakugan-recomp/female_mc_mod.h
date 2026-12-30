#pragma once

#include "d00_overlay.h"
#include <algorithm>
#include <array>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <string_view>
#include <filesystem>
#include <string>
#include <unordered_map>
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

inline std::filesystem::path resolve_manifest(const char *vfs_root) {
    namespace fs = std::filesystem;
    const fs::path mod = resolve_dir(vfs_root);
    const fs::path exe = d00_detail::executable_dir();
    const fs::path assets = fs::path("assets") / "female_mc";
    std::vector<fs::path> roots;
    if (!mod.empty()) roots = {mod, mod / assets, mod / "assets"};
    if (!exe.empty()) {
        roots.push_back(exe / assets);
        roots.push_back(exe / "female_mc");
        roots.push_back(exe);
        roots.push_back(exe.parent_path().parent_path() / assets);
    }
    if (vfs_root && *vfs_root) roots.push_back(fs::path(vfs_root).parent_path() / assets);
    roots.push_back(assets);
    std::error_code ec;
    for (const auto &root : roots) {
        const auto file = root / "character.json";
        if (fs::is_regular_file(file, ec)) return fs::absolute(file, ec);
    }
    return {};
}

enum class MountScope { full, voices_only };

inline bool mount(D00Overlay &archive, const std::string &bin_path, const std::string &mod_dir,
                  MountScope scope = MountScope::full) {
    using namespace d00_detail;
    if (mod_dir.empty()) return false;
    const std::filesystem::path root(mod_dir);
    std::error_code ec;
    struct Item {
        uint32_t index;
        std::vector<uint8_t> bytes;
    };
    std::vector<Item> items;
    bool patches_2577 = false;
    if (scope == MountScope::full) {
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
            if (index == 2577u)
                patches_2577 = true;
            items.push_back({index, std::move(bytes)});
        }
    }
    std::vector<uint8_t> bin;
    if (archive.active) bin = archive.d00_bin;
    else if (!read_file_bytes(bin_path, bin)) return false;
    if (bin.size() < 0x24u || std::memcmp(bin.data(), "PAA\0", 4) != 0) return false;
    const uint32_t count = read_be32(bin.data() + 0x08u);
    const size_t off_table = 0x20u + static_cast<size_t>(count) * 16u;
    if (!count || off_table + static_cast<size_t>(count) * 4u > bin.size()) return false;
    // Resolve by archive name. US discs can omit languages and reorder PAS banks.
    const auto voices = root / "voices";
    if (std::filesystem::is_directory(voices, ec)) {
        for (uint32_t idx = 0; idx < count; ++idx) {
            const auto pos = read_be32(bin.data() + 0x20u + size_t(idx) * 16u);
            if (pos >= bin.size()) continue;
            const auto first = reinterpret_cast<const char *>(bin.data() + pos);
            const auto end = static_cast<const char *>(std::memchr(first, 0, std::min<size_t>(64, bin.size()-pos)));
            if (!end) continue;
            std::string_view name(first, end-first);
            if (name.starts_with("sound/")) name.remove_prefix(6);
            else if (name.starts_with("voices/")) name.remove_prefix(7);
            else continue;
            if (!name.ends_with("/gv_hero.pas")) continue;
            name.remove_suffix(sizeof("/gv_hero.pas")-1);
            if (name.empty() || name.find_first_not_of("abcdefghijklmnopqrstuvwxyz") != name.npos) continue;
            const auto vp = voices / name / "gv_hero.pas";
            if (!std::filesystem::is_regular_file(vp, ec)) continue;
            std::vector<uint8_t> bytes;
            if (!read_file_bytes(vp, bytes) || bytes.empty() || bytes.size() > D00Overlay::kVirtualStride)
                return false;
            items.push_back({idx, std::move(bytes)});
        }
    }
    if (items.empty()) return false;
    std::sort(items.begin(), items.end(), [](const Item &a, const Item &b) { return a.index < b.index; });
    for (size_t i = 1; i < items.size(); ++i)
        if (items[i].index == items[i - 1].index) return false;

    for (const auto &item : items) {
        if (item.index >= count) return false;
    }
    if (patches_2577) {
        const uint32_t base_2577 = read_be32(bin.data() + 0x20u + 2577u * 16u);
        if (base_2577 >= bin.size() ||
            std::strcmp(reinterpret_cast<const char *>(bin.data() + base_2577), "player/edit/base.bin") != 0)
            return false;
    }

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
    if (scope == MountScope::voices_only) {
        for (const auto &item : items)
            std::printf("[female-mc] GV_HERO.PAS mounted D00[%u] (%zu bytes)\n",
                        item.index, item.bytes.size());
    }
    return true;
}

// Per-language VCMxxxx.PAST stream overrides (voices/<lang>/VCMxxxx.PAST).
struct VoiceStreams {
    bool active = false;
    std::unordered_map<std::string, std::string> files; // "<UPPER_LANG>/<UPPER_NAME>" -> host path

    void reset() {
        active = false;
        files.clear();
    }

    bool init(const std::string &mod_dir) {
        reset();
        if (mod_dir.empty()) return false;
        std::error_code ec;
        const auto voices_dir = std::filesystem::path(mod_dir) / "voices";
        if (!std::filesystem::is_directory(voices_dir, ec)) return false;
        static constexpr std::array<const char *, 7> kLangs{{
            "english", "german", "french", "spanish", "italian", "dutch", "swedish"
        }};
        for (const char *lang : kLangs) {
            const auto ldir = voices_dir / lang;
            if (!std::filesystem::is_directory(ldir, ec)) continue;
            std::string ulang(lang);
            for (char &c : ulang) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
            for (const auto &entry : std::filesystem::directory_iterator(ldir, ec)) {
                if (!entry.is_regular_file(ec)) continue;
                std::string fname = entry.path().filename().string();
                for (char &c : fname) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
                if (fname.size() == 12u && fname.compare(0u, 3u, "VCM") == 0 &&
                    fname.compare(7u, 5u, ".PAST") == 0) {
                    files[ulang + "/" + fname] = entry.path().string();
                }
            }
        }
        active = !files.empty();
        return active;
    }

    const std::string *lookup(const char *gpath) const {
        if (!active || !gpath || !*gpath) return nullptr;
        std::string p(gpath);
        for (char &c : p)
            c = (c == '\\') ? '/' : static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        const size_t pos = p.find("/SOUND/");
        if (pos == std::string::npos) return nullptr;
        const auto it = files.find(p.substr(pos + 7u));
        return it == files.end() ? nullptr : &it->second;
    }
};

} // namespace bakugan::female_mc
