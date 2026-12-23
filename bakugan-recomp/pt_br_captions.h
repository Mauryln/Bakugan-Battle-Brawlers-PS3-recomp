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
        if (!load_scenes(dir / "pt_br_scenes.bin", error))
            return false;
        std::error_code ec;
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
        const int scene = data.scene_for_script_read(off, len);
        if (!scene)
            return;
        const uint64_t now = steady_ms();
        pending_scene = scene;
        pending_ms = now;
        if (trace && (last_script_log != scene || now - last_script_log_ms >= 1000)) {
            const ScriptRange *range = data.script_range_for_scene(static_cast<uint32_t>(scene));
            fprintf(stderr, "[pt-br][trace] script read -> scene %d (%s) off=0x%llx len=%zu\n",
                    scene, range ? range->name.c_str() : "?", (unsigned long long)off, len);
            last_script_log = scene;
            last_script_log_ms = now;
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
