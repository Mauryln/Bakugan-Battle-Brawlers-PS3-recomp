#include "d00_overlay.h"
#include "extra_players_mount.inc"
#include "extra_players_audio.h"
#include <cassert>
#include <cstdio>

int main(int argc, char **argv)
{
    const char *players = argc > 1 ? argv[1] : "analysis/alice_hal_g/players";
    const char *white = argc > 2 ? argv[2] : "mods/white-naga";
    using namespace bakugan;
    using namespace d00_detail;
    const std::string bin = "game/PS3_GAME/USRDIR/D00.BIN";
    extras::BattleAudio audio;
    assert(audio.init(players));
    extras::enabled = true;
    extras::team_for[0] = 5;
    extras::team_for[1] = 15;
    extras::selected[0] = extras::Alice;
    extras::selected[1] = extras::HalG;
    for (const auto* lang : audio.languages) {
        const std::string folder = std::string("/dev_bdvd/PS3_GAME/USRDIR/SOUND/") + lang;
        auto check = [&](const char* file, const char* actor, const char* cue) {
            const auto path = audio.lookup((folder + "/" + file).c_str());
            assert(std::filesystem::is_regular_file(path));
            assert(std::filesystem::path(path).filename() == cue);
            assert(std::filesystem::path(path).parent_path().filename() == lang);
            assert(std::filesystem::path(path).parent_path().parent_path().filename() == actor);
        };
        check("VCM0071.PAST", "alice", "reaction.past");
        check("VCM0072.PAST", "alice", "intro.past");
        check("VCM0753.PAST", "alice", "sorry.past");
        check("VCM0707.PAST", "hal_g", "taunt.past");
        check("VCM0118.PAST", "alice", "praise.past");
        check("VCM0630.PAST", "hal_g", "win.past");
        check("VCM0628.PAST", "hal_g", "intro.past");
        check("VCM0692.PAST", "alice", "throw.past");
        check("VCM0822.PAST", "alice", "praise.past");
        for (unsigned i = 0; i < 3; ++i) {
            for (auto file : {"VCM0692.PAST", "VCM0822.PAST"}) {
                const auto path = folder + "/" + file;
                std::atomic<unsigned>* turn = nullptr;
                auto stat = audio.lookup(path.c_str());
                assert(stat == audio.lookup(path.c_str(), &turn) && turn);
                ++*turn;
                assert(audio.lookup(path.c_str()) != stat);
                assert(std::filesystem::is_regular_file(stat));
            }
        }
        check("VCM0690.PAST", "hal_g", "challenge.past");
        check("VCM0820.PAST", "hal_g", "chuckle.past");
        for (auto file : {"VCM0682.PAST", "VCM0684.PAST", "VCM0688.PAST", "VCM0691.PAST"})
            assert(audio.lookup((folder + "/" + file).c_str()).empty());
    }
    unsigned patched = 0;
    for (const auto& slot : audio.slots) {
        const bool expected = slot.team == 5 || slot.team == 15;
        assert(audio.patch(slot.offset, nullptr, slot.size) == expected);
        if (!expected) continue;
        ++patched;
        std::vector<uint8_t> data(slot.size, 0xCC);
        auto split = data;
        assert(audio.patch(slot.offset, data.data(), data.size()));
        assert(audio.patch(slot.offset, split.data(), 21));
        assert(audio.patch(slot.offset+21, split.data()+21, split.size()-21));
        assert(split == data && !std::memcmp(data.data(), "SNDP", 4));
        assert(data[32] == 0xCC && read_be32(&data[20]) <= slot.size-48);
        assert(data[48+read_be32(&data[20])-15] == 1);
    }
    assert(patched == 224);
    extras::reset();
    assert(audio.lookup("/SOUND/ENGLISH/VCM0692.PAST").empty());
    puts("7 languages, 224 shared bank slices and VCM routing OK");
    for (const auto naga : {"", white, "mods/silent-naga"}) {
        D00Overlay archive;
        if (*naga) {
            assert(load_d00_overlay(bin, naga, archive));
        } else {
            assert(read_file_bytes(bin, archive.d00_bin));
        }
        const auto before = archive.d00_bin;
        const auto files = archive.virtual_files;
        assert(!mount_extra_players(archive, bin, "analysis/alice_hal_g/missing"));
        assert(before == archive.d00_bin);
        assert(mount_extra_players(archive, bin, players));
        for (unsigned m = 0; m < 33; ++m)
            assert(extras::from_jewls(m) == (m == 2 || (m >= 9 && m <= 21) ||
                                             m == 23 || m == 24 || m >= 28));
        const auto& after = archive.d00_bin;
        const auto offset = read_be32(&after[16]);
        assert(read_be32(&after[8]) == 5681);
        assert(offset == 32 + 5681 * 16);
        for (unsigned i = 0; i < 5557; ++i) {
            const auto row = 32 + i * 16;
            assert(!std::memcmp(&before[row + 8], &after[row + 8], 8));
            assert(!std::strcmp((const char*)&before.at(read_be32(&before[row])),
                                (const char*)&after.at(read_be32(&after[row]))));
            if (i >= 2321 && i <= 2328) continue;
            assert(read_be32(&before[row + 4]) == read_be32(&after[row + 4]));
            assert(read_be32(&before[read_be32(&before[16]) + 4*i]) == read_be32(&after[offset + 4*i]));
        }
        for (unsigned i = 0; i < files.size(); ++i)
            assert(files[i] == archive.virtual_files.at(i));
        for (unsigned i = 2321; i < 5681; ++i) {
            if (i > 2328 && i < 5557) continue;
            const auto row = 32 + i * 16;
            std::vector<uint8_t> source;
            const std::string name = i < 5557 ? "selector/" + std::to_string(i) + ".bin" : (const char*)&after.at(read_be32(&after[row]));
            assert(read_file_bytes(std::filesystem::path(players) / name, source));
            assert(source.size() == read_be32(&after[row + 4]));
            std::vector<uint8_t> data(source.size());
            size_t n = 0;
            assert(archive.read_virtual_arc(read_be32(&after[offset + 4*i]), data.data(), data.size(), n));
            assert(n == data.size() && data == source);
        }
        printf("5549 preserved, 8 selectors, 124 added (%s)\n", *naga ? naga : "base");
    }
}
