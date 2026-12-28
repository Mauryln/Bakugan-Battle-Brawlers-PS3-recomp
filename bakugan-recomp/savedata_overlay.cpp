/*
 * In-game save-data picker for the port.
 *
 * The firmware save manager is a system process that draws a list, lets the
 * player choose a directory and hands it back to cellSaveData. This port has
 * no such process, so cellSaveData exposes a chooser hook and this module
 * stands in for the applet -- without opening another window. The list is
 * rendered with GDI+ into a premultiplied BGRA canvas (so it can use the
 * save's ICON0 art and real fonts), uploaded to a D3D12 texture and
 * drawn over the finished frame by the render thread.
 *
 * The chooser runs on the guest thread and blocks in WaitForSingleObject while
 * the render thread owns the canvas. Input arrives through the backend's
 * window procedure and through XInput. Set PS3_SAVEDATA_UI=0 to disable.
 */

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <Windows.h>
#include "input_bridge.h"
#include "frame_generation.h"
#include "output_upscale.h"
#include <windowsx.h>
#include <d3d12.h>
#include <d3dcompiler.h>
#include <xinput.h>
#include <gdiplus.h>
#include <wrl/client.h>
#include "savedata_gdi_cache.h"
#include "savedata_validation.h"
#include "autosave_flow.h"
#ifdef BAKUGAN_LAN_BUILD
#include "bakugan_ui_assets.h"
#include "online_mod.h"
#include "online_overlay.h"
extern "C" unsigned cellGcm_flip_request_count();
#endif

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <iterator>
#include <memory>
#include <string>
#include <string_view>

#include "cellSaveData.h"
#include "challenge_mode.h"
#include "pt_br_captions.h"
#include "rsx_d3d12_backend.h"
#ifdef BAKUGAN_LAN_BUILD
#include "extra_players_ui.inc"
#endif

#pragma comment(lib, "gdiplus.lib")
extern "C" uint8_t *vm_base;
extern "C" bool bakugan_voice_scan_selection_alias(const char *alias);
#pragma comment(lib, "d3dcompiler.lib")
#pragma comment(lib, "xinput.lib")

using namespace Gdiplus;
using Microsoft::WRL::ComPtr;

namespace {

constexpr int   kMaxSlots      = 32;
constexpr int   kRowsVisible   = 4;
constexpr float kBaseWidth     = 1280.0f;
constexpr float kBaseHeight    = 720.0f;
constexpr int   kHitConfirm    = -1;
constexpr int   kHitCancel     = -2;
constexpr int   kHitNone       = -3;

/* ---------------------------------------------------------------------------
 * Shared state
 * -----------------------------------------------------------------------*/

constexpr UINT PICKER_SRV = 0;
constexpr UINT DIAGNOSTICS_SRV = 1;
constexpr UINT ONLINE_SRV = 2;
constexpr UINT CAPTION_SRV = 3;
constexpr UINT HUD_WIDTH = 352;
constexpr UINT HUD_HEIGHT = 116;
std::atomic<bool> exit_overlay_ready{false};

struct OverlayCanvas {
    ComPtr<ID3D12Resource> texture, upload;
    std::unique_ptr<Bitmap> bitmap;
    uint8_t* pixels = nullptr;
    UINT width = 0, height = 0, pitch = 0;
    D3D12_RESOURCE_STATES state = D3D12_RESOURCE_STATE_COPY_DEST;
    bool dirty = false;
};

struct SlotLocale {
    const wchar_t* time_label;
    const wchar_t* code;
    const wchar_t* name;
};

struct SlotSummary {
    std::wstring name, play_time, label, date;
    const SlotLocale* locale = nullptr;
    bakugan::ChallengeMode mode = bakugan::ChallengeMode::Normal;
    bakugan::SaveSlotCheck check{};
};

extern "C" bool bakugan_battle_arena_char_load_active();

struct OverlayState {
    CRITICAL_SECTION lock;
    HANDLE done;
    int ready;              /* render resources are live */
    int active;
    int input_blocked;
    int is_save;
    int require_story_char;
    int count;
    int sel;
    int chosen_sel = -1;
    int hovered_button = kHitNone;
    int dirty;              /* canvas must be redrawn */
    int previews_dirty;     /* reload slot art and metadata for this session */
    int pad_primed;
    int result;             /* 1 = picked, 0 = cancelled */
    HWND hwnd;
    HCURSOR prev_cursor;
    char out_dir[CELL_SAVEDATA_DIRNAME_SIZE];
    CellSaveDataSlotInfo slots[kMaxSlots];
    SlotSummary summaries[kMaxSlots];

    /* D3D12 */
    ID3D12Device* device;
    ID3D12RootSignature* root;
    ID3D12PipelineState* pso;
    ID3D12DescriptorHeap* srv_heap;
    ID3D12DescriptorHeap* rtv_heap;
    OverlayCanvas picker, diagnostics, online, captions;
    ULONGLONG next_hud_update;

    /* GDI+ */
    ULONG_PTR gdiplus_token;
    int gdiplus_ready;
    Image* disc_icon;
    Image* icons[kMaxSlots];
    bakugan::SavedataGdiCache gdi_cache;
#ifdef BAKUGAN_LAN_BUILD
    bakugan::ui::GdiAtlasSet online_atlases;
#endif
    std::string vfs_root_utf8;

    rsx_d3d12_output_rect picker_bounds;
    UINT output_width, output_height;
    bool picker_enabled;
    int prompt_style;
    std::wstring vfs_root;
} g;

/* ---------------------------------------------------------------------------
 * Helpers
 * -----------------------------------------------------------------------*/

std::wstring utf8(const char* text)
{
    if (!text || !*text) return std::wstring();
    int n = MultiByteToWideChar(CP_UTF8, 0, text, -1, nullptr, 0);
    UINT cp = CP_UTF8;
    if (n <= 1) {
        cp = CP_ACP;
        n = MultiByteToWideChar(cp, 0, text, -1, nullptr, 0);
    }
    if (n <= 1) return std::wstring();
    std::wstring out(static_cast<size_t>(n - 1), L'\0');
    MultiByteToWideChar(cp, 0, text, -1, out.data(), n);
    return out;
}

std::wstring format_date(s64 mtime)
{
    time_t t = static_cast<time_t>(mtime);
    struct tm tmv;
    if (mtime <= 0 || localtime_s(&tmv, &t) != 0) return L"unknown date";
    wchar_t buf[64];
    swprintf(buf, sizeof buf / sizeof buf[0], L"%04d-%02d-%02d  %02d:%02d",
             tmv.tm_year + 1900, tmv.tm_mon + 1, tmv.tm_mday, tmv.tm_hour, tmv.tm_min);
    return buf;
}

std::wstring format_size(u32 kb)
{
    wchar_t buf[32];
    swprintf(buf, sizeof buf / sizeof buf[0], L"%u KB", kb);
    return buf;
}

std::wstring_view trim(std::wstring_view text)
{
    constexpr std::wstring_view spaces = L" \t\r\n";
    const size_t first = text.find_first_not_of(spaces);
    if (first == text.npos) return {};
    return text.substr(first, text.find_last_not_of(spaces) - first + 1);
}

bool same_label(std::wstring_view text, const wchar_t* label)
{
    return !text.empty() &&
           CompareStringOrdinal(text.data(), static_cast<int>(text.size()), label, -1, TRUE) == CSTR_EQUAL;
}

bool is_play_time(std::wstring_view text)
{
    const size_t colon = text.find(L':');
    if (colon == 0 || colon == text.npos || text.size() - colon != 6 || text[colon + 3] != L':')
        return false;
    const auto digits = [](std::wstring_view field) {
        return std::all_of(field.begin(), field.end(), [](wchar_t c) { return c >= L'0' && c <= L'9'; });
    };
    return digits(text.substr(0, colon)) && digits(text.substr(colon + 1, 2)) &&
           digits(text.substr(colon + 4)) && text[colon + 1] < L'6' && text[colon + 4] < L'6';
}

SlotSummary summarize_slot(const CellSaveDataSlotInfo& slot, int index)
{
    // The title writes localized name and time fields in the SFO detail.
    // Use its time label to identify the save's language, independent of the current UI.
    static constexpr SlotLocale locales[] = {
        {L"Play Time",      L"EN", L"English"},
        {L"Spielzeit",      L"DE", L"Deutsch"},
        {L"Temps de jeu",   L"FR", L"Français"},
        {L"Tiempo de juego", L"ES", L"Español"},
        {L"Tempo di gioco", L"IT", L"Italiano"},
        {L"Gespeeld",      L"NL", L"Nederlands"},
        {L"Speltid",       L"SV", L"Svenska"},
    };
    static constexpr const wchar_t* name_labels[] = {L"Name", L"Nom", L"Nombre", L"Nome", L"Naam", L"Namn"};

    SlotSummary summary;
    const std::wstring dir = utf8(slot.dirName);
    const size_t dash = dir.rfind(L'-');
    std::wstring number = std::to_wstring(index + 1);
    if (dash != dir.npos && dash + 1 < dir.size() &&
        dir.find_first_not_of(L"0123456789", dash + 1) == dir.npos)
        number = dir.substr(dash + 1);
    if (number.size() < 2) number.insert(0, 1, L'0');
    summary.label = L"Save Slot " + number;
    summary.date = format_date(slot.mtime);
    summary.mode = bakugan::read_slot_challenge_mode(utf8(slot.path));
    summary.check = bakugan::validate_bakugan_save_slot(
        utf8(slot.path), slot.dirName, g.require_story_char != 0);

    const std::wstring detail = utf8(slot.detail);
    std::wstring_view rest(detail);
    while (!rest.empty()) {
        const size_t eol = rest.find(L'\n');
        const std::wstring_view line = rest.substr(0, eol);
        rest.remove_prefix(eol == rest.npos ? rest.size() : eol + 1);
        const size_t sep = line.find(L':');
        if (sep == line.npos) continue;
        const auto label = trim(line.substr(0, sep));
        const auto value = trim(line.substr(sep + 1));
        if (summary.name.empty() &&
            std::any_of(std::begin(name_labels), std::end(name_labels),
                        [&](const wchar_t* name) { return same_label(label, name); }))
            summary.name = value;
        if (summary.locale || !is_play_time(value)) continue;
        for (const auto& locale : locales) {
            if (same_label(label, locale.time_label)) {
                summary.locale = &locale;
                summary.play_time = value;
                break;
            }
        }
    }
    return summary;
}

Color rgba(int a, int r, int gr, int b) { return Color(a, r, gr, b); }

struct ModeBadgeStyle {
    const wchar_t* badge;
    const wchar_t* name;
    float width_px;
    Color fill, edge, text;
};

ModeBadgeStyle mode_badge_style(bakugan::ChallengeMode mode)
{
    switch (mode) {
    case bakugan::ChallengeMode::Hard:
        return {L"HARD", L"Hard", 62.0f,
                rgba(255, 92, 46, 20), rgba(220, 232, 146, 56), rgba(255, 255, 214, 148)};
    case bakugan::ChallengeMode::Nuzlocke:
        return {L"NUZLOCKE", L"Nuzlocke", 94.0f,
                rgba(255, 96, 24, 34), rgba(230, 224, 78, 92), rgba(255, 255, 206, 210)};
    case bakugan::ChallengeMode::Randomlock:
        return {L"RANDOMLOCK", L"Randomlock", 114.0f,
                rgba(255, 72, 32, 98), rgba(225, 186, 114, 240), rgba(255, 236, 208, 255)};
    case bakugan::ChallengeMode::Normal:
    default:
        return {L"NORMAL", L"Normal", 76.0f,
                rgba(255, 38, 43, 56), rgba(160, 120, 134, 158), rgba(255, 206, 214, 226)};
    }
}

struct Layout {
    float scale;
    float px, py, pw, ph;
    float lx, ly, lw, row_h;
    float preview_x, preview_y, preview_w, preview_h;
    RectF confirm, cancel;
    int start;

