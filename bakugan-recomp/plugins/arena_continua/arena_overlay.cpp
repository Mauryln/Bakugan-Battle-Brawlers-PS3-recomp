#include "arena_overlay.h"

#include <array>
#include <cctype>
#include <fstream>
#include <system_error>
#include <vector>

#include "arena_motion.h"
#include "arena_profiles.hpp"

namespace arena31::overlay {
namespace {

namespace fs = std::filesystem;

bool numeric_bin_name(const std::string& name) {
    if (name.size() < 5)
        return false;
    const size_t dot = name.size() - 4;
    if (name[dot] != '.' || std::tolower(static_cast<unsigned char>(name[dot + 1])) != 'b' ||
        std::tolower(static_cast<unsigned char>(name[dot + 2])) != 'i' ||
        std::tolower(static_cast<unsigned char>(name[dot + 3])) != 'n')
        return false;
    for (size_t i = 0; i < dot; ++i)
        if (!std::isdigit(static_cast<unsigned char>(name[i])))
            return false;
    return true;
}

bool write_bytes(const fs::path& path, const std::vector<uint8_t>& data) {
    std::error_code ec;
    fs::create_directories(path.parent_path(), ec);
    if (ec)
        return false;
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out)
        return false;
    out.write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()));
    return static_cast<bool>(out);
}

bool copy_if_exists(const fs::path& src, const fs::path& dst) {
    std::error_code ec;
    if (!fs::is_regular_file(src, ec))
        return false;
    fs::create_directories(dst.parent_path(), ec);
    if (ec)
        return false;
    fs::copy_file(src, dst, fs::copy_options::overwrite_existing, ec);
    return !ec;
}

void merge_female_pack(const fs::path& source, const fs::path& overlay_root) {
    if (source.empty())
        return;
    std::error_code ec;
    if (!fs::is_directory(source, ec))
        return;
    const fs::path d00_src = source / L"d00";
    if (fs::is_directory(d00_src, ec)) {
        for (const auto& entry : fs::directory_iterator(d00_src, ec)) {
            if (ec)
                break;
            if (!entry.is_regular_file(ec))
                continue;
            if (!numeric_bin_name(entry.path().filename().string()))
                continue;
            copy_if_exists(entry.path(), overlay_root / L"d00" / entry.path().filename());
        }
    }
    const fs::path voices_src = source / L"voices";
    if (fs::is_directory(voices_src, ec)) {
        for (const auto& entry : fs::recursive_directory_iterator(voices_src, ec)) {
            if (ec)
                break;
            if (!entry.is_regular_file(ec))
                continue;
            const auto rel = fs::relative(entry.path(), source, ec);
            if (ec || rel.empty())
                continue;
            copy_if_exists(entry.path(), overlay_root / rel);
        }
    }
}

} // namespace

bool prepare(const fs::path& mod_dir, const std::string& vfs_root,
             const fs::path& merge_female_dir, uint32_t& mask, std::string& error) {
    mask = 0;
    std::error_code ec;
    const fs::path overlay_root = mod_dir / L"overlay";
    fs::remove_all(overlay_root, ec);
    ec.clear();
    fs::create_directories(overlay_root / L"d00", ec);
    if (ec) {
        error = "no se pudo crear la carpeta de overlay";
        return false;
    }
    fs::create_directories(overlay_root / L"voices", ec);
    if (ec) {
        error = "no se pudo crear la carpeta de voces";
        return false;
    }
    merge_female_pack(merge_female_dir, overlay_root);

    motion::D00Archive archive;
    if (!archive.open(vfs_root, error))
        return false;

    std::vector<std::string> skipped;
    for (const auto& profile : profiles) {
        std::vector<uint8_t> built;
        std::string profile_error;
        if (!motion::build_profile(archive, profile, built, profile_error)) {
            skipped.push_back(std::string(profile.name) + ": " + profile_error);
            continue;
        }
        const fs::path target =
            overlay_root / L"d00" / (std::to_string(profile.bank) + ".bin");
        if (!write_bytes(target, built)) {
            error = "no se pudo escribir " + target.string();
            return false;
        }
        mask |= 1u << profile.index;
    }
    if (mask == 0) {
        error = "ningun perfil pudo prepararse";
        return false;
    }

    static constexpr std::array<const char*, 7> languages{
        "english", "german", "french", "spanish", "italian", "dutch", "swedish"};
    static constexpr std::array<uint32_t, 7> voice_indices{
        2131u, 2149u, 2167u, 2185u, 2203u, 2221u, 2239u};
    for (size_t i = 0; i < languages.size(); ++i) {
        const fs::path target = overlay_root / L"voices" / languages[i] / L"gv_hero.pas";
        if (fs::is_regular_file(target, ec))
            continue;
        std::vector<uint8_t> voice;
        std::string voice_error;
        if (!archive.read(voice_indices[i], voice, voice_error)) {
            error = std::string("voz ") + languages[i] + ": " + voice_error;
            return false;
        }
        if (!write_bytes(target, voice)) {
            error = "no se pudo escribir " + target.string();
            return false;
        }
    }

    const std::string mask_text = std::to_string(mask) + "\n";
    fs::path mask_path = overlay_root / L"mask.txt";
    {
        std::ofstream out(mask_path, std::ios::binary | std::ios::trunc);
        if (!out) {
            error = "no se pudo escribir mask.txt";
            return false;
        }
        out << mask_text;
    }
    (void)skipped;
    return true;
}

bool read_mask(const fs::path& mod_dir, uint32_t& mask) {
    mask = 0;
    std::ifstream in(mod_dir / L"overlay" / L"mask.txt", std::ios::binary);
    if (!in)
        return false;
    std::string text;
    in >> text;
    try {
        mask = static_cast<uint32_t>(std::stoul(text));
    } catch (...) {
        mask = 0;
        return false;
    }
    return true;
}

} // namespace arena31::overlay
