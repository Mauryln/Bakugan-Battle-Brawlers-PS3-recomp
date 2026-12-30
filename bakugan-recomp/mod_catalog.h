#pragma once

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

namespace bakugan::mods {

inline constexpr wchar_t kCatalogHost[] = L"raw.githubusercontent.com";
inline constexpr wchar_t kCatalogPath[] =
    L"/Mauryln/Bakugan-Battle-Brawlers-PS3-Mods/main/catalog.json";
inline constexpr wchar_t kModsRepoReleasesPage[] =
    L"https://github.com/Mauryln/Bakugan-Battle-Brawlers-PS3-Mods/releases";

struct ModEntry {
    std::string id;
    std::string kind;
    std::string version;
    std::string tag;
    std::string url;
    std::string gamebanana_url;
    std::string sha256;
    std::string page;
    std::string install_dir;
    std::string zip_prefix;
    std::string min_port_version;
    std::string name_es;
    std::string name_en;
    std::string desc_es;
    std::string desc_en;
    int size_mb = 0;
    bool pal_only = false;
    bool builtin = false;
    bool enabled = true;
    std::vector<std::string> fallback_urls;
};

struct InstalledMeta {
    bool installed = false;
    std::string version;
    std::string sha256;
};

namespace detail {

inline char to_lower_ascii(char c) {
    return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
}

inline bool iequals(std::string_view a, std::string_view b) {
    if (a.size() != b.size())
        return false;
    for (size_t i = 0; i < a.size(); ++i) {
        if (to_lower_ascii(a[i]) != to_lower_ascii(b[i]))
            return false;
    }
    return true;
}

inline std::string to_lower_str(std::string_view s) {
    std::string out;
    out.reserve(s.size());
    for (char c : s)
        out.push_back(to_lower_ascii(c));
    return out;
}

inline std::string trim(std::string_view s) {
    while (!s.empty() && (s.front() == ' ' || s.front() == '\t' || s.front() == '\r' || s.front() == '\n'))
        s.remove_prefix(1);
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r' || s.back() == '\n'))
        s.remove_suffix(1);
    return std::string(s);
}

inline bool parse_version_parts(std::string_view text, std::vector<unsigned long> &parts, bool &prerelease) {
    parts.clear();
    prerelease = false;
    if (!text.empty() && (text.front() == 'v' || text.front() == 'V'))
        text.remove_prefix(1);
    const size_t dash = text.find('-');
    if (dash != std::string_view::npos) {
        prerelease = true;
        text = text.substr(0, dash);
    }
    if (text.empty())
        return false;
    size_t i = 0;
    while (i < text.size()) {
        if (text[i] < '0' || text[i] > '9')
            return false;
        unsigned long value = 0;
        while (i < text.size() && text[i] >= '0' && text[i] <= '9') {
            value = value * 10ul + static_cast<unsigned long>(text[i] - '0');
            ++i;
        }
        parts.push_back(value);
        if (i < text.size()) {
            if (text[i] != '.' || i + 1 == text.size())
                return false;
            ++i;
        }
    }
    return !parts.empty();
}

inline void append_utf8(std::string &out, uint32_t cp) {
    if (cp <= 0x7Fu) {
        out.push_back(static_cast<char>(cp));
    } else if (cp <= 0x7FFu) {
        out.push_back(static_cast<char>(0xC0u | (cp >> 6)));
        out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
    } else if (cp <= 0xFFFFu) {
        out.push_back(static_cast<char>(0xE0u | (cp >> 12)));
        out.push_back(static_cast<char>(0x80u | ((cp >> 6) & 0x3Fu)));
        out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
    } else if (cp <= 0x10FFFFu) {
        out.push_back(static_cast<char>(0xF0u | (cp >> 18)));
        out.push_back(static_cast<char>(0x80u | ((cp >> 12) & 0x3Fu)));
        out.push_back(static_cast<char>(0x80u | ((cp >> 6) & 0x3Fu)));
        out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
    }
}

class JsonCursor {
public:
    explicit JsonCursor(std::string_view input) : s_(input) {}

    void skip_ws() {
        while (pos_ < s_.size()) {
            const char c = s_[pos_];
            if (c == ' ' || c == '\t' || c == '\r' || c == '\n')
                ++pos_;
            else
                break;
        }
    }

    bool consume(char ch) {
        skip_ws();
        if (pos_ < s_.size() && s_[pos_] == ch) {
            ++pos_;
            return true;
        }
        return false;
    }

    char peek() {
        skip_ws();
        return pos_ < s_.size() ? s_[pos_] : '\0';
    }