    RectF row(int index) const {
        return RectF(lx, ly + index * row_h, lw, row_h - 10 * scale);
    }
};

Layout make_layout(UINT width, UINT height, int count, int sel)
{
    const float s = std::min(width / kBaseWidth, height / kBaseHeight);
    Layout l{};
    l.scale = s;
    l.pw = 1120 * s; l.ph = 640 * s;
    l.px = (width - l.pw) * 0.5f; l.py = (height - l.ph) * 0.5f;
    l.lx = l.px + 32 * s; l.ly = l.py + 134 * s; l.lw = 630 * s; l.row_h = 106 * s;
    l.preview_x = l.px + 700 * s; l.preview_y = l.ly;
    l.preview_w = 388 * s; l.preview_h = l.row(kRowsVisible - 1).GetBottom() - l.ly;
    const float button_y = l.py + l.ph - 68 * s;
    l.confirm = RectF(l.px + 790 * s, button_y, 140 * s, 44 * s);
    l.cancel = RectF(l.preview_x + l.preview_w - 140 * s, button_y, 140 * s, 44 * s);

    int start = 0;
    if (sel >= kRowsVisible) start = sel - kRowsVisible + 1;
    int max_start = count > kRowsVisible ? count - kRowsVisible : 0;
    if (start > max_start) start = max_start;
    if (start < 0) start = 0;
    l.start = start;
    return l;
}

/* ---------------------------------------------------------------------------
 * GDI+ canvas
 * -----------------------------------------------------------------------*/

void draw_text(Graphics& gr, const std::wstring& text, const RectF& box, float px,
               bool bold, Color color, StringAlignment align = StringAlignmentNear,
               bool wrap = false)
{
    if (text.empty()) return;
    Font* font = g.gdi_cache.get_font(px, bold);
    StringFormat* fmt = g.gdi_cache.get_format(align, wrap);
    SolidBrush* brush = g.gdi_cache.get_brush(color);
    gr.DrawString(text.c_str(), static_cast<INT>(text.size()), font, box, fmt, brush);
}

void draw_capsule(Graphics& gr, const RectF& r, const wchar_t* label, Color fill, Color edge,
                  Color text, float px, float stroke, const StringFormat& centered)
{
    GraphicsPath path;
    float d = r.Height * 0.35f;
    path.AddArc(r.X, r.Y, d, d, 180, 90);
    path.AddArc(r.GetRight() - d, r.Y, d, d, 270, 90);
    path.AddArc(r.GetRight() - d, r.GetBottom() - d, d, d, 0, 90);
    path.AddArc(r.X, r.GetBottom() - d, d, d, 90, 90);
    path.CloseFigure();
    gr.FillPath(g.gdi_cache.get_brush(fill), &path);
    Pen outline(edge, stroke);
    gr.DrawPath(&outline, &path);
    gr.DrawString(label, -1, g.gdi_cache.get_font(px, true), r, &centered,
                  g.gdi_cache.get_brush(text));
}

void draw_cover(Graphics& gr, Image* img, const RectF& box, float scale)
{
    gr.FillRectangle(g.gdi_cache.get_brush(rgba(255, 8, 10, 16)), box);
    if (img && img->GetLastStatus() == Ok) {
        /* Preserve the aspect ratio of the slot or disc artwork. */
        float iw = static_cast<float>(img->GetWidth());
        float ih = static_cast<float>(img->GetHeight());
        float fit = std::min(box.Width / iw, box.Height / ih);
        float w = iw * fit, h = ih * fit;
        RectF dst(box.X + (box.Width - w) * 0.5f, box.Y + (box.Height - h) * 0.5f, w, h);
        gr.DrawImage(img, dst);
    } else {
        draw_text(gr, L"BAKUGAN", RectF(box.X, box.Y + box.Height * 0.43f, box.Width, box.Height * 0.57f),
                  24 * scale, true,
                  rgba(255, 214, 178, 74), StringAlignmentCenter);
    }
    Pen pen(rgba(130, 214, 178, 74), scale);
    gr.DrawRectangle(&pen, box);
}

void draw_heading(Graphics& gr, const std::wstring& text, const RectF& box, float px)
{
    RectF measured;
    const StringFormat* fmt = g.gdi_cache.get_format(StringAlignmentNear, false);
    gr.MeasureString(text.c_str(), -1, g.gdi_cache.get_font(px, true), PointF(0, 0), fmt, &measured);
    if (measured.Width > box.Width)
        px *= 0.96f * box.Width / measured.Width;
    gr.DrawString(text.c_str(), -1, g.gdi_cache.get_font(px, true), PointF(box.X, box.Y), fmt,
                  g.gdi_cache.get_brush(rgba(255, 251, 243, 231)));
}

void draw_picker_footer(Graphics& gr, const Layout& l)
{
    const float s = l.scale;
    StringFormat centered(g.gdi_cache.get_format(StringAlignmentCenter, false));
    centered.SetLineAlignment(StringAlignmentCenter);

    float x = l.lx;
    const float y = l.confirm.Y + 10 * s;
    const auto badge = [&](const wchar_t* key, float width) {
        draw_capsule(gr, RectF(x, y, width * s, 24 * s), key, rgba(255, 36, 36, 43),
                     rgba(160, 133, 124, 112), rgba(255, 248, 237, 215), 14 * s, s, centered);
        x += (width + 5) * s;
    };
    const auto hint = [&](const wchar_t* label, float width) {
        draw_text(gr, label, RectF(x + 2 * s, y + 2 * s, width * s, 22 * s), 15 * s, false,
                  rgba(255, 203, 198, 195));
        x += (width + 20) * s;
    };
    badge(L"\u2191 \u2193", 46);
    const bool pc = g.prompt_style == RSX_BUTTON_PROMPTS_KEYBOARD_MOUSE;
    const bool xbox = g.prompt_style == RSX_BUTTON_PROMPTS_XBOX;
    const bool nintendo = g.prompt_style == RSX_BUTTON_PROMPTS_NINTENDO;
    badge(pc ? L"Wheel" : L"D-Pad", 57);
    hint(L"Select", 49);
    if (!pc)
        badge(xbox ? L"A" : nintendo ? L"B" : L"\u00D7", 26);
    badge(L"Enter", 53);
    if (pc) badge(L"Space", 57);
    hint(L"Confirm", 62);
    if (!pc)
        badge(xbox ? L"B" : nintendo ? L"A" : L"\u25CB", 26);
    badge(L"Esc", 42);
    hint(L"Cancel", 52);

    const int hover = __atomic_load_n(&g.hovered_button, __ATOMIC_RELAXED);
    const int sel = __atomic_load_n(&g.sel, __ATOMIC_RELAXED);
    const bool can_confirm = g.count > 0 &&
                             (g.is_save || (sel >= 0 && sel < g.count && g.summaries[sel].check.valid()));
    const int focus = hover == kHitNone ? (can_confirm ? kHitConfirm : kHitCancel) : hover;
    const Color gold = rgba(255, 226, 187, 105);
    const Color quiet_edge = rgba(185, 123, 113, 111);
    const Color action_text = rgba(255, 255, 244, 225);
    draw_capsule(gr, l.confirm, g.is_save ? L"SAVE" : L"LOAD",
                 can_confirm ? rgba(255, 115, 33, 47) : rgba(255, 44, 38, 43),
                 (can_confirm && focus == kHitConfirm) ? gold : quiet_edge,
                 can_confirm ? action_text : rgba(255, 162, 151, 153),
                 18 * s, (can_confirm && focus == kHitConfirm ? 1.6f : 1.0f) * s, centered);
    draw_capsule(gr, l.cancel, L"CANCEL", rgba(255, 38, 38, 48),
                 focus == kHitCancel ? gold : quiet_edge, action_text,
                 18 * s, (focus == kHitCancel ? 1.6f : 1.0f) * s, centered);
}

void draw_slot_preview(Graphics& gr, const Layout& l, const CellSaveDataSlotInfo& slot,
                       const SlotSummary& summary, Image* cover)
{
    const float s = l.scale;
    const RectF panel(l.preview_x, l.preview_y, l.preview_w, l.preview_h);
    gr.FillRectangle(g.gdi_cache.get_brush(rgba(255, 18, 20, 29)), panel);
    Pen edge(rgba(140, 154, 131, 84), s);
    gr.DrawRectangle(&edge, panel);
    draw_cover(gr, cover, RectF(panel.X + 14 * s, panel.Y + 14 * s, panel.Width - 28 * s, 174 * s), s);

    const float left = panel.X + 18 * s, width = panel.Width - 36 * s;
    const Color muted = rgba(255, 180, 174, 175);
    const Color value = rgba(255, 242, 237, 234);
    if (!summary.name.empty())
        draw_text(gr, L"Name", RectF(left, panel.Y + 201 * s, width, 20 * s), 15 * s, false, muted);
    draw_heading(gr, summary.name.empty() ? summary.label : summary.name,
                 RectF(left, panel.Y + 220 * s, width, 48 * s), 30 * s);

    const auto active_mode = bakugan::challenge_active_mode();
    const auto active_style = mode_badge_style(active_mode);
    const auto mode_style = mode_badge_style(summary.mode);

    const auto field = [&](const wchar_t* name, const std::wstring& text, float row, Color col) {
        const float y = panel.Y + row * s;
        draw_text(gr, name, RectF(left, y, 100 * s, 22 * s), 15 * s, false, muted);
        draw_text(gr, text, RectF(left + 110 * s, y, width - 110 * s, 22 * s), 16 * s, true, col);
    };
    field(L"Play Time", summary.play_time.empty() ? L"\u2014" : summary.play_time, 266, value);
    if (summary.locale) field(L"Language", summary.locale->name, 288, value);
    field(L"Mode", mode_style.name, 310,
          summary.mode == bakugan::ChallengeMode::Normal ? value : mode_style.text);

    Pen divider(rgba(155, 101, 86, 76), s);
    gr.DrawLine(&divider, left, panel.Y + 336 * s, left + width, panel.Y + 336 * s);
    draw_text(gr, utf8(slot.dirName), RectF(left, panel.Y + 343 * s, width, 19 * s), 13 * s, false, muted);
    draw_text(gr, summary.date + L"  \u00B7  " + format_size(slot.sizeKB),
              RectF(left, panel.Y + 361 * s, width, 19 * s), 13 * s, false, muted);
    if (!g.is_save && !summary.check.valid()) {
        draw_text(gr, summary.check.message(), RectF(left, panel.Y + 381 * s, width, 32 * s),
                  13.5f * s, true, rgba(255, 255, 126, 126), StringAlignmentNear, true);
    } else if (summary.mode != active_mode) {
        const std::wstring notice =
            (g.is_save ? L"Mode differs \u2014 saves to new slot ("
                       : L"Mode differs \u2014 copies to new slot (") +
            std::wstring(active_style.name) + L")";
        draw_text(gr, notice, RectF(left, panel.Y + 381 * s, width, 28 * s),
                  13 * s, true, rgba(255, 255, 206, 122), StringAlignmentNear, true);
    }
}

void render_picker(OverlayCanvas& canvas)
{
    Graphics gr(canvas.bitmap.get());
    gr.SetSmoothingMode(SmoothingModeAntiAlias);
    gr.SetInterpolationMode(InterpolationModeHighQualityBicubic);
    gr.SetPixelOffsetMode(PixelOffsetModeHighQuality);
    gr.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);

