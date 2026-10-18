#include "screenshot_window.h"
#include "ui_dpi.h"
#include "localization.h"
#include "ui_theme.h"
#include <objidl.h>
#include <gdiplus.h>
#include <dwmapi.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

// Fixture-only adapter: production keeps querying the real OS appearance.
namespace ui_theme {
Theme BuildSystemTheme();
int fixtureAppearance = -1;
int fixtureContrastPalette = 0;
Theme BuildTheme() {
    Theme result=fixtureAppearance < 0 ? BuildSystemTheme() : BuildPalette(fixtureAppearance == 1, fixtureAppearance == 2);
    if(fixtureContrastPalette) {
        // Memory-only system-role adversaries: never change the real Windows palette.
        result.highContrast=true; result.dark=false;
        result.window=result.footer=result.card=result.control=result.elevated=RGB(255,255,255);
        result.text=result.titleText=result.mutedText=RGB(0,0,128);
        result.primary=fixtureContrastPalette==1?RGB(0,0,128):RGB(255,255,0);
        result.primaryText=fixtureContrastPalette==1?RGB(255,255,255):RGB(0,0,0);
        result.primaryHover=result.primaryBorderHover=result.primary;
        result.controlBorder=result.controlBorderHover=result.cardBorder=result.text;
    }
    return result;
}
}

