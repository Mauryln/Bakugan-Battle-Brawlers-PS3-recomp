#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include "online_overlay.h"
#include "bakugan_ui_assets.h"
#include "ps3emu/host_input.h"

#define STB_IMAGE_IMPLEMENTATION
#define STBI_NO_STDIO
#define STBI_ONLY_PNG
#include "stb_image.h"

#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <string>
#include <vector>

// Stubs for OnlineOverlayTest (no D3D12/sockets/SDL needed).
static int g_test_audio_muted = 0;
static int g_test_render_paused = 0;
extern "C" void cellAudio_set_host_muted(int muted) { g_test_audio_muted = muted; }
extern "C" void rsx_d3d12_backend_set_render_paused(int paused) { g_test_render_paused = paused; }
bool bakugan_online_start_host(bool) { return true; }
void bakugan_online_stop_all() {}
HWND bakugan_overlay_hwnd() { return nullptr; }
bool bakugan_input_j1_pad_snapshot(ps3_host_pad_report *) { return false; }

namespace lobby {
UiSnapshot ui_snapshot() { return {}; }
void ui_decide_request(uint64_t, bool) {}
void ui_kick_seat(int) {}
bool ui_start_guest(const std::wstring &, const std::string &, const std::string &, uintptr_t) { return true; }
void ui_set_host_in_arena(bool) {}
void ui_set_host_match_status(bool) {}
void ui_refresh_host_firewall() {}
void ui_set_guest_streaming_callback(void (*)(bool)) {}
std::wstring sunshine_exe_path() { return {}; }
} // namespace lobby

static std::string find_vfs_root_with_d00() {
    namespace fs = std::filesystem;
    std::error_code ec;
    const fs::path cwd = fs::current_path(ec);
    const std::vector<fs::path> bases = {
        cwd,
        cwd / "..",
        cwd / ".." / "..",
        cwd / ".." / ".." / "..",
    };
    for (const auto &b : bases) {
        const fs::path cand = b / "game" / "PS3_GAME" / "USRDIR" / "D00.BIN";
        if (fs::is_regular_file(cand, ec)) {
            return (b / "game").string();
        }
    }
    return {};
}

static void test_segs_descriptor_order() {
    // One uncompressed chunk with comp_sz != raw_sz proves we read raw_sz at +2, not +0.
    // Header (16 bytes): "segs", ver=5, count=1, total=4, pad=0
    // Entry (8 bytes): comp_sz=999 (ignored when uncompressed), raw_sz=4, off=24 (even = raw)
    std::vector<uint8_t> buf = {
        's', 'e', 'g', 's', 0x00, 0x05, 0x00, 0x01,
        0x00, 0x00, 0x00, 0x04, 0x00, 0x00, 0x00, 0x00,
        0x03, 0xE7, 0x00, 0x04, 0x00, 0x00, 0x00, 0x18,
        0xDE, 0xAD, 0xBE, 0xEF,
    };
    auto dec = bakugan::ui::decompress_segs(buf.data(), buf.size());
    assert(dec.size() == 4);
    assert(dec[0] == 0xDE && dec[1] == 0xAD && dec[2] == 0xBE && dec[3] == 0xEF);
}

static void test_real_main_256_atlases() {
    const std::string vfs_root = find_vfs_root_with_d00();
    if (vfs_root.empty()) {
        std::puts("OnlineOverlayTest: D00.BIN not present, skipping disc atlas check");
        return;
    }
    auto atlases = bakugan::ui::load_disc_ui_atlases(vfs_root.c_str(), "");
    assert(atlases.loaded);
    assert(atlases.menu_bar_blue.valid());
    assert(atlases.menu_bar_gray.valid());
    assert(atlases.timer_ring_blue.valid());
    assert(atlases.timer_ring_silver.valid());
    assert(atlases.menu_bar_blue.width == 483 && atlases.menu_bar_blue.height == 93);
    assert(atlases.menu_bar_gray.width == 483 && atlases.menu_bar_gray.height == 93);
    assert(atlases.timer_ring_blue.width == 434 && atlases.timer_ring_blue.height == 444);
    assert(atlases.timer_ring_silver.width == 487 && atlases.timer_ring_silver.height == 482);

    auto px = [](const bakugan::ui::ImageRgba &img, int x, int y) {
        return img.bgra.data() + (size_t(y) * size_t(img.width) + size_t(x)) * 4u;
    };

    // Center of frames and circular rings must be transparent (real cutout alpha).
    const uint8_t *bc = px(atlases.menu_bar_blue, 240, 46);
    const uint8_t *gc = px(atlases.menu_bar_gray, 240, 46);
    const uint8_t *rbc = px(atlases.timer_ring_blue, 217, 222);
    const uint8_t *rsc = px(atlases.timer_ring_silver, 243, 241);
    assert(bc[3] == 0);
    assert(gc[3] == 0);
    assert(rbc[3] == 0);
    assert(rsc[3] == 0);

    // Metallic blue rim (top edge) must be opaque and distinctly blue (B > R).
    int blue_rim_hits = 0;
    for (int x = 60; x < 420; x += 8) {
        const uint8_t *p = px(atlases.menu_bar_blue, x, 10);
        if (p[3] > 200 && p[0] > p[2] + 40) ++blue_rim_hits;
    }
    assert(blue_rim_hits > 10);

    // Metallic gray rim (top edge) must be opaque and neutral gray.
    int gray_rim_hits = 0;
    for (int x = 60; x < 420; x += 8) {
        const uint8_t *p = px(atlases.menu_bar_gray, x, 10);
        const int diff = p[0] > p[2] ? int(p[0]) - int(p[2]) : int(p[2]) - int(p[0]);
        if (p[3] > 200 && diff < 25) ++gray_rim_hits;
    }
    assert(gray_rim_hits > 10);

    for (int i = 0; i < 4; ++i) {
        assert(atlases.player_badges[i].valid());
    }
}