    const int selected_slot = __atomic_load_n(&g.sel, __ATOMIC_RELAXED);
    const Layout l = make_layout(canvas.width, canvas.height, g.count, selected_slot);
    const float s = l.scale;
    const Color gold = rgba(255, 218, 179, 96);
    const Color title = rgba(255, 251, 243, 231);
    const Color muted = rgba(255, 197, 189, 186);

    gr.Clear(rgba(255, 10, 11, 17));
    const RectF frame(l.px, l.py, l.pw, l.ph);
    LinearGradientBrush panel(frame, rgba(255, 29, 24, 32), rgba(255, 19, 21, 30), LinearGradientModeVertical);
    gr.FillRectangle(&panel, frame);
    Pen outline(rgba(180, 130, 103, 65), s);
    gr.DrawRectangle(&outline, frame);
    Pen corner(gold, 1.6f * s);
    for (float x : {frame.X, frame.GetRight()}) {
        const float dx = x == frame.X ? 22 * s : -22 * s;
        for (float y : {frame.Y, frame.GetBottom()}) {
            const float dy = y == frame.Y ? 22 * s : -22 * s;
            const PointF points[] = {PointF(x, y + dy), PointF(x, y), PointF(x + dx, y)};
            gr.DrawLines(&corner, points, 3);
        }
    }

    draw_text(gr, g.is_save ? L"SAVE DATA" : L"LOAD DATA",
              RectF(l.lx, l.py + 21 * s, 650 * s, 55 * s), 38 * s, true, title);
    if (!g.is_save && bakugan::flow::previous_session_crashed()) {
        draw_text(gr, bakugan::flow::crash_recovery_banner_text(bakugan::flow::active_flow_lang()),
                  RectF(l.lx, l.py + 71 * s, 630 * s, 28 * s), 16.5f * s, true,
                  rgba(255, 255, 206, 122));
    } else {
        draw_text(gr, L"Bakugan: Battle Brawlers",
                  RectF(l.lx, l.py + 71 * s, 630 * s, 28 * s), 19 * s, false, muted);
    }
    StringFormat badge_format(g.gdi_cache.get_format(StringAlignmentCenter, false));
    badge_format.SetLineAlignment(StringAlignmentCenter);

    const auto active_style = mode_badge_style(bakugan::challenge_active_mode());
    const std::wstring active_label = std::wstring(L"MODE: ") + active_style.badge;
    draw_capsule(gr, RectF(l.preview_x, l.py + 46 * s, 210 * s, 28 * s),
                 active_label.c_str(), active_style.fill, active_style.edge,
                 active_style.text, 14 * s, 1.2f * s, badge_format);

    wchar_t counter[24]{};
    swprintf(counter, std::size(counter), L"%02d / %02d", g.count ? selected_slot + 1 : 0, g.count);
    StringFormat right(g.gdi_cache.get_format(StringAlignmentNear, false));
    right.SetAlignment(StringAlignmentFar);
    gr.DrawString(counter, -1, g.gdi_cache.get_font(19 * s, true),
                  RectF(l.preview_x, l.py + 52 * s, l.preview_w, 30 * s), &right,
                  g.gdi_cache.get_brush(gold));

    Pen rule(rgba(138, 159, 124, 76), s);
    gr.DrawLine(&rule, l.lx, l.py + 111 * s, l.preview_x + l.preview_w, l.py + 111 * s);

    if (g.count == 0) {
        draw_text(gr, L"No save data.",
                  RectF(l.lx, l.ly + 120 * s, l.lw, 60 * s), 26 * s, true, title);
    }

    for (int row = 0; row < kRowsVisible && l.start + row < g.count; ++row) {
        const int idx = l.start + row;
        const SlotSummary& summary = g.summaries[idx];
        const RectF box = l.row(row);
        if (idx == selected_slot) {
            LinearGradientBrush selected(box, rgba(255, 91, 29, 47), rgba(255, 51, 24, 36),
                                         LinearGradientModeHorizontal);
            gr.FillRectangle(&selected, box);
            Pen border(gold, 1.5f * s);
            gr.DrawRectangle(&border, box);
        } else {
            gr.FillRectangle(g.gdi_cache.get_brush(rgba(255, 29, 31, 42)), box);
        }

        const bool has_locale = summary.locale != nullptr;
        const auto mstyle = mode_badge_style(summary.mode);
        const float left = box.X + 19 * s;
        draw_text(gr, summary.name.empty() ? summary.label : summary.name,
                  RectF(left, box.Y + 13 * s,
                        box.Width - (mstyle.width_px + (has_locale ? 114.0f : 48.0f)) * s, 35 * s),
                  25 * s, true, title);
        std::wstring meta;
        if (!summary.name.empty()) meta = summary.label + L"  \u00B7  ";
        if (!summary.play_time.empty()) meta += summary.play_time + L"  \u00B7  ";
        meta += summary.date;
        draw_text(gr, meta, RectF(left, box.Y + 52 * s, box.Width - 38 * s, 24 * s), 16 * s, false, muted);
        const float mode_right = has_locale ? (box.GetRight() - 69 * s) : (box.GetRight() - 19 * s);
        if (!g.is_save && !summary.check.valid()) {
            draw_capsule(gr, RectF(mode_right - 92 * s, box.Y + 15 * s, 92 * s, 25 * s),
                         summary.check.badge(), rgba(255, 84, 24, 28), rgba(220, 232, 92, 92),
                         rgba(255, 255, 186, 186), 12.5f * s, s, badge_format);
        } else {
            draw_capsule(gr, RectF(mode_right - mstyle.width_px * s, box.Y + 15 * s,
                                   mstyle.width_px * s, 25 * s),
                         mstyle.badge, mstyle.fill, mstyle.edge, mstyle.text, 12.5f * s, s, badge_format);
        }
        if (has_locale) {
            draw_capsule(gr, RectF(box.GetRight() - 61 * s, box.Y + 15 * s, 42 * s, 25 * s),
                         summary.locale->code, rgba(255, 43, 39, 45), rgba(145, 158, 131, 89),
                         rgba(255, 233, 211, 167), 14 * s, s, badge_format);
        }
    }

