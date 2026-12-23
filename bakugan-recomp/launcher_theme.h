#pragma once
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <string>
#include "plugin_abi.h"

namespace Gdiplus { class Bitmap; }

namespace launcher_theme {
inline constexpr int WIDTH = 1000, HEIGHT = 860;
struct Layout {
    float scale;
    int x, y;
};
Layout measure_layout(const RECT &client);
void initialize(const std::wstring &directory);
void apply_palette(const BakuganThemePalette &palette);
void reset_palette();
COLORREF highlight_color();
COLORREF accent_color();
COLORREF text_color();
COLORREF muted_color();
COLORREF panel_color();
COLORREF base_color();
COLORREF border_color();
Gdiplus::Bitmap *card_image(int style, const std::wstring &pack);
void shutdown();
void paint(HWND window, HDC dc, bool mods_tab = false);
HBRUSH control_color(HWND child, HDC dc, bool footer);
void track_button(HWND button);
void draw_button(const DRAWITEMSTRUCT &item, bool primary, Gdiplus::Bitmap *preview = nullptr);
void draw_combo(const DRAWITEMSTRUCT &item);
Gdiplus::Bitmap *controller_image();
} // namespace launcher_theme
