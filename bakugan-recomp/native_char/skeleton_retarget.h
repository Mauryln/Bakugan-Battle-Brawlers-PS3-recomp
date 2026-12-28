#pragma once

#include "gltf_loader.h"
#include "mc_bridge.h"

#include <cstdint>
#include <vector>

namespace bakugan::native_char {

struct RetargetStats {
    uint32_t glb_bones = 0;
    uint32_t mc_bones = 0;
    uint32_t mapped_direct = 0;
    uint32_t inherited = 0;
    uint32_t rejected_runtime = 0;
};

/* Maps GLB skeleton joints onto the MC's live pa::CTransform bone palette
 * and computes GPU skinning matrices (transposed for HLSL dot(row, p)). */
class SkeletonRetargeter {
public:
    void set_glb_skeleton(const GltfModel &model);

    /* Rebuild joint->MC bone index mapping when McBoneTable changes. */
    void bind_mc_bones(const McBoneTable &mc_bones);

    /* Compute per-joint skinning matrices (transposed 4x4) for the current frame.
     * Unmapped joints (ponytails, skirt, hair) inherit parent_world * bind_rel.
     * Returns true if at least one direct bone was applied cleanly. */
    bool compute_skin_palette(const McDrawSnapshot &snap,
                              float out_transposed[kMaxMcBones][16],
                              uint32_t &out_count);

    /* One-shot deep diagnostic dump (all unmatched GLB bones + key bone matrices). */
    void dump_deep_diagnostics(const McBoneTable &mc_bones,
                               const McDrawSnapshot &snap,
                               const float out_transposed[kMaxMcBones][16]) const;

    uint32_t bound_generation() const { return bound_gen_; }
    const RetargetStats &stats() const { return stats_; }

private:
    struct JointBind {
        int   parent = -1;
        int   mc_index = -1;
        bool  has_mc_inv_bind = false;
        float mc_inv_bind[16]{}; /* MC pa::CTransform + 0x2B0 (column-major) */
        float inv_bind[16]{};    /* GLB inverse bind matrix (column-major) */
        float bind_world[16]{};  /* GLB bind world = inv(inv_bind) */
        float bind_pos[3]{};     /* GLB bind-pose joint position in cm */
    };

    std::vector<std::string> glb_names_;
    std::vector<JointBind> joints_;
    std::vector<int> topo_order_;
    uint32_t bound_gen_ = 0;
    bool is_native_mc_rig_ = false;
    RetargetStats stats_{};
};

} // namespace bakugan::native_char
