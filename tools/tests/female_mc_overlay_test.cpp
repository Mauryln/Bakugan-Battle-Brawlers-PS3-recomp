#include "d00_overlay.h"
#include "female_mc_mod.h"

#include <array>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <string>
#include <utility>
#include <vector>

namespace {

bool read_entry(const bakugan::D00Overlay &overlay, uint32_t index, std::vector<uint8_t> &out,
                std::string *name = nullptr) {
    if (!overlay.active) return false;
    const auto &bin = overlay.d00_bin;
    const uint32_t count = bakugan::d00_detail::read_be32(bin.data() + 8);
    if (index >= count) return false;
    const uint32_t name_off = bakugan::d00_detail::read_be32(
        bin.data() + 0x20u + static_cast<size_t>(index) * 16u);
    const uint32_t size = bakugan::d00_detail::read_be32(
        bin.data() + 0x20u + static_cast<size_t>(index) * 16u + 4u);
    const size_t off_table = 0x20u + static_cast<size_t>(count) * 16u;
    const uint32_t offset = bakugan::d00_detail::read_be32(
        bin.data() + off_table + static_cast<size_t>(index) * 4u);
    if (name_off >= bin.size()) return false;
    if (name) *name = reinterpret_cast<const char *>(bin.data() + name_off);
    if (offset < bakugan::D00Overlay::kVirtualBase || size > bakugan::D00Overlay::kVirtualStride)
        return false;
    out.resize(size);
    size_t got = 0;
    return overlay.read_virtual_arc(offset, out.data(), out.size(), got) && got == size;
}

} // namespace

int main(int argc, char **argv) {
    if (argc != 3) {
        std::cerr << "Usage: FemaleMcOverlayTest <D00.BIN> <female_mc package directory>\n";
        return 1;
    }
    const std::filesystem::path bin_path(argv[1]);
    const std::filesystem::path mod_dir(argv[2]);
    std::vector<uint8_t> original_bin;
    if (!bakugan::d00_detail::read_file_bytes(bin_path.string(), original_bin) ||
        original_bin.size() < 0x24 || std::memcmp(original_bin.data(), "PAA\0", 4) != 0) {
        std::cerr << "FAIL: invalid D00.BIN\n";
        return 1;
    }
    bakugan::D00Overlay overlay;
    if (!bakugan::female_mc::mount(overlay, bin_path.string(), mod_dir.string())) {
        std::cerr << "FAIL: female_mc overlay did not mount\n";
        return 1;
    }
    size_t expected = 0;
    for (const auto &entry : std::filesystem::directory_iterator(mod_dir / "d00")) {
        if (entry.is_regular_file() && entry.path().extension() == ".bin") ++expected;
    }
    expected += 7;
    if (overlay.patched_entries != expected) {
        std::cerr << "FAIL: patched entry count " << overlay.patched_entries << " != " << expected << "\n";
        return 1;
    }
    std::vector<uint8_t> expected_bytes;
    for (const auto &entry : std::filesystem::directory_iterator(mod_dir / "d00")) {
        if (!entry.is_regular_file() || entry.path().extension() != ".bin") continue;
        const uint32_t index = static_cast<uint32_t>(std::stoul(entry.path().stem().string()));
        if (!bakugan::d00_detail::read_file_bytes(entry.path().string(), expected_bytes) ||
            expected_bytes.empty()) {
            std::cerr << "FAIL: unreadable package file " << entry.path().string() << "\n";
            return 1;
        }
        std::vector<uint8_t> actual;
        std::string name;
        if (!read_entry(overlay, index, actual, &name) || actual != expected_bytes || name.empty()) {
            std::cerr << "FAIL: overlay read mismatch for D00 index " << index << "\n";
            return 1;
        }
    }
    static constexpr std::array<std::pair<const char *, uint32_t>, 7> voices = {{
        {"english", 2131}, {"german", 2149}, {"french", 2167}, {"spanish", 2185},
        {"italian", 2203}, {"dutch", 2221}, {"swedish", 2239}}};
    for (const auto &[language, index] : voices) {
        const auto path = mod_dir / "voices" / language / "gv_hero.pas";
        if (!bakugan::d00_detail::read_file_bytes(path.string(), expected_bytes)) return 1;
        std::vector<uint8_t> actual;
        std::string name;
        if (!read_entry(overlay, index, actual, &name) || actual != expected_bytes ||
            name.find("gv_hero.pas") == std::string::npos) {
            std::cerr << "FAIL: voice overlay mismatch for " << language << "\n";
            return 1;
        }
    }
    bakugan::D00Overlay disabled;
    if (disabled.active) {
        std::cerr << "FAIL: disabled overlay is active\n";
        return 1;
    }
    if (!bakugan::female_mc::mount(disabled, bin_path.string(), mod_dir.string()) ||
        disabled.virtual_files.size() > bakugan::D00Overlay::kMaxVirtualEntries) {
        std::cerr << "FAIL: repeated overlay capacity check failed\n";
        return 1;
    }
    std::vector<uint8_t> after_bin;
    if (!bakugan::d00_detail::read_file_bytes(bin_path.string(), after_bin) ||
        after_bin != original_bin) {
        std::cerr << "FAIL: D00.BIN changed on disk\n";
        return 1;
    }
    std::cout << "PASS: female_mc overlay mounted " << overlay.patched_entries
              << " entries in " << overlay.virtual_files.size()
              << " virtual files; original D00.BIN untouched\n";
    return 0;
}