static void test_localization() {
    using namespace bakugan::online_ui;
    assert(resolve_ui_language("en", LANG_SPANISH) == UiLang::En);
    assert(resolve_ui_language("1", LANG_SPANISH) == UiLang::En);
    assert(resolve_ui_language("es", LANG_ENGLISH) == UiLang::Es);
    assert(resolve_ui_language("3", LANG_ENGLISH) == UiLang::Es);
    assert(resolve_ui_language("fr", LANG_ENGLISH) == UiLang::Fr);
    assert(resolve_ui_language("de", LANG_ENGLISH) == UiLang::De);
    assert(resolve_ui_language("it", LANG_ENGLISH) == UiLang::It);
    assert(resolve_ui_language("", LANG_SPANISH) == UiLang::Es);
    assert(resolve_ui_language("", LANG_ENGLISH) == UiLang::En);

    assert(std::wcscmp(ui_text(UiLang::En).main_menu_label, L"MULTIPLAYER") == 0);
    assert(std::wcscmp(ui_text(UiLang::En).main_menu_desc, L"Play Battle Arena online with friends.") == 0);
    assert(std::wcscmp(ui_text(UiLang::Es).main_menu_label, L"MULTIJUGADOR") == 0);
    assert(std::wcscmp(ui_text(UiLang::Es).main_menu_desc, L"Juega Arena de batalla online con amigos.") == 0);
    assert(std::wcscmp(ui_text(UiLang::Fr).main_menu_label, L"MULTIJOUEUR") == 0);
    assert(std::wcscmp(ui_text(UiLang::De).main_menu_label, L"MEHRSPIELER") == 0);
    assert(std::wcscmp(ui_text(UiLang::It).main_menu_label, L"MULTIGIOCATORE") == 0);
}

static uint64_t rsx_ui_tex_content_hash_dxt5(const uint8_t *l0, uint32_t w, uint32_t h, uint32_t base_fmt) {
    auto fnv = [](uint64_t hval, const uint8_t *p, size_t n) {
        for (size_t i = 0; i < n; ++i) {
            hval ^= uint64_t(p[i]);
            hval *= 0x100000001b3ULL;
        }
        return hval;
    };
    const uint8_t hdr[12] = {
        uint8_t(w), uint8_t(w >> 8), uint8_t(w >> 16), uint8_t(w >> 24),
        uint8_t(h), uint8_t(h >> 8), uint8_t(h >> 16), uint8_t(h >> 24),
        uint8_t(base_fmt), uint8_t(base_fmt >> 8), uint8_t(base_fmt >> 16), uint8_t(base_fmt >> 24),
    };
    uint64_t hv = fnv(0xcbf29ce484222325ULL, hdr, sizeof hdr);
    const size_t tight = size_t((w + 3u) / 4u) * 16u;
    const uint32_t rows = (h + 3u) / 4u;
    return fnv(hv, l0, tight * size_t(rows));
}

