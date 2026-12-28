#pragma once

#include "d00_overlay.h"
#include "port_region.h"
#include "pt_br_captions.h"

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

inline std::string resolve_arc_path(const char *vfs_root) {
    const std::string bin = resolve_d00_bin_path(vfs_root);
    if (bin.empty())
        return {};
    std::filesystem::path arc(bin);
    arc.replace_filename("D00.ARC");
    std::error_code ec;
    if (std::filesystem::is_regular_file(arc, ec))
        return arc.string();
    return {};
}

inline std::string resolve_dir(const char *vfs_root) {
    using namespace d00_detail;
    std::error_code ec;
    auto has_pack = [&](const std::filesystem::path &dir) {
        return !dir.empty() &&
               (std::filesystem::is_regular_file(dir / "pt_br_resources.bin", ec) ||
                std::filesystem::is_regular_file(dir / "pt_br_mod.bin", ec) ||
                std::filesystem::is_regular_file(dir / "pt_br_resources_us.bin", ec) ||
                std::filesystem::is_regular_file(dir / "pt_br_mod_us.bin", ec));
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
        uint32_t comp_size = 0;   // stored payload size (compressed for mode 0/1, raw for mode 2)
        uint32_t raw_size = 0;    // size of the final D00.ARC resource
        uint32_t mode = 0;        // 0 = prebuilt override, 1 = XOR delta, 2 = SEGS chunk patch
        uint32_t source_arc_off = 0;
        uint32_t source_arc_size = 0;
        uint8_t state = 0;        // 0 = unloaded, 1 = loaded, 2 = failed
        std::vector<uint8_t> bytes;
    };

    bool active = false;
    std::string dir;
    std::filesystem::path file_path;
    std::string arc_path;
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
    static uint16_t u16be(const uint8_t *p) {
        return uint16_t((uint16_t(p[0]) << 8) | p[1]);
    }
    static uint32_t u32be(const uint8_t *p) {
        return (uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) |
               (uint32_t(p[2]) << 8) | p[3];
    }
    static uint32_t align16(uint32_t v) { return (v + 15u) & ~15u; }

    void reset() {
        active = false;
        dir.clear();
        file_path.clear();
        arc_path.clear();
        banks.clear();
        ranges.clear();
    }

    static bool validate_ranges_against_d00_bin(const std::string &bin_path,
                                                const std::vector<Range> &pack_ranges) {
        if (bin_path.empty() || pack_ranges.empty())
            return false;
        std::vector<uint8_t> bin;
        if (!d00_detail::read_file_bytes(bin_path, bin))
            return false;
        if (bin.size() < 0x24u || std::memcmp(bin.data(), "PAA\0", 4) != 0)
            return false;
        const uint32_t count = u32be(bin.data() + 0x08u);
        const size_t off_table = 0x20u + static_cast<size_t>(count) * 16u;
        if (!count || off_table + static_cast<size_t>(count) * 4u > bin.size())
            return false;
        std::vector<uint64_t> keys;
        keys.reserve(count);
        for (uint32_t i = 0; i < count; ++i) {
            const uint32_t sz = u32be(bin.data() + 0x20u + static_cast<size_t>(i) * 16u + 4u);
            const uint32_t off = u32be(bin.data() + off_table + static_cast<size_t>(i) * 4u);
            keys.push_back((uint64_t(off) << 32) | uint64_t(sz));
        }
        std::sort(keys.begin(), keys.end());
        for (const auto &r : pack_ranges) {
            const uint64_t key = (uint64_t(r.arc_off) << 32) | uint64_t(r.size);
            if (!std::binary_search(keys.begin(), keys.end(), key))
                return false;
        }
        return true;
    }

    bool init(const char *vfs_root) {
        reset();
        const std::string directory = resolve_dir(vfs_root);
        if (directory.empty()) {
            fprintf(stderr, "[pt-br] resource pack missing "
                            "(run tools/build_pt_br_pack.py)\n");
            return false;
        }
        dir = directory;
        const std::filesystem::path base(directory);
        std::error_code ec;
        std::vector<std::filesystem::path> pack_candidates;
        if (BAKUGAN_REGION_IS_NTSCU) {
            pack_candidates.push_back(base / "pt_br_resources_us.bin");
            pack_candidates.push_back(base / "pt_br_mod_us.bin");
        }
        pack_candidates.push_back(base / "pt_br_resources.bin");
        pack_candidates.push_back(base / "pt_br_mod.bin");
        for (const auto &cand : pack_candidates) {
            if (std::filesystem::is_regular_file(cand, ec)) {
                file_path = cand;
                break;
            }
        }
        if (file_path.empty())
            return false;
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
        const bool legacy_format = std::memcmp(header, "PTBRPK1\0", 8) == 0;
        const bool delta_format = std::memcmp(header, "PTBRMD1\0", 8) == 0;
        if ((!legacy_format && !delta_format) || u32le(header + 8) != 1)
            return false;
        const uint32_t bank_count = u32le(header + 12);
        const uint32_t range_count = u32le(header + 16);
        if (!bank_count || bank_count > 4096u || !range_count || range_count > 8192u)
            return false;
        const uint64_t bank_record_size = delta_format ? 32u : 16u;
        const uint64_t table_size = uint64_t(bank_count) * bank_record_size +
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
            if (delta_format) {
                bank.mode = u32le(p + 16);
                bank.source_arc_off = u32le(p + 20);
                bank.source_arc_size = u32le(p + 24);
                p += 32;
                if ((bank.mode != 1u && bank.mode != 2u) ||
                    bank.source_arc_size != bank.raw_size) {
                    reset();
                    return false;
                }
            } else {
                p += 16;
            }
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
        const std::string bin_path = resolve_d00_bin_path(vfs_root);
        if (!bin_path.empty() && !validate_ranges_against_d00_bin(bin_path, ranges)) {
            fprintf(stderr,
                    "[pt-br] pack '%s' does not match D00.BIN region (EU vs US); "
                    "skipping to prevent D00.ARC overlap\n",
                    file_path.string().c_str());
            reset();
            return false;
        }
        if (delta_format) {
            arc_path = resolve_arc_path(vfs_root);
            if (arc_path.empty()) {
                fprintf(stderr, "[pt-br] package needs D00.ARC in the game dump\n");
                reset();
                return false;
            }
        }
        active = true;
        printf("[pt-br] %s active: %zu banks, %zu D00.ARC ranges (%s)\n",
               delta_format ? "delta mod pack" : "resource pack",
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

    static bool apply_seg_patch(const std::vector<uint8_t> &original,
                                const std::vector<uint8_t> &payload,
                                std::vector<uint8_t> &out,
                                std::string &error) {
        if (original.size() < 16u ||
            std::memcmp(original.data(), "segs", 4) != 0 ||
            u16be(original.data() + 4) != 5u) {
            error = "original SEGS inválido";
            return false;
        }
        const uint32_t chunk_count = u16be(original.data() + 6);
        if (!chunk_count || chunk_count > 4096u ||
            u32be(original.data() + 12) != original.size()) {
            error = "cabecera SEGS original inesperada";
            return false;
        }
        const uint32_t header_end = align16(16u + 8u * chunk_count);
        if (header_end > original.size()) {
            error = "cabecera SEGS truncada";
            return false;
        }
        struct Chunk {
            uint8_t flag = 0;
            uint32_t raw_size = 0;
            const uint8_t *data = nullptr;
            uint32_t data_size = 0;
        };
        std::vector<Chunk> chunks(chunk_count);
        for (uint32_t i = 0; i < chunk_count; ++i) {
            const uint8_t *desc = original.data() + 16u + size_t(i) * 8u;
            const uint32_t comp = u16be(desc);
            const uint32_t raw = u16be(desc + 2);
            const uint32_t offset = u32be(desc + 4);
            Chunk &chunk = chunks[i];
            chunk.flag = uint8_t(offset & 1u);
            chunk.raw_size = raw ? raw : 65536u;
            chunk.data_size = comp ? comp : 65536u;
            const uint32_t pos = offset & ~1u;
            if (uint64_t(pos) + chunk.data_size > original.size()) {
                error = "segmento SEGS original fuera de rango";
                return false;
            }
            chunk.data = original.data() + pos;
        }
        if (payload.size() < 4u) {
            error = "parche SEGS sin cabecera";
            return false;
        }
        const uint32_t patch_count = u32le(payload.data());
        if (patch_count > chunk_count) {
            error = "demasiados segmentos SEGS parcheados";
            return false;
        }
        struct Replacement {
            bool present = false;
            uint8_t flag = 0;
            uint32_t raw_size = 0;
            const uint8_t *data = nullptr;
            uint32_t data_size = 0;
        };
        std::vector<Replacement> replacements(chunk_count);
        size_t pos = 4;
        for (uint32_t i = 0; i < patch_count; ++i) {
            if (pos + 16u > payload.size()) {
                error = "parche SEGS truncado";
                return false;
            }
            const uint32_t index = u32le(payload.data() + pos);
            const uint32_t flag = u32le(payload.data() + pos + 4);
            const uint32_t raw_size = u32le(payload.data() + pos + 8);
            const uint32_t data_size = u32le(payload.data() + pos + 12);
            pos += 16;
            if (index >= chunk_count || replacements[index].present ||
                flag > 1u || !data_size || data_size > 65536u ||
                raw_size != chunks[index].raw_size || pos + data_size > payload.size()) {
                error = "registro de parche SEGS inválido";
                return false;
            }
            replacements[index] = {true, uint8_t(flag), raw_size,
                                   payload.data() + pos, data_size};
            pos += data_size;
        }
        out.assign(original.size(), 0);
        std::memcpy(out.data(), original.data(), 16);
        uint32_t cursor = header_end;
        for (uint32_t i = 0; i < chunk_count; ++i) {
            const Chunk &chunk = chunks[i];
            const Replacement &patch = replacements[i];
            const uint8_t *data = patch.present ? patch.data : chunk.data;
            const uint32_t data_size = patch.present ? patch.data_size : chunk.data_size;
            const uint32_t raw_size = patch.present ? patch.raw_size : chunk.raw_size;
            const uint8_t flag = patch.present ? patch.flag : chunk.flag;
            if (uint64_t(cursor) + data_size > out.size()) {
                error = "el SEGS reconstruido excede el tamaño original";
                return false;
            }
            std::memcpy(out.data() + cursor, data, data_size);
            uint8_t *desc = out.data() + 16u + size_t(i) * 8u;
            const uint32_t comp_word = data_size % 65536u;
            const uint32_t raw_word = raw_size % 65536u;
            desc[0] = uint8_t(comp_word >> 8);
            desc[1] = uint8_t(comp_word);
            desc[2] = uint8_t(raw_word >> 8);
            desc[3] = uint8_t(raw_word);
            const uint32_t off_word = cursor | flag;
            desc[4] = uint8_t(off_word >> 24);
            desc[5] = uint8_t(off_word >> 16);
            desc[6] = uint8_t(off_word >> 8);
            desc[7] = uint8_t(off_word);
            cursor = align16(cursor + data_size);
            if (cursor > out.size()) {
                error = "padding SEGS fuera de rango";
                return false;
            }
        }
        return true;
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
        if (bank.mode == 0u) {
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
        std::vector<uint8_t> original(bank.source_arc_size);
        std::ifstream arc(arc_path, std::ios::binary);
        if (!arc || !arc.seekg(static_cast<std::streamoff>(bank.source_arc_off),
                               std::ios::beg) ||
            !arc.read(reinterpret_cast<char *>(original.data()),
                      static_cast<std::streamsize>(original.size())) ||
            arc.gcount() != static_cast<std::streamsize>(original.size())) {
            bank.state = 2;
            fprintf(stderr, "[pt-br] cannot read original resource for bank %zu\n", index);
            return false;
        }
        if (bank.mode == 1u) {
            std::vector<uint8_t> delta(bank.raw_size);
            const int got = stbi_zlib_decode_noheader_buffer(
                reinterpret_cast<char *>(delta.data()), static_cast<int>(delta.size()),
                reinterpret_cast<const char *>(comp.data()),
                static_cast<int>(comp.size()));
            if (got != static_cast<int>(bank.raw_size)) {
                bank.state = 2;
                fprintf(stderr, "[pt-br] failed to inflate delta bank %zu (%d)\n", index, got);
                return false;
            }
            for (size_t i = 0; i < original.size(); ++i)
                original[i] ^= delta[i];
            bank.bytes = std::move(original);
            bank.state = 1;
            return true;
        }
        std::string error;
        std::vector<uint8_t> rebuilt;
        if (!apply_seg_patch(original, comp, rebuilt, error)) {
            bank.state = 2;
            fprintf(stderr, "[pt-br] SEGS patch bank %zu failed: %s\n",
                    index, error.c_str());
            return false;
        }
        bank.bytes = std::move(rebuilt);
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
