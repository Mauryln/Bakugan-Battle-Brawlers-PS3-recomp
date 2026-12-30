#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "d00_overlay.h"
#include "arena_archive.h"
#include "ds_music_mod.h"
#include "extra_players_audio.h"
#include "female_mc_mod.h"
#include "portrait_patch.h"
#include "pt_br_mod.h"

#ifdef _WIN32
#include <windows.h>
#endif
#include <atomic>
#include <cctype>
#include <cstdlib>
#include <mutex>
#include <string>

// Wrap upstream ppu_fs.cpp without modifying ps3recomp-src/.
#define ppu_fs_register ppu_fs_register_upstream
#include "ppu_fs.cpp"
#undef ppu_fs_register

namespace {

bakugan::D00Overlay g_d00_overlay;
bakugan::arena::Archive g_arena_archive;
std::mutex g_d00_fd_mtx;
bakugan::D00PathKind g_d00_fd_kind[FS_MAX] = {};
uint64_t g_d00_fd_pos[FS_MAX] = {};
std::mutex g_voice_fd_mtx;
std::string g_voice_pending[FS_MAX];
uint8_t g_voice_started[FS_MAX] = {};

bool voice_alias_from_path(const char *gpath, std::string &alias) {
    if (!gpath || !*gpath)
        return false;
    std::string path(gpath);
    for (char &c : path)
        if (c == '\\') c = '/';
    for (char &c : path)
        if (c >= 'a' && c <= 'z') c = char(c - 'a' + 'A');
    if (path.find("/SOUND/") == std::string::npos)
        return false;
    const size_t slash = path.rfind('/');
    std::string name = slash == std::string::npos ? path : path.substr(slash + 1);
    if (name.size() != 12u || name.compare(7u, 5u, ".PAST") != 0)
        return false;
    if (name.compare(0u, 3u, "VCM") != 0 && name.compare(0u, 3u, "VCP") != 0)
        return false;
    for (size_t i = 3u; i < 7u; ++i)
        if (name[i] < '0' || name[i] > '9')
            return false;
    for (char &c : name)
        if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');
    alias = std::move(name);
    return true;
}

void voice_note_open(int fd, const char *gpath) {
    if (fd < 0 || fd >= FS_MAX)
        return;
    std::string alias;
    const bool voice = voice_alias_from_path(gpath, alias);
    {
        std::lock_guard<std::mutex> lock(g_voice_fd_mtx);
        g_voice_started[fd] = 0;
        if (voice)
            g_voice_pending[fd] = alias;
        else
            g_voice_pending[fd].clear();
    }
    if (voice) {
        fprintf(stderr, "[pt-br][voice] open alias=\"%s\" t=%llu\n", alias.c_str(),
                (unsigned long long)bakugan::ptbr::steady_ms());
        bakugan::ptbr::caption_runtime().on_voice_preload(alias);
    }
}

void voice_note_read(int fd, uint64_t offset, size_t size) {
    if (fd < 0 || fd >= FS_MAX)
        return;
    std::string alias;
    {
        std::lock_guard<std::mutex> lock(g_voice_fd_mtx);
        if (g_voice_pending[fd].empty() || g_voice_started[fd])
            return;
        alias = g_voice_pending[fd];
    }
    // The 48-byte SNDP header (and zero-byte probes) are read while the
    // sound engine preloads the clip; wait for sample payload before showing.
    if (size == 0 || (offset <= 48 && size <= 48 - offset)) {
        fprintf(stderr, "[pt-br][voice] header alias=\"%s\" off=%llu size=%zu t=%llu\n",
                alias.c_str(), (unsigned long long)offset, size,
                (unsigned long long)bakugan::ptbr::steady_ms());
        return;
    }
    {
        std::lock_guard<std::mutex> lock(g_voice_fd_mtx);
        if (g_voice_started[fd])
            return;
        g_voice_started[fd] = 1;
    }
    const uint64_t payload_t = bakugan::ptbr::steady_ms();
    auto &caption = bakugan::ptbr::caption_runtime();
    if (caption.voice_is_selection_alias(alias)) {
        caption.defer_voice(static_cast<uint64_t>(fd), alias, payload_t);
        fprintf(stderr, "[pt-br][voice] defer alias=\"%s\" t=%llu\n",
                alias.c_str(), (unsigned long long)payload_t);
    } else {
        fprintf(stderr, "[pt-br][voice] payload alias=\"%s\" off=%llu size=%zu t=%llu\n",
                alias.c_str(), (unsigned long long)offset, size, (unsigned long long)payload_t);
        caption.on_voice_start(static_cast<uint64_t>(fd), alias);
    }
}

void voice_note_close(int fd) {
    if (fd < 0 || fd >= FS_MAX)
        return;
    std::lock_guard<std::mutex> lock(g_voice_fd_mtx);
    g_voice_pending[fd].clear();
    g_voice_started[fd] = 0;
}

struct VoiceMemRegion {
    uint32_t start = 0;
    uint32_t size = 0;
};

bool voice_region_contains(const std::vector<VoiceMemRegion> &regions, uint32_t off, uint32_t len) {
    for (const auto &region : regions) {
        if (off >= region.start && uint64_t(off) + len <= uint64_t(region.start) + region.size)
            return true;
    }
    return false;
}

bool voice_scan_slots_for_alias(const std::string &alias) {
    if (!vm_base)
        return false;
    std::string tag = bakugan::ptbr::caption_runtime().voice_tag_for_alias(alias);
    if (tag.empty())
        return false;
    if (tag.size() > 16u)
        tag.resize(16u);
    std::vector<VoiceMemRegion> regions;
    const uintptr_t host_base = reinterpret_cast<uintptr_t>(vm_base);
    uintptr_t cursor = host_base;
    const uintptr_t end = host_base + 0x100000000ull;
    for (int guard = 0; cursor < end && guard < 100000; ++guard) {
        MEMORY_BASIC_INFORMATION mbi{};
        if (VirtualQuery(reinterpret_cast<LPCVOID>(cursor), &mbi, sizeof(mbi)) != sizeof(mbi))
            break;
        if (mbi.State == MEM_COMMIT && !(mbi.Protect & (PAGE_NOACCESS | PAGE_GUARD))) {
            const uint64_t guest_off = static_cast<uint64_t>(cursor - host_base);
            if (guest_off < 0x100000000ull) {
                const uint64_t avail = 0x100000000ull - guest_off;
                VoiceMemRegion region;
                region.start = static_cast<uint32_t>(guest_off);
                region.size = static_cast<uint32_t>(std::min<uint64_t>(mbi.RegionSize, avail));
                if (region.size)
                    regions.push_back(region);
            }
        }
        const uintptr_t next = reinterpret_cast<uintptr_t>(mbi.BaseAddress) + mbi.RegionSize;
        if (next <= cursor)
            break;
        cursor = next;
    }
    if (regions.empty())
        return false;
    std::vector<uint32_t> occurrences;
    for (const auto &region : regions) {
        if (region.size < tag.size())
            continue;
        const uint8_t *data = vm_base + region.start;
        size_t pos = 0;
        while (pos + tag.size() <= region.size && occurrences.size() < 32) {
            const size_t remain = region.size - pos - tag.size() + 1;
            const void *found = std::memchr(data + pos, static_cast<unsigned char>(tag[0]), remain);
            if (!found)
                break;
            const size_t at = static_cast<const uint8_t *>(found) - data;
            if (std::memcmp(data + at, tag.data(), tag.size()) == 0)
                occurrences.push_back(region.start + static_cast<uint32_t>(at));
            pos = at + 1;
        }
    }
    auto rd32 = [&](uint32_t a) -> uint32_t {
        return (uint32_t(vm_base[a]) << 24) | (uint32_t(vm_base[a + 1]) << 16) |
               (uint32_t(vm_base[a + 2]) << 8) | uint32_t(vm_base[a + 3]);
    };
    size_t matches = 0;
    for (uint32_t occurrence : occurrences) {
        if (occurrence < 200u)
            continue;
        const uint32_t a = occurrence - 200u;
        if (a < 0x10000u)
            continue;
        const unsigned char b0 = static_cast<unsigned char>(a >> 24);
        const unsigned char b1 = static_cast<unsigned char>(a >> 16);
        const unsigned char b2 = static_cast<unsigned char>(a >> 8);
        const unsigned char b3 = static_cast<unsigned char>(a);
        for (const auto &region : regions) {
            if (region.size < 0x2C8u)
                continue;
            const uint32_t first = (region.start + 3u) & ~3u;
            if (first + 0x2C8u > region.start + region.size)
                continue;
            const uint32_t limit = region.start + region.size - 0x2C8u;
            for (uint32_t off = first; off <= limit; off += 4u) {
                if (vm_base[off + 0x34u] != b0 || vm_base[off + 0x35u] != b1 ||
                    vm_base[off + 0x36u] != b2 || vm_base[off + 0x37u] != b3)
                    continue;
                const uint8_t state = vm_base[off + 0x20u];
                const uint32_t size = rd32(off + 0x28Cu);
                const uint32_t rate = rd32(off + 0x2A8u);
                const uint32_t paused = rd32(off + 0x2C4u);
                if (state > 3u || !size || size > 8u * 1024u * 1024u ||
                    rate < 8000u || rate > 96000u || paused > 1u)
                    continue;
                bakugan::ptbr::caption_runtime().register_audio_slot(off);
                ++matches;
            }
        }
    }
    fprintf(stderr, "[pt-br][voice] scan alias=\"%s\" occ=%zu slots=%zu ready=%d\n",
            alias.c_str(), occurrences.size(), matches,
            bakugan::ptbr::caption_runtime().audio_slots_ready() ? 1 : 0);
    return matches != 0;
}

struct PortraitArcEntry {
    uint64_t arc_off = 0;
    uint32_t size = 0;
    uint8_t state = 0; // 0 = unknown, 1 = clean (no dummy), 2 = patched
    std::vector<uint8_t> patched_bytes;
};

struct PortraitArcBridge {
    bool active = false;
    std::string arc_path;
    bakugan::PortraitPatchCache cache;
    std::vector<PortraitArcEntry> entries;
    uint64_t min_arc_start = UINT64_MAX;
    uint64_t max_arc_end = 0;
    std::mutex mtx;