    if (g.count > kRowsVisible) {
        const float x = l.lx + l.lw + 12 * s, y = l.ly + 3 * s;
        const float track = l.preview_h - 6 * s;
        const float thumb = std::max(22 * s, track * kRowsVisible / g.count);
        const float offset = (track - thumb) * l.start / (g.count - kRowsVisible);
        gr.FillRectangle(g.gdi_cache.get_brush(rgba(120, 116, 111, 117)), x, y, 4 * s, track);
        gr.FillRectangle(g.gdi_cache.get_brush(rgba(208, 223, 182, 98)), x, y + offset, 4 * s, thumb);
    }

    if (selected_slot >= 0 && selected_slot < g.count) {
        Image* cover = g.icons[selected_slot];
        draw_slot_preview(gr, l, g.slots[selected_slot], g.summaries[selected_slot],
                          cover ? cover : g.disc_icon);
    }
    draw_picker_footer(gr, l);
}

void render_exit_dialog(OverlayCanvas& canvas, player::ExitDialog::Selection selected)
{
    Graphics gr(canvas.bitmap.get());
    gr.SetSmoothingMode(SmoothingModeAntiAlias);
    gr.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
    gr.Clear(rgba(168, 10, 11, 17));

    const float s = std::min(canvas.width / kBaseWidth, canvas.height / kBaseHeight);
    const float x = (canvas.width - 440 * s) / 2;
    const float y = (canvas.height - 168 * s) / 2;
    const RectF panel(x, y, 440 * s, 168 * s);
    const Color text = rgba(255, 251, 243, 231);
    const Color gold = rgba(255, 218, 179, 96);
    gr.FillRectangle(g.gdi_cache.get_brush(rgba(255, 23, 22, 32)), panel);
    Pen outline(gold, s);
    gr.DrawRectangle(&outline, panel);
    draw_heading(gr, L"\u00bfSalir del juego?", RectF(x + 24 * s, y + 25 * s, 392 * s, 45 * s), 30 * s);

    StringFormat centered;
    centered.SetAlignment(StringAlignmentCenter);
    centered.SetLineAlignment(StringAlignmentCenter);
    const Color fill = rgba(255, 38, 38, 48);
    const Color edge = rgba(255, 112, 104, 106);
    draw_capsule(gr, RectF(x + 40 * s, y + 94 * s, 166 * s, 46 * s), L"Cancelar",
                 fill, selected == player::ExitDialog::Cancel ? gold : edge, text,
                 21 * s, 2 * s, centered);
    draw_capsule(gr, RectF(x + 234 * s, y + 94 * s, 166 * s, 46 * s), L"Salir",
                 fill, selected == player::ExitDialog::Exit ? gold : edge, text,
                 21 * s, 2 * s, centered);
}

bool upload_canvas(OverlayCanvas& canvas)
{
    if (!rsx_d3d12_backend_wait_shared_uploads()) return false;
    BitmapData data{};
    const Rect rect(0, 0, static_cast<INT>(canvas.width), static_cast<INT>(canvas.height));
    if (canvas.bitmap->LockBits(&rect, ImageLockModeRead, PixelFormat32bppPARGB, &data) != Ok)
        return false;
    const auto* source = static_cast<const uint8_t*>(data.Scan0);
    for (UINT row = 0; row < canvas.height; ++row)
        memcpy(canvas.pixels + static_cast<size_t>(row) * canvas.pitch,
               source + static_cast<ptrdiff_t>(row) * data.Stride, static_cast<size_t>(canvas.width) * 4);
    canvas.bitmap->UnlockBits(&data);
    canvas.dirty = true;
    return true;
}

void render_diagnostics(OverlayCanvas& canvas, const rsx_d3d12_overlay_frame& frame)
{
    Graphics gr(canvas.bitmap.get());
    gr.Clear(rgba(220, 10, 14, 22));
    gr.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
    const bool fg = bakugan_frame_generation_active();
    const char* cap = std::getenv("PS3_FPS_CAP");
    const int target = cap ? std::atoi(cap) : 0;
    std::wstring pacing = L"off";
    if (fg)
        pacing = L"FG / 30 native";
    else if (cap && (!_stricmp(cap, "monitor") || !_stricmp(cap, "auto")))
        pacing = L"monitor cap";
    else if (target > 0 && target <= 240)
        pacing = std::to_wstring(target) + L" FPS cap";

    const auto on_off = [](bool enabled) { return enabled ? L"ON" : L"OFF"; };
    wchar_t lines[5][96]{};
    swprintf(lines[0], 96, L"Presented %.1f FPS   Native %.1f FPS", frame.presented_fps, frame.native_fps);
    swprintf(lines[1], 96, L"Frame %.1f ms   FSR 3.1 FG %ls", frame.frame_ms, on_off(fg));
    swprintf(lines[2], 96, L"VSync %ls   Pacing %ls", on_off(frame.vsync != 0), pacing.c_str());
    swprintf(lines[3], 96, L"%ux%u \u2192 %ux%u   %hs",
             frame.internal_width, frame.internal_height, frame.output_width, frame.output_height, frame.display_mode);
    swprintf(lines[4], 96, L"SMAA %ls   Sixaxis %ls",
             on_off(bakugan_output_smaa_active()),
             on_off(ps3_pad_sensor_active(0) != 0));

    for (int i = 0; i < 5; ++i)
        draw_text(gr, lines[i], RectF(10, 8.0f + 20.0f * i, HUD_WIDTH - 20.0f, 20),
                  14, i == 0, rgba(255, 241, 245, 250));
}

/* ---------------------------------------------------------------------------
 * D3D12 resources
 * -----------------------------------------------------------------------*/

const char* kOverlayShader =
    "struct VSOut { float4 pos : SV_POSITION; float2 uv : TEXCOORD0; };\n"
    "VSOut vs_main(uint id : SV_VertexID) {\n"
    "    VSOut o;\n"
    "    float2 p = float2(id == 1 ? 3.0 : -1.0, id == 2 ? 3.0 : -1.0);\n"
    "    o.pos = float4(p, 0.0, 1.0);\n"
    "    o.uv = float2(id == 1 ? 2.0 : 0.0, id == 2 ? -1.0 : 1.0);\n"
    "    return o;\n"
    "}\n"
    "Texture2D canvas_tex : register(t0);\n"
    "SamplerState canvas_smp : register(s0);\n"
    "float4 ps_main(VSOut i) : SV_Target { return canvas_tex.Sample(canvas_smp, i.uv); }\n";

bool build_resources(void* device_ptr)
{
    auto* device = static_cast<ID3D12Device*>(device_ptr);
    g.device = device;

    D3D12_DESCRIPTOR_RANGE range{};
    range.RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
    range.NumDescriptors = 1;
    range.BaseShaderRegister = 0;
    D3D12_ROOT_PARAMETER param{};
    param.ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
    param.DescriptorTable.NumDescriptorRanges = 1;
    param.DescriptorTable.pDescriptorRanges = &range;
    param.ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    D3D12_STATIC_SAMPLER_DESC sampler{};
    sampler.Filter = D3D12_FILTER_MIN_MAG_MIP_LINEAR;
    sampler.AddressU = sampler.AddressV = sampler.AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
    sampler.MaxLOD = D3D12_FLOAT32_MAX;
    sampler.ComparisonFunc = D3D12_COMPARISON_FUNC_ALWAYS;
    sampler.ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    D3D12_ROOT_SIGNATURE_DESC desc{};
    desc.NumParameters = 1;
    desc.pParameters = &param;
    desc.NumStaticSamplers = 1;
    desc.pStaticSamplers = &sampler;
    ID3DBlob* serialized = nullptr;
    ID3DBlob* errors = nullptr;
    HRESULT hr = D3D12SerializeRootSignature(&desc, D3D_ROOT_SIGNATURE_VERSION_1,
                                             &serialized, &errors);
    if (FAILED(hr)) {
        fprintf(stderr, "[savedata-ui] root signature: %.*s\n",
                errors ? static_cast<int>(errors->GetBufferSize()) : 0,
                errors ? static_cast<const char*>(errors->GetBufferPointer()) : "");
        if (errors) errors->Release();
        return false;
    }
    hr = device->CreateRootSignature(0, serialized->GetBufferPointer(),
                                     serialized->GetBufferSize(),
                                     IID_PPV_ARGS(&g.root));
    serialized->Release();
    if (FAILED(hr)) {
        fprintf(stderr, "[savedata-ui] CreateRootSignature failed: %08lX\n", (unsigned long)hr);
        return false;
    }

    ID3DBlob* vs = nullptr;
    ID3DBlob* ps = nullptr;
    hr = D3DCompile(kOverlayShader, strlen(kOverlayShader), "savedata_overlay",
                    nullptr, nullptr, "vs_main", "vs_5_0",
                    D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &vs, &errors);
    if (FAILED(hr)) {
        fprintf(stderr, "[savedata-ui] vs compile: %.*s\n",
                errors ? static_cast<int>(errors->GetBufferSize()) : 0,
                errors ? static_cast<const char*>(errors->GetBufferPointer()) : "");
        if (errors) errors->Release();
        return false;
    }
    hr = D3DCompile(kOverlayShader, strlen(kOverlayShader), "savedata_overlay",
                    nullptr, nullptr, "ps_main", "ps_5_0",
                    D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &ps, &errors);
    if (FAILED(hr)) {
        fprintf(stderr, "[savedata-ui] ps compile: %.*s\n",
                errors ? static_cast<int>(errors->GetBufferSize()) : 0,
                errors ? static_cast<const char*>(errors->GetBufferPointer()) : "");
        if (errors) errors->Release();
        vs->Release();
        return false;
    }

    D3D12_GRAPHICS_PIPELINE_STATE_DESC pso{};
    pso.pRootSignature = g.root;
    pso.VS = {vs->GetBufferPointer(), vs->GetBufferSize()};
    pso.PS = {ps->GetBufferPointer(), ps->GetBufferSize()};
    pso.BlendState.RenderTarget[0].BlendEnable = TRUE;
    pso.BlendState.RenderTarget[0].SrcBlend = D3D12_BLEND_ONE;
    pso.BlendState.RenderTarget[0].DestBlend = D3D12_BLEND_INV_SRC_ALPHA;
    pso.BlendState.RenderTarget[0].BlendOp = D3D12_BLEND_OP_ADD;
    pso.BlendState.RenderTarget[0].SrcBlendAlpha = D3D12_BLEND_ONE;
    pso.BlendState.RenderTarget[0].DestBlendAlpha = D3D12_BLEND_INV_SRC_ALPHA;
    pso.BlendState.RenderTarget[0].BlendOpAlpha = D3D12_BLEND_OP_ADD;
    pso.BlendState.RenderTarget[0].RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
    pso.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
    pso.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
    pso.RasterizerState.DepthClipEnable = TRUE;
    pso.SampleMask = UINT_MAX;
    pso.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
    pso.NumRenderTargets = 1;
    pso.RTVFormats[0] = DXGI_FORMAT_R8G8B8A8_UNORM;
    pso.SampleDesc.Count = 1;
    pso.DepthStencilState.DepthEnable = FALSE;
    pso.DepthStencilState.StencilEnable = FALSE;
    hr = device->CreateGraphicsPipelineState(&pso, IID_PPV_ARGS(&g.pso));
    vs->Release();
    ps->Release();
    if (FAILED(hr)) {
        fprintf(stderr, "[savedata-ui] CreateGraphicsPipelineState failed: %08lX\n", (unsigned long)hr);
        return false;
    }

    D3D12_DESCRIPTOR_HEAP_DESC heap{};
    heap.NumDescriptors = 4;
    heap.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
    heap.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
    if (FAILED(device->CreateDescriptorHeap(&heap, IID_PPV_ARGS(&g.srv_heap)))) {
        fprintf(stderr, "[savedata-ui] SRV heap creation failed\n");
        return false;
    }

    heap.NumDescriptors = 1;
    heap.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
    heap.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_NONE;
    if (FAILED(device->CreateDescriptorHeap(&heap, IID_PPV_ARGS(&g.rtv_heap)))) {
        fprintf(stderr, "[savedata-ui] RTV heap creation failed\n");
        return false;
    }

    return true;
}

