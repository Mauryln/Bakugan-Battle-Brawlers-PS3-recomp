#include "d00_overlay.h"
#include "store_patch.h"

#include <filesystem>
#include <iostream>
#include <vector>

namespace {

uint64_t read_be64(const uint8_t *p) {
    return (uint64_t(bakugan::d00_detail::read_be32(p)) << 32) |
           bakugan::d00_detail::read_be32(p + 4);
}

uint16_t read_be16(const uint8_t *p) {
    return (uint16_t(p[0]) << 8) | p[1];
}

bool load_guest_tables(const std::filesystem::path &path, std::vector<uint8_t> &vm) {
    std::vector<uint8_t> elf;
    if (!bakugan::d00_detail::read_file_bytes(path, elf) || elf.size() < 64 ||
        std::memcmp(elf.data(), "\x7f" "ELF\x02\x02", 6) != 0)
        return false;
    const auto phoff = read_be64(elf.data() + 32);
    const auto phentsize = read_be16(elf.data() + 54);
    const auto phnum = read_be16(elf.data() + 56);
    if (phentsize < 56 || phoff > elf.size() ||
        uint64_t(phentsize) * phnum > elf.size() - phoff)
        return false;

    vm.assign(bakugan::kNagaPatchMinVmSize, 0);
    for (uint16_t i = 0; i < phnum; ++i) {
        const auto *ph = elf.data() + phoff + uint64_t(i) * phentsize;
        if (bakugan::d00_detail::read_be32(ph) != 1)
            continue;
        const auto offset = read_be64(ph + 8);
        const auto address = read_be64(ph + 16);
        const auto filesz = read_be64(ph + 32);
        if (offset > elf.size() || filesz > elf.size() - offset)
            return false;
        if (address >= vm.size())
            continue;
        const size_t count = static_cast<size_t>(
            std::min<uint64_t>(filesz, vm.size() - address));
        std::memcpy(vm.data() + address, elf.data() + offset, count);
    }
    return true;
}

bool verify_overlay(const std::filesystem::path &disc, const std::filesystem::path &mod) {
    bakugan::D00Overlay overlay;
    if (!bakugan::load_d00_overlay((disc / "D00.BIN").string(), mod.string(), overlay, true))
        return false;
    constexpr std::array<uint32_t, 8> indices = {811, 812, 813, 814, 815, 816, 3599, 4016};
    if (!overlay.active || overlay.patched_entries != indices.size())
        return false;
    const auto entry_count = bakugan::d00_detail::read_be32(overlay.d00_bin.data() + 8);
    for (uint32_t index : indices) {
        const auto size = bakugan::d00_detail::read_be32(
            overlay.d00_bin.data() + 0x20 + index * 16 + 4);
        const auto offset = bakugan::d00_detail::read_be32(
            overlay.d00_bin.data() + 0x20 + entry_count * 16 + index * 4);
        std::vector<uint8_t> expected;
        if (!bakugan::d00_detail::read_file_bytes(mod / (std::to_string(index) + ".bin"), expected) ||
            expected.size() != size)
            return false;
        std::vector<uint8_t> actual(size);
        size_t got = 0;
        if (!overlay.read_virtual_arc(offset, actual.data(), actual.size(), got) ||
            got != size || actual != expected)
            return false;
    }
    return true;
}

} // namespace

int main(int argc, char **argv) {
    if (argc != 3) {
        std::cerr << "Usage: WhiteNagaOverlayTest <PAL USRDIR> <mod directory>\n";
        return 1;
    }
    const std::filesystem::path disc(argv[1]), mod(argv[2]);
    if (!verify_overlay(disc, mod)) {
        std::cerr << "FAIL: native D00 overlay could not read all eight package entries\n";
        return 1;
    }
    std::vector<uint8_t> vm;
    if (!load_guest_tables(disc / "EBOOT.elf", vm)) {
        std::cerr << "FAIL: PAL ELF tables could not be loaded offline\n";
        return 1;
    }
    if (!bakugan::apply_hidden_bakugan_store_patch(vm.data(), vm.size()) ||
        !bakugan::apply_all_attributes_store_patch(vm.data(), vm.size()) ||
        !bakugan::apply_naga_store_patch(vm.data(), vm.size()) ||
        bakugan::detail::read_be32(vm.data() + bakugan::kStoreNagaSlotVa) != 66 ||
        bakugan::detail::read_be32(vm.data() + bakugan::kNagaParamVa) != 470 ||
        read_be16(vm.data() + bakugan::kNagaCameraPenRowVa + 2) != uint16_t(-26) ||
        read_be16(vm.data() + bakugan::kNagaCameraPenRowVa + 6) != uint16_t(-26) ||
        bakugan::detail::read_be32(vm.data() + bakugan::kNagaAttackEffectRowVa) != 793u) {
        std::cerr << "FAIL: native shop patch could not expose Naga in the actual PAL ELF\n";
        return 1;
    }
    std::cout << "PASS: native D00 reads and PAL shop Naga species 66, slot 38, 470G\n";
    return 0;
}