static void test_main_16_runtime_patch() {
    using namespace bakugan::ui;
    assert(std::wcscmp(main_16_multiplayer_label_for_hash(0xaebae7ec12dc387cULL), L"MULTIPLAYER") == 0);
    assert(std::wcscmp(main_16_multiplayer_label_for_hash(0x453e68e4dd5ce804ULL), L"MULTIJUGADOR") == 0);
    assert(std::wcscmp(main_16_multiplayer_label_for_hash(0x7cd495ca0ecf91bcULL), L"MULTIJOUEUR") == 0);
    assert(std::wcscmp(main_16_multiplayer_label_for_hash(0x63451bdfa11bf658ULL), L"MEHRSPIELER") == 0);
    assert(std::wcscmp(main_16_multiplayer_label_for_hash(0xc9d9de314c71ae8eULL), L"MULTIGIOCATORE") == 0);
    assert(main_16_multiplayer_label_for_hash(0x1234567890abcdefULL) == nullptr);

    // Build a synthetic 1024x1024 DXT5 buffer (transparent everywhere except a bright marker
    // in Row 2 y=96..99 and Row 4 y=184..187) and run patch_main_16_gtf_override for EN.
    std::vector<uint8_t> dxt5(256u * 256u * 16u, 0);
    auto set_opaque_block = [&](uint32_t bx, uint32_t by) {
        uint8_t *blk = dxt5.data() + (size_t(by) * 256u + size_t(bx)) * 16u;
        blk[0] = 255; blk[1] = 255;
        blk[8] = 0xFF; blk[9] = 0xFF;
    };
    set_opaque_block(4, 24); // y=96..99 (Row 2 TUTORIAL)
    set_opaque_block(4, 46); // y=184..187 (Row 4 OPTIONS)

    const uint64_t synthetic_hash = rsx_ui_tex_content_hash_dxt5(dxt5.data(), 1024u, 1024u, 0x88u);
    assert(synthetic_hash != 0xaebae7ec12dc387cULL);
    assert(patch_main_16_gtf_override(synthetic_hash, 1024u, 1024u, 0x88u, dxt5.data(), 256u * 16u, 256u) == nullptr);

    const uint8_t *rgba = patch_main_16_gtf_override(
        0xaebae7ec12dc387cULL, 1024u, 1024u, 0x88u, dxt5.data(), 256u * 16u, 256u);
    assert(rgba != nullptr);

    // Row 2 and Row 4 markers must remain untouched.
    assert(rgba[(96u * 1024u + 16u) * 4u + 3u] == 255u);
    assert(rgba[(184u * 1024u + 16u) * 4u + 3u] == 255u);

    // Row 3 left (unselected dark fill + crisp white outline) and right (selected bright text)
    // must both have their expected opaque pixels.
    int left_dark_hits = 0, left_white_outline_hits = 0, right_bright_hits = 0;
    for (uint32_t y = 136; y < 176; ++y) {
        for (uint32_t x = 2; x < 340; ++x) {
            const uint8_t *p = rgba + (size_t(y) * 1024u + size_t(x)) * 4u;
            if (p[3] > 200 && p[0] < 40 && p[1] < 40 && p[2] < 40) ++left_dark_hits;
            if (p[3] > 200 && p[0] > 200 && p[1] > 200 && p[2] > 200) ++left_white_outline_hits;
        }
        for (uint32_t x = 476; x < 820; ++x) {
            const uint8_t *p = rgba + (size_t(y) * 1024u + size_t(x)) * 4u;
            if (p[3] > 200 && p[0] > 200 && p[1] > 200 && p[2] > 200) ++right_bright_hits;
        }
    }
    assert(left_dark_hits > 200);
    assert(left_white_outline_hits > 200);
    assert(right_bright_hits > 200);
}