bool create_canvas_upload(OverlayCanvas& canvas, UINT width, UINT height, UINT index)
{
    if (canvas.texture && canvas.width == width && canvas.height == height) return true;
    // The current canvas and its shader-visible descriptor may still be in use.
    if (!rsx_d3d12_backend_wait_shared_uploads()) return false;
    OverlayCanvas next;
    next.width = width;
    next.height = height;
    next.bitmap = std::make_unique<Bitmap>(width, height, PixelFormat32bppPARGB);
    if (next.bitmap->GetLastStatus() != Ok) return false;

    D3D12_HEAP_PROPERTIES def{};
    def.Type = D3D12_HEAP_TYPE_DEFAULT;
    D3D12_RESOURCE_DESC td{};
    td.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    td.Width = width;
    td.Height = height;
    td.DepthOrArraySize = 1;
    td.MipLevels = 1;
    td.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    td.SampleDesc.Count = 1;
    if (FAILED(g.device->CreateCommittedResource(&def, D3D12_HEAP_FLAG_NONE, &td,
            D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_PPV_ARGS(&next.texture)))) {
        fprintf(stderr, "[savedata-ui] canvas texture %ux%u creation failed\n", width, height);
        return false;
    }

    D3D12_HEAP_PROPERTIES up{};
    up.Type = D3D12_HEAP_TYPE_UPLOAD;
    D3D12_RESOURCE_DESC bd{};
    bd.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    next.pitch = (width * 4 + 255) & ~255u;
    bd.Width = static_cast<UINT64>(next.pitch) * height;
    bd.Height = 1;
    bd.DepthOrArraySize = 1;
    bd.MipLevels = 1;
    bd.SampleDesc.Count = 1;   /* required for buffers; {} leaves it zero */
    bd.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    if (FAILED(g.device->CreateCommittedResource(&up, D3D12_HEAP_FLAG_NONE, &bd,
            D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, IID_PPV_ARGS(&next.upload)))) {
        fprintf(stderr, "[savedata-ui] canvas upload buffer creation failed\n");
        return false;
    }
    void* mapped = nullptr;
    if (FAILED(next.upload->Map(0, nullptr, &mapped)) || !mapped) {
        fprintf(stderr, "[savedata-ui] canvas upload buffer map failed\n");
        return false;
    }
    next.pixels = static_cast<uint8_t*>(mapped);

    D3D12_SHADER_RESOURCE_VIEW_DESC srv{};
    srv.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    srv.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
    srv.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
    srv.Texture2D.MipLevels = 1;
    D3D12_CPU_DESCRIPTOR_HANDLE cpu = g.srv_heap->GetCPUDescriptorHandleForHeapStart();
    cpu.ptr += static_cast<SIZE_T>(index) *
               g.device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
    g.device->CreateShaderResourceView(next.texture.Get(), &srv, cpu);
    canvas = std::move(next);
    return true;
}

void barrier(ID3D12GraphicsCommandList* list, ID3D12Resource* resource,
             D3D12_RESOURCE_STATES before, D3D12_RESOURCE_STATES after)
{
    D3D12_RESOURCE_BARRIER b{};
    b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    b.Transition.pResource = resource;
    b.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
    b.Transition.StateBefore = before;
    b.Transition.StateAfter = after;
    list->ResourceBarrier(1, &b);
}

/* ---------------------------------------------------------------------------
 * Backend callbacks
 * -----------------------------------------------------------------------*/

int overlay_initialize(void*, void* device, void*, u32, u32, u32, u32)
{
    if (!build_resources(device)) return -1;

    GdiplusStartupInput input;
    if (GdiplusStartup(&g.gdiplus_token, &input, nullptr) == Ok) {
        g.gdiplus_ready = 1;
#ifdef BAKUGAN_LAN_BUILD
        const char* vfs_env = getenv("PS3_VFS_ROOT");
        const char* root_c = !g.vfs_root_utf8.empty() ? g.vfs_root_utf8.c_str() : vfs_env;
        if (bakugan::online_mod::is_active() && root_c && *root_c) {
            const auto raw = bakugan::ui::load_disc_ui_atlases(root_c);
            g.online_atlases = bakugan::ui::build_gdi_atlases(raw);
            printf("[online-ui] disc UI atlases %s\n", g.online_atlases.loaded ? "loaded from D00" : "using fallback");
        }
#endif
    }

    const char* vfs = getenv("PS3_VFS_ROOT");
    std::wstring base = g.vfs_root;
    if (base.empty() && vfs && *vfs) base = utf8(vfs);
    if (g.picker_enabled && !base.empty()) {
        std::wstring path = base + L"\\PS3_GAME\\ICON0.PNG";
        g.disc_icon = Image::FromFile(path.c_str());
        if (!g.disc_icon || g.disc_icon->GetLastStatus() != Ok) {
            if (g.disc_icon) { delete g.disc_icon; g.disc_icon = nullptr; }
            path = base + L"\\ICON0.PNG";
            g.disc_icon = Image::FromFile(path.c_str());
            if (g.disc_icon && g.disc_icon->GetLastStatus() != Ok) {
                delete g.disc_icon; g.disc_icon = nullptr;
            }
        }
    }

    g.prompt_style = rsx_d3d12_backend_get_button_prompts();
    g.ready = 1;
    exit_overlay_ready.store(g.gdiplus_ready != 0, std::memory_order_relaxed);
    return 0;
}

void load_slot_previews(void)
{
    for (int i = 0; i < kMaxSlots; i++) {
        if (g.icons[i]) { delete g.icons[i]; g.icons[i] = nullptr; }
    }
    for (int i = 0; i < g.count && i < kMaxSlots; i++) {
        g.summaries[i] = summarize_slot(g.slots[i], i);
        std::wstring path = utf8(g.slots[i].path) + L"\\ICON0.PNG";
        Image* img = Image::FromFile(path.c_str());
        if (img && img->GetLastStatus() == Ok) g.icons[i] = img;
        else if (img) delete img;
    }
}

void accept_choice(void)
{
    EnterCriticalSection(&g.lock);
    const int sel = __atomic_load_n(&g.sel, __ATOMIC_RELAXED);
    if (g.result == 0 && sel >= 0 && sel < g.count) {
        if (!g.is_save && !g.summaries[sel].check.valid()) {
            fprintf(stderr, "[savedata-ui] blocked invalid load slot '%s' (%s); returning CANCEL\n",
                    g.slots[sel].dirName, g.summaries[sel].check.code());
            g.result = 0;
            SetEvent(g.done);
            LeaveCriticalSection(&g.lock);
            return;
        }
        g.chosen_sel = sel;
        snprintf(g.out_dir, sizeof g.out_dir, "%s", g.slots[sel].dirName);
        g.result = 1;
        SetEvent(g.done);
    }
    LeaveCriticalSection(&g.lock);
}

void cancel_choice(void)
{
    EnterCriticalSection(&g.lock);
    if (g.result == 0) {
        g.result = 0;
        SetEvent(g.done);
    }
    LeaveCriticalSection(&g.lock);
}

void select_slot(int slot)
{
    if (__atomic_exchange_n(&g.sel, slot, __ATOMIC_RELAXED) != slot)
        __atomic_store_n(&g.dirty, 1, __ATOMIC_RELAXED);
}

void move_selection(int delta)
{
    if (g.count <= 0) return;
    const int sel = __atomic_load_n(&g.sel, __ATOMIC_RELAXED);
    select_slot(std::clamp(sel + delta, 0, g.count - 1));
}

