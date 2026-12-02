#include "d00_overlay.h"

#include <atomic>
#include <mutex>

// Wrap upstream ppu_fs.cpp without modifying ps3recomp-src/.
#define ppu_fs_register ppu_fs_register_upstream
#include "ppu_fs.cpp"
#undef ppu_fs_register

namespace {

bakugan::D00Overlay g_d00_overlay;
std::mutex g_d00_fd_mtx;
bakugan::D00PathKind g_d00_fd_kind[FS_MAX] = {};
uint64_t g_d00_fd_pos[FS_MAX] = {};

void d00_cellFsOpen(ppu_context *ctx) {
    char gpath[1024] = {};
    guest_strcpy(gpath, static_cast<uint32_t>(ctx->gpr[3]), sizeof(gpath));
    const uint32_t fd_ptr = static_cast<uint32_t>(ctx->gpr[5]);

    cellFsOpen(ctx);
    if (ctx->gpr[3] != CELL_OK || !fd_ptr)
        return;

    const bakugan::D00PathKind kind = bakugan::classify_d00_path(gpath);
    if (kind == bakugan::D00PathKind::None)
        return;

    const int fd = static_cast<int>(guest_be32(fd_ptr));
    if (fd >= 0 && fd < FS_MAX) {
        std::lock_guard<std::mutex> lock(g_d00_fd_mtx);
        g_d00_fd_kind[fd] = kind;
        g_d00_fd_pos[fd] = 0;
    }
}

void d00_cellFsClose(ppu_context *ctx) {
    const int fd = static_cast<int>(static_cast<uint32_t>(ctx->gpr[3]));
    if (fd >= 0 && fd < FS_MAX) {
        std::lock_guard<std::mutex> lock(g_d00_fd_mtx);
        g_d00_fd_kind[fd] = bakugan::D00PathKind::None;
        g_d00_fd_pos[fd] = 0;
    }
    cellFsClose(ctx);
}

void d00_cellFsStat(ppu_context *ctx) {
    char gpath[1024] = {};
    guest_strcpy(gpath, static_cast<uint32_t>(ctx->gpr[3]), sizeof(gpath));
    const uint32_t sb = static_cast<uint32_t>(ctx->gpr[4]);
    const bakugan::D00PathKind kind = bakugan::classify_d00_path(gpath);

    if (kind == bakugan::D00PathKind::Bin) {
        if (sb)
            write_stat(sb, CELL_FS_S_IFREG | 0x1B6, static_cast<uint64_t>(g_d00_overlay.d00_bin.size()));
        ctx->gpr[3] = CELL_OK;
        return;
    }

    cellFsStat(ctx);
    if (kind == bakugan::D00PathKind::Arc && ctx->gpr[3] == CELL_OK && sb) {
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

    if (kind == bakugan::D00PathKind::Bin) {
        if (sb)
            write_stat(sb, CELL_FS_S_IFREG | 0x1B6, static_cast<uint64_t>(g_d00_overlay.d00_bin.size()));
        ctx->gpr[3] = CELL_OK;
        return;
    }

    cellFsFstat(ctx);
    if (kind == bakugan::D00PathKind::Arc && ctx->gpr[3] == CELL_OK && sb) {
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

    if (kind == bakugan::D00PathKind::Bin) {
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

        if (static_cast<uint64_t>(target) >= bakugan::D00Overlay::kVirtualBase) {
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
        if (wh != CELL_FS_SEEK_SET && cur_pos >= bakugan::D00Overlay::kVirtualBase) {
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

    if (kind == bakugan::D00PathKind::Bin) {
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
        if (cur_pos >= bakugan::D00Overlay::kVirtualBase) {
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
            std::lock_guard<std::mutex> lock(g_d00_fd_mtx);
            g_d00_fd_pos[fd] = (p >= 0) ? static_cast<uint64_t>(p) : cur_pos;
        }
        return;
    }

    cellFsRead(ctx);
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

    const bool handle_virtual =
        (kind == bakugan::D00PathKind::Bin) ||
        (kind == bakugan::D00PathKind::Arc && offset >= bakugan::D00Overlay::kVirtualBase);
    if (!handle_virtual) {
        cellFsAioRead(ctx);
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
    if (kind == bakugan::D00PathKind::Bin)
        n = g_d00_overlay.read_virtual_bin(offset, vm_base + buf, static_cast<size_t>(size));
    else
        g_d00_overlay.read_virtual_arc(offset, vm_base + buf, static_cast<size_t>(size), n);

    if (n)
        ps3_guest_stamp(buf, static_cast<uint32_t>(n));

    ctx->gpr[3] = CELL_OK;
    if (cb_opd) {
        ps3_invoke_guest(cb_opd, aio, static_cast<uint64_t>(static_cast<int64_t>(CELL_OK)),
                         static_cast<uint64_t>(static_cast<int64_t>(id)),
                         static_cast<uint64_t>(n), 0, 0, 0, 0);
    }
}

} // namespace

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

extern "C" void ppu_fs_register(void) {
    if (g_d00_overlay.active) {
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
