#pragma once

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <utility>
#include <vector>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace bakugan {

enum class D00PathKind : uint8_t {
    None = 0,
    Bin = 1,
    Arc = 2,
};

struct D00Overlay {
    // Disjoint virtual offset range strictly above real D00.ARC (ends at 0x70BE61B0) and < 2 GiB (signed u32 safe).
    static constexpr uint32_t kVirtualBase = 0x72000000u;
    static constexpr uint32_t kVirtualStride = 0x00400000u; // 4 MiB per overridden entry
    static constexpr size_t kMaxVirtualEntries = 48u;       // 0x72000000 .. 0x7DFFFFFF

    bool active = false;
    std::vector<uint8_t> d00_bin;
    std::vector<std::vector<uint8_t>> virtual_files;
    uint64_t virtual_arc_end = kVirtualBase;
    size_t patched_entries = 0;

    size_t read_virtual_bin(uint64_t offset, uint8_t *dst, size_t len) const {
        if (!active || !dst || !len || offset >= d00_bin.size())
            return 0;
        const size_t avail = d00_bin.size() - static_cast<size_t>(offset);
        const size_t n = (len < avail) ? len : avail;
        std::memcpy(dst, d00_bin.data() + static_cast<size_t>(offset), n);
        return n;
    }

    bool read_virtual_arc(uint64_t offset, uint8_t *dst, size_t len, size_t &out_n) const {
        if (!active || offset < kVirtualBase)
            return false;
        const uint64_t rel = offset - kVirtualBase;
        const uint64_t slot = rel / kVirtualStride;
        const uint64_t inner = rel % kVirtualStride;
        if (slot >= virtual_files.size()) {
            out_n = 0;
            return true;
        }
        const auto &file = virtual_files[static_cast<size_t>(slot)];
        if (!dst || !len || inner >= file.size()) {
            out_n = 0;
            return true;
        }
        const size_t avail = file.size() - static_cast<size_t>(inner);
        const size_t n = (len < avail) ? len : avail;
        std::memcpy(dst, file.data() + static_cast<size_t>(inner), n);
        out_n = n;
        return true;
    }
};

namespace d00_detail {

inline uint32_t read_be32(const uint8_t *p) {
    return (static_cast<uint32_t>(p[0]) << 24) |
           (static_cast<uint32_t>(p[1]) << 16) |
           (static_cast<uint32_t>(p[2]) << 8) |
           static_cast<uint32_t>(p[3]);
}

inline void write_be32(uint8_t *p, uint32_t v) {
    p[0] = static_cast<uint8_t>((v >> 24) & 0xFFu);
    p[1] = static_cast<uint8_t>((v >> 16) & 0xFFu);
    p[2] = static_cast<uint8_t>((v >> 8) & 0xFFu);
    p[3] = static_cast<uint8_t>(v & 0xFFu);
}

inline bool read_file_bytes(const std::filesystem::path &path, std::vector<uint8_t> &out) {
    std::ifstream in(path, std::ios::binary | std::ios::ate);
    if (!in)
        return false;
    const std::streamoff sz = in.tellg();
    if (sz <= 0)
        return false;
    out.resize(static_cast<size_t>(sz));
    in.seekg(0, std::ios::beg);
    return static_cast<bool>(in.read(reinterpret_cast<char *>(out.data()), sz));
}

inline bool parse_index_filename(const std::string &filename, uint32_t &out_index) {
    if (filename.size() < 5)
        return false;
    const size_t dot = filename.size() - 4;
    auto eq_ci = [](char a, char b) {
        return std::tolower(static_cast<unsigned char>(a)) ==
               std::tolower(static_cast<unsigned char>(b));
    };
    if (filename[dot] != '.' || !eq_ci(filename[dot + 1], 'b') ||
        !eq_ci(filename[dot + 2], 'i') || !eq_ci(filename[dot + 3], 'n')) {
        return false;
    }
    uint64_t val = 0;
    for (size_t i = 0; i < dot; ++i) {
        if (!std::isdigit(static_cast<unsigned char>(filename[i])))
            return false;
        val = val * 10u + static_cast<uint64_t>(filename[i] - '0');
        if (val > 0xFFFFFFFFull)
            return false;
    }
    out_index = static_cast<uint32_t>(val);
    return true;
}

inline std::filesystem::path executable_dir() {
#ifdef _WIN32
    char buf[MAX_PATH] = {};
    const DWORD n = GetModuleFileNameA(nullptr, buf, MAX_PATH);
    if (n > 0 && n < MAX_PATH)
        return std::filesystem::path(buf).parent_path();
#endif
    return {};
}

inline std::string get_env_string(const char *name) {
#ifdef _WIN32
    char buf[1024] = {};
    const DWORD n = GetEnvironmentVariableA(name, buf, static_cast<DWORD>(sizeof(buf)));
    if (n > 0 && n < sizeof(buf))
        return std::string(buf, n);
    return {};
#else
    const char *e = std::getenv(name);
    return (e && *e) ? std::string(e) : std::string();
#endif
}

} // namespace d00_detail