    bool init(const char *vfs_root) {
        active = false;
        entries.clear();
        min_arc_start = UINT64_MAX;
        max_arc_end = 0;
        if (!vfs_root || !*vfs_root)
            return false;

        const std::string bin_path = bakugan::resolve_d00_bin_path(vfs_root);
        if (bin_path.empty())
            return false;
        std::filesystem::path ap(bin_path);
        ap.replace_filename("D00.ARC");
        std::error_code ec;
        if (!std::filesystem::is_regular_file(ap, ec))
            return false;
        arc_path = ap.string();

        bakugan::load_portrait_patch_cache(vfs_root, cache);

        std::vector<uint8_t> paa;
        if (!bakugan::d00_detail::read_file_bytes(bin_path, paa))
            return false;
        if (paa.size() < 0x24u || std::memcmp(paa.data(), "PAA\0", 4) != 0)
            return false;

        const uint32_t count = bakugan::d00_detail::read_be32(paa.data() + 0x08u);
        const uint32_t table_off = bakugan::d00_detail::read_be32(paa.data() + 0x0Cu);
        const size_t off_table = 0x20u + static_cast<size_t>(count) * 16u;
        if (count == 0 || static_cast<size_t>(table_off) + static_cast<size_t>(count) * 16u > paa.size() ||
            off_table + static_cast<size_t>(count) * 4u > paa.size()) {
            return false;
        }

        for (uint32_t i = 0; i < count; ++i) {
            const uint8_t *ent = paa.data() + table_off + static_cast<size_t>(i) * 16u;
            const uint32_t name_off = bakugan::d00_detail::read_be32(ent);
            const uint32_t sz = bakugan::d00_detail::read_be32(ent + 4u);
            if (name_off >= paa.size() || sz < 0x100u || sz > 2u * 1024u * 1024u)
                continue;
            const char *name = reinterpret_cast<const char *>(paa.data() + name_off);
            const size_t max_name = paa.size() - name_off;
            const size_t nlen = ::strnlen(name, max_name);
            // Match "texture/bakugan/XX.bin" (22) and "texture/bakugan/XX_YY.bin" (25).
            if ((nlen == 22u || nlen == 25u) &&
                std::strncmp(name, "texture/bakugan/", 16) == 0 &&
                std::isdigit(static_cast<unsigned char>(name[16])) &&
                std::isdigit(static_cast<unsigned char>(name[17])) &&
                std::strcmp(name + nlen - 4u, ".bin") == 0) {
                const uint64_t ao = bakugan::d00_detail::read_be32(paa.data() + off_table + static_cast<size_t>(i) * 4u);
                PortraitArcEntry e;
                e.arc_off = ao;
                e.size = sz;
                entries.push_back(std::move(e));
                if (ao < min_arc_start)
                    min_arc_start = ao;
                if (ao + sz > max_arc_end)
                    max_arc_end = ao + sz;
            }
        }
        std::sort(entries.begin(), entries.end(),
                  [](const PortraitArcEntry &a, const PortraitArcEntry &b) { return a.arc_off < b.arc_off; });
        active = !entries.empty();
        return active;
    }