static void test_main_menu_and_panel_gamepad_nav() {
    using namespace bakugan::online_ui;

    PadRepeater pad;
    Controller ctrl;
    lobby::UiSnapshot local{};
    assert(Controller::kMultiplayerMenuRow == 3);
    assert(ctrl.sync(true, 3, false, local) == Action::None);
    assert(ctrl.screen() == Screen::MainMenuEntry);
    assert(!ctrl.captures_guest_input(local));

    // Native confirm on Row 3 (MY ROOM -> MULTIPLAYER) opens ModeSelect and blocks guest.
    ctrl.open_mode_select();
    assert(ctrl.screen() == Screen::ModeSelect);
    assert(ctrl.is_modal());
    assert(ctrl.captures_guest_input(local));

    // Backing out from ModeSelect returns cleanly to Main Menu on Row 3.
    auto ev = pad.step(PadRepeater::kBtnCircle, 128, 128, 100);
    assert(ev.back);
    assert(ctrl.step_pad(ev, 3, local) == Action::None);
    assert(ctrl.screen() == Screen::MainMenuEntry);
    assert(ctrl.consume_restore_row() == 3);
    assert(!ctrl.captures_guest_input(local));
    pad.step(0, 128, 128, 120);

    // Repeat suppressed before kRepeatDelayMs.
    ev = pad.step(PadRepeater::kBtnDown, 128, 128, 150);
    assert(ev.down);
    ev = pad.step(PadRepeater::kBtnDown, 128, 128, 250);
    assert(!ev.down);
    pad.step(0, 128, 128, 280);

    // Re-open ModeSelect from Row 3: item 0 toggles Public/Private, item 1 creates room & auto-dispatches Arena.
    ctrl.open_mode_select();
    assert(ctrl.host_is_public());
    ev = pad.step(PadRepeater::kBtnRight, 128, 128, 420);
    assert(ctrl.step_pad(ev, 3, local) == Action::None);
    assert(!ctrl.host_is_public());
    pad.step(0, 128, 128, 430);
    ev = pad.step(PadRepeater::kBtnLeft, 128, 128, 440);
    assert(ctrl.step_pad(ev, 3, local) == Action::None);
    assert(ctrl.host_is_public());
    pad.step(0, 128, 128, 445);
    ev = pad.step(PadRepeater::kBtnDown, 128, 128, 450);
    ctrl.step_pad(ev, 3, local);
    pad.step(0, 128, 128, 455);
    ev = pad.step(PadRepeater::kBtnCross, 128, 128, 460);
    assert(ctrl.step_pad(ev, 3, local) == Action::StartHost);
    assert(ctrl.screen() == Screen::Hidden);
    assert(ctrl.pending_arena_dispatch());
    assert(ctrl.consume_arena_dispatch());
    pad.step(0, 128, 128, 480);

    // Host start failure returns cleanly to ModeSelect with error toast and no Arena dispatch.
    ctrl.on_host_start_failed("Host failed");
    assert(ctrl.screen() == Screen::ModeSelect);
    assert(!ctrl.pending_arena_dispatch());
    assert(ctrl.toast() == "Host failed");

    // Confirm Create Room again and transition into Battle Arena (CCharaSelectTask -> ArenaBar).
    ev = pad.step(PadRepeater::kBtnDown, 128, 128, 490);
    ctrl.step_pad(ev, 3, local);
    pad.step(0, 128, 128, 495);
    ev = pad.step(PadRepeater::kBtnCross, 128, 128, 500);
    assert(ctrl.step_pad(ev, 3, local) == Action::StartHost);
    assert(ctrl.consume_arena_dispatch());
    pad.step(0, 128, 128, 520);

    lobby::UiSnapshot host{};
    host.mode = lobby::UiMode::Host;
    host.host_state = lobby::HostState::Esperando;
    host.room_code = "BKG7Q2";
    host.invite_clipboard = "BKL1-secret";
    host.seats[0] = {true, true, "P1", "0123456789abcdef"};

    assert(ctrl.sync(false, 0, true, host) == Action::None);
    assert(ctrl.screen() == Screen::ArenaBar);
    assert(!ctrl.arena_bar_focused());
    assert(!ctrl.captures_guest_input(host));

    // SQUARE shortcut copies invite from ArenaBar.
    ev = pad.step(PadRepeater::kBtnSquare, 128, 128, 560);
    assert(ctrl.step_pad(ev, 0, host) == Action::CopyInvite);
    pad.step(0, 128, 128, 580);

    // SELECT toggles ArenaBar focus -> CopyInvite -> Circle exits bar.
    ev = pad.step(PadRepeater::kBtnSelect, 128, 128, 780);
    ctrl.step_pad(ev, 0, host);
    assert(ctrl.arena_bar_focused());
    assert(ctrl.captures_guest_input(host));
    pad.step(0, 128, 128, 800);
    ev = pad.step(PadRepeater::kBtnCross, 128, 128, 820);
    assert(ctrl.step_pad(ev, 0, host) == Action::CopyInvite);
    pad.step(0, 128, 128, 840);
    ev = pad.step(PadRepeater::kBtnCircle, 128, 128, 860);
    assert(ctrl.step_pad(ev, 0, host) == Action::None);
    assert(!ctrl.arena_bar_focused());
    pad.step(0, 128, 128, 880);

    // Pending request inside Arena auto-focuses bar so Reject / Approve works immediately with pad.
    host.pending = {true, 99, "Guest2", "1122334455667788"};
    ctrl.sync(false, 0, true, host);
    assert(ctrl.arena_bar_focused());
    ev = pad.step(PadRepeater::kBtnRight, 128, 128, 890);
    assert(ctrl.step_pad(ev, 0, host) == Action::None);
    assert(ctrl.selected() == 1);
    pad.step(0, 128, 128, 895);
    ev = pad.step(PadRepeater::kBtnCross, 128, 128, 900);
    assert(ctrl.step_pad(ev, 0, host) == Action::RejectRequest);
    pad.step(0, 128, 128, 905);
    ev = pad.step(PadRepeater::kBtnLeft, 128, 128, 910);
    ctrl.step_pad(ev, 0, host);
    pad.step(0, 128, 128, 915);
    ev = pad.step(PadRepeater::kBtnCross, 128, 128, 920);
    assert(ctrl.step_pad(ev, 0, host) == Action::ApproveRequest);
    pad.step(0, 128, 128, 925);
    host.pending = {};
    ctrl.sync(false, 0, true, host);
    assert(!ctrl.arena_bar_focused());

    // Leaving CCharaSelectTask into Battle marks host_in_battle=true; returning (rematch) resets to false.
    assert(!ctrl.host_in_battle());
    assert(ctrl.sync(false, 0, false, host) == Action::None);
    assert(ctrl.host_in_battle());
    assert(ctrl.sync(false, 0, true, host) == Action::None);
    assert(!ctrl.host_in_battle());

    // Returning to Main Menu from Arena auto-closes host room and restores Row 3.
    assert(ctrl.sync(true, 3, false, host) == Action::StopAll);
    assert(ctrl.screen() == Screen::MainMenuEntry);
    assert(ctrl.consume_restore_row() == 3);

    // JoinMenu -> PublicRooms / QuickMatch / Private (GuestJoin) full pad flow from Row 3.
    ctrl.open_mode_select();
    // Move to item 2 (Join Room) and confirm -> JoinMenu.
    ev = pad.step(PadRepeater::kBtnDown, 128, 128, 1000);
    ctrl.step_pad(ev, 3, local);
    pad.step(0, 128, 128, 1005);
    ev = pad.step(PadRepeater::kBtnDown, 128, 128, 1010);
    ctrl.step_pad(ev, 3, local);
    pad.step(0, 128, 128, 1015);
    ev = pad.step(PadRepeater::kBtnCross, 128, 128, 1020);
    ctrl.step_pad(ev, 3, local);
    assert(ctrl.screen() == Screen::JoinMenu);
    pad.step(0, 128, 128, 1025);
    // Item 0 (Public Rooms) triggers RefreshPublicRooms.
    ev = pad.step(PadRepeater::kBtnCross, 128, 128, 1030);
    assert(ctrl.step_pad(ev, 3, local) == Action::RefreshPublicRooms);
    assert(ctrl.screen() == Screen::PublicRooms);
    pad.step(0, 128, 128, 1035);
    // Back to JoinMenu -> Item 2 (Quick Match).
    ev = pad.step(PadRepeater::kBtnCircle, 128, 128, 1040);
    ctrl.step_pad(ev, 3, local);
    assert(ctrl.screen() == Screen::JoinMenu);
    pad.step(0, 128, 128, 1045);
    ev = pad.step(PadRepeater::kBtnDown, 128, 128, 1050);
    ctrl.step_pad(ev, 3, local);
    pad.step(0, 128, 128, 1055);
    ev = pad.step(PadRepeater::kBtnCross, 128, 128, 1060);
    ctrl.step_pad(ev, 3, local);
    assert(ctrl.screen() == Screen::GuestJoin);
    pad.step(0, 128, 128, 1080);
    ev = pad.step(PadRepeater::kBtnSquare, 128, 128, 1100);
    assert(ctrl.step_pad(ev, 3, local) == Action::PasteInvite);
    pad.step(0, 128, 128, 1120);
    ctrl.set_guest_invite("BKL1-test");
    ev = pad.step(PadRepeater::kBtnDown, 128, 128, 1140);
    ctrl.step_pad(ev, 3, local);
    pad.step(0, 128, 128, 1160);
    ev = pad.step(PadRepeater::kBtnCross, 128, 128, 1180);
    assert(ctrl.step_pad(ev, 3, local) == Action::StartGuest);
    pad.step(0, 128, 128, 1200);
    ev = pad.step(PadRepeater::kBtnCircle, 128, 128, 1220);
    assert(ctrl.step_pad(ev, 3, local) == Action::StopAll);
    assert(ctrl.screen() == Screen::MainMenuEntry);
    assert(ctrl.consume_restore_row() == 3);
    // Test PadRepeater::prime (no double-confirm on held Cross, immediate D-Pad/Stick nav + repeat).
    {
        PadRepeater primed;
        primed.prime(PadRepeater::kBtnCross, 128, 128);
        auto e0 = primed.step(PadRepeater::kBtnCross, 128, 128, 10);
        assert(!e0.confirm);
        auto e1 = primed.step(PadRepeater::kBtnCross, 128, 240, 20); // left stick down immediately works
        assert(e1.down && !e1.confirm);
        auto e2 = primed.step(0, 128, 240, 20 + PadRepeater::kRepeatDelayMs); // auto-repeat fires
        assert(e2.down);
    }

    // Test FirewallConfirm modal (Accept / Cancel) & PublicRooms list navigation with gamepad.
    {
        Controller fw_ctrl;
        PadRepeater fw_pad;
        fw_ctrl.open_mode_select();
        fw_ctrl.set_firewall_prompt_needed(true);
        assert(fw_ctrl.captures_guest_input(local));
        // Move to Create Room (item 1) and confirm -> opens FirewallConfirm instead of starting immediately.
        fw_ctrl.step_pad(fw_pad.step(0, 128, 240, 100), 3, local); // Stick Down -> item 1
        fw_pad.step(0, 128, 128, 110);
        assert(fw_ctrl.step_pad(fw_pad.step(PadRepeater::kBtnCross, 128, 128, 120), 3, local) == Action::None);
        assert(fw_ctrl.screen() == Screen::FirewallConfirm);
        assert(fw_ctrl.is_modal() && fw_ctrl.captures_guest_input(local));
        assert(fw_ctrl.selected() == 0);
        fw_pad.step(0, 128, 128, 130);
        // Right -> Cancel (item 1), confirm -> returns to ModeSelect without starting host.
        fw_ctrl.step_pad(fw_pad.step(PadRepeater::kBtnRight, 128, 128, 140), 3, local);
        assert(fw_ctrl.selected() == 1);
        fw_pad.step(0, 128, 128, 150);
        assert(fw_ctrl.step_pad(fw_pad.step(PadRepeater::kBtnCross, 128, 128, 160), 3, local) == Action::None);
        assert(fw_ctrl.screen() == Screen::ModeSelect);
        fw_pad.step(0, 128, 128, 170);
        // Confirm Create Room again -> FirewallConfirm -> Accept (item 0) -> ConfirmFirewallAndStartHost.
        assert(fw_ctrl.step_pad(fw_pad.step(PadRepeater::kBtnCross, 128, 128, 180), 3, local) == Action::None);
        assert(fw_ctrl.screen() == Screen::FirewallConfirm);
        fw_pad.step(0, 128, 128, 190);
        assert(fw_ctrl.step_pad(fw_pad.step(PadRepeater::kBtnCross, 128, 128, 200), 3, local) ==
               Action::ConfirmFirewallAndStartHost);
        assert(!fw_ctrl.firewall_prompt_needed());
        assert(fw_ctrl.consume_arena_dispatch());

        // PublicRooms list navigation + joining available room via gamepad.
        fw_ctrl.open_mode_select();
        fw_ctrl.set_public_rooms({
            {"BAK-P111", "public", "selecting", 1, 4, "EU", "BKL1-pub1", 1000},
            {"BAK-P222", "public", "selecting", 2, 4, "EU", "BKL1-pub2", 1000},
        });
        fw_ctrl.step_pad(fw_pad.step(PadRepeater::kBtnDown, 128, 128, 210), 3, local);
        fw_pad.step(0, 128, 128, 215);
        fw_ctrl.step_pad(fw_pad.step(PadRepeater::kBtnDown, 128, 128, 220), 3, local);
        fw_pad.step(0, 128, 128, 225);
        fw_ctrl.step_pad(fw_pad.step(PadRepeater::kBtnCross, 128, 128, 230), 3, local); // JoinMenu
        assert(fw_ctrl.screen() == Screen::JoinMenu);
        fw_pad.step(0, 128, 128, 235);
        assert(fw_ctrl.step_pad(fw_pad.step(PadRepeater::kBtnCross, 128, 128, 240), 3, local) ==
               Action::RefreshPublicRooms);
        assert(fw_ctrl.screen() == Screen::PublicRooms);
        fw_pad.step(0, 128, 128, 245);
        fw_ctrl.step_pad(fw_pad.step(PadRepeater::kBtnDown, 128, 128, 250), 3, local); // select room 2
        assert(fw_ctrl.selected() == 1);
        fw_pad.step(0, 128, 128, 255);
        assert(fw_ctrl.step_pad(fw_pad.step(PadRepeater::kBtnCross, 128, 128, 260), 3, local) ==
               Action::JoinPublicSelected);
        assert(fw_ctrl.screen() == Screen::GuestJoin);
        assert(fw_ctrl.guest_invite() == "BKL1-pub2");
    }

    // End-to-end direct J1 pad feed (input_bridge -> overlay_feed_j1_pad) without guest leak.
    {
        open_mode_select_from_main_menu();
        assert(overlay_is_modal());
        assert(overlay_blocks_guest_input());
        // Circle backs out cleanly to MainMenuEntry and unblocks guest once pad is neutral.
        overlay_feed_j1_pad(0, 128, 128, 1000);
        overlay_feed_j1_pad(PadRepeater::kBtnCircle, 128, 128, 1016);
        assert(!overlay_is_modal());
        assert(consume_main_menu_restore_row() == Controller::kMultiplayerMenuRow);
        overlay_feed_j1_pad(0, 128, 128, 1032);
        assert(!overlay_blocks_guest_input());
    }
}

