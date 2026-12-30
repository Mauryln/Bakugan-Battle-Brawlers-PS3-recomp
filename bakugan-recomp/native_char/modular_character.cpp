#include "modular_character.h"

#ifdef _WIN32

#include "char_upload_batch.h"
#include "editor_icons.h"
#include "../femc_shader.h"
#include <algorithm>
#include <cmath>
#include <cctype>
#include <cstdio>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>

namespace bakugan::native_char {

namespace {

/* Minimal self-contained JSON value parser for character.json (no external deps). */
struct JVal {
    enum Type { J_NULL, J_BOOL, J_NUM, J_STR, J_ARR, J_OBJ } type = J_NULL;
    bool b = false;
    double n = 0.0;
    std::string s;
    std::vector<JVal> arr;
    std::unordered_map<std::string, JVal> obj;

    const JVal *get(const char *k) const {
        if (type != J_OBJ) return nullptr;
        auto it = obj.find(k);
        return (it != obj.end()) ? &it->second : nullptr;
    }
    std::string str(const char *k, const std::string &def = {}) const {
        const JVal *v = get(k);
        return (v && v->type == J_STR) ? v->s : def;
    }
    float num(const char *k, float def = 0.0f) const {
        const JVal *v = get(k);
        return (v && v->type == J_NUM) ? static_cast<float>(v->n) : def;
    }
    bool boolean(const char *k, bool def = false) const {
        const JVal *v = get(k);
        return (v && v->type == J_BOOL) ? v->b : def;
    }
};

struct JParser {
    const std::string &src;
    size_t pos = 0;

