#pragma once

#include "gltf_loader.h"

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

struct ID3D12Device;
struct ID3D12CommandQueue;
struct ID3D12GraphicsCommandList;
struct ID3D12RootSignature;
struct ID3D12PipelineState;
struct ID3D12Resource;
struct ID3D12DescriptorHeap;

namespace bakugan::native_char {

/* Bitmask of anatomical body regions hidden on body/base.glb by active garments. */
enum BodyMaskBits : uint32_t {
    BODY_MASK_NONE      = 0u,
    BODY_MASK_TORSO     = 1u << 0, /* chest / upper torso */
    BODY_MASK_SHOULDERS = 1u << 1, /* shoulders / upper arms */
    BODY_MASK_WAIST     = 1u << 2, /* waist / hips / pelvis */
    BODY_MASK_THIGHS    = 1u << 3, /* upper legs */
    BODY_MASK_CALVES    = 1u << 4, /* lower legs / shins */
    BODY_MASK_FEET      = 1u << 5, /* ankles / feet */
};

struct CharRenderParams {
    float mvp[16];          /* row-major for dp4 (same convention as ProbeConstants) */
    float vp_posscale[4];   /* (1,1,0.5,1) for RSX GL->D3D12; (1,1,1,1) for Preview */
    float vp_posoffset[4];  /* (0,0,0.5,0) for RSX GL->D3D12; (0,0,0,0) for Preview */
    float model_offset[3];  /* local-space translation in target units (e.g. +X beside MC) */
    float model_scale;      /* uniform scale from GLB units to target units */
    bool  wireframe;
    bool  depth_greater;    /* true if active RSX pass uses GREATER/GEQUAL depth */
    int   lighting_mode;    /* 0 = toon, 1 = unlit texture, 2 = normals */
    // ABI 1 reserves this slot in both the viewer and game.
    enum class Icon { None, Hair, Cap, Top, Bottom, Shoes, Mouth, Head };
    Icon icon = Icon::None;
    bool  enable_outline = true;   /* Hito 6A: Bakugan inverted-hull black ink outline */
    float outline_width  = 1.0f;   /* Relative screen-space thickness multiplier */
    enum class Collar { None, Jewls, Alice };
    Collar collar = Collar::None;
    bool jenny_fabric = false;
    bool femc_finish = false;
    bool femc_skirt = false;
    uint32_t ventus_frame = 0;
    float wind_bend = 0.0f; // Negative for hair, positive for cloth.
    float panel_height = 0.0f;
    int panel_style = 0;
    bool  skip_skin_primitives = false; /* Skip duplicate donor mat_skin* meshes on garments */
    float depth_bias     = 0.0f;   /* Optional clip-Z bias toward camera (keeps caps over hair) */
    uint32_t body_mask   = 0u;     /* Hito 7A: BodyMaskBits discarded on skin materials */
    float recolor_tint[4] = {1.0f, 1.0f, 1.0f, 0.0f}; /* rgb = primary palette, w = strength [0..1] */
    float recolor_sec[4]  = {1.0f, 1.0f, 1.0f, 0.0f}; /* rgb = attribute secondary accent, w = strength */
    float eye_tint[4]     = {1.0f, 1.0f, 1.0f, 0.0f}; /* rgb = iris color (sclera/pupil protected), w = strength */
    float skin_tint[4]    = {1.0f, 1.0f, 1.0f, 0.0f}; /* rgb = skin tone multiplier, w = strength */
    float light_dir[3]    = {0.30f, 0.72f, 0.62f};    /* model-space directional light (Hito 6B default) */
    float ambient[3] = {1, 1, 1};
    float diffuse[3] = {1, 1, 1};
    uint32_t mouth_cell = 0;
    uint32_t eye_shape_cell = 0;
    uint32_t brow_cell = 0;
    float hair_tint[4] = {1.0f, 1.0f, 1.0f, 0.0f}; /* rgb = hair color for eyebrow tinting, w = strength */
    const float *skin_matrices = nullptr; /* Optional: skin_bone_count * 16 transposed floats */
    uint32_t     skin_bone_count = 0;     /* 0 = unskinned (identity pose) */
    int          eye_tex_override = -1;   /* Optional SRV slot override for edit_eye* */
    int          mouth_tex_override = -1; /* Optional SRV slot override for edit_mouth* */
};

bool apply_scene_light(CharRenderParams &params, const float world[16], const float sun[3],
                       const float ambient[3], const float diffuse[3]);

/* Shared D3D12 GLB character renderer used by BOTH BakuganRecomp.exe and CharacterPreview.exe. */
class D3D12CharRenderer {
public:
    bool init(ID3D12Device *device, ID3D12CommandQueue *queue,
              const D3D12CharRenderer *shared = nullptr, const char *shader = nullptr);
    void shutdown();

    bool load_glb(const std::string &path, std::string &err);
    bool check_hot_reload(); /* Reloads if file mtime changed; call on render thread when GPU idle. */

    bool draw(ID3D12GraphicsCommandList *cmd, const CharRenderParams &params);

    bool is_ready() const { return pipeline_ready_ && model_loaded_; }
    bool pipeline_ready() const { return pipeline_ready_; }
    const GltfModel &model() const { return model_; }
    const std::string &loaded_path() const { return loaded_path_; }
    float auto_game_scale() const; /* cm -> dm (0.1) or m -> dm (10.0) */

private:
    struct GpuPrimitive {
        uint32_t index_count = 0;
        uint32_t first_index = 0;
        int32_t  base_vertex = 0;
        int      material_index = -1;
        uint32_t mask_slot = 0;
    };

    void release_model_resources();
    friend class ModularCharacter;
    bool create_pipeline(const char *shader);
    bool upload_model_to_gpu(struct CharUploadBatch &batch, std::string &err);

    ID3D12Device *device_ = nullptr;
    ID3D12CommandQueue *queue_ = nullptr;
    ID3D12RootSignature *root_sig_ = nullptr;
    ID3D12PipelineState *pso_opaque_less_ = nullptr;
    ID3D12PipelineState *pso_opaque_greater_ = nullptr;
    ID3D12PipelineState *pso_opaque_nocull_less_ = nullptr;
    ID3D12PipelineState *pso_opaque_nocull_greater_ = nullptr;
    ID3D12PipelineState *pso_blend_less_ = nullptr;
    ID3D12PipelineState *pso_blend_greater_ = nullptr;
    ID3D12PipelineState *pso_outline_less_ = nullptr;
    ID3D12PipelineState *pso_outline_greater_ = nullptr;
    ID3D12PipelineState *pso_wireframe_ = nullptr;
    ID3D12DescriptorHeap *srv_heap_ = nullptr;
    uint32_t srv_inc_ = 0;

    ID3D12Resource *vb_ = nullptr;
    ID3D12Resource *ib_ = nullptr;
    ID3D12Resource *skin_cb_ = nullptr;
    uint8_t        *skin_cb_mapped_ = nullptr;
    uint32_t        skin_ring_idx_ = 0;
    uint32_t vb_bytes_ = 0;
    uint32_t ib_bytes_ = 0;
    std::vector<ID3D12Resource *> tex_resources_;
    std::vector<GpuPrimitive> gpu_prims_;
    GltfModel model_;

    std::string loaded_path_;
    std::filesystem::file_time_type last_mtime_{};
    bool has_mtime_ = false;
    bool pipeline_ready_ = false;
    bool model_loaded_ = false;
};

} // namespace bakugan::native_char