    bool overlaps(uint64_t off, uint64_t len) const {
        if (!active || len == 0 || off >= max_arc_end || off + len <= min_arc_start)
            return false;
        const uint64_t end = off + len;
        auto it = std::lower_bound(entries.begin(), entries.end(), off,
                                   [](const PortraitArcEntry &e, uint64_t pos) {
                                       return (e.arc_off + e.size) <= pos;
                                   });
        return it != entries.end() && it->arc_off < end;
    }

    bool apply_slice(uint64_t off, uint8_t *dst, size_t len) {
        if (!active || !dst || len == 0 || off >= max_arc_end || off + len <= min_arc_start)
            return false;
        const uint64_t end = off + len;
        auto it = std::lower_bound(entries.begin(), entries.end(), off,
                                   [](const PortraitArcEntry &e, uint64_t pos) {
                                       return (e.arc_off + e.size) <= pos;
                                   });
        if (it == entries.end() || it->arc_off >= end)
            return false;

        bool modified = false;
        std::lock_guard<std::mutex> lock(mtx);
        for (; it != entries.end() && it->arc_off < end; ++it) {
            if (it->state == 0u) {
                std::ifstream farc(arc_path, std::ios::binary);
                std::vector<uint8_t> buf(it->size);
                if (farc && farc.seekg(static_cast<std::streamoff>(it->arc_off), std::ios::beg) &&
                    farc.read(reinterpret_cast<char *>(buf.data()), static_cast<std::streamsize>(it->size)) &&
                    farc.gcount() == static_cast<std::streamsize>(it->size)) {
                    const size_t n = bakugan::patch_bakugan_portrait_par(buf.data(), buf.size(), &cache, true);
                    if (n > 0u) {
                        it->patched_bytes = std::move(buf);
                        it->state = 2u;
                    } else {
                        it->state = 1u;
                    }
                } else {
                    it->state = 1u;
                }
            }
            if (it->state == 2u) {
                const uint64_t ov_start = (off > it->arc_off) ? off : it->arc_off;
                const uint64_t ov_end = (end < it->arc_off + it->size) ? end : (it->arc_off + it->size);
                if (ov_end > ov_start) {
                    std::memcpy(dst + static_cast<size_t>(ov_start - off),
                                it->patched_bytes.data() + static_cast<size_t>(ov_start - it->arc_off),
                                static_cast<size_t>(ov_end - ov_start));
                    modified = true;
                }
            }
        }
        return modified;
    }
};

PortraitArcBridge g_portrait_fs;
bakugan::DsMusicMod g_ds_music;
bakugan::extras::BattleAudio g_battle_audio;
bakugan::female_mc::VoiceStreams g_female_mc_voices;
bakugan::ptbr::Pack g_ptbr;

void d00_cellFsOpen(ppu_context *ctx) {
    char gpath[1024] = {};
    guest_strcpy(gpath, static_cast<uint32_t>(ctx->gpr[3]), sizeof(gpath));
    const uint32_t flags = static_cast<uint32_t>(ctx->gpr[4]);
    const uint32_t fd_ptr = static_cast<uint32_t>(ctx->gpr[5]);

    if ((g_ds_music.active || bakugan::extras::enabled || g_female_mc_voices.active) &&
        (flags & 0x3u) == CELL_FS_O_RDONLY) {
        std::atomic<unsigned>* turn = nullptr;
        const auto clip = g_battle_audio.lookup(gpath, &turn);
        const std::string *override_path = !clip.empty() ? &clip :
            (g_female_mc_voices.active ? g_female_mc_voices.lookup(gpath) : nullptr);
        if (!override_path && g_ds_music.active)
            override_path = g_ds_music.lookup(gpath);
        if (override_path) {
            const int hfd = open(override_path->c_str(), O_RDONLY | O_BINARY, 0666);
            if (hfd >= 0) {
                FILE *f = fdopen(hfd, "rb");
                if (f) {
                    const int fd = fd_alloc_file(f);
                    if (fd >= 0) {
                        if (turn) ++*turn;
                        if (fd < FS_MAX) {
                            std::lock_guard<std::mutex> lock(g_d00_fd_mtx);
                            g_d00_fd_kind[fd] = bakugan::D00PathKind::None;
                            g_d00_fd_pos[fd] = 0;
                        }
                        if (fd_ptr)
                            vm_write32(fd_ptr, static_cast<uint32_t>(fd));
                        g_fd_usm[fd] = 0;
                        std::strncpy(g_fd_path[fd], gpath, sizeof(g_fd_path[fd]) - 1);
                        g_fd_path[fd][sizeof(g_fd_path[fd]) - 1] = '\0';
                        fprintf(stderr, "[audio-mod] open '%s' -> '%s' (fd %d)\n",
                                gpath, override_path->c_str(), fd);
                        voice_note_open(fd, gpath);
                        ctx->gpr[3] = CELL_OK;
                        return;
                    }
                    std::fclose(f);
                } else {
                    close(hfd);
                }
            }
        }
    }

    cellFsOpen(ctx);
    if (ctx->gpr[3] != CELL_OK)
        return;

    const int fd = fd_ptr ? static_cast<int>(guest_be32(fd_ptr)) : -1;
    const bakugan::D00PathKind kind = bakugan::classify_d00_path(gpath);
    if (fd >= 0 && fd < FS_MAX) {
        std::lock_guard<std::mutex> lock(g_d00_fd_mtx);
        g_d00_fd_kind[fd] = kind;
        g_d00_fd_pos[fd] = 0;
    }
    if (fd >= 0)
        voice_note_open(fd, gpath);
}

void d00_cellFsClose(ppu_context *ctx) {
    const int fd = static_cast<int>(static_cast<uint32_t>(ctx->gpr[3]));
    if (fd >= 0 && fd < FS_MAX) {
        std::lock_guard<std::mutex> lock(g_d00_fd_mtx);
        g_d00_fd_kind[fd] = bakugan::D00PathKind::None;
        g_d00_fd_pos[fd] = 0;
    }
    voice_note_close(fd);
    cellFsClose(ctx);
}

void d00_cellFsStat(ppu_context *ctx) {
    char gpath[1024] = {};
    guest_strcpy(gpath, static_cast<uint32_t>(ctx->gpr[3]), sizeof(gpath));
    const uint32_t sb = static_cast<uint32_t>(ctx->gpr[4]);

    if (g_ds_music.active || bakugan::extras::enabled || g_female_mc_voices.active) {
        const auto clip = g_battle_audio.lookup(gpath);
        const std::string *override_path = !clip.empty() ? &clip :
            (g_female_mc_voices.active ? g_female_mc_voices.lookup(gpath) : nullptr);
        if (!override_path && g_ds_music.active)
            override_path = g_ds_music.lookup(gpath);
        if (override_path) {
            fs_stat64_t st{};
            if (FS_STAT64(override_path->c_str(), &st) == 0) {
                if (sb)
                    write_stat(sb, CELL_FS_S_IFREG | 0x1B6, static_cast<uint64_t>(st.st_size));
                ctx->gpr[3] = CELL_OK;
                return;
            }
        }
    }

    const bakugan::D00PathKind kind = bakugan::classify_d00_path(gpath);

    if (kind == bakugan::D00PathKind::Bin && g_d00_overlay.active) {
        if (sb)
            write_stat(sb, CELL_FS_S_IFREG | 0x1B6, static_cast<uint64_t>(g_d00_overlay.d00_bin.size()));
        ctx->gpr[3] = CELL_OK;
        return;
    }

    cellFsStat(ctx);
    if (kind == bakugan::D00PathKind::Arc && g_d00_overlay.active && ctx->gpr[3] == CELL_OK && sb) {
        const uint64_t sz = guest_be64(sb + 0x24u);
        if (sz < g_d00_overlay.virtual_arc_end)
            vm_write64(sb + 0x24u, g_d00_overlay.virtual_arc_end);
    }
}

void d00_cellFsFstat(ppu_context *ctx) {
    const int fd = static_cast<int>(static_cast<uint32_t>(ctx->gpr[3]));
    const uint32_t sb = static_cast<uint32_t>(ctx->gpr[4]);
    bakugan::D00PathKind kind = bakugan::D00PathKind::None;
    if (fd >= 0 && fd < FS_MAX) {
        std::lock_guard<std::mutex> lock(g_d00_fd_mtx);
        kind = g_d00_fd_kind[fd];
    }

    if (kind == bakugan::D00PathKind::Bin && g_d00_overlay.active) {
        if (sb)
            write_stat(sb, CELL_FS_S_IFREG | 0x1B6, static_cast<uint64_t>(g_d00_overlay.d00_bin.size()));
        ctx->gpr[3] = CELL_OK;
        return;
    }

    cellFsFstat(ctx);
    if (kind == bakugan::D00PathKind::Arc && g_d00_overlay.active && ctx->gpr[3] == CELL_OK && sb) {
        const uint64_t sz = guest_be64(sb + 0x24u);
        if (sz < g_d00_overlay.virtual_arc_end)
            vm_write64(sb + 0x24u, g_d00_overlay.virtual_arc_end);
    }
}

void d00_cellFsLseek(ppu_context *ctx) {
    const int fd = static_cast<int>(static_cast<uint32_t>(ctx->gpr[3]));
    const int64_t off = static_cast<int64_t>(ctx->gpr[4]);
    const uint32_t wh = static_cast<uint32_t>(ctx->gpr[5]);
    const uint32_t pos_ptr = static_cast<uint32_t>(ctx->gpr[6]);

    bakugan::D00PathKind kind = bakugan::D00PathKind::None;
    uint64_t cur_pos = 0;
    if (fd >= 0 && fd < FS_MAX) {
        std::lock_guard<std::mutex> lock(g_d00_fd_mtx);
        kind = g_d00_fd_kind[fd];
        cur_pos = g_d00_fd_pos[fd];
    }

    if (kind == bakugan::D00PathKind::Bin && g_d00_overlay.active) {
        int64_t base = 0;
        if (wh == CELL_FS_SEEK_CUR)
            base = static_cast<int64_t>(cur_pos);
        else if (wh == CELL_FS_SEEK_END)
            base = static_cast<int64_t>(g_d00_overlay.d00_bin.size());
        int64_t target = base + off;
        if (target < 0)
            target = 0;
        {
            std::lock_guard<std::mutex> lock(g_d00_fd_mtx);
            g_d00_fd_pos[fd] = static_cast<uint64_t>(target);
        }
        if (pos_ptr)
            vm_write64(pos_ptr, static_cast<uint64_t>(target));
        ctx->gpr[3] = CELL_OK;
        return;
    }

    if (kind == bakugan::D00PathKind::Arc) {
        int64_t target = off;
        if (wh == CELL_FS_SEEK_CUR)
            target = static_cast<int64_t>(cur_pos) + off;
        else if (wh == CELL_FS_SEEK_END)
            target = static_cast<int64_t>(g_d00_overlay.virtual_arc_end) + off;
        if (target < 0)
            target = 0;

        if (g_d00_overlay.active && static_cast<uint64_t>(target) >= bakugan::D00Overlay::kVirtualBase) {
            {
                std::lock_guard<std::mutex> lock(g_d00_fd_mtx);
                g_d00_fd_pos[fd] = static_cast<uint64_t>(target);
            }
            if (pos_ptr)
                vm_write64(pos_ptr, static_cast<uint64_t>(target));
            ctx->gpr[3] = CELL_OK;
            return;
        }

        // Convert SEEK_CUR/SEEK_END back into absolute SEEK_SET on the host FILE* if needed.
        if (g_d00_overlay.active && wh != CELL_FS_SEEK_SET && cur_pos >= bakugan::D00Overlay::kVirtualBase) {
            ctx->gpr[4] = static_cast<uint64_t>(target);
            ctx->gpr[5] = CELL_FS_SEEK_SET;
        }
        cellFsLseek(ctx);
        if (ctx->gpr[3] == CELL_OK && g_files[fd]) {
            const int64_t p = FS_TELL64(g_files[fd]);
            std::lock_guard<std::mutex> lock(g_d00_fd_mtx);
            g_d00_fd_pos[fd] = (p >= 0) ? static_cast<uint64_t>(p) : 0u;
        }
        return;
    }

    cellFsLseek(ctx);
}

void d00_cellFsRead(ppu_context *ctx) {
    const int fd = static_cast<int>(static_cast<uint32_t>(ctx->gpr[3]));
    const uint32_t buf = static_cast<uint32_t>(ctx->gpr[4]);
    uint64_t nbytes = ctx->gpr[5];
    const uint32_t nread_ptr = static_cast<uint32_t>(ctx->gpr[6]);

    bakugan::D00PathKind kind = bakugan::D00PathKind::None;
    uint64_t cur_pos = 0;
    if (fd >= 0 && fd < FS_MAX) {
        std::lock_guard<std::mutex> lock(g_d00_fd_mtx);
        kind = g_d00_fd_kind[fd];
        cur_pos = g_d00_fd_pos[fd];
    }

    if (kind == bakugan::D00PathKind::Bin && g_d00_overlay.active) {
        if (ppu_vm_size && static_cast<uint64_t>(buf) + nbytes > ppu_vm_size)
            nbytes = ppu_vm_size - buf;
        fs_prefault(buf, nbytes);
        const size_t n = g_d00_overlay.read_virtual_bin(cur_pos, vm_base + buf, static_cast<size_t>(nbytes));
        if (n)
            ps3_guest_stamp(buf, static_cast<uint32_t>(n));
        {
            std::lock_guard<std::mutex> lock(g_d00_fd_mtx);
            g_d00_fd_pos[fd] = cur_pos + n;
        }
        if (nread_ptr)
            vm_write64(nread_ptr, static_cast<uint64_t>(n));
        ctx->gpr[3] = CELL_OK;
        return;
    }

    if (kind == bakugan::D00PathKind::Arc) {
        if (g_d00_overlay.active && cur_pos >= bakugan::D00Overlay::kVirtualBase) {
            if (ppu_vm_size && static_cast<uint64_t>(buf) + nbytes > ppu_vm_size)
                nbytes = ppu_vm_size - buf;
            fs_prefault(buf, nbytes);
            size_t n = 0;
            g_d00_overlay.read_virtual_arc(cur_pos, vm_base + buf, static_cast<size_t>(nbytes), n);
            if (n)
                ps3_guest_stamp(buf, static_cast<uint32_t>(n));
            {
                std::lock_guard<std::mutex> lock(g_d00_fd_mtx);
                g_d00_fd_pos[fd] = cur_pos + n;
            }
            if (nread_ptr)
                vm_write64(nread_ptr, static_cast<uint64_t>(n));
            ctx->gpr[3] = CELL_OK;
            return;
        }

        cellFsRead(ctx);
        if (ctx->gpr[3] == CELL_OK && g_files[fd]) {
            const int64_t p = FS_TELL64(g_files[fd]);
            const uint64_t new_pos = (p >= 0) ? static_cast<uint64_t>(p) : cur_pos;
            const size_t got = (new_pos > cur_pos) ? static_cast<size_t>(new_pos - cur_pos) : 0u;
            g_arena_archive.observe(cur_pos, got);
            if (got > 0u)
                bakugan::ptbr::caption_runtime().observe_arc_read(cur_pos, got);
            bool patched = false;
            if (got > 0u) {
                if (g_battle_audio.patch(cur_pos, vm_base + buf, got)) patched = true;
                if (g_portrait_fs.apply_slice(cur_pos, vm_base + buf, got)) patched = true;
                if (g_ptbr.apply_slice(cur_pos, vm_base + buf, got)) patched = true;
            }
            if (patched)
                ps3_guest_stamp(buf, static_cast<uint32_t>(got));
            std::lock_guard<std::mutex> lock(g_d00_fd_mtx);
            g_d00_fd_pos[fd] = new_pos;
        }
        return;
    }

    const int64_t voice_before = (fd >= 0 && fd < FS_MAX && g_files[fd])
                                     ? FS_TELL64(g_files[fd]) : -1;
    cellFsRead(ctx);
    if (ctx->gpr[3] == CELL_OK) {
        if (voice_before >= 0 && fd >= 0 && fd < FS_MAX && g_files[fd]) {
            const int64_t voice_after = FS_TELL64(g_files[fd]);
            if (voice_after >= voice_before)
                voice_note_read(fd, static_cast<uint64_t>(voice_before),
                                static_cast<size_t>(voice_after - voice_before));
            else
                voice_note_read(fd, 48, 1);
        } else {
            voice_note_read(fd, 48, 1);
        }
    }
}

void d00_cellFsAioRead(ppu_context *ctx) {
    const uint32_t aio = static_cast<uint32_t>(ctx->gpr[3]);
    const uint32_t id_ptr = static_cast<uint32_t>(ctx->gpr[4]);
    const uint32_t cb_opd = static_cast<uint32_t>(ctx->gpr[5]);

    const int fd = static_cast<int>(guest_be32(aio + 0x00u));
    const uint64_t offset = guest_be64(aio + 0x08u);
    const uint32_t buf = guest_be32(aio + 0x10u);
    uint64_t size = guest_be64(aio + 0x18u);

    bakugan::D00PathKind kind = bakugan::D00PathKind::None;
    if (fd >= 0 && fd < FS_MAX) {
        std::lock_guard<std::mutex> lock(g_d00_fd_mtx);
        kind = g_d00_fd_kind[fd];
    }

    const bool handle_virtual = g_d00_overlay.active &&
        ((kind == bakugan::D00PathKind::Bin) ||
         (kind == bakugan::D00PathKind::Arc && offset >= bakugan::D00Overlay::kVirtualBase));
    const bool handle_portrait = !handle_virtual &&
        kind == bakugan::D00PathKind::Arc && (g_portrait_fs.overlaps(offset, size) ||
                                              g_battle_audio.patch(offset, nullptr, size) ||
                                              g_ptbr.overlaps(offset, size));
    if (!handle_virtual && !handle_portrait) {
        cellFsAioRead(ctx);
        if (ctx->gpr[3] == CELL_OK && size > 0)
            voice_note_read(fd, offset, static_cast<size_t>(size));
        if (kind == bakugan::D00PathKind::Arc && ctx->gpr[3] == CELL_OK) {
            g_arena_archive.observe(offset, size);
            bakugan::ptbr::caption_runtime().observe_arc_read(offset, size);
        }
        return;
    }

    static std::atomic<int32_t> s_virtual_aio_id{0x40000000};
    const int32_t id = s_virtual_aio_id++;
    if (id_ptr)
        vm_write32(id_ptr, static_cast<uint32_t>(id));

    if (ppu_vm_size && static_cast<uint64_t>(buf) + size > ppu_vm_size)
        size = ppu_vm_size - buf;
    fs_prefault(buf, size);

    size_t n = 0;
    int32_t err = CELL_OK;
    if (handle_virtual) {
        if (kind == bakugan::D00PathKind::Bin)
            n = g_d00_overlay.read_virtual_bin(offset, vm_base + buf, static_cast<size_t>(size));
        else
            g_d00_overlay.read_virtual_arc(offset, vm_base + buf, static_cast<size_t>(size), n);
    } else if (fd >= 0 && fd < FS_MAX && g_files[fd]) {
        FILE *f = g_files[fd];
        HOST_LOCKFILE(f);
        const int64_t pos = static_cast<int64_t>(HOST_FTELL64(f));
        if (HOST_FSEEK64(f, offset) == 0)
            n = std::fread(vm_base + buf, 1, static_cast<size_t>(size), f);
        if (pos >= 0)
            HOST_FSEEK64(f, pos);
        HOST_UNLOCKFILE(f);
        if (n > 0u) {
            (void)g_battle_audio.patch(offset, vm_base + buf, n);
            (void)g_portrait_fs.apply_slice(offset, vm_base + buf, n);
            (void)g_ptbr.apply_slice(offset, vm_base + buf, n);
            if (kind == bakugan::D00PathKind::Arc)
                bakugan::ptbr::caption_runtime().observe_arc_read(offset, n);
        }
    } else {
        err = CELL_FS_ENOENT;
    }

    if (n)
        ps3_guest_stamp(buf, static_cast<uint32_t>(n));

    ctx->gpr[3] = CELL_OK;
    if (cb_opd) {
        ps3_invoke_guest(cb_opd, aio, static_cast<uint64_t>(static_cast<int64_t>(err)),
                         static_cast<uint64_t>(static_cast<int64_t>(id)),
                         static_cast<uint64_t>(n), 0, 0, 0, 0);
    }
}

} // namespace

