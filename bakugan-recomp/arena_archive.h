#pragma once

#include "arena_effects.h"
#include "d00_overlay.h"
#include <string_view>

namespace bakugan::arena {

struct Archive {
    struct Entry { uint32_t start, size, id; };
    std::vector<Entry> entries;

    void init(const char* root)
    {
        entries.clear();
        if (!enabled() || !root) return;
        std::vector<uint8_t> bin;
        if (!d00_detail::read_file_bytes(resolve_d00_bin_path(root), bin) ||
            bin.size() < 32 || std::memcmp(bin.data(), "PAA\0", 4)) return;
        const size_t count = d00_detail::read_be32(bin.data() + 8);
        const size_t table = d00_detail::read_be32(bin.data() + 12);
        const size_t offsets = d00_detail::read_be32(bin.data() + 16);
        if (table + count * 16 > bin.size() || offsets + count * 4 > bin.size()) return;
        for (size_t i = 0; i < count; ++i) {
            const auto* item = bin.data() + table + i * 16;
            const size_t name = d00_detail::read_be32(item);
            if (name >= bin.size()) continue;
            const char* path = reinterpret_cast<const char*>(bin.data() + name);
            const auto* end = static_cast<const char*>(std::memchr(path, 0, bin.size() - name));
            if (!end) continue;
            const std::string_view file(path, end - path);
            if (!file.starts_with("battlefield/0") || file.size() < 16 ||
                file[13] < '0' || file[13] > '7' || file[14] != '_' ||
                !(file.ends_with("_1.bin") || file.ends_with("_2.bin"))) continue;
            entries.push_back({d00_detail::read_be32(bin.data() + offsets + i * 4),
                               d00_detail::read_be32(item + 4), uint32_t(file[13] - '0')});
        }
    }

    // Observe the actual field assets, never menu thumbnails or character attributes.
    void observe(uint64_t offset, uint64_t bytes) const
    {
        if (!bytes) return;
        for (const auto& entry : entries) {
            if (offset < entry.start || offset - entry.start >= entry.size) continue;
            if (field.exchange(entry.id, std::memory_order_relaxed) != entry.id)
                std::fprintf(stderr, "[arena] battlefield=%02u\n", entry.id);
            return;
        }
    }
};

} // namespace bakugan::arena
