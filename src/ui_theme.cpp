#include "ui_theme.h"



namespace ui_theme {

COLORREF Rgb(BYTE r, BYTE g, BYTE b) {
    return RGB(r, g, b);
}

namespace {

bool ShouldUseDarkAppTheme() {
    DWORD lightTheme = 1;
    DWORD size = sizeof(lightTheme);
    RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                 L"AppsUseLightTheme", RRF_RT_REG_DWORD, nullptr, &lightTheme, &size);
    return lightTheme == 0;
}

}  // namespace

void ApplySystemMenuTheme(bool dark, bool highContrast) {
    HMODULE uxtheme = LoadLibraryW(L"uxtheme.dll");
    if (!uxtheme) return;

    typedef int(WINAPI* SetPreferredAppModeFn)(int);
    typedef void(WINAPI* FlushMenuThemesFn)();
    SetPreferredAppModeFn setPreferredAppMode =
        reinterpret_cast<SetPreferredAppModeFn>(GetProcAddress(uxtheme, MAKEINTRESOURCEA(135)));
    FlushMenuThemesFn flushMenuThemes =
        reinterpret_cast<FlushMenuThemesFn>(GetProcAddress(uxtheme, MAKEINTRESOURCEA(136)));

    // Ordinal 135 changed ABI in 18362. Never call the enum function on 17763.
    using VersionFn=LONG(WINAPI*)(OSVERSIONINFOW*);
    auto versionFn=reinterpret_cast<VersionFn>(GetProcAddress(GetModuleHandleW(L"ntdll.dll"),"RtlGetVersion"));
    OSVERSIONINFOW version={}; version.dwOSVersionInfoSize=sizeof(version);
    bool supported=versionFn && versionFn(&version)==0 && version.dwMajorVersion>=10;
    if (setPreferredAppMode && supported && version.dwBuildNumber>=18362) {
        setPreferredAppMode(highContrast?0:dark?2:3);
    } else if(setPreferredAppMode && supported && version.dwBuildNumber>=17763) {
        using AllowDarkModeForAppFn=bool(WINAPI*)(bool);
        auto allowDarkModeForApp=reinterpret_cast<AllowDarkModeForAppFn>(GetProcAddress(uxtheme,MAKEINTRESOURCEA(135)));
        allowDarkModeForApp(!highContrast && dark);
    }
    if (flushMenuThemes) {
        flushMenuThemes();
    }

    FreeLibrary(uxtheme);
}

Theme BuildTheme() {
    HIGHCONTRASTW contrast = {};
    contrast.cbSize = sizeof(contrast);
    bool highContrast = SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof(contrast), &contrast, 0) &&
                        (contrast.dwFlags & HCF_HIGHCONTRASTON);
    return BuildPalette(ShouldUseDarkAppTheme(), highContrast);
}

Theme BuildPalette(bool dark, bool highContrast) {
    Theme theme = {};
    theme.dark = dark;
    theme.highContrast = highContrast;
    theme.primary = Rgb(0, 103, 192);
    theme.primaryText = Rgb(255, 255, 255);
    theme.primaryHover = Rgb(0, 113, 212);
    theme.primaryBorderHover = Rgb(64, 178, 255);

    if (theme.dark) {
        theme.window = Rgb(15, 17, 18);
        theme.footer = theme.window;
        theme.card = Rgb(31, 35, 36);
        theme.cardBorder = theme.card;
        theme.cardHover = Rgb(38, 42, 44);
        theme.elevated = Rgb(40, 45, 48);
        theme.control = Rgb(40, 45, 48);
        theme.controlHover = Rgb(49, 54, 57);
        theme.controlBorder = theme.control;
        theme.controlBorderHover = Rgb(62, 68, 71);
        theme.text = Rgb(241, 241, 241);
        theme.mutedText = Rgb(199, 202, 204);
        theme.titleText = Rgb(255, 255, 255);
        theme.track = Rgb(78, 84, 87);
        theme.trackHover = Rgb(94, 101, 105);
        theme.knob = Rgb(255, 255, 255);
        theme.disabledText = Rgb(142, 147, 150);
    } else {
        theme.window = Rgb(243, 243, 243);
        theme.footer = theme.window;
        theme.card = Rgb(255, 255, 255);
        theme.cardBorder = Rgb(229, 229, 229);
        theme.cardHover = Rgb(247, 247, 247);
        theme.elevated = Rgb(249, 249, 249);
        theme.control = Rgb(251, 251, 251);
        theme.controlHover = Rgb(245, 245, 245);
        theme.controlBorder = Rgb(218, 218, 218);
        theme.controlBorderHover = Rgb(176, 176, 176);
        theme.text = Rgb(32, 32, 32);
        theme.mutedText = Rgb(96, 96, 96);
        theme.titleText = Rgb(24, 24, 24);
        theme.track = Rgb(210, 210, 210);
        theme.trackHover = Rgb(198, 198, 198);
        theme.knob = Rgb(255, 255, 255);
        theme.disabledText = Rgb(146, 146, 146);
    }
    // Respect the system's selected contrast palette without changing its settings.
    if (theme.highContrast) {
        theme.window = theme.footer = theme.card = theme.control = theme.elevated = GetSysColor(COLOR_WINDOW);
        theme.dark = GetRValue(theme.window) < 128;
        theme.text = theme.titleText = theme.mutedText = GetSysColor(COLOR_WINDOWTEXT);
        theme.cardBorder = theme.controlBorder = theme.controlBorderHover = GetSysColor(COLOR_WINDOWTEXT);
        theme.cardHover = theme.controlHover = GetSysColor(COLOR_BTNFACE);
        theme.primary = theme.primaryHover = theme.primaryBorderHover = GetSysColor(COLOR_HIGHLIGHT);
        theme.primaryText = GetSysColor(COLOR_HIGHLIGHTTEXT);
        theme.track = theme.trackHover = GetSysColor(COLOR_WINDOWTEXT);
        theme.knob = GetSysColor(COLOR_WINDOW);
        theme.disabledText = GetSysColor(COLOR_GRAYTEXT);
    }
    return theme;
}

}  // namespace ui_theme
