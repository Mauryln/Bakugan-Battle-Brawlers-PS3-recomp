#include "mc_bridge.h"

#include "../port_region.h"
#include "ppu_recomp.h"

extern "C" {
void ppu_register_function(uint64_t addr, void (*fn)(ppu_context*));
int cellGcm_emit_host_marker(uint32_t payload);
int cellGcm_emit_host_marker_ex(uint32_t payload, uint32_t min_headroom);
void rsx_native_char_get_marker_counts(uint64_t *out_begin, uint64_t *out_end);
}

#include <atomic>
#include <cctype>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <mutex>
#include <unordered_map>

namespace bakugan::native_char {

namespace {

constexpr uint32_t kMarkerMagic = 0xBA000000u;
constexpr uint32_t kMarkerBegin = 0x00800000u;
static_assert((kSnapshotRingSize & (kSnapshotRingSize - 1)) == 0);
constexpr uint32_t kSnapshotRingMask = kSnapshotRingSize - 1u;

struct PaModelOwner {
    uint32_t cplayermodel_ea;
    int16_t  slot;
    uint8_t  is_shadow;
};

std::mutex g_map_mutex;
std::unordered_map<uint32_t, PaModelOwner> g_pa_to_mc;
std::unordered_map<uint32_t, bool> g_mc_instances;

std::mutex g_bone_table_mutex;
McBoneTable g_bone_table{};
uint32_t g_bone_table_gen_counter = 0;

std::mutex g_snapshot_locks[kSnapshotRingSize];
McDrawSnapshot g_snapshots[kSnapshotRingSize];
std::atomic<uint32_t> g_snapshot_seq{1};
std::atomic<uint64_t> g_load_calls{0};
std::atomic<uint64_t> g_integrate_calls{0};
std::atomic<uint64_t> g_render_calls_total{0};
std::atomic<uint64_t> g_render_calls_mc{0};
std::atomic<uint32_t> g_skipped_owner{0};
std::atomic<uint64_t> g_fifo_skipped{0};
std::atomic<uint64_t> g_markers_emitted{0};
std::mutex g_log_mutex;
FILE *g_diag_file = nullptr;

FILE *ensure_diag_file_locked() {
    if (g_diag_file) return g_diag_file;
    std::filesystem::path log_path;
    if (const char *la = std::getenv("LOCALAPPDATA"); la && *la) {
        std::filesystem::path dir = std::filesystem::path(la) / "BakuganRecomp";
        std::error_code ec;
        std::filesystem::create_directories(dir, ec);
        log_path = dir / "native_char_diag.log";
    } else {
        log_path = "native_char_diag.log";
    }
    g_diag_file = std::fopen(log_path.string().c_str(), "w");
    return g_diag_file;
}

bool is_editable_player_model(uint32_t model_ea) {
    if (!model_ea) return false;
    const int32_t model_id = static_cast<int32_t>(vm_read32(model_ea + 0xB0u));
    const uint8_t editable_flag = vm_read8(model_ea + 0xBFu);
    return model_id == 17 || editable_flag != 0;
}

void unregister_player_model_locked(uint32_t model_ea) {
    for (auto it = g_pa_to_mc.begin(); it != g_pa_to_mc.end(); ) {
        if (it->second.cplayermodel_ea == model_ea) {
            it = g_pa_to_mc.erase(it);
        } else {
            ++it;
        }
    }
}

void refresh_player_model_slots(uint32_t model_ea) {
    if (!model_ea) return;
    if (!is_editable_player_model(model_ea)) {
        std::lock_guard<std::mutex> lock(g_map_mutex);
        if (g_mc_instances.erase(model_ea)) {
            unregister_player_model_locked(model_ea);
        }
        return;
    }

    std::lock_guard<std::mutex> lock(g_map_mutex);
    g_mc_instances[model_ea] = true;
    unregister_player_model_locked(model_ea);

    size_t registered = 0;
    auto reg_model = [&](uint32_t obj_ea, int16_t slot, uint8_t is_shadow) {
        if (!obj_ea) return;
        /* obj_ea at slot_record+0x0C/+0x10 is a 0x190-byte Npgf::Gfx::CModel:
         *   +0x15C: embedded CModelRenderNoneBlend (this in 0x415660 after thunk 0x415658)
         *   +0x16C: pa::CModel* for NoneBlend (+0x15C + 0x10)
         *   +0x170: embedded CModelRenderBlend (this in 0x4156D4 after thunk 0x4156CC)
         *   +0x180: pa::CModel* for Blend (+0x170 + 0x10) */
        g_pa_to_mc[obj_ea] = {model_ea, slot, is_shadow};
        g_pa_to_mc[obj_ea + 0x15Cu] = {model_ea, slot, is_shadow};
        g_pa_to_mc[obj_ea + 0x170u] = {model_ea, slot, is_shadow};
        registered += 3;
        const uint32_t pa_nb = vm_read32(obj_ea + 0x16Cu);
        if (pa_nb >= 0x10000000u && pa_nb < 0x50000000u) {
            g_pa_to_mc[pa_nb] = {model_ea, slot, is_shadow};
            ++registered;
        }
        const uint32_t pa_bl = vm_read32(obj_ea + 0x180u);
        if (pa_bl >= 0x10000000u && pa_bl < 0x50000000u) {
            g_pa_to_mc[pa_bl] = {model_ea, slot, is_shadow};
            ++registered;
        }
    };
    /* 1) Base body (D00[2577], slot 0): std::vector<Npgf::Gfx::CModel> at
     *    CPlayerModel + 0x58 (begin at +0x5C, end at +0x60, stride 0x190). */
    const uint32_t base_begin = vm_read32(model_ea + 0x5Cu);
    const uint32_t base_end   = vm_read32(model_ea + 0x60u);
    size_t base_count = 0;
    if (base_begin >= 0x10000000u && base_end > base_begin &&
        base_end < 0x50000000u && ((base_end - base_begin) % 0x190u) == 0u) {
        base_count = std::min<size_t>((base_end - base_begin) / 0x190u, 16u);
        for (size_t bi = 0; bi < base_count; ++bi) {
            reg_model(base_begin + static_cast<uint32_t>(bi) * 0x190u, 0, 0);
        }
    }
    /* 2) Modular slots 0..23 at CPlayerModel + 0xD0 + slot*0x2C. */
    for (int slot = 0; slot < 24; ++slot) {
        const uint32_t rec_ea = model_ea + 0xD0u + static_cast<uint32_t>(slot) * 0x2Cu;
        reg_model(vm_read32(rec_ea + 0x0Cu), static_cast<int16_t>(slot), 0);
        reg_model(vm_read32(rec_ea + 0x10u), static_cast<int16_t>(slot), 1);
        const uint32_t rnd0 = vm_read32(rec_ea + 0x00u);
        if (rnd0) {
            const uint32_t pa0 = vm_read32(rnd0 + 0x10u);
            if (pa0) reg_model(pa0, static_cast<int16_t>(slot), 0);
        }
        const uint32_t rnd1 = vm_read32(rec_ea + 0x04u);
        if (rnd1) {
            const uint32_t pa1 = vm_read32(rnd1 + 0x10u);
            if (pa1) reg_model(pa1, static_cast<int16_t>(slot), 1);
        }
    }

    static uint32_t s_log_count = 0;
    if (s_log_count < 24u) {
        ++s_log_count;
        diag_log("[NATIVE_CHAR][STAGE2:MC_TRACK] CPlayerModel=0x%08X id=%d editable=%u base_vec=%zu pa_models=%zu total_pa=%zu\n",
                 model_ea,
                 static_cast<int32_t>(vm_read32(model_ea + 0xB0u)),
                 static_cast<unsigned>(vm_read8(model_ea + 0xBFu)),
                 base_count, registered, g_pa_to_mc.size());
    }
}

bool lookup_pa_model(uint32_t pa_model_ea, PaModelOwner &out) {
    if (!pa_model_ea) return false;
    std::lock_guard<std::mutex> lock(g_map_mutex);
    const auto it = g_pa_to_mc.find(pa_model_ea);
    if (it == g_pa_to_mc.end()) return false;
    const uint32_t mc_ea = it->second.cplayermodel_ea;
    /* Liveness guard: verify CPlayerModel vtable (0x683638) and editable ID (17)
     * are still live; protects against scene changes or freed/reused memory. */
    if (vm_read32(mc_ea) != 0x00683638u || !is_editable_player_model(mc_ea)) {
        g_mc_instances.erase(mc_ea);
        unregister_player_model_locked(mc_ea);
        return false;
    }
    out = it->second;
    return true;
}

bool read_guest_mat4(uint32_t ea, float out[16]) {
    if (ea < 0x10000000u || ea >= 0x50000000u) return false;
    float max_abs = 0.0f;
    for (int i = 0; i < 16; ++i) {
        const uint32_t raw = vm_read32(ea + static_cast<uint32_t>(i) * 4u);
        float f = 0.0f;
        std::memcpy(&f, &raw, 4);
        if (!std::isfinite(f)) return false;
        out[i] = f;
        max_abs = std::max(max_abs, std::fabs(f));
    }
    /* Reject zero / uninitialized / huge garbage matrices; check basis vector length > 1e-4 */
    if (max_abs < 1e-4f || max_abs > 1e6f) return false;
    const float sx = std::sqrt(out[0]*out[0] + out[1]*out[1] + out[2]*out[2]);
    const float sy = std::sqrt(out[4]*out[4] + out[5]*out[5] + out[6]*out[6]);
    const float sz = std::sqrt(out[8]*out[8] + out[9]*out[9] + out[10]*out[10]);
    if (sx < 1e-4f || sy < 1e-4f || sz < 1e-4f || sx > 1e3f || sy > 1e3f || sz > 1e3f)
        return false;
    /* Row-vector affine check: column 3 should be (0, 0, 0, 1) */
    if (std::fabs(out[15] - 1.0f) > 0.05f) return false;
    return true;
}

bool read_mc_world_matrix(uint32_t cplayermodel_ea, float out[16]) {
    const uint32_t base_cmodel = vm_read32(cplayermodel_ea + 0x5Cu);
    if (base_cmodel < 0x10000000u || base_cmodel >= 0x50000000u) return false;
    const uint32_t root_node = vm_read32(base_cmodel + 0xE4u);
    if (root_node >= 0x10000000u && root_node < 0x50000000u) {
        /* 0x180: final evaluated hierarchical World matrix (written by func_0032F5FC).
         * Fallback to 0x140 (SetWorldMatrix, func_0032F450) and 0xC0 if needed. */
        if (read_guest_mat4(root_node + 0x180u, out)) return true;
        if (read_guest_mat4(root_node + 0x140u, out)) return true;
        if (read_guest_mat4(root_node + 0xC0u, out)) return true;
    }
    return read_guest_mat4(base_cmodel + 0x20u, out);
}

void read_guest_cstr(uint32_t ea, char *dst, size_t cap) {
    if (!dst || cap == 0) return;
    dst[0] = '\0';
    if (ea < 0x10000000u || ea >= 0x50000000u) return;
    size_t i = 0;
    for (; i + 1 < cap; ++i) {
        const uint8_t ch = vm_read8(ea + static_cast<uint32_t>(i));
        if (ch == 0u) break;
        if (ch < 0x20u || ch >= 0x7Fu) {
            dst[0] = '\0';
            return;
        }
        dst[i] = static_cast<char>(ch);
    }
    dst[i] = '\0';
}

bool looks_like_bone_name(const char *s) {
    if (!s || s[0] == '\0') return false;
    size_t len = 0;
    for (; s[len]; ++len) {
        const unsigned char c = static_cast<unsigned char>(s[len]);
        if (!(std::isalnum(c) || c == '_' || c == '-' || c == ' ' || c == '.')) return false;
    }
    return len >= 2;
}

void read_transform_name(uint32_t node_ea, char *dst, size_t cap) {
    if (!dst || cap == 0) return;
    dst[0] = '\0';
    if (node_ea < 0x10000000u || node_ea >= 0x50000000u) return;
    /* Verified in live RAM:
     *   *(node_ea + 0x08) is m_pParent (n1->hdr == n0), NOT own name!
     *   node_ea + 0x20 is the node's OWN inline C-string name (99/99 nodes:
     *   base_root, Bip01_Pelvis, Bip01_Spine1, Bip01_hair_backNub, ...). */
    read_guest_cstr(node_ea + 0x20u, dst, cap);
    if (looks_like_bone_name(dst)) return;
    dst[0] = '\0';
}

void walk_transform_tree(uint32_t root_ea, McBoneTable &out, uint32_t &out_named, uint32_t &out_bip) {
    if (root_ea < 0x10000000u || root_ea >= 0x50000000u) return;
    uint32_t stack[kMaxMcBones];
    uint32_t sp = 0;
    stack[sp++] = root_ea;

    while (sp > 0 && out.count < kMaxMcBones) {
        const uint32_t node_ea = stack[--sp];
        if (node_ea < 0x10000000u || node_ea >= 0x50000000u) continue;
        /* Cycle guard */
        bool seen = false;
        for (uint32_t k = 0; k < out.count; ++k) {
            if (out.node_ea[k] == node_ea) { seen = true; break; }
        }
        if (seen) continue;

        const uint32_t idx = out.count++;
        out.node_ea[idx] = node_ea;
        read_transform_name(node_ea, out.names[idx], kMaxBoneNameLen);
        bool ib_ok = read_guest_mat4(node_ea + 0x2B0u, out.inv_bind[idx]);
        if (ib_ok) {
            /* Reject uninitialized identity +0x2B0 on bones not skinned in base_cmodel. */
            const float *m = out.inv_bind[idx];
            const float t_len = std::sqrt(m[12]*m[12] + m[13]*m[13] + m[14]*m[14]);
            const float id_err = std::fabs(m[0]-1.0f) + std::fabs(m[5]-1.0f) + std::fabs(m[10]-1.0f);
            if (t_len < 0.5f && id_err < 0.01f) ib_ok = false;
        }
        out.has_inv_bind[idx] = ib_ok ? 1u : 0u;
        if (out.names[idx][0] != '\0') {
            ++out_named;
            if (std::strncmp(out.names[idx], "Bip01", 5) == 0 ||
                std::strncmp(out.names[idx], "Bip02", 5) == 0) {
                ++out_bip;
            }
        }

        /* Verified in pa::CTransform (func_0032E130 / func_0033191C):
         *   +0x214 = m_pNextSibling, +0x218 = m_pFirstChild. */
        const uint32_t sibling = vm_read32(node_ea + 0x214u);
        const uint32_t child   = vm_read32(node_ea + 0x218u);
        if (sibling >= 0x10000000u && sibling < 0x50000000u && sp < kMaxMcBones) {
            stack[sp++] = sibling;
        }
        if (child >= 0x10000000u && child < 0x50000000u && sp < kMaxMcBones) {
            stack[sp++] = child;
        }
    }
}

bool ensure_bone_table_for_mc(uint32_t cplayermodel_ea, uint32_t &out_gen,
                              uint32_t &out_count, uint32_t out_nodes[kMaxMcBones]) {
    const uint32_t base_begin = vm_read32(cplayermodel_ea + 0x5Cu);
    const uint32_t base_end   = vm_read32(cplayermodel_ea + 0x60u);
    if (base_begin < 0x10000000u || base_end <= base_begin ||
        base_end >= 0x50000000u || ((base_end - base_begin) % 0x190u) != 0u) {
        return false;
    }

    const size_t base_count = std::min<size_t>((base_end - base_begin) / 0x190u, 8u);
    {
        std::lock_guard<std::mutex> lock(g_bone_table_mutex);
        if (g_bone_table.base_cmodel_ea == base_begin && g_bone_table.count > 0u) {
            bool root_alive = false;
            for (size_t bi = 0; bi < base_count; ++bi) {
                if (vm_read32(base_begin + static_cast<uint32_t>(bi) * 0x190u + 0xE4u) == g_bone_table.pa_model_ea) {
                    root_alive = true;
                    break;
                }
            }
            if (root_alive) {
                out_gen = g_bone_table.generation;
                out_count = g_bone_table.count;
                std::memcpy(out_nodes, g_bone_table.node_ea, out_count * sizeof(uint32_t));
                return true;
            }
        }
    }

    /* Walk the live pa::CTransform tree from each base_vec CModel's root_node (+0xE4). */
    McBoneTable best{};
    uint32_t best_bip_count = 0u;
    uint32_t best_named = 0u;

    for (size_t bi = 0; bi < base_count; ++bi) {
        const uint32_t cmodel_ea = base_begin + static_cast<uint32_t>(bi) * 0x190u;
        const uint32_t root_node = vm_read32(cmodel_ea + 0xE4u);
        if (root_node < 0x10000000u || root_node >= 0x50000000u) continue;

        McBoneTable cand{};
        cand.base_cmodel_ea = base_begin;
        cand.pa_model_ea = root_node;
        uint32_t named_count = 0u;
        uint32_t bip_count = 0u;
        walk_transform_tree(root_node, cand, named_count, bip_count);

        if (bip_count > best_bip_count ||
            (best_bip_count == 0u && cand.count > best.count)) {
            best = cand;
            best_bip_count = bip_count;
            best_named = named_count;
        }
    }

    if (best.count == 0u || best_bip_count == 0u) {
        static uint32_t s_miss_log = 0u;
        if (s_miss_log < 4u) {
            ++s_miss_log;
            const uint32_t n0 = best.count > 0 ? best.node_ea[0] : 0u;
            const uint32_t n1 = best.count > 1 ? best.node_ea[1] : 0u;
            const uint32_t hdr0 = (n0 >= 0x10000000u && n0 < 0x50000000u) ? vm_read32(n0 + 0x08u) : 0u;
            const uint32_t hdr1 = (n1 >= 0x10000000u && n1 < 0x50000000u) ? vm_read32(n1 + 0x08u) : 0u;
            diag_log("[NATIVE_CHAR][STAGE2:BONES] tree walk no Bip01 yet (base=0x%08X base_count=%zu "
                     "nodes=%u named=%u n0=0x%08X(hdr=0x%08X,'%s') n1=0x%08X(hdr=0x%08X,'%s'))\n",
                     base_begin, base_count, best.count, best_named,
                     n0, hdr0, best.count > 0 ? best.names[0] : "",
                     n1, hdr1, best.count > 1 ? best.names[1] : "");
        }
        return false;
    }

    std::lock_guard<std::mutex> lock(g_bone_table_mutex);
    best.generation = ++g_bone_table_gen_counter;
    g_bone_table = best;
    out_gen = best.generation;
    out_count = best.count;
    std::memcpy(out_nodes, best.node_ea, out_count * sizeof(uint32_t));

    diag_log("[NATIVE_CHAR][STAGE2:BONES] cached tree base=0x%08X root=0x%08X "
             "nodes=%u named=%u bip01=%u gen=%u sample=[%s, %s, %s, %s]\n",
             best.base_cmodel_ea, best.pa_model_ea, best.count,
             best_named, best_bip_count, best.generation,
             best.count > 0 ? best.names[0] : "",
             best.count > 4 ? best.names[4] : "",
             best.count > 6 ? best.names[6] : "",
             best.count > 20 ? best.names[20] : "");

    /* Peek +0x2B0 (inv_bind) and +0x2F0 (skin) on key MC bones once for retargeting verification. */
    for (uint32_t i = 0; i < best.count; ++i) {
        if (std::strcmp(best.names[i], "Bip01_Pelvis") == 0 ||
            std::strcmp(best.names[i], "Bip01_Head") == 0 ||
            std::strcmp(best.names[i], "Bip01_L_UpperArm") == 0) {
            float m2b0[16]{}, m2f0[16]{};
            const bool ok2b0 = read_guest_mat4(best.node_ea[i] + 0x2B0u, m2b0);
            const bool ok2f0 = read_guest_mat4(best.node_ea[i] + 0x2F0u, m2f0);
            if (ok2b0) {
                diag_log("  MC_RAW '%s' +0x2B0: c0=(%.3f,%.3f,%.3f) c1=(%.3f,%.3f,%.3f) c2=(%.3f,%.3f,%.3f) t=(%.2f,%.2f,%.2f)\n",
                         best.names[i], m2b0[0],m2b0[1],m2b0[2], m2b0[4],m2b0[5],m2b0[6],
                         m2b0[8],m2b0[9],m2b0[10], m2b0[12],m2b0[13],m2b0[14]);
            }
            if (ok2f0) {
                diag_log("  MC_RAW '%s' +0x2F0: c0=(%.3f,%.3f,%.3f) c1=(%.3f,%.3f,%.3f) c2=(%.3f,%.3f,%.3f) t=(%.2f,%.2f,%.2f)\n",
                         best.names[i], m2f0[0],m2f0[1],m2f0[2], m2f0[4],m2f0[5],m2f0[6],
                         m2f0[8],m2f0[9],m2f0[10], m2f0[12],m2f0[13],m2f0[14]);
            }
        }
    }
    return true;
}

void capture_mc_bones(uint32_t cplayermodel_ea, McDrawSnapshot &snap) {
    snap.bones_valid = 0u;
    snap.bone_count = 0u;
    snap.bone_table_gen = 0u;

    uint32_t gen = 0u, count = 0u;
    uint32_t nodes[kMaxMcBones]{};
    if (!ensure_bone_table_for_mc(cplayermodel_ea, gen, count, nodes)) return;

    uint32_t valid_mats = 0u;
    for (uint32_t i = 0; i < count; ++i) {
        const uint32_t node_ea = nodes[i];
        bool ok = false;
        if (node_ea >= 0x10000000u && node_ea < 0x50000000u) {
            ok = read_guest_mat4(node_ea + 0x180u, snap.bone_world[i]) ||
                 read_guest_mat4(node_ea + 0x140u, snap.bone_world[i]) ||
                 read_guest_mat4(node_ea + 0xC0u, snap.bone_world[i]);
        }
        if (ok) {
            ++valid_mats;
        } else {
            /* Invalid sentinel (m[15] = 0) so retargeter falls back to parent inheritance. */
            std::memset(snap.bone_world[i], 0, 16 * sizeof(float));
        }
    }
    if (valid_mats > 0u) {
        snap.bone_table_gen = gen;
        snap.bone_count = static_cast<uint16_t>(count);
        snap.bones_valid = 1u;
    }
}

uint16_t record_snapshot(const PaModelOwner &owner, uint32_t pa_model_ea, uint8_t pass_kind) {
    uint32_t seq = g_snapshot_seq.fetch_add(1u, std::memory_order_relaxed);
    if ((seq & 0xFFFFu) == 0u) {
        seq = g_snapshot_seq.fetch_add(1u, std::memory_order_relaxed);
    }
    const uint16_t id = static_cast<uint16_t>(seq & 0xFFFFu);
    McDrawSnapshot snap{};
    snap.seq = id;
    snap.cplayermodel_ea = owner.cplayermodel_ea;
    snap.pa_model_ea = pa_model_ea;
    snap.slot = owner.slot;
    snap.pass_kind = pass_kind;
    snap.is_shadow = owner.is_shadow;
    snap.world_valid = read_mc_world_matrix(owner.cplayermodel_ea, snap.world_mat) ? 1u : 0u;
    if (pass_kind != PASS_SHADOW && snap.world_valid) {
        capture_mc_bones(owner.cplayermodel_ea, snap);
    } else {
        snap.bones_valid = 0u;
        snap.bone_count = 0u;
        snap.bone_table_gen = 0u;
    }
    for (int s = 0; s < 24; ++s) {
        const uint32_t sel_ea = owner.cplayermodel_ea + 0xD0u + static_cast<uint32_t>(s) * 0x2Cu + 0x28u;
        snap.selectors[s] = static_cast<int16_t>(vm_read16(sel_ea));
    }

    /* Precision selector-change log (fires immediately when user moves cursor in editor
     * or when a new CPlayerModel instance loads in hub/battle; zero spam when unchanged). */
    static uint32_t s_last_sel_mc = 0;
    static int16_t  s_last_sel[24]{};
    static bool     s_have_sel = false;
    bool sel_changed = (!s_have_sel || s_last_sel_mc != owner.cplayermodel_ea);
    if (!sel_changed) {
        for (int s = 0; s < 24; ++s) {
            if (s_last_sel[s] != snap.selectors[s]) { sel_changed = true; break; }
        }
    }
    if (sel_changed) {
        s_have_sel = true;
        s_last_sel_mc = owner.cplayermodel_ea;
        std::memcpy(s_last_sel, snap.selectors, sizeof(s_last_sel));
        const McSelectors dec = decode_mc_selectors(snap.selectors);
        const uint32_t base_vec_ea = vm_read32(owner.cplayermodel_ea + 0x5Cu);
        const uint32_t base_end_ea = vm_read32(owner.cplayermodel_ea + 0x60u);
        const uint32_t root_ea = (base_vec_ea >= 0x10000000u && base_vec_ea < 0x50000000u)
            ? vm_read32(base_vec_ea + 0xE4u) : 0u;
        diag_log(
            "[NATIVE_CHAR][SELECTORS] CPlayerModel=0x%08X(host=%p) base_vec=0x%08X..0x%08X root_node=0x%08X | "
            "hair=%d(c=%d) cap=%d(c=%d) top=%d(attr15=%d/free14=%d) bottom=%d(attr18=%d/free17=%d) "
            "shoes=%d(attr18=%d/free20=%d) eye=%d(c=%d) mouth=%d skin=%d gloves=%d glasses=%d\n",
            owner.cplayermodel_ea, static_cast<const void *>(vm_base + owner.cplayermodel_ea),
            base_vec_ea, base_end_ea, root_ea,
            dec.hair_style, dec.hair_color, dec.cap_style, dec.cap_color,
            dec.top_style, dec.top_color, dec.top_color_sec,
            dec.bottom_style, dec.bottom_color, dec.bottom_color_sec,
            dec.shoes_style, dec.shoes_color, dec.shoes_color_sec,
            dec.eye_style, dec.eye_color, dec.mouth_style, dec.skin_color,
            dec.gloves_style, dec.glasses_style);
        for (int s = 0; s < 24; ++s) {
            const uint32_t rec_ea = owner.cplayermodel_ea + 0xD0u + static_cast<uint32_t>(s) * 0x2Cu;
            const uint32_t mdl_ptr = vm_read32(rec_ea + 0x00u);
            const uint32_t res_id  = vm_read32(rec_ea + 0x24u);
            if (mdl_ptr >= 0x10000000u || snap.selectors[s] != 0) {
                diag_log("  [RAM_SLOT %02d] rec_ea=0x%08X(host=%p) pa_model=0x%08X res_id=%u sel=%d\n",
                         s, rec_ea, static_cast<const void *>(vm_base + rec_ea),
                         mdl_ptr, res_id, static_cast<int>(snap.selectors[s]));
            }
        }
    }

    // Publish the entire palette together, even when the producer laps RSX.
    std::lock_guard<std::mutex> guard(g_snapshot_locks[id & kSnapshotRingMask]);
    g_snapshots[id & kSnapshotRingMask] = snap;
    return id;
}

/* Hooks on CPlayerModel virtual lifecycle methods */
extern "C" void bakugan_extra_player_load(ppu_context *ctx);

void hook_cplayermodel_load_000576C0(ppu_context *ctx) {
    const uint32_t self_ea = static_cast<uint32_t>(ctx->gpr[3]);
    const uint32_t req_id = static_cast<uint32_t>(ctx->gpr[4]);
    const uint64_t n = g_load_calls.fetch_add(1u, std::memory_order_relaxed) + 1u;
    bakugan_extra_player_load(ctx);
    if (n <= 16u || req_id == 17u) {
        diag_log("[NATIVE_CHAR][STAGE2:LOAD] 0x576C0 call#%llu self=0x%08X req_id=%u post_id=%d editable=%u\n",
                 static_cast<unsigned long long>(n), self_ea, req_id,
                 static_cast<int32_t>(vm_read32(self_ea + 0xB0u)),
                 static_cast<unsigned>(vm_read8(self_ea + 0xBFu)));
    }
    refresh_player_model_slots(self_ea);
}

void hook_cplayermodel_integrate_0005E4A0(ppu_context *ctx) {
    const uint32_t self_ea = static_cast<uint32_t>(ctx->gpr[3]);
    g_integrate_calls.fetch_add(1u, std::memory_order_relaxed);
    func_0005E4A0(ctx);
    refresh_player_model_slots(self_ea);
}

// Match the regional lift targets to the addresses registered via port_va.
#if BAKUGAN_REGION_IS_NTSCU
constexpr auto mc_destroy_model = func_0041B338;
constexpr auto mc_destroy_parts = func_0041AE18;
constexpr auto mc_draw_opaque = func_004155F0;
constexpr auto mc_draw_blend = func_00415664;
#else
constexpr auto mc_destroy_model = func_0041B3A8;
constexpr auto mc_destroy_parts = func_0041AE88;
constexpr auto mc_draw_opaque = func_00415660;
constexpr auto mc_draw_blend = func_004156D4;
#endif

void hook_cplayermodel_dtor_0041B3A8(ppu_context *ctx) {
    const uint32_t self_ea = static_cast<uint32_t>(ctx->gpr[3]);
    {
        std::lock_guard<std::mutex> lock(g_map_mutex);
        if (g_mc_instances.erase(self_ea)) {
            unregister_player_model_locked(self_ea);
            diag_log("[NATIVE_CHAR][STAGE2:DTOR] 0x41B3A8 unregistered CPlayerModel=0x%08X\n", self_ea);
        }
    }
    mc_destroy_model(ctx);
}

void hook_cplayermodel_dtor_0041AE88(ppu_context *ctx) {
    const uint32_t self_ea = static_cast<uint32_t>(ctx->gpr[3]);
    {
        std::lock_guard<std::mutex> lock(g_map_mutex);
        if (g_mc_instances.erase(self_ea)) {
            unregister_player_model_locked(self_ea);
            diag_log("[NATIVE_CHAR][STAGE2:DTOR] 0x41AE88 unregistered CPlayerModel=0x%08X\n", self_ea);
        }
    }
    mc_destroy_parts(ctx);
}

/* Hooks on Npgf::Gfx::CModelRenderNoneBlend::Render (0x415660, thunk 0x415658)
 * and Npgf::Gfx::CModelRenderBlend::Render (0x4156D4, thunk 0x4156CC).
 * Secondary-vtable thunks adjust r3 by -12, so pa::CModel* is at (r3 - 12) + 0x10 = r3 + 0x04. */
void render_hook_common(ppu_context *ctx, void (*orig)(ppu_context *),
                        int32_t pa_ptr_offset, uint8_t default_pass) {
    g_render_calls_total.fetch_add(1u, std::memory_order_relaxed);
    const uint32_t render_item_ea = static_cast<uint32_t>(ctx->gpr[3]);
    const uint32_t pa_model_ea = render_item_ea
        ? vm_read32(static_cast<uint32_t>(static_cast<int32_t>(render_item_ea) + pa_ptr_offset))
        : 0u;
    PaModelOwner owner{};
    uint32_t matched_key = pa_model_ea;
    if (!lookup_pa_model(pa_model_ea, owner)) {
        if (!lookup_pa_model(render_item_ea, owner)) {
            orig(ctx);
            return;
        }
        matched_key = render_item_ea;
    }
    g_render_calls_mc.fetch_add(1u, std::memory_order_relaxed);

    const uint8_t pass_kind = owner.is_shadow ? static_cast<uint8_t>(PASS_SHADOW) : default_pass;
    const uint16_t snap_id = record_snapshot(owner, matched_key, pass_kind);
    const uint32_t tag = (static_cast<uint32_t>(pass_kind) << 16) | static_cast<uint32_t>(snap_id);
    /* Require only 16 B of FIFO headroom for the 8-byte BEGIN marker so near-wrap
     * skips drop ~64x; if a piece still lands within 16 B of wrap in Mode 5/6,
     * suppress orig() directly (other MC pieces in the same frame still trigger
     * the native draw) so the original male MC never flashes untagged. */
    const int emitted = cellGcm_emit_host_marker_ex(kMarkerMagic | kMarkerBegin | tag, 16u);
    if (emitted) {
        g_markers_emitted.fetch_add(1u, std::memory_order_relaxed);
    } else {
        const uint64_t skipped = g_fifo_skipped.fetch_add(1u, std::memory_order_relaxed) + 1u;
        if (skipped <= 5u) {
            diag_log("[NATIVE_CHAR][STAGE3:FIFO] marker skipped (near wrap) count=%llu\n",
                     static_cast<unsigned long long>(skipped));
        }
        if (mode() >= 5 && pass_kind != PASS_SHADOW &&
            g_markers_emitted.load(std::memory_order_relaxed) > 0u) {
            if (mode() == 6) g_skipped_owner.store(owner.cplayermodel_ea);
            return;
        }
    }

    orig(ctx);

    if (emitted) {
        if (!cellGcm_emit_host_marker(kMarkerMagic | tag)) {
            diag_log("[NATIVE_CHAR][STAGE3:FIFO] WARNING: END marker skipped after BEGIN (tag=0x%06X)\n", tag);
        }
    }
}

void hook_render_none_blend_00415660(ppu_context *ctx) {
    render_hook_common(ctx, mc_draw_opaque, 0x10, PASS_OPAQUE);
}

void hook_render_none_blend_thunk_00415658(ppu_context *ctx) {
    /* Thunk adjusts r3 -= 12 and tail-calls mc_draw_opaque; call mc_draw_opaque directly
     * after adjusting r3 so DRAIN_TRAMPOLINE isn't needed before END marker! */
    ctx->gpr[3] = ctx->gpr[3] + static_cast<int64_t>(-12);
    render_hook_common(ctx, mc_draw_opaque, 0x10, PASS_OPAQUE);
}

void hook_render_blend_004156D4(ppu_context *ctx) {
    render_hook_common(ctx, mc_draw_blend, 0x10, PASS_BLEND);
}

void hook_render_blend_thunk_004156CC(ppu_context *ctx) {
    ctx->gpr[3] = ctx->gpr[3] + static_cast<int64_t>(-12);
    render_hook_common(ctx, mc_draw_blend, 0x10, PASS_BLEND);
}

void hook_render_model_0029F4BC(ppu_context *ctx) {
    render_hook_common(ctx, func_0029F4BC, 0x04, PASS_OPAQUE);
}

} // namespace

int mode() {
    static int s_mode = -1;
    if (s_mode < 0) {
        const char *env = std::getenv("NATIVE_CHAR");
        if (!env || !*env) {
            s_mode = 0;
        } else {
            const int v = std::atoi(env);
            s_mode = (v >= 0 && v <= 6) ? v : 0;
        }
    }
    return s_mode;
}

void notify_player_model_updated(uint32_t model_ea) {
    if (mode() == 0) return;
    refresh_player_model_slots(model_ea);
}

void install_ppu_hooks() {
    if (mode() == 0) return;

    ppu_register_function(0x000576C0u, hook_cplayermodel_load_000576C0);
    ppu_register_function(0x0005E4A0u, hook_cplayermodel_integrate_0005E4A0);
    ppu_register_function(bakugan::port_va(0x0041B3A8u), hook_cplayermodel_dtor_0041B3A8);
    ppu_register_function(bakugan::port_va(0x0041AE88u), hook_cplayermodel_dtor_0041AE88);
    ppu_register_function(bakugan::port_va(0x00415658u), hook_render_none_blend_thunk_00415658);
    ppu_register_function(bakugan::port_va(0x00415660u), hook_render_none_blend_00415660);
    ppu_register_function(bakugan::port_va(0x004156CCu), hook_render_blend_thunk_004156CC);
    ppu_register_function(bakugan::port_va(0x004156D4u), hook_render_blend_004156D4);
    ppu_register_function(0x0029F4BCu, hook_render_model_0029F4BC);

    diag_log("[NATIVE_CHAR][STAGE1:INIT] PPU hooks installed (NATIVE_CHAR=%d)\n", mode());
}

void diag_log(const char *fmt, ...) {
    char buf[1024];
    va_list ap;
    va_start(ap, fmt);
    std::vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);

