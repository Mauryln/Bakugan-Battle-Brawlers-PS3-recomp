#include "skeleton_retarget.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>
#include <unordered_map>

namespace bakugan::native_char {

namespace {

void set_identity(float m[16]) {
    std::memset(m, 0, 16 * sizeof(float));
    m[0] = m[5] = m[10] = m[15] = 1.0f;
}

/* Column-major 4x4 multiply: out = A * B. */
void mul_col4x4(const float a[16], const float b[16], float out[16]) {
    float tmp[16];
    for (int c = 0; c < 4; ++c) {
        for (int r = 0; r < 4; ++r) {
            tmp[c * 4 + r] =
                a[0 * 4 + r] * b[c * 4 + 0] +
                a[1 * 4 + r] * b[c * 4 + 1] +
                a[2 * 4 + r] * b[c * 4 + 2] +
                a[3 * 4 + r] * b[c * 4 + 3];
        }
    }
    std::memcpy(out, tmp, 16 * sizeof(float));
}

void transpose4x4(const float src[16], float dst[16]) {
    for (int r = 0; r < 4; ++r) {
        for (int c = 0; c < 4; ++c) {
            dst[r * 4 + c] = src[c * 4 + r];
        }
    }
}

/* General 4x4 matrix inverse in double precision (works identically for row/col-major). */
bool invert_mat4(const float src[16], float dst[16]) {
    double a[4][8]{};
    for (int r = 0; r < 4; ++r) {
        for (int c = 0; c < 4; ++c) {
            a[r][c] = static_cast<double>(src[c * 4 + r]);
            a[r][c + 4] = (r == c) ? 1.0 : 0.0;
        }
    }
    for (int col = 0; col < 4; ++col) {
        int pivot = col;
        double best = std::fabs(a[col][col]);
        for (int r = col + 1; r < 4; ++r) {
            const double v = std::fabs(a[r][col]);
            if (v > best) { best = v; pivot = r; }
        }
        if (best < 1e-12) return false;
        if (pivot != col) {
            for (int k = 0; k < 8; ++k) std::swap(a[col][k], a[pivot][k]);
        }
        const double inv_p = 1.0 / a[col][col];
        for (int k = 0; k < 8; ++k) a[col][k] *= inv_p;
        for (int r = 0; r < 4; ++r) {
            if (r == col) continue;
            const double f = a[r][col];
            if (f == 0.0) continue;
            for (int k = 0; k < 8; ++k) a[r][k] -= f * a[col][k];
        }
    }
    for (int r = 0; r < 4; ++r) {
        for (int c = 0; c < 4; ++c) {
            const float v = static_cast<float>(a[r][c + 4]);
            if (!std::isfinite(v)) return false;
            dst[c * 4 + r] = v;
        }
    }
    return true;
}

bool is_valid_bone_mat(const float m[16]) {
    for (int i = 0; i < 16; ++i) {
        if (!std::isfinite(m[i])) return false;
    }
    if (std::fabs(m[15] - 1.0f) > 0.1f) return false;
    const float sx = std::sqrt(m[0]*m[0] + m[1]*m[1] + m[2]*m[2]);
    const float sy = std::sqrt(m[4]*m[4] + m[5]*m[5] + m[6]*m[6]);
    const float sz = std::sqrt(m[8]*m[8] + m[9]*m[9] + m[10]*m[10]);
    if (sx < 0.05f || sy < 0.05f || sz < 0.05f || sx > 20.0f || sy > 20.0f || sz > 20.0f)
        return false;
    const float t2 = m[12]*m[12] + m[13]*m[13] + m[14]*m[14];
    if (t2 > 5000.0f * 5000.0f) return false;
    return true;
}

std::string normalize_bone_name(const char *raw) {
    if (!raw) return {};
    std::string s;
    for (const char *p = raw; *p; ++p) {
        const unsigned char ch = static_cast<unsigned char>(*p);
        if (ch == ' ' || ch == '-' || ch == '.') {
            s.push_back('_');
        } else {
            s.push_back(static_cast<char>(std::tolower(ch)));
        }
    }
    while (!s.empty() && s.front() == '_') s.erase(s.begin());
    while (!s.empty() && s.back() == '_') s.pop_back();
    return s;
}

/* Secondary appendages that should always inherit rigidly from their parent
 * (character-specific hair/skirt bones). Foot/Toe and Twist bones are allowed
 * to map directly when base_cmodel provides a valid +0x2B0 (R_mc), and only
 * fall back to parent inheritance / swing-twist SLERP when +0x2B0 is absent. */
bool should_inherit_parent(const std::string &norm_glb) {
    return norm_glb.find("ponytail") != std::string::npos ||
           norm_glb.find("skirt") != std::string::npos ||
           norm_glb.find("yure") != std::string::npos ||
           norm_glb.find("hair") != std::string::npos;
}

bool requires_mc_inv_bind(const std::string &norm_glb) {
    return norm_glb.find("_foot") != std::string::npos ||
           norm_glb.find("_toe") != std::string::npos ||
           norm_glb.find("twist") != std::string::npos;
}

/* Orthonormalize 3x3 rotation part (columns 0,1,2) via Gram-Schmidt so det == +1.0. */
bool orthonormalize_rot3(const float src[16], float R[9]) {
    float c0[3] = {src[0], src[1], src[2]};
    float c1[3] = {src[4], src[5], src[6]};
    const float l0 = std::sqrt(c0[0]*c0[0] + c0[1]*c0[1] + c0[2]*c0[2]);
    if (l0 < 1e-4f || !std::isfinite(l0)) return false;
    c0[0] /= l0; c0[1] /= l0; c0[2] /= l0;

    const float d01 = c0[0]*c1[0] + c0[1]*c1[1] + c0[2]*c1[2];
    c1[0] -= d01 * c0[0];
    c1[1] -= d01 * c0[1];
    c1[2] -= d01 * c0[2];
    const float l1 = std::sqrt(c1[0]*c1[0] + c1[1]*c1[1] + c1[2]*c1[2]);
    if (l1 < 1e-4f || !std::isfinite(l1)) return false;
    c1[0] /= l1; c1[1] /= l1; c1[2] /= l1;

    /* Right-handed cross product c2 = c0 x c1 guarantees det == +1.0. */
    float c2[3] = {
        c0[1]*c1[2] - c0[2]*c1[1],
        c0[2]*c1[0] - c0[0]*c1[2],
        c0[0]*c1[1] - c0[1]*c1[0]
    };
    R[0] = c0[0]; R[1] = c0[1]; R[2] = c0[2];
    R[3] = c1[0]; R[4] = c1[1]; R[5] = c1[2];
    R[6] = c2[0]; R[7] = c2[1]; R[8] = c2[2];
    return true;
}

void rot3_mul_vec3(const float R[9], const float v[3], float out[3]) {
    out[0] = R[0]*v[0] + R[3]*v[1] + R[6]*v[2];
    out[1] = R[1]*v[0] + R[4]*v[1] + R[7]*v[2];
    out[2] = R[2]*v[0] + R[5]*v[1] + R[8]*v[2];
}

struct Quat {
    float w, x, y, z;
};

/* Convert orthonormal 3x3 column-major rotation matrix R[9] to unit quaternion. */
Quat rot3_to_quat(const float R[9]) {
    const float m00 = R[0], m10 = R[1], m20 = R[2];
    const float m01 = R[3], m11 = R[4], m21 = R[5];
    const float m02 = R[6], m12 = R[7], m22 = R[8];
    Quat q{};
    const float tr = m00 + m11 + m22;
    if (tr > 0.0f) {
        const float s = std::sqrt(tr + 1.0f) * 2.0f;
        q.w = 0.25f * s;
        q.x = (m21 - m12) / s;
        q.y = (m02 - m20) / s;
        q.z = (m10 - m01) / s;
    } else if (m00 > m11 && m00 > m22) {
        const float s = std::sqrt(1.0f + m00 - m11 - m22) * 2.0f;
        q.w = (m21 - m12) / s;
        q.x = 0.25f * s;
        q.y = (m01 + m10) / s;
        q.z = (m02 + m20) / s;
    } else if (m11 > m22) {
        const float s = std::sqrt(1.0f + m11 - m00 - m22) * 2.0f;
        q.w = (m02 - m20) / s;
        q.x = (m01 + m10) / s;
        q.y = 0.25f * s;
        q.z = (m12 + m21) / s;
    } else {
        const float s = std::sqrt(1.0f + m22 - m00 - m11) * 2.0f;
        q.w = (m10 - m01) / s;
        q.x = (m02 + m20) / s;
        q.y = (m12 + m21) / s;
        q.z = 0.25f * s;
    }
    const float len = std::sqrt(q.w*q.w + q.x*q.x + q.y*q.y + q.z*q.z);
    if (len > 1e-6f) { q.w /= len; q.x /= len; q.y /= len; q.z /= len; }
    else { q = {1.0f, 0.0f, 0.0f, 0.0f}; }
    return q;
}

void quat_to_rot3(const Quat &q, float R[9]) {
    const float xx = q.x*q.x, yy = q.y*q.y, zz = q.z*q.z;
    const float xy = q.x*q.y, xz = q.x*q.z, yz = q.y*q.z;
    const float wx = q.w*q.x, wy = q.w*q.y, wz = q.w*q.z;
    R[0] = 1.0f - 2.0f*(yy + zz); R[1] = 2.0f*(xy + wz);        R[2] = 2.0f*(xz - wy);
    R[3] = 2.0f*(xy - wz);        R[4] = 1.0f - 2.0f*(xx + zz); R[5] = 2.0f*(yz + wx);
    R[6] = 2.0f*(xz + wy);        R[7] = 2.0f*(yz - wx);        R[8] = 1.0f - 2.0f*(xx + yy);
}

/* Shortest-arc spherical linear interpolation (t = 0.5 for twist-bone midpoint). */
void slerp_rot3(const float Ra[9], const float Rb[9], float t, float out_R[9]) {
    Quat qa = rot3_to_quat(Ra);
    Quat qb = rot3_to_quat(Rb);
    float dot = qa.w*qb.w + qa.x*qb.x + qa.y*qb.y + qa.z*qb.z;
    if (dot < 0.0f) {
        dot = -dot;
        qb.w = -qb.w; qb.x = -qb.x; qb.y = -qb.y; qb.z = -qb.z;
    }
    Quat qr{};
    if (dot > 0.9995f) {
        qr.w = qa.w + t * (qb.w - qa.w);
        qr.x = qa.x + t * (qb.x - qa.x);
        qr.y = qa.y + t * (qb.y - qa.y);
        qr.z = qa.z + t * (qb.z - qa.z);
    } else {
        const float theta = std::acos(std::clamp(dot, -1.0f, 1.0f));
        const float sin_t = std::sin(theta);
        const float wa = std::sin((1.0f - t) * theta) / sin_t;
        const float wb = std::sin(t * theta) / sin_t;
        qr.w = wa * qa.w + wb * qb.w;
        qr.x = wa * qa.x + wb * qb.x;
        qr.y = wa * qa.y + wb * qb.y;
        qr.z = wa * qa.z + wb * qb.z;
    }
    const float len = std::sqrt(qr.w*qr.w + qr.x*qr.x + qr.y*qr.y + qr.z*qr.z);
    if (len > 1e-6f) { qr.w /= len; qr.x /= len; qr.y /= len; qr.z /= len; }
    quat_to_rot3(qr, out_R);
}

void build_skin_from_rot_pos(const float R[9], const float bind_pos[3],
                             const float pose_pos[3], float out_col[16]) {
    float rb[3];
    rot3_mul_vec3(R, bind_pos, rb);
    std::memset(out_col, 0, 16 * sizeof(float));
    out_col[0]  = R[0]; out_col[1]  = R[1]; out_col[2]  = R[2];
    out_col[4]  = R[3]; out_col[5]  = R[4]; out_col[6]  = R[5];
    out_col[8]  = R[6]; out_col[9]  = R[7]; out_col[10] = R[8];
    out_col[12] = pose_pos[0] - rb[0];
    out_col[13] = pose_pos[1] - rb[1];
    out_col[14] = pose_pos[2] - rb[2];
    out_col[15] = 1.0f;
}

/* Known naming differences between Bakugan donor rigs (Runo) and MC (2577). */
const char *alias_for_mc(const std::string &norm_glb) {
    /* In runo_test.glb, Bip01 (Y=83.16) carries 1993 pelvis/hip vertices, whereas
     * MC's Bip01 is the floor root (Y=0) and MC's pelvis is Bip01_Pelvis (Y=82.41). */
    if (norm_glb == "bip01")               return "bip01_pelvis";
    if (norm_glb == "bip01_l_foretwist")   return "bip01_twist_forearml";
    if (norm_glb == "bip01_r_foretwist")   return "bip01_twist_forearmr";
    if (norm_glb == "bip01_l_uparmtwist")  return "bip01_twist_upperarml";
    if (norm_glb == "bip01_r_uparmtwist")  return "bip01_twist_upperarmr";
    if (norm_glb == "bip01_l_toe0nub")     return "bip02_l_toe0nub";
    if (norm_glb == "bip01_r_toe0nub")     return "bip02_r_toe0nub";
    return nullptr;
}

} // namespace

void SkeletonRetargeter::set_glb_skeleton(const GltfModel &model) {
    glb_names_.clear();
    joints_.clear();
    topo_order_.clear();
    bound_gen_ = 0;
    stats_ = RetargetStats{};

    const size_t n = std::min<size_t>(model.bones.size(), kMaxMcBones);
    glb_names_.resize(n);
    joints_.resize(n);
    for (size_t i = 0; i < n; ++i) {
        const GltfBone &b = model.bones[i];
        glb_names_[i] = b.name;
        JointBind &jb = joints_[i];
        jb.parent = (b.parent_index >= 0 && static_cast<size_t>(b.parent_index) < n)
            ? b.parent_index : -1;
        jb.mc_index = -1;
        std::memcpy(jb.inv_bind, b.inv_bind_matrix, 16 * sizeof(float));
        if (!invert_mat4(jb.inv_bind, jb.bind_world)) {
            set_identity(jb.inv_bind);
            set_identity(jb.bind_world);
        }
        jb.bind_pos[0] = jb.bind_world[12];
        jb.bind_pos[1] = jb.bind_world[13];
        jb.bind_pos[2] = jb.bind_world[14];
    }

    /* Build parent-before-child topological order (handles arbitrary GLB joint ordering). */
    std::vector<uint8_t> state(n, 0); /* 0=unvisited, 1=visiting, 2=done */
    auto visit = [&](auto &self, size_t idx) -> void {
        if (state[idx] != 0) return;
        state[idx] = 1;
        const int p = joints_[idx].parent;
        if (p >= 0 && state[static_cast<size_t>(p)] == 0) {
            self(self, static_cast<size_t>(p));
        }
        state[idx] = 2;
        topo_order_.push_back(static_cast<int>(idx));
    };
    topo_order_.reserve(n);
    for (size_t i = 0; i < n; ++i) visit(visit, i);
    stats_.glb_bones = static_cast<uint32_t>(n);
}

void SkeletonRetargeter::bind_mc_bones(const McBoneTable &mc_bones) {
    std::unordered_map<std::string, int> mc_by_name;
    mc_by_name.reserve(mc_bones.count * 2u + 1u);
    for (uint32_t i = 0; i < mc_bones.count && i < kMaxMcBones; ++i) {
        if (mc_bones.names[i][0] == '\0') continue;
        const std::string key = normalize_bone_name(mc_bones.names[i]);
        if (!key.empty() && mc_by_name.find(key) == mc_by_name.end()) {
            mc_by_name[key] = static_cast<int>(i);
        }
    }

    /* Detect whether this GLB uses the native MC 2577 skeleton (has Bip01_Pelvis
     * and MC twist bones) vs a foreign donor rig (e.g. Runo). Native MC rigs have
     * identical bind-pose axes & positions to MC 2577 (error < 0.002), so direct
     * matrix skinning inv(World_MC) * bone_world * glb_inv_bind is exact 1:1. */
    bool has_pelvis = false;
    bool has_mc_twist = false;
    for (const auto &nm : glb_names_) {
        const std::string norm = normalize_bone_name(nm.c_str());
        if (norm == "bip01_pelvis") has_pelvis = true;
        if (norm == "bip01_twist_forearml" || norm == "bip01_twist_forearmr") has_mc_twist = true;
    }
    is_native_mc_rig_ = (has_pelvis && has_mc_twist);

    uint32_t direct = 0;
    uint32_t inherited = 0;
    for (size_t j = 0; j < joints_.size(); ++j) {
        joints_[j].mc_index = -1;
        joints_[j].has_mc_inv_bind = false;
        const std::string norm = normalize_bone_name(glb_names_[j].c_str());
        if (is_native_mc_rig_) {
            /* Native MC 2577 rig: map every Bip01/Bip02 bone by exact name 1:1. */
            if (norm.rfind("bip01", 0) == 0 || norm.rfind("bip02", 0) == 0) {
                auto it = mc_by_name.find(norm);
                if (it != mc_by_name.end()) {
                    joints_[j].mc_index = it->second;
                    ++direct;
                    continue;
                }
            }
            ++inherited;
            continue;
        }
        /* Foreign donor rig (Runo etc.): map core Bip01/Bip02 bones with alias table. */
        if ((norm.rfind("bip01", 0) == 0 || norm.rfind("bip02", 0) == 0) &&
            !should_inherit_parent(norm)) {
            auto it = mc_by_name.end();
            if (const char *alias = alias_for_mc(norm)) {
                it = mc_by_name.find(alias);
            }
            if (it == mc_by_name.end()) {
                it = mc_by_name.find(norm);
            }
            if (it != mc_by_name.end()) {
                const int mc_idx = it->second;
                joints_[j].mc_index = mc_idx;
                if (mc_idx >= 0 && static_cast<uint32_t>(mc_idx) < mc_bones.count &&
                    mc_bones.has_inv_bind[mc_idx]) {
                    joints_[j].has_mc_inv_bind = true;
                    std::memcpy(joints_[j].mc_inv_bind, mc_bones.inv_bind[mc_idx], 16 * sizeof(float));
                }
                ++direct;
                continue;
            }
        }
        ++inherited;
    }

    bound_gen_ = mc_bones.generation;
    stats_.glb_bones = static_cast<uint32_t>(joints_.size());
    stats_.mc_bones = mc_bones.count;
    stats_.mapped_direct = direct;
    stats_.inherited = inherited;
    stats_.rejected_runtime = 0;
}

bool SkeletonRetargeter::compute_skin_palette(const McDrawSnapshot &snap,
                                              float out_transposed[kMaxMcBones][16],
                                              uint32_t &out_count) {
    const size_t n = joints_.size();
    out_count = static_cast<uint32_t>(n);
    if (n == 0 || !snap.world_valid || !snap.bones_valid || snap.bone_count == 0) {
        for (size_t i = 0; i < n; ++i) set_identity(out_transposed[i]);
        return false;
    }

    float inv_world_mc[16];
    if (!invert_mat4(snap.world_mat, inv_world_mc)) {
        for (size_t i = 0; i < n; ++i) set_identity(out_transposed[i]);
        return false;
    }

    /* Fast exact 1:1 path for native MC 2577 rigs (all assets/female_mc GLBs):
     * skin = inv(World_MC) * bone_world_mc[mc_idx] * glb_inv_bind[j].
     * Avoids corrupted MC +0x2B0 slots, pelvis float, wrist/toe distortion and
     * synthetic twist-bone SLERP. Unmapped bones inherit their parent skin matrix. */
    if (is_native_mc_rig_) {
        float skin_cols[kMaxMcBones][16];
        uint8_t has_pose[kMaxMcBones]{};
        for (size_t i = 0; i < n; ++i) set_identity(skin_cols[i]);
        uint32_t applied_direct = 0;
        uint32_t rejected = 0;

        for (int j_signed : topo_order_) {
            const size_t j = static_cast<size_t>(j_signed);
            const JointBind &jb = joints_[j];
            bool used_direct = false;

            if (jb.mc_index >= 0 && static_cast<uint32_t>(jb.mc_index) < snap.bone_count) {
                const float *mc_w = snap.bone_world[jb.mc_index];
                if (std::fabs(mc_w[15] - 1.0f) < 0.05f) {
                    float cand_pose[16];
                    float cand_skin[16];
                    mul_col4x4(inv_world_mc, mc_w, cand_pose);
                    mul_col4x4(cand_pose, jb.inv_bind, cand_skin);
                    if (is_valid_bone_mat(cand_pose) && is_valid_bone_mat(cand_skin)) {
                        std::memcpy(skin_cols[j], cand_skin, 16 * sizeof(float));
                        has_pose[j] = 1u;
                        transpose4x4(cand_skin, out_transposed[j]);
                        used_direct = true;
                        ++applied_direct;
                    } else {
                        ++rejected;
                    }
                }
            }

            if (!used_direct) {
                if (jb.parent >= 0 && has_pose[jb.parent]) {
                    std::memcpy(skin_cols[j], skin_cols[jb.parent], 16 * sizeof(float));
                    has_pose[j] = 1u;
                } else {
                    set_identity(skin_cols[j]);
                }
                transpose4x4(skin_cols[j], out_transposed[j]);
            }
        }
        stats_.rejected_runtime = rejected;
        return applied_direct > 0u;
    }

    float skin_cols[kMaxMcBones][16];
    float rot_deltas[kMaxMcBones][9];
    float mc_rot_deltas[kMaxMcBones][9];
    uint8_t has_mc_rot[kMaxMcBones]{};
    float pose_pos[kMaxMcBones][3];
    uint8_t has_pose[kMaxMcBones]{};
    for (size_t i = 0; i < n; ++i) {
        set_identity(skin_cols[i]);
        rot_deltas[i][0] = 1.0f; rot_deltas[i][1] = 0.0f; rot_deltas[i][2] = 0.0f;
        rot_deltas[i][3] = 0.0f; rot_deltas[i][4] = 1.0f; rot_deltas[i][5] = 0.0f;
        rot_deltas[i][6] = 0.0f; rot_deltas[i][7] = 0.0f; rot_deltas[i][8] = 1.0f;
        std::memcpy(mc_rot_deltas[i], rot_deltas[i], 9 * sizeof(float));
        pose_pos[i][0] = joints_[i].bind_pos[0];
        pose_pos[i][1] = joints_[i].bind_pos[1];
        pose_pos[i][2] = joints_[i].bind_pos[2];
    }
    uint32_t applied_direct = 0;
    uint32_t rejected = 0;

    for (int j_signed : topo_order_) {
        const size_t j = static_cast<size_t>(j_signed);
        const JointBind &jb = joints_[j];
        const bool parent_posed = (jb.parent >= 0 && has_pose[jb.parent] != 0);
        bool used_direct = false;

        if (jb.mc_index >= 0 && static_cast<uint32_t>(jb.mc_index) < snap.bone_count) {
            const float *mc_w = snap.bone_world[jb.mc_index];
            if (std::fabs(mc_w[15] - 1.0f) < 0.05f) {
                float cand_pose[16];
                mul_col4x4(inv_world_mc, mc_w, cand_pose);

                /* Prefer MC's own axis-independent model-space delta rotation:
                 *   R_mc = ortho(inv(World_MC) * bone_world(+0x180) * mc_inv_bind(+0x2B0))
                 * This is 100% invariant to Blender vs 3dsMax bone-axis conventions (eliminating
                 * the 90-deg UpperArm/Finger/Thigh/Foot twist caused by cand_pose * glb_inv_bind). */
                float R_mc[9]{};
                bool got_mc_rot = false;
                float mc_delta[16]{};
                if (jb.has_mc_inv_bind) {
                    mul_col4x4(cand_pose, jb.mc_inv_bind, mc_delta);
                    if (is_valid_bone_mat(mc_delta) && orthonormalize_rot3(mc_delta, R_mc)) {
                        std::memcpy(mc_rot_deltas[j], R_mc, 9 * sizeof(float));
                        has_mc_rot[j] = 1u;
                        got_mc_rot = true;
                    }
                }

                float R[9]{};
                bool got_R = false;
                const std::string norm_j = normalize_bone_name(glb_names_[j].c_str());
                if (got_mc_rot) {
                    std::memcpy(R, R_mc, 9 * sizeof(float));
                    got_R = true;
                } else if (!requires_mc_inv_bind(norm_j)) {
                    float rot_delta_mat[16];
                    mul_col4x4(cand_pose, jb.inv_bind, rot_delta_mat);
                    if (is_valid_bone_mat(cand_pose) && is_valid_bone_mat(rot_delta_mat) &&
                        orthonormalize_rot3(rot_delta_mat, R)) {
                        got_R = true;
                    }
                }

                if (got_R && is_valid_bone_mat(cand_pose)) {
                    float pp[3];
                    if (!parent_posed) {
                        /* Skeleton root (Bip01 / Pelvis): take MC pelvis world translation delta
                         * from +0x2B0 when available, otherwise direct MC pelvis position. */
                        if (got_mc_rot) {
                            float rb[3];
                            rot3_mul_vec3(R, jb.bind_pos, rb);
                            pp[0] = rb[0] + mc_delta[12];
                            pp[1] = rb[1] + mc_delta[13];
                            pp[2] = rb[2] + mc_delta[14];
                        } else {
                            pp[0] = cand_pose[12];
                            pp[1] = cand_pose[13];
                            pp[2] = cand_pose[14];
                        }
                    } else {
                        /* Hierarchical rotation-only retargeting: preserve GLB bone lengths 1:1. */
                        const size_t p = static_cast<size_t>(jb.parent);
                        const float rel[3] = {
                            jb.bind_pos[0] - joints_[p].bind_pos[0],
                            jb.bind_pos[1] - joints_[p].bind_pos[1],
                            jb.bind_pos[2] - joints_[p].bind_pos[2]
                        };
                        float rot_rel[3];
                        rot3_mul_vec3(rot_deltas[p], rel, rot_rel);
                        pp[0] = pose_pos[p][0] + rot_rel[0];
                        pp[1] = pose_pos[p][1] + rot_rel[1];
                        pp[2] = pose_pos[p][2] + rot_rel[2];
                    }

                    float cand_skin[16];
                    build_skin_from_rot_pos(R, jb.bind_pos, pp, cand_skin);
                    if (is_valid_bone_mat(cand_skin)) {
                        std::memcpy(rot_deltas[j], R, 9 * sizeof(float));
                        std::memcpy(pose_pos[j], pp, 3 * sizeof(float));
                        std::memcpy(skin_cols[j], cand_skin, 16 * sizeof(float));
                        has_pose[j] = 1u;
                        transpose4x4(cand_skin, out_transposed[j]);
                        used_direct = true;
                        ++applied_direct;
                    } else {
                        ++rejected;
                    }
                } else {
                    ++rejected;
                }
            }
        }

        if (!used_direct) {
            /* Secondary/unmapped bones (ponytails, skirt, hairfront, nubs) inherit rigidly
             * from their mapped parent in model space -> zero spikes, zero drift. */
            if (parent_posed) {
                const size_t p = static_cast<size_t>(jb.parent);
                const float rel[3] = {
                    jb.bind_pos[0] - joints_[p].bind_pos[0],
                    jb.bind_pos[1] - joints_[p].bind_pos[1],
                    jb.bind_pos[2] - joints_[p].bind_pos[2]
                };
                float rot_rel[3];
                rot3_mul_vec3(rot_deltas[p], rel, rot_rel);
                std::memcpy(rot_deltas[j], rot_deltas[p], 9 * sizeof(float));
                pose_pos[j][0] = pose_pos[p][0] + rot_rel[0];
                pose_pos[j][1] = pose_pos[p][1] + rot_rel[1];
                pose_pos[j][2] = pose_pos[p][2] + rot_rel[2];
                std::memcpy(skin_cols[j], skin_cols[p], 16 * sizeof(float));
                has_pose[j] = 1u;
            } else {
                set_identity(skin_cols[j]);
            }
            transpose4x4(skin_cols[j], out_transposed[j]);
        }
    }

    /* Second pass: smooth candy-wrapper pinch on twist helper bones without introducing
     * lever-arm swing offsets.
     * - Forearm twist (pivot at elbow): extract ONLY axial roll around the Forearm->Hand
     *   bone axis (swing-twist decomposition) and apply 50% roll; 0% wrist flexion swing!
     * - UpperArm twist (pivot at shoulder): SLERP 50% between Clavicle and UpperArm
     *   (deltoid blend), NOT between UpperArm and Forearm. */
    auto find_joint = [&](const char *norm_name) -> int {
        for (size_t i = 0; i < n; ++i) {
            if (normalize_bone_name(glb_names_[i].c_str()) == norm_name) return static_cast<int>(i);
        }
        return -1;
    };
    struct TwistRule {
        const char *twist;
        const char *parent;
        const char *child;
        bool axial_roll_only;
    };
    static constexpr TwistRule kTwistRules[] = {
        {"bip01_l_foretwist",      "bip01_l_forearm",  "bip01_l_hand",     true},
        {"bip01_r_foretwist",      "bip01_r_forearm",  "bip01_r_hand",     true},
        {"bip01_twist_forearml",   "bip01_l_forearm",  "bip01_l_hand",     true},
        {"bip01_twist_forearmr",   "bip01_r_forearm",  "bip01_r_hand",     true},
        {"bip01_l_uparmtwist",     "bip01_l_clavicle", "bip01_l_upperarm", false},
        {"bip01_r_uparmtwist",     "bip01_r_clavicle", "bip01_r_upperarm", false},
        {"bip01_twist_upperarml",  "bip01_l_clavicle", "bip01_l_upperarm", false},
        {"bip01_twist_upperarmr",  "bip01_r_clavicle", "bip01_r_upperarm", false},
    };
    for (const auto &tr : kTwistRules) {
        const int jt = find_joint(tr.twist);
        const int jp = find_joint(tr.parent);
        const int jc = find_joint(tr.child);
        /* Skip synthetic SLERP when the twist bone already got its exact live R_mc from MC. */
        if (jt < 0 || jp < 0 || jc < 0 || !has_pose[jp] || !has_pose[jc] || has_mc_rot[jt]) continue;

        float R_mid[9];
        if (tr.axial_roll_only) {
            /* Compute relative rotation R_rel = R_parent^T * R_child in bind space. */
            auto r3_mul = [](const float A[9], const float B[9], float O[9]) {
                for (int c = 0; c < 3; ++c)
                    for (int r = 0; r < 3; ++r)
                        O[c * 3 + r] = A[0 * 3 + r] * B[c * 3 + 0] +
                                       A[1 * 3 + r] * B[c * 3 + 1] +
                                       A[2 * 3 + r] * B[c * 3 + 2];
            };
            float RpT[9], R_rel[9];
            for (int c = 0; c < 3; ++c)
                for (int r = 0; r < 3; ++r)
                    RpT[c * 3 + r] = rot_deltas[jp][r * 3 + c];
            r3_mul(RpT, rot_deltas[jc], R_rel);
            Quat q_rel = rot3_to_quat(R_rel);

            /* Project q_rel onto the bone axis (parent -> child in bind pose) for pure twist. */
            float ax[3] = {
                joints_[static_cast<size_t>(jc)].bind_pos[0] - joints_[static_cast<size_t>(jp)].bind_pos[0],
                joints_[static_cast<size_t>(jc)].bind_pos[1] - joints_[static_cast<size_t>(jp)].bind_pos[1],
                joints_[static_cast<size_t>(jc)].bind_pos[2] - joints_[static_cast<size_t>(jp)].bind_pos[2]
            };
            const float alen = std::sqrt(ax[0]*ax[0] + ax[1]*ax[1] + ax[2]*ax[2]);
            if (alen > 1e-4f) {
                ax[0] /= alen; ax[1] /= alen; ax[2] /= alen;
                const float proj = q_rel.x * ax[0] + q_rel.y * ax[1] + q_rel.z * ax[2];
                Quat q_twist{q_rel.w, ax[0] * proj, ax[1] * proj, ax[2] * proj};
                const float qlen = std::sqrt(q_twist.w*q_twist.w + q_twist.x*q_twist.x +
                                             q_twist.y*q_twist.y + q_twist.z*q_twist.z);
                if (qlen > 1e-5f) {
                    q_twist.w /= qlen; q_twist.x /= qlen; q_twist.y /= qlen; q_twist.z /= qlen;
                    if (q_twist.w < 0.0f) {
                        q_twist.w = -q_twist.w; q_twist.x = -q_twist.x;
                        q_twist.y = -q_twist.y; q_twist.z = -q_twist.z;
                    }
                    /* Half-angle twist quaternion: slerp(identity, q_twist, 0.5). */
                    const float half_ang = std::acos(std::clamp(q_twist.w, -1.0f, 1.0f)) * 0.5f;
                    const float sin_h = std::sin(half_ang);
                    const float sign_p = (proj < 0.0f) ? -1.0f : 1.0f;
                    Quat q_half{std::cos(half_ang), ax[0] * sin_h * sign_p,
                                ax[1] * sin_h * sign_p, ax[2] * sin_h * sign_p};
                    float R_twist[9];
                    quat_to_rot3(q_half, R_twist);
                    r3_mul(rot_deltas[jp], R_twist, R_mid);
                } else {
                    std::memcpy(R_mid, rot_deltas[jp], 9 * sizeof(float));
                }
            } else {
                std::memcpy(R_mid, rot_deltas[jp], 9 * sizeof(float));
            }
        } else {
            slerp_rot3(rot_deltas[jp], rot_deltas[jc], 0.5f, R_mid);
        }

        float cand_skin[16];
        build_skin_from_rot_pos(R_mid, joints_[static_cast<size_t>(jt)].bind_pos,
                                pose_pos[jt], cand_skin);
        if (is_valid_bone_mat(cand_skin)) {
            std::memcpy(rot_deltas[jt], R_mid, 9 * sizeof(float));
            std::memcpy(skin_cols[jt], cand_skin, 16 * sizeof(float));
            transpose4x4(cand_skin, out_transposed[jt]);
        }
    }

    stats_.rejected_runtime = rejected;
    return applied_direct > 0u;
}

void SkeletonRetargeter::dump_deep_diagnostics(const McBoneTable &mc_bones,
                                               const McDrawSnapshot &snap,
                                               const float out_transposed[kMaxMcBones][16]) const {
    diag_log("=== [NATIVE_CHAR][DEEP_SKIN_DUMP] glb=%zu mc=%u direct=%u inherited=%u ===\n",
             joints_.size(), mc_bones.count, stats_.mapped_direct, stats_.inherited);

    /* 1. List any GLB Bip01/Bip02 bones that did NOT map directly. */
    std::string unmapped_bip;
    for (size_t j = 0; j < joints_.size(); ++j) {
        if (joints_[j].mc_index >= 0) continue;
        const std::string norm = normalize_bone_name(glb_names_[j].c_str());
        if (norm.rfind("bip01", 0) == 0 || norm.rfind("bip02", 0) == 0) {
            if (!unmapped_bip.empty()) unmapped_bip += ", ";
            unmapped_bip += glb_names_[j];
        }
    }
    diag_log("  Unmapped GLB Bip01/02: [%s]\n", unmapped_bip.c_str());

    /* 2. List all MC bone names (in chunks of 8 per line). */
    for (uint32_t i = 0; i < mc_bones.count; i += 8u) {
        std::string line;
        for (uint32_t k = i; k < std::min(i + 8u, mc_bones.count); ++k) {
            if (!line.empty()) line += ", ";
            line += std::to_string(k) + ":" + mc_bones.names[k];
        }
        diag_log("  MC_BONES[%02u..]: %s\n", i, line.c_str());
    }

    /* 3. Dump World_MC and inv(World_MC). */
    float inv_world_mc[16]{};
    const bool inv_ok = invert_mat4(snap.world_mat, inv_world_mc);
    auto log_mat = [](const char *tag, const float m[16]) {
        diag_log("    %-18s c0=(%7.3f,%7.3f,%7.3f,%6.2f) c1=(%7.3f,%7.3f,%7.3f,%6.2f) "
                 "c2=(%7.3f,%7.3f,%7.3f,%6.2f) c3=(%7.2f,%7.2f,%7.2f,%5.2f)\n",
                 tag,
                 m[0], m[1], m[2], m[3],
                 m[4], m[5], m[6], m[7],
                 m[8], m[9], m[10], m[11],
                 m[12], m[13], m[14], m[15]);
    };
    log_mat("World_MC(+180)", snap.world_mat);
    if (inv_ok) log_mat("inv(World_MC)", inv_world_mc);

    /* 4. Dump key bones: GLB bind_world vs MC +0x2B0 bind_world vs MC model-space pose vs skin_col. */
    const char *kKeyBones[] = {
        "Bip01_Pelvis", "Bip01_Spine2", "Bip01_Head",
        "Bip01_L_Clavicle", "Bip01_L_UpperArm", "Bip01_twist_upperarmL",
        "Bip01_L_Forearm", "Bip01_twist_forearmL", "Bip01_L_Hand", "Bip01_L_Finger0", "Bip01_L_Finger1",
        "Bip01_R_UpperArm", "Bip01_R_Forearm", "Bip01_R_Hand",
        "Bip01_L_Thigh", "Bip01_L_Calf", "Bip01_L_Foot"
    };
    for (const char *target : kKeyBones) {
        int j_found = -1;
        const std::string tnorm = normalize_bone_name(target);
        for (size_t j = 0; j < joints_.size(); ++j) {
            if (normalize_bone_name(glb_names_[j].c_str()) == tnorm) { j_found = static_cast<int>(j); break; }
        }
        if (j_found < 0) continue;
        const JointBind &jb = joints_[static_cast<size_t>(j_found)];
        diag_log("  KEY_BONE glb[%d]='%s' parent=%d -> mc_idx=%d ('%s') node_ea=0x%08X has_2B0=%u\n",
                 j_found, glb_names_[static_cast<size_t>(j_found)].c_str(), jb.parent, jb.mc_index,
                 (jb.mc_index >= 0 && static_cast<uint32_t>(jb.mc_index) < mc_bones.count)
                     ? mc_bones.names[jb.mc_index] : "<inherited>",
                 (jb.mc_index >= 0 && static_cast<uint32_t>(jb.mc_index) < mc_bones.count)
                     ? mc_bones.node_ea[jb.mc_index] : 0u,
                 jb.has_mc_inv_bind ? 1u : 0u);
        log_mat("GLB_bind_world", jb.bind_world);
        if (jb.has_mc_inv_bind) {
            float mc_bind_w[16]{};
            if (invert_mat4(jb.mc_inv_bind, mc_bind_w)) {
                log_mat("MC_2B0_bind_w", mc_bind_w);
            }
        }
        if (jb.mc_index >= 0 && static_cast<uint32_t>(jb.mc_index) < snap.bone_count && inv_ok) {
            float mc_local[16];
            mul_col4x4(inv_world_mc, snap.bone_world[jb.mc_index], mc_local);
            log_mat("MC_model_pose", mc_local);
        }
        float skin_col[16];
        transpose4x4(out_transposed[j_found], skin_col);
        log_mat("skin_col", skin_col);
    }
    diag_log("=== [NATIVE_CHAR][DEEP_SKIN_DUMP] END ===\n");
}

} // namespace bakugan::native_char
