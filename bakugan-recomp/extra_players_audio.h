#pragma once
#include "extra_players.h"
#include "d00_overlay.h"
#include <algorithm>
#include <cctype>

namespace bakugan::extras {
struct BattleAudio {
    struct Slot {
        uint32_t offset, size;
        unsigned language, team, event;
    };
    static constexpr const char* languages[] = {
        "ENGLISH", "GERMAN", "FRENCH", "SPANISH", "ITALIAN", "DUTCH", "SWEDISH"
    };
    static constexpr const char* events[2][4] = {
        {"praise", "reaction", "throw", "retry"},
        {"challenge", "chuckle", "select", "win"}
    };
    std::vector<Slot> slots;
    std::vector<uint8_t> clips[2][7][4];
    std::filesystem::path root;
    // Stat and open must see the same file. Only successful opens advance.
    std::atomic<unsigned> turns[2]{};
    bool alternate[7]{};

    bool init(const std::filesystem::path& path)
    {
        using namespace d00_detail;
        std::vector<uint8_t> data;
        if (!read_file_bytes(path / "battle_slots.bin", data) || data.size() != 11*7*256)
            return false;
        for (unsigned i = 0; i < 2; ++i)
            for (unsigned lang = 0; lang < 7; ++lang)
                for (unsigned event = 0; event < 4; ++event) {
                    auto file = path / (i ? "hal_g" : "alice") / languages[lang] /
                                (std::string(events[i][event]) + ".gv");
                    auto& bytes = clips[i][lang][event];
                    if (!read_file_bytes(file, bytes) || bytes.size() < 64 ||
                        std::memcmp(bytes.data(), "SNDP", 4)) return false;
                }
        for (size_t pos = 0; pos < data.size(); pos += 11) {
            const auto* src = data.data() + pos;
            Slot slot{read_be32(src), read_be32(src+4), src[8], src[9], src[10]};
            if (slot.language >= 7 || slot.team >= 16 || slot.event >= 4 ||
                slot.size < 64 || slot.size > 0x100000 || slot.size % 16) return false;
            if ((slot.team == 5 || slot.team == 15) &&
                clips[slot.team == 15][slot.language][slot.event].size() > slot.size)
                return false;
            slots.push_back(slot);
        }
        std::sort(slots.begin(), slots.end(), [](const Slot& a, const Slot& b) {
            return a.offset < b.offset;
        });
        for (unsigned i = 0; i < 7; ++i) {
            const auto folder = path / "alice" / languages[i];
            std::error_code ec;
            alternate[i] = std::filesystem::is_regular_file(folder / "encourage.past", ec) &&
                           std::filesystem::is_regular_file(folder / "great.past", ec) &&
                           std::filesystem::is_regular_file(folder / "intro.past", ec);
        }
        root = path;
        return true;
    }

    // PAL stores four fighters per PAR. Only touch the active fighter's
    // SNDP slices, including reads that split the header or sample data.
    bool patch(uint64_t offset, uint8_t* dest, size_t size) const
    {
        if (!enabled || slots.empty() || !size || offset >= slots.back().offset + slots.back().size ||
            offset + size <= slots.front().offset) return false;
        bool found = false;
        for (auto it = std::lower_bound(slots.begin(), slots.end(), offset,
                 [](const Slot& s, uint64_t start) { return s.offset + s.size <= start; });
             it != slots.end() && it->offset < offset + size; ++it) {
            unsigned actor = actor_for_deck(it->team);
            if (!actor) continue;
            found = true;
            if (!dest) return true;
            const auto& clip = clips[actor-1][it->language][it->event];
            const size_t length = clip.size();
            const uint64_t begin = std::max<uint64_t>(offset, it->offset);
            const uint64_t end = std::min<uint64_t>(offset+size, it->offset+it->size);
            for (auto pos = begin; pos < end; ++pos) {
                const size_t n = pos - it->offset;
                if (n >= 24 && n < 48) continue; // retain the lookup name
                uint8_t value = n < length ? clip[n] : 0;
                if (n >= 20 && n < 24) value = uint8_t((length - 48) >> ((23-n)*8));
                if (n == length - 15) value = 1;
                dest[pos-offset] = value;
            }
        }
        return found;
    }

    // Use only the game's stream events. A second playback from a motion
    // callback would overlap the introduction and bypass the game mixer.
    static const char* event_for(unsigned actor, unsigned id)
    {
        if (actor == Alice) {
            switch (id) {
            case 70: case 71: return "reaction";
            case 72: return "select"; // Alice greets the opponent
            case 118: case 119: case 120: case 202: return "praise";
            case 166: case 167: return "sorry";
            case 168: case 223: return "retry";
            case 692: return "throw";       // BS, launch
            case 822: return "praise";      // PO, stand
            case 709: case 787: return "exit";
            case 728: case 805: return "reaction";
            case 753: return "sorry";
            case 770: case 839: case 856: case 873: return "retry";
            default:
                if (id >= 942 && id <= 946) return id % 2 ? "sorry" : "reaction";
                if (id >= 1041 && id <= 1045) return "praise";
            }
        } else if (actor == HalG) {
            switch (id) {
            case 626: case 627: return "select";
            case 628: return "intro";
            case 630: case 632: return "win";
            case 631: return "taunt";
            case 633: case 634: case 635: return "challenge";
            case 690: return "challenge";
            case 820: return "chuckle";
            case 707: return "taunt";
            case 785: return "win";
            case 726: case 751: case 803: return "chuckle";
            case 768: case 837: case 854: case 871: return "challenge";
            default:
                if (id >= 932 && id <= 936) return "chuckle";
                if (id >= 1031 && id <= 1035) return id % 2 ? "taunt" : "challenge";
            }
        }
        return nullptr;
    }

    std::string lookup(const char* guest, std::atomic<unsigned>** turn = nullptr)
    {
        if (turn) *turn = nullptr;
        if (!enabled || root.empty()) return {};
        std::string name(guest);
        for (auto& c : name) c = c == '\\' ? '/' : char(std::toupper((unsigned char)c));
        const auto start = name.rfind("/VCM");
        if (start == std::string::npos || name.size() != start + 13 ||
            name.substr(start+8) != ".PAST") return {};
        unsigned id = 0;
        for (size_t j = start+4; j < start+8; ++j) {
            if (name[j] < '0' || name[j] > '9') return {};
            id = id*10 + name[j]-'0';
        }
        const char* cue = nullptr;
        unsigned actor = Base;
        for (unsigned team : {5u, 15u}) {
            actor = actor_for_deck(team);
            cue = event_for(actor, id);
            if (cue) break;
        }
        if (!cue) return {};
        for (unsigned i = 0; i < 7; ++i) {
            const auto* lang = languages[i];
            if (name.find(std::string("/") + lang + "/VCM") == std::string::npos) continue;
            if (actor == Alice && alternate[i]) {
                if (id == 72) cue = "intro";
                if (id == 692 || id == 822) {
                    static constexpr const char* variants[2][3] = {
                        {"throw", "encourage", "retry"},
                        {"praise", "reaction", "great"}
                    };
                    const unsigned row = id == 822;
                    cue = variants[row][turns[row].load() % 3];
                    if (turn) *turn = &turns[row];
                }
            }
            return (root / (actor == Alice ? "alice" : "hal_g") / lang /
                    (std::string(cue) + ".past")).string();
        }
        return {};
    }
};
}