extern "C" bool bakugan_voice_scan_selection_alias(const char *alias) {
    if (!alias || !*alias)
        return false;
    return voice_scan_slots_for_alias(alias);
}

bool bakugan_install_portrait_d00_bridge(const char *vfs_root) {
    if (!g_portrait_fs.init(vfs_root))
        return false;
    printf("[store] D00.ARC portrait patch bridge active (%zu texture/bakugan entries, %zu base species)\n",
           g_portrait_fs.entries.size(), g_portrait_fs.cache.species_loaded);
    return true;
}

bool bakugan_install_naga_d00_overlay(const char *vfs_root) {
    const std::string bin_path = bakugan::resolve_d00_bin_path(vfs_root);
    const std::string mod_dir = bakugan::resolve_naga_mod_dir(vfs_root);
    if (bin_path.empty() || mod_dir.empty()) {
        fprintf(stderr, "[naga] overlay skipped (bin='%s', mod_dir='%s'; run python tools/build_naga_assets.py)\n",
                bin_path.c_str(), mod_dir.c_str());
        return false;
    }
    if (!bakugan::load_d00_overlay(bin_path, mod_dir, g_d00_overlay, true)) {
        fprintf(stderr, "[naga] overlay load failed from '%s' (run python tools/build_naga_assets.py)\n",
                mod_dir.c_str());
        return false;
    }
    printf("[naga] D00 overlay active (%zu entries from %s)\n",
           g_d00_overlay.patched_entries, mod_dir.c_str());
    return true;
}

