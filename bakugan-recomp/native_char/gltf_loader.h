#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace bakugan::native_char {

struct GltfVertex {
    float    pos[3];
    float    normal[3];
    float    uv[2];
    uint16_t joints[4];
    float    weights[4];
};

struct GltfTexture {
    std::string name;
    uint32_t width = 0;
    uint32_t height = 0;
    std::vector<uint8_t> rgba;
};

enum GltfAlphaMode : uint8_t {
    GLTF_ALPHA_OPAQUE = 0,
    GLTF_ALPHA_MASK   = 1,
    GLTF_ALPHA_BLEND  = 2,
};

struct GltfMaterial {
    std::string name;
    float base_color[4] = {1.0f, 1.0f, 1.0f, 1.0f};
    int base_color_tex = -1;
    uint8_t alpha_mode = GLTF_ALPHA_OPAQUE;
    float alpha_cutoff = 0.5f;
    bool double_sided = false;
};

struct GltfPrimitive {
    int material_index = -1;
    std::vector<GltfVertex> vertices;
    std::vector<uint32_t> indices;
};

struct GltfBone {
    std::string name;
    int parent_index = -1;
    float inv_bind_matrix[16];
    float local_matrix[16];
};

struct GltfModel {
    std::vector<GltfPrimitive> primitives;
    std::vector<GltfMaterial> materials;
    std::vector<GltfTexture> textures;
    std::vector<GltfBone> bones;
    float bbox_min[3] = {0.0f, 0.0f, 0.0f};
    float bbox_max[3] = {0.0f, 0.0f, 0.0f};

    float height() const { return bbox_max[1] - bbox_min[1]; }
};

/* Load a .glb or .gltf file via cgltf + stb_image.
 * Preserves positions, normals, UVs, joints, weights, materials, textures,
 * and skeleton hierarchy for Hito 4. Returns false on failure with `err`. */
bool load_gltf_model(const std::string &path, GltfModel &out, std::string &err);
bool load_png_rgba(const std::string &path, GltfTexture &out);

} // namespace bakugan::native_char