HWND overlay_window(void)
{
    if (g.hwnd && IsWindow(g.hwnd))
        return g.hwnd;
    HWND fg = GetActiveWindow();
    char cls[32]{};
    if (fg && GetClassNameA(fg, cls, sizeof cls) > 0 && std::strcmp(cls, "ps3recomp_d3d12") == 0) {
        g.hwnd = fg;
        return g.hwnd;
    }
    HWND found = nullptr;
    while ((found = FindWindowExA(nullptr, found, "ps3recomp_d3d12", nullptr)) != nullptr) {
        DWORD pid = 0;
        GetWindowThreadProcessId(found, &pid);
        if (pid == GetCurrentProcessId()) {
            g.hwnd = found;
            return g.hwnd;
        }
    }
    return nullptr;
}

int hit_canvas(const Layout& l, int count, float x, float y)
{
    const auto inside = [&](const RectF& r) {
        return x >= r.X && x < r.GetRight() && y >= r.Y && y < r.GetBottom();
    };
    if (count > 0 && inside(l.confirm)) return kHitConfirm;
    if (inside(l.cancel)) return kHitCancel;
    for (int row = 0; row < kRowsVisible && l.start + row < count; ++row) {
        if (inside(l.row(row))) return l.start + row;
    }
    return kHitNone;
}

int hit_test(int x, int y)
{
    if (!g.picker_bounds.width || !g.picker_bounds.height) return kHitNone;
    const int sel = __atomic_load_n(&g.sel, __ATOMIC_RELAXED);
    const Layout l = make_layout(g.picker_bounds.width, g.picker_bounds.height, g.count, sel);
    float fx = static_cast<float>(x), fy = static_cast<float>(y);
    RECT client{};
    if (HWND hwnd = overlay_window(); hwnd && GetClientRect(hwnd, &client) &&
        client.right > client.left && client.bottom > client.top) {
        fx = fx * static_cast<float>(g.output_width) / static_cast<float>(client.right - client.left);
        fy = fy * static_cast<float>(g.output_height) / static_cast<float>(client.bottom - client.top);
    }
    fx -= static_cast<float>(g.picker_bounds.x);
    fy -= static_cast<float>(g.picker_bounds.y);
    return hit_canvas(l, g.count, fx, fy);
}

void update_button_hover(int hit)
{
    const int button = (hit == kHitConfirm || hit == kHitCancel) ? hit : kHitNone;
    if (__atomic_exchange_n(&g.hovered_button, button, __ATOMIC_RELAXED) == button)
        return;
    __atomic_store_n(&g.dirty, 1, __ATOMIC_RELAXED);
    if (button != kHitNone) {
        if (HWND hwnd = overlay_window()) {
            TRACKMOUSEEVENT tracking{sizeof tracking, TME_LEAVE, hwnd, 0};
            TrackMouseEvent(&tracking);
        }
    }
}

int overlay_input(void*, unsigned msg, unsigned long long wp, long long lp)
{
    const bool active = __atomic_load_n(&g.active, __ATOMIC_ACQUIRE) != 0;
    const bool blocked = __atomic_load_n(&g.input_blocked, __ATOMIC_RELAXED) != 0;
    if (!active) {
        if (blocked && ((msg >= WM_KEYFIRST && msg <= WM_KEYLAST) ||
                        (msg >= WM_MOUSEFIRST && msg <= WM_MOUSELAST) ||
                        msg == WM_INPUT))
            return 1;
#ifdef BAKUGAN_LAN_BUILD
        if (bakugan::extras::input(msg, wp, lp, g.picker_bounds)) return 1;
        if (bakugan::online_mod::is_active() &&
            bakugan::online_ui::overlay_handle_window_msg(
                msg, wp, lp, int(g.picker_bounds.x), int(g.picker_bounds.y),
                int(g.picker_bounds.width), int(g.picker_bounds.height))) {
            return 1;
        }
#endif
        return 0;
    }

    const bool pc_controls = bakugan_input_pc_controls_enabled();
    if (!pc_controls && ((msg >= WM_KEYFIRST && msg <= WM_KEYLAST) ||
                        (msg >= WM_MOUSEFIRST && msg <= WM_MOUSELAST) || msg == WM_INPUT))
        return 1;

    switch (msg) {
    case WM_KEYDOWN:
        switch (wp) {
        case VK_UP:    move_selection(-1); return 1;
        case VK_DOWN:  move_selection(1);  return 1;
        case VK_PRIOR: move_selection(-kRowsVisible); return 1;
        case VK_NEXT:  move_selection(kRowsVisible);  return 1;
        case VK_HOME:  select_slot(0); return 1;
        case VK_END:   select_slot(g.count ? g.count - 1 : 0); return 1;
        case VK_RETURN:
        case VK_SPACE: accept_choice(); return 1;
        case VK_ESCAPE: cancel_choice(); return 1;
        }
        return 1;   /* modal: the game must not see the menu keys */
    case WM_MOUSEMOVE: {
        int hit = hit_test(GET_X_LPARAM(lp), GET_Y_LPARAM(lp));
        update_button_hover(hit);
        if (hit >= 0) select_slot(hit);
        return 1;
    }
    case WM_MOUSELEAVE:
    case WM_KILLFOCUS:
        update_button_hover(kHitNone);
        return 0;
    case WM_LBUTTONDOWN: {
        int hit = hit_test(GET_X_LPARAM(lp), GET_Y_LPARAM(lp));
        if (hit == kHitConfirm) accept_choice();
        else if (hit == kHitCancel) cancel_choice();
        else if (hit >= 0) select_slot(hit);
        return 1;
    }
    case WM_LBUTTONDBLCLK:
        if (hit_test(GET_X_LPARAM(lp), GET_Y_LPARAM(lp)) >= 0) accept_choice();
        return 1;
    case WM_MOUSEWHEEL: {
        int delta = GET_WHEEL_DELTA_WPARAM(wp);
        move_selection(delta > 0 ? -1 : 1);
        return 1;
    }
    case WM_SETCURSOR:
        if (LOWORD(lp) == HTCLIENT) {
            SetCursor(LoadCursor(nullptr, IDC_ARROW));
            return 1;
        }
        return 0;
    }
    if ((msg >= WM_KEYFIRST && msg <= WM_KEYLAST) ||
        (msg >= WM_MOUSEFIRST && msg <= WM_MOUSELAST) ||
        msg == WM_INPUT)
        return 1;
    return 0;
}

void poll_pad(void)
{
    static WORD previous;
    static ULONGLONG last_repeat;
    XINPUT_STATE state;
    memset(&state, 0, sizeof state);
    ps3_host_pad_report mapped{};
    const bool provider = bakugan_input_gamepad_snapshot(&mapped);
    WORD now = 0;
    if (provider) {
        if (mapped.buttons & (1u << 4)) now |= XINPUT_GAMEPAD_DPAD_UP;
        if (mapped.buttons & (1u << 6)) now |= XINPUT_GAMEPAD_DPAD_DOWN;
        if (mapped.buttons & (1u << 14)) now |= XINPUT_GAMEPAD_A;
        if (mapped.buttons & (1u << 13)) now |= XINPUT_GAMEPAD_B;
    } else {
        if (XInputGetState(0, &state) != ERROR_SUCCESS) { previous = 0; return; }
        now = state.Gamepad.wButtons;
    }
    if (!g.pad_primed) {
        /* The button that opened the save menu is still held here; only an
         * edge after the picker is visible should act on it. */
        previous = now;
        g.pad_primed = 1;
        return;
    }
    const WORD pressed = static_cast<WORD>(now & ~previous);
    previous = now;
    const ULONGLONG t = GetTickCount64();
    const bool repeat = (now & (XINPUT_GAMEPAD_DPAD_UP | XINPUT_GAMEPAD_DPAD_DOWN)) &&
                        (t - last_repeat > 220);
    if (pressed & XINPUT_GAMEPAD_DPAD_UP || (repeat && (now & XINPUT_GAMEPAD_DPAD_UP))) {
        move_selection(-1); last_repeat = t;
    } else if (pressed & XINPUT_GAMEPAD_DPAD_DOWN ||
               (repeat && (now & XINPUT_GAMEPAD_DPAD_DOWN))) {
        move_selection(1); last_repeat = t;
    } else if (pressed & XINPUT_GAMEPAD_A) {
        accept_choice();
    } else if (pressed & XINPUT_GAMEPAD_B) {
        cancel_choice();
    }
}