bool bakugan_install_alpha_hydranoid_d00_overlay(const char *vfs_root) {
    const std::string bin_path = bakugan::resolve_d00_bin_path(vfs_root);
    const std::string mod_dir = bakugan::resolve_alpha_hydranoid_mod_dir(vfs_root);
    if (bin_path.empty() || mod_dir.empty())
        return false;
    if (!bakugan::female_mc::mount(g_d00_overlay, bin_path, mod_dir)) {
        fprintf(stderr, "[alpha-hydranoid] D00 overlay load failed from '%s'\n", mod_dir.c_str());
        return false;
    }
    printf("[alpha-hydranoid] D00 overlay active (%zu total entries from %s)\n",
           g_d00_overlay.patched_entries, mod_dir.c_str());
    return true;
}

bool bakugan_install_ds_music_bridge(const char *vfs_root) {
    if (!g_ds_music.init(vfs_root))
        return false;
    printf("[audio-mod] DS soundtrack active (%zu tracks from %s)\n",
           g_ds_music.tracks.size(), g_ds_music.mod_dir.c_str());
    return true;
}

#include "extra_players_mount.inc"

extern "C" void ppu_fs_register(void) {
    if (bakugan::ptbr::is_lang_ptbr()) {
        g_ptbr.init(ppu_vfs_root);
        if (g_ptbr.active)
            bakugan::ptbr::caption_runtime().init(g_ptbr.dir, ppu_vfs_root);
        else
            bakugan::ptbr::caption_runtime().reset();
    } else {
        g_ptbr.reset();
        bakugan::ptbr::caption_runtime().reset();
    }
    std::string mounted_female_dir;
    g_female_mc_voices.reset();
    if (bakugan::female_mc::is_enabled()) {
        const auto dir = bakugan::female_mc::resolve_dir(ppu_vfs_root);
        // Streamed dialogue has its own file route, independent of the PAS overlay.
        if (!dir.empty() && g_female_mc_voices.init(dir)) {
            printf("[female-mc] VCM voice overrides active (%zu streams from %s)\n",
                   g_female_mc_voices.files.size(), dir.c_str());
        }
        if (!dir.empty() && bakugan::female_mc::mount(
                g_d00_overlay, bakugan::resolve_d00_bin_path(ppu_vfs_root), dir,
                bakugan::female_mc::MountScope::voices_only)) {
            mounted_female_dir = dir;
            printf("[female-mc] D00 overlay active (%zu entries, %zu blobs from %s)\n",
                   g_d00_overlay.patched_entries, g_d00_overlay.virtual_files.size(), dir.c_str());
        } else {
            fprintf(stderr, "[female-mc] overlay skipped (dir='%s')\n", dir.c_str());
        }
    }
    const auto arena_overlay_dir = bakugan::d00_detail::get_env_string("PS3_MOD_ARENA_DIR");
    if (!arena_overlay_dir.empty() && arena_overlay_dir != mounted_female_dir) {
        if (bakugan::female_mc::mount(
                g_d00_overlay, bakugan::resolve_d00_bin_path(ppu_vfs_root), arena_overlay_dir)) {
            printf("[arena-overlay] D00 overlay active (%zu total entries, %zu blobs from %s)\n",
                   g_d00_overlay.patched_entries, g_d00_overlay.virtual_files.size(),
                   arena_overlay_dir.c_str());
        } else {
            fprintf(stderr, "[arena-overlay] overlay skipped (dir='%s')\n", arena_overlay_dir.c_str());
        }
    }
    const auto players = bakugan::d00_detail::get_env_string("PS3_EXTRA_PLAYERS");
    if (!players.empty()) {
        bakugan::extras::enabled = g_battle_audio.init(players) && mount_extra_players(g_d00_overlay,
            bakugan::resolve_d00_bin_path(ppu_vfs_root), players);
        printf("[extra-players] %s\n", bakugan::extras::enabled ? "PAL pack mounted" : "invalid pack");
    }
    g_arena_archive.init(ppu_vfs_root);
    if (g_d00_overlay.active || g_portrait_fs.active || g_ds_music.active ||
        g_female_mc_voices.active || !g_arena_archive.entries.empty() || g_ptbr.active) {
        // First-match-wins in ppu_hle.cpp: register D00 overlay wrappers before upstream cellFs.
        ps3_hle_register_ctx(ps3_compute_nid("cellFsOpen"),  "cellFsOpen",  d00_cellFsOpen);
        ps3_hle_register_ctx(ps3_compute_nid("cellFsClose"), "cellFsClose", d00_cellFsClose);
        ps3_hle_register_ctx(ps3_compute_nid("cellFsRead"),  "cellFsRead",  d00_cellFsRead);
        ps3_hle_register_ctx(ps3_compute_nid("cellFsLseek"), "cellFsLseek", d00_cellFsLseek);
        ps3_hle_register_ctx(ps3_compute_nid("cellFsStat"),  "cellFsStat",  d00_cellFsStat);
        ps3_hle_register_ctx(ps3_compute_nid("cellFsFstat"), "cellFsFstat", d00_cellFsFstat);
        ps3_hle_register_ctx(0xC1C507E7u,                    "cellFsAioRead", d00_cellFsAioRead);
    }
    ppu_fs_register_upstream();
}