inline bool is_naga_mod_enabled() {
    const std::string e = d00_detail::get_env_string("PS3_MOD_NAGA");
    if (e.empty())
        return true; // Enabled by default for Phase 1 testing; set PS3_MOD_NAGA=0 to disable.
    std::string lower;
    for (char c : e)
        lower.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
    return !(lower == "0" || lower == "off" || lower == "false" || lower == "no");
}

inline D00PathKind classify_d00_path(const char *path) {
    if (!path || !*path)
        return D00PathKind::None;
    const char *base = path;
    for (const char *p = path; *p; ++p) {
        if (*p == '/' || *p == '\\')
            base = p + 1;
    }
    auto eq_ci = [](const char *a, const char *b) {
        while (*a && *b) {
            if (std::tolower(static_cast<unsigned char>(*a)) !=
                std::tolower(static_cast<unsigned char>(*b))) {
                return false;
            }
            ++a;
            ++b;
        }
        return *a == '\0' && *b == '\0';
    };
    if (eq_ci(base, "d00.bin"))
        return D00PathKind::Bin;
    if (eq_ci(base, "d00.arc"))
        return D00PathKind::Arc;
    return D00PathKind::None;
}

inline std::string resolve_d00_bin_path(const char *vfs_root) {
    if (!vfs_root || !*vfs_root)
        return {};
    const std::filesystem::path root(vfs_root);
    const std::array<std::filesystem::path, 3> candidates = {
        root / "PS3_GAME" / "USRDIR" / "D00.BIN",
        root / "USRDIR" / "D00.BIN",
        root / "D00.BIN",
    };
    std::error_code ec;
    for (const auto &c : candidates) {
        if (std::filesystem::is_regular_file(c, ec))
            return c.string();
    }
    return {};
}

inline std::string resolve_naga_mod_dir(const char *vfs_root) {
    std::error_code ec;
    if (const std::string env_dir = d00_detail::get_env_string("PS3_MOD_NAGA_DIR"); !env_dir.empty()) {
        const std::filesystem::path p(env_dir);
        if (std::filesystem::is_directory(p, ec))
            return p.string();
    }

    std::vector<std::filesystem::path> candidates;
    if (const std::string rl = d00_detail::get_env_string("RECOMPLAUNCHER_DATA"); !rl.empty()) {
        candidates.emplace_back(std::filesystem::path(rl) / "mods" / "white_naga");
    }
    if (const std::string la = d00_detail::get_env_string("LOCALAPPDATA"); !la.empty()) {
        candidates.emplace_back(std::filesystem::path(la) / "BakuganRecomp" / "mods" / "white_naga");
    }
    candidates.emplace_back(std::filesystem::path("mods") / "naga");
    if (vfs_root && *vfs_root) {
        const std::filesystem::path vr(vfs_root);
        candidates.emplace_back(vr / "mods" / "naga");
        candidates.emplace_back(vr.parent_path() / "mods" / "naga");
        candidates.emplace_back(vr.parent_path().parent_path() / "mods" / "naga");
    }
    const std::filesystem::path exe_dir = d00_detail::executable_dir();
    if (!exe_dir.empty()) {
        candidates.emplace_back(exe_dir / "mods" / "naga");
        candidates.emplace_back(exe_dir.parent_path() / "mods" / "naga");
        candidates.emplace_back(exe_dir.parent_path().parent_path() / "mods" / "naga");
    }
    for (const auto &c : candidates) {
        if (!c.empty() && std::filesystem::is_directory(c, ec))
            return c.string();
    }
    return {};
}

inline bool is_alpha_hydranoid_mod_enabled() {
    const std::string e = d00_detail::get_env_string("PS3_MOD_ALPHA_HYDRANOID");
    if (e.empty())
        return true;
    return !(e == "0" || e == "false" || e == "FALSE" || e == "off" || e == "OFF");
}

