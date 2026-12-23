#pragma once

#include "d00_overlay.h"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <string>
#include <system_error>
#include <vector>

extern "C" int stbi_zlib_decode_noheader_buffer(char *obuffer, int olen,
                                                const char *ibuffer, int ilen);

namespace bakugan::ptbr {

inline bool is_lang_ptbr() {
    const char *lang = std::getenv("PS3_LANG");
    return lang && _stricmp(lang, "pt-br") == 0;
}

inline std::string resolve_dir(const char *vfs_root) {
    using namespace d00_detail;
    std::error_code ec;
    auto has_pack = [&](const std::filesystem::path &dir) {
        return !dir.empty() &&
               std::filesystem::is_regular_file(dir / "pt_br_resources.bin", ec);
    };
    if (const std::string env_dir = get_env_string("BAKUGAN_PT_BR_DIR");
        !env_dir.empty() && has_pack(std::filesystem::path(env_dir)))
        return env_dir;

    std::vector<std::filesystem::path> candidates;
    if (const std::string la = get_env_string("LOCALAPPDATA"); !la.empty())
        candidates.emplace_back(std::filesystem::path(la) / "BakuganRecomp" /
                                "mods" / "pt_br");
    if (const std::string rl = get_env_string("RECOMPLAUNCHER_DATA"); !rl.empty())
        candidates.emplace_back(std::filesystem::path(rl) / "mods" / "pt_br");
    if (vfs_root && *vfs_root) {
        const std::filesystem::path vr(vfs_root);
        candidates.emplace_back(vr / "mods" / "pt_br");
        candidates.emplace_back(vr.parent_path() / "mods" / "pt_br");
        candidates.emplace_back(vr.parent_path().parent_path() / "mods" / "pt_br");
    }
    const std::filesystem::path exe_dir = executable_dir();
    if (!exe_dir.empty()) {
        candidates.emplace_back(exe_dir / "bundled_mods" / "pt_br");
        candidates.emplace_back(exe_dir / "mods" / "pt_br");
        candidates.emplace_back(exe_dir.parent_path() / "mods" / "pt_br");
    }
    for (const auto &candidate : candidates)
        if (has_pack(candidate))
            return candidate.string();
    return {};
}

struct Pack {
    struct Range {
        uint32_t arc_off = 0;
        uint32_t size = 0;
        uint32_t bank = 0;
    };
    struct Bank {
        uint64_t data_off = 0;
        uint32_t comp_size = 0;
        uint32_t raw_size = 0;
        uint8_t state = 0; // 0 = unloaded, 1 = loaded, 2 = failed
        std::vector<uint8_t> bytes;
    };

    bool active = false;
    std::filesystem::path file_path;
    std::vector<Bank> banks;
    std::vector<Range> ranges;
    mutable std::mutex mtx;

    static uint32_t u32le(const uint8_t *p) {
        return uint32_t(p[0]) | (uint32_t(p[1]) << 8) |
               (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24);
    }
    static uint64_t u64le(const uint8_t *p) {
        return uint64_t(u32le(p)) | (uint64_t(u32le(p + 4)) << 32);
    }

    void reset() {
        active = false;
        file_path.clear();
        banks.clear();
        ranges.clear();
    }

