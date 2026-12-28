#include "load_profile.h"
#include "gltf_loader.h"
#include "editor_icons.h"

#define CGLTF_IMPLEMENTATION
#include "../third_party/native_char/cgltf.h"

#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#define STBI_NO_STDIO
#include "../third_party/native_char/stb_image.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <limits>
#include <unordered_map>

namespace bakugan::native_char {

namespace {

void identity_mat4(float m[16]) {
    std::memset(m, 0, 16 * sizeof(float));
    m[0] = m[5] = m[10] = m[15] = 1.0f;
}

void transform_point(const float m[16], const float p[3], float out[3]) {
    /* cgltf_node_transform_world returns column-major 4x4 */
    out[0] = m[0] * p[0] + m[4] * p[1] + m[8]  * p[2] + m[12];
    out[1] = m[1] * p[0] + m[5] * p[1] + m[9]  * p[2] + m[13];
    out[2] = m[2] * p[0] + m[6] * p[1] + m[10] * p[2] + m[14];
}

void transform_normal(const float m[16], const float n[3], float out[3]) {
    float x = m[0] * n[0] + m[4] * n[1] + m[8]  * n[2];
    float y = m[1] * n[0] + m[5] * n[1] + m[9]  * n[2];
    float z = m[2] * n[0] + m[6] * n[1] + m[10] * n[2];
    const float len = std::sqrt(x * x + y * y + z * z);
    if (len > 1e-6f) { x /= len; y /= len; z /= len; }
    else { x = 0.0f; y = 1.0f; z = 0.0f; }
    out[0] = x; out[1] = y; out[2] = z;
}

bool decode_image(const cgltf_image *img, const std::filesystem::path &base_dir, GltfTexture &out) {
    if (!img) return false;
    out.name = img->name ? img->name : "";
    const uint8_t *raw_bytes = nullptr;
    size_t raw_size = 0;
    std::vector<uint8_t> file_buf;

    if (img->buffer_view && img->buffer_view->buffer && img->buffer_view->buffer->data) {
        const auto *base = static_cast<const uint8_t *>(img->buffer_view->buffer->data);
        raw_bytes = base + img->buffer_view->offset;
        raw_size = img->buffer_view->size;
    } else if (img->uri && *img->uri) {
        const std::filesystem::path img_path = base_dir / img->uri;
        std::ifstream ifs(img_path, std::ios::binary | std::ios::ate);
        if (!ifs) return false;
        const auto sz = ifs.tellg();
        if (sz <= 0) return false;
        file_buf.resize(static_cast<size_t>(sz));
        ifs.seekg(0);
        if (!ifs.read(reinterpret_cast<char *>(file_buf.data()), sz)) return false;
        raw_bytes = file_buf.data();
        raw_size = file_buf.size();
    } else {
        return false;
    }

    int w = 0, h = 0, comp = 0;
    unsigned char *pixels = stbi_load_from_memory(
        raw_bytes, static_cast<int>(raw_size), &w, &h, &comp, 4);
    if (!pixels || w <= 0 || h <= 0) return false;

    out.width = static_cast<uint32_t>(w);
    out.height = static_cast<uint32_t>(h);
    out.rgba.assign(pixels, pixels + static_cast<size_t>(w) * static_cast<size_t>(h) * 4u);
    stbi_image_free(pixels);
    return true;
}

} // namespace

bool load_gltf_model(const std::string &path, GltfModel &out, std::string &err) {
    LoadProfile timer;
    out = GltfModel{};
    cgltf_options opts{};
    cgltf_data *data = nullptr;
    cgltf_result res = cgltf_parse_file(&opts, path.c_str(), &data);
    if (res != cgltf_result_success || !data) {
        err = "cgltf_parse_file failed for: " + path;
        return false;
    }
    res = cgltf_load_buffers(&opts, data, path.c_str());
    if (res != cgltf_result_success) {
        cgltf_free(data);
        err = "cgltf_load_buffers failed for: " + path;
        return false;
    }

    const std::filesystem::path base_dir = std::filesystem::path(path).parent_path();

    timer.mark("read_parse");
    /* 1. Decode images */
    std::unordered_map<const cgltf_image *, int> image_map;
    for (cgltf_size i = 0; i < data->images_count; ++i) {
        GltfTexture tex{};
        if (decode_image(&data->images[i], base_dir, tex)) {
            image_map[&data->images[i]] = static_cast<int>(out.textures.size());
            out.textures.push_back(std::move(tex));
        }
    }

    timer.mark("png");
    /* 2. Materials */
    std::unordered_map<const cgltf_material *, int> mat_map;
    for (cgltf_size i = 0; i < data->materials_count; ++i) {
        const cgltf_material &cm = data->materials[i];
        GltfMaterial gm{};
        gm.name = cm.name ? cm.name : ("mat_" + std::to_string(i));
        if (cm.has_pbr_metallic_roughness) {
            std::memcpy(gm.base_color, cm.pbr_metallic_roughness.base_color_factor, 4 * sizeof(float));
            const cgltf_texture *ct = cm.pbr_metallic_roughness.base_color_texture.texture;
            if (ct && ct->image) {
                auto it = image_map.find(ct->image);
                if (it != image_map.end()) gm.base_color_tex = it->second;
            }
        }
        if (cm.alpha_mode == cgltf_alpha_mode_mask) {
            gm.alpha_mode = GLTF_ALPHA_MASK;
            gm.alpha_cutoff = cm.alpha_cutoff;
        } else if (cm.alpha_mode == cgltf_alpha_mode_blend) {
            gm.alpha_mode = GLTF_ALPHA_BLEND;
        } else {
            gm.alpha_mode = GLTF_ALPHA_OPAQUE;
        }
        /* MC 2577 eye-socket mask (edit_Face_L/R) is opaque skin with an eye cutout:
         * must use ALPHA_MASK so it writes depth and blocks back-hair bleed-through. */
        if (gm.name.find("edit_Face") != std::string::npos) {
            gm.alpha_mode = GLTF_ALPHA_MASK;
            gm.alpha_cutoff = 0.5f;
        } else if (gm.alpha_mode == GLTF_ALPHA_OPAQUE &&
            (gm.name.find("face") != std::string::npos ||
             gm.name.find("mayu") != std::string::npos ||
             gm.name.find("buckle") != std::string::npos)) {
            gm.alpha_mode = GLTF_ALPHA_BLEND;
        }
        gm.double_sided = cm.double_sided != 0;
        mat_map[&cm] = static_cast<int>(out.materials.size());
        out.materials.push_back(std::move(gm));
    }

    /* 3. Skeleton / skin (preserved for Hito 4 animation & retargeting) */
    if (data->skins_count > 0) {
        const cgltf_skin &skin = data->skins[0];
        std::unordered_map<const cgltf_node *, int> node_to_bone;
        out.bones.resize(skin.joints_count);
        for (cgltf_size j = 0; j < skin.joints_count; ++j) {
            node_to_bone[skin.joints[j]] = static_cast<int>(j);
        }
        for (cgltf_size j = 0; j < skin.joints_count; ++j) {
            const cgltf_node *jn = skin.joints[j];
            GltfBone &b = out.bones[j];
            b.name = (jn && jn->name) ? jn->name : ("bone_" + std::to_string(j));
            b.parent_index = -1;
            if (jn && jn->parent) {
                auto pit = node_to_bone.find(jn->parent);
                if (pit != node_to_bone.end()) b.parent_index = pit->second;
            }
            identity_mat4(b.inv_bind_matrix);
            if (skin.inverse_bind_matrices) {
                cgltf_accessor_read_float(skin.inverse_bind_matrices, j, b.inv_bind_matrix, 16);
            }
            identity_mat4(b.local_matrix);
            if (jn) cgltf_node_transform_local(jn, b.local_matrix);
        }
    }

    /* 4. Meshes from scene nodes */
    float bmin[3] = { std::numeric_limits<float>::max(),
                      std::numeric_limits<float>::max(),
                      std::numeric_limits<float>::max() };
    float bmax[3] = { -std::numeric_limits<float>::max(),
                      -std::numeric_limits<float>::max(),
                      -std::numeric_limits<float>::max() };
    bool have_verts = false;

    auto extract_mesh = [&](const cgltf_mesh *mesh, const float world_m[16], bool apply_world) {
        if (!mesh) return;
        for (cgltf_size pi = 0; pi < mesh->primitives_count; ++pi) {
            const cgltf_primitive &cp = mesh->primitives[pi];
            if (cp.type != cgltf_primitive_type_triangles) continue;

            const cgltf_accessor *pos_acc = nullptr;
            const cgltf_accessor *nrm_acc = nullptr;
            const cgltf_accessor *uv_acc  = nullptr;
            const cgltf_accessor *jnt_acc = nullptr;
            const cgltf_accessor *wgt_acc = nullptr;

            for (cgltf_size ai = 0; ai < cp.attributes_count; ++ai) {
                const cgltf_attribute &attr = cp.attributes[ai];
                if (attr.type == cgltf_attribute_type_position) pos_acc = attr.data;
                else if (attr.type == cgltf_attribute_type_normal) nrm_acc = attr.data;
                else if (attr.type == cgltf_attribute_type_texcoord && attr.index == 0) uv_acc = attr.data;
                else if (attr.type == cgltf_attribute_type_joints && attr.index == 0) jnt_acc = attr.data;
                else if (attr.type == cgltf_attribute_type_weights && attr.index == 0) wgt_acc = attr.data;
            }
            if (!pos_acc || pos_acc->count == 0) continue;

            GltfPrimitive gp{};
            if (cp.material) {
                auto mit = mat_map.find(cp.material);
                if (mit != mat_map.end()) gp.material_index = mit->second;
            }

            gp.vertices.resize(pos_acc->count);
            for (cgltf_size vi = 0; vi < pos_acc->count; ++vi) {
                GltfVertex &v = gp.vertices[vi];
                float p[3] = {0, 0, 0};
                float n[3] = {0, 1, 0};
                float uv[2] = {0, 0};
                cgltf_uint j[4] = {0, 0, 0, 0};
                float w[4] = {1, 0, 0, 0};

                cgltf_accessor_read_float(pos_acc, vi, p, 3);
                if (nrm_acc) cgltf_accessor_read_float(nrm_acc, vi, n, 3);
                if (uv_acc)  cgltf_accessor_read_float(uv_acc, vi, uv, 2);
                if (jnt_acc) cgltf_accessor_read_uint(jnt_acc, vi, j, 4);
                if (wgt_acc) cgltf_accessor_read_float(wgt_acc, vi, w, 4);

                if (apply_world) {
                    transform_point(world_m, p, v.pos);
                    transform_normal(world_m, n, v.normal);
                } else {
                    std::memcpy(v.pos, p, 3 * sizeof(float));
                    std::memcpy(v.normal, n, 3 * sizeof(float));
                }
                v.uv[0] = uv[0];
                v.uv[1] = uv[1];
                for (int k = 0; k < 4; ++k) {
                    v.joints[k] = static_cast<uint16_t>(j[k]);
                    v.weights[k] = w[k];
                }
                for (int a = 0; a < 3; ++a) {
                    bmin[a] = std::min(bmin[a], v.pos[a]);
                    bmax[a] = std::max(bmax[a], v.pos[a]);
                }
                have_verts = true;
            }

            if (cp.indices) {
                gp.indices.resize(cp.indices->count);
                for (cgltf_size ii = 0; ii < cp.indices->count; ++ii) {
                    gp.indices[ii] = static_cast<uint32_t>(cgltf_accessor_read_index(cp.indices, ii));
                }
            } else {
                gp.indices.resize(pos_acc->count);
                for (cgltf_size ii = 0; ii < pos_acc->count; ++ii) {
                    gp.indices[ii] = static_cast<uint32_t>(ii);
                }
            }
            out.primitives.push_back(std::move(gp));
        }
    };

    if (data->nodes_count > 0) {
        for (cgltf_size ni = 0; ni < data->nodes_count; ++ni) {
            const cgltf_node &node = data->nodes[ni];
            if (!node.mesh) continue;
            float wm[16];
            cgltf_node_transform_world(&node, wm);
            /* For skinned meshes, glTF 2.0 spec says node transform is ignored when skinned;
             * apply world transform only to unskinned static nodes. */
            extract_mesh(node.mesh, wm, node.skin == nullptr);
        }
    } else {
        float id[16];
        identity_mat4(id);
        for (cgltf_size mi = 0; mi < data->meshes_count; ++mi) {
            extract_mesh(&data->meshes[mi], id, false);
        }
    }

    cgltf_free(data);

    if (!have_verts || out.primitives.empty()) {
        err = "glTF contained no triangle geometry: " + path;
        return false;
    }
    std::memcpy(out.bbox_min, bmin, 3 * sizeof(float));
    std::memcpy(out.bbox_max, bmax, 3 * sizeof(float));
    timer.mark("mesh");
    return true;
}

IconPixels read_editor_icon(const std::filesystem::path &root, const char *file) {
    std::ifstream input(root / file, std::ios::binary | std::ios::ate);
    auto length = input.tellg();
    if (length <= 0 || length > 256 * 1024) return {};
    IconPixels data(static_cast<size_t>(length));
    if (!input.seekg(0).read(reinterpret_cast<char *>(data.data()), length)) return {};
    int w, h, channels;
    if (!stbi_info_from_memory(data.data(), int(length), &w, &h, &channels) ||
        w != 117 || h != 93 || channels != 4) return {};
    auto rgba = stbi_load_from_memory(data.data(), int(length), &w, &h, nullptr, 4);
    if (!rgba) return {};
    IconPixels result(rgba, rgba + w * h * 4);
    stbi_image_free(rgba);
    return result;
}

bool load_png_rgba(const std::string &path, GltfTexture &out) {
    out = GltfTexture{};
    std::ifstream ifs(path, std::ios::binary | std::ios::ate);
    if (!ifs) return false;
    const auto sz = ifs.tellg();
    if (sz <= 0) return false;
    std::vector<uint8_t> buf(static_cast<size_t>(sz));
    ifs.seekg(0);
    if (!ifs.read(reinterpret_cast<char *>(buf.data()), sz)) return false;
    int w = 0, h = 0, comp = 0;
    unsigned char *pixels = stbi_load_from_memory(
        buf.data(), static_cast<int>(buf.size()), &w, &h, &comp, 4);
    if (!pixels || w <= 0 || h <= 0) return false;
    out.name = path;
    out.width = static_cast<uint32_t>(w);
    out.height = static_cast<uint32_t>(h);
    out.rgba.assign(pixels, pixels + static_cast<size_t>(w) * static_cast<size_t>(h) * 4u);
    stbi_image_free(pixels);
    return true;
}

} // namespace bakugan::native_char
