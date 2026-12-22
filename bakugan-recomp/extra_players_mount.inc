#include "extra_players.h"
#include "port_region.h"

// Add private numeric IDs beyond the PAL table. The stock name lookup tree
// still refers to the same indices, including duplicate motion filenames.
static bool mount_extra_players(bakugan::D00Overlay& archive, const std::string& bin_path,
                                const std::filesystem::path& dir)
{
    using namespace bakugan;
    using namespace d00_detail;
    constexpr unsigned count = extras::first;
    std::error_code ec;
    const bool wind = std::filesystem::is_regular_file(dir / "ventus/949.bin", ec);
    const unsigned added = wind ? 102 + std::size(extras::klaus_shots) : 68;
    constexpr unsigned offsets = 0x20 + count * 16;
    constexpr unsigned names = (offsets + count * 4 + 15) & ~15u;
    const unsigned new_offsets = offsets + added * 16;
    const unsigned new_names = (new_offsets + (count + added) * 4 + 15) & ~15u;
    if (dir.empty() ||
        archive.virtual_files.size() + 9 + wind > D00Overlay::kMaxVirtualEntries) return false;
    auto bin = archive.d00_bin;
    if (!archive.active && !read_file_bytes(bin_path, bin)) return false;
    if (bin.size() != 330640 || std::memcmp(bin.data(), "PAA\0", 4) ||
        read_be32(&bin[8]) != count || read_be32(&bin[16]) != offsets ||
        read_be32(&bin[32]) != names) return false;
    bin.insert(bin.begin() + offsets, added * 16, 0);
    bin.insert(bin.begin() + new_offsets + count * 4, new_names - names - added * 16, 0);
    write_be32(&bin[8], count + added);
    write_be32(&bin[16], new_offsets);
    for (unsigned i = 0; i < count; ++i) {
        auto* entry = &bin[32 + i * 16];
        write_be32(entry, read_be32(entry) + new_names - names);
    }
    uint64_t jewls_moves = 0;
    std::vector<uint8_t> payload, breeze;
    for (unsigned slot = 0; slot < added; ++slot) {
        const auto id = count + slot;
        const bool shot = slot >= 102;
        const bool variant = slot >= 68;
        const unsigned i = variant ? (slot == 68 ? 0 : slot - 67) : slot;
        auto& block = variant ? breeze : payload;
        const bool alice = i == 0 || (i >= 2 && i < 35);
        const unsigned original = shot ? extras::klaus_shots[slot - 102] : i < 2 ? (alice ? 949 : 928) :
                                  (alice ? 3274 + i - 2 : 3045 + i - 35);
        const auto name = std::string(shot ? "hal_g/" : variant ? "ventus/" : alice ? "alice/" : "hal_g/") +
                          std::to_string(original) + (shot ? ".pen" : ".bin");
        std::vector<uint8_t> bytes;
        if (!read_file_bytes(dir / name, bytes) || bytes.size() < 16) return false;
        if (shot) {
            if (bytes.size() != read_be32(&bin[36 + original * 16]) ||
                std::memcmp(bytes.data(), "PEN\x01", 4)) return false;
        } else if (i < 2) {
            if (std::memcmp(bytes.data(), "segs", 4) ||
                read_be32(&bytes[8]) != (alice ? 254848u : 276704u)) return false;
        } else if (bytes.size() != read_be32(&bin[36 + original * 16])) {
            if (!alice || bytes.size() != read_be32(&bin[36 + (original - 33) * 16]))
                return false;
            if (!variant) jewls_moves |= uint64_t(1) << (i - 2);
        }
        auto* entry = &bin[32 + id * 16];
        write_be32(entry, uint32_t(bin.size()));
        write_be32(entry + 4, uint32_t(bytes.size()));
        write_be32(entry + 8, UINT32_MAX);
        write_be32(entry + 12, UINT32_MAX);
        write_be32(&bin[new_offsets + id * 4], uint32_t(archive.virtual_arc_end + (variant ? D00Overlay::kVirtualStride : 0) + block.size()));
        bin.insert(bin.end(), name.begin(), name.end());
        bin.resize((bin.size() + 16) & ~size_t(15), 0);
        block.insert(block.end(), bytes.begin(), bytes.end());
        block.resize((block.size() + 15) & ~size_t(15), 0);
        if (block.size() > D00Overlay::kVirtualStride) return false;
    }
    std::vector<std::vector<uint8_t>> selectors(8);
    for (unsigned i = 0; i < selectors.size(); ++i) {
        const unsigned id = 2321 + i;
        auto& bytes = selectors[i];
        if (!read_file_bytes(dir / "selector" / (std::to_string(id) + ".bin"), bytes) ||
            bytes.size() < 16 || bytes.size() > D00Overlay::kVirtualStride ||
            std::memcmp(bytes.data(), "segs", 4) || read_be32(&bytes[8]) <= 0x5556A0)
            return false;
        write_be32(&bin[36 + id * 16], uint32_t(bytes.size()));
        write_be32(&bin[new_offsets + id * 4],
                   uint32_t(archive.virtual_arc_end + (i + 1 + wind) * D00Overlay::kVirtualStride));
    }
    archive.d00_bin = std::move(bin);
    archive.virtual_files.push_back(std::move(payload));
    archive.virtual_arc_end += D00Overlay::kVirtualStride;
    if (wind) {
        archive.virtual_files.push_back(std::move(breeze));
        archive.virtual_arc_end += D00Overlay::kVirtualStride;
    }
    extras::wind_pack = wind;
    for (auto& bytes : selectors) {
        archive.virtual_files.push_back(std::move(bytes));
        archive.virtual_arc_end += D00Overlay::kVirtualStride;
    }
    archive.patched_entries += added + 8;
    extras::jewls_moves = jewls_moves;
    archive.active = true;
    return true;
}
