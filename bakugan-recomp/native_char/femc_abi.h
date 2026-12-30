#pragma once

#include "d3d12_char_renderer.h"
#include "mc_bridge.h"
#include <type_traits>

namespace bakugan::native_char {

// Windows x64 ABI 1. Freeze the layouts below. All draw inputs are borrowed
// until draw returns. Only the DLL creates, modifies and destroys its state.
struct FemcFrame {
    const CharRenderParams *render;
    const McSelectors *selectors;
    const McDrawSnapshot *pose;
    const McBoneTable *bones;
    uint32_t flip;
    uint32_t arena;
};

struct FemcApi {
    uint32_t version, size, render_size, selectors_size, pose_size, bones_size, frame_size;
    void *(*create)(const char *manifest);
    bool (*start)(void *, ID3D12Device *, ID3D12CommandQueue *);
    bool (*ready)(void *, bool wait);
    float (*height)(void *);
    float (*scale)(void *);
    bool (*draw)(void *, ID3D12GraphicsCommandList *, const FemcFrame *);
    const uint8_t *(*icons)(uint64_t, uint32_t, const uint8_t *, const void *,
                            void (*)(uint8_t *, const uint8_t *, uint32_t, const void *));
    void (*destroy)(void *);
};

using FemcEntry = const FemcApi *(*)();
static_assert(std::is_trivially_copyable_v<CharRenderParams> &&
              std::is_trivially_copyable_v<McDrawSnapshot> &&
              std::is_trivially_copyable_v<McBoneTable> &&
              std::is_trivially_copyable_v<McSelectors>);

} // namespace bakugan::native_char