    void skip_ws() {
        while (pos < src.size() && std::isspace(static_cast<unsigned char>(src[pos]))) ++pos;
    }
    bool match(char c) {
        skip_ws();
        if (pos < src.size() && src[pos] == c) { ++pos; return true; }
        return false;
    }
    bool parse_str(std::string &out) {
        skip_ws();
        if (pos >= src.size() || src[pos] != '"') return false;
        ++pos;
        out.clear();
        while (pos < src.size()) {
            const char c = src[pos++];
            if (c == '"') return true;
            if (c == '\\' && pos < src.size()) {
                const char e = src[pos++];
                if (e == '"' || e == '\\' || e == '/') out.push_back(e);
                else if (e == 'n') out.push_back('\n');
                else if (e == 't') out.push_back('\t');
                else out.push_back(e);
            } else {
                out.push_back(c);
            }
        }
        return false;
    }
    bool parse_val(JVal &out) {
        skip_ws();
        if (pos >= src.size()) return false;
        const char c = src[pos];
        if (c == '"') {
            out.type = JVal::J_STR;
            return parse_str(out.s);
        }
        if (c == '{') {
            ++pos;
            out.type = JVal::J_OBJ;
            if (match('}')) return true;
            while (pos < src.size()) {
                std::string key;
                if (!parse_str(key) || !match(':')) return false;
                JVal val;
                if (!parse_val(val)) return false;
                out.obj[std::move(key)] = std::move(val);
                if (match('}')) return true;
                if (!match(',')) return false;
            }
            return false;
        }
        if (c == '[') {
            ++pos;
            out.type = JVal::J_ARR;
            if (match(']')) return true;
            while (pos < src.size()) {
                JVal elem;
                if (!parse_val(elem)) return false;
                out.arr.push_back(std::move(elem));
                if (match(']')) return true;
                if (!match(',')) return false;
            }
            return false;
        }
        if (src.compare(pos, 4, "true") == 0)  { pos += 4; out.type = JVal::J_BOOL; out.b = true;  return true; }
        if (src.compare(pos, 5, "false") == 0) { pos += 5; out.type = JVal::J_BOOL; out.b = false; return true; }
        if (src.compare(pos, 4, "null") == 0)  { pos += 4; out.type = JVal::J_NULL; return true; }
        if (c == '-' || std::isdigit(static_cast<unsigned char>(c))) {
            char *endp = nullptr;
            out.n = std::strtod(src.c_str() + pos, &endp);
            if (!endp || endp == src.c_str() + pos) return false;
            pos = static_cast<size_t>(endp - src.c_str());
            out.type = JVal::J_NUM;
            return true;
        }
        return false;
    }
};

uint32_t parse_body_mask(const JVal *arr) {
    if (!arr || arr->type != JVal::J_ARR) return BODY_MASK_NONE;
    uint32_t bits = 0u;
    for (const auto &v : arr->arr) {
        if (v.type != JVal::J_STR) continue;
        if (v.s == "torso")     bits |= BODY_MASK_TORSO;
        else if (v.s == "shoulders") bits |= BODY_MASK_SHOULDERS;
        else if (v.s == "waist")     bits |= BODY_MASK_WAIST;
        else if (v.s == "thighs")    bits |= BODY_MASK_THIGHS;
        else if (v.s == "calves")    bits |= BODY_MASK_CALVES;
        else if (v.s == "feet")      bits |= BODY_MASK_FEET;
    }
    return bits;
}

ModularPartDef parse_part_def(const JVal &jv) {
    ModularPartDef p{};
    p.glb = jv.str("glb");
    p.cap_folder = jv.str("cap_folder");
    p.panel_height = jv.num("panel_height", 0.0f);
    p.panel_style = static_cast<int>(jv.num("panel_style", 0));
    p.body_mask = parse_body_mask(jv.get("body_mask"));
    p.recolor_strength = jv.num("recolor_strength", 0.0f);
    p.allow_recolor = jv.boolean("allow_recolor", true);
    return p;
}

void parse_part_list(const JVal *arr, std::vector<ModularPartDef> &out) {
    out.clear();
    if (!arr || arr->type != JVal::J_ARR) return;
    for (const auto &e : arr->arr) {
        if (e.type == JVal::J_OBJ) out.push_back(parse_part_def(e));
    }
}

void parse_str_list(const JVal *arr, std::vector<std::string> &out) {
    out.clear();
    if (!arr || arr->type != JVal::J_ARR) return;
    for (const auto &e : arr->arr) {
        if (e.type == JVal::J_STR) out.push_back(e.s);
    }
}

void parse_palettes(const JVal *arr, std::vector<ColorPaletteDef> &out) {
    out.clear();
    if (!arr || arr->type != JVal::J_ARR) return;
    for (const auto &e : arr->arr) {
        if (e.type != JVal::J_OBJ) continue;
        ColorPaletteDef c{};
        c.name = e.str("name");
        if (const JVal *rgb = e.get("rgb"); rgb && rgb->type == JVal::J_ARR && rgb->arr.size() >= 3) {
            c.rgb[0] = static_cast<float>(rgb->arr[0].n);
            c.rgb[1] = static_cast<float>(rgb->arr[1].n);
            c.rgb[2] = static_cast<float>(rgb->arr[2].n);
        }
        out.push_back(std::move(c));
    }
}

const ModularPartDef *pick_part(const std::vector<ModularPartDef> &list, int16_t idx) {
    if (list.empty()) return nullptr;
    const size_t i = (idx >= 0 && static_cast<size_t>(idx) < list.size())
        ? static_cast<size_t>(idx) : (static_cast<size_t>(std::max<int16_t>(0, idx)) % list.size());
    return &list[i];
}

void pick_palette_rgb(const std::vector<ColorPaletteDef> &pal, int16_t idx,
                      float strength, float out_tint[4]) {
    if (pal.empty() || strength <= 0.01f || idx < 0) {
        out_tint[0] = out_tint[1] = out_tint[2] = 1.0f;
        out_tint[3] = 0.0f;
        return;
    }
    const size_t i = static_cast<size_t>(idx) % pal.size();
    const auto &c = pal[i];
    /* Neutral white palette [1,1,1] means keep native texture untouched. */
    if (std::fabs(c.rgb[0] - 1.0f) + std::fabs(c.rgb[1] - 1.0f) + std::fabs(c.rgb[2] - 1.0f) < 0.02f) {
        out_tint[0] = out_tint[1] = out_tint[2] = 1.0f;
        out_tint[3] = 0.0f;
        return;
    }
    out_tint[0] = c.rgb[0];
    out_tint[1] = c.rgb[1];
    out_tint[2] = c.rgb[2];
    out_tint[3] = strength;
}

} // namespace

namespace {
// std::async can use a Windows thread pool. Restore the original priority
// before the thread is returned to the pool.
struct LoaderScope {
    int priority = GetThreadPriority(GetCurrentThread());
    bool profiling = LoadProfile::enabled;
    explicit LoaderScope(bool profile) {
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
        LoadProfile::enabled = profile;
    }
    ~LoaderScope() {
        LoadProfile::enabled = profiling;
        SetThreadPriority(GetCurrentThread(), priority);
    }
};

std::string fitted_cap(const ModularPartDef &hair, const ModularPartDef &cap) {
    if (hair.cap_folder.empty()) return cap.glb;
    return (std::filesystem::path(hair.cap_folder) /
            std::filesystem::path(cap.glb).filename()).generic_string();
}
} // namespace

void ModularCharacter::preload(const std::string &manifest_path) {
    if (gpu_.valid() || ready_ || cpu_.valid()) return;
    shader_path_ = std::filesystem::path(manifest_path).parent_path() / "BakuganFemC.dll";
    cpu_ = std::async(std::launch::async, [this, manifest_path, profile = LoadProfile::enabled] {
        LoaderScope scope(profile);
        std::string err;
        if (prepare(manifest_path, err)) return true;
        std::fprintf(stderr, "[NATIVE_CHAR] preload failed: %s\n", err.c_str());
        return false;
    });
}

void ModularCharacter::start_gpu(ID3D12Device *device, ID3D12CommandQueue *queue) {
    if (gpu_.valid() || ready_ || !cpu_.valid()) return;
    gpu_ = std::async(std::launch::async, [this, device, queue, profile = LoadProfile::enabled] {
        LoaderScope scope(profile);
        return upload(device, queue);
    });
}

bool ModularCharacter::poll_ready(bool wait) {
    if (!gpu_.valid() || (!wait && gpu_.wait_for(std::chrono::seconds(0)) != std::future_status::ready))
        return ready_;
    try {
        ready_ = gpu_.get();
    } catch (const std::exception &e) {
        std::fprintf(stderr, "[NATIVE_CHAR] loader exception: %s\n", e.what());
    }
    std::fprintf(stderr, "[NATIVE_CHAR] modular cache %s\n", ready_ ? "ready" : "failed, using original MC");
    return ready_;
}

bool ModularCharacter::prepare(const std::string &manifest_path, std::string &err) {
    LoadProfile timer;
    std::ifstream ifs(manifest_path);
    if (!ifs) {
        err = "Cannot open manifest: " + manifest_path;
        return false;
    }
    std::stringstream ss;
    ss << ifs.rdbuf();
    const std::string content = ss.str();

    JParser parser{content};
    JVal root;
    if (!parser.parse_val(root) || root.type != JVal::J_OBJ) {
        err = "Invalid JSON in manifest: " + manifest_path;
        return false;
    }

    manifest_ = CharacterManifest{};
    manifest_.name = root.str("name", "female_mc");
    manifest_.base_dir = std::filesystem::path(manifest_path).parent_path();
    if (const JVal *b = root.get("body"); b && b->type == JVal::J_OBJ) {
        manifest_.body = parse_part_def(*b);
    }
    parse_part_list(root.get("hair"), manifest_.hair);
    parse_part_list(root.get("caps"), manifest_.caps);
    parse_part_list(root.get("tops"), manifest_.tops);
    parse_part_list(root.get("bottoms"), manifest_.bottoms);
    parse_part_list(root.get("shoes"), manifest_.shoes);
    parse_str_list(root.get("eyes"), manifest_.eyes);
    parse_str_list(root.get("mouths"), manifest_.mouths);
    parse_palettes(root.get("attribute_palettes"), manifest_.attr_palettes);
    parse_palettes(root.get("garment_palettes"), manifest_.garment_palettes);
    parse_palettes(root.get("hair_palettes"), manifest_.hair_palettes);
    parse_palettes(root.get("eye_palettes"), manifest_.eye_palettes);
    parse_palettes(root.get("skin_palettes"), manifest_.skin_palettes);

    if (manifest_.body.glb.empty()) {
        err = "Manifest missing body.glb";
        return false;
    }

    timer.mark("manifest");
    preload_editor_icons(manifest_.base_dir / "ui_icons");
    auto load = [&](const std::string &path) {
        if (path.empty() || cache_.contains(path)) return;
        auto part = std::make_unique<CachedPart>();
        std::string reason;
        if (!load_gltf_model((manifest_.base_dir / path).string(), part->renderer.model_, reason)) {
            std::fprintf(stderr, "[NATIVE_CHAR] %s: %s\n", path.c_str(), reason.c_str());
            return;
        }
        cache_.emplace(path, std::move(part));
    };
    load(manifest_.body.glb);
    if (!cache_.contains(manifest_.body.glb)) {
        err = "Failed to load body GLB: " + manifest_.body.glb;
        return false;
    }
    auto &textures = cache_.at(manifest_.body.glb)->renderer.model_.textures;
    auto append = [&](const auto &paths, auto &slots) {
        for (const auto &path : paths) {
            GltfTexture texture;
            if (load_png_rgba((manifest_.base_dir / path).string(), texture)) {
                textures.push_back(std::move(texture));
                slots.push_back(static_cast<int>(textures.size())); // SRV 0 is white
            } else {
                slots.push_back(-1);
            }
        }
    };
    LoadProfile face;
    append(manifest_.eyes, eye_tex_slots_);
    append(manifest_.mouths, mouth_tex_slots_);
    face.mark("face_png");
    for (const auto *list : {&manifest_.hair, &manifest_.tops, &manifest_.bottoms,
                             &manifest_.shoes, &manifest_.caps})
        for (const auto &def : *list) load(def.glb);
    for (const auto &hair : manifest_.hair)
        for (const auto &cap : manifest_.caps) load(fitted_cap(hair, cap));
    return true;
}

bool ModularCharacter::upload(ID3D12Device *device, ID3D12CommandQueue *queue) {
    // Compile once while the independent CPU task is parsing the pack.
    struct Pipeline : D3D12CharRenderer {
        ~Pipeline() { shutdown(); }
    } pipeline;
    std::error_code ec;
    external_shader_ = false;
    if (std::filesystem::is_regular_file(shader_path_, ec)) {
        if (!cpu_.get()) return false;
        if (manifest_.name == "female_mc_v2") {
            const auto source = bakugan::mods::femc_shader_source(shader_path_);
            if (!source.empty())
                external_shader_ = pipeline.init(device, queue, nullptr, source.c_str());
            std::fprintf(stderr, "[FemC] shader ABI 1: %s\n",
                         external_shader_ ? "BakuganFemC.dll" : "invalid, using built-in shader");
            if (!external_shader_) pipeline.shutdown();
        }
        if (!external_shader_ && !pipeline.init(device, queue)) return false;
    } else {
        const bool compiled = pipeline.init(device, queue);
        if (!cpu_.get() || !compiled) return false;
    }
    CharUploadBatch batch;
    if (!batch.begin(device)) return false;
    for (auto &[path, part] : cache_) {
        std::string err;
        if (!part->renderer.init(device, queue, &pipeline) ||
            !part->renderer.upload_model_to_gpu(batch, err)) {
            std::fprintf(stderr, "[NATIVE_CHAR] upload failed '%s': %s\n", path.c_str(), err.c_str());
            return false;
        }
#ifndef NATIVE_CHAR_PREVIEW_ONLY
        part->retargeter.set_glb_skeleton(part->renderer.model());
#endif
        part->loaded = true;
    }
    return batch.submit(queue);
}

void ModularCharacter::shutdown() {
    // The backend keeps the device and queue alive through this callback.
    if (gpu_.valid()) { gpu_.wait(); gpu_ = {}; }
    if (cpu_.valid()) { cpu_.wait(); cpu_ = {}; }
    ready_ = false;
    for (auto &kv : cache_) {
        if (kv.second) kv.second->renderer.shutdown();
    }
    cache_.clear();
    eye_tex_slots_.clear();
    mouth_tex_slots_.clear();
}

float ModularCharacter::body_height() const {
    auto it = cache_.find(manifest_.body.glb);
    if (it != cache_.end() && it->second && it->second->loaded) {
        return it->second->renderer.model().height();
    }
    return 151.5f;
}

float ModularCharacter::auto_game_scale() const {
    auto it = cache_.find(manifest_.body.glb);
    if (it != cache_.end() && it->second && it->second->loaded) {
        return it->second->renderer.auto_game_scale();
    }
    return 0.1f;
}

ModularCharacter::CachedPart *ModularCharacter::find_part(const std::string &rel_glb) {
    const auto it = cache_.find(rel_glb);
    return it == cache_.end() ? nullptr : it->second.get();
}

bool ModularCharacter::draw_part(ID3D12GraphicsCommandList *cmd,
                                 CachedPart *part,
                                 const CharRenderParams &params,
                                 const McDrawSnapshot *snap,
                                 const McBoneTable *mc_bones) {
    if (!part || !part->loaded) return false;
    CharRenderParams p = params;
    p.femc_finish = manifest_.name == "female_mc_v2";
#ifndef NATIVE_CHAR_PREVIEW_ONLY
    if (snap && snap->world_valid && snap->bones_valid && mc_bones && mc_bones->generation != 0u) {
        if (part->skin_owner != snap->cplayermodel_ea ||
            part->retargeter.bound_generation() != mc_bones->generation) {
            part->last_valid_skin_count = 0;
            part->skin_owner = snap->cplayermodel_ea;
        }
        if (part->retargeter.bound_generation() != mc_bones->generation) {
            part->retargeter.bind_mc_bones(*mc_bones);
        }
        // A failed retarget can leave partial writes. Commit only a complete palette.
        float candidate[kMaxMcBones][16];
        uint32_t skin_count = 0u;
        bool valid = part->retargeter.compute_skin_palette(*snap, candidate, skin_count) &&
                     skin_count > 0u && skin_count <= kMaxMcBones;
        for (uint32_t i = 0; valid && i < skin_count; ++i)
            for (float v : candidate[i]) valid &= std::isfinite(v);
        if (valid) {
            std::memcpy(part->skin_palette, candidate, skin_count * sizeof(candidate[0]));
            part->last_valid_skin_count = skin_count;
            /* Fire one-shot deep bone dump on the first battle frame (world scale < 0.5)
             * for the body part so we can verify +0x2B0 vs GLB_bind_world & MC_model_pose. */
            static uint32_t s_dumped_battle_gen = 0u;
            const float wx = snap->world_mat[0], wy = snap->world_mat[1], wz = snap->world_mat[2];
            const float wscale = std::sqrt(wx*wx + wy*wy + wz*wz);
            if (wscale > 0.001f && wscale < 0.5f &&
                s_dumped_battle_gen != mc_bones->generation &&
                part->renderer.model().primitives.size() >= 5u) {
                s_dumped_battle_gen = mc_bones->generation;
                part->retargeter.dump_deep_diagnostics(*mc_bones, *snap, part->skin_palette);
            }
        }
    }
    if (snap && part->skin_owner == snap->cplayermodel_ea && part->last_valid_skin_count &&
        (!snap->bone_table_gen || snap->bone_table_gen == part->retargeter.bound_generation())) {
        p.skin_matrices = &part->skin_palette[0][0];
        p.skin_bone_count = part->last_valid_skin_count;
    }
#else
    (void)snap;
    (void)mc_bones;
#endif
    return part->renderer.draw(cmd, p);
}

// Match the centre of the Ventus streaks in output_upscale.hlsl. Sample a
// short, decaying impulse response in guest time, independent of draw count.
static float ventus_bend(uint32_t frame, bool hair) {
    const float t = float(frame - 1u) / 30.0f;
    const float lag = hair ? 0.085f : 0.15f;
    auto gust = [](float time) {
        if (time <= 0.0f) return 0.0f;
        const float fade = (std::min)(time / 0.45f, 1.0f);
        const float g = 0.5f + 0.5f * std::sin(1.62f * time);
        return g * g * g * fade * fade * (3.0f - 2.0f * fade);
    };
    const float pressure = 0.32f * gust(t) + 0.46f * gust(t - lag) + 0.22f * gust(t - 2 * lag);
    return pressure * (0.94f + 0.06f * std::sin(9.0f * t - lag * 10.0f)) * (hair ? -1.0f : 1.0f);
}

bool ModularCharacter::draw(ID3D12GraphicsCommandList *cmd,
                            const CharRenderParams &base_params,
                            const McSelectors &sel,
                            const McDrawSnapshot *snap,
                            const McBoneTable *mc_bones) {
    if (!ready_ || !cmd) return false;

    const ModularPartDef *hair_def   = pick_part(manifest_.hair, sel.hair_style);
    const ModularPartDef *cap_def    = (sel.cap_style > 0 && !manifest_.caps.empty())
        ? pick_part(manifest_.caps, static_cast<int16_t>(sel.cap_style - 1)) : nullptr;
    const ModularPartDef *top_def    = pick_part(manifest_.tops, sel.top_style);
    const ModularPartDef *bottom_def = pick_part(manifest_.bottoms, sel.bottom_style);
    const ModularPartDef *shoes_def  = pick_part(manifest_.shoes, sel.shoes_style);

#ifdef NATIVE_CHAR_PREVIEW_ONLY
    using Icon = CharRenderParams::Icon;
    const auto icon = base_params.icon;
    if (icon != Icon::None) {
        if (icon != Icon::Hair && icon != Icon::Cap) hair_def = nullptr;
        if (icon != Icon::Cap) cap_def = nullptr;
        if (icon != Icon::Top) top_def = nullptr;
        if (icon != Icon::Bottom) bottom_def = nullptr;
        if (icon != Icon::Shoes) shoes_def = nullptr;
    }
#endif
    // Each fitted band is in head bind space, with unchanged Bip01_Head weights.
    ModularPartDef fitted;
    if (cap_def && hair_def && !hair_def->cap_folder.empty()) {
        fitted = *cap_def;
        fitted.glb = fitted_cap(*hair_def, *cap_def);
        cap_def = &fitted;
    }
    /* Combine active garments' body masks to hide covered skin on body/base.glb. */
    uint32_t combined_mask = manifest_.body.body_mask;
    if (top_def)    combined_mask |= top_def->body_mask;
    if (bottom_def) combined_mask |= bottom_def->body_mask;
    if (shoes_def)  combined_mask |= shoes_def->body_mask;

#ifndef NATIVE_CHAR_PREVIEW_ONLY
    if (sel.hair_style != last_logged_hair_ || sel.cap_style != last_logged_cap_ ||
        sel.top_style != last_logged_top_ || sel.bottom_style != last_logged_bottom_ ||
        sel.shoes_style != last_logged_shoes_ || sel.eye_style != last_logged_eye_ ||
        sel.mouth_style != last_logged_mouth_ ||
        sel.hair_color != last_logged_colors_[0] || sel.top_color != last_logged_colors_[1] ||
        sel.bottom_color != last_logged_colors_[2] || sel.shoes_color != last_logged_colors_[3] ||
        sel.cap_color != last_logged_colors_[4] || sel.top_color_sec != last_logged_colors_[5] ||
        sel.bottom_color_sec != last_logged_colors_[6] || sel.shoes_color_sec != last_logged_colors_[7]) {
        last_logged_hair_ = sel.hair_style;
        last_logged_cap_ = sel.cap_style;
        last_logged_top_ = sel.top_style;
        last_logged_bottom_ = sel.bottom_style;
        last_logged_shoes_ = sel.shoes_style;
        last_logged_eye_ = sel.eye_style;
        last_logged_mouth_ = sel.mouth_style;
        last_logged_colors_[0] = sel.hair_color;
        last_logged_colors_[1] = sel.top_color;
        last_logged_colors_[2] = sel.bottom_color;
        last_logged_colors_[3] = sel.shoes_color;
        last_logged_colors_[4] = sel.cap_color;
        last_logged_colors_[5] = sel.top_color_sec;
        last_logged_colors_[6] = sel.bottom_color_sec;
        last_logged_colors_[7] = sel.shoes_color_sec;
        diag_log("[NATIVE_CHAR][MODULAR_SWAP] hair='%s'(c=%d) cap='%s'(c=%d) top='%s'(c=%d) "
                 "bottom='%s'(c=%d) shoes='%s'(c=%d) eye=%d mouth=%d body_mask=0x%02X\n",
                 hair_def ? hair_def->glb.c_str() : "none", sel.hair_color,
                 cap_def ? cap_def->glb.c_str() : "off", sel.cap_color,
                 top_def ? top_def->glb.c_str() : "none", sel.top_color,
                 bottom_def ? bottom_def->glb.c_str() : "none", sel.bottom_color,
                 shoes_def ? shoes_def->glb.c_str() : "none", sel.shoes_color,
                 sel.eye_style, sel.mouth_style, combined_mask);
    }
#endif

    /* Compute shared skin, eye & hair tints so base.glb (including eyebrows), tops and bottoms match. */
    float skin_tint[4] = {1.0f, 1.0f, 1.0f, 0.0f};
    float eye_tint[4]  = {1.0f, 1.0f, 1.0f, 0.0f};
    float hair_tint[4] = {1.0f, 1.0f, 1.0f, 0.0f};
    pick_palette_rgb(manifest_.skin_palettes, sel.skin_color, 0.85f, skin_tint);
    pick_palette_rgb(manifest_.eye_palettes, sel.eye_color, 0.78f, eye_tint);
    pick_palette_rgb(manifest_.hair_palettes, sel.hair_color, 0.90f, hair_tint);

    // tops_v3 have real 3D geometry & straps (no legacy donor jenny_fabric / Collar skin patches).
    const bool jenny = false;
    const auto &wear_pal = manifest_.garment_palettes.empty() ? manifest_.attr_palettes : manifest_.garment_palettes;
    /* 1. Base body (with dynamic body mask, eye/mouth overrides, skin & eye tints, never garment-recolored). */
#ifdef NATIVE_CHAR_PREVIEW_ONLY
    if (icon == Icon::None || icon == Icon::Hair || icon == Icon::Cap || icon == Icon::Mouth)
#endif
    {
        CharRenderParams p = base_params;
#ifdef NATIVE_CHAR_PREVIEW_ONLY
        if (icon == Icon::Hair || icon == Icon::Cap) p.icon = Icon::Head;
#endif
        p.body_mask = combined_mask;
        p.jenny_fabric = jenny;
        p.recolor_tint[3] = 0.0f;
        p.recolor_sec[3] = 0.0f;
        std::memcpy(p.skin_tint, skin_tint, 4 * sizeof(float));
        std::memcpy(p.eye_tint, eye_tint, 4 * sizeof(float));
        std::memcpy(p.hair_tint, hair_tint, 4 * sizeof(float));
        if (!eye_tex_slots_.empty()) {
            const size_t ei = static_cast<size_t>(std::max<int16_t>(0, sel.eye_style)) % eye_tex_slots_.size();
            p.eye_tex_override = eye_tex_slots_[ei];
        }
        if (!mouth_tex_slots_.empty()) {
            const size_t mi = static_cast<size_t>(std::max<int16_t>(0, sel.mouth_style)) % mouth_tex_slots_.size();
            p.mouth_tex_override = mouth_tex_slots_[mi];
        }
        if (!draw_part(cmd, find_part(manifest_.body.glb), p, snap, mc_bones)) return false;
    }

    /* Helper to draw a garment slot with fallback to slot 0, primary (attribute) + secondary (free) recolor, and skin match. */
    auto draw_slot = [&](const ModularPartDef *def,
                         const std::vector<ModularPartDef> &fallback_list,
                         const std::vector<ColorPaletteDef> &primary_pal,
                         int16_t color_idx,
                         int16_t sec_color_idx,
                         bool skip_skin,
                         float depth_bias) {
        if (!def) return;
        CachedPart *part = find_part(def->glb);
        if (!part && !fallback_list.empty()) {
            part = find_part(fallback_list[0].glb);
        }
        if (!part) return;
        CharRenderParams p = base_params;
        p.body_mask = BODY_MASK_NONE;
        p.jenny_fabric = jenny && def == top_def;
        p.femc_skirt = def == bottom_def && manifest_.name == "female_mc_v2" &&
            (def->glb == "bottoms/bottom_00.glb" || def->glb == "bottoms/bottom_01_qun.glb" ||
             def->glb == "bottoms/bottom_02.glb" || def->glb == "bottoms/bottom_03.glb" ||
             def->glb == "bottoms/bottom_05.glb");
        if (p.ventus_frame && manifest_.name == "female_mc_v2" && (p.femc_skirt || def == hair_def))
            p.wind_bend = external_shader_
                ? static_cast<float>(p.ventus_frame) * (def == hair_def ? -1.0f : 1.0f)
                : ventus_bend(p.ventus_frame, def == hair_def);
        p.panel_height = def->panel_height;
        p.panel_style = def->panel_style;
        if (p.panel_height > 0) p.outline_width *= 0.48f;
        if (p.jenny_fabric) p.enable_outline = false;
        p.skip_skin_primitives = skip_skin;
        p.depth_bias = depth_bias;
        std::memcpy(p.skin_tint, skin_tint, 4 * sizeof(float));
        p.eye_tint[3] = 0.0f;
        if (def->allow_recolor) {
            pick_palette_rgb(primary_pal, color_idx, def->recolor_strength, p.recolor_tint);
            if (sec_color_idx >= 0) {
                pick_palette_rgb(wear_pal, sec_color_idx, def->recolor_strength, p.recolor_sec);
            } else {
                p.recolor_sec[3] = 0.0f;
            }
        } else {
            p.recolor_tint[3] = 0.0f;
            p.recolor_sec[3] = 0.0f;
        }
#ifdef NATIVE_CHAR_PREVIEW_ONLY
        if (icon == Icon::Cap && def == hair_def) {
            p.recolor_tint[0] = 0.69f;
            p.recolor_tint[1] = 0.73f;
            p.recolor_tint[2] = 0.82f;
            p.recolor_tint[3] = 1.0f;
        }
#endif
        draw_part(cmd, part, p, snap, mc_bones);
    };

    draw_slot(hair_def,   manifest_.hair,    manifest_.hair_palettes, sel.hair_color,   -1,                   false, 0.0f);
    draw_slot(cap_def,    manifest_.caps,    manifest_.attr_palettes, sel.cap_color,    -1,                   false, 0.0f);
    draw_slot(top_def,    manifest_.tops,    manifest_.attr_palettes, sel.top_color,    sel.top_color_sec,    true,  0.0f);
    draw_slot(bottom_def, manifest_.bottoms, manifest_.attr_palettes, sel.bottom_color, sel.bottom_color_sec, false, 0.0f);
    draw_slot(shoes_def,  manifest_.shoes,   manifest_.attr_palettes, sel.shoes_color,  sel.shoes_color_sec,  false,  0.0f);
    return true;
}

} // namespace bakugan::native_char

#endif
