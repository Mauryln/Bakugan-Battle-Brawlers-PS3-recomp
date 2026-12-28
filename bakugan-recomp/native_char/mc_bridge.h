#pragma once

#include <cstdint>

struct ppu_context;

namespace bakugan::native_char {

/* Diagnostic modes controlled by NATIVE_CHAR env var (default 0):
 *   0 = Original rendering (subsystem completely inactive)
 *   1 = Hito 2A: MC semantic identification + FIFO/RSX/D3D12 diagnostics only
 *   2 = Hito 2B: Original MC + procedural 3D probe geometry (cube, XYZ axes, feet)
 *   3 = Hito 2C: Selective visual suppression of MC + procedural 3D probe geometry
 *   4 = Hito 1/4: Original MC + animated GLB beside MC
 *   5 = Hito 5/6: Full animated GLB replacement + toon + outline + shadow
 *   6 = Hito 7A: Modular female_mc driven by live CPlayerModel selectors + masks + recolor */
int mode();

struct McSelectors {
    int16_t skin_color = 0;       /* slot 1  (0..4) */
    int16_t hair_style = 0;       /* slot 2  (0..7) */
    int16_t hair_color = 0;       /* slot 3  (0..5) */
    int16_t eye_style = 0;        /* slot 4  (0..3) */
    int16_t eye_color = 0;        /* slot 5  (0..5) */
    int16_t mouth_style = 0;      /* slot 6  (0..1) */
    int16_t face_style = 0;       /* slot 7  (0..4) */
    int16_t glasses_style = 0;    /* slot 8  (0=off, 1..4) */
    int16_t cap_style = 0;        /* slot 11 (0=off, 1..5) */
    int16_t cap_color = 0;        /* slot 12 (0..5) */
    int16_t top_style = 0;        /* slot 13 (0..5) */
    int16_t top_color = 0;        /* slot 15, top_e attribute */
    int16_t top_color_sec = 0;    /* slot 14, free top_b */
    int16_t bottom_style = 0;     /* slot 16 (0..5) */
    int16_t bottom_color = 0;     /* slot 18, bottom_e attribute */
    int16_t bottom_color_sec = 0; /* slot 17, free bottom_b */
    int16_t shoes_style = 0;      /* slot 19 (0..5) */
    int16_t shoes_color = 0;      /* shared lower-body attribute */
    int16_t shoes_color_sec = 0;  /* slot 20, free shoes */
    int16_t gloves_style = 0;     /* slot 21 (0=off, 1..5) */
};

inline McSelectors decode_mc_selectors(const int16_t raw[24]) {
    McSelectors s{};
    s.skin_color       = raw[1];
    s.hair_style       = raw[2];
    s.hair_color       = raw[3];
    s.eye_style        = raw[4];
    s.eye_color        = raw[5];
    s.mouth_style      = raw[6];
    s.face_style       = raw[7];
    s.glasses_style    = raw[8];
    s.cap_style        = raw[11];
    s.cap_color        = raw[12];
    s.top_style        = raw[13];
    // CPlayerModel's _e banks hold the attribute. The separate _b
    // banks use the creator's free palette, in a different color order.
    s.top_color        = raw[15];
    s.top_color_sec    = raw[14];
    s.bottom_style     = raw[16];
    s.bottom_color     = raw[18];
    s.bottom_color_sec = raw[17];
    s.shoes_style      = raw[19];
    s.shoes_color      = s.bottom_color;
    s.shoes_color_sec  = raw[20];
    s.gloves_style     = raw[21];
    return s;
}

enum PassKind : uint8_t {
    PASS_NONE   = 0,
    PASS_OPAQUE = 1,
    PASS_BLEND  = 2,
    PASS_SHADOW = 3,
};

constexpr uint32_t kMaxMcBones = 128u;
constexpr uint32_t kMaxBoneNameLen = 36u;

struct McBoneTable {
    uint32_t base_cmodel_ea = 0;
    uint32_t pa_model_ea = 0;
    uint32_t generation = 0;
    uint32_t count = 0;
    uint32_t node_ea[kMaxMcBones]{};
    char     names[kMaxMcBones][kMaxBoneNameLen]{};
    uint8_t  has_inv_bind[kMaxMcBones]{};
    float    inv_bind[kMaxMcBones][16]{}; /* pa::CTransform + 0x2B0 (cached once) */
};

struct McDrawSnapshot {
    uint32_t seq;
    uint32_t cplayermodel_ea;
    uint32_t pa_model_ea;
    int16_t  slot;
    uint8_t  pass_kind;
    uint8_t  is_shadow;
    uint8_t  world_valid;
    uint8_t  bones_valid;
    uint16_t bone_count;
    uint32_t bone_table_gen;
    float    world_mat[16]; /* 4x4 row-vector World matrix from root_node + 0x180 */
    float    bone_world[kMaxMcBones][16]; /* Evaluated pa::CTransform + 0x180 matrices */
    int16_t  selectors[24];
};

/* Fetch the cached bone-name table for the current base_cmodel.
 * Returns true if a valid table with matching generation is available. */
bool get_mc_bone_table(uint32_t expected_gen, McBoneTable &out);

/* Install PPU hooks for CPlayerModel lifecycle and CModelRender* draws.
 * Safe no-op when mode() == 0. */
void install_ppu_hooks();

/* Notify tracker after CPlayerModel base construction (0x5A0F8). */
void notify_player_model_updated(uint32_t model_ea);

/* Retrieve a snapshot by its 16-bit ID embedded in native_char_tag.
 * Returns true if the slot still matches `snapshot_id` and is valid. */
bool read_snapshot(uint32_t native_char_tag, McDrawSnapshot &out);

/* Progressive diagnostics (Stages 1-4) and dedicated flushed log writer. */
inline constexpr uint32_t kSnapshotRingSize = 256u;
struct PipelineStats {
    uint64_t load_calls;
    uint64_t integrate_calls;
    uint64_t tracked_mc_models;
    uint64_t tracked_pa_models;
    uint64_t render_calls_total;
    uint64_t render_calls_mc;
    uint64_t markers_emitted;
    uint64_t markers_skipped;
    uint64_t rsx_begin_seen;
    uint64_t rsx_end_seen;
};
PipelineStats get_pipeline_stats();
uint32_t take_skipped_visual_owner();
bool is_tracked_mc(uint32_t owner);
void diag_log(const char *fmt, ...);

/* Decode helpers for native_char_tag = (pass_kind << 16) | snapshot_id. */
inline uint8_t tag_pass_kind(uint32_t tag) {
    return static_cast<uint8_t>((tag >> 16) & 0x7Fu);
}

inline uint16_t tag_snapshot_id(uint32_t tag) {
    return static_cast<uint16_t>(tag & 0xFFFFu);
}

} // namespace bakugan::native_char