static void test_online_arena_hud_timer_and_isolation() {
    using namespace bakugan::online_ui;

    auto rects_overlap = [](const HitRect &a, const HitRect &b) {
        return a.x < b.x + b.w && a.x + a.w > b.x &&
               a.y < b.y + b.h && a.y + a.h > b.y;
    };

    // 1. Offline Battle Arena (Row 1, UiMode::Local): HUD and timer must NEVER initialize or show.
    Controller offline_ctrl;
    lobby::UiSnapshot local{};
    local.mode = lobby::UiMode::Local;
    assert(offline_ctrl.sync(true, 1, false, local, 1000) == Action::None);
    assert(offline_ctrl.sync(false, 1, true, local, 2000) == Action::None);
    assert(offline_ctrl.screen() == Screen::Hidden);
    assert(!offline_ctrl.is_visible());
    assert(!offline_ctrl.arena_timer_active());
    assert(offline_ctrl.sync(false, 1, true, local, 95000) == Action::None);
    assert(offline_ctrl.screen() == Screen::Hidden);
    assert(!offline_ctrl.arena_timer_active());
    assert(!offline_ctrl.arena_timer_expired());

    // 2. Online Host: 90s real-time monotonic countdown, <15s warning, 0s hook, rematch reset.
    Controller host_ctrl;
    lobby::UiSnapshot host{};
    host.mode = lobby::UiMode::Host;
    host.host_state = lobby::HostState::Seleccion;
    host.room_code = "BAK-7Q2K";
    host.invite_clipboard = "BKL1-secret";

    assert(host_ctrl.sync(false, 0, true, host, 10000) == Action::None);
    assert(host_ctrl.screen() == Screen::ArenaBar);
    assert(host_ctrl.arena_timer_active());
    assert(host_ctrl.arena_timer_remaining_sec() == 90);
    assert(!host_ctrl.arena_timer_warning());

    // 30s elapsed -> 60s remaining, no warning.
    assert(host_ctrl.sync(false, 0, true, host, 40000) == Action::None);
    assert(host_ctrl.arena_timer_remaining_sec() == 60);
    assert(!host_ctrl.arena_timer_warning());

    // 76s elapsed -> 14s remaining (<15s triggers amber/crimson warning state).
    assert(host_ctrl.sync(false, 0, true, host, 86000) == Action::None);
    assert(host_ctrl.arena_timer_remaining_sec() == 14);
    assert(host_ctrl.arena_timer_warning());
    assert(!host_ctrl.arena_timer_expired());

    // 90s elapsed -> 0s fires ArenaTimerExpired hook exactly once.
    assert(host_ctrl.sync(false, 0, true, host, 100000) == Action::ArenaTimerExpired);
    assert(host_ctrl.arena_timer_remaining_sec() == 0);
    assert(host_ctrl.arena_timer_expired());
    assert(host_ctrl.sync(false, 0, true, host, 105000) == Action::None);
    assert(host_ctrl.arena_timer_remaining_sec() == 0);

    // Entering battle clears timer; returning to CCharaSelectTask for rematch resets to 90s.
    assert(host_ctrl.sync(false, 0, false, host, 110000) == Action::None);
    assert(host_ctrl.host_in_battle());
    assert(!host_ctrl.arena_timer_active());
    assert(host_ctrl.sync(false, 0, true, host, 200000) == Action::None);
    assert(!host_ctrl.host_in_battle());
    assert(host_ctrl.arena_timer_active());
    assert(host_ctrl.arena_timer_remaining_sec() == 90);
    assert(!host_ctrl.arena_timer_warning());
    assert(!host_ctrl.arena_timer_expired());
    assert(host_ctrl.sync(false, 0, true, host, 205000) == Action::None);
    assert(host_ctrl.arena_timer_remaining_sec() == 85);

    // 3. Online Guest (active room) also displays timer/plate when on CCharaSelectTask.
    Controller guest_ctrl;
    lobby::UiSnapshot guest{};
    guest.mode = lobby::UiMode::Guest;
    guest.guest_state = lobby::GuestState::Streaming;
    guest.embedded_stream = false;
    guest.room_code = "BAK-7Q2K";
    assert(guest_ctrl.sync(false, 0, true, guest, 5000) == Action::None);
    assert(guest_ctrl.screen() == Screen::ArenaBar);
    assert(guest_ctrl.arena_timer_active());
    assert(guest_ctrl.arena_timer_remaining_sec() == 90);
    assert(guest_ctrl.sync(false, 0, true, guest, 96000) == Action::None);
    assert(guest_ctrl.arena_timer_remaining_sec() == 0);

    // 4. Room code plate text & left-side placement clear of character cards / title / portraits / OK.
    assert(Controller::format_room_code_plate("BAK-7Q2K") == "CODE: BAK-7Q2K");
    const HitRect &timer_r = Controller::kArenaTimerRect;
    const HitRect &plate_r = Controller::kArenaCodePlateRect;
    assert(timer_r.w == timer_r.h && timer_r.x < 100.0f && timer_r.y < 40.0f);
    assert(plate_r.x < 100.0f && plate_r.y > timer_r.y + timer_r.h);
    assert(!rects_overlap(timer_r, plate_r));

    const HitRect title_area{340.0f, 20.0f, 600.0f, 65.0f};
    const HitRect cards_area{240.0f, 130.0f, 800.0f, 320.0f};
    const HitRect portraits_area{120.0f, 460.0f, 1040.0f, 135.0f};
    const HitRect ok_area{520.0f, 605.0f, 240.0f, 65.0f};
    assert(!rects_overlap(timer_r, title_area));
    assert(!rects_overlap(timer_r, cards_area));
    assert(!rects_overlap(plate_r, title_area));
    assert(!rects_overlap(plate_r, cards_area));
    assert(!rects_overlap(plate_r, portraits_area));
    assert(!rects_overlap(plate_r, ok_area));
}

