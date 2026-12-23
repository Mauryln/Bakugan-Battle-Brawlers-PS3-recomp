#define NOMINMAX
#include "launcher_theme.h"
#include <commctrl.h>
#include <objidl.h>
#include <gdiplus.h>
#include <algorithm>
#include <filesystem>
#include <memory>

#ifndef BAKUGAN_VERSION
#define BAKUGAN_VERSION "0.0.0"
#endif
#define BAKUGAN_WIDE2(s) L##s
#define BAKUGAN_WIDE(s) BAKUGAN_WIDE2(s)

namespace launcher_theme {
namespace {
constexpr BakuganThemePalette kDefaultPalette{
    0x100F12, 0x1C191D, 0x282226, 0x4A383D, 0xF7F1EC, 0xB6AAAD,
    0xB02C3F, 0xEDBF71, 0x451823, 0x181519, 0xAC273D, 0xC9374D,
    0x811B2B, 0x462F36, 0x3C282E, 0x652734, 0xA1979A,
};
BakuganThemePalette current = kDefaultPalette;
ULONG_PTR token = 0;
std::unique_ptr<Gdiplus::Bitmap> controller;
std::unique_ptr<Gdiplus::Bitmap> card_images[2];
HBRUSH panel_brush = nullptr, base_brush = nullptr;
HWND hovered_button = nullptr;

COLORREF color(uint32_t rgb) {
    return RGB((rgb >> 16) & 0xFFu, (rgb >> 8) & 0xFFu, rgb & 0xFFu);
}

void fill(HDC dc, const RECT &bounds, COLORREF value) {
    HBRUSH brush = CreateSolidBrush(value);
    FillRect(dc, &bounds, brush);
    DeleteObject(brush);
}

void draw_text(HDC dc, const wchar_t *text, RECT bounds, int height, int weight, COLORREF value) {
    HFONT font = CreateFontW(-height, 0, 0, 0, weight, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                             OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                             DEFAULT_PITCH, L"Segoe UI");
    auto previous = SelectObject(dc, font);
    SetTextColor(dc, value);
    DrawTextW(dc, text, -1, &bounds, DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS);
    SelectObject(dc, previous);
    DeleteObject(font);
}

void recreate_brushes() {
    if (panel_brush)
        DeleteObject(panel_brush);
    if (base_brush)
        DeleteObject(base_brush);
    panel_brush = CreateSolidBrush(color(current.panel));
    base_brush = CreateSolidBrush(color(current.base));
}

LRESULT CALLBACK button_subclass(HWND button, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR id, DWORD_PTR) {
    if (msg == WM_MOUSEMOVE && hovered_button != button) {
        TRACKMOUSEEVENT tracking{sizeof(tracking), TME_LEAVE, button, 0};
        if (TrackMouseEvent(&tracking)) {
            HWND previous = hovered_button;
            hovered_button = button;
            if (previous) InvalidateRect(previous, nullptr, FALSE);
            InvalidateRect(button, nullptr, FALSE);
        }
    } else if (msg == WM_MOUSELEAVE && hovered_button == button) {
        hovered_button = nullptr;
        InvalidateRect(button, nullptr, FALSE);
    } else if (msg == WM_NCDESTROY) {
        if (hovered_button == button) hovered_button = nullptr;
        RemoveWindowSubclass(button, button_subclass, id);
    }
    return DefSubclassProc(button, msg, wp, lp);
}
} // namespace

void initialize(const std::wstring &directory) {
    current = kDefaultPalette;
    recreate_brushes();
    Gdiplus::GdiplusStartupInput input;
    if (Gdiplus::GdiplusStartup(&token, &input, nullptr) != Gdiplus::Ok) {
        token = 0;
        return;
    }
    const auto image = std::filesystem::path(directory) / L"assets/launcher/Control.png";
    controller.reset(Gdiplus::Bitmap::FromFile(image.c_str()));
    if (controller && controller->GetLastStatus() != Gdiplus::Ok) controller.reset();
}

void apply_palette(const BakuganThemePalette &palette) {
    current = palette;
    recreate_brushes();
}

void reset_palette() {
    current = kDefaultPalette;
    recreate_brushes();
}

COLORREF highlight_color() { return color(current.highlight); }
COLORREF accent_color() { return color(current.accent); }
COLORREF text_color() { return color(current.text); }
COLORREF muted_color() { return color(current.muted); }
COLORREF panel_color() { return color(current.panel); }
COLORREF base_color() { return color(current.base); }
COLORREF border_color() { return color(current.border); }

Gdiplus::Bitmap *controller_image() { return controller.get(); }

Gdiplus::Bitmap *card_image(int style, const std::wstring &pack) {
    if (!token || style < 1 || style > 2 || pack.empty()) return nullptr;
    auto &image = card_images[style - 1];
    if (!image) {
        image.reset(Gdiplus::Bitmap::FromFile((pack + L".png").c_str()));
        if (image && image->GetLastStatus() != Gdiplus::Ok) image.reset();
    }
    return image.get();
}

void shutdown() {
    controller.reset();
    for (auto &image : card_images) image.reset();
    if (token) Gdiplus::GdiplusShutdown(token);
    token = 0;
    if (panel_brush) DeleteObject(panel_brush);
    if (base_brush) DeleteObject(base_brush);
    panel_brush = nullptr;
    base_brush = nullptr;
}

Layout measure_layout(const RECT &client) {
    const float scale = std::min(static_cast<float>(client.right) / WIDTH, static_cast<float>(client.bottom) / HEIGHT);
    return {scale, static_cast<int>((client.right - WIDTH * scale) / 2.f),
                   static_cast<int>((client.bottom - HEIGHT * scale) / 2.f)};
}

void paint(HWND window, HDC dc, bool mods_tab) {
    using namespace Gdiplus;
    RECT client{};
    GetClientRect(window, &client);
    const auto [scale, x, y] = measure_layout(client);
    if (scale <= 0) return;
    if (!base_brush) recreate_brushes();
    FillRect(dc, &client, base_brush);

    if (token) {
        Graphics graphics(dc);
        const Matrix transform(scale, 0.f, 0.f, scale, static_cast<float>(x), static_cast<float>(y));
        graphics.SetTransform(&transform);
        const RectF header(16, 18, 968, 92);
        LinearGradientBrush header_fill(header, Color(255, GetRValue(color(current.header_start)),
                                                      GetGValue(color(current.header_start)),
                                                      GetBValue(color(current.header_start))),
                                        Color(255, GetRValue(color(current.header_end)),
                                              GetGValue(color(current.header_end)),
                                              GetBValue(color(current.header_end))),
                                        LinearGradientModeHorizontal);
        SolidBrush panel(Color(255, GetRValue(color(current.panel)), GetGValue(color(current.panel)),
                               GetBValue(color(current.panel))));
        Pen outline(Color(255, GetRValue(color(current.border)), GetGValue(color(current.border)),
                          GetBValue(color(current.border))));
        SolidBrush accent(Color(255, GetRValue(color(current.accent)), GetGValue(color(current.accent)),
                               GetBValue(color(current.accent))));
        graphics.FillRectangle(&header_fill, header);
        graphics.DrawRectangle(&outline, header);
        graphics.FillRectangle(&accent, RectF(16, 18, 4, 92));
        graphics.FillRectangle(&panel, RectF(692, 18, 292, 92));
        SolidBrush gold(Color(255, GetRValue(color(current.highlight)), GetGValue(color(current.highlight)),
                              GetBValue(color(current.highlight))));
        if (mods_tab) {
            const RectF full_card(16, 128, 968, 641);
            graphics.FillRectangle(&panel, full_card);
            graphics.DrawRectangle(&outline, full_card);
            graphics.FillRectangle(&gold, RectF(36, 166, 28, 2));
        } else {
            for (const RectF &card : {RectF(16, 128, 302, 641), RectF(332, 128, 652, 641)}) {
                graphics.FillRectangle(&panel, card);
                graphics.DrawRectangle(&outline, card);
            }
            graphics.FillRectangle(&gold, RectF(32, 156, 24, 2));
            graphics.FillRectangle(&gold, RectF(348, 156, 24, 2));
        }
        graphics.DrawLine(&outline, 16.f, 785.f, 984.f, 785.f);
    }

    const auto area = [=](int left, int top, int right, int bottom) {
        return RECT{x + LONG(left * scale), y + LONG(top * scale), x + LONG(right * scale), y + LONG(bottom * scale)};
    };
    int saved = SaveDC(dc);
    SetBkMode(dc, TRANSPARENT);
    draw_text(dc, L"Bakugan: Battle Brawlers", area(36, 32, 676, 74), int(34 * scale), FW_BOLD, color(current.text));
    draw_text(dc, L"v" BAKUGAN_WIDE(BAKUGAN_VERSION), area(38, 74, 676, 99), int(15 * scale), FW_SEMIBOLD, color(current.highlight));
    RestoreDC(dc, saved);
}

HBRUSH control_color(HWND, HDC dc, bool footer) {
    if (!panel_brush || !base_brush) recreate_brushes();
    SetTextColor(dc, color(current.text));
    SetBkColor(dc, footer ? color(current.base) : color(current.panel));
    return footer ? base_brush : panel_brush;
}

void track_button(HWND button) { SetWindowSubclass(button, button_subclass, 1, 0); }

void draw_button(const DRAWITEMSTRUCT &item, bool primary, Gdiplus::Bitmap *preview) {
    int saved = SaveDC(item.hDC);
    const bool pressed = (item.itemState & ODS_SELECTED) != 0;
    const bool hovered = item.hwndItem == hovered_button;
    const bool focused = (item.itemState & ODS_FOCUS) != 0;
    const COLORREF value = primary ? color(pressed ? current.primary_pressed
                                                  : hovered ? current.primary_hover : current.primary)
                                   : color(pressed ? current.secondary_pressed
                                                   : hovered ? current.secondary_hover : current.field);
    fill(item.hDC, item.rcItem, value);
    HBRUSH edge = CreateSolidBrush(focused || hovered ? color(current.highlight) : color(current.border));
    FrameRect(item.hDC, &item.rcItem, edge);
    DeleteObject(edge);
    SetBkMode(item.hDC, TRANSPARENT);
    SetTextColor(item.hDC, (item.itemState & ODS_DISABLED) ? color(current.disabled_text) : color(current.text));
    auto font = (HFONT)SendMessageW(item.hwndItem, WM_GETFONT, 0, 0);
    if (font) SelectObject(item.hDC, font);
    wchar_t text[256]{};
    GetWindowTextW(item.hwndItem, text, 256);
    RECT area = item.rcItem;
    if (preview && preview->GetLastStatus() == Gdiplus::Ok) {
        const int w = area.right - area.left, h = area.bottom - area.top;
        const int height = (std::min)(h * 4 / 5, w * 6 / 5);
        const int width = height * 3 / 4;
        Gdiplus::Graphics graphics(item.hDC);
        graphics.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
        graphics.DrawImage(preview, (w - width) / 2, h / 25, width, height);
        area.top += height + h / 25;
    }
    InflateRect(&area, -4, 0);
    if (pressed) OffsetRect(&area, 1, 1);
    DrawTextW(item.hDC, text, -1, &area, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    RestoreDC(item.hDC, saved);
}

void draw_combo(const DRAWITEMSTRUCT &item) {
    const bool selected = (item.itemState & ODS_SELECTED) && !(item.itemState & ODS_COMBOBOXEDIT);
    fill(item.hDC, item.rcItem, color(selected ? current.selected : current.field));
    if (item.itemID == UINT(-1)) return;
    const LRESULT size = SendMessageW(item.hwndItem, CB_GETLBTEXTLEN, item.itemID, 0);
    if (size == CB_ERR) return;
    std::wstring text(static_cast<size_t>(size) + 1, L'\0');
    SendMessageW(item.hwndItem, CB_GETLBTEXT, item.itemID, reinterpret_cast<LPARAM>(text.data()));
    const int saved = SaveDC(item.hDC);
    SetBkMode(item.hDC, TRANSPARENT);
    SetTextColor(item.hDC, color(current.text));
    auto font = (HFONT)SendMessageW(item.hwndItem, WM_GETFONT, 0, 0);
    if (font) SelectObject(item.hDC, font);
    RECT area = item.rcItem;
    InflateRect(&area, -5, 0);
    DrawTextW(item.hDC, text.c_str(), -1, &area, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    if ((item.itemState & ODS_FOCUS) && !(item.itemState & ODS_NOFOCUSRECT))
        DrawFocusRect(item.hDC, &item.rcItem);
    RestoreDC(item.hDC, saved);
}
} // namespace launcher_theme
