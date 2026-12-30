#pragma once

#include "d3d12_char_renderer.h"
#include "mc_bridge.h"
#ifndef NATIVE_CHAR_PREVIEW_ONLY
#include "skeleton_retarget.h"
#endif

#include <cstdint>
#include <filesystem>
#include <memory>
#include <future>
#include <string>
#include <unordered_map>
#include <vector>

namespace bakugan::native_char {

struct ModularPartDef {
    std::string glb;              /* Path relative to manifest directory */
    uint32_t    body_mask = 0u;   /* BodyMaskBits hidden on body/base.glb */
    float       recolor_strength = 0.0f; /* 0 = original texture, >0 = palette blend */
    bool        allow_recolor = true;
    std::string cap_folder;
    float panel_height = 0.0f;
    int panel_style = 0;
};

struct ColorPaletteDef {
    std::string name;
    float rgb[3] = {1.0f, 1.0f, 1.0f};
};

struct CharacterManifest {
    std::string name;
    std::filesystem::path base_dir;
    ModularPartDef body;
    std::vector<ModularPartDef> hair;    /* 0..7 */
    std::vector<ModularPartDef> caps;    /* 0..4 (cap_style 1..5; 0 = off) */
    std::vector<ModularPartDef> tops;    /* 0..5 */
    std::vector<ModularPartDef> bottoms; /* 0..5 */
    std::vector<ModularPartDef> shoes;   /* 0..5 */
    std::vector<std::string>    eyes;    /* 0..3 PNG paths relative to manifest */
    std::vector<std::string>    mouths;  /* 0..1 PNG paths relative to manifest */
    std::vector<ColorPaletteDef> attr_palettes;    /* 0..5: Pyrus, Aquos, Subterra, Haos, Darkus, Ventus */
    std::vector<ColorPaletteDef> garment_palettes; /* 0..5: free creator garment colors */
    std::vector<ColorPaletteDef> hair_palettes;    /* 0..5 */
    std::vector<ColorPaletteDef> eye_palettes;     /* 0..5 */
    std::vector<ColorPaletteDef> skin_palettes;    /* 0..4 */
};

/* Loads character.json, caches D3D12CharRenderer + SkeletonRetargeter per GLB path,
 * and composes body + hair + top + bottom + shoes with body masks and attribute recolor. */
class ModularCharacter {
public:
    ~ModularCharacter() { shutdown(); }
    void preload(const std::string &manifest_path);
    void start_gpu(ID3D12Device *device, ID3D12CommandQueue *queue);
    bool poll_ready(bool wait = false);
    void shutdown();

    bool is_ready() const { return ready_; }
    float body_height() const;
    float auto_game_scale() const;
    const CharacterManifest &manifest() const { return manifest_; }

    /* Draw all active modular parts for `selectors` into `cmd`.
     * When `snap` and `mc_bones` are non-null (in-game), each part computes live
     * GPU skinning from the same McDrawSnapshot; otherwise renders in rest pose. */
    bool draw(ID3D12GraphicsCommandList *cmd,
              const CharRenderParams &base_params,
              const McSelectors &selectors,
              const McDrawSnapshot *snap = nullptr,
              const McBoneTable *mc_bones = nullptr);

private:
    struct CachedPart {
        D3D12CharRenderer renderer;
#ifndef NATIVE_CHAR_PREVIEW_ONLY
        SkeletonRetargeter retargeter;
        float skin_palette[kMaxMcBones][16]{};
        uint32_t last_valid_skin_count = 0, skin_owner = 0;
#endif
        bool loaded = false;
    };

    bool prepare(const std::string &manifest_path, std::string &err);
    bool upload(ID3D12Device *device, ID3D12CommandQueue *queue);
    CachedPart *find_part(const std::string &rel_glb);
    bool draw_part(ID3D12GraphicsCommandList *cmd,
                   CachedPart *part,
                   const CharRenderParams &params,
                   const McDrawSnapshot *snap,
                   const McBoneTable *mc_bones);

    std::future<bool> cpu_;
    std::future<bool> gpu_;
    CharacterManifest manifest_;
    std::unordered_map<std::string, std::unique_ptr<CachedPart>> cache_;
    std::vector<int> eye_tex_slots_;
    std::vector<int> mouth_tex_slots_;
    std::filesystem::path shader_path_;
    bool external_shader_ = false;
    bool ready_ = false;
    int16_t last_logged_hair_ = -1;
    int16_t last_logged_cap_ = -1;
    int16_t last_logged_top_ = -1;
    int16_t last_logged_bottom_ = -1;
    int16_t last_logged_shoes_ = -1;
    int16_t last_logged_eye_ = -1;
    int16_t last_logged_mouth_ = -1;
    int16_t last_logged_colors_[8] = {-1, -1, -1, -1, -1, -1, -1, -1};
};

} // namespace bakugan::native_char