    bool parse_hex4(uint32_t &out) {
        if (pos_ + 4 > s_.size())
            return false;
        uint32_t val = 0;
        for (int i = 0; i < 4; ++i) {
            const char c = s_[pos_++];
            val <<= 4;
            if (c >= '0' && c <= '9')
                val |= static_cast<uint32_t>(c - '0');
            else if (c >= 'a' && c <= 'f')
                val |= static_cast<uint32_t>(c - 'a' + 10);
            else if (c >= 'A' && c <= 'F')
                val |= static_cast<uint32_t>(c - 'A' + 10);
            else
                return false;
        }
        out = val;
        return true;
    }

    bool parse_string(std::string &out) {
        out.clear();
        if (!consume('"'))
            return false;
        while (pos_ < s_.size()) {
            const char c = s_[pos_++];
            if (c == '"')
                return true;
            if (static_cast<unsigned char>(c) < 0x20u)
                return false;
            if (c == '\\') {
                if (pos_ >= s_.size())
                    return false;
                const char esc = s_[pos_++];
                switch (esc) {
                case '"': out.push_back('"'); break;
                case '\\': out.push_back('\\'); break;
                case '/': out.push_back('/'); break;
                case 'b': out.push_back('\b'); break;
                case 'f': out.push_back('\f'); break;
                case 'n': out.push_back('\n'); break;
                case 'r': out.push_back('\r'); break;
                case 't': out.push_back('\t'); break;
                case 'u': {
                    uint32_t cp = 0;
                    if (!parse_hex4(cp))
                        return false;
                    if (cp >= 0xD800u && cp <= 0xDBFFu) {
                        if (pos_ + 2 <= s_.size() && s_[pos_] == '\\' && s_[pos_ + 1] == 'u') {
                            pos_ += 2;
                            uint32_t low = 0;
                            if (!parse_hex4(low) || low < 0xDC00u || low > 0xDFFFu)
                                return false;
                            cp = 0x10000u + (((cp - 0xD800u) << 10) | (low - 0xDC00u));
                        } else {
                            return false;
                        }
                    }
                    append_utf8(out, cp);
                    break;
                }
                default:
                    return false;
                }
            } else {
                out.push_back(c);
            }
        }
        return false;
    }

    bool parse_bool(bool &out) {
        skip_ws();
        if (s_.substr(pos_, 4) == "true") {
            pos_ += 4;
            out = true;
            return true;
        }
        if (s_.substr(pos_, 5) == "false") {
            pos_ += 5;
            out = false;
            return true;
        }
        return false;
    }

    bool parse_int(int &out) {
        skip_ws();
        const size_t start = pos_;
        bool neg = false;
        if (pos_ < s_.size() && s_[pos_] == '-') {
            neg = true;
            ++pos_;
        }
        if (pos_ >= s_.size() || s_[pos_] < '0' || s_[pos_] > '9') {
            pos_ = start;
            return false;
        }
        long long val = 0;
        while (pos_ < s_.size() && s_[pos_] >= '0' && s_[pos_] <= '9') {
            val = val * 10 + (s_[pos_] - '0');
            if (val > 1000000000LL)
                val = 1000000000LL;
            ++pos_;
        }
        out = static_cast<int>(neg ? -val : val);
        return true;
    }

