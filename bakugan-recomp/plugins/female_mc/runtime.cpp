#include "femc_abi.h"
#include "modular_character.h"
#include "editor_icons.h"
#include <cstdarg>

namespace bakugan::native_char {

void diag_log(const char *fmt, ...) {
    va_list args;
    va_start(args, fmt);
    std::vfprintf(stderr, fmt, args);
    va_end(args);
}

namespace {
struct Runtime {
    ModularCharacter model;

    bool draw(ID3D12GraphicsCommandList *cmd, const FemcFrame &frame) {
        // The host can submit multiple passes per flip. Evaluate animation once per flip,
        // before retargeting the same pose to every selected part.
        return model.draw(cmd, *frame.render, *frame.selectors, frame.pose, frame.bones);
    }
};

void *create(const char *manifest) noexcept {
    try {
        auto state = std::make_unique<Runtime>();
        state->model.preload(manifest);
        return state.release();
    } catch (...) { return nullptr; }
}

bool start(void *state, ID3D12Device *device, ID3D12CommandQueue *queue) noexcept {
    try {
        static_cast<Runtime *>(state)->model.start_gpu(device, queue);
        return true;
    } catch (...) { return false; }
}

bool draw(void *state, ID3D12GraphicsCommandList *cmd, const FemcFrame *frame) noexcept {
    try { return static_cast<Runtime *>(state)->draw(cmd, *frame); }
    catch (...) { return false; }
}

const FemcApi api{
    1, sizeof(FemcApi), sizeof(CharRenderParams), sizeof(McSelectors),
    sizeof(McDrawSnapshot), sizeof(McBoneTable), sizeof(FemcFrame),
    create, start,
    [](void *s, bool wait) { return static_cast<Runtime *>(s)->model.poll_ready(wait); },
    [](void *s) { return static_cast<Runtime *>(s)->model.body_height(); },
    [](void *s) { return static_cast<Runtime *>(s)->model.auto_game_scale(); },
    draw, editor_icons,
    [](void *s) { delete static_cast<Runtime *>(s); }
};
} // namespace

extern "C" __declspec(dllexport) const FemcApi *BakuganFemC_GetApi() noexcept {
    return &api;
}

} // namespace bakugan::native_char