static void test_guest_streaming_embedded_rect_and_mute() {
    using namespace bakugan::online_ui;

    // 1. Exact 16:9 client area -> fills (0, 0, w, h) with zero band.
    assert((compute_embedded_rect_16_9(1280, 720) == EmbeddedRect{0, 0, 1280, 720}));
    assert((compute_embedded_rect_16_9(1920, 1080) == EmbeddedRect{0, 0, 1920, 1080}));
    // 2. Ultrawide (pillarboxed horizontally, y=0).
    assert((compute_embedded_rect_16_9(2560, 1080) == EmbeddedRect{320, 0, 1920, 1080}));
    // 3. Taller than 16:9 (letterboxed vertically, x=0).
    assert((compute_embedded_rect_16_9(1280, 960) == EmbeddedRect{0, 120, 1280, 720}));
    // 4. Degenerate client sizes return empty rect.
    assert((compute_embedded_rect_16_9(0, 720) == EmbeddedRect{0, 0, 0, 0}));
    assert((compute_embedded_rect_16_9(1280, -10) == EmbeddedRect{0, 0, 0, 0}));

    // 5. Controller mute & render-pause flags toggle cleanly on GuestStreaming enter/exit.
    Controller ctrl;
    lobby::UiSnapshot snap{};
    assert(!ctrl.should_mute_local_audio() && !ctrl.should_pause_local_render());
    snap.mode = lobby::UiMode::Guest;
    snap.guest_state = lobby::GuestState::Streaming;
    snap.embedded_stream = true;
    assert(ctrl.sync(false, 0, false, snap, 1000) == Action::None);
    assert(ctrl.screen() == Screen::GuestStreaming);
    assert(ctrl.should_mute_local_audio() && ctrl.should_pause_local_render());

    // Exiting GuestStreaming restores unmuted audio and local rendering.
    snap.embedded_stream = false;
    snap.mode = lobby::UiMode::Local;
    assert(ctrl.sync(true, 3, false, snap, 2000) == Action::None);
    assert(!ctrl.should_mute_local_audio() && !ctrl.should_pause_local_render());

    // 6. Runtime hook activates/deactivates cellAudio mute and RSX render pause.
    g_test_audio_muted = 0;
    g_test_render_paused = 0;
    set_guest_streaming_runtime(true);
    assert(g_test_audio_muted == 1 && g_test_render_paused == 1);
    set_guest_streaming_runtime(false);
    assert(g_test_audio_muted == 0 && g_test_render_paused == 0);
}