namespace {
int failures = 0;
int applies = 0, regions = 0, fullscreens = 0;
bool recording = false, allowApply = true;
bool sawApplyError = false;
bool adversarialExport = false;
screenshot_app::ScreenshotSettings submitted;
bool Apply(const screenshot_app::ScreenshotSettings& settings, std::wstring*) {
    ++applies;
    submitted = settings;
    return allowApply;
}
void Region() { ++regions; }
void Fullscreen() { ++fullscreens; }
void Recording(bool value) { recording = value; }
void Check(bool value, const char* name) {
    std::printf("%s: %s\n", value ? "PASS" : "FAIL", name);
    if (!value) ++failures;
}
HWND Child(int id) { return GetDlgItem(screenshot_app::GetSettingsWindow(), id); }
void Click(int id) { SendMessageW(Child(id), BM_CLICK, 0, 0); }
int Checked(int id) { return static_cast<int>(SendMessageW(Child(id), BM_GETCHECK, 0, 0)); }
void Key(HWND target, UINT key, UINT message = WM_KEYDOWN) {
    MSG event = {};
    event.hwnd = target;
    event.message = message;
    event.wParam = key;
    if (!screenshot_app::HandleSettingsMessage(&event)) DispatchMessageW(&event);
}
void Pump() {
    MSG event = {};
    while (PeekMessageW(&event, nullptr, 0, 0, PM_REMOVE)) {
        if (!screenshot_app::HandleSettingsMessage(&event)) {
            TranslateMessage(&event);
            DispatchMessageW(&event);
        }
    }
}
void SelectLanguage(int language) {
    int count = static_cast<int>(SendMessageW(Child(104), CB_GETCOUNT, 0, 0));
    for (int row = 0; row < count; ++row) {
        if (SendMessageW(Child(104), CB_GETITEMDATA, row, 0) == language) {
            SendMessageW(Child(104), CB_SETCURSEL, row, 0);
            SendMessageW(screenshot_app::GetSettingsWindow(), WM_COMMAND,
                MAKEWPARAM(104, CBN_SELCHANGE), reinterpret_cast<LPARAM>(Child(104)));
            return;
        }
    }
    Check(false, "requested supported language exists in native combo");
}
void Geometry(HWND window, const char* context) {
    RECT client = {};
    GetClientRect(window, &client);
    std::vector<RECT> rectangles;
    bool inside = true, nonoverlap = true, nativeClasses = true;
    for (int id : {101,102,104,105,106,107,108,109,110,111,112,114,115}) {
        HWND child = GetDlgItem(window, id);
        RECT rect = {};
        GetWindowRect(child, &rect);
        MapWindowPoints(nullptr, window, reinterpret_cast<POINT*>(&rect), 2);
        inside &= child && IsWindowVisible(child) && rect.left >= 0 && rect.top >= 0 &&
            rect.right <= client.right && rect.bottom <= client.bottom &&
            rect.right > rect.left && rect.bottom > rect.top;
        for (const RECT& prior : rectangles) {
            RECT intersection = {};
            if (IntersectRect(&intersection, &prior, &rect)) nonoverlap = false;
        }
        rectangles.push_back(rect);
        wchar_t cls[32] = {};
        GetClassNameW(child, cls, 32);
        nativeClasses &= _wcsicmp(cls, id == 104 ? L"COMBOBOX" : L"BUTTON") == 0;
    }
    std::printf("INFO: geometry %s, logical client %dx%d\n", context,
        ui_dpi::Unscale(client.right), ui_dpi::Unscale(client.bottom));
    Check(inside, "all 13 real controls fit inside client without clipping");
    int nativeCount=0;
    for(HWND child=GetWindow(window,GW_CHILD); child; child=GetWindow(child,GW_HWNDNEXT)) ++nativeCount;
    Check(nativeCount==13 && !GetDlgItem(window,103) && !GetDlgItem(window,113),
        "exactly thirteen native controls remain with permanent gaps at 103 and 113");
    Check(nonoverlap, "real control bounds do not overlap");
    Check(nativeClasses, "control IDs retain native BUTTON/COMBOBOX accessibility classes");
}
RECT Bounds(HWND window, int id) {
    RECT rect = {};
    GetWindowRect(GetDlgItem(window, id), &rect);
    MapWindowPoints(nullptr, window, reinterpret_cast<POINT*>(&rect), 2);
    return rect;
}
void ApprovedLayout(HWND window) {
    // Catches a return to the old large capture tiles / header language picker.
    RECT region=Bounds(window,101), full=Bounds(window,102);
    RECT shortcut=Bounds(window,108), language=Bounds(window,104), copy=Bounds(window,105);
    Check(ui_dpi::Unscale(region.bottom-region.top)==36 && region.top==full.top &&
        ui_dpi::Unscale(full.bottom-full.top)==36,
        "capture commands retain their same-row 36-DIP native actions");
    Check(full.left>region.right && language.top>shortcut.bottom && copy.top>language.bottom,
        "A orders capture, shortcuts, language-first general card, then switches");
}
void FamilySurfaces(HWND window) {
    // A gray command page / missing capture card / square actions breaks the approved family.
    Pump();
    RedrawWindow(window,nullptr,nullptr,RDW_UPDATENOW|RDW_ALLCHILDREN|RDW_INVALIDATE);
    RECT outer={}; GetWindowRect(window,&outer);
    POINT origin={0,0}; ClientToScreen(window,&origin);
    HDC dc=GetDC(window), memory=CreateCompatibleDC(dc);
    HBITMAP bitmap=CreateCompatibleBitmap(dc,outer.right-outer.left,outer.bottom-outer.top);
    HGDIOBJ previous=SelectObject(memory,bitmap);
    PrintWindow(window,memory,2); GdiFlush();
    auto pixel=[&](int x,int y) { return GetPixel(memory,origin.x-outer.left+ui_dpi::Scale(x),origin.y-outer.top+ui_dpi::Scale(y)); };
    auto appearance=ui_theme::BuildTheme();
    Check(pixel(32,130)==appearance.card && pixel(32,250)==appearance.card && pixel(32,450)==appearance.card &&
        pixel(32,202)==appearance.window && pixel(32,392)==appearance.window,
        "three separate inset cards contain capture, hotkeys and preferences");
    if(appearance.dark && !appearance.highContrast) {
        Check(pixel(20,82)==RGB(15,17,18) && pixel(32,130)==RGB(31,35,36),
            "actual dark page uses main-product deep black and blue-gray card surfaces");
        RECT region=Bounds(window,101);
        Check(pixel(ui_dpi::Unscale(region.left)+25,ui_dpi::Unscale(region.top)+5)==RGB(0,103,192),
            "real capture action uses the main-product deep-blue primary surface");
    }
    HWND button=Child(111); RECT r={}; GetClientRect(button,&r);
    DRAWITEMSTRUCT item={}; item.CtlType=ODT_BUTTON; item.CtlID=111; item.hwndItem=button;
    item.hDC=memory; item.rcItem=r; item.itemAction=ODA_DRAWENTIRE;
    SendMessageW(window,WM_DRAWITEM,111,reinterpret_cast<LPARAM>(&item)); GdiFlush();
    Check(GetPixel(memory,ui_dpi::Scale(4),ui_dpi::Scale(4))==appearance.footer &&
        GetPixel(memory,r.right/2,ui_dpi::Scale(4))==appearance.control,
        "neutral footer action has a capsule silhouette without losing its visible surface");
    SelectObject(memory,previous); DeleteObject(bitmap); DeleteDC(memory); ReleaseDC(window,dc);
}
void LanguageTypography(HWND window,int language) {
    // The user-visible break: changing language retains Segoe UI instead of the family face.
    int resolved=screenshot_app::ResolveUiLanguage(language);
    const wchar_t* confirmations[]={L"OK",L"OK",L"确定",L"확인",L"OK",L"ОК",L"確定",L"OK"};
    wchar_t confirmation[64]={}; GetWindowTextW(Child(114),confirmation,64);
    Check(wcscmp(confirmation,confirmations[resolved])==0,
        "native Confirm caption matches the main-product wording for the selected language");
    const wchar_t* expected=resolved==LangChinese?L"Microsoft YaHei UI":
        resolved==LangChineseTraditional?L"Microsoft JhengHei UI":resolved==LangKorean?L"Malgun Gothic":
        resolved==LangJapanese?L"Yu Gothic UI":L"Segoe UI Variable Text";
    LOGFONTW body={};
    HFONT actual=reinterpret_cast<HFONT>(SendMessageW(Child(101),WM_GETFONT,0,0));
    GetObjectW(actual,sizeof(body),&body);
    HDC native=GetDC(Child(101)); HGDIOBJ nativeOld=SelectObject(native,actual); wchar_t selectedFace[LF_FACESIZE]={};
    GetTextFaceW(native,LF_FACESIZE,selectedFace);
    SelectObject(native,nativeOld); ReleaseDC(Child(101),native);
    Check(wcscmp(selectedFace,expected)==0 && body.lfHeight==ui_dpi::FontHeightForPointSize(10),
        "real native controls adopt the main-product language-specific 10pt font on language/DPI changes");
    RECT client={}; GetClientRect(window,&client);
    HDC dc=GetDC(window); HFONT title=CreateFontW(ui_dpi::FontHeightForPointSize(20),0,0,0,FW_SEMIBOLD,
        FALSE,FALSE,FALSE,DEFAULT_CHARSET,0,0,CLEARTYPE_NATURAL_QUALITY,0,expected);
    HGDIOBJ previous=SelectObject(dc,title); SIZE size={};
    const wchar_t* caption=LocalizedText(resolved,TxtPanelHeading);
    GetTextExtentPoint32W(dc,caption,static_cast<int>(wcslen(caption)),&size);
    std::printf("INFO: header language=%d DPI=%d extent=%ldx%ld reserved=%ldx%d\n",resolved,
        ui_dpi::Current().x,size.cx,size.cy,client.right-ui_dpi::Scale(108),ui_dpi::Scale(42));
    Check(size.cx<=client.right-ui_dpi::Scale(108) && size.cy<=ui_dpi::Scale(42),
        "localized branded heading fits its reserved 20pt header bounds without ellipsis");
    SelectObject(dc,previous); DeleteObject(title); ReleaseDC(window,dc);
}
void FooterLayout(HWND window) {
    RECT confirm=Bounds(window,114), apply=Bounds(window,111), cancel=Bounds(window,112), client={};
    GetClientRect(window,&client);
    Check(std::abs(confirm.right+ui_dpi::Scale(8)-apply.left)<=1 &&
        std::abs(apply.right+ui_dpi::Scale(8)-cancel.left)<=1 &&
        std::abs(cancel.right-(client.right-ui_dpi::Scale(28)))<=1,
        "Confirm, Apply, Cancel form a right-aligned footer with unchanged 8-DIP gaps");
    for(int id : {114,111,112}) {
    RECT rect=Bounds(window,id);
    HWND control=GetDlgItem(window,id);
    wchar_t value[256]={}; GetWindowTextW(control,value,256);
    HDC dc=GetDC(control);
    HGDIOBJ previous=SelectObject(dc,reinterpret_cast<HFONT>(SendMessageW(control,WM_GETFONT,0,0)));
    SIZE extent={}; GetTextExtentPoint32W(dc,value,static_cast<int>(wcslen(value)),&extent);
    Check(rect.right-rect.left>=ui_dpi::Scale(88) &&
        rect.right-rect.left-extent.cx>=ui_dpi::Scale(24)-1,
        "footer provides minimum width and localized caption breathing room");
    Check(rect.top==ui_dpi::Scale(ui_dpi::Unscale(client.bottom)-49) &&
        rect.bottom-rect.top==ui_dpi::Scale(34),
        "footer retains approved baseline and 34-DIP capsule height");
    SelectObject(dc,previous); ReleaseDC(control,dc);
    }
}
void FooterAppearance(HWND window) {
    for(int id : {114,111,112}) {
    HWND control=GetDlgItem(window,id);
    RECT rect={}; GetClientRect(control,&rect);
    HDC dc=GetDC(control), memory=CreateCompatibleDC(dc);
    HBITMAP bitmap=CreateCompatibleBitmap(dc,rect.right,rect.bottom);
    HGDIOBJ previous=SelectObject(memory,bitmap);
    ui_theme::Theme appearance=ui_theme::BuildTheme();
    for(bool hover : {false,true}) {
        SendMessageW(control,hover?WM_MOUSEMOVE:WM_MOUSELEAVE,0,0);
        DRAWITEMSTRUCT item={}; item.CtlType=ODT_BUTTON; item.CtlID=id;
        item.hwndItem=control; item.hDC=memory; item.rcItem=rect; item.itemAction=ODA_DRAWENTIRE;
        SendMessageW(window,WM_DRAWITEM,id,reinterpret_cast<LPARAM>(&item));
        GdiFlush();
        bool primary=id==114;
        COLORREF ink=primary?appearance.primaryText:appearance.text;
        COLORREF fill=primary?(hover?appearance.primaryHover:appearance.primary):
            (hover?appearance.controlHover:appearance.control);
        Check(GetPixel(memory,rect.right/2,ui_dpi::Scale(4))==fill,
            "Confirm is primary and Apply/Cancel are neutral in normal and hover states");
        int left=rect.right, right=-1, pixels=0;
        for(int y=ui_dpi::Scale(8);y<rect.bottom-ui_dpi::Scale(8);++y) {
            // Capsule borders curve into the old full-width scan. In HC they intentionally
            // share the text color; inspect the actual shared caption inset, not border ink.
            for(int x=ui_dpi::Scale(8);x<rect.right-ui_dpi::Scale(8);++x) {
                COLORREF color=GetPixel(memory,x,y);
                int textDistance=std::abs(int(GetRValue(color))-int(GetRValue(ink)))+
                    std::abs(int(GetGValue(color))-int(GetGValue(ink)))+
                    std::abs(int(GetBValue(color))-int(GetBValue(ink)));
                int fillDistance=std::abs(int(GetRValue(color))-int(GetRValue(fill)))+
                    std::abs(int(GetGValue(color))-int(GetGValue(fill)))+
                    std::abs(int(GetBValue(color))-int(GetBValue(fill)));
                // Count visible antialiased caption strokes, not just nearly-solid text pixels.
                if(color!=CLR_INVALID && fillDistance>60 && textDistance<fillDistance) {
                    if(x<left) left=x;
                    if(x>right) right=x;
                    ++pixels;
                }
            }
        }
        int rightSpace=rect.right-1-right;
        std::printf("INFO: footer %d DPI %d hover=%d textPixels=%d leftSpace=%d rightSpace=%d\n",
            id,ui_dpi::Current().x,hover?1:0,pixels,left,rightSpace);
        Check(pixels>=8 && left>=ui_dpi::Scale(8) && rightSpace>=ui_dpi::Scale(8) &&
            std::abs(left-rightSpace)<=ui_dpi::Scale(3),
            "footer caption has surface-paired text, shared side padding and centered normal/hover ink");
    }
    SendMessageW(control,WM_MOUSELEAVE,0,0);
    SelectObject(memory,previous); DeleteObject(bitmap); DeleteDC(memory); ReleaseDC(control,dc);
    }
}
void ShortcutKeycaps(HWND window) {
    HWND control=GetDlgItem(window,107);
    RECT rect={}; GetClientRect(control,&rect);
    HDC dc=GetDC(control), memory=CreateCompatibleDC(dc);
    HBITMAP bitmap=CreateCompatibleBitmap(dc,rect.right,rect.bottom);
    HGDIOBJ previous=SelectObject(memory,bitmap);
    DRAWITEMSTRUCT item={}; item.CtlType=ODT_BUTTON; item.CtlID=107;
    item.hwndItem=control; item.hDC=memory; item.rcItem=rect; item.itemAction=ODA_DRAWENTIRE;
    SendMessageW(window,WM_DRAWITEM,107,reinterpret_cast<LPARAM>(&item));
    COLORREF fill=ui_theme::BuildTheme().control;
    int runs=0; bool prior=false;
    for(int x=ui_dpi::Scale(8);x<rect.right-ui_dpi::Scale(8);++x) {
        bool current=GetPixel(memory,x,ui_dpi::Scale(8))==fill;
        if(current && !prior) ++runs;
        prior=current;
    }
    Check(runs>=3,"shortcut renders separate visible modifier/key caps rather than a plain text tile");
    if(!ui_theme::BuildTheme().highContrast)
        Check(GetPixel(memory,ui_dpi::Scale(8),rect.bottom/2)!=fill,
            "shortcut key caps contrast with their recessed field in the main-product palette");
    SelectObject(memory,previous); DeleteObject(bitmap); DeleteDC(memory); ReleaseDC(control,dc);
}
void CapsuleFocus(HWND window) {
    HWND control=Child(101); RECT r={}; GetClientRect(control,&r);
    HDC dc=GetDC(control), normal=CreateCompatibleDC(dc), focused=CreateCompatibleDC(dc);
    HBITMAP a=CreateCompatibleBitmap(dc,r.right,r.bottom), b=CreateCompatibleBitmap(dc,r.right,r.bottom);
    HGDIOBJ oldA=SelectObject(normal,a), oldB=SelectObject(focused,b);
    DRAWITEMSTRUCT item={}; item.CtlType=ODT_BUTTON; item.CtlID=101; item.hwndItem=control;
    item.rcItem=r; item.itemAction=ODA_DRAWENTIRE; item.hDC=normal;
    SendMessageW(window,WM_DRAWITEM,101,reinterpret_cast<LPARAM>(&item));
    item.hDC=focused; item.itemState=ODS_FOCUS;
    SendMessageW(window,WM_DRAWITEM,101,reinterpret_cast<LPARAM>(&item)); GdiFlush();
    int changed=0, cornerChanges=0;
    for(int y=0;y<r.bottom;++y) for(int x=0;x<r.right;++x) {
        if(GetPixel(normal,x,y)!=GetPixel(focused,x,y)) {
            ++changed;
            if(x<ui_dpi::Scale(5) && y<ui_dpi::Scale(5)) ++cornerChanges;
        }
    }
    Check(changed>=10 && cornerChanges==0,
        "keyboard focus remains visible while following the capsule instead of protruding square corners");
    SelectObject(normal,oldA); SelectObject(focused,oldB); DeleteObject(a); DeleteObject(b);
    DeleteDC(normal); DeleteDC(focused); ReleaseDC(control,dc);
}
void AdversarialContrastFocus(HWND window) {
    // Catches using WINDOWTEXT on HIGHLIGHT, and using HIGHLIGHT on neutral controls.
    for(int palette : {1,2}) {
        ui_theme::fixtureContrastPalette=palette;
        SendMessageW(window,WM_SETTINGCHANGE,0,0);
        auto appearance=ui_theme::BuildTheme();
        for(int id : {101,114,111,112,104}) {
            HWND control=Child(id); RECT r={}; GetClientRect(control,&r);
            HDC dc=GetDC(control), normal=CreateCompatibleDC(dc), focused=CreateCompatibleDC(dc);
            HBITMAP a=CreateCompatibleBitmap(dc,r.right,r.bottom), b=CreateCompatibleBitmap(dc,r.right,r.bottom);
            HGDIOBJ oldA=SelectObject(normal,a), oldB=SelectObject(focused,b);
            for(bool selected : {false,true}) {
                if(id!=104 && selected) continue;
                bool highlighted=id==101 || id==114 || (id==104 && selected);
                DRAWITEMSTRUCT item={}; item.CtlType=id==104?ODT_COMBOBOX:ODT_BUTTON;
                item.CtlID=id; item.hwndItem=control; item.rcItem=r; item.itemAction=ODA_DRAWENTIRE;
                item.itemID=static_cast<UINT>(SendMessageW(Child(104),CB_GETCURSEL,0,0));
                item.itemState=selected?ODS_SELECTED:0; item.hDC=normal;
                SendMessageW(window,WM_DRAWITEM,id,reinterpret_cast<LPARAM>(&item));
                item.hDC=focused; item.itemState|=ODS_FOCUS;
                SendMessageW(window,WM_DRAWITEM,id,reinterpret_cast<LPARAM>(&item)); GdiFlush();
                COLORREF expected=highlighted?appearance.primaryText:appearance.text;
                int pairedInk=0, cornerChanges=0;
                for(int y=0;y<r.bottom;++y) for(int x=0;x<r.right;++x) {
                    COLORREF before=GetPixel(normal,x,y), after=GetPixel(focused,x,y);
                    if(before!=after) {
                        if(after==expected) ++pairedInk;
                        if(id!=104 && x<ui_dpi::Scale(5) && y<ui_dpi::Scale(5)) ++cornerChanges;
                    }
                }
                std::printf("INFO: adversarial HC palette=%d control=%d selected=%d pairedFocusPixels=%d cornerChanges=%d\n",
                    palette,id,selected?1:0,pairedInk,cornerChanges);
                Check(pairedInk>=10 && cornerChanges==0,
                    "actual HC control focus uses its surface-paired foreground and retains inset pill geometry");
            }
            SelectObject(normal,oldA); SelectObject(focused,oldB); DeleteObject(a); DeleteObject(b);
            DeleteDC(normal); DeleteDC(focused); ReleaseDC(control,dc);
        }
    }
    ui_theme::fixtureContrastPalette=0;
    SendMessageW(window,WM_SETTINGCHANGE,0,0);
}
void CommandCaptionsFit(HWND window) {
    bool fit=true;
    for(int id : {101,102,109,110,111,112,114}) {
        HWND control=GetDlgItem(window,id); wchar_t value[256]={}; GetWindowTextW(control,value,256);
        RECT rect={}; GetClientRect(control,&rect);
        HDC dc=GetDC(control);
        HGDIOBJ old=SelectObject(dc,reinterpret_cast<HFONT>(SendMessageW(control,WM_GETFONT,0,0)));
        SIZE extent={}; GetTextExtentPoint32W(dc,value,static_cast<int>(wcslen(value)),&extent);
        int inset=id==101 || id==102?44:16;
        fit &= extent.cx<=rect.right-ui_dpi::Scale(inset);
        SelectObject(dc,old); ReleaseDC(control,dc);
    }
    Check(fit,"localized command and footer captions fit their actual single-line text bounds");
}
void ContentCaptionsFit(HWND window, int language) {
    // Catches clipping that a child-bounds check misses: hotkey labels, hints,
    // switch captions and the non-native painted text must fit at the compact width.
    int resolved=screenshot_app::ResolveUiLanguage(language);
    RECT client={}; GetClientRect(window,&client);
    HDC dc=GetDC(window);
    HFONT body=reinterpret_cast<HFONT>(SendMessageW(Child(101),WM_GETFONT,0,0));
    LOGFONTW logical={}; GetObjectW(body,sizeof(logical),&logical);
    logical.lfHeight=ui_dpi::FontHeightForPointSize(9);
    HFONT small=CreateFontIndirectW(&logical);
    HGDIOBJ previous=SelectObject(dc,body);
    bool fit=true;
    auto measure=[&](const wchar_t* value, RECT box, HFONT face, bool wrap) {
        SelectObject(dc,face);
        RECT needed={0,0,box.right-box.left,box.bottom-box.top};
        DrawTextW(dc,value,-1,&needed,DT_CALCRECT|DT_NOPREFIX|(wrap?DT_WORDBREAK:DT_SINGLELINE));
        bool fits=needed.right<=box.right-box.left && needed.bottom<=box.bottom-box.top;
        if(!fits) std::printf("INFO: content clipping language=%d DPI=%d need=%ldx%ld have=%ldx%ld\n",
            resolved,ui_dpi::Current().x,needed.right,needed.bottom,box.right-box.left,box.bottom-box.top);
        fit &= fits;
    };
    int labelRight=Bounds(window,107).left-ui_dpi::Scale(18);
    measure(LocalizedText(resolved,TxtHotkeyScreenshot),
        RECT{ui_dpi::Scale(78),0,labelRight,ui_dpi::Scale(42)},body,true);
    measure(LocalizedText(resolved,TxtHotkeyFullscreen),
        RECT{ui_dpi::Scale(78),0,labelRight,ui_dpi::Scale(42)},body,true);
    measure(LocalizedText(resolved,TxtShortcutHint),
        RECT{0,0,client.right-ui_dpi::Scale(96),ui_dpi::Scale(26)},small,true);
    measure(LocalizedText(resolved,TxtSettingsSubtitle),
        RECT{0,0,client.right-ui_dpi::Scale(108),ui_dpi::Scale(22)},small,false);
    measure(LocalizedText(resolved,TxtLanguage),
        RECT{0,0,client.right-ui_dpi::Scale(314),ui_dpi::Scale(32)},body,false);
    for(int id : {105,106,115}) {
        RECT box={}; GetClientRect(Child(id),&box);
        box.left+=ui_dpi::Scale(42); box.right-=ui_dpi::Scale(100);
        wchar_t value[256]={}; GetWindowTextW(Child(id),value,256);
        measure(value,box,body,true);
    }
    SelectObject(dc,previous); DeleteObject(small); ReleaseDC(window,dc);
    Check(fit,"localized hotkey labels, hints, subtitle and switch captions fit without clipping or smaller fonts");
}
void WindowIcons(HWND window) {
    bool valid=true;
    for(int kind : {ICON_BIG,ICON_SMALL}) {
        HICON icon=reinterpret_cast<HICON>(SendMessageW(window,WM_GETICON,kind,0));
        ICONINFO info={}; BITMAP pixels={};
        if(!icon || icon==LoadIconW(nullptr,IDI_APPLICATION) || !GetIconInfo(icon,&info)) { valid=false; continue; }
        GetObjectW(info.hbmColor,sizeof(pixels),&pixels);
        int expected=ui_dpi::Scale(kind==ICON_BIG?32:16);
        valid &= pixels.bmWidth==expected && pixels.bmHeight==expected;
        if(info.hbmColor) DeleteObject(info.hbmColor);
        if(info.hbmMask) DeleteObject(info.hbmMask);
    }
    Check(valid,"native window exposes embedded brand icons at current big/small DPI sizes");
}
void OffSwitchThumbContrast(HWND window) {
    // Catches an OFF thumb painted in the same color as its own track in HC.
    for(int id : {105,106,115}) {
        HWND control=GetDlgItem(window,id);
        LRESULT original=SendMessageW(control,BM_GETCHECK,0,0);
        SendMessageW(control,BM_SETCHECK,BST_UNCHECKED,0);
        RECT rect={}; GetClientRect(control,&rect);
        HDC dc=GetDC(control), memory=CreateCompatibleDC(dc);
        HBITMAP bitmap=CreateCompatibleBitmap(dc,rect.right,rect.bottom);
        HGDIOBJ previous=SelectObject(memory,bitmap);
        for(bool hover : {false,true}) {
            SendMessageW(control,hover?WM_MOUSEMOVE:WM_MOUSELEAVE,0,0);
            SendMessageW(control,WM_PRINTCLIENT,reinterpret_cast<WPARAM>(memory),PRF_CLIENT);
            GdiFlush();
            COLORREF thumb=GetPixel(memory,rect.right-ui_dpi::Scale(38),rect.bottom/2);
            COLORREF track=GetPixel(memory,rect.right-ui_dpi::Scale(18),rect.bottom/2);
            int difference=std::abs(int(GetRValue(thumb))-int(GetRValue(track)))+
                std::abs(int(GetGValue(thumb))-int(GetGValue(track)))+
                std::abs(int(GetBValue(thumb))-int(GetBValue(track)));
            std::printf("INFO: OFF switch %d DPI %d hover=%d thumb=%06lx track=%06lx difference=%d\n",
                id,ui_dpi::Current().x,hover?1:0,static_cast<unsigned long>(thumb),static_cast<unsigned long>(track),difference);
            Check(thumb!=CLR_INVALID && track!=CLR_INVALID && difference>=120,
                "real OFF switch thumb remains visibly distinct from its track, including hover");
        }
        SendMessageW(control,WM_MOUSELEAVE,0,0);
        SendMessageW(control,BM_SETCHECK,original,0);
        SelectObject(memory,previous); DeleteObject(bitmap); DeleteDC(memory); ReleaseDC(control,dc);
    }
}
BOOL CALLBACK DismissOwnedError(HWND dialog, LPARAM owner) {
    wchar_t name[32] = {};
    GetClassNameW(dialog, name, 32);
    if (GetWindow(dialog, GW_OWNER) == reinterpret_cast<HWND>(owner) &&
        wcscmp(name, L"#32770") == 0) {
        for(HWND child=GetWindow(dialog,GW_CHILD);child;child=GetWindow(child,GW_HWNDNEXT)) {
            wchar_t caption[512]={}; GetWindowTextW(child,caption,512);
            if(IsLocalizedTextValue(TxtApplyError,caption)) sawApplyError=true;
        }
        PostMessageW(dialog, WM_CLOSE, 0, 0);
    }
    return TRUE;
}
void CALLBACK ErrorTimer(HWND owner, UINT, UINT_PTR, DWORD) {
    EnumThreadWindows(GetCurrentThreadId(), DismissOwnedError, reinterpret_cast<LPARAM>(owner));
}
bool ComposeNativeChildren(HWND window,HDC target,const RECT& outer) {
    bool complete=true;
    for(HWND child=GetWindow(window,GW_CHILD);child;child=GetWindow(child,GW_HWNDNEXT)) {
        if(!IsWindowVisible(child))continue;
        RECT local={};GetClientRect(child,&local);
        if(local.right<=0 || local.bottom<=0)continue;
        HDC source=CreateCompatibleDC(target);HBITMAP pixels=CreateCompatibleBitmap(target,local.right,local.bottom);
        if(!source || !pixels){if(source)DeleteDC(source);if(pixels)DeleteObject(pixels);complete=false;continue;}
        HGDIOBJ previous=SelectObject(source,pixels);
        PatBlt(source,0,0,local.right,local.bottom,BLACKNESS);
        // Always print every real native control into a clean local DC. Parent
        // PrintWindow redirection can omit child ink even when live WM_PAINT and
        // explicit WM_PRINTCLIENT are complete. This is export-only composition,
        // not a production drawing workaround, retry or choice of a good frame.
        SendMessageW(child,WM_PRINTCLIENT,reinterpret_cast<WPARAM>(source),PRF_CLIENT);
        GdiFlush();POINT origin={};ClientToScreen(child,&origin);
        complete=BitBlt(target,origin.x-outer.left,origin.y-outer.top,local.right,local.bottom,source,0,0,SRCCOPY)&&complete;
        SelectObject(source,previous);DeleteObject(pixels);DeleteDC(source);
    }
    return complete;
}
bool ExportWindow(HWND window, const wchar_t* path) {
    RECT rect = {};
    GetWindowRect(window, &rect);
    RECT visible={};
    HRESULT frameResult=DwmGetWindowAttribute(window,DWMWA_EXTENDED_FRAME_BOUNDS,&visible,sizeof(visible));
    bool frameValid=SUCCEEDED(frameResult)&&visible.left>=rect.left&&visible.top>=rect.top&&
        visible.right<=rect.right&&visible.bottom<=rect.bottom&&visible.right>visible.left&&visible.bottom>visible.top;
    Check(frameValid,"own HWND reports measured visible DWM frame inside raw window bounds");
    if(frameValid) std::printf("FRAME_BOUNDS left=%ld top=%ld width=%ld height=%ld outerWidth=%ld outerHeight=%ld\n",
        visible.left-rect.left,visible.top-rect.top,visible.right-visible.left,visible.bottom-visible.top,rect.right-rect.left,rect.bottom-rect.top);
    HDC dc = GetDC(window);
    HDC memory = CreateCompatibleDC(dc);
    HBITMAP bitmap = CreateCompatibleBitmap(dc, rect.right - rect.left, rect.bottom - rect.top);
    HGDIOBJ previous = SelectObject(memory, bitmap);
    RedrawWindow(window, nullptr, nullptr, RDW_UPDATENOW | RDW_ALLCHILDREN | RDW_INVALIDATE);
    int cleanState=SaveDC(memory);
    bool rendered = PrintWindow(window, memory, 2) != FALSE;
    RestoreDC(memory,cleanState);
    GdiFlush();
    if(adversarialExport && window==screenshot_app::GetSettingsWindow()) {
        for(int id:{115,111}) {
            RECT child={};GetWindowRect(Child(id),&child);OffsetRect(&child,-rect.left,-rect.top);
            auto appearance=ui_theme::BuildTheme();HBRUSH fill=CreateSolidBrush(id==115?appearance.card:appearance.footer);
            FillRect(memory,&child,fill);DeleteObject(fill);
        }
    }
    if(window==screenshot_app::GetSettingsWindow())Check(ComposeNativeChildren(window,memory,rect),"export deterministically composes every native child from its real print handler");
    if(window==screenshot_app::GetSettingsWindow()) {
        RECT startup={};GetWindowRect(Child(115),&startup);
        auto appearance=ui_theme::BuildTheme();int textPixels=0;
        for(int y=startup.top-rect.top+ui_dpi::Scale(8);y<startup.bottom-rect.top-ui_dpi::Scale(8);++y)
            for(int x=startup.left-rect.left+ui_dpi::Scale(42);x<startup.right-rect.left-ui_dpi::Scale(100);++x) {
                COLORREF pixel=GetPixel(memory,x,y);
                int ink=std::abs(int(GetRValue(pixel))-int(GetRValue(appearance.text)))+std::abs(int(GetGValue(pixel))-int(GetGValue(appearance.text)))+std::abs(int(GetBValue(pixel))-int(GetBValue(appearance.text)));
                int fill=std::abs(int(GetRValue(pixel))-int(GetRValue(appearance.card)))+std::abs(int(GetGValue(pixel))-int(GetGValue(appearance.card)))+std::abs(int(GetBValue(pixel))-int(GetBValue(appearance.card)));
                if(pixel!=CLR_INVALID&&ink<100&&fill>180)++textPixels;
            }
        std::printf("INFO: exported actual startup caption text pixels %d\n",textPixels);
        Check(textPixels>=8,"actual exported PNG bitmap contains visible startup caption ink");
    }
    GdiFlush();
    // Verify the exact composed bitmap that will be saved, including Apply and
    // every other caption, not just the previously failing startup row.
    if(window==screenshot_app::GetSettingsWindow()) {
        auto appearance=ui_theme::BuildTheme();
        for(int id:{101,102,104,105,106,107,108,109,110,111,112,114,115}) {
            HWND child=Child(id);RECT local={},bounds={};GetClientRect(child,&local);GetWindowRect(child,&bounds);
            RECT caption=local;caption.top+=ui_dpi::Scale(8);caption.bottom-=ui_dpi::Scale(8);
            bool toggle=id==105||id==106||id==115;
            caption.left+=ui_dpi::Scale(toggle?42:id==104?12:id==101||id==102?36:8);
            caption.right-=ui_dpi::Scale(toggle?100:id==104?32:8);
            COLORREF ink=id==114||id==101?appearance.primaryText:id==109||id==110?appearance.mutedText:appearance.text;
            COLORREF fill=id==114||id==101?appearance.primary:toggle?appearance.card:appearance.control;
            auto count=[&](HDC target,RECT region){int found=0;for(int y=region.top;y<region.bottom;++y)for(int x=region.left;x<region.right;++x){COLORREF p=GetPixel(target,x,y);int d=std::abs(int(GetRValue(p))-int(GetRValue(ink)))+std::abs(int(GetGValue(p))-int(GetGValue(ink)))+std::abs(int(GetBValue(p))-int(GetBValue(ink)));int f=std::abs(int(GetRValue(p))-int(GetRValue(fill)))+std::abs(int(GetGValue(p))-int(GetGValue(fill)))+std::abs(int(GetBValue(p))-int(GetBValue(fill)));if(p!=CLR_INVALID&&d<100&&f>180)++found;}return found;};
            RECT parentCaption=caption;OffsetRect(&parentCaption,bounds.left-rect.left,bounds.top-rect.top);
            int parentInk=count(memory,parentCaption);
            std::printf("INFO: exported native caption id=%d ink=%d\n",id,parentInk);
            Check(parentInk>=8,"actual exported bitmap retains every native control caption");
        }
    }
    SelectObject(memory, previous);
    ULONG_PTR token = 0;
    Gdiplus::GdiplusStartupInput startup;
    bool saved = false;
    if (Gdiplus::GdiplusStartup(&token, &startup, nullptr) == Gdiplus::Ok) {
        UINT count = 0, bytes = 0;
        Gdiplus::GetImageEncodersSize(&count, &bytes);
        std::vector<BYTE> storage(bytes);
        auto codecs = reinterpret_cast<Gdiplus::ImageCodecInfo*>(storage.data());
        Gdiplus::GetImageEncoders(count, bytes, codecs);
        {
            Gdiplus::Bitmap image(bitmap, nullptr);
            for (UINT i = 0; i < count; ++i) {
                if (wcscmp(codecs[i].MimeType, L"image/png") == 0) {
                    saved = image.Save(path, &codecs[i].Clsid, nullptr) == Gdiplus::Ok;
                    break;
                }
            }
        }
        Gdiplus::GdiplusShutdown(token);
    }
    DeleteObject(bitmap);
    DeleteDC(memory);
    ReleaseDC(window, dc);
    return rendered && saved;
}
int CaptionContrastPixels(HWND window, HWND control, bool primary=true) {
    // Synthetic 200% windows can exceed the physical work area. PrintWindow's
    // native child-control path is clipped by Windows there; keep this measured
    // control on-screen without changing OS DPI or accepting an owner-draw proxy.
    RECT original={},visibleControl={};GetWindowRect(window,&original);GetWindowRect(control,&visibleControl);
    MONITORINFO monitor={};monitor.cbSize=sizeof(monitor);
    bool moved=false;
    if(GetMonitorInfoW(MonitorFromWindow(window,MONITOR_DEFAULTTONEAREST),&monitor) && visibleControl.bottom>monitor.rcWork.bottom) {
        int top=original.top-(visibleControl.bottom-monitor.rcWork.bottom)-16;
        SetWindowPos(window,nullptr,original.left,top,0,0,SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE);moved=true;
    }
    Pump();
    RedrawWindow(window, nullptr, nullptr, RDW_UPDATENOW | RDW_ALLCHILDREN | RDW_INVALIDATE);
    RECT outer = {}, child = {};
    GetWindowRect(window, &outer);
    GetWindowRect(control, &child);
    HDC dc = GetDC(window), memory = CreateCompatibleDC(dc);
    HBITMAP bitmap = CreateCompatibleBitmap(dc, outer.right - outer.left, outer.bottom - outer.top);
    HGDIOBJ previous = SelectObject(memory, bitmap);
    PrintWindow(window, memory, 2);
    GdiFlush();
    int count = 0, inset = ui_dpi::Scale(8);
    ui_theme::Theme appearance=ui_theme::BuildTheme();
    COLORREF fill=primary?appearance.primary:appearance.card;
    COLORREF ink=primary?appearance.primaryText:appearance.text;
    for (int y = child.top - outer.top + inset; y < child.bottom - outer.top - inset; ++y) {
        for (int x = child.left - outer.left + (primary?inset:ui_dpi::Scale(42)); x < child.right - outer.left - (primary?inset:ui_dpi::Scale(100)); ++x) {
            COLORREF color = GetPixel(memory, x, y);
            int distance=std::abs(int(GetRValue(color))-int(GetRValue(fill)))+
                std::abs(int(GetGValue(color))-int(GetGValue(fill)))+
                std::abs(int(GetBValue(color))-int(GetBValue(fill)));
            int textDistance=std::abs(int(GetRValue(color))-int(GetRValue(ink)))+
                std::abs(int(GetGValue(color))-int(GetGValue(ink)))+
                std::abs(int(GetBValue(color))-int(GetBValue(ink)));
            if (color != CLR_INVALID && distance>180 && textDistance<100) ++count;
        }
    }
    SelectObject(memory, previous);
    DeleteObject(bitmap);
    DeleteDC(memory);
    ReleaseDC(window, dc);
    if(moved)SetWindowPos(window,nullptr,original.left,original.top,0,0,SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE);
    return count;
}
void DiagnoseCaption(HWND window, HWND control) {
    wchar_t value[256] = {};
    GetWindowTextW(control, value, 256);
    RECT rect = {};
    GetClientRect(control, &rect);
    HDC dc = GetDC(control), memory = CreateCompatibleDC(dc);
    HBITMAP bitmap = CreateCompatibleBitmap(dc, rect.right, rect.bottom);
    HGDIOBJ previous = SelectObject(memory, bitmap);
    HFONT face = reinterpret_cast<HFONT>(SendMessageW(control, WM_GETFONT, 0, 0));
    SelectObject(memory, face);
    SIZE extent = {};
    GetTextExtentPoint32W(memory, value, static_cast<int>(wcslen(value)), &extent);
    RECT measured = rect;
    InflateRect(&measured, -ui_dpi::Scale(8), 0);
    int height = DrawTextW(memory, value, -1, &measured, DT_CALCRECT | DT_WORDBREAK | DT_CENTER | DT_NOPREFIX);
    DRAWITEMSTRUCT item = {};
    item.CtlType = ODT_BUTTON;
    item.CtlID = 114;
    item.hwndItem = control;
    item.hDC = memory;
    item.rcItem = rect;
    item.itemAction = ODA_DRAWENTIRE;
    SendMessageW(window, WM_DRAWITEM, 114, reinterpret_cast<LPARAM>(&item));
    int bright = 0, inset = ui_dpi::Scale(8);
    for (int y = inset; y < rect.bottom - inset; ++y) for (int x = inset; x < rect.right - inset; ++x) {
        COLORREF color = GetPixel(memory, x, y);
        if (color != CLR_INVALID && GetRValue(color) >= 230 && GetGValue(color) >= 230 && GetBValue(color) >= 230) ++bright;
    }
    std::printf("DIAG: Confirm dpi=%d client=%ldx%ld font=%p extent=%ldx%ld DrawTextHeight=%d measured=%ld,%ld,%ld,%ld directOwnerDrawBright=%d\n",
        ui_dpi::Current().x, rect.right, rect.bottom, reinterpret_cast<void*>(face), extent.cx, extent.cy,
        height, measured.left, measured.top, measured.right, measured.bottom, bright);
    SelectObject(memory, previous);
    DeleteObject(bitmap);
    DeleteDC(memory);
    ReleaseDC(control, dc);
}
}

