#include "plugins/arena_continua/arena_motion.h"
#include "plugins/arena_continua/arena_overlay.h"

#include <cstdio>
#include <cstring>
#include <filesystem>
#include <string>
#include <vector>

namespace fs = std::filesystem;
using arena31::motion::D00Archive;
using arena31::motion::build_profile;
using arena31::motion::digest_sha256_hex;
using arena31::motion::unpack_segs;

namespace {

const char* const kExpectedSha[] = {
    "cc31a490cd60b3041a47156ade041aa55cb2db90baa210d1824c54106eff0252",
    "07000443ec365d0f9a477db10ff6654f9789d95b581e0ab5312cd862b09317a4",
    "a912a01213842708f76cb3a74a60946513ba187b8a953485cb56704be0aae332",
    "f637970767f06e2b98d78264aa5939fb46e50552fdbafa21e151e3da3e48bd4b",
    "003baa294d8d70df800007e7beb0ff934d8c0ee176a2f8b8b97be6e2e30a02ca",
    "7c296e183addb806278129eeed3c243004283464a11c8f69f456b8338a95fb6f",
    "e463198dd6e2265463e971c86c961e1d07bb6cffd79169173ba29e3abd7fce07",
    "49b7382320ae4f890f988b8e21a0560b85a741d7ca2b2e0e41e40aad0c2c6f25",
    "38e69084d4fc22b4e9a916b207d0a76857162d1837c2c804910f3b1035a896a1",
    "fd5de6bb5fcca909af5dded064d626a1615a2bd1187543007400df5dee5b73cf",
    "a8f967646b519aab6e3e90248146a6162de77c630ff45b16c52a4dabaea4d0c0",
    "5cb114ec238ce51eb8fc4cf18d6fa2fc232ad6945bf54cb09c6b19dc6b6c3afa",
    "b3f78b105f578e9f1a731dd42951c4251e97101db9a1be2af83aef062cb2bda6",
    "64c2553e0b3cbf1e0a8f101ce9a85e436fe93742094f9204d0ccb6ba381913b2",
    "9cc9dba7b5f27ec577e7d0a772c22a51adcee59c515a72db7a7c82f2c032d215",
    "284f08cfea6810964df2926e13d4fb398bbefef38eb43a34ca2129c3d8732f14",
    "216384fc0f8e6c90e02d201927c3667cb7523a7c4a6fa18e6c3cb8d2770e76ac",
};

bool resolve_root(const fs::path& root, std::string& error) {
    if (fs::exists(root))
        return true;
    error = "not found: " + root.string();
    return false;
}

bool run_region(const char* label, const fs::path& root, std::vector<std::vector<uint8_t>>& outputs) {
    std::string error;
    D00Archive archive;
    if (!archive.open(root, error)) {
        std::fprintf(stderr, "FAIL %s: open %s: %s\n", label, root.string().c_str(), error.c_str());
        return false;
    }
    outputs.clear();
    bool ok = true;
    for (const auto& profile : arena31::profiles) {
        std::vector<uint8_t> out;
        if (!build_profile(archive, profile, out, error)) {
            std::fprintf(stderr, "FAIL %s profile %d (%s): %s\n", label, profile.index, profile.name,
                         error.c_str());
            ok = false;
            continue;
        }
        std::vector<uint8_t> raw;
        if (out.size() >= 4 && std::memcmp(out.data(), "segs", 4) == 0) {
            if (!unpack_segs(out, raw, error)) {
                std::fprintf(stderr, "FAIL %s unpack %d: %s\n", label, profile.index, error.c_str());
                ok = false;
                continue;
            }
        } else {
            raw = out;
        }
        const std::string sha = digest_sha256_hex(raw);
        if (sha != kExpectedSha[profile.index]) {
            std::fprintf(stderr, "FAIL %s profile %d (%s) sha %s expected %s\n", label,
                         profile.index, profile.name, sha.c_str(), kExpectedSha[profile.index]);
            ok = false;
        }
        outputs.push_back(std::move(out));
    }
    std::printf("%s: %zu profiles built\n", label, outputs.size());
    return ok;
}

bool run_overlay(const char* label, const fs::path& root) {
    std::error_code ec;
    const fs::path mod_dir = fs::temp_directory_path() / (std::string("bakugan-arena-overlay-test-") + label);
    fs::remove_all(mod_dir, ec);
    fs::create_directories(mod_dir, ec);
    uint32_t mask = 0;
    std::string error;
    const bool ok = arena31::overlay::prepare(mod_dir, root.string(), {}, mask, error);
    if (!ok) {
        std::fprintf(stderr, "FAIL %s overlay: %s\n", label, error.c_str());
        fs::remove_all(mod_dir, ec);
        return false;
    }
    bool good = mask == 0x1FFFFu;
    uint32_t read_mask = 0;
    good = good && arena31::overlay::read_mask(mod_dir, read_mask) && read_mask == mask;
    for (const auto& profile : arena31::profiles) {
        const fs::path bank = mod_dir / L"overlay" / L"d00" / (std::to_string(profile.bank) + ".bin");
        good = good && fs::is_regular_file(bank, ec) && fs::file_size(bank, ec) > 68;
    }
    for (const char* lang : {"english", "german", "french", "spanish", "italian", "dutch", "swedish"}) {
        const fs::path voice = mod_dir / L"overlay" / L"voices" / lang / L"gv_hero.pas";
        good = good && fs::is_regular_file(voice, ec) && fs::file_size(voice, ec) > 0;
    }
    fs::remove_all(mod_dir, ec);
    if (!good)
        std::fprintf(stderr, "FAIL %s overlay layout (mask=%u)\n", label, mask);
    return good;
}
} // namespace

int main(int argc, char** argv) {
    fs::path eu = "game/PS3_GAME/USRDIR";
    fs::path us = "360-data/USA/Bakugan - Battle Brawlers USA/PS3_GAME/USRDIR";
    for (int i = 1; i + 1 < argc; ++i) {
        if (std::strcmp(argv[i], "--eu") == 0)
            eu = argv[++i];
        else if (std::strcmp(argv[i], "--us") == 0)
            us = argv[++i];
    }
    bool any = false;
    bool ok = true;
    std::vector<std::vector<uint8_t>> eu_out, us_out;
    if (fs::exists(eu)) {
        any = true;
        ok = run_region("EU", eu, eu_out) && ok;
        ok = run_overlay("EU", eu) && ok;
    } else {
        std::printf("SKIP EU: %s\n", eu.string().c_str());
    }
    if (fs::exists(us)) {
        any = true;
        ok = run_region("US", us, us_out) && ok;
        ok = run_overlay("US", us) && ok;
    } else {
        std::printf("SKIP US: %s\n", us.string().c_str());
    }
    if (any && eu_out.size() == us_out.size() && !eu_out.empty()) {
        for (size_t i = 0; i < eu_out.size(); ++i) {
            if (eu_out[i] != us_out[i]) {
                std::fprintf(stderr, "FAIL region mismatch on profile %zu\n", i);
                ok = false;
            }
        }
    }
    if (!any) {
        std::printf("SKIP: no local D00 dumps found\n");
        return 0;
    }
    std::printf("Arena motion test: %s\n", ok ? "PASS" : "FAIL");
    return ok ? 0 : 1;
}