inline std::string resolve_alpha_hydranoid_mod_dir(const char *vfs_root) {
    if (const std::string env_dir = d00_detail::get_env_string("PS3_MOD_ALPHA_HYDRANOID_DIR"); !env_dir.empty()) {
        if (std::filesystem::is_directory(env_dir))
            return env_dir;
    }
    std::vector<std::filesystem::path> candidates;
    if (const std::string la = d00_detail::get_env_string("LOCALAPPDATA"); !la.empty())
        candidates.emplace_back(std::filesystem::path(la) / "BakuganRecomp" / "mods" / "alpha_hydranoid");
    candidates.emplace_back(std::filesystem::path("mods") / "alpha-hydranoid");
    if (vfs_root && vfs_root[0]) {
        const std::filesystem::path vr(vfs_root);
        candidates.emplace_back(vr / "mods" / "alpha-hydranoid");
        candidates.emplace_back(vr.parent_path() / "mods" / "alpha-hydranoid");
        candidates.emplace_back(vr.parent_path().parent_path() / "mods" / "alpha-hydranoid");
    }
    if (const auto exe_dir = d00_detail::executable_dir(); !exe_dir.empty()) {
        candidates.emplace_back(exe_dir / "mods" / "alpha-hydranoid");
        candidates.emplace_back(exe_dir.parent_path() / "mods" / "alpha-hydranoid");
        candidates.emplace_back(exe_dir.parent_path().parent_path() / "mods" / "alpha-hydranoid");
    }
    for (const auto &c : candidates) {
        if (std::filesystem::is_directory(c) && std::filesystem::is_regular_file(c / "d00" / "5390.bin"))
            return c.string();
    }
    return {};
}

inline bool load_d00_overlay(const std::string &d00_bin_path,
                             const std::string &mod_dir,
                             D00Overlay &out,
                             bool require_naga_core = true) {
    out = D00Overlay{};
    if (d00_bin_path.empty() || mod_dir.empty())
        return false;

    std::vector<uint8_t> bin;
    if (!d00_detail::read_file_bytes(d00_bin_path, bin))
        return false;
    if (bin.size() < 0x24u || std::memcmp(bin.data(), "PAA\0", 4) != 0)
        return false;

    const uint32_t count = d00_detail::read_be32(bin.data() + 0x08u);
    const size_t off_table = 0x20u + static_cast<size_t>(count) * 16u;
    if (count == 0 || off_table + static_cast<size_t>(count) * 4u > bin.size())
        return false;

    // Ensure real D00.ARC offsets never overlap kVirtualBase (guards against silent corruption of tail files).
    for (uint32_t i = 0; i < count; ++i) {
        const uint64_t sz = d00_detail::read_be32(bin.data() + 0x20u + static_cast<size_t>(i) * 16u + 4u);
        const uint64_t ao = d00_detail::read_be32(bin.data() + off_table + static_cast<size_t>(i) * 4u);
        if (ao + sz > static_cast<uint64_t>(D00Overlay::kVirtualBase))
            return false;
    }

    std::vector<std::pair<uint32_t, std::filesystem::path>> files;
    std::error_code ec;
    for (const auto &entry : std::filesystem::directory_iterator(mod_dir, ec)) {
        if (!entry.is_regular_file(ec))
            continue;
        uint32_t idx = 0;
        if (d00_detail::parse_index_filename(entry.path().filename().string(), idx))
            files.emplace_back(idx, entry.path());
    }
    if (files.empty() || files.size() > D00Overlay::kMaxVirtualEntries)
        return false;
    std::sort(files.begin(), files.end(),
              [](const auto &a, const auto &b) { return a.first < b.first; });

    static constexpr std::array<uint32_t, 7> kNagaCoreIndices = {
        811u, 812u, 813u, 814u, 815u, 816u, 4016u};
    if (require_naga_core) {
        for (uint32_t req : kNagaCoreIndices) {
            const bool found = std::any_of(files.begin(), files.end(),
                                           [req](const auto &p) { return p.first == req; });
            if (!found)
                return false;
        }
    }

    out.virtual_files.reserve(files.size());
    for (const auto &[idx, path] : files) {
        if (idx >= count)
            return false;
        std::vector<uint8_t> payload;
        if (!d00_detail::read_file_bytes(path, payload) ||
            payload.size() > D00Overlay::kVirtualStride) {
            out = D00Overlay{};
            return false;
        }
        const uint32_t slot = static_cast<uint32_t>(out.virtual_files.size());
        const uint32_t virtual_off = D00Overlay::kVirtualBase + slot * D00Overlay::kVirtualStride;
        d00_detail::write_be32(bin.data() + 0x20u + static_cast<size_t>(idx) * 16u + 4u,
                               static_cast<uint32_t>(payload.size()));
        d00_detail::write_be32(bin.data() + off_table + static_cast<size_t>(idx) * 4u,
                               virtual_off);
        out.virtual_files.push_back(std::move(payload));
    }

    out.d00_bin = std::move(bin);
    out.patched_entries = out.virtual_files.size();
    out.virtual_arc_end = static_cast<uint64_t>(D00Overlay::kVirtualBase) +
                          static_cast<uint64_t>(out.virtual_files.size()) *
                              D00Overlay::kVirtualStride;
    out.active = true;
    return true;
}

} // namespace bakugan