int main(int argc, char** argv) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    for(int i=1;i<argc;++i)if(std::strcmp(argv[i],"--export-adversarial")==0)adversarialExport=true;
    screenshot_app::ScreenshotSettings settings;
    screenshot_app::WindowActions actions;
    actions.apply = Apply;
    actions.captureRegion = Region;
    actions.captureFullscreen = Fullscreen;
    actions.recordingChanged = Recording;
    for(int i=1;i+1<argc;++i) if(std::strcmp(argv[i],"--appearance")==0) {
        ui_theme::fixtureAppearance=std::strcmp(argv[i+1],"dark")==0?1:
            std::strcmp(argv[i+1],"contrast")==0?2:0;
    }
    screenshot_app::ShowSettingsWindow(nullptr, settings, actions);
    HWND window = screenshot_app::GetSettingsWindow();
    Check(window != nullptr, "real settings window opens with in-memory actions");
    if(argc>=2 && std::strcmp(argv[1],"--footer-controls")==0) {
        Check(Child(114)!=nullptr && Child(113)==nullptr,
            "confirmation replaces Exit with a distinct native command, leaving retired 113 absent");
        screenshot_app::CloseSettingsWindow();
        return failures?1:0;
    }
    if(argc>=2 && std::strcmp(argv[1],"--footer-behavior")==0) {
        Click(105);
        Click(114);
        Check(applies==1 && !submitted.copyToClipboard && !IsWindowVisible(window),
            "Confirm commits the proposed draft and hides only the settings window");
        screenshot_app::ShowSettingsWindow(nullptr,submitted,actions);
        Check(IsWindowVisible(window) && Checked(105)==BST_UNCHECKED,
            "committed Confirm settings survive reopening the same native window");
        allowApply=false;
        Click(105);
        UINT_PTR timer=SetTimer(window,1,20,ErrorTimer);
        Click(114);
        KillTimer(window,timer);
        Check(applies==2 && submitted.copyToClipboard && sawApplyError && IsWindowVisible(window) &&
            Checked(105)==BST_CHECKED,
            "failed Confirm shows localized error and preserves the open window and proposed draft");
        allowApply=true;
        Click(112);
        ShowWindow(window,SW_SHOWNOACTIVATE);
        Click(111);
        Check(applies==3 && !submitted.copyToClipboard && IsWindowVisible(window),
            "failed Confirm cannot replace committed settings and Apply keeps settings open");
        Click(107);
        HWND beforeFocus=GetFocus();
        int beforeApply=applies;
        for(int id : {103,113}) {
            SendMessageW(window,WM_COMMAND,MAKEWPARAM(id,BN_CLICKED),0);
            SendMessageW(window,WM_COMMAND,MAKEWPARAM(id,BN_CLICKED),reinterpret_cast<LPARAM>(Child(114)));
            Check(recording && GetFocus()==beforeFocus && IsWindowVisible(window) && applies==beforeApply &&
                Checked(105)==BST_UNCHECKED,
                "retired 103/113 commands cannot interrupt recording, apply, hide or change draft");
        }
        Key(window,VK_ESCAPE);
        Check(!recording && IsWindowVisible(window),"recording Escape remains isolated from Cancel");
        screenshot_app::CloseSettingsWindow();
        return failures?1:0;
    }
    if(argc>=2 && std::strcmp(argv[1],"--footer-keyboard")==0) {
        std::printf("INFO: owner-draw dialog code=%lx, checkbox=%lx, combo=%lx\n",
            static_cast<unsigned long>(SendMessageW(Child(101),WM_GETDLGCODE,VK_RETURN,0)),
            static_cast<unsigned long>(SendMessageW(Child(105),WM_GETDLGCODE,VK_RETURN,0)),
            static_cast<unsigned long>(SendMessageW(Child(104),WM_GETDLGCODE,VK_RETURN,0)));
        SetFocus(Child(101)); Key(Child(101),VK_RETURN);
        Check(regions==1 && applies==0 && IsWindowVisible(window),
            "focused capture Enter invokes capture rather than the confirmation default");
        int before=applies;
        SetFocus(Child(111)); Key(Child(111),VK_RETURN);
        Check(applies==before+1 && IsWindowVisible(window),"focused Apply Enter saves without hiding");
        before=applies;
        SetFocus(Child(111)); Key(Child(111),VK_SPACE); Key(Child(111),VK_SPACE,WM_KEYUP);
        Check(applies==before+1 && IsWindowVisible(window),"focused Apply Space retains native activation");
        before=applies;
        SetFocus(Child(112)); Key(Child(112),VK_RETURN);
        Check(applies==before && !IsWindowVisible(window),"focused Cancel Enter hides without confirming");
        screenshot_app::ShowSettingsWindow(nullptr,settings,actions);
        before=applies;
        SetFocus(Child(114)); Key(Child(114),VK_SPACE); Key(Child(114),VK_SPACE,WM_KEYUP);
        Check(applies==before+1 && !IsWindowVisible(window),"focused Confirm Space saves and hides");
        screenshot_app::ShowSettingsWindow(nullptr,settings,actions);
        before=applies;
        SetFocus(Child(114)); Key(Child(114),VK_RETURN);
        Check(applies==before+1 && !IsWindowVisible(window),"focused Confirm Enter saves and hides");
        screenshot_app::ShowSettingsWindow(nullptr,settings,actions);
        before=applies;
        SetFocus(Child(104)); SendMessageW(Child(104),CB_SHOWDROPDOWN,TRUE,0);
        Key(Child(104),VK_RETURN); Pump();
        Check(applies==before && IsWindowVisible(window) && !SendMessageW(Child(104),CB_GETDROPPEDSTATE,0,0),
            "combo-dropdown Enter accepts the selection without confirming settings");
        Click(107); Key(window,VK_RETURN);
        Check(recording && applies==before && IsWindowVisible(window),
            "shortcut recording Enter never triggers default confirmation");
        SendMessageW(window,WM_COMMAND,IDOK,0);
        Check(recording && applies==before && IsWindowVisible(window),
            "native IDOK cannot confirm during shortcut recording");
        Key(window,VK_ESCAPE);
        SetFocus(window); Key(window,VK_RETURN);
        Check(applies==before+1 && !IsWindowVisible(window),"native default Enter confirms when no button or dropdown owns Enter");
        screenshot_app::ShowSettingsWindow(nullptr,settings,actions);
        before=applies;
        SendMessageW(window,WM_COMMAND,IDOK,0);
        Check(applies==before+1 && !IsWindowVisible(window),"native IDOK command uses the same successful confirmation path");
        screenshot_app::CloseSettingsWindow();
        return failures?1:0;
    }
    if (window) {
        Check(Child(103) == nullptr, "removed historical edit command has no native control");
        RECT bounds = {};
        GetWindowRect(window, &bounds);
        int width = ui_dpi::Unscale(bounds.right - bounds.left);
        int height = ui_dpi::Unscale(bounds.bottom - bounds.top);
        std::printf("INFO: initial logical outer size %dx%d\n", width, height);
        Check(width == 580 && height == 732, "compact window is exactly 580 by 732 logical outer pixels including native titlebar");
        Check(Child(115) && Checked(115)==BST_UNCHECKED,"startup defaults off in the native draft control");
        Click(115); Click(111);
        Check(submitted.startupEnabled && Checked(115)==BST_CHECKED,"Apply submits startup draft using the existing callback");
        Click(115);Click(112);ShowWindow(window,SW_SHOWNOACTIVATE);Click(111);
        Check(submitted.startupEnabled,"Cancel discards startup draft without changing committed state");
        SetFocus(Child(115));SendMessageW(Child(115),WM_KEYDOWN,VK_SPACE,0);SendMessageW(Child(115),WM_KEYUP,VK_SPACE,0);Click(111);
        Check(!submitted.startupEnabled,"native Space changes startup draft and Apply commits it");
        Click(105);screenshot_app::RefreshSettingsStartupState(true);
        Check(Checked(115)==BST_CHECKED&&Checked(105)==BST_UNCHECKED,"external tray startup state refreshes an untouched startup draft without losing other edits");
        Click(115);screenshot_app::RefreshSettingsStartupState(true);
        Check(Checked(115)==BST_UNCHECKED&&Checked(105)==BST_UNCHECKED,"external startup refresh preserves an explicitly edited startup draft");
        Click(112);ShowWindow(window,SW_SHOWNOACTIVATE);screenshot_app::RefreshSettingsStartupState(false);
        allowApply=false;Click(115);
        UINT_PTR startupErrorTimer=SetTimer(window,1,20,ErrorTimer);Click(111);KillTimer(window,startupErrorTimer);
        Check(IsWindowVisible(window)&&Checked(115)==BST_CHECKED&&submitted.startupEnabled,"failed Apply preserves the proposed startup draft and visible window");
        allowApply=true;Click(112);ShowWindow(window,SW_SHOWNOACTIVATE);
        Check(Checked(115)==BST_UNCHECKED,"Cancel restores the committed startup toggle after failed Apply");
        Click(111);
        Check(!submitted.startupEnabled,"Cancel after failed startup Apply restores committed actual startup state");
        SetFocus(Child(101));
        Check(GetFocus() == Child(101), "initial keyboard focus starts at region capture command");
        SetFocus(Child(101));
        HWND first = GetNextDlgTabItem(window, nullptr, FALSE);
        std::printf("INFO: first natural tab child ID %d\n", GetDlgCtrlID(first));
        Check(first == GetDlgItem(window, 101), "capture precedes settings in natural tab order");
        ApprovedLayout(window);
        FamilySurfaces(window);
        LanguageTypography(window,settings.language);
        FooterLayout(window);
        FooterAppearance(window);
        if(!ui_theme::BuildTheme().highContrast) ShortcutKeycaps(window);
        CapsuleFocus(window);
        AdversarialContrastFocus(window);
        CommandCaptionsFit(window); ContentCaptionsFit(window,settings.language); WindowIcons(window); OffSwitchThumbContrast(window);
        if (argc >= 3 && std::strcmp(argv[1], "--render") == 0) {
            if (argc >= 4) SelectLanguage(std::atoi(argv[3]));
            if (argc >= 5) {
                int dpi = std::atoi(argv[4]);
                if (dpi < 96 || dpi > 192) return 2;
                RECT scaled = {60, 60, 60 + MulDiv(width, dpi, 96), 60 + MulDiv(height, dpi, 96)};
                SendMessageW(window, WM_DPICHANGED, MAKEWPARAM(dpi, dpi), reinterpret_cast<LPARAM>(&scaled));
            }
            Pump();
            int length = MultiByteToWideChar(CP_UTF8, 0, argv[2], -1, nullptr, 0);
            std::vector<wchar_t> path(length);
            MultiByteToWideChar(CP_UTF8, 0, argv[2], -1, path.data(), length);
            HWND rendered = window;
            bool popup = argc >= 6 && std::strcmp(argv[5], "popup") == 0;
            if (popup) {
                SendMessageW(Child(104), CB_SHOWDROPDOWN, TRUE, 0);
                Pump();
                COMBOBOXINFO info = {};
                info.cbSize = sizeof(info);
                Check(GetComboBoxInfo(Child(104), &info) && IsWindowVisible(info.hwndList),
                    "native language popup opens through CB_SHOWDROPDOWN");
                rendered = info.hwndList;
            }
            HWND inactiveOwner=nullptr;
            for(int i=1;i<argc;++i)if(std::strcmp(argv[i],"--inactive")==0){
                inactiveOwner=CreateWindowExW(0,L"STATIC",L"Fixture activation boundary",WS_OVERLAPPEDWINDOW,
                    20,20,80,80,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
                ShowWindow(inactiveOwner,SW_SHOW);SetForegroundWindow(inactiveOwner);Pump();
                Check(GetActiveWindow()!=window,"render fixture deliberately deactivates only its own test window");
            }
            Check(ExportWindow(rendered, path.data()), "target-window PrintWindow PNG exported");
            if(inactiveOwner)DestroyWindow(inactiveOwner);
            if (popup) SendMessageW(Child(104), CB_SHOWDROPDOWN, FALSE, 0);
            screenshot_app::CloseSettingsWindow();
            return failures ? 1 : 0;
        }
        Geometry(window, "initial");
        int expectedTab[] = {101, 102, 107, 109, 108, 110, 104, 105, 106, 115, 114, 111, 112};
        HWND tab = nullptr;
        bool tabOrder = true;
        for (int id : expectedTab) {
            tab = GetNextDlgTabItem(window, tab, FALSE);
            tabOrder &= GetDlgCtrlID(tab) == id;
        }
        Check(tabOrder, "natural Tab order follows capture, shortcuts, general settings and footer");
        Check(GetNextDlgTabItem(window,tab,FALSE)==Child(101),
            "twelve-control Tab cycle wraps to region without a historical edit stop");
        SetFocus(Child(101));
        bool keyboardTabOrder=true;
        for(int id : {102,107,109,108,110,104,105,106,115,114,111,112,101}) {
            Key(GetFocus(),VK_TAB);
            keyboardTabOrder &= GetFocus()==Child(id);
        }
        Check(keyboardTabOrder,"actual dialog Tab key skips removed 103 and traverses every retained control");
        Click(107);
        HWND recordingFocus=GetFocus();
        int beforeLegacyApply=applies, beforeLegacyRegion=regions,
            beforeLegacyFullscreen=fullscreens;
        int beforeLegacyCopy=Checked(105), beforeLegacyEditor=Checked(106);
        SendMessageW(window,WM_COMMAND,MAKEWPARAM(103,BN_CLICKED),0);
        SendMessageW(window,WM_COMMAND,MAKEWPARAM(103,BN_CLICKED),reinterpret_cast<LPARAM>(Child(101)));
        Check(recording && GetFocus()==recordingFocus && IsWindowVisible(window) &&
            applies==beforeLegacyApply && regions==beforeLegacyRegion &&
            fullscreens==beforeLegacyFullscreen &&
            Checked(105)==beforeLegacyCopy && Checked(106)==beforeLegacyEditor,
            "retired native command 103 is inert even during shortcut recording");
        if(!recording) Click(107); // Keep later assertions independent of this regression.
        Key(window,VK_ESCAPE);
        for (int id : {105, 106}) {
            Check(Checked(id) == BST_CHECKED, "initial options reflect input settings");
            Click(id);
            Check(Checked(id) == BST_UNCHECKED, "BM_CLICK toggles checkbox off");
            Click(id);
            Check(Checked(id) == BST_CHECKED, "BM_CLICK toggles checkbox on");
            SendMessageW(Child(id), BM_SETCHECK, BST_UNCHECKED, 0);
            Check(Checked(id) == BST_UNCHECKED, "BM_SETCHECK/BM_GETCHECK native protocol is retained");
            SetFocus(Child(id));
            SendMessageW(Child(id), WM_KEYDOWN, VK_SPACE, 0);
            SendMessageW(Child(id), WM_KEYUP, VK_SPACE, 0);
            Check(Checked(id) == BST_CHECKED, "focused Space toggles native checkbox");
        }
        int beforeApply = applies;
        Click(105);
        Check(applies == beforeApply, "editing option is draft-only before Apply");
        screenshot_app::ShowSettingsWindow(nullptr,settings,actions);
        Check(Child(103)==nullptr && Checked(105)==BST_UNCHECKED,
            "showing an already-visible window retains the option draft and twelve-control layout");
        SendMessageW(window,WM_ACTIVATE,WA_ACTIVE,0);
        Check(Child(103)==nullptr && Checked(105)==BST_UNCHECKED,
            "activation preserves the option draft without restoring the removed command");
        Click(111);
        Check(applies == beforeApply + 1 && !submitted.copyToClipboard && submitted.openEditor,
            "Apply submits current option draft through memory callback");
        Click(105);
        Click(112);
        Check(!IsWindowVisible(window), "Cancel hides settings");
        ShowWindow(window, SW_SHOWNOACTIVATE);
        Click(111);
        Check(!submitted.copyToClipboard, "Cancel discards option edits relative to successful Apply");
        Click(105);
        SetFocus(Child(107));
        Key(Child(107), VK_ESCAPE);
        Check(!IsWindowVisible(window), "ordinary child Escape routes through actual dialog handling");
        ShowWindow(window, SW_SHOWNOACTIVATE);
        Click(111);
        Check(!submitted.copyToClipboard, "ordinary Escape discards unapplied option edits");
        Click(105);
        SendMessageW(window, WM_CLOSE, 0, 0);
        ShowWindow(window, SW_SHOWNOACTIVATE);
        Click(111);
        Check(!submitted.copyToClipboard, "window Close discards unapplied option edits");
        allowApply = false;
        Click(105);
        beforeApply = applies;
        UINT_PTR timer = SetTimer(window, 1, 20, ErrorTimer);
        Click(111);
        KillTimer(window, timer);
        Check(applies == beforeApply + 1 && submitted.copyToClipboard,
            "failed Apply callback receives proposed draft");
        allowApply = true;
        Click(112);
        ShowWindow(window, SW_SHOWNOACTIVATE);
        Click(111);
        Check(!submitted.copyToClipboard, "failed Apply cannot replace committed settings");
        for (int id : {107, 108}) {
            Click(id);
            Check(recording, "shortcut click suspends host registration via recording callback");
            Key(window, VK_ESCAPE);
            Check(!recording && IsWindowVisible(window), "recording Escape stops recording without hiding window");
            Click(111);
            Check((id == 107 ? submitted.screenshotHotkeyVk : submitted.fullscreenHotkeyVk) == 'S',
                "recording Escape preserves existing shortcut");
            Click(id);
            Key(window, id == 107 ? VK_DELETE : VK_BACK);
            Click(111);
            Check(!recording && (id == 107 ? submitted.screenshotHotkeyVk : submitted.fullscreenHotkeyVk) == 0,
                "recording Delete/Backspace clears shortcut and restores registration");
            Click(id);
            SendMessageW(window, WM_ACTIVATE, WA_INACTIVE, 0);
            Check(!recording, "recording loss of activation restores host registration");
            Click(id);
            SendMessageW(window, WM_KILLFOCUS, reinterpret_cast<WPARAM>(Child(104)), 0);
            Check(!recording, "recording loss of keyboard focus restores host registration");
        }
        SetFocus(Child(104));
        SendMessageW(Child(104), WM_KEYDOWN, VK_END, 0);
        SendMessageW(Child(104), WM_KEYUP, VK_END, 0);
        int keyboardRow = static_cast<int>(SendMessageW(Child(104), CB_GETCURSEL, 0, 0));
        int keyboardLanguage = static_cast<int>(SendMessageW(Child(104), CB_GETITEMDATA, keyboardRow, 0));
        Click(111);
        Check(keyboardRow == LanguageOptionCount() - 1 && submitted.language == keyboardLanguage,
            "native combo keyboard selection updates applied language draft");
        for (int i = 0; i < LanguageOptionCount(); ++i) {
            int language = LanguageOptions()[i].id;
            SelectLanguage(language);
            LanguageTypography(window,language);
            Click(111);
            Check(submitted.language == language, "native combo selection commits chosen supported language");
            wchar_t caption[256] = {};
            GetWindowTextW(Child(105), caption, 256);
            Check(wcscmp(caption, LocalizedText(screenshot_app::ResolveUiLanguage(language), TxtCopyClipboard)) == 0,
                "language change refreshes real visible option caption");
            Geometry(window, "supported language");
            for (int dpi : {96, 120, 144, 192}) {
                RECT scaled = {60, 60, 60 + MulDiv(width, dpi, 96), 60 + MulDiv(height, dpi, 96)};
                SendMessageW(window, WM_DPICHANGED, MAKEWPARAM(dpi, dpi), reinterpret_cast<LPARAM>(&scaled));
                Geometry(window, "supported language synthetic DPI transition 100-200%");
                ApprovedLayout(window);
                LanguageTypography(window,language);
                FooterLayout(window);
                FooterAppearance(window);
                CommandCaptionsFit(window); ContentCaptionsFit(window,language); WindowIcons(window); OffSwitchThumbContrast(window);
                wchar_t startupCaption[256]={};GetWindowTextW(Child(115),startupCaption,256);
                Check(wcscmp(startupCaption,LocalizedText(screenshot_app::ResolveUiLanguage(language),TxtStartWithWindows))==0,
                    "native startup caption is correctly localized before rendering");
                int startupInk=CaptionContrastPixels(window,Child(115),false);
                std::printf("INFO: startup caption language %d DPI %d interior text pixels %d\n",language,dpi,startupInk);
                Check(startupInk>=8,"startup caption has visible text pixels in actual parent PrintWindow rendering");
                if (language == LangChinese || language == LangRussian || language == LangGerman) {
                    int bright = CaptionContrastPixels(window, Child(114));
                    std::printf("INFO: language %d DPI %d Confirm interior contrasting text pixels %d\n", language, dpi, bright);
                    Check(bright >= 8, "localized Confirm caption has visible contrasting text pixels inside real PrintWindow render");
                    if (bright < 8) DiagnoseCaption(window, Child(114));
                }
            }
        }
        Click(109); Click(110); Click(111);
        Check(submitted.screenshotHotkeyMod == 0 && submitted.screenshotHotkeyVk == 0 &&
            submitted.fullscreenHotkeyMod == 0 && submitted.fullscreenHotkeyVk == 0,
            "clear actions submit disabled shortcut pairs");
        Click(101); Click(102);
        Check(regions == 1 && fullscreens == 1,
            "region and fullscreen retain distinct in-memory actions");
    }
    screenshot_app::CloseSettingsWindow();
    screenshot_app::ShowSettingsWindow(nullptr, settings, actions);
    window=screenshot_app::GetSettingsWindow();
    Check(window!=nullptr,"native settings window can be recreated after resource cleanup");
    if(window) {
        WindowIcons(window);
        Check(Child(103)==nullptr, "recreated native window never restores removed control 103");
        MINMAXINFO limits={};SendMessageW(window,WM_GETMINMAXINFO,0,reinterpret_cast<LPARAM>(&limits));
        Check(limits.ptMinTrackSize.y<=ui_dpi::Scale(520),"short work areas may reduce window height without a fixed 732-DIP minimum");
        SetWindowPos(window,nullptr,0,0,ui_dpi::Scale(580),ui_dpi::Scale(520),SWP_NOMOVE|SWP_NOZORDER);
        SCROLLINFO scroll={sizeof(scroll),SIF_RANGE|SIF_PAGE};BOOL hasScroll=GetScrollInfo(window,SB_VERT,&scroll);
        Check(hasScroll&&scroll.nPage>0&&scroll.nMax>=static_cast<int>(scroll.nPage),"short work area exposes a vertical scroll range instead of clipping the new startup row/footer");
        SendMessageW(window,WM_VSCROLL,SB_BOTTOM,0);
        RECT footer=Bounds(window,112),client={};GetClientRect(window,&client);
        Check(footer.top>=0&&footer.bottom<=client.bottom,"short work area can reveal the complete native footer");
    }
    screenshot_app::CloseSettingsWindow();
    std::printf("UI window tests: %d failure(s)\n", failures);
    return failures ? 1 : 0;
}
