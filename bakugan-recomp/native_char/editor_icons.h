#pragma once

#include "load_profile.h"
#include <atomic>
#include <unordered_map>
#include <mutex>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <vector>
#include <string>

namespace bakugan::native_char {

using DecodeEditor = void (*)(uint8_t *, const uint8_t *, uint32_t, const void *);

using IconPixels = std::vector<uint8_t>;
inline std::unordered_map<std::string, IconPixels> editor_pixels;
inline std::atomic<bool> icons_ready{false};

IconPixels read_editor_icon(const std::filesystem::path &root, const char *file);

inline void preload_editor_icons(const std::filesystem::path &root) {
    static std::once_flag loaded;
    std::call_once(loaded, [&] {
        auto load = [&](const char *kind, int count) {
            for (int i = 0; i < count; ++i) {
                char file[32];
                std::snprintf(file, sizeof(file), "%s_%02d.png", kind, i);
                editor_pixels.emplace(file, read_editor_icon(root, file));
            }
        };
        LoadProfile timer;
        load("top", 6);
        load("bottom", 6);
        load("shoes", 6);
        load("cap", 5);
        timer.mark("clothes_png");
        load("hair", 8);
        load("mouth", 2);
        timer.mark("head_png");
        icons_ready.store(true, std::memory_order_release);
    });
}

// edit2.dat UV records at 0x5aa0 (y0,x0,y1,x1). The last hair row
// runs right to left, and the sixth clothing row is shifted four pixels.
inline const uint8_t *editor_icons(uint64_t hash, uint32_t side, const uint8_t *src,
                                   const void *layout, DecodeEditor decode) {
    const bool head = side == 512 && hash == 0x91b358dc55e22648ULL; // edit2_256.gtf
    if (!head && !(side == 1024 && hash == 0xe91932e2ef2c0ab4ULL)) return nullptr; // edit_icon_256.gtf

    if (!icons_ready.load(std::memory_order_acquire)) return nullptr;
    using Pixels = std::vector<uint8_t>;
    auto compose = [&]() -> Pixels {
        Pixels atlas(side * side * 4);
        decode(atlas.data(), src, side, layout);
        auto paste = [&](const char *kind, int index, int x, int y) {
            char file[32];
            std::snprintf(file, sizeof(file), "%s_%02d.png", kind, index);
            const auto it = editor_pixels.find(file);
            if (it == editor_pixels.end() || it->second.empty()) return false;
            const auto *rgba = it->second.data();
            constexpr int w = 117, h = 93;
            for (int row = 0; row < h; ++row)
                std::memcpy(atlas.data() + ((y + row) * side + x) * 4, rgba + row * w * 4, w * 4);
            return true;
        };
        if (head) {
            constexpr int hair[][2] = {{1,1}, {1,113}, {1,218}, {1,318}, {1,418}, {394,418}, {271,418}, {148,418}};
            for (int i = 0; i < 8; ++i)
                if (!paste("hair", i, hair[i][0], hair[i][1])) return {};
            if (!paste("mouth", 0, 119, 1) || !paste("mouth", 1, 119, 101)) return {};
        } else {
            constexpr int rows[] = {1, 106, 210, 315, 419, 525};
            for (int i = 0; i < 6; ++i) {
                const int dx = i == 5 ? 4 : 0;
                if (!paste("top", i, 140 + dx, rows[i]) || !paste("bottom", i, 268 + dx, rows[i]) ||
                    !paste("shoes", i, 1 + dx, rows[i]) || (i < 5 && !paste("cap", i, 521, rows[i]))) return {};
            }
        }
        return atlas;
    };
    // Static initialization serializes the first upload and preserves the pointer for cache misses.
    auto load = [&]() {
        Pixels result = compose();
        std::fprintf(stderr, "[NATIVE_CHAR] editor %u: %s\n", side,
                     result.empty() ? "invalid or missing icons, keeping original" : "female icons loaded");
        return result;
    };
    if (head) {
        static const Pixels face = load();
        return face.empty() ? nullptr : face.data();
    }
    static const Pixels clothes = load();
    return clothes.empty() ? nullptr : clothes.data();
}

} // namespace bakugan::native_char
