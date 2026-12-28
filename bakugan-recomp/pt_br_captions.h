#pragma once

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace bakugan::ptbr {

inline bool is_lang_ptbr() {
    const char *lang = std::getenv("PS3_LANG");
    if (!lang || !*lang)
        return false;
    const char *want = "pt-br";
    for (const char *a = lang, *b = want; ; ++a, ++b) {
        const unsigned char ca = static_cast<unsigned char>(*a);
        const unsigned char cb = static_cast<unsigned char>(*b);
        const unsigned char la = (ca >= 'A' && ca <= 'Z') ? ca + ('a' - 'A') : ca;
        const unsigned char lb = (cb >= 'A' && cb <= 'Z') ? cb + ('a' - 'A') : cb;
        if (la != lb)
            return false;
        if (!la)
            return true;
    }
}

inline bool trace_enabled() {
    const char *value = std::getenv("BAKUGAN_PT_BR_TRACE");
    if (!value || !*value)
        return false;
    return !(std::strcmp(value, "0") == 0 || std::strcmp(value, "false") == 0);
}

inline uint64_t steady_ms() {
    using namespace std::chrono;
    return static_cast<uint64_t>(
        duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count());
}

struct Glyph {
    uint8_t advance = 0;
    bool present = false;
    std::array<uint8_t, 1024> alpha{};
};

struct SceneCue {
    double start = 0.0;
    double end = 0.0;
    uint32_t text_off = 0;
    uint32_t text_len = 0;
    uint32_t source_id = 0;
};

struct SceneRecord {
    uint32_t id = 0;
    uint32_t first_cue = 0;
    uint32_t cue_count = 0;
    uint32_t script_off = 0;
    uint32_t script_size = 0;
    uint32_t script_name_off = 0;
    uint32_t script_name_len = 0;
};

struct ScriptRange {
    uint32_t off = 0;
    uint32_t size = 0;
    uint32_t scene_id = 0;
    std::string name;
};
struct VoiceCue {
    double start = 0.0;
    double end = 0.0;
    uint32_t text_off = 0;
    uint32_t text_len = 0;
};

struct VoiceEntry {
    uint32_t tag_off = 0;
    uint32_t tag_len = 0;
    uint32_t speaker_off = 0;
    uint32_t speaker_len = 0;
    uint32_t first_cue = 0;
    uint32_t cue_count = 0;
    uint32_t first_alias = 0;
    uint32_t alias_count = 0;
    double duration = 0.0;
    uint32_t flags = 0;
};

struct VoiceAliasRef {
    uint32_t off = 0;
    uint32_t len = 0;
};

struct VoiceRange {
    uint64_t arc_off = 0;
    uint64_t size = 0;
    std::string alias;
};

enum class CaptionPlacement : uint8_t {
    Normal = 0,
    Selection = 1,
    BelowBanner = 2,
    AboveTips = 3,
    WinGap = 4,
};

struct CaptionView {
    std::string text;
    CaptionPlacement placement = CaptionPlacement::Normal;
    bool from_scene = false;
};

struct CaptionBitmap {
    int width = 0;
    int height = 0;
    std::vector<uint8_t> bgra;
};

struct RenderStats {
    uint32_t missing_glyphs = 0;
    uint32_t drawn_glyphs = 0;
    uint32_t opaque_pixels = 0;
    uint32_t outline_pixels = 0;
};

struct CaptionData {
    std::vector<SceneRecord> scenes;
    std::vector<SceneCue> cues;
    std::vector<char> text;
    std::array<Glyph, 256> glyphs{};
    std::vector<ScriptRange> scripts;
    std::vector<char> voice_strings;
    std::vector<VoiceEntry> voices;
    std::vector<VoiceCue> voice_cues;
    std::vector<VoiceAliasRef> voice_aliases;
    std::vector<std::pair<std::string, uint32_t>> voice_alias_index;
    std::vector<std::pair<std::string, uint32_t>> voice_tag_index;
    std::vector<VoiceRange> voice_ranges;

    static uint32_t u32le(const char *p) {
        return uint32_t(static_cast<unsigned char>(p[0])) |
               (uint32_t(static_cast<unsigned char>(p[1])) << 8) |
               (uint32_t(static_cast<unsigned char>(p[2])) << 16) |
               (uint32_t(static_cast<unsigned char>(p[3])) << 24);
    }
    static uint16_t u16be(const char *p) {
        return uint16_t((uint16_t(static_cast<unsigned char>(p[0])) << 8) |
                        static_cast<unsigned char>(p[1]));
    }
    static uint32_t u32be(const char *p) {
        return (uint32_t(static_cast<unsigned char>(p[0])) << 24) |
               (uint32_t(static_cast<unsigned char>(p[1])) << 16) |
               (uint32_t(static_cast<unsigned char>(p[2])) << 8) |
               static_cast<unsigned char>(p[3]);
    }
    static double f64le(const char *p) {
        uint64_t bits = 0;
        for (int i = 0; i < 8; ++i)
            bits |= uint64_t(static_cast<unsigned char>(p[i])) << (8 * i);
        double value = 0.0;
        std::memcpy(&value, &bits, sizeof(value));
        return value;
    }

    void clear() {
        scenes.clear();
        cues.clear();
        text.clear();
        scripts.clear();
        voice_strings.clear();
        voices.clear();
        voice_cues.clear();
        voice_aliases.clear();
        voice_alias_index.clear();
        voice_tag_index.clear();
        voice_ranges.clear();
        for (auto &glyph : glyphs)
            glyph = Glyph{};
    }

    static bool read_file(const std::filesystem::path &path,
                          std::vector<char> &out, std::string &error) {
        std::ifstream in(path, std::ios::binary | std::ios::ate);
        if (!in) {
            error = "falta " + path.string();
            return false;
        }
        const auto size = in.tellg();
        if (size < 0) {
            error = "tamaño inválido en " + path.string();
            return false;
        }
        out.resize(static_cast<size_t>(size));
        in.seekg(0, std::ios::beg);
        if (!out.empty() &&
            !in.read(out.data(), static_cast<std::streamsize>(out.size()))) {
            error = "lectura fallida en " + path.string();
            return false;
        }
        return true;
    }

    bool load_scenes(const std::filesystem::path &path, std::string &error) {
        std::vector<char> blob;
        if (!read_file(path, blob, error))
            return false;
        if (blob.size() < 24 || std::memcmp(blob.data(), "PTBRSC1\0", 8) != 0 ||
            u32le(blob.data() + 8) != 1) {
            error = "cabecera de escenas inválida";
            return false;
        }
        const uint32_t scene_count = u32le(blob.data() + 12);
        const uint32_t cue_count = u32le(blob.data() + 16);
        const uint32_t string_size = u32le(blob.data() + 20);
        if (scene_count == 0 || scene_count > 1024u || cue_count > 16384u ||
            string_size > 4u * 1024u * 1024u) {
            error = "conteos de escenas fuera de rango";
            return false;
        }
        const uint64_t needed = 24ull + uint64_t(scene_count) * 32ull +
                                uint64_t(cue_count) * 32ull + string_size;
        if (needed != blob.size()) {
            error = "tamaño de escenas inconsistente";
            return false;
        }
        const char *cursor = blob.data() + 24;
        scenes.clear();
        scenes.reserve(scene_count);
        for (uint32_t i = 0; i < scene_count; ++i) {
            SceneRecord record;
            record.id = u32le(cursor + 0);
            record.first_cue = u32le(cursor + 4);
            record.cue_count = u32le(cursor + 8);
            record.script_off = u32le(cursor + 12);
            record.script_size = u32le(cursor + 16);
            record.script_name_off = u32le(cursor + 20);
            record.script_name_len = u32le(cursor + 24);
            cursor += 32;
            scenes.push_back(record);
        }
        cues.clear();
        cues.reserve(cue_count);
        for (uint32_t i = 0; i < cue_count; ++i) {
            SceneCue cue;
            cue.start = f64le(cursor + 0);
            cue.end = f64le(cursor + 8);
            cue.text_off = u32le(cursor + 16);
            cue.text_len = u32le(cursor + 20);
            cue.source_id = u32le(cursor + 24);
            cursor += 32;
            if (!std::isfinite(cue.start) || !std::isfinite(cue.end) ||
                cue.start < 0.0 || cue.start >= cue.end || cue.end >= 600.0 ||
                uint64_t(cue.text_off) + cue.text_len > string_size) {
                error = "cue inválido en escenas";
                return false;
            }
            cues.push_back(cue);
        }
        text.assign(cursor, cursor + string_size);
        std::sort(scenes.begin(), scenes.end(),
                  [](const SceneRecord &a, const SceneRecord &b) { return a.id < b.id; });
        for (size_t i = 0; i < scenes.size(); ++i) {
            const SceneRecord &scene = scenes[i];
            if (i && scenes[i - 1].id == scene.id) {
                error = "escena duplicada";
                return false;
            }
            if (uint64_t(scene.first_cue) + scene.cue_count > cues.size()) {
                error = "cues fuera de rango";
                return false;
            }
            if (scene.script_name_len &&
                uint64_t(scene.script_name_off) + scene.script_name_len > string_size) {
                error = "nombre de script fuera de rango";
                return false;
            }
        }
        scripts.clear();
        for (const SceneRecord &scene : scenes) {
            if (!scene.script_off || !scene.script_size)
                continue;
            ScriptRange range;
            range.off = scene.script_off;
            range.size = scene.script_size;
            range.scene_id = scene.id;
            range.name.assign(text.data() + scene.script_name_off, scene.script_name_len);
            scripts.push_back(std::move(range));
        }
        std::sort(scripts.begin(), scripts.end(),
                  [](const ScriptRange &a, const ScriptRange &b) { return a.off < b.off; });
        for (size_t i = 1; i < scripts.size(); ++i) {
            if (uint64_t(scripts[i - 1].off) + scripts[i - 1].size > scripts[i].off) {
                error = "rangos de script solapados";
                return false;
            }
        }
        return true;
    }

    std::string_view voice_string(uint32_t off, uint32_t len) const {
        if (uint64_t(off) + len > voice_strings.size())
            return {};
        return std::string_view(voice_strings.data() + off, len);
    }

    bool load_voices(const std::filesystem::path &path, std::string &error) {
        std::vector<char> blob;
        if (!read_file(path, blob, error))
            return false;
        if (blob.size() < 28 || std::memcmp(blob.data(), "PTBRVC1\0", 8) != 0 ||
            u32le(blob.data() + 8) != 1) {
            error = "cabecera de voces invalida";
            return false;
        }
        const uint32_t entry_count = u32le(blob.data() + 12);
        const uint32_t cue_count = u32le(blob.data() + 16);
        const uint32_t alias_count = u32le(blob.data() + 20);
        const uint32_t string_size = u32le(blob.data() + 24);
        if (entry_count > 4096u || cue_count > 16384u || alias_count > 8192u ||
            string_size > 4u * 1024u * 1024u) {
            error = "conteos de voces fuera de rango";
            return false;
        }
        const uint64_t expected = 28ull + uint64_t(entry_count) * 48ull +
                                  uint64_t(cue_count) * 32ull +
                                  uint64_t(alias_count) * 8ull + string_size;
        if (expected != blob.size()) {
            error = "tamano de voces inconsistente";
            return false;
        }
        std::vector<char> strings(blob.begin() + 28 + entry_count * 48 +
                                           cue_count * 32 + alias_count * 8,
                                  blob.end());
        if (strings.size() != string_size) {
            error = "strings de voces inconsistentes";
            return false;
        }
        const char *cursor = blob.data() + 28;
        std::vector<VoiceEntry> parsed_entries;
        parsed_entries.reserve(entry_count);
        for (uint32_t i = 0; i < entry_count; ++i) {
            VoiceEntry e;
            e.tag_off = u32le(cursor + 0);
            e.tag_len = u32le(cursor + 4);
            e.speaker_off = u32le(cursor + 8);
            e.speaker_len = u32le(cursor + 12);
            e.first_cue = u32le(cursor + 16);
            e.cue_count = u32le(cursor + 20);
            e.first_alias = u32le(cursor + 24);
            e.alias_count = u32le(cursor + 28);
            e.duration = f64le(cursor + 32);
            e.flags = u32le(cursor + 40);
            cursor += 48;
            if (uint64_t(e.tag_off) + e.tag_len > string_size ||
                uint64_t(e.speaker_off) + e.speaker_len > string_size ||
                uint64_t(e.first_cue) + e.cue_count > cue_count ||
                uint64_t(e.first_alias) + e.alias_count > alias_count ||
                !std::isfinite(e.duration) || e.duration <= 0.0 || e.duration >= 600.0 ||
                !e.cue_count || !e.alias_count) {
                error = "entrada de voz invalida";
                return false;
            }
            parsed_entries.push_back(e);
        }
        std::vector<VoiceCue> parsed_cues;
        parsed_cues.reserve(cue_count);
        for (uint32_t i = 0; i < cue_count; ++i) {
            VoiceCue cue;
            cue.start = f64le(cursor + 0);
            cue.end = f64le(cursor + 8);
            cue.text_off = u32le(cursor + 16);
            cue.text_len = u32le(cursor + 20);
            cursor += 32;
            if (!std::isfinite(cue.start) || !std::isfinite(cue.end) ||
                cue.start < 0.0 || cue.start >= cue.end || cue.end >= 600.0 ||
                uint64_t(cue.text_off) + cue.text_len > string_size) {
                error = "cue de voz invalido";
                return false;
            }
            parsed_cues.push_back(cue);
        }
        std::vector<VoiceAliasRef> parsed_aliases;
        parsed_aliases.reserve(alias_count);
        for (uint32_t i = 0; i < alias_count; ++i) {
            VoiceAliasRef a;
            a.off = u32le(cursor + 0);
            a.len = u32le(cursor + 4);
            cursor += 8;
            if (uint64_t(a.off) + a.len > string_size || !a.len) {
                error = "alias de voz invalido";
                return false;
            }
            parsed_aliases.push_back(a);
        }
        std::vector<std::pair<std::string, uint32_t>> alias_index;
        std::vector<std::pair<std::string, uint32_t>> tag_index;
        auto view = [&](uint32_t off, uint32_t len) {
            return std::string(strings.data() + off, len);
        };
        for (uint32_t i = 0; i < parsed_entries.size(); ++i) {
            const VoiceEntry &e = parsed_entries[i];
            const std::string tag = view(e.tag_off, e.tag_len);
            std::string upper = tag;
            for (char &c : upper)
                if (c >= 'a' && c <= 'z') c = char(c - 'a' + 'A');
            tag_index.emplace_back(std::move(upper), i);
            for (uint32_t j = 0; j < e.alias_count; ++j) {
                const VoiceAliasRef &a = parsed_aliases[e.first_alias + j];
                std::string alias = view(a.off, a.len);
                for (char &c : alias)
                    if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');
                alias_index.emplace_back(std::move(alias), i);
            }
        }
        std::sort(alias_index.begin(), alias_index.end(),
                  [](const auto &a, const auto &b) { return a.first < b.first; });
        std::sort(tag_index.begin(), tag_index.end(),
                  [](const auto &a, const auto &b) { return a.first < b.first; });
        voice_strings = std::move(strings);
        voices = std::move(parsed_entries);
        voice_cues = std::move(parsed_cues);
        voice_aliases = std::move(parsed_aliases);
        voice_alias_index = std::move(alias_index);
        voice_tag_index = std::move(tag_index);
        return true;
    }

    void load_gv_ranges(const std::filesystem::path &vfs_root) {
        voice_ranges.clear();
        if (vfs_root.empty() || voices.empty())
            return;
        std::error_code ec;
        const std::array<std::filesystem::path, 3> bins = {
            vfs_root / "PS3_GAME" / "USRDIR" / "D00.BIN",
            vfs_root / "USRDIR" / "D00.BIN",
            vfs_root / "D00.BIN",
        };
        std::filesystem::path bin_path;
        for (const auto &candidate : bins) {
            if (std::filesystem::is_regular_file(candidate, ec)) {
                bin_path = candidate;
                break;
            }
        }
        if (bin_path.empty())
            return;
        std::filesystem::path arc_path = bin_path;
        arc_path.replace_filename("D00.ARC");
        if (!std::filesystem::is_regular_file(arc_path, ec))
            return;
        std::vector<char> paa;
        std::string pa_error;
        if (!read_file(bin_path, paa, pa_error))
            return;
        if (paa.size() < 0x24u || std::memcmp(paa.data(), "PAA\0", 4) != 0)
            return;
        const uint32_t count = u32be(paa.data() + 8);
        const uint32_t table_off = u32be(paa.data() + 12);
        const uint32_t dir_off = u32be(paa.data() + 16);
        if (!count || uint64_t(table_off) + uint64_t(count) * 16u > paa.size() ||
            uint64_t(dir_off) + uint64_t(count) * 4u > paa.size())
            return;
        std::ifstream arc(arc_path, std::ios::binary);
        if (!arc)
            return;
        auto read_at = [&](uint64_t off, void *dst, size_t n) {
            return arc && arc.seekg(static_cast<std::streamoff>(off), std::ios::beg) &&
                   arc.read(static_cast<char *>(dst), static_cast<std::streamsize>(n)) &&
                   arc.gcount() == static_cast<std::streamsize>(n);
        };
        std::vector<VoiceRange> ranges;
        for (uint32_t i = 0; i < count; ++i) {
            const char *ent = paa.data() + table_off + size_t(i) * 16u;
            const uint32_t name_off = u32be(ent);
            const uint32_t arc_size = u32be(ent + 4);
            if (name_off >= paa.size() || arc_size < 64u || arc_size > 4u * 1024u * 1024u)
                continue;
            const char *name = paa.data() + name_off;
            const size_t max_name = paa.size() - name_off;
            const size_t nlen = ::strnlen(name, max_name);
            std::string lower(name, nlen);
            for (char &c : lower)
                if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');
            if (lower.rfind("sound/english/gv_", 0) != 0 || lower.size() < 5u ||
                lower.compare(lower.size() - 4u, 4u, ".pas") != 0)
                continue;
            const uint32_t arc_off = u32be(paa.data() + dir_off + size_t(i) * 4u);
            char hdr[12] = {};
            if (!read_at(arc_off, hdr, sizeof(hdr)) || std::memcmp(hdr, "PAR\x02", 4) != 0)
                continue;
            const uint32_t clip_count = u32be(hdr + 8);
            if (!clip_count || clip_count > 64u)
                continue;
            std::vector<char> off_buf(size_t(clip_count) * 4u);
            if (!read_at(uint64_t(arc_off) + 0x10u, off_buf.data(), off_buf.size()))
                continue;
            std::vector<uint32_t> clip_offsets;
            clip_offsets.reserve(clip_count);
            for (uint32_t j = 0; j < clip_count; ++j)
                clip_offsets.push_back(u32be(off_buf.data() + size_t(j) * 4u));
            std::vector<char> name_buf(size_t(clip_count) * 32u);
            if (!read_at(uint64_t(arc_off) + 0x10u + uint64_t(clip_count) * 4u,
                         name_buf.data(), name_buf.size()))
                continue;
            for (uint32_t j = 0; j < clip_count; ++j) {
                const uint32_t clip_off = clip_offsets[j];
                if (clip_off >= arc_size)
                    continue;
                const char *clip_name = name_buf.data() + size_t(j) * 32u;
                const size_t clip_name_len = ::strnlen(clip_name, 32);
                if (!clip_name_len)
                    continue;
                std::string alias(clip_name, clip_name_len);
                for (char &c : alias)
                    if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');
                if (!resolve_voice_alias(alias))
                    continue;
                char block[4] = {};
                if (!read_at(uint64_t(arc_off) + clip_off, block, sizeof(block)) ||
                    std::memcmp(block, "SNDP", 4) != 0)
                    continue;
                const uint32_t next_off = (j + 1u < clip_count) ? clip_offsets[j + 1u] : arc_size;
                if (next_off <= clip_off)
                    continue;
                VoiceRange range;
                range.arc_off = uint64_t(arc_off) + clip_off;
                range.size = next_off - clip_off;
                range.alias = std::move(alias);
                ranges.push_back(std::move(range));
            }
        }
        std::sort(ranges.begin(), ranges.end(),
                  [](const VoiceRange &a, const VoiceRange &b) { return a.arc_off < b.arc_off; });
        ranges.erase(std::unique(ranges.begin(), ranges.end(),
                                 [](const VoiceRange &a, const VoiceRange &b) {
                                     return a.arc_off == b.arc_off;
                                 }),
                     ranges.end());
        voice_ranges = std::move(ranges);
    }

    const VoiceEntry *resolve_voice_alias(std::string_view name) const {
        std::string key(name);
        for (char &c : key)
            if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');
        auto it = std::lower_bound(
            voice_alias_index.begin(), voice_alias_index.end(), key,
            [](const auto &item, const std::string &value) { return item.first < value; });
        if (it == voice_alias_index.end() || it->first != key)
            return nullptr;
        return &voices[it->second];
    }

    const VoiceEntry *resolve_voice_tag(std::string_view tag, double duration) const {
        std::string key(tag);
        for (char &c : key)
            if (c >= 'a' && c <= 'z') c = char(c - 'a' + 'A');
        auto range_begin = std::lower_bound(
            voice_tag_index.begin(), voice_tag_index.end(), key,
            [](const auto &item, const std::string &value) { return item.first < value; });
        const VoiceEntry *matched = nullptr;
        int matches = 0;
        for (auto it = range_begin;
             it != voice_tag_index.end() && it->first == key; ++it) {
            const VoiceEntry &entry = voices[it->second];
            if (std::fabs(entry.duration - duration) < 0.00011) {
                matched = &entry;
                ++matches;
            }
        }
        return matches == 1 ? matched : nullptr;
    }

    bool load_font(const std::filesystem::path &path, std::string &error) {
        std::vector<char> blob;
        if (!read_file(path, blob, error))
            return false;
        if (blob.size() < 16 || std::memcmp(blob.data(), "PTBRFT1\0", 8) != 0 ||
            u32le(blob.data() + 8) != 1) {
            error = "cabecera de fuente inválida";
            return false;
        }
        const uint32_t count = u32le(blob.data() + 12);
        if (count == 0 || count > 256u || 16ull + uint64_t(count) * 1028ull != blob.size()) {
            error = "tamaño de fuente inconsistente";
            return false;
        }
        for (auto &glyph : glyphs)
            glyph = Glyph{};
        const char *cursor = blob.data() + 16;
        for (uint32_t i = 0; i < count; ++i) {
            const unsigned char code = static_cast<unsigned char>(cursor[0]);
            const unsigned char advance = static_cast<unsigned char>(cursor[1]);
            if (!advance || glyphs[code].present) {
                error = "glifo de fuente inválido";
                return false;
            }
            glyphs[code].advance = advance;
            glyphs[code].present = true;
            std::memcpy(glyphs[code].alpha.data(), cursor + 4, 1024);
            cursor += 1028;
        }
        if (!check_required_glyphs(error))
            return false;
        return true;
    }

    bool check_required_glyphs(std::string &error) const {
        static const char32_t required[] = {
            U'\u00e3', U'\u00f5', U'\u00e7', U'\u00e1', U'\u00e9', U'\u00ed', U'\u00f3',
            U'\u00fa', U'\u00e2', U'\u00ea', U'\u00f4', U'\u00c3', U'\u00d5', U'\u00c7',
            U'\u00c1', U'\u00c9', U'\u00cd', U'\u00d3', U'\u00da', U'\u00c2', U'\u00ca',
            U'\u00d4'};
        for (char32_t cp : required) {
            if (cp > 255 || !glyphs[static_cast<size_t>(cp)].present) {
                error = "la fuente no tiene todos los glifos portugueses";
                return false;
            }
        }
        return true;
    }

    bool load_font_from_game(const std::filesystem::path &vfs_root, std::string &error) {
        if (vfs_root.empty()) {
            error = "falta pt_br_font.bin";
            return false;
        }
        std::error_code ec;
        const std::array<std::filesystem::path, 3> bins = {
            vfs_root / "PS3_GAME" / "USRDIR" / "D00.BIN",
            vfs_root / "USRDIR" / "D00.BIN",
            vfs_root / "D00.BIN",
        };
        std::filesystem::path bin_path;
        for (const auto &candidate : bins) {
            if (std::filesystem::is_regular_file(candidate, ec)) {
                bin_path = candidate;
                break;
            }
        }
        if (bin_path.empty()) {
            error = "D00.BIN ausente para extraer la fuente B";
            return false;
        }
        std::filesystem::path arc_path = bin_path;
        arc_path.replace_filename("D00.ARC");
        if (!std::filesystem::is_regular_file(arc_path, ec)) {
            error = "D00.ARC ausente para extraer la fuente B";
            return false;
        }
        std::vector<char> paa;
        if (!read_file(bin_path, paa, error))
            return false;
        if (paa.size() < 0x24 || std::memcmp(paa.data(), "PAA\0", 4) != 0) {
            error = "cabecera PAA inválida";
            return false;
        }
        const uint32_t count = u32be(paa.data() + 8);
        const uint32_t table_off = u32be(paa.data() + 12);
        const uint32_t dir_off = u32be(paa.data() + 16);
        if (!count || uint64_t(table_off) + uint64_t(count) * 16u > paa.size() ||
            uint64_t(dir_off) + uint64_t(count) * 4u > paa.size()) {
            error = "tabla PAA inválida";
            return false;
        }
        uint32_t font_off = 0, font_size = 0;
        bool found = false;
        for (uint32_t i = 0; i < count; ++i) {
            const char *entry = paa.data() + table_off + size_t(i) * 16u;
            const uint32_t name_off = u32be(entry);
            const uint32_t arc_size = u32be(entry + 4);
            if (name_off >= paa.size() || !arc_size)
                continue;
            const char *name = paa.data() + name_off;
            const size_t max_name = paa.size() - name_off;
            if (std::strncmp(name, "font/font.bin", max_name) == 0 &&
                max_name > 13 && name[13] == '\0') {
                font_off = u32be(paa.data() + dir_off + size_t(i) * 4u);
                font_size = arc_size;
                found = true;
                break;
            }
        }
        if (!found || font_size < 64u || font_size > 32u * 1024u * 1024u) {
            error = "font/font.bin no está en D00.BIN";
            return false;
        }
        std::vector<char> data(font_size);
        std::ifstream arc(arc_path, std::ios::binary);
        if (!arc || !arc.seekg(static_cast<std::streamoff>(font_off), std::ios::beg) ||
            !arc.read(data.data(), static_cast<std::streamsize>(data.size())) ||
            arc.gcount() != static_cast<std::streamsize>(data.size())) {
            error = "no se pudo leer font/font.bin";
            return false;
        }
        if (data.size() < 28u) {
            error = "font/font.bin truncado";
            return false;
        }
        const uint32_t inner_off = u32be(data.data() + 20);
        const uint32_t inner_len = u32be(data.data() + 24);
        if (uint64_t(inner_off) + inner_len > data.size() || inner_len < 20u) {
            error = "contenedor de fuente inválido";
            return false;
        }
        const char *font = data.data() + inner_off;
        const uint32_t table_pos = u32be(font + 16);
        if (table_pos >= inner_len) {
            error = "tabla de fuente fuera de rango";
            return false;
        }
        const char *table = font + table_pos;
        const size_t table_len = inner_len - table_pos;
        if (table_len < 36u) {
            error = "tabla de fuente truncada";
            return false;
        }
        const uint32_t tex_off = u32be(table + 16);
        const uint32_t tex_size = u32be(table + 20);
        if (static_cast<unsigned char>(table[24]) != 0x88u ||
            u16be(table + 32) != 1024u || u16be(table + 34) != 1024u ||
            tex_size != 1024u * 1024u ||
            uint64_t(tex_off) + tex_size > table_len) {
            error = "formato inesperado de la fuente B";
            return false;
        }
        const uint8_t *tex = reinterpret_cast<const uint8_t *>(table + tex_off);
        std::vector<uint8_t> alpha(1024u * 1024u);
        for (int by = 0; by < 256; ++by) {
            for (int bx = 0; bx < 256; ++bx) {
                const uint8_t *blk = tex + (size_t(by) * 256u + size_t(bx)) * 16u;
                uint8_t values[8];
                values[0] = blk[0];
                values[1] = blk[1];
                if (blk[0] > blk[1]) {
                    for (int k = 1; k <= 6; ++k)
                        values[k + 1] = uint8_t((int(blk[0]) * (7 - k) +
                                                 int(blk[1]) * k) / 7);
                } else {
                    for (int k = 1; k <= 4; ++k)
                        values[k + 1] = uint8_t((int(blk[0]) * (5 - k) +
                                                 int(blk[1]) * k) / 5);
                    values[6] = 0;
                    values[7] = 255;
                }
                uint64_t bits = 0;
                for (int k = 0; k < 6; ++k)
                    bits |= uint64_t(blk[2 + k]) << (8 * k);
                for (int j = 0; j < 4; ++j) {
                    for (int i = 0; i < 4; ++i) {
                        const size_t dst = (size_t(by) * 4u + j) * 1024u +
                                           size_t(bx) * 4u + i;
                        alpha[dst] = values[(bits >> (3 * (j * 4 + i))) & 7u];
                    }
                }
            }
        }
        for (auto &glyph : glyphs)
            glyph = Glyph{};
        for (int code = 32; code < 256; ++code) {
            const int cell = code - 3;
            const int gx = (cell % 32) * 32;
            const int gy = (cell / 32) * 32;
            Glyph glyph;
            for (int j = 0; j < 32; ++j)
                std::memcpy(glyph.alpha.data() + j * 32,
                            alpha.data() + (gy + j) * 1024 + gx, 32);
            int max_col = -1;
            for (int col = 0; col < 32; ++col) {
                for (int row = 0; row < 32; ++row) {
                    if (glyph.alpha[row * 32 + col] > 8) {
                        max_col = std::max(max_col, col);
                        break;
                    }
                }
            }
            if (max_col >= 0) {
                glyph.present = true;
                glyph.advance = uint8_t(max_col + 3);
                glyphs[static_cast<size_t>(code)] = glyph;
            }
        }
        glyphs[32] = Glyph{};
        glyphs[32].present = true;
        glyphs[32].advance = 8;
        if (!check_required_glyphs(error))
            return false;
        return true;
    }

    bool load(const std::filesystem::path &dir, std::string &error,
              const std::filesystem::path &vfs_root = {}) {
        clear();
        std::error_code ec;
#if defined(BAKUGAN_NTSCU) && BAKUGAN_NTSCU
        const std::filesystem::path scenes_path = dir / "pt_br_scenes_us.bin";
#else
        const std::filesystem::path scenes_path = dir / "pt_br_scenes.bin";
#endif
        if (!load_scenes(scenes_path, error))
            return false;
        if (std::filesystem::is_regular_file(dir / "pt_br_voices.bin", ec)) {
            std::string voice_error;
            if (!load_voices(dir / "pt_br_voices.bin", voice_error)) {
                fprintf(stderr, "[pt-br] voice captions disabled: %s\n", voice_error.c_str());
            } else {
                load_gv_ranges(vfs_root);
            }
        }
        if (std::filesystem::is_regular_file(dir / "pt_br_font.bin", ec))
            return load_font(dir / "pt_br_font.bin", error);
        return load_font_from_game(vfs_root, error);
    }

    const SceneRecord *scene(uint32_t id) const {
        auto it = std::lower_bound(
            scenes.begin(), scenes.end(), id,
            [](const SceneRecord &record, uint32_t value) { return record.id < value; });
        return it != scenes.end() && it->id == id ? &*it : nullptr;
    }

    const SceneCue *cue_at(uint32_t scene_id, double seconds) const {
        const SceneRecord *record = scene(scene_id);
        if (!record || !std::isfinite(seconds))
            return nullptr;
        for (uint32_t i = 0; i < record->cue_count; ++i) {
            const SceneCue &cue = cues[record->first_cue + i];
            if (seconds >= cue.start && seconds < cue.end)
                return &cue;
        }
        return nullptr;
    }

    std::string_view cue_text(const SceneCue &cue) const {
        if (uint64_t(cue.text_off) + cue.text_len > text.size())
            return {};
        return std::string_view(text.data() + cue.text_off, cue.text_len);
    }

    int scene_for_script_read(uint64_t off, uint64_t len) const {
        if (!len || off + len < off)
            return 0;
        const uint64_t end = off + len;
        auto it = std::lower_bound(
            scripts.begin(), scripts.end(), off,
            [](const ScriptRange &range, uint64_t pos) {
                return uint64_t(range.off) + range.size <= pos;
            });
        if (it == scripts.end() || uint64_t(it->off) >= end)
            return 0;
        return static_cast<int>(it->scene_id);
    }

    const ScriptRange *script_range_for_scene(uint32_t id) const {
        for (const ScriptRange &range : scripts)
            if (range.scene_id == id)
                return &range;
        return nullptr;
    }

    bool has_glyph(char32_t cp) const {
        return cp < 256 && glyphs[static_cast<size_t>(cp)].present;
    }

    int advance_for(char32_t cp) const {
        if (has_glyph(cp))
            return glyphs[static_cast<size_t>(cp)].advance;
        if (has_glyph(U'?'))
            return glyphs[static_cast<size_t>(U'?')].advance;
        return 8;
    }

    std::u32string clean_text(std::string_view utf8, RenderStats *stats = nullptr) const {
        std::u32string out;
        size_t i = 0;
        auto push_mapped = [&](char32_t cp) {
            if (cp == U'\n') {
                out.push_back(cp);
            } else if (cp == U'\u2026') {
                out += U"...";
            } else if (cp == U'\u2019' || cp == U'\u2018') {
                out.push_back(U'\'');
            } else if (cp == U'\u201c' || cp == U'\u201d') {
                out.push_back(U'"');
            } else if (cp == U'\u2013' || cp == U'\u2014') {
                out.push_back(U'-');
            } else if (cp == U'\u00a0') {
                out.push_back(U' ');
            } else if (has_glyph(cp)) {
                out.push_back(cp);
            } else {
                if (stats)
                    ++stats->missing_glyphs;
                out.push_back(U'?');
            }
        };
        while (i < utf8.size()) {
            const unsigned char b0 = static_cast<unsigned char>(utf8[i]);
            char32_t cp = 0xFFFD;
            size_t need = 1;
            bool ok = true;
            if (b0 < 0x80) {
                cp = b0;
            } else if ((b0 & 0xE0) == 0xC0) {
                cp = b0 & 0x1F;
                need = 2;
                ok = i + need <= utf8.size();
            } else if ((b0 & 0xF0) == 0xE0) {
                cp = b0 & 0x0F;
                need = 3;
                ok = i + need <= utf8.size();
            } else if ((b0 & 0xF8) == 0xF0) {
                cp = b0 & 0x07;
                need = 4;
                ok = i + need <= utf8.size();
            } else {
                ok = false;
            }
            for (size_t k = 1; ok && k < need; ++k) {
                const unsigned char bk = static_cast<unsigned char>(utf8[i + k]);
                if ((bk & 0xC0) != 0x80)
                    ok = false;
                else
                    cp = (cp << 6) | (bk & 0x3F);
            }
            if (!ok)
                cp = 0xFFFD;
            push_mapped(cp);
            i += ok ? need : 1;
        }
        return out;
    }

    CaptionBitmap render(std::string_view utf8, int window_width,
                         RenderStats *stats = nullptr) const {
        CaptionBitmap result;
        if (stats)
            *stats = RenderStats{};
        if (window_width <= 0 || utf8.empty())
            return result;
        const std::u32string cleaned = clean_text(utf8, stats);
        const double scale = std::max(0.76, std::min(2.1, double(window_width) / 1270.0));
        const int limit = std::max(1, int(double(window_width) * 0.82 / scale) - 12);
        auto line_length = [&](const std::u32string &line) {
            int total = 0;
            for (char32_t cp : line)
                total += advance_for(cp);
            return total;
        };
        std::vector<std::u32string> lines;
        size_t cursor = 0;
        while (cursor <= cleaned.size()) {
            size_t end = cleaned.find(U'\n', cursor);
            if (end == std::u32string::npos)
                end = cleaned.size();
            std::u32string line;
            size_t p = cursor;
            while (p < end) {
                while (p < end && cleaned[p] == U' ')
                    ++p;
                size_t word_start = p;
                while (p < end && cleaned[p] != U' ')
                    ++p;
                if (word_start == p)
                    continue;
                std::u32string word = cleaned.substr(word_start, p - word_start);
                std::u32string next = line.empty() ? word : line + U" " + word;
                if (!line.empty() && line_length(next) > limit) {
                    lines.push_back(std::move(line));
                    line = std::move(word);
                } else {
                    line = std::move(next);
                }
            }
            if (!line.empty())
                lines.push_back(std::move(line));
            if (end == cleaned.size())
                break;
            cursor = end + 1;
        }
        if (lines.empty())
            lines.push_back(U" ");
        int max_len = 0;
        for (const auto &line : lines)
            max_len = std::max(max_len, line_length(line));
        const int w = std::max(1, std::min(max_len + 12, limit + 40));
        const int h = 34 * static_cast<int>(lines.size()) + 8;
        std::vector<uint8_t> alpha(static_cast<size_t>(w) * h, 0);
        for (size_t li = 0; li < lines.size(); ++li) {
            const auto &line = lines[li];
            int x = (w - line_length(line)) / 2;
            const int y = 2 + static_cast<int>(li) * 34;
            for (char32_t cp : line) {
                if (has_glyph(cp)) {
                    if (stats)
                        ++stats->drawn_glyphs;
                    const Glyph &glyph = glyphs[static_cast<size_t>(cp)];
                    const int cols = std::min<int>(glyph.advance, 32);
                    for (int j = 0; j < 32; ++j) {
                        for (int k = 0; k < cols; ++k) {
                            const int xx = x + k;
                            const int yy = y + j;
                            if (xx >= 0 && xx < w && yy >= 0 && yy < h) {
                                uint8_t &dst = alpha[static_cast<size_t>(yy) * w + xx];
                                dst = std::max(dst, glyph.alpha[j * 32 + k]);
                            }
                        }
                    }
                } else if (stats) {
                    ++stats->missing_glyphs;
                }
                x += advance_for(cp);
            }
        }
        std::vector<uint8_t> outline = alpha;
        static const int offsets[][2] = {
            {-1, 0}, {1, 0}, {0, -1}, {0, 1}, {-1, -1}, {-1, 1},
            {1, -1}, {1, 1}, {-2, 0}, {2, 0}, {0, -2}, {0, 2}};
        for (int y = 2; y < h - 2; ++y) {
            for (int x = 2; x < w - 2; ++x) {
                const uint8_t value = alpha[static_cast<size_t>(y) * w + x];
                if (!value)
                    continue;
                for (const auto &offset : offsets) {
                    uint8_t &dst = outline[static_cast<size_t>(y + offset[0]) * w + x + offset[1]];
                    dst = std::max(dst, value);
                }
            }
        }
        const int nw = std::max(1, int(std::lround(w * scale)));
        const int nh = std::max(1, int(std::lround(h * scale)));
        result.width = nw;
        result.height = nh;
        result.bgra.assign(static_cast<size_t>(nw) * nh * 4, 0);
        for (int yy = 0; yy < nh; ++yy) {
            const double sy = std::min(double(h - 1), double(yy) / scale);
            const int j = int(sy);
            const double fy = sy - j;
            const int j2 = std::min(h - 1, j + 1);
            for (int xx = 0; xx < nw; ++xx) {
                const double sx = std::min(double(w - 1), double(xx) / scale);
                const int i = int(sx);
                const double fx = sx - i;
                const int i2 = std::min(w - 1, i + 1);
                const int p = j * w + i;
                const int q = j * w + i2;
                const int r = j2 * w + i;
                const int s = j2 * w + i2;
                auto interp = [&](const std::vector<uint8_t> &plane) {
                    const double top = (1.0 - fx) * plane[p] + fx * plane[q];
                    const double bottom = (1.0 - fx) * plane[r] + fx * plane[s];
                    return int(std::lround(top * (1.0 - fy) + bottom * fy));
                };
                const int white = std::clamp(interp(alpha), 0, 255);
                const int black = std::clamp(std::max(white, interp(outline)), 0, 255);
                if (!black)
                    continue;
                const size_t k = (static_cast<size_t>(yy) * nw + xx) * 4;
                if (stats) {
                    if (white >= 180 && black >= 180)
                        ++stats->opaque_pixels;
                    else if (white <= 64)
                        ++stats->outline_pixels;
                }
                const uint8_t value = static_cast<uint8_t>(white);
                result.bgra[k + 0] = value;
                result.bgra[k + 1] = value;
                result.bgra[k + 2] = value;
                result.bgra[k + 3] = static_cast<uint8_t>(black);
            }
        }
        return result;
    }
};

struct CutSceneSample {
    uint32_t task_ptr = 0;
    uint32_t task_state = 0;
    uint32_t task_arg = 0;
    uint32_t task_aux = 0;
    uint32_t task_flags = 0;
    uint32_t task_extra = 0;
    uint32_t cs_ptr = 0;
    uint32_t cs_state = 0;
    uint32_t cs_710 = 0;
    float cs_708 = 0.0f;
    float cs_time = 0.0f;
};

struct CaptionRuntime {
    mutable std::mutex mtx;
    CaptionData data;
    bool enabled = false;
    bool trace = false;
    bool task_present = false;
    uint64_t task_seen_ms = 0;
    int pending_scene = 0;
    uint64_t pending_ms = 0;
    int active_scene = 0;
    double scene_time = 0.0;
    uint64_t last_update_ms = 0;
    uint32_t last_task_state = 0;
    uint32_t last_cs_state = 0;
    int last_log_scene = -1;
    uint64_t last_log_ms = 0;
    int last_script_log = -1;
    uint64_t last_script_log_ms = 0;
    struct ActiveVoice {
        uint64_t instance = 0;
        uint32_t entry = 0;
        uint64_t start_ms = 0;
        uint32_t context = 0;
    };
    struct AudioSlot {
        uint32_t addr = 0;
        bool playing = false;
        std::string tag;
        uint32_t size = 0;
    };
    struct DeferredVoice {
        uint64_t instance = 0;
        std::string alias;
        uint64_t since_ms = 0;
    };
    mutable std::vector<ActiveVoice> active_voices;
    std::vector<std::pair<uint32_t, uint64_t>> preload_times;
    std::vector<AudioSlot> audio_slots;
    std::vector<DeferredVoice> deferred_voices;
    uint64_t native_dialogue_until_ms = 0;
    uint64_t entrance_since_ms = 0;

    void reset_locked() {
        data.clear();
        enabled = false;
        trace = false;
        task_present = false;
        task_seen_ms = 0;
        pending_scene = 0;
        pending_ms = 0;
        active_scene = 0;
        scene_time = 0.0;
        last_update_ms = 0;
        last_task_state = 0;
        last_cs_state = 0;
        last_log_scene = -1;
        last_log_ms = 0;
        last_script_log = -1;
        last_script_log_ms = 0;
        active_voices.clear();
        preload_times.clear();
        audio_slots.clear();
        deferred_voices.clear();
        native_dialogue_until_ms = 0;
        entrance_since_ms = 0;
    }

    void reset() {
        std::lock_guard<std::mutex> lock(mtx);
        reset_locked();
    }

    bool init(const std::filesystem::path &dir, const char *vfs_root = nullptr) {
        std::lock_guard<std::mutex> lock(mtx);
        reset_locked();
        if (!is_lang_ptbr())
            return false;
        std::string error;
        const std::filesystem::path game_root =
            (vfs_root && *vfs_root) ? std::filesystem::path(vfs_root)
                                    : std::filesystem::path{};
        if (!data.load(dir, error, game_root)) {
            fprintf(stderr, "[pt-br] scene captions disabled: %s\n", error.c_str());
            data.clear();
            return false;
        }
        enabled = true;
        trace = trace_enabled();
        size_t glyph_count = 0;
        for (const auto &glyph : data.glyphs)
            if (glyph.present) ++glyph_count;
        printf("[pt-br] scene captions active: %zu scenes, %zu cues, %zu scripts, %zu glyphs\n",
               data.scenes.size(), data.cues.size(), data.scripts.size(), glyph_count);
        if (!data.voices.empty())
            printf("[pt-br] voice captions active: %zu entries, %zu cues, %zu aliases\n",
                   data.voices.size(), data.voice_cues.size(), data.voice_aliases.size());
        if (trace) {
            std::string first_codes;
            size_t listed = 0;
            for (size_t code = 0; code < 256 && listed < 8; ++code) {
                if (!data.glyphs[code].present)
                    continue;
                char item[24];
                std::snprintf(item, sizeof(item), "%s%u:U+%04X/%u", listed ? "," : "",
                              unsigned(code), unsigned(code),
                              unsigned(data.glyphs[code].advance));
                first_codes += item;
                ++listed;
            }
            const auto adv = [&](char32_t cp) {
                return data.has_glyph(cp)
                    ? unsigned(data.glyphs[static_cast<size_t>(cp)].advance) : 0u;
            };
            std::fprintf(stderr,
                         "[pt-br][trace] font loaded: %zu glyphs; A/U+0041=%u a/U+0061=%u "
                         "atilde/U+00E3=%u ccedil/U+00E7=%u eacute/U+00E9=%u; first=[%s]\n",
                         glyph_count, adv(U'A'), adv(U'a'), adv(U'\u00e3'), adv(U'\u00e7'),
                         adv(U'\u00e9'), first_codes.c_str());
        }
        return true;
    }

    bool active() const {
        std::lock_guard<std::mutex> lock(mtx);
        return enabled;
    }

    const CaptionData &captions() const { return data; }

    void observe_arc_read(uint64_t off, size_t len) {
        if (!len)
            return;
        std::lock_guard<std::mutex> lock(mtx);
        if (!enabled)
            return;
        const uint64_t now = steady_ms();
        const int scene = data.scene_for_script_read(off, len);
        if (scene) {
            pending_scene = scene;
            pending_ms = now;
            if (trace && (last_script_log != scene || now - last_script_log_ms >= 1000)) {
                const ScriptRange *range =
                    data.script_range_for_scene(static_cast<uint32_t>(scene));
                fprintf(stderr, "[pt-br][trace] script read -> scene %d (%s) off=0x%llx len=%zu\n",
                        scene, range ? range->name.c_str() : "?", (unsigned long long)off, len);
                last_script_log = scene;
                last_script_log_ms = now;
            }
        }
        if (!data.voice_ranges.empty()) {
            auto it = std::lower_bound(
                data.voice_ranges.begin(), data.voice_ranges.end(), off,
                [](const VoiceRange &range, uint64_t value) { return range.arc_off < value; });
            if (it != data.voice_ranges.end() && it->arc_off == off) {
                const VoiceEntry *entry = data.resolve_voice_alias(it->alias);
                if (entry) {
                    const uint64_t instance =
                        0x80000000ull | uint64_t(std::distance(data.voice_ranges.begin(), it));
                    start_voice_locked(entry, instance, it->alias, now);
                }
            }
        }
    }

    void on_task_begin(uint32_t task_ptr) {
        std::lock_guard<std::mutex> lock(mtx);
        if (!enabled)
            return;
        task_present = true;
        task_seen_ms = steady_ms();
        (void)task_ptr;
    }

    void on_task_update(const CutSceneSample &sample) {
        std::lock_guard<std::mutex> lock(mtx);
        if (!enabled)
            return;
        const uint64_t now = steady_ms();
        task_seen_ms = now;
        const bool valid_task = sample.task_state <= 3;
        const bool playing = valid_task && sample.task_state == 2 &&
                             (sample.cs_state == 4 || sample.cs_state == 6);
        bool changed = false;
        if (playing) {
            if (active_scene == 0 && pending_scene != 0 && now >= pending_ms &&
                now - pending_ms <= 4000) {
                active_scene = pending_scene;
                pending_scene = 0;
                changed = true;
            }
            if (active_scene != 0) {
                scene_time = static_cast<double>(sample.cs_time);
                last_update_ms = now;
            }
        } else {
            if (active_scene != 0) {
                active_scene = 0;
                scene_time = 0.0;
                pending_scene = 0;
                changed = true;
            }
            if (!valid_task || sample.task_state > 3 || sample.cs_state == 7) {
                pending_scene = 0;
                task_present = false;
            }
        }
        if (trace) {
            const bool state_change = sample.task_state != last_task_state ||
                                      sample.cs_state != last_cs_state ||
                                      active_scene != last_log_scene || changed;
            if (state_change || now - last_log_ms >= 1000) {
                const SceneCue *cue = active_scene
                    ? data.cue_at(static_cast<uint32_t>(active_scene), scene_time)
                    : nullptr;
                const std::string cue_text = cue
                    ? std::string(data.cue_text(*cue)) : std::string();
                fprintf(stderr,
                        "[pt-br][trace] task=0x%08x state=%u arg=0x%08x aux=0x%08x flags=0x%08x "
                        "extra=0x%08x cs=0x%08x cs_state=%u time=%.3f cs710=0x%08x cs708=%.3f "
                        "pending=%d active=%d cue=%u text=\"%.80s\"\n",
                        sample.task_ptr, sample.task_state, sample.task_arg, sample.task_aux,
                        sample.task_flags, sample.task_extra, sample.cs_ptr, sample.cs_state,
                        static_cast<double>(sample.cs_time), sample.cs_710,
                        static_cast<double>(sample.cs_708), pending_scene, active_scene,
                        cue ? cue->source_id : 0, cue_text.c_str());
                last_task_state = sample.task_state;
                last_cs_state = sample.cs_state;
                last_log_scene = active_scene;
                last_log_ms = now;
            }
        }
    }

    static uint32_t voice_context(const VoiceEntry &entry) {
        return (entry.flags >> 2) & 3u;
    }

    static uint32_t voice_placement(const VoiceEntry &entry) {
        return (entry.flags >> 6) & 7u;
    }

    static int voice_placement_rank(uint32_t placement) {
        switch (placement) {
        case 1: return 3; // below_banner
        case 2: return 2; // victory
        case 3: return 1; // above_tips
        default: return 0;
        }
    }

    static std::string voice_text_key(std::string_view text) {
        std::string out;
        out.reserve(text.size());
        for (unsigned char c : text) {
            if (c >= 'A' && c <= 'Z')
                c = static_cast<unsigned char>(c - 'A' + 'a');
            if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c >= 0x80)
                out.push_back(static_cast<char>(c));
        }
        return out;
    }

    bool voice_is_selection_alias(const std::string &alias) const {
        std::lock_guard<std::mutex> lock(mtx);
        const VoiceEntry *entry = data.resolve_voice_alias(alias);
        return entry && (((entry->flags >> 2) & 3u) == 2u);
    }

    void defer_voice(uint64_t instance, const std::string &alias, uint64_t now_ms) {
        std::lock_guard<std::mutex> lock(mtx);
        if (!enabled)
            return;
        for (auto &item : deferred_voices) {
            if (item.instance == instance) {
                item.alias = alias;
                item.since_ms = now_ms;
                return;
            }
        }
        deferred_voices.push_back({instance, alias, now_ms});
    }

    std::vector<std::string> deferred_aliases() const {
        std::lock_guard<std::mutex> lock(mtx);
        std::vector<std::string> result;
        for (const auto &item : deferred_voices)
            if (std::find(result.begin(), result.end(), item.alias) == result.end())
                result.push_back(item.alias);
        return result;
    }

    bool has_deferred_voices() const {
        std::lock_guard<std::mutex> lock(mtx);
        return !deferred_voices.empty();
    }

    void clear_deferred_voices() {
        std::lock_guard<std::mutex> lock(mtx);
        deferred_voices.clear();
    }

    void flush_deferred_voices(uint64_t now_ms, uint64_t timeout_ms) {
        std::lock_guard<std::mutex> lock(mtx);
        if (!audio_slots.empty()) {
            deferred_voices.clear();
            return;
        }
        for (auto it = deferred_voices.begin(); it != deferred_voices.end();) {
            if (now_ms >= it->since_ms && now_ms - it->since_ms >= timeout_ms) {
                const VoiceEntry *entry = data.resolve_voice_alias(it->alias);
                if (entry)
                    start_voice_locked(entry, it->instance, it->alias, now_ms);
                it = deferred_voices.erase(it);
            } else {
                ++it;
            }
        }
    }

    void on_voice_preload(const std::string &alias) {
        on_voice_preload_at(alias, steady_ms());
    }

    void on_voice_preload_at(const std::string &alias, uint64_t now_ms) {
        std::lock_guard<std::mutex> lock(mtx);
        if (!enabled || data.voices.empty())
            return;
        const VoiceEntry *entry = data.resolve_voice_alias(alias);
        if (!entry)
            return;
        const uint32_t entry_index = static_cast<uint32_t>(entry - data.voices.data());
        preload_times.erase(
            std::remove_if(preload_times.begin(), preload_times.end(),
                           [&](const auto &item) {
                               return now_ms > item.second && now_ms - item.second > 30000ull;
                           }),
            preload_times.end());
        for (auto &item : preload_times) {
            if (item.first == entry_index) {
                item.second = now_ms;
                return;
            }
        }
        preload_times.emplace_back(entry_index, now_ms);
    }

    std::string voice_tag_for_alias(const std::string &alias) const {
        std::lock_guard<std::mutex> lock(mtx);
        const VoiceEntry *entry = data.resolve_voice_alias(alias);
        if (!entry)
            return {};
        const std::string_view tag = data.voice_string(entry->tag_off, entry->tag_len);
        return std::string(tag);
    }

    void register_audio_slot(uint32_t addr) {
        std::lock_guard<std::mutex> lock(mtx);
        if (!addr)
            return;
        for (const auto &slot : audio_slots)
            if (slot.addr == addr)
                return;
        AudioSlot slot;
        slot.addr = addr;
        audio_slots.push_back(std::move(slot));
    }

    bool audio_slots_ready() const {
        std::lock_guard<std::mutex> lock(mtx);
        return !audio_slots.empty();
    }

    void poll_audio_slots(const uint8_t *vm, uint64_t now_ms) {
        if (!vm)
            return;
        std::lock_guard<std::mutex> lock(mtx);
        if (!enabled || audio_slots.empty())
            return;
        auto rd32 = [&](uint32_t a) -> uint32_t {
            return (uint32_t(vm[a]) << 24) | (uint32_t(vm[a + 1]) << 16) |
                   (uint32_t(vm[a + 2]) << 8) | uint32_t(vm[a + 3]);
        };
        for (size_t i = 0; i < audio_slots.size(); ++i) {
            AudioSlot &slot = audio_slots[i];
            const uint32_t base = slot.addr;
            const uint8_t state = vm[base + 0x20];
            const uint8_t flag = vm[base + 0x23];
            const uint32_t paused = rd32(base + 0x2c4);
            const bool playing = state == 1 && flag != 0 && paused == 0;
            if (!playing) {
                if (slot.playing) {
                    slot.playing = false;
                    slot.tag.clear();
                    remove_voice_locked(0x70000000ull | base);
                }
                continue;
            }
            const uint32_t tagptr = rd32(base + 0x34);
            if (tagptr < 0x10000u || tagptr > 0xFFFF0000u) {
                if (slot.playing)
                    remove_voice_locked(0x70000000ull | base);
                slot.playing = false;
                continue;
            }
            char tagbuf[17] = {};
            for (int j = 0; j < 16; ++j) {
                const uint8_t c = vm[tagptr + 200u + uint32_t(j)];
                if (!c)
                    break;
                if (c < 0x20 || c > 0x7E) {
                    tagbuf[0] = 0;
                    break;
                }
                tagbuf[j] = static_cast<char>(c);
            }
            if (!tagbuf[0] || std::strncmp(tagbuf, "VO_", 3) != 0) {
                if (slot.playing)
                    remove_voice_locked(0x70000000ull | base);
                slot.playing = false;
                continue;
            }
            const uint32_t size = rd32(base + 0x28c);
            const uint32_t rate = rd32(base + 0x2a8);
            if (slot.playing && slot.tag == tagbuf && slot.size == size)
                continue;
            if (slot.playing)
                remove_voice_locked(0x70000000ull | base);
            slot.playing = false;
            slot.tag = tagbuf;
            slot.size = size;
            if (!size || !rate)
                continue;
            const double duration = double(size) * 28.0 / (16.0 * double(rate));
            const VoiceEntry *entry = data.resolve_voice_tag(tagbuf, duration);
            if (!entry) {
                if (trace)
                    fprintf(stderr, "[pt-br][trace] slot unmatched tag=\"%s\" size=%u rate=%u\\n",
                            tagbuf, size, rate);
                continue;
            }
            if (((entry->flags >> 2) & 3u) != 2u)
                continue;
            start_voice_locked(entry, 0x70000000ull | base, tagbuf, now_ms);
            slot.playing = true;
        }
    }

    void remove_voice_locked(uint64_t instance) {
        active_voices.erase(
            std::remove_if(active_voices.begin(), active_voices.end(),
                           [&](const ActiveVoice &v) { return v.instance == instance; }),
            active_voices.end());
    }

    void on_voice_start(uint64_t instance, const std::string &alias) {
        on_voice_start_at(instance, alias, steady_ms());
    }

    void on_voice_start_at(uint64_t instance, const std::string &alias, uint64_t now_ms) {
        std::lock_guard<std::mutex> lock(mtx);
        if (!enabled || data.voices.empty())
            return;
        const VoiceEntry *entry = data.resolve_voice_alias(alias);
        if (!entry) {
            if (trace)
                fprintf(stderr, "[pt-br][trace] voice unmatched alias=\"%s\"\n", alias.c_str());
            return;
        }
        start_voice_locked(entry, instance, alias, now_ms);
    }

    void start_voice_locked(const VoiceEntry *entry, uint64_t instance,
                            const std::string &alias, uint64_t now_ms) {
        if (!enabled || !entry)
            return;
        const std::string_view tag_view = data.voice_string(entry->tag_off, entry->tag_len);
        std::string tag(tag_view);
        for (char &c : tag)
            if (c >= 'a' && c <= 'z') c = char(c - 'a' + 'A');
        if ((entry->flags & 1u) != 0u) {
            if (trace)
                fprintf(stderr, "[pt-br][trace] voice suppressed alias=\"%s\"\n", alias.c_str());
            return;
        }
        if (tag.rfind("VO_BATTLE_FO_", 0) == 0) {
            entrance_since_ms = now_ms;
        } else if (tag == "VO_NA_CPU01" || tag.rfind("VO_COM_TITLE_ARE", 0) == 0 ||
                   tag.rfind("VO_COM_ST_", 0) == 0 || tag.rfind("VO_BATTLE_", 0) == 0) {
            entrance_since_ms = 0;
        }
        bool entrance = false;
        if (entrance_since_ms && now_ms >= entrance_since_ms &&
            now_ms - entrance_since_ms <= 60000ull) {
            entrance = true;
        } else {
            entrance_since_ms = 0;
        }
        uint32_t context =
            entrance ? ((entry->flags >> 4) & 3u) : ((entry->flags >> 2) & 3u);
        const uint32_t entry_index = static_cast<uint32_t>(entry - data.voices.data());
        if (context == 2u) {
            for (const auto &item : preload_times) {
                if (item.first == entry_index && now_ms >= item.second &&
                    now_ms - item.second > 400ull) {
                    context = (entry->flags >> 4) & 3u;
                    break;
                }
            }
        }
        if (context == 2u) { // selection: only the latest selection voice
            active_voices.erase(
                std::remove_if(active_voices.begin(), active_voices.end(),
                               [](const ActiveVoice &v) { return v.context == 2u; }),
                active_voices.end());
        }
        active_voices.erase(
            std::remove_if(active_voices.begin(), active_voices.end(),
                           [&](const ActiveVoice &v) { return v.instance == instance; }),
            active_voices.end());
        active_voices.push_back({instance, entry_index, now_ms, context});
        fprintf(stderr, "[pt-br][voice] start alias=\"%s\" context=%u placement=%u t=%llu\n",
                alias.c_str(), context, voice_placement(*entry),
                (unsigned long long)now_ms);
        if (trace) {
            fprintf(stderr, "[pt-br][trace] voice start alias=\"%s\" tag=\"%s\" "
                            "context=%u placement=%u duration=%.3f\\n",
                    alias.c_str(), tag.c_str(), context, voice_placement(*entry),
                    entry->duration);
        }
    }

    void on_voice_stop(uint64_t instance) {
        std::lock_guard<std::mutex> lock(mtx);
        active_voices.erase(
            std::remove_if(active_voices.begin(), active_voices.end(),
                           [&](const ActiveVoice &v) { return v.instance == instance; }),
            active_voices.end());
    }

    bool voice_captions_active() const {
        std::lock_guard<std::mutex> lock(mtx);
        return enabled && !data.voices.empty();
    }

    bool current_view(uint64_t now_ms, CaptionView &out) const {
        std::lock_guard<std::mutex> lock(mtx);
        out.text.clear();
        out.placement = CaptionPlacement::Normal;
        out.from_scene = false;
        if (!enabled)
            return false;
        if (active_scene != 0 && now_ms >= last_update_ms && now_ms - last_update_ms <= 750) {
            const SceneCue *cue = data.cue_at(static_cast<uint32_t>(active_scene), scene_time);
            if (!cue)
                return false;
            const std::string_view view = data.cue_text(*cue);
            out.text.assign(view.data(), view.size());
            out.placement = CaptionPlacement::Normal;
            out.from_scene = true;
            return true;
        }
        if (active_voices.empty() || data.voices.empty())
            return false;
        active_voices.erase(
            std::remove_if(active_voices.begin(), active_voices.end(),
                           [&](const ActiveVoice &v) {
                               if (v.entry >= data.voices.size())
                                   return true;
                               const VoiceEntry &entry = data.voices[v.entry];
                               if (now_ms < v.start_ms)
                                   return true;
                               const double elapsed = double(now_ms - v.start_ms) / 1000.0;
                               return elapsed >= entry.duration + 0.12;
                           }),
            active_voices.end());
        struct Row {
            const VoiceEntry *entry = nullptr;
            std::string text;
            std::string speaker;
            std::string key;
            uint32_t context = 0;
            uint32_t placement = 0;
            uint64_t start_ms = 0;
            uint64_t instance = 0;
        };
        std::vector<Row> rows;
        for (const ActiveVoice &active : active_voices) {
            const VoiceEntry &entry = data.voices[active.entry];
            if (now_ms < active.start_ms)
                continue;
            if ((entry.flags & 2u) != 0u && active.context <= 1u &&
                now_ms < native_dialogue_until_ms) {
                continue;
            }
            const double elapsed = double(now_ms - active.start_ms) / 1000.0;
            const VoiceCue *cue = nullptr;
            for (uint32_t j = 0; j < entry.cue_count; ++j) {
                const VoiceCue &candidate = data.voice_cues[entry.first_cue + j];
                if (elapsed >= candidate.start && elapsed < candidate.end) {
                    cue = &candidate;
                    break;
                }
            }
            if (!cue)
                continue;
            Row row;
            row.entry = &entry;
            const std::string_view text = data.voice_string(cue->text_off, cue->text_len);
            row.text.assign(text.data(), text.size());
            const std::string_view speaker =
                data.voice_string(entry.speaker_off, entry.speaker_len);
            row.speaker.assign(speaker.data(), speaker.size());
            row.key = voice_text_key(row.text);
            row.context = active.context;
            row.placement = voice_placement(entry);
            row.start_ms = active.start_ms;
            row.instance = active.instance;
            rows.push_back(std::move(row));
        }
        if (rows.empty())
            return false;
        const Row *selection = nullptr;
        for (const Row &row : rows) {
            if (row.context != 2u)
                continue;
            if (!selection || row.start_ms >= selection->start_ms)
                selection = &row;
        }
        if (selection) {
            out.text = selection->text;
            out.placement = CaptionPlacement::Selection;
            out.from_scene = false;
            return true;
        }
        struct Group {
            std::string key;
            std::string text;
            uint64_t start_ms = 0;
            int priority = 0;
            uint32_t placement = 0;
            std::vector<std::string> speakers;
        };
        std::vector<Group> groups;
        for (const Row &row : rows) {
            auto it = std::find_if(groups.begin(), groups.end(),
                                   [&](const Group &g) { return g.key == row.key; });
            if (it == groups.end()) {
                Group group;
                group.key = row.key;
                group.text = row.text;
                group.start_ms = row.start_ms;
                group.priority = row.context == 1u ? 1 : 0;
                group.placement = row.placement;
                if (!row.speaker.empty())
                    group.speakers.push_back(row.speaker);
                groups.push_back(std::move(group));
            } else {
                if (row.start_ms < it->start_ms)
                    it->start_ms = row.start_ms;
                if (row.context == 1u)
                    it->priority = 1;
                if (voice_placement_rank(row.placement) > voice_placement_rank(it->placement))
                    it->placement = row.placement;
                if (!row.speaker.empty() &&
                    std::find(it->speakers.begin(), it->speakers.end(), row.speaker) ==
                        it->speakers.end())
                    it->speakers.push_back(row.speaker);
            }
        }
        if (groups.empty())
            return false;
        std::sort(groups.begin(), groups.end(), [](const Group &a, const Group &b) {
            if (a.priority != b.priority)
                return a.priority > b.priority;
            return a.start_ms < b.start_ms;
        });
        if (groups.size() > 2)
            groups.resize(2);
        uint32_t best_placement = 0;
        for (const Group &group : groups)
            if (voice_placement_rank(group.placement) > voice_placement_rank(best_placement))
                best_placement = group.placement;
        switch (best_placement) {
        case 1: out.placement = CaptionPlacement::BelowBanner; break;
        case 2: out.placement = CaptionPlacement::WinGap; break;
        case 3: out.placement = CaptionPlacement::AboveTips; break;
        default: out.placement = CaptionPlacement::Normal; break;
        }
        std::string text;
        for (size_t i = 0; i < groups.size(); ++i) {
            if (i)
                text += '\n';
            const Group &group = groups[i];
            if (groups.size() > 1 && group.speakers.size() == 1)
                text += group.speakers.front() + ": ";
            text += group.text;
        }
        out.text = std::move(text);
        out.from_scene = false;
        return true;
    }

    bool current_text(uint64_t now_ms, std::string &out_text,
                      int *out_scene = nullptr, double *out_time = nullptr) const {
        std::lock_guard<std::mutex> lock(mtx);
        if (!enabled || active_scene == 0 ||
            now_ms < last_update_ms || now_ms - last_update_ms > 750) {
            out_text.clear();
            if (out_scene) *out_scene = 0;
            if (out_time) *out_time = 0.0;
            return false;
        }
        const SceneCue *cue = data.cue_at(static_cast<uint32_t>(active_scene), scene_time);
        if (!cue) {
            out_text.clear();
            if (out_scene) *out_scene = active_scene;
            if (out_time) *out_time = scene_time;
            return false;
        }
        const std::string_view view = data.cue_text(*cue);
        out_text.assign(view.data(), view.size());
        if (out_scene) *out_scene = active_scene;
        if (out_time) *out_time = scene_time;
        return true;
    }

    bool current_text_now(std::string &out_text) const {
        return current_text(steady_ms(), out_text);
    }

    CaptionBitmap render_text(std::string_view text, int window_width,
                              RenderStats *stats_out = nullptr) const {
        RenderStats stats;
        CaptionBitmap bitmap = data.render(text, window_width, &stats);
        if (trace_enabled()) {
            std::fprintf(stderr,
                         "[pt-br][trace] draw cue: missing=%u drawn=%u opaque=%u outline=%u text=\"%.80s\"\n",
                         stats.missing_glyphs, stats.drawn_glyphs, stats.opaque_pixels,
                         stats.outline_pixels, std::string(text).c_str());
        }
        if (stats_out)
            *stats_out = stats;
        return bitmap;
    }
};

inline CaptionRuntime &caption_runtime() {
    static CaptionRuntime runtime;
    return runtime;
}

} // namespace bakugan::ptbr