    bool init(const char *vfs_root) {
        reset();
        const std::string dir = resolve_dir(vfs_root);
        if (dir.empty()) {
            fprintf(stderr, "[pt-br] resource pack missing "
                            "(run tools/build_pt_br_pack.py)\n");
            return false;
        }
        file_path = std::filesystem::path(dir) / "pt_br_resources.bin";
        std::ifstream in(file_path, std::ios::binary | std::ios::ate);
        if (!in) {
            fprintf(stderr, "[pt-br] cannot open '%s'\n", file_path.string().c_str());
            return false;
        }
        const auto file_size_signed = in.tellg();
        if (file_size_signed < 20)
            return false;
        const uint64_t file_size = static_cast<uint64_t>(file_size_signed);
        in.seekg(0, std::ios::beg);
        uint8_t header[20] = {};
        if (!in.read(reinterpret_cast<char *>(header), sizeof(header)))
            return false;
        if (std::memcmp(header, "PTBRPK1\0", 8) != 0 || u32le(header + 8) != 1)
            return false;
        const uint32_t bank_count = u32le(header + 12);
        const uint32_t range_count = u32le(header + 16);
        if (!bank_count || bank_count > 4096u || !range_count || range_count > 8192u)
            return false;
        const uint64_t table_size = uint64_t(bank_count) * 16u +
                                    uint64_t(range_count) * 12u;
        const uint64_t header_size = 20u + table_size;
        if (header_size > file_size)
            return false;

        std::vector<uint8_t> table(static_cast<size_t>(table_size));
        if (!table.empty() &&
            !in.read(reinterpret_cast<char *>(table.data()),
                     static_cast<std::streamsize>(table.size())))
            return false;

        banks.resize(bank_count);
        const uint8_t *p = table.data();
        for (auto &bank : banks) {
            bank.data_off = u64le(p);
            bank.comp_size = u32le(p + 8);
            bank.raw_size = u32le(p + 12);
            p += 16;
            if (!bank.raw_size || bank.raw_size > 64u * 1024u * 1024u ||
                !bank.comp_size || bank.data_off < header_size ||
                bank.data_off > file_size ||
                bank.comp_size > file_size - bank.data_off) {
                reset();
                return false;
            }
        }
        ranges.resize(range_count);
        for (auto &range : ranges) {
            range.arc_off = u32le(p);
            range.size = u32le(p + 4);
            range.bank = u32le(p + 8);
            p += 12;
            if (!range.size || range.bank >= banks.size() ||
                range.size != banks[range.bank].raw_size) {
                reset();
                return false;
            }
        }
        std::sort(ranges.begin(), ranges.end(),
                  [](const Range &a, const Range &b) {
                      return a.arc_off < b.arc_off;
                  });
        for (size_t i = 1; i < ranges.size(); ++i) {
            if (uint64_t(ranges[i - 1].arc_off) + ranges[i - 1].size >
                ranges[i].arc_off) {
                reset();
                return false;
            }
        }
        active = true;
        printf("[pt-br] resource pack active: %zu banks, %zu D00.ARC ranges (%s)\n",
               banks.size(), ranges.size(), file_path.string().c_str());
        return true;
    }

    bool overlaps(uint64_t off, uint64_t len) const {
        if (!active || !len)
            return false;
        const uint64_t end = off + len;
        auto it = std::lower_bound(
            ranges.begin(), ranges.end(), off,
            [](const Range &r, uint64_t pos) {
                return uint64_t(r.arc_off) + r.size <= pos;
            });
        return it != ranges.end() && uint64_t(it->arc_off) < end;
    }

    bool load_bank(size_t index) {
        Bank &bank = banks[index];
        if (bank.state == 1)
            return true;
        if (bank.state == 2)
            return false;
        std::ifstream in(file_path, std::ios::binary);
        std::vector<uint8_t> comp(bank.comp_size);
        if (!in || !in.seekg(static_cast<std::streamoff>(bank.data_off),
                            std::ios::beg) ||
            !in.read(reinterpret_cast<char *>(comp.data()),
                     static_cast<std::streamsize>(comp.size())) ||
            in.gcount() != static_cast<std::streamsize>(comp.size())) {
            bank.state = 2;
            fprintf(stderr, "[pt-br] failed to read bank %zu\n", index);
            return false;
        }
        std::vector<uint8_t> raw(bank.raw_size);
        const int got = stbi_zlib_decode_noheader_buffer(
            reinterpret_cast<char *>(raw.data()), static_cast<int>(raw.size()),
            reinterpret_cast<const char *>(comp.data()),
            static_cast<int>(comp.size()));
        if (got != static_cast<int>(bank.raw_size)) {
            bank.state = 2;
            fprintf(stderr, "[pt-br] failed to inflate bank %zu (%d)\n", index, got);
            return false;
        }
        bank.bytes = std::move(raw);
        bank.state = 1;
        return true;
    }

    bool apply_slice(uint64_t off, uint8_t *dst, size_t len) {
        if (!active || !dst || !len)
            return false;
        const uint64_t end = off + len;
        auto it = std::lower_bound(
            ranges.begin(), ranges.end(), off,
            [](const Range &r, uint64_t pos) {
                return uint64_t(r.arc_off) + r.size <= pos;
            });
        if (it == ranges.end() || uint64_t(it->arc_off) >= end)
            return false;
        std::lock_guard<std::mutex> lock(mtx);
        bool modified = false;
        for (; it != ranges.end() && uint64_t(it->arc_off) < end; ++it) {
            const Range &range = *it;
            const uint64_t range_start = range.arc_off;
            const uint64_t range_end = range_start + range.size;
            if (range_end <= off)
                continue;
            if (!load_bank(range.bank))
                continue;
            const uint64_t start = std::max(off, range_start);
            const uint64_t stop = std::min(end, range_end);
            if (stop <= start)
                continue;
            const Bank &bank = banks[range.bank];
            std::memcpy(dst + static_cast<size_t>(start - off),
                        bank.bytes.data() + static_cast<size_t>(start - range_start),
                        static_cast<size_t>(stop - start));
            modified = true;
        }
        return modified;
    }
};

} // namespace bakugan::ptbr