int main() {
    using namespace bakugan::online_ui;

    // 1. Overlay priority & guest input blocking.
    assert(pick_active_layer(true, true, true, true) == OverlayLayer::SaveData);
    assert(pick_active_layer(false, true, true, true) == OverlayLayer::ExitDialog);
    assert(pick_active_layer(false, false, true, true) == OverlayLayer::OnlineModal);
    assert(pick_active_layer(false, false, false, true) == OverlayLayer::OnlinePassive);
    assert(pick_active_layer(false, false, false, false) == OverlayLayer::None);
    assert(layer_blocks_guest_input(OverlayLayer::SaveData));
    assert(layer_blocks_guest_input(OverlayLayer::ExitDialog));
    assert(layer_blocks_guest_input(OverlayLayer::OnlineModal));
    assert(!layer_blocks_guest_input(OverlayLayer::OnlinePassive));
    assert(!layer_blocks_guest_input(OverlayLayer::None));

    // 2. segs descriptor order & real main_256.gtf disc atlas loading.
    test_segs_descriptor_order();
    test_real_main_256_atlases();

    // 3. Localization.
    test_localization();

    // 4. Main menu & all online panels gamepad navigation.
    test_main_menu_and_panel_gamepad_nav();

    // 5. Online CCharaSelectTask 90s timer, rematch reset, CODE plate, and offline Battle Arena isolation.
    test_online_arena_hud_timer_and_isolation();

    // 5b. Embedded GuestStreaming 16:9 rect math, local audio mute, and local render pause.
    test_guest_streaming_embedded_rect_and_mute();

    // 6. Runtime main_16.gtf Row 3 (MY ROOM -> MULTIPLAYER) texture patch verification.
    test_main_16_runtime_patch();

    // 7. DXT5 crop decoder sanity check (solid white 4x4 block).
    uint8_t blk[16]{};
    blk[0] = 255; blk[1] = 255;
    blk[8] = 0xFF; blk[9] = 0xFF;
    blk[10] = 0xFF; blk[11] = 0xFF;
    auto img = bakugan::ui::decode_dxt5_crop(blk, 4, 4, 0, 0, 4, 4);
    assert(img.valid());
    assert(img.bgra[0] == 255 && img.bgra[1] == 255 && img.bgra[2] == 255 && img.bgra[3] == 255);

    std::puts("OnlineOverlayTest OK");
    return 0;
}