    std::lock_guard<std::mutex> lock(g_log_mutex);
    std::fputs(buf, stderr);
    std::fflush(stderr);
    if (FILE *f = ensure_diag_file_locked()) {
        std::fputs(buf, f);
        std::fflush(f);
    }
}

PipelineStats get_pipeline_stats() {
    PipelineStats st{};
    st.load_calls = g_load_calls.load(std::memory_order_relaxed);
    st.integrate_calls = g_integrate_calls.load(std::memory_order_relaxed);
    {
        std::lock_guard<std::mutex> lock(g_map_mutex);
        st.tracked_mc_models = g_mc_instances.size();
        st.tracked_pa_models = g_pa_to_mc.size();
    }
    st.render_calls_total = g_render_calls_total.load(std::memory_order_relaxed);
    st.render_calls_mc = g_render_calls_mc.load(std::memory_order_relaxed);
    st.markers_emitted = g_markers_emitted.load(std::memory_order_relaxed);
    st.markers_skipped = g_fifo_skipped.load(std::memory_order_relaxed);
    rsx_native_char_get_marker_counts(&st.rsx_begin_seen, &st.rsx_end_seen);
    return st;
}

bool get_mc_bone_table(uint32_t expected_gen, McBoneTable &out) {
    if (expected_gen == 0u) return false;
    std::lock_guard<std::mutex> lock(g_bone_table_mutex);
    if (g_bone_table.generation != expected_gen || g_bone_table.count == 0u) return false;
    out = g_bone_table;
    return true;
}

bool is_tracked_mc(uint32_t owner) {
    std::lock_guard<std::mutex> lock(g_map_mutex);
    return g_mc_instances.contains(owner);
}

uint32_t take_skipped_visual_owner() {
    return g_skipped_owner.exchange(0);
}

bool read_snapshot(uint32_t native_char_tag, McDrawSnapshot &out) {
    const uint16_t id = tag_snapshot_id(native_char_tag);
    if (id == 0u) return false;
    std::lock_guard<std::mutex> guard(g_snapshot_locks[id & kSnapshotRingMask]);
    const McDrawSnapshot &snap = g_snapshots[id & kSnapshotRingMask];
    if (snap.seq != id) return false;
    out = snap;
    return true;
}

} // namespace bakugan::native_char
