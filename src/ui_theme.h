#pragma once

#include <windows.h>

namespace ui_theme {

struct Theme {
    bool dark;
    bool highContrast;
    COLORREF window;
    COLORREF footer;
    COLORREF card;
    COLORREF cardBorder;
    COLORREF cardHover;
    COLORREF elevated;
    COLORREF control;
    COLORREF controlHover;
    COLORREF controlBorder;
    COLORREF controlBorderHover;
    COLORREF text;
    COLORREF mutedText;
    COLORREF titleText;
    COLORREF track;
    COLORREF trackHover;
    COLORREF primary;
    COLORREF primaryText;
    COLORREF primaryHover;
    COLORREF primaryBorderHover;
    COLORREF knob;
    COLORREF disabledText;
};

COLORREF Rgb(BYTE r, BYTE g, BYTE b);
Theme BuildTheme();
Theme BuildPalette(bool dark, bool highContrast);
void ApplySystemMenuTheme(bool dark, bool highContrast = false);

}  // namespace ui_theme
