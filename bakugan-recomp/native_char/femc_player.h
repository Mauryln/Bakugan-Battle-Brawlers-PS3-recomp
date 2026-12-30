#pragma once

#include "modular_character.h"
#include "femc_abi.h"
#include "editor_icons.h"
#include "../mod_catalog.h"
#include "../femc_shader.h"
#include <windows.h>

namespace bakugan::native_char {

class FemcPlayer {
    ModularCharacter builtin_;
    HMODULE module_ = nullptr;
    const FemcApi *api_ = nullptr;
    void *state_ = nullptr;
    std::string path_;

    void unload() {
        if (state_) api_->destroy(state_); // Joins both loaders before DLL detach.
        state_ = nullptr;
        api_ = nullptr;
        if (module_) FreeLibrary(module_);
        module_ = nullptr;
    }

    bool load(const std::filesystem::path &dll) {
        if (!mods::femc_native_abi(dll)) return false;
        module_ = LoadLibraryExW(dll.c_str(), nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
        if (!module_) return false;
        auto entry = reinterpret_cast<FemcEntry>(GetProcAddress(module_, "BakuganFemC_GetApi"));
        api_ = entry ? entry() : nullptr;
        if (!api_ || api_->version != 1 || api_->size != sizeof(FemcApi) ||
            api_->render_size != sizeof(CharRenderParams) || api_->selectors_size != sizeof(McSelectors) ||
            api_->pose_size != sizeof(McDrawSnapshot) || api_->bones_size != sizeof(McBoneTable) ||
            api_->frame_size != sizeof(FemcFrame) || !api_->create || !api_->start || !api_->ready ||
            !api_->height || !api_->scale || !api_->draw || !api_->icons || !api_->destroy) return false;
        state_ = api_->create(path_.c_str());
        return state_ != nullptr;
    }

public:
    ~FemcPlayer() { shutdown(); }

    void preload(const std::string &path, bool allow_native = false) {
        if (!path_.empty()) return;
        path_ = path;
        const auto root = std::filesystem::absolute(path).parent_path();
        if (allow_native) {
            const auto json = mods::detail::read_small_file(root / "mod.json", 8192);
            auto field = [&](const char *key) { return mods::detail::extract_json_string_simple(json, key); };
            if (field("kind") == "femc_native" && field("id") == "female_mc" &&
                field("region") == "BLES00758" && field("min_port_version") == mods::female_mc_port) {
                if (load(root / "BakuganFemC.dll")) {
                    std::fprintf(stderr, "[FemC] native ABI 1 loaded\n");
                    return;
                }
                unload();
                std::fprintf(stderr, "[FemC] incompatible runtime, using built-in renderer\n");
            }
        }
        builtin_.preload(path);
    }

    void start_gpu(ID3D12Device *dev, ID3D12CommandQueue *queue) {
        if (state_) {
            if (api_->start(state_, dev, queue)) return;
            unload();
            builtin_.preload(path_);
        }
        builtin_.start_gpu(dev, queue);
    }

    bool poll_ready(bool wait = false) {
        return state_ ? api_->ready(state_, wait) : builtin_.poll_ready(wait);
    }
    float body_height() { return state_ ? api_->height(state_) : builtin_.body_height(); }
    float auto_game_scale() { return state_ ? api_->scale(state_) : builtin_.auto_game_scale(); }

    const uint8_t *icons(uint64_t hash, uint32_t side, const uint8_t *src,
                         const void *layout, DecodeEditor decode) {
        return (state_ ? api_->icons : editor_icons)(hash, side, src, layout, decode);
    }

    bool draw(ID3D12GraphicsCommandList *cmd, const CharRenderParams &p, const McSelectors &sel,
              const McDrawSnapshot *pose = nullptr, const McBoneTable *bones = nullptr,
              uint32_t flip = 0, uint32_t arena = 0) {
        if (!state_) return builtin_.draw(cmd, p, sel, pose, bones);
        const FemcFrame frame{&p, &sel, pose, bones, flip, arena};
        return api_->draw(state_, cmd, &frame);
    }

    void shutdown() {
        unload();
        builtin_.shutdown();
        path_.clear();
    }
};

} // namespace bakugan::native_char
