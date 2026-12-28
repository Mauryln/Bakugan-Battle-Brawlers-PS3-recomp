#include "autosave_flow.h"
#include "savedata_validation.h"

#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <vector>

namespace fs = std::filesystem;

static int failures = 0;

static void check(bool cond, const char* label) {
    if (!cond) {
        std::fprintf(stderr, "FAIL: %s\n", label);
        ++failures;
    }
}

static void write_player_bin(const fs::path& dir, size_t size, bool valid_magic,
                             uint32_t declared_size, uint8_t char_flag, uint32_t bp = 0) {
    fs::create_directories(dir);
    std::vector<uint8_t> data(size, 0u);
    if (size >= 12) {
        if (valid_magic) {
            data[0] = 'B';
            data[1] = 'K';
            data[2] = 'N';
            data[3] = 0x00;
            data[4] = 0x00;
            data[5] = 0x05;
            data[6] = 0x01;
        }
        data[8] = static_cast<uint8_t>((declared_size >> 24) & 0xFFu);
        data[9] = static_cast<uint8_t>((declared_size >> 16) & 0xFFu);
        data[10] = static_cast<uint8_t>((declared_size >> 8) & 0xFFu);
        data[11] = static_cast<uint8_t>(declared_size & 0xFFu);
    }
    if (size > 0x10u + 0x2AA4u) {
        data[0x10u + 0x2AA0u] = static_cast<uint8_t>((bp >> 24) & 0xFFu);
        data[0x10u + 0x2AA1u] = static_cast<uint8_t>((bp >> 16) & 0xFFu);
        data[0x10u + 0x2AA2u] = static_cast<uint8_t>((bp >> 8) & 0xFFu);
        data[0x10u + 0x2AA3u] = static_cast<uint8_t>(bp & 0xFFu);
    }
    if (size > 0x10u + 0x362Eu)
        data[0x10u + 0x362Eu] = char_flag;
    std::ofstream out(dir / "PLAYER.BIN", std::ios::binary | std::ios::trunc);
    out.write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()));
}

static std::vector<uint8_t> read_file_bytes(const fs::path& p) {
    std::vector<uint8_t> buf(0x3670u, 0u);
    std::ifstream in(p, std::ios::binary);
    in.read(reinterpret_cast<char*>(buf.data()), static_cast<std::streamsize>(buf.size()));
    return buf;
}

static std::vector<uint8_t> make_blank_template_story() {
    std::vector<uint8_t> story(bakugan::flow::kPlayerBinStoryBlockSize, 0u);
    for (size_t d = 0; d < bakugan::kPlayerBinStoryDeckCount; ++d) {
        const size_t base = bakugan::kPlayerBinStoryDecksOffset + d * bakugan::kPlayerBinStoryDeckStride;
        std::memset(story.data() + base, 0xFF, bakugan::kPlayerBinStoryDeckSentinelLen);
    }
    return story;
}

static std::vector<uint8_t> make_story_with_progress(uint32_t bp, bool with_name,
                                                     bool empty_decks, uint8_t roster_attr) {
    std::vector<uint8_t> story = make_blank_template_story();
    if (with_name) {
        story[1] = 'A';
        story[3] = 'B';
    }
    // Synthetic roster entry (non-zero Bakugan/attribute byte in roster region)
    story[0x20u] = roster_attr;
    story[0x24u] = 0x01u;
    if (!empty_decks) {
        story[bakugan::kPlayerBinStoryDecksOffset + 0] = 0x01u;
        story[bakugan::kPlayerBinStoryDecksOffset + 1] = roster_attr;
    }
    constexpr size_t kBpOff = bakugan::kPlayerBinStoryBpOffset;
    story[kBpOff + 0] = static_cast<uint8_t>((bp >> 24) & 0xFFu);
    story[kBpOff + 1] = static_cast<uint8_t>((bp >> 16) & 0xFFu);
    story[kBpOff + 2] = static_cast<uint8_t>((bp >> 8) & 0xFFu);
    story[kBpOff + 3] = static_cast<uint8_t>(bp & 0xFFu);
    return story;
}