    bool skip_value(int depth = 0) {
        if (depth > 16)
            return false;
        const char c = peek();
        if (c == '"') {
            std::string dummy;
            return parse_string(dummy);
        }
        if (c == '{') {
            ++pos_;
            if (consume('}'))
                return true;
            for (;;) {
                std::string key;
                if (!parse_string(key) || !consume(':') || !skip_value(depth + 1))
                    return false;
                if (consume('}'))
                    return true;
                if (!consume(','))
                    return false;
            }
        }
        if (c == '[') {
            ++pos_;
            if (consume(']'))
                return true;
            for (;;) {
                if (!skip_value(depth + 1))
                    return false;
                if (consume(']'))
                    return true;
                if (!consume(','))
                    return false;
            }
        }
        if (c == 't' || c == 'f') {
            bool dummy = false;
            return parse_bool(dummy);
        }
        if (s_.substr(pos_, 4) == "null") {
            pos_ += 4;
            return true;
        }
        if (c == '-' || (c >= '0' && c <= '9')) {
            if (s_[pos_] == '-')
                ++pos_;
            if (pos_ >= s_.size() || s_[pos_] < '0' || s_[pos_] > '9')
                return false;
            while (pos_ < s_.size() && s_[pos_] >= '0' && s_[pos_] <= '9')
                ++pos_;
            if (pos_ < s_.size() && s_[pos_] == '.') {
                ++pos_;
                while (pos_ < s_.size() && s_[pos_] >= '0' && s_[pos_] <= '9')
                    ++pos_;
            }
            if (pos_ < s_.size() && (s_[pos_] == 'e' || s_[pos_] == 'E')) {
                ++pos_;
                if (pos_ < s_.size() && (s_[pos_] == '+' || s_[pos_] == '-'))
                    ++pos_;
                while (pos_ < s_.size() && s_[pos_] >= '0' && s_[pos_] <= '9')
                    ++pos_;
            }
            return true;
        }
        return false;
    }

private:
    std::string_view s_;
    size_t pos_ = 0;
};

inline std::string read_small_file(const std::filesystem::path &file, size_t max_bytes = 65536) {
    std::ifstream in(file, std::ios::binary);
    if (!in)
        return {};
    std::string buf(max_bytes, '\0');
    in.read(buf.data(), static_cast<std::streamsize>(max_bytes));
    buf.resize(static_cast<size_t>(in.gcount()));
    return buf;
}

inline std::string extract_json_string_simple(std::string_view json, std::string_view key) {
    JsonCursor cur(json);
    if (!cur.consume('{'))
        return {};
    if (cur.consume('}'))
        return {};
    for (;;) {
        std::string k;
        if (!cur.parse_string(k) || !cur.consume(':'))
            return {};
        if (k == key && cur.peek() == '"') {
            std::string val;
            return cur.parse_string(val) ? val : std::string{};
        }
        if (!cur.skip_value())
            return {};
        if (cur.consume('}'))
            break;
        if (!cur.consume(','))
            break;
    }
    return {};
}

} // namespace detail

inline bool is_safe_id(std::string_view id) {
    if (id.empty() || id.size() > 64)
        return false;
    if (id.find("..") != std::string_view::npos)
        return false;
    for (char c : id) {
        const bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                        (c >= '0' && c <= '9') || c == '_' || c == '-';
        if (!ok)
            return false;
    }
    return true;
}

inline bool is_safe_zip_prefix(std::string_view prefix) {
    if (prefix.empty())
        return true;
    if (prefix.size() > 128 || prefix.front() == '/' || prefix.back() != '/')
        return false;
    if (prefix.find("..") != std::string_view::npos)
        return false;
    for (char c : prefix) {
        if (c == '\\' || c == ':' || c == '\'' || c == '"' || c == '`' || c == '$')
            return false;
        const bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                        (c >= '0' && c <= '9') || c == '_' || c == '-' || c == '.' || c == '/';
        if (!ok)
            return false;
    }
    return true;
}

inline bool is_safe_gamebanana_host(std::string_view host) {
    if (detail::iequals(host, "gamebanana.com"))
        return true;
    constexpr std::string_view kSuffix = ".gamebanana.com";
    if (host.size() <= kSuffix.size())
        return false;
    const std::string_view tail = host.substr(host.size() - kSuffix.size());
    if (!detail::iequals(tail, kSuffix))
        return false;
    const std::string_view sub = host.substr(0, host.size() - kSuffix.size());
    if (sub.empty() || sub.front() == '.' || sub.back() == '.')
        return false;
    for (char c : sub) {
        const unsigned char uc = static_cast<unsigned char>(c);
        if (!(std::isalnum(uc) || c == '-' || c == '.'))
            return false;
    }
    return true;
}

inline bool is_safe_host_url(std::string_view url, bool allow_gamebanana) {
    if (url.empty())
        return true;
    constexpr std::string_view kScheme = "https://";
    if (url.size() <= kScheme.size() || url.substr(0, kScheme.size()) != kScheme)
        return false;
    for (char c : url) {
        const unsigned char uc = static_cast<unsigned char>(c);
        if (uc <= 0x20u || uc == 0x7Fu || c == '\'' || c == '"' || c == '`' || c == '$')
            return false;
    }
    std::string_view rest = url.substr(kScheme.size());
    const size_t slash = rest.find('/');
    const std::string_view host = slash == std::string_view::npos ? rest : rest.substr(0, slash);
    if (host.empty())
        return false;
    static constexpr const char *kAllowedHosts[] = {
        "github.com",
        "raw.githubusercontent.com",
        "objects.githubusercontent.com",
        "release-assets.githubusercontent.com",
        "codeload.github.com",
    };
    for (const char *allowed : kAllowedHosts) {
        if (detail::iequals(host, allowed))
            return true;
    }
    if (allow_gamebanana && is_safe_gamebanana_host(host))
        return true;
    return false;
}

inline bool is_safe_github_url(std::string_view url) {
    return is_safe_host_url(url, false);
}

inline bool is_safe_download_url(std::string_view url) {
    return is_safe_host_url(url, true);
}

inline bool is_html_content_type(std::string_view content_type) {
    while (!content_type.empty() &&
           (content_type.front() == ' ' || content_type.front() == '\t')) {
        content_type.remove_prefix(1);
    }
    const size_t semi = content_type.find(';');
    if (semi != std::string_view::npos)
        content_type = content_type.substr(0, semi);
    while (!content_type.empty() &&
           (content_type.back() == ' ' || content_type.back() == '\t')) {
        content_type.remove_suffix(1);
    }
    return detail::iequals(content_type, "text/html") ||
           detail::iequals(content_type, "application/xhtml+xml");
}

inline std::vector<std::string> candidate_download_urls(const ModEntry &entry) {
    std::vector<std::string> urls;
    auto push_unique = [&](const std::string &u) {
        if (!u.empty() && is_safe_download_url(u) &&
            std::find(urls.begin(), urls.end(), u) == urls.end())
            urls.push_back(u);
    };
    push_unique(entry.gamebanana_url);
    push_unique(entry.url);
    for (const auto &fb : entry.fallback_urls)
        push_unique(fb);
    return urls;
}

inline bool is_valid_sha256(std::string_view sha) {
    if (sha.empty())
        return true;
    if (sha.size() != 64)
        return false;
    for (char c : sha) {
        const bool ok = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
        if (!ok)
            return false;
    }
    return true;
}

inline bool compare_versions_newer(std::string_view candidate, std::string_view current) {
    std::vector<unsigned long> a, b;
    bool a_pre = false, b_pre = false;
    if (!detail::parse_version_parts(candidate, a, a_pre) ||
        !detail::parse_version_parts(current, b, b_pre)) {
        return false;
    }
    const size_t n = std::max(a.size(), b.size());
    for (size_t i = 0; i < n; ++i) {
        const unsigned long av = i < a.size() ? a[i] : 0ul;
        const unsigned long bv = i < b.size() ? b[i] : 0ul;
        if (av != bv)
            return av > bv;
    }
    return !a_pre && b_pre;
}

inline constexpr std::string_view female_mc_port = "1.5.3.4";
inline constexpr std::string_view female_mc_legacy_port = "1.5.3.3";

// Keep region for PAL 1.5.3.4 readers. Only explicitly dual native packs opt into US.
inline bool femc_supports_us(const std::filesystem::path &dir) {
    const auto json = detail::read_small_file(dir / "mod.json", 8192);
    auto field = [&](const char *key) { return detail::extract_json_string_simple(json, key); };
    return field("id") == "female_mc" && field("kind") == "femc_native" &&
           field("region") == "BLES00758" && field("region_us") == "BLUS30356" &&
           field("min_port_version") == female_mc_port;
}

inline bool is_port_compatible(const ModEntry &entry, std::string_view current_port_version) {
    if (entry.kind == "female_mc")
        return (current_port_version == female_mc_port &&
                (entry.min_port_version == female_mc_port || entry.min_port_version == female_mc_legacy_port)) ||
               (current_port_version == female_mc_legacy_port && entry.min_port_version == female_mc_legacy_port);
    if (entry.min_port_version.empty())
        return true;
    return !compare_versions_newer(entry.min_port_version, current_port_version);
}

inline std::vector<ModEntry> builtin_catalog() {
    std::vector<ModEntry> mods;
    mods.push_back({
        "hd_textures", "hd_textures", "2.1", "hd-textures-2.1",
        "https://github.com/Mauryln/Bakugan-Battle-Brawlers-PS3-Mods/releases/download/hd-textures-2.1/bakugan-hd-textures-2.1.zip",
        "",
        "937e4791a5b0958ef953748a80ba5f8872a90b1dbfc29ba01d5347d64f32e7ed",
        "https://github.com/Mauryln/Bakugan-Battle-Brawlers-PS3-Mods/releases/tag/hd-textures-2.1",
        "hd_textures", "hd_textures/", "1.5.2.9",
        "Pack de texturas HD", "HD Texture Pack",
        "Interfaz 2D, fuentes, retratos y fondos escalados a 4K. Opcional; puedes activarlo o desactivarlo desde Ajustes o Mods.",
        "4K upscaled 2D UI, fonts, portraits and backgrounds. Optional; toggle it from Settings or Mods.",
        503, false, true
    });
    mods.push_back({
        "ds_music", "ds_music", "1.0", "ds-music-1.0",
        "https://github.com/Mauryln/Bakugan-Battle-Brawlers-PS3-Mods/releases/download/ds-music-1.0/bakugan-ds-music-1.0.zip",
        "",
        "1d6458e490c1a5602d7493ffd229afb40a21868a20bdb5c16a389ecd494eb126",
        "https://github.com/Mauryln/Bakugan-Battle-Brawlers-PS3-Mods/releases/tag/ds-music-1.0",
        "ds_music", "ds_music/", "1.5.2.9",
        "Banda sonora de Nintendo DS", "Nintendo DS Soundtrack",
        "Sustituye la música de menús, mapa, tienda, parque, Mi habitación y arenas por la versión de Nintendo DS. Voces y efectos intactos.",
        "Replaces music in menus, map, shop, park, My Room and battle arenas with the Nintendo DS soundtrack. Voices and SFX stay intact.",
        265, false, true
    });
    mods.push_back({
        "save_editor", "save_editor", "1.1", "save-editor-1.1",
        "https://github.com/Mauryln/Bakugan-Battle-Brawlers-PS3-Mods/releases/download/save-editor-1.1/bakugan-save-editor-1.1.zip",
        "",
        "2f9c502238beb999b5683a2db61b2409541690f94f06de48a6abc674dee50752",
        "https://github.com/Mauryln/Bakugan-Battle-Brawlers-PS3-Mods/releases/tag/save-editor-1.1",
        "save_editor", "", "",
        "Editor de partidas", "Save Editor",
        "Edita BP, Bakugan, estadísticas, cartas y desbloqueos con copia de seguridad automática. Cierra el juego antes de guardar.",
        "Edit BP, Bakugan, stats, cards and unlocks with automatic backup. Close the game before saving.",
        11, false, true
    });
    mods.push_back({
        "white_naga", "white_naga", "1.2", "white-naga-1.2",
        "https://github.com/Mauryln/Bakugan-Battle-Brawlers-PS3-Mods/releases/download/white-naga-1.2/bakugan-white-naga-1.2.zip",
        "",
        "7f772309d46afd084e4b231798368a9d31457bd103a7f93fe04d3335c68ac212",
        "https://github.com/Mauryln/Bakugan-Battle-Brawlers-PS3-Mods/releases/tag/white-naga-1.2",
        "white_naga", "white_naga/", "1.5.3",
        "White Naga jugable", "Playable White Naga",
        "Añade a White Naga (Darkus, especie 66, ranura 38 de la tienda, 500 BP, 470 G) con esfera, apertura y retrato propios (PAL BLES00758 y NTSC-U BLUS30356).",
        "Adds playable White Naga (Darkus, species 66, shop slot 38, 500 BP, 470 G) with custom sphere, opening and portrait (PAL BLES00758 and NTSC-U BLUS30356).",
        2, false, true, true
    });
    mods.push_back({
        "alice_hal_g", "extra_players", "1.1", "alice-hal-g-1.1",
        "https://github.com/Mauryln/Bakugan-Battle-Brawlers-PS3-Mods/releases/download/alice-hal-g-1.1/bakugan-alice-hal-g-1.1.zip",
        "",
        "34a31ad981700a66ba990d209389cc53eadde7ab9f2c0003477380c08a085856",
        "https://github.com/Mauryln/Bakugan-Battle-Brawlers-PS3-Mods/releases/tag/alice-hal-g-1.1",
        "alice_hal_g", "alice_hal_g/", "1.5.3",
        "Alice y Hal-G jugables", "Playable Alice & Hal-G",
        "Añade a Alice y Hal-G como personajes seleccionables en la Arena de batalla con voces (PAL BLES00758 y NTSC-U BLUS30356).",
        "Adds Alice and Hal-G as selectable Battle Arena characters with voices (PAL BLES00758 and NTSC-U BLUS30356).",
        21, false, true, true
    });
    mods.push_back({
        "female_mc", "female_mc", "1.1", "", "", "", "",
        "https://github.com/Mauryln/Bakugan-Battle-Brawlers-PS3-Mods",
        "female_mc", "female_mc/", "1.5.3.3",
        "Protagonista femenina", "Female Protagonist",
        "Sustituye al protagonista editable por una protagonista femenina con 24 selectores, color por atributo, animaciones ajustadas y voces en los 7 idiomas. No modifica partidas ni archivos originales.",
        "Replaces the editable protagonist with a female protagonist with all 24 selectors, attribute colors, adapted animations and voices in the 7 languages. Saves and original files stay untouched.",
        46, true, true
    });
    mods.push_back({
        "online_multiplayer", "online_multiplayer", "", "", "", "", "", "",
        "online_multiplayer", "", "1.5.3",
        "Multijugador Online (Beta)", "Online Multiplayer (Beta)",
        "Battle Arena online (Internet/LAN) con salas públicas o privadas y mando independiente para J2. Pide admin (UAC) 1 vez para Firewall y sustituye Mi sala mientras está activo.",
        "Online Battle Arena (Internet/LAN) with public/private rooms and independent P2 controller. Requests admin (UAC) once for Firewall and replaces My Room while enabled.",
        0, false, true, false
    });
    mods.push_back({
        "anime_cards", "anime_cards", "1.1", "anime-cards-1.1",
        "https://github.com/Mauryln/Bakugan-Battle-Brawlers-PS3-Mods/releases/download/anime-cards-1.1/bakugan-anime-cards-1.1.zip",
        "",
        "1ba8e64515bf66cc555780fe9a780144fb011b10880ed60781935d4fe3eb628b",
        "https://github.com/Mauryln/Bakugan-Battle-Brawlers-PS3-Mods/releases/tag/anime-cards-1.1",
        "anime_cards", "anime_cards/", "1.5.3.2",
        "Cartas del anime", "Anime Cards",
        "Elige un diseño y pulsa Guardar o Jugar. Anime y Anime HD incluyen el frente de la carta Gate. Actualizable desde Mods.",
        "Choose a design and press Save or Play. Anime and Anime HD include the Gate Card front. Updatable from Mods.",
        9, false, true
    });
    mods.push_back({
        "challenge_mode", "challenge_mode", "1.1", "challenge-mode-1.1",
        "https://github.com/Mauryln/Bakugan-Battle-Brawlers-PS3-Mods/releases/download/challenge-mode-1.1/bakugan-challenge-mode-1.1.zip",
        "",
        "7373d7181f6de9e75953ab0014167031d36e441922c23f8875cc72b137977da2",
        "https://github.com/Mauryln/Bakugan-Battle-Brawlers-PS3-Mods/releases/tag/challenge-mode-1.1",
        "challenge_mode", "challenge_mode/", "1.5.3",
        "Dificultades", "Difficulty Modes",
        "Modo Hard con progresión por torneo, precios x1.5, rivales más fuertes e IA difícil. Nuzlocke y Randomlock se activarán en la v1.2.",
        "Hard mode with per-tournament progression, 1.5x prices, stronger opponents and Hard AI. Nuzlocke and Randomlock unlock in v1.2.",
        0, false, true
    });
    mods.push_back({
        "themes", "plugin", "1.0", "themes-1.0",
        "https://github.com/Mauryln/Bakugan-Battle-Brawlers-PS3-Mods/releases/download/themes-1.0/bakugan-themes-1.0.zip",
        "",
        "b60f903b155f52229c942f99af53b61cdda4b7b263fb2e89447ec2863b947472",
        "https://github.com/Mauryln/Bakugan-Battle-Brawlers-PS3-Mods/releases/tag/themes-1.0",
        "themes", "themes/", "1.5.3.2",
        "Temas del launcher", "Launcher themes",
        "Añade temas visuales al launcher. Incluye Tokyo Night y Tokyo Night Storm; se actualiza sin recompilar el launcher.",
        "Adds visual themes to the launcher. Includes Tokyo Night and Tokyo Night Storm; updates without rebuilding the launcher.",
        1, false, true
    });
    return mods;
}

inline bool parse_mod_object(detail::JsonCursor &cur, ModEntry &entry) {
    entry = ModEntry{};
    if (!cur.consume('{'))
        return false;
    if (cur.consume('}'))
        return false;
    for (;;) {
        std::string key;
        if (!cur.parse_string(key) || !cur.consume(':'))
            return false;
        std::string sval;
        int ival = 0;
        bool bval = false;
        if (key == "id") {
            if (!cur.parse_string(entry.id)) return false;
        } else if (key == "kind") {
            if (!cur.parse_string(entry.kind)) return false;
        } else if (key == "version") {
            if (!cur.parse_string(entry.version)) return false;
        } else if (key == "tag") {
            if (!cur.parse_string(entry.tag)) return false;
        } else if (key == "url") {
            if (!cur.parse_string(entry.url)) return false;
        } else if (key == "gamebanana_url") {
            if (!cur.parse_string(entry.gamebanana_url)) return false;
        } else if (key == "fallback_urls") {
            if (!cur.consume('[')) return false;
            if (!cur.consume(']')) {
                for (;;) {
                    std::string fb;
                    if (!cur.parse_string(fb)) return false;
                    if (!fb.empty())
                        entry.fallback_urls.push_back(std::move(fb));
                    if (cur.consume(']')) break;
                    if (!cur.consume(',')) return false;
                }
            }
        } else if (key == "b2_url") {
            std::string ignored_b2;
            if (!cur.parse_string(ignored_b2)) return false;
        } else if (key == "sha256") {
            if (!cur.parse_string(entry.sha256)) return false;
        } else if (key == "page") {
            if (!cur.parse_string(entry.page)) return false;
        } else if (key == "install_dir") {
            if (!cur.parse_string(entry.install_dir)) return false;
        } else if (key == "zip_prefix") {
            if (!cur.parse_string(entry.zip_prefix)) return false;
        } else if (key == "min_port_version") {
            if (!cur.parse_string(entry.min_port_version)) return false;
        } else if (key == "name_es") {
            if (!cur.parse_string(entry.name_es)) return false;
        } else if (key == "name_en") {
            if (!cur.parse_string(entry.name_en)) return false;
        } else if (key == "desc_es") {
            if (!cur.parse_string(entry.desc_es)) return false;
        } else if (key == "desc_en") {
            if (!cur.parse_string(entry.desc_en)) return false;
        } else if (key == "size_mb") {
            if (!cur.parse_int(ival)) return false;
            entry.size_mb = std::max(0, ival);
        } else if (key == "pal_only") {
            if (!cur.parse_bool(bval)) return false;
            entry.pal_only = bval;
        } else if (key == "enabled") {
            if (!cur.parse_bool(bval)) return false;
            entry.enabled = bval;
        } else {
            if (!cur.skip_value())
                return false;
        }
        (void)sval;
        if (cur.consume('}'))
            break;
        if (!cur.consume(','))
            return false;
    }
    entry.sha256 = detail::to_lower_str(entry.sha256);
    if (entry.install_dir.empty())
        entry.install_dir = entry.id;
    return true;
}

inline bool is_valid_entry(const ModEntry &e) {
    if (!is_safe_id(e.id) || !is_safe_id(e.install_dir))
        return false;
    if (!is_safe_zip_prefix(e.zip_prefix))
        return false;
    if (!is_valid_sha256(e.sha256))
        return false;
    if (!e.url.empty() && !is_safe_download_url(e.url))
        return false;
    if (!e.gamebanana_url.empty() && !is_safe_download_url(e.gamebanana_url))
        return false;
    for (const auto &fb : e.fallback_urls) {
        if (!fb.empty() && !is_safe_download_url(fb))
            return false;
    }
    if (!e.page.empty() && !is_safe_download_url(e.page))
        return false;
    return true;
}

inline bool parse_catalog_json(std::string_view json, std::vector<ModEntry> &out) {
    out.clear();
    // Strip UTF-8 BOM if present.
    if (json.size() >= 3 && static_cast<unsigned char>(json[0]) == 0xEF &&
        static_cast<unsigned char>(json[1]) == 0xBB &&
        static_cast<unsigned char>(json[2]) == 0xBF) {
        json.remove_prefix(3);
    }
    detail::JsonCursor cur(json);
    if (!cur.consume('{'))
        return false;
    if (cur.consume('}'))
        return false;
    bool found_mods = false;
    int format = 1;
    for (;;) {
        std::string key;
        if (!cur.parse_string(key) || !cur.consume(':'))
            return false;
        if (key == "format") {
            if (!cur.parse_int(format) || format != 1)
                return false;
        } else if (key == "mods") {
            found_mods = true;
            if (!cur.consume('['))
                return false;
            if (!cur.consume(']')) {
                for (;;) {
                    ModEntry entry;
                    if (!parse_mod_object(cur, entry))
                        return false;
                    if (is_valid_entry(entry))
                        out.push_back(std::move(entry));
                    if (cur.consume(']'))
                        break;
                    if (!cur.consume(','))
                        return false;
                }
            }
        } else {
            if (!cur.skip_value())
                return false;
        }
        if (cur.consume('}'))
            break;
        if (!cur.consume(','))
            return false;
    }
    return found_mods;
}

inline std::vector<ModEntry> merge_catalog(const std::vector<ModEntry> &remote) {
    std::vector<ModEntry> merged = builtin_catalog();
    for (const auto &r : remote) {
        // Older catalogs advertise the legacy D00 pack as coming soon.
        if (r.id == "female_mc" || r.kind == "female_mc" || detail::iequals(r.install_dir, "female_mc")) {
            if (r.id != "female_mc" || r.kind != r.id || r.install_dir != r.id ||
                r.zip_prefix != "female_mc/" ||
                (!r.pal_only && (r.min_port_version != female_mc_port || compare_versions_newer("1.3", r.version))) ||
                !is_port_compatible(r, female_mc_port) ||
                r.version.empty() || compare_versions_newer("1.1", r.version) ||
                (!candidate_download_urls(r).empty() && r.sha256.empty()))
                continue;
        }
        if (!is_valid_entry(r))
            continue;
        auto it = std::find_if(merged.begin(), merged.end(),
                               [&](const ModEntry &m) { return m.id == r.id; });
        if (it != merged.end()) {
            ModEntry updated = r;
            updated.builtin = true;
            if (updated.gamebanana_url.empty()) updated.gamebanana_url = it->gamebanana_url;
            if (updated.fallback_urls.empty()) updated.fallback_urls = it->fallback_urls;
            if (updated.kind.empty()) updated.kind = it->kind;
            if (updated.install_dir.empty()) updated.install_dir = it->install_dir;
            if (updated.name_es.empty()) updated.name_es = it->name_es;
            if (updated.name_en.empty()) updated.name_en = it->name_en;
            if (updated.desc_es.empty()) updated.desc_es = it->desc_es;
            if (updated.desc_en.empty()) updated.desc_en = it->desc_en;
            *it = std::move(updated);
        } else {
            ModEntry added = r;
            added.builtin = false;
            merged.push_back(std::move(added));
        }
    }
    return merged;
}

inline InstalledMeta read_installed_meta(const std::filesystem::path &mod_dir) {
    InstalledMeta meta;
    std::error_code ec;
    if (mod_dir.empty() || !std::filesystem::is_directory(mod_dir, ec))
        return meta;

    const auto mv_path = mod_dir / L".mod_version";
    if (std::filesystem::is_regular_file(mv_path, ec)) {
        std::istringstream iss(detail::read_small_file(mv_path, 4096));
        std::string line;
        while (std::getline(iss, line)) {
            if (!line.empty() && line.back() == '\r')
                line.pop_back();
            if (line.rfind("version=", 0) == 0)
                meta.version = detail::trim(line.substr(8));
            else if (line.rfind("sha256=", 0) == 0)
                meta.sha256 = detail::to_lower_str(detail::trim(line.substr(7)));
        }
        if (!meta.version.empty() || !meta.sha256.empty())
            meta.installed = true;
    }

    if (meta.sha256.empty()) {
        const auto inst_path = mod_dir / L".installed";
        if (std::filesystem::is_regular_file(inst_path, ec)) {
            const std::string sha = detail::to_lower_str(detail::trim(detail::read_small_file(inst_path, 256)));
            if (!sha.empty() && is_valid_sha256(sha)) {
                meta.sha256 = sha;
                meta.installed = true;
            }
        }
    }

    if (meta.version.empty()) {
        const auto mod_json = mod_dir / L"mod.json";
        if (std::filesystem::is_regular_file(mod_json, ec)) {
            const std::string ver = detail::extract_json_string_simple(detail::read_small_file(mod_json, 8192), "version");
            if (!ver.empty()) {
                meta.version = ver;
                meta.installed = true;
            }
        }
    }

    if (meta.version.empty()) {
        const auto manifest_json = mod_dir / L"manifest.json";
        if (std::filesystem::is_regular_file(manifest_json, ec)) {
            const std::string ver = detail::extract_json_string_simple(detail::read_small_file(manifest_json, 8192), "version");
            if (!ver.empty()) {
                meta.version = ver;
                if (!meta.installed) meta.installed = true;
            }
        }
    }

    return meta;
}

inline bool write_installed_meta(const std::filesystem::path &mod_dir,
                                 std::string_view version,
                                 std::string_view sha256) {
    std::error_code ec;
    std::filesystem::create_directories(mod_dir, ec);
    if (ec)
        return false;
    const std::string sha_lower = detail::to_lower_str(sha256);
    {
        std::ofstream out(mod_dir / L".mod_version", std::ios::binary | std::ios::trunc);
        if (!out)
            return false;
        out << "version=" << version << "\n";
        out << "sha256=" << sha_lower << "\n";
        if (!out.good())
            return false;
    }
    if (!sha_lower.empty()) {
        // Keep .installed in sync so BakuganSetup.exe recognizes the installed SHA-256.
        std::ofstream out(mod_dir / L".installed", std::ios::binary | std::ios::trunc);
        if (out)
            out << sha_lower;
    }
    return true;
}

inline bool has_update(const ModEntry &entry, const InstalledMeta &local) {
    if (!local.installed || (entry.url.empty() && entry.gamebanana_url.empty()))
        return false;
    if (!local.version.empty() && !entry.version.empty())
        return compare_versions_newer(entry.version, local.version);
    if (local.version.empty() && !local.sha256.empty() && !entry.sha256.empty())
        return !detail::iequals(local.sha256, entry.sha256);
    return false;
}

inline std::vector<std::string> split_seen_ids(std::string_view csv) {
    std::vector<std::string> out;
    size_t start = 0;
    while (start <= csv.size()) {
        const size_t comma = csv.find(',', start);
        const std::string_view token = comma == std::string_view::npos
            ? csv.substr(start)
            : csv.substr(start, comma - start);
        const std::string trimmed = detail::trim(token);
        if (!trimmed.empty() && std::find(out.begin(), out.end(), trimmed) == out.end())
            out.push_back(trimmed);
        if (comma == std::string_view::npos)
            break;
        start = comma + 1;
    }
    return out;
}

inline std::string join_seen_ids(const std::vector<std::string> &ids) {
    std::string out;
    for (size_t i = 0; i < ids.size(); ++i) {
        if (i)
            out.push_back(',');
        out += ids[i];
    }
    return out;
}

inline bool is_new_mod(const ModEntry &entry, const std::vector<std::string> &seen_ids) {
    if (entry.builtin)
        return false;
    return std::find(seen_ids.begin(), seen_ids.end(), entry.id) == seen_ids.end();
}

} // namespace bakugan::mods