void draw_canvas(ID3D12GraphicsCommandList* list, OverlayCanvas& canvas, UINT index,
                 const rsx_d3d12_output_rect& bounds, D3D12_CPU_DESCRIPTOR_HANDLE rtv)
{
    if (canvas.dirty) {
        if (canvas.state != D3D12_RESOURCE_STATE_COPY_DEST)
            barrier(list, canvas.texture.Get(), canvas.state, D3D12_RESOURCE_STATE_COPY_DEST);
        D3D12_TEXTURE_COPY_LOCATION dst{};
        dst.pResource = canvas.texture.Get();
        dst.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
        D3D12_TEXTURE_COPY_LOCATION src{};
        src.pResource = canvas.upload.Get();
        src.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
        src.PlacedFootprint.Footprint = {DXGI_FORMAT_B8G8R8A8_UNORM, canvas.width, canvas.height, 1, canvas.pitch};
        list->CopyTextureRegion(&dst, 0, 0, 0, &src, nullptr);
        barrier(list, canvas.texture.Get(), D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
        canvas.state = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
        canvas.dirty = false;
    }
    if (canvas.state != D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE) return;

    list->OMSetRenderTargets(1, &rtv, FALSE, nullptr);
    const D3D12_VIEWPORT vp{float(bounds.x), float(bounds.y), float(bounds.width), float(bounds.height), 0, 1};
    const D3D12_RECT sc{LONG(bounds.x), LONG(bounds.y), LONG(bounds.x + bounds.width), LONG(bounds.y + bounds.height)};
    list->RSSetViewports(1, &vp);
    list->RSSetScissorRects(1, &sc);
    ID3D12DescriptorHeap* heaps[] = {g.srv_heap};
    list->SetDescriptorHeaps(1, heaps);
    list->SetGraphicsRootSignature(g.root);
    list->SetPipelineState(g.pso);
    auto srv = g.srv_heap->GetGPUDescriptorHandleForHeapStart();
    srv.ptr += static_cast<UINT64>(index) *
               g.device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
    list->SetGraphicsRootDescriptorTable(0, srv);
    list->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    list->DrawInstanced(3, 1, 0, 0);
}

int overlay_record(void*, void* command_list, void* target, u32, const rsx_d3d12_overlay_frame* frame)
{
    static int was_active = 0;
    static auto last_exit = player::ExitDialog::Closed;
    if (!g.ready) return 0;
    const int active = __atomic_load_n(&g.active, __ATOMIC_ACQUIRE);
    const auto exit = active ? player::ExitDialog::Closed : bakugan_input_exit_selection();
    if (active && !was_active) {
        g.prev_cursor = SetCursor(LoadCursor(nullptr, IDC_ARROW));
    } else if (!active && was_active) {
        SetCursor(g.prev_cursor);
        if (HWND hwnd = overlay_window(); hwnd && GetForegroundWindow() == hwnd) {
            POINT pt{};
            RECT client{};
            if (GetCursorPos(&pt) && ScreenToClient(hwnd, &pt) &&
                GetClientRect(hwnd, &client) && PtInRect(&client, pt)) {
                SendMessageA(hwnd, WM_SETCURSOR, (WPARAM)hwnd, MAKELPARAM(HTCLIENT, WM_MOUSEMOVE));
            }
        }
    }
    was_active = active;
    if (!frame->diagnostics) g.next_hud_update = 0;
#ifdef BAKUGAN_LAN_BUILD
    const bool online_want = !active && exit == player::ExitDialog::Closed &&
                             bakugan::online_mod::is_active();
#else
    const bool online_want = false;
#endif
    bakugan::ptbr::CaptionView caption_view;
    const uint64_t caption_now = bakugan::ptbr::steady_ms();
    if (bakugan::ptbr::caption_runtime().has_deferred_voices()) {
        static uint64_t last_voice_scan = 0;
        if (caption_now - last_voice_scan >= 60) {
            last_voice_scan = caption_now;
            const auto aliases = bakugan::ptbr::caption_runtime().deferred_aliases();
            for (const auto &alias : aliases)
                bakugan_voice_scan_selection_alias(alias.c_str());
        }
    }
    bakugan::ptbr::caption_runtime().poll_audio_slots(vm_base, caption_now);
    bakugan::ptbr::caption_runtime().flush_deferred_voices(caption_now, 1500);
    const bool caption_want = !active && exit == player::ExitDialog::Closed &&
                              bakugan::ptbr::caption_runtime().current_view(caption_now, caption_view);
    if ((!active && exit == player::ExitDialog::Closed && !frame->diagnostics &&
         !online_want && !caption_want) || !g.gdiplus_ready) {
        last_exit = player::ExitDialog::Closed;
        return 0;
    }
    const auto& content = frame->content;
    if (!content.width || !content.height) return 0;
    g.picker_bounds = content;

    auto* list = static_cast<ID3D12GraphicsCommandList*>(command_list);
    auto* res = static_cast<ID3D12Resource*>(target);
    const auto rtv = g.rtv_heap->GetCPUDescriptorHandleForHeapStart();
    g.device->CreateRenderTargetView(res, nullptr, rtv);

    if (exit != player::ExitDialog::Closed) {
        const bool size_changed = g.picker.width != content.width || g.picker.height != content.height;
        if (create_canvas_upload(g.picker, content.width, content.height, PICKER_SRV)) {
            if (size_changed || exit != last_exit) {
                render_exit_dialog(g.picker, exit);
                last_exit = upload_canvas(g.picker) ? exit : player::ExitDialog::Closed;
            }
            draw_canvas(list, g.picker, PICKER_SRV, content, rtv);
        }
    } else if (active) {
        poll_pad();
        const int prompt_style = rsx_d3d12_backend_get_button_prompts();
        if (prompt_style != g.prompt_style) {
            g.prompt_style = prompt_style;
            __atomic_store_n(&g.dirty, 1, __ATOMIC_RELAXED);
        }
        if (g.previews_dirty) {
            load_slot_previews();
            g.previews_dirty = 0;
        }
        g.picker_bounds = content;
        g.output_width = frame->output_width;
        g.output_height = frame->output_height;
        const bool size_changed = g.picker.width != content.width || g.picker.height != content.height;
        if (create_canvas_upload(g.picker, content.width, content.height, PICKER_SRV)) {
            if (__atomic_exchange_n(&g.dirty, 0, __ATOMIC_RELAXED) || size_changed ||
                last_exit != player::ExitDialog::Closed) {
                render_picker(g.picker);
                if (!upload_canvas(g.picker))
                    __atomic_store_n(&g.dirty, 1, __ATOMIC_RELAXED);
            }
            draw_canvas(list, g.picker, PICKER_SRV, content, rtv);
        }
    }
    if (exit == player::ExitDialog::Closed)
        last_exit = exit;

    if (caption_want) {
        static std::string cached_text;
        static int cached_width = 0;
        if (cached_text != caption_view.text || cached_width != int(content.width) ||
            !g.captions.bitmap) {
            const auto bitmap = bakugan::ptbr::caption_runtime().render_text(
                caption_view.text, int(content.width));
            if (bitmap.width > 0 && bitmap.height > 0 &&
                create_canvas_upload(g.captions, UINT(bitmap.width), UINT(bitmap.height),
                                     CAPTION_SRV)) {
                BitmapData bits{};
                const Rect area(0, 0, bitmap.width, bitmap.height);
                if (g.captions.bitmap->LockBits(&area, ImageLockModeWrite,
                                                PixelFormat32bppPARGB, &bits) == Ok) {
                    auto *dst = static_cast<uint8_t *>(bits.Scan0);
                    for (int y = 0; y < bitmap.height; ++y)
                        memcpy(dst + ptrdiff_t(y) * bits.Stride,
                               bitmap.bgra.data() + size_t(y) * bitmap.width * 4,
                               size_t(bitmap.width) * 4);
                    g.captions.bitmap->UnlockBits(&bits);
                    if (upload_canvas(g.captions)) {
                        cached_text = caption_view.text;
                        cached_width = int(content.width);
                    }
                }
            }
        }
        if (g.captions.width && g.captions.height && g.captions.bitmap) {
            const int cw = int(content.width);
            const int ch = int(content.height);
            const int bx = int(content.x);
            const int by = int(content.y);
            const int bh = int(g.captions.height);
            int x = bx + (cw - int(g.captions.width)) / 2;
            int y = by;
            switch (caption_view.placement) {
            case bakugan::ptbr::CaptionPlacement::Selection:
                y = by + int(ch * 0.51) - bh / 2;
                break;
            case bakugan::ptbr::CaptionPlacement::BelowBanner:
                y = by + int(ch * 0.975) - bh;
                break;
            case bakugan::ptbr::CaptionPlacement::AboveTips: {
                const double vh = std::min(double(ch), double(cw) * 9.0 / 16.0);
                const double bottom = std::min(double(ch) * 0.88,
                                               double(ch) * 0.5 + 0.345 * vh);
                y = by + int(bottom) - bh;
                break;
            }
            case bakugan::ptbr::CaptionPlacement::WinGap: {
                const int previous = int(ch * 0.975) - bh;
                const int clearance = std::max(0, previous - int(ch * 0.905 + 0.999));
                const int shift = std::min(int(ch * 0.012 + 0.5), clearance);
                y = by + previous - shift;
                break;
            }
            default:
                y = by + int(ch * 0.88) - bh;
                break;
            }
            y = std::max(by, std::min(y, by + ch - bh));
            const rsx_d3d12_output_rect rect{
                u32(std::max(0, x)), u32(std::max(0, y)), g.captions.width, g.captions.height};
            draw_canvas(list, g.captions, CAPTION_SRV, rect, rtv);
        }
    }

#ifdef BAKUGAN_LAN_BUILD
    if (online_want && create_canvas_upload(g.online, content.width, content.height, ONLINE_SRV)) {
        Graphics ogr(g.online.bitmap.get());
        ogr.Clear(Color(0, 0, 0, 0));
        bakugan::online_ui::overlay_tick_and_render(
            ogr, int(content.width), int(content.height), g.online_atlases,
            cellGcm_flip_request_count(), true);
        if (bakugan::online_ui::overlay_is_visible() && upload_canvas(g.online)) {
            draw_canvas(list, g.online, ONLINE_SRV, content, rtv);
        }
    }
#endif

    if (frame->diagnostics && create_canvas_upload(g.diagnostics, HUD_WIDTH, HUD_HEIGHT, DIAGNOSTICS_SRV)) {
        const ULONGLONG now = GetTickCount64();
        if (now >= g.next_hud_update) {
            render_diagnostics(g.diagnostics, *frame);
            if (upload_canvas(g.diagnostics)) g.next_hud_update = now + 500;
        }
        const u32 inset = std::min(12u, std::min(content.width, content.height) / 8);
        const u32 panel_width = std::min({HUD_WIDTH, content.width - 2 * inset,
                                        (content.height - 2 * inset) * HUD_WIDTH / HUD_HEIGHT});
        const rsx_d3d12_output_rect panel{content.x + inset, content.y + inset,
                                         panel_width, panel_width * HUD_HEIGHT / HUD_WIDTH};
        draw_canvas(list, g.diagnostics, DIAGNOSTICS_SRV, panel, rtv);
    }
    return 0;
}

void overlay_shutdown(void*)
{
#ifdef BAKUGAN_LAN_BUILD
    bakugan::online_ui::overlay_shutdown();
    g.online_atlases = {};
#endif
    exit_overlay_ready.store(false, std::memory_order_relaxed);
    g.ready = 0;
    if (g.done) SetEvent(g.done);
    g.gdi_cache.clear();
    for (int i = 0; i < kMaxSlots; i++) {
        if (g.icons[i]) { delete g.icons[i]; g.icons[i] = nullptr; }
    }
    if (g.disc_icon) { delete g.disc_icon; g.disc_icon = nullptr; }
    g.picker = {};
    g.diagnostics = {};
    g.online = {};
    g.captions = {};
    if (g.srv_heap) { g.srv_heap->Release(); g.srv_heap = nullptr; }
    if (g.rtv_heap) { g.rtv_heap->Release(); g.rtv_heap = nullptr; }
    if (g.pso) { g.pso->Release(); g.pso = nullptr; }
    if (g.root) { g.root->Release(); g.root = nullptr; }
    if (g.gdiplus_ready) {
        GdiplusShutdown(g.gdiplus_token);
        g.gdiplus_ready = 0;
    }
    g.device = nullptr;
}

/* ---------------------------------------------------------------------------
 * Chooser
 * -----------------------------------------------------------------------*/

void wait_for_input_release(void)
{
    for (int i = 0; i < 40; i++) {
        XINPUT_STATE state;
        memset(&state, 0, sizeof state);
        ps3_host_pad_report mapped{};
        bool any = bakugan_input_gamepad_snapshot(&mapped)
                       ? mapped.buttons != 0
                       : (XInputGetState(0, &state) == ERROR_SUCCESS && state.Gamepad.wButtons != 0);
        if (bakugan_input_pc_controls_enabled()) {
            any = any || (GetAsyncKeyState(VK_RETURN) & 0x8000) != 0;
            any = any || (GetAsyncKeyState(VK_SPACE) & 0x8000) != 0;
            any = any || (GetAsyncKeyState(VK_ESCAPE) & 0x8000) != 0;
            any = any || (GetAsyncKeyState(VK_UP) & 0x8000) != 0;
            any = any || (GetAsyncKeyState(VK_DOWN) & 0x8000) != 0;
            any = any || (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
        }
        if (!any) break;
        Sleep(25);
    }
}

void finish_choice()
{
    wait_for_input_release();
    __atomic_store_n(&g.input_blocked, 0, __ATOMIC_RELAXED);
}

int pick_slot(int is_save, const CellSaveDataSlotInfo* slots, int count, int focus,
              const char* new_name, char* out_dir, size_t out_size)
{
    (void)new_name;
    if (!g.ready) return -1;   /* backend not up: use the headless default */

    EnterCriticalSection(&g.lock);
    __atomic_store_n(&g.input_blocked, 1, __ATOMIC_RELAXED);
    g.is_save = is_save;
    g.require_story_char = (!is_save && bakugan_battle_arena_char_load_active()) ? 1 : 0;
    g.count = count < kMaxSlots ? count : kMaxSlots;
    if (g.count < 0) g.count = 0;
    for (int i = 0; i < g.count; i++) g.slots[i] = slots[i];
    __atomic_store_n(&g.sel, (focus >= 0 && focus < g.count) ? focus : 0, __ATOMIC_RELAXED);
    __atomic_store_n(&g.hovered_button, kHitNone, __ATOMIC_RELAXED);
    g.chosen_sel = -1;
    g.result = 0;
    g.prompt_style = rsx_d3d12_backend_get_button_prompts();
    __atomic_store_n(&g.dirty, 1, __ATOMIC_RELAXED);
    g.previews_dirty = 1;
    g.pad_primed = 0;
    ResetEvent(g.done);
    __atomic_store_n(&g.active, 1, __ATOMIC_RELEASE);
    LeaveCriticalSection(&g.lock);

    WaitForSingleObject(g.done, INFINITE);

    EnterCriticalSection(&g.lock);
    int result = g.result;
    const int chosen_sel = g.chosen_sel;
    CellSaveDataSlotInfo picked{};
    const bool have_picked = (result == 1 && chosen_sel >= 0 && chosen_sel < g.count);
    if (have_picked)
        picked = g.slots[chosen_sel];
    __atomic_store_n(&g.active, 0, __ATOMIC_RELAXED);
    if (result == 1) snprintf(out_dir, out_size, "%s", g.out_dir);
    LeaveCriticalSection(&g.lock);

    if (have_picked && !is_save) {
        const auto check = bakugan::validate_bakugan_save_slot(
            utf8(picked.path), picked.dirName, g.require_story_char != 0);
        if (!check.valid()) {
            fprintf(stderr, "[savedata-ui] defense-in-depth blocked load slot '%s' (%s) -> CANCEL\n",
                    picked.dirName, check.code());
            result = 0;
            if (out_dir && out_size > 0) out_dir[0] = '\0';
        }
    }

    if (have_picked && result == 1) {
        const std::wstring picked_path = utf8(picked.path);
        const auto slot_mode = bakugan::read_slot_challenge_mode(picked_path);
        const auto active_mode = bakugan::challenge_active_mode();
        std::wstring bound_path = picked_path;
        if (slot_mode != active_mode) {
            std::string new_dir;
            std::wstring new_path;
            const bool ok = is_save
                                ? bakugan::allocate_fresh_slot_for_mode(
                                      picked_path, picked.dirName, active_mode,
                                      bakugan::challenge_active_seed(), new_dir, new_path)
                                : bakugan::clone_save_slot_for_mode(
                                      picked_path, picked.dirName, active_mode,
                                      bakugan::challenge_active_seed(), new_dir, new_path);
            if (ok) {
                snprintf(out_dir, out_size, "%s", new_dir.c_str());
                bakugan::challenge_bind_slot(new_path);
                bound_path = new_path;
                printf("[savedata-ui] mode mismatch (slot=%s active=%s): %s '%s' -> '%s'\n",
                       bakugan::challenge_mode_name(slot_mode),
                       bakugan::challenge_mode_name(active_mode),
                       is_save ? "allocated" : "cloned",
                       picked.dirName, out_dir);
            } else {
                fprintf(stderr,
                        "[savedata-ui] warning: failed to separate slot '%s' for mode=%s; using original\n",
                        picked.dirName, bakugan::challenge_mode_name(active_mode));
                bakugan::challenge_bind_slot(picked_path);
            }
        } else {
            bakugan::challenge_bind_slot(picked_path);
        }
        // Discard pending autosave triggers before the load/save executes; bind
        // the active profile only after cellSaveData completes successfully.
        if (!g.require_story_char)
            bakugan::flow::discard_pending_for_transition(!is_save);
    }

    if (result != 1)
        g.require_story_char = 0;

    finish_choice();
    bakugan::flow::on_savedata_event("savedata_pick", is_save != 0,
                                     result == 1 ? out_dir : "", result);
    printf("[savedata-ui] %s -> '%s'\n", is_save ? "save" : "load",
           result == 1 ? out_dir : "(cancelled)");
    return result;
}

void on_savedata_complete(int is_save, const char* dir_name, const char* save_path)
{
    bakugan::challenge_on_savedata_complete(is_save, dir_name, save_path);
    const bool char_import = !is_save && (g.require_story_char != 0 ||
                                          bakugan_battle_arena_char_load_active());
    g.require_story_char = 0;
    if (!dir_name || !dir_name[0] || !save_path || !save_path[0])
        return;
    if (std::strstr(dir_name, "SYSTEM-DATA") != nullptr || char_import)
        return;
    bakugan::flow::bind_active_slot(utf8(save_path), dir_name, is_save == 0);
    bakugan::flow::on_savedata_event("savedata_complete", is_save != 0, dir_name, 1);
}

} // namespace

// The private picker has no window, but the button that opened Manual must
// still be released before the guest selector regains control.
void bakugan_manual_release_input()
{
    __atomic_store_n(&g.input_blocked, 1, __ATOMIC_RELAXED);
    finish_choice();
}

bool bakugan_exit_overlay_ready() {
    return exit_overlay_ready.load(std::memory_order_relaxed);
}

HWND bakugan_overlay_hwnd() {
    return overlay_window();
}

extern "C" bool bakugan_savedata_overlay_active() {
#ifdef BAKUGAN_LAN_BUILD
    if (bakugan::online_ui::overlay_blocks_guest_input()) return true;
#endif
    return __atomic_load_n(&g.active, __ATOMIC_RELAXED) != 0 ||
           __atomic_load_n(&g.input_blocked, __ATOMIC_RELAXED) != 0;
}

void bakugan_savedata_overlay_install(const char* vfs_root)
{
    const char* off = getenv("PS3_SAVEDATA_UI");
    g.picker_enabled = !(off && *off == '0');
    if (vfs_root && *vfs_root) g.vfs_root_utf8 = vfs_root;
    if (g.picker_enabled) {
        if (vfs_root && *vfs_root) g.vfs_root = utf8(vfs_root);
        InitializeCriticalSection(&g.lock);
        g.done = CreateEventA(nullptr, FALSE, FALSE, nullptr);
        g.picker_enabled = g.done != nullptr;
    }

    static rsx_d3d12_host_overlay overlay{};
    overlay.userdata = nullptr;
    overlay.initialize = overlay_initialize;
    overlay.record = overlay_record;
    overlay.input = overlay_input;
    overlay.shutdown = overlay_shutdown;
    if (rsx_d3d12_backend_set_host_overlay(&overlay) != 0) {
        printf("[savedata-ui] backend does not accept a host overlay\n");
        return;
    }
    ps3_savedata_set_complete_hook(on_savedata_complete);
    if (g.picker_enabled) {
        ps3_savedata_set_chooser(pick_slot);
        printf("[savedata-ui] in-game save picker installed\n");
    }
}