static void write_player_bin_with_story(const fs::path& dir, uint8_t char_flag,
                                        const std::vector<uint8_t>& story) {
    fs::create_directories(dir);
    std::vector<uint8_t> data(0x3670u, 0u);
    data[0] = 'B'; data[1] = 'K'; data[2] = 'N';
    data[3] = 0x00; data[4] = 0x00; data[5] = 0x05; data[6] = 0x01;
    data[8] = 0x00; data[9] = 0x00; data[10] = 0x36; data[11] = 0x70;
    std::memcpy(data.data() + 0x10u + bakugan::flow::kPlayerBinStoryBodyOffset,
                story.data(), bakugan::flow::kPlayerBinStoryBlockSize);
    data[0x10u + 0x362Eu] = char_flag;
    std::ofstream out(dir / "PLAYER.BIN", std::ios::binary | std::ios::trunc);
    out.write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()));
}

int main() {
    const fs::path root = fs::temp_directory_path() / "bakugan_savedata_validation_test";
    std::error_code ec;
    fs::remove_all(root, ec);
    fs::create_directories(root, ec);

    // 1. Valid Story save with character flag = 1
    const fs::path valid_slot = root / "BLES00758-PLAYER-DATA-00";
    write_player_bin(valid_slot, 0x3670u, true, 0x3670u, 1u, 1000u);
    check(bakugan::validate_bakugan_save_slot(valid_slot.wstring(), "BLES00758-PLAYER-DATA-00", false).valid(),
          "valid Story slot passes normal load");
    check(bakugan::validate_bakugan_save_slot(valid_slot.wstring(), "BLES00758-PLAYER-DATA-00", true).valid(),
          "valid Story slot passes Battle Arena import");

    // 2. Missing PLAYER.BIN (stub with only PARAM.SFO + ICON0.PNG)
    const fs::path stub_slot = root / "BLES00758-PLAYER-DATA-01";
    fs::create_directories(stub_slot, ec);
    { std::ofstream(stub_slot / "PARAM.SFO") << "stub"; }
    { std::ofstream(stub_slot / "ICON0.PNG") << "icon"; }
    check(bakugan::validate_bakugan_save_slot(stub_slot.wstring(), "BLES00758-PLAYER-DATA-01", false).status ==
              bakugan::SaveSlotValidity::MissingPlayerBin,
          "missing PLAYER.BIN rejected on normal load");

    // 3. Corrupted / truncated PLAYER.BIN
    const fs::path bad_slot = root / "BLES00758-PLAYER-DATA-02";
    write_player_bin(bad_slot, 0x100u, true, 0x3670u, 0u);
    check(bakugan::validate_bakugan_save_slot(bad_slot.wstring(), "BLES00758-PLAYER-DATA-02", false).status ==
              bakugan::SaveSlotValidity::InvalidHeader,
          "truncated PLAYER.BIN rejected as InvalidHeader");

    // 4. Profile without Story character (body[0x362E] == 0):
    //    MUST BE ALLOWED on normal Title/Menu load (Battle Arena without Story),
    //    MUST BE REJECTED on Battle Arena character import (require_story_character = true)!
    const fs::path no_char_slot = root / "BLES00758-PLAYER-DATA-03";
    write_player_bin(no_char_slot, 0x3670u, true, 0x3670u, 0u);
    check(bakugan::validate_bakugan_save_slot(no_char_slot.wstring(), "BLES00758-PLAYER-DATA-03", false).valid(),
          "characterless profile ALLOWED on normal title load");
    check(bakugan::validate_bakugan_save_slot(no_char_slot.wstring(), "BLES00758-PLAYER-DATA-03", true).status ==
              bakugan::SaveSlotValidity::NoCharacter,
          "characterless profile REJECTED on Battle Arena char import");

    // 5. Silent atomic write + backup + safety guard against zeroed/unloaded Story block
    std::vector<uint8_t> live_story(bakugan::flow::kPlayerBinStoryBlockSize, 0u);
    check(!bakugan::flow::write_silent_player_bin(valid_slot.wstring(), "BLES00758-PLAYER-DATA-00",
                                                  live_story.data(), 5000u, 0x1234ull,
                                                  bakugan::flow::Trigger::BattleWinBp, 1u),
          "silent save refuses to clobber Story save with all-zero unloaded Story block");

    // BP sits at body + 0x2AA0 => story_block + (0x2AA0 - 0xB4) = story_block + 0x29EC
    constexpr size_t kStoryBpOff = 0x2AA0u - bakugan::flow::kPlayerBinStoryBodyOffset;
    live_story[kStoryBpOff + 0] = 0x00u;
    live_story[kStoryBpOff + 1] = 0x00u;
    live_story[kStoryBpOff + 2] = 0x13u;
    live_story[kStoryBpOff + 3] = 0x88u; // 5000 BP
    check(bakugan::flow::write_silent_player_bin(valid_slot.wstring(), "BLES00758-PLAYER-DATA-00",
                                                 live_story.data(), 5000u, 0x1234ull,
                                                 bakugan::flow::Trigger::BattleWinBp, 1u),
          "silent atomic save succeeds with valid live Story block");
    check(fs::is_regular_file(valid_slot / "PLAYER.BIN.bak", ec),
          "silent save creates PLAYER.BIN.bak backup");
    check(!fs::exists(valid_slot / "PLAYER.BIN.tmp", ec),
          "silent save cleans up temporary file");
    check(bakugan::validate_bakugan_save_slot(valid_slot.wstring(), "BLES00758-PLAYER-DATA-00", true).valid(),
          "silent save preserves header and body[0x362E] character flag");

    // Verify new BP was written to PLAYER.BIN and old BP preserved in PLAYER.BIN.bak
    auto read_bp = [](const fs::path& p) -> uint32_t {
        std::vector<uint8_t> buf(0x3670u);
        std::ifstream in(p, std::ios::binary);
        in.read(reinterpret_cast<char*>(buf.data()), static_cast<std::streamsize>(buf.size()));
        return (uint32_t(buf[0x2AB0]) << 24) | (uint32_t(buf[0x2AB1]) << 16) |
               (uint32_t(buf[0x2AB2]) << 8) | uint32_t(buf[0x2AB3]);
    };
    check(read_bp(valid_slot / "PLAYER.BIN") == 5000u, "PLAYER.BIN updated atomically to 5000 BP");
    check(read_bp(valid_slot / "PLAYER.BIN.bak") == 1000u, "PLAYER.BIN.bak preserves previous 1000 BP");

    // 6. AutosaveQueue coalescing, settle frames, video/overlay/in_flight guards
    bakugan::flow::AutosaveQueue q;
    check(q.enqueue(bakugan::flow::Trigger::BattleWinBp, 100u, 0u, 1000ull), "enqueue first trigger");
    check(!q.enqueue(bakugan::flow::Trigger::CutsceneExit, 100u, 2u, 1005ull), "coalesce second trigger");
    check(q.try_take(101u, false, false) == bakugan::flow::Trigger::None, "waits for settle_flips");
    check(q.try_take(102u, true, false) == bakugan::flow::Trigger::None, "blocked while video active");
    check(q.try_take(102u, false, true) == bakugan::flow::Trigger::None, "blocked while overlay open");
    uint32_t mask = 0;
    check(q.try_take(102u, false, false, &mask) == bakugan::flow::Trigger::CutsceneExit, "takes coalesced trigger");
    check(q.enqueue(bakugan::flow::Trigger::DeckChanged, 103u, 0u, 1020ull), "enqueue while in_flight");
    check(q.try_take(105u, false, false) == bakugan::flow::Trigger::None, "never overlaps while in_flight");
    q.finish();
    check(q.try_take(105u, false, false) == bakugan::flow::Trigger::DeckChanged, "runs after finish");
    q.finish();

    // 7. Session crash marker detection + clean shutdown
    const fs::path marker_dir = root / "flow_marker";
    check(!bakugan::flow::init_session_marker(marker_dir.wstring()), "first session is clean");
    check(bakugan::flow::init_session_marker(marker_dir.wstring()), "second session detects previous crash");
    check(bakugan::flow::previous_session_crashed(), "previous_session_crashed() is true");
    bakugan::flow::mark_clean_shutdown();
    check(!bakugan::flow::init_session_marker(marker_dir.wstring()), "clean shutdown clears crash state");
    bakugan::flow::mark_clean_shutdown();

    // 8. Non-zero blank template (216 0xFF deck sentinel bytes) must be rejected
    //    by write_silent_player_bin across all triggers and by Battle Arena import,
    //    while normal title load still allows a characterless slot.
    const auto blank_template = make_blank_template_story();
    const auto good_story = make_story_with_progress(12500u, true, false, 0x02u);
    const fs::path template_slot = root / "BLES00758-PLAYER-DATA-10";
    write_player_bin_with_story(template_slot, 1u, blank_template);
    check(bakugan::validate_bakugan_save_slot(template_slot.wstring(), "BLES00758-PLAYER-DATA-10", false).valid(),
          "template slot still allowed on normal title load");
    check(bakugan::validate_bakugan_save_slot(template_slot.wstring(), "BLES00758-PLAYER-DATA-10", true).status ==
              bakugan::SaveSlotValidity::NoCharacter,
          "template slot with stale char_flag=1 rejected on Battle Arena import");

    const fs::path guard_slot = root / "BLES00758-PLAYER-DATA-11";
    write_player_bin_with_story(guard_slot, 1u, good_story);
    const auto good_before = read_file_bytes(guard_slot / "PLAYER.BIN");
    for (auto trig : {bakugan::flow::Trigger::DeckChanged,
                      bakugan::flow::Trigger::CutsceneEnter,
                      bakugan::flow::Trigger::CutsceneExit,
                      bakugan::flow::Trigger::BattleWinBp,
                      bakugan::flow::Trigger::ShopSpendBp}) {
        check(!bakugan::flow::write_silent_player_bin(
                  guard_slot.wstring(), "BLES00758-PLAYER-DATA-11",
                  blank_template.data(), 0u, 0x41F3A311AF69BB1Eull, trig, 1u),
              "non-zero blank template rejected for every trigger");
    }
    check(read_file_bytes(guard_slot / "PLAYER.BIN") == good_before,
          "destination PLAYER.BIN preserved byte-for-byte after template rejection");
    check(!fs::exists(guard_slot / "PLAYER.BIN.bak", ec),
          "backup not created when template rejected before disk I/O");

    // 9. 60-flip deck transition to blank template via on_live_poll must NOT overwrite
    //    PLAYER.BIN or existing healthy PLAYER.BIN.bak.
    fs::copy_file(guard_slot / "PLAYER.BIN", guard_slot / "PLAYER.BIN.bak", ec);
    const auto bak_before = read_file_bytes(guard_slot / "PLAYER.BIN.bak");
    bakugan::flow::bind_active_slot(guard_slot.wstring(), "BLES00758-PLAYER-DATA-11", true);
    bakugan::flow::on_live_poll(15u, false, false, 12500u, 0x1111ull, good_story.data());
    bakugan::flow::on_live_poll(30u, false, false, 0u, 0x2222ull, blank_template.data());
    bakugan::flow::on_live_poll(75u, false, false, 0u, 0x2222ull, blank_template.data());
    bakugan::flow::on_live_poll(90u, false, false, 0u, 0x2222ull, blank_template.data());
    check(read_file_bytes(guard_slot / "PLAYER.BIN") == good_before,
          "60-flip poll with blank template preserves PLAYER.BIN byte-for-byte");
    check(read_file_bytes(guard_slot / "PLAYER.BIN.bak") == bak_before,
          "60-flip poll with blank template preserves PLAYER.BIN.bak byte-for-byte");

    // 10. Legitimate profiles with 0 BP, empty name, empty deck selection, or attribute change
    //     MUST be allowed to autosave.
    const fs::path zero_bp_slot = root / "BLES00758-PLAYER-DATA-12";
    write_player_bin_with_story(zero_bp_slot, 1u, good_story);
    const auto valid_zero_bp = make_story_with_progress(0u, false, true, 0x05u);
    check(bakugan::flow::write_silent_player_bin(
              zero_bp_slot.wstring(), "BLES00758-PLAYER-DATA-12",
              valid_zero_bp.data(), 0u, 0x3333ull,
              bakugan::flow::Trigger::ShopSpendBp, 1u),
          "valid profile with 0 BP, empty name, empty decks, and attribute change succeeds");
    check(read_bp(zero_bp_slot / "PLAYER.BIN") == 0u, "0 BP saved to PLAYER.BIN");
    check(read_bp(zero_bp_slot / "PLAYER.BIN.bak") == 12500u, "previous progress preserved in .bak");

    // Snapshot BP mismatch must be rejected without touching dst or bak.
    const auto zero_bp_dst_before = read_file_bytes(zero_bp_slot / "PLAYER.BIN");
    const auto zero_bp_bak_before = read_file_bytes(zero_bp_slot / "PLAYER.BIN.bak");
    check(!bakugan::flow::write_silent_player_bin(
              zero_bp_slot.wstring(), "BLES00758-PLAYER-DATA-12",
              valid_zero_bp.data(), 999u, 0x3333ull,
              bakugan::flow::Trigger::BattleWinBp, 1u),
          "snapshot BP mismatch rejected");
    check(read_file_bytes(zero_bp_slot / "PLAYER.BIN") == zero_bp_dst_before,
          "dst preserved byte-for-byte on snapshot BP mismatch");
    check(read_file_bytes(zero_bp_slot / "PLAYER.BIN.bak") == zero_bp_bak_before,
          "bak preserved byte-for-byte on snapshot BP mismatch");

    // 11. Slot switch discards pending queue/deck state so old profile cannot save into new slot.
    const fs::path slot_a = root / "BLES00758-PLAYER-DATA-13";
    const fs::path slot_b = root / "BLES00758-PLAYER-DATA-14";
    const auto story_a = make_story_with_progress(4000u, true, false, 0x01u);
    const auto story_b = make_story_with_progress(8000u, true, false, 0x04u);
    write_player_bin_with_story(slot_a, 1u, story_a);
    write_player_bin_with_story(slot_b, 1u, story_b);
    const auto slot_b_before = read_file_bytes(slot_b / "PLAYER.BIN");
    bakugan::flow::bind_active_slot(slot_a.wstring(), "BLES00758-PLAYER-DATA-13", true);
    bakugan::flow::on_live_poll(100u, false, false, 4000u, 0xAAAAull, story_a.data());
    bakugan::flow::on_live_poll(115u, false, false, 4000u, 0xBBBBull, story_a.data()); // pending deck change
    // Switch slot (even with is_load=false) -> must clear pending deck hash & queue!
    bakugan::flow::bind_active_slot(slot_b.wstring(), "BLES00758-PLAYER-DATA-14", false);
    bakugan::flow::on_live_poll(180u, false, false, 8000u, 0xBBBBull, story_b.data());
    check(read_file_bytes(slot_b / "PLAYER.BIN") == slot_b_before,
          "slot switch clears pending deck debounce and does not write into new slot");

    // 12. Backup failure (PLAYER.BIN.bak blocked by directory) must abort before modifying dst.
    const fs::path bak_fail_slot = root / "BLES00758-PLAYER-DATA-15";
    write_player_bin_with_story(bak_fail_slot, 1u, story_a);
    const auto bak_fail_before = read_file_bytes(bak_fail_slot / "PLAYER.BIN");
    fs::create_directory(bak_fail_slot / "PLAYER.BIN.bak", ec);
    check(!bakugan::flow::write_silent_player_bin(
              bak_fail_slot.wstring(), "BLES00758-PLAYER-DATA-15",
              story_b.data(), 8000u, 0xCCCCull,
              bakugan::flow::Trigger::BattleWinBp, 1u),
          "backup creation failure aborts autosave");
    check(read_file_bytes(bak_fail_slot / "PLAYER.BIN") == bak_fail_before,
          "PLAYER.BIN preserved byte-for-byte when backup fails");
    check(!fs::exists(bak_fail_slot / "PLAYER.BIN.tmp", ec) &&
              !fs::exists(bak_fail_slot / "PLAYER.BIN.bak.tmp", ec),
          "temporary files cleaned up on backup failure");

    // 13. Healthy .bak is never overwritten by a template PLAYER.BIN.
    const fs::path preserve_bak_slot = root / "BLES00758-PLAYER-DATA-16";
    write_player_bin_with_story(preserve_bak_slot, 1u, blank_template);
    // Seed a healthy .bak manually
    {
        std::ofstream out(preserve_bak_slot / "PLAYER.BIN.bak", std::ios::binary | std::ios::trunc);
        out.write(reinterpret_cast<const char*>(good_before.data()),
                  static_cast<std::streamsize>(good_before.size()));
    }
    check(bakugan::flow::write_silent_player_bin(
              preserve_bak_slot.wstring(), "BLES00758-PLAYER-DATA-16",
              story_b.data(), 8000u, 0xDDDDull,
              bakugan::flow::Trigger::BattleWinBp, 1u),
          "valid live story can still save over an empty template PLAYER.BIN");
    check(read_file_bytes(preserve_bak_slot / "PLAYER.BIN.bak") == good_before,
          "healthy PLAYER.BIN.bak preserved instead of overwritten by template PLAYER.BIN");

    // 14. Crash-recovery popup & banner localization for all 8 languages
    const struct { const char* env; bakugan::flow::FlowLang expected; } kLangCases[] = {
        {"en", bakugan::flow::FlowLang::En},
        {"es", bakugan::flow::FlowLang::Es},
        {"fr", bakugan::flow::FlowLang::Fr},
        {"de", bakugan::flow::FlowLang::De},
        {"it", bakugan::flow::FlowLang::It},
        {"nl", bakugan::flow::FlowLang::Nl},
        {"sv", bakugan::flow::FlowLang::Sv},
        {"pt-br", bakugan::flow::FlowLang::PtBr},
    };
    for (const auto& lc : kLangCases) {
        const auto resolved = bakugan::flow::resolve_flow_lang(lc.env, 0);
        check(resolved == lc.expected, "resolve_flow_lang matches all 8 languages");
        const char16_t* pop = bakugan::flow::crash_recovery_popup_text(resolved);
        size_t len = 0;
        while (pop && pop[len] != 0) ++len;
        check(len >= 60u && len <= 125u, "crash popup text fits in-place 0xE47 buffer");
        const wchar_t* ban = bakugan::flow::crash_recovery_banner_text(resolved);
        check(ban && ban[0] != 0, "crash banner text non-empty for all 8 languages");
    }

    fs::remove_all(root, ec);
    if (failures == 0) {
        std::printf("Savedata validation & autosave flow test: PASS (0 failures)\n");
        return 0;
    }
    std::fprintf(stderr, "Savedata validation & autosave flow test: FAIL (%d failures)\n", failures);
    return 1;
}
