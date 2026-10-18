#include "screenshot_window.h"
#include "localization.h"
#include "app_hotkeys.h"
#include "ui_dpi.h"
#include "ui_theme.h"
#include "ui_window.h"
#include <commctrl.h>
#include <gdiplus.h>
#include <algorithm>
namespace screenshot_app {
namespace {
// Retired 103/113 stay reserved; keep every remaining native ID stable.
enum { Region=101, Fullscreen=102, Language=104, Copy=105, Editor=106, RegionKey=107,
    FullscreenKey=108, ClearRegion=109, ClearFullscreen=110, Apply=111, Cancel=112, Confirm=114, Startup=115 };
HWND window = nullptr;
HWND controls[120] = {};
ScreenshotSettings draft, committed;
WindowActions actions;
ui_theme::Theme theme;
HFONT font = nullptr, heading = nullptr, labelFont = nullptr, smallFont = nullptr;
HBRUSH background = nullptr, card = nullptr;
ULONG_PTR graphicsToken = 0;
bool hovered[120] = {};
int recording = 0;
int language = LangEnglish;
int scrollOffset=0, virtualHeight=685;
bool layingOut=false;
void RefreshIcons(HWND hwnd) {
    // Shared resource icons are owned by Windows and survive window recreation.
    HINSTANCE instance=GetModuleHandleW(nullptr);
    HICON big=static_cast<HICON>(LoadImageW(instance,MAKEINTRESOURCEW(1),IMAGE_ICON,
        ui_dpi::Scale(32),ui_dpi::Scale(32),LR_DEFAULTCOLOR|LR_SHARED));
    HICON small=static_cast<HICON>(LoadImageW(instance,MAKEINTRESOURCEW(1),IMAGE_ICON,
        ui_dpi::Scale(16),ui_dpi::Scale(16),LR_DEFAULTCOLOR|LR_SHARED));
    if(!big) big=LoadIconW(nullptr,IDI_APPLICATION);
    if(!small) small=big;
    SendMessageW(hwnd,WM_SETICON,ICON_BIG,reinterpret_cast<LPARAM>(big));
    SendMessageW(hwnd,WM_SETICON,ICON_SMALL,reinterpret_cast<LPARAM>(small));
}
const wchar_t* T(TextId id) { return LocalizedText(language, id); }
void RebuildFonts();
void StopRecording() {
    if (!recording) return;
    recording = 0;
    if (actions.recordingChanged) actions.recordingChanged(false);
}
void Text(int id, TextId text) { SetWindowTextW(controls[id], T(text)); }
void Refresh() {
    int resolved=ResolveUiLanguage(draft.language);
    bool languageChanged=language!=resolved;
    language=resolved;
    if(languageChanged) RebuildFonts();
    SetWindowTextW(window, T(TxtSettingsTitle));
    Text(Region, TxtCaptureRegionCommand); Text(Fullscreen, TxtCaptureFullscreenCommand);
    Text(Copy, TxtCopyClipboard); Text(Editor, TxtOpenEditor); Text(Startup,TxtStartWithWindows);
    Text(ClearRegion, TxtClear); Text(ClearFullscreen, TxtClear); Text(Confirm, TxtConfirm); Text(Apply, TxtApply); Text(Cancel, TxtCancel);
    SetWindowTextW(controls[RegionKey], recording == RegionKey ? T(TxtHotkeyRecording) :
        app_hotkeys::Format(draft.screenshotHotkeyMod, draft.screenshotHotkeyVk, T(TxtHotkeyNone)).c_str());
    SetWindowTextW(controls[FullscreenKey], recording == FullscreenKey ? T(TxtHotkeyRecording) :
        app_hotkeys::Format(draft.fullscreenHotkeyMod, draft.fullscreenHotkeyVk, T(TxtHotkeyNone)).c_str());
    SendMessageW(controls[Copy], BM_SETCHECK, draft.copyToClipboard ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(controls[Editor], BM_SETCHECK, draft.openEditor ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(controls[Startup],BM_SETCHECK,draft.startupEnabled?BST_CHECKED:BST_UNCHECKED,0);
    SendMessageW(controls[Language], CB_RESETCONTENT, 0, 0);
    for (int i=0; i<LanguageOptionCount(); ++i) {
        int id=LanguageOptions()[i].id;
        int row=static_cast<int>(SendMessageW(controls[Language], CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(LocalizedLanguageName(language,id))));
        SendMessageW(controls[Language], CB_SETITEMDATA, row, id);
        if (id==draft.language) SendMessageW(controls[Language], CB_SETCURSEL, row, 0);
    }
    InvalidateRect(window, nullptr, FALSE);
    for (HWND control : controls) if (control) InvalidateRect(control, nullptr, FALSE);
}
void Position(int id, int x, int y, int w, int h) {
    MoveWindow(controls[id],ui_dpi::Scale(x),ui_dpi::Scale(y-scrollOffset),ui_dpi::Scale(w),ui_dpi::Scale(h),TRUE);
}
int TextWidth(const wchar_t* value) {
    HDC dc=GetDC(window); HGDIOBJ previous=SelectObject(dc,font); SIZE size={};
    GetTextExtentPoint32W(dc,value,static_cast<int>(lstrlenW(value)),&size);
    SelectObject(dc,previous); ReleaseDC(window,dc);
    return ui_dpi::Unscale(size.cx);
}
void Layout() {
    if(layingOut) return;
    layingOut=true;
    RECT rc; GetClientRect(window,&rc);
    int w=ui_dpi::Unscale(rc.right), h=ui_dpi::Unscale(rc.bottom);
    virtualHeight=(std::max)(685,h);
    scrollOffset=(std::min)(scrollOffset,virtualHeight-h);
    SCROLLINFO scrolling={sizeof(scrolling),SIF_RANGE|SIF_PAGE|SIF_POS};
    scrolling.nMax=virtualHeight-1; scrolling.nPage=h; scrolling.nPos=scrollOffset;
    SetScrollInfo(window,SB_VERT,&scrolling,TRUE);
    GetClientRect(window,&rc);w=ui_dpi::Unscale(rc.right);
    h=virtualHeight;
    int regionWidth=TextWidth(T(TxtCaptureRegionCommand))+46;
    int fullWidth=TextWidth(T(TxtCaptureFullscreenCommand))+46;
    Position(Region,48,144,regionWidth,36); Position(Fullscreen,56+regionWidth,144,fullWidth,36);
    int clearWidth=(std::max)(40,TextWidth(T(TxtClear))+20), clearLeft=w-44-clearWidth;
    Position(RegionKey,clearLeft-196,260,186,32); Position(ClearRegion,clearLeft,260,clearWidth,32);
    Position(FullscreenKey,clearLeft-196,314,186,32); Position(ClearFullscreen,clearLeft,314,clearWidth,32);
    Position(Language,w-216,440,168,280);
    Position(Copy,36,482,w-72,44); Position(Editor,36,530,w-72,44);
    Position(Startup,36,578,w-72,44);
    int applyWidth=(std::max)(88,TextWidth(T(TxtApply))+24);
    int cancelWidth=(std::max)(88,TextWidth(T(TxtCancel))+24);
    int confirmWidth=(std::max)(88,TextWidth(T(TxtConfirm))+24);
    Position(Cancel,w-28-cancelWidth,h-49,cancelWidth,34);
    Position(Apply,w-36-cancelWidth-applyWidth,h-49,applyWidth,34);
    Position(Confirm,w-44-cancelWidth-applyWidth-confirmWidth,h-49,confirmWidth,34);
    InvalidateRect(window,nullptr,FALSE);
    layingOut=false;
}
HFONT CreateUiFont(int points,int weight) {
    const wchar_t* face=L"Segoe UI Variable Text";
    switch(language) {
    case LangChinese: face=L"Microsoft YaHei UI"; break;
    case LangChineseTraditional: face=L"Microsoft JhengHei UI"; break;
    case LangKorean: face=L"Malgun Gothic"; break;
    case LangJapanese: face=L"Yu Gothic UI"; break;
    default: break;
    }
    HFONT result=CreateFontW(ui_dpi::FontHeightForPointSize(points),0,0,0,weight,FALSE,FALSE,FALSE,
        DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_NATURAL_QUALITY,DEFAULT_PITCH|FF_DONTCARE,face);
    if(!result) result=CreateFontW(ui_dpi::FontHeightForPointSize(points),0,0,0,weight,FALSE,FALSE,FALSE,
        DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_NATURAL_QUALITY,DEFAULT_PITCH|FF_DONTCARE,L"Segoe UI");
    return result;
}
void RebuildFonts() {
    if(font) DeleteObject(font);
    if(heading) DeleteObject(heading);
    if(labelFont) DeleteObject(labelFont);
    if(smallFont) DeleteObject(smallFont);
    font=CreateUiFont(10,FW_NORMAL);
    heading=CreateUiFont(20,FW_SEMIBOLD);
    labelFont=CreateUiFont(11,FW_SEMIBOLD);
    smallFont=CreateUiFont(9,FW_NORMAL);
    for(HWND control: controls) if(control) SendMessageW(control,WM_SETFONT,reinterpret_cast<WPARAM>(font),TRUE);
    if(controls[Language]) {
        SendMessageW(controls[Language],CB_SETITEMHEIGHT,static_cast<WPARAM>(-1),ui_dpi::Scale(28));
        SendMessageW(controls[Language],CB_SETITEMHEIGHT,0,ui_dpi::Scale(30));
    }
}
void CreateControl(int id, const wchar_t* cls, DWORD style) {
    controls[id]=CreateWindowExW(0,cls,L"",WS_CHILD|WS_VISIBLE|WS_TABSTOP|style,0,0,0,0,window,reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),GetModuleHandleW(nullptr),nullptr);
}
Gdiplus::Color Color(COLORREF value) {
    return Gdiplus::Color(255,GetRValue(value),GetGValue(value),GetBValue(value));
}
COLORREF Mix(COLORREF a, COLORREF b, int percent) {
    return RGB((GetRValue(a)*(100-percent)+GetRValue(b)*percent)/100,
               (GetGValue(a)*(100-percent)+GetGValue(b)*percent)/100,
               (GetBValue(a)*(100-percent)+GetBValue(b)*percent)/100);
}
void Surface(HDC dc, RECT r, int radius, COLORREF fill, COLORREF border) {
    Gdiplus::Graphics g(dc); g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    Gdiplus::REAL x=static_cast<Gdiplus::REAL>(r.left)+0.5f, y=static_cast<Gdiplus::REAL>(r.top)+0.5f;
    Gdiplus::REAL w=static_cast<Gdiplus::REAL>(r.right-r.left)-1, h=static_cast<Gdiplus::REAL>(r.bottom-r.top)-1;
    Gdiplus::REAL d=static_cast<Gdiplus::REAL>(ui_dpi::Scale(radius)*2);
    d=(std::min)(d,(std::min)(w,h));
    Gdiplus::GraphicsPath path;
    path.AddArc(x,y,d,d,180,90); path.AddArc(x+w-d,y,d,d,270,90);
    path.AddArc(x+w-d,y+h-d,d,d,0,90); path.AddArc(x,y+h-d,d,d,90,90); path.CloseFigure();
    Gdiplus::SolidBrush brush(Color(fill)); Gdiplus::Pen pen(Color(border),1.0f);
    g.FillPath(&brush,&path); g.DrawPath(&pen,&path);
}
enum Glyph { RegionGlyph, FullscreenGlyph, ExitGlyph, ChevronGlyph, LanguageGlyph, CopyGlyph, EditorGlyph, StartupGlyph };
void Icon(HDC dc, Glyph glyph, int x, int y, int size, COLORREF color, bool up=false) {
    Gdiplus::Graphics g(dc); g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    g.TranslateTransform(static_cast<float>(x),static_cast<float>(y));
    float unit=static_cast<float>(size)/24.0f; g.ScaleTransform(unit,unit);
    Gdiplus::Pen pen(Color(color),1.7f);
    pen.SetStartCap(Gdiplus::LineCapRound); pen.SetEndCap(Gdiplus::LineCapRound); pen.SetLineJoin(Gdiplus::LineJoinRound);
    auto line=[&](float x1,float y1,float x2,float y2) { g.DrawLine(&pen,x1,y1,x2,y2); };
    if(glyph==RegionGlyph) {
        line(4,9,4,4); line(4,4,9,4); line(15,4,20,4); line(20,4,20,9);
        line(20,15,20,20); line(20,20,15,20); line(9,20,4,20); line(4,20,4,15);
        line(9,12,15,12); line(12,9,12,15);
    } else if(glyph==FullscreenGlyph) {
        g.DrawRectangle(&pen,3.0f,4.0f,18.0f,13.0f); line(8,21,16,21); line(12,17,12,21);
    } else if(glyph==ExitGlyph) {
        line(10,4,5,4); line(5,4,5,20); line(5,20,10,20);
        line(10,12,21,12); line(17,8,21,12); line(21,12,17,16);
    } else if(glyph==LanguageGlyph) {
        line(3,5,15,5); line(9,3,9,5); line(6,7,12,14); line(12,7,5,16);
        line(12,21,17,9); line(17,9,22,21); line(14,17,20,17);
    } else if(glyph==CopyGlyph) {
        g.DrawRectangle(&pen,7.0f,7.0f,13.0f,14.0f);
        line(16,7,16,3); line(16,3,3,3); line(3,3,3,17); line(3,17,7,17);
    } else if(glyph==StartupGlyph) {
        line(12,3,12,12); g.DrawArc(&pen,4.0f,4.0f,16.0f,16.0f,-50.0f,280.0f);
    } else if(glyph==EditorGlyph) {
        g.DrawRectangle(&pen,3.0f,4.0f,18.0f,16.0f); line(3,9,21,9);
        line(8,14,16,14); line(13,11,16,14); line(16,14,13,17);
    } else {
        line(7,up?14:10,12,up?9:15); line(12,up?9:15,17,up?14:10);
    }
}
void TextIn(HDC dc, const wchar_t* value, RECT r, HFONT face, COLORREF color, UINT flags) {
    SelectObject(dc,face); SetBkMode(dc,TRANSPARENT); SetTextColor(dc,color);
    DrawTextW(dc,value,-1,&r,flags|DT_NOPREFIX);
}
void WrappedText(HDC dc, const wchar_t* value, RECT r, HFONT face, COLORREF color, UINT align=DT_LEFT) {
    SelectObject(dc,face);
    RECT measured=r;
    DrawTextW(dc,value,-1,&measured,DT_CALCRECT|DT_WORDBREAK|DT_NOPREFIX|align);
    int offset=(std::max)(0,static_cast<int>(((r.bottom-r.top)-(measured.bottom-measured.top))/2));
    r.top+=offset;
    TextIn(dc,value,r,face,color,DT_WORDBREAK|align);
}
void FocusRing(HDC dc, RECT r, int radius=6, COLORREF color=CLR_INVALID) {
    InflateRect(&r,-ui_dpi::Scale(3),-ui_dpi::Scale(3));
    Gdiplus::Graphics g(dc); g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    float x=static_cast<float>(r.left)+0.5f, y=static_cast<float>(r.top)+0.5f;
    float w=static_cast<float>(r.right-r.left)-1.0f, h=static_cast<float>(r.bottom-r.top)-1.0f;
    float d=static_cast<float>(ui_dpi::Scale((std::max)(1,radius-3))*2);
    d=(std::min)(d,(std::min)(w,h));
    Gdiplus::GraphicsPath path;
    path.AddArc(x,y,d,d,180,90); path.AddArc(x+w-d,y,d,d,270,90);
    path.AddArc(x+w-d,y+h-d,d,d,0,90); path.AddArc(x,y+h-d,d,d,90,90); path.CloseFigure();
    Gdiplus::Pen pen(Color(color==CLR_INVALID?(theme.highContrast?theme.text:theme.primaryBorderHover):color),
        theme.highContrast?2.0f:1.0f);
    g.DrawPath(&pen,&path);
}
void ShortcutCaps(HDC dc, const wchar_t* value, RECT r) {
    std::vector<std::wstring> keys;
    std::vector<int> widths;
    std::wstring shortcut=value;
    SelectObject(dc,smallFont);
    int total=0;
    for(size_t start=0;;) {
        size_t end=shortcut.find(L" + ",start);
        std::wstring key=shortcut.substr(start,end==std::wstring::npos?end:end-start);
        SIZE extent={}; GetTextExtentPoint32W(dc,key.c_str(),static_cast<int>(key.size()),&extent);
        int width=(std::max)(ui_dpi::Scale(22),static_cast<int>(extent.cx)+ui_dpi::Scale(10));
        keys.push_back(key); widths.push_back(width); total+=width;
        if(end==std::wstring::npos) break;
        total+=ui_dpi::Scale(12); start=end+3;
    }
    if(total>r.right-r.left-ui_dpi::Scale(12)) {
        InflateRect(&r,-ui_dpi::Scale(8),0); WrappedText(dc,value,r,smallFont,theme.text,DT_CENTER); return;
    }
    int left=r.left+(r.right-r.left-total)/2;
    int top=r.top+(r.bottom-r.top-ui_dpi::Scale(22))/2;
    for(size_t i=0;i<keys.size();++i) {
        RECT cap={left,top,left+widths[i],top+ui_dpi::Scale(22)};
        Surface(dc,cap,3,theme.control,theme.controlBorder);
        TextIn(dc,keys[i].c_str(),cap,smallFont,theme.text,DT_CENTER|DT_VCENTER|DT_SINGLELINE);
        left=cap.right;
        if(i+1<keys.size()) {
            RECT plus={left,top,left+ui_dpi::Scale(12),cap.bottom};
            TextIn(dc,L"+",plus,smallFont,theme.mutedText,DT_CENTER|DT_VCENTER|DT_SINGLELINE);
            left=plus.right;
        }
    }
}
void DrawButton(const DRAWITEMSTRUCT* item) {
    int saved=SaveDC(item->hDC), id=static_cast<int>(item->CtlID);
    bool primary=id==Confirm || id==Region;
    bool tertiary=id==ClearRegion || id==ClearFullscreen;
    bool capture=id==Region || id==Fullscreen;
    bool key=id==RegionKey || id==FullscreenKey;
    bool down=(item->itemState&ODS_SELECTED)!=0, hot=hovered[id];
    bool disabled=(item->itemState&ODS_DISABLED)!=0;
    RECT r=item->rcItem;
    bool inCard=capture || key || id==ClearRegion || id==ClearFullscreen;
    bool inFooter=id==Confirm || id==Cancel || id==Apply;
    HBRUSH base=CreateSolidBrush(inCard?theme.card:inFooter?theme.footer:theme.window);
    FillRect(item->hDC,&r,base); DeleteObject(base);
    COLORREF fill=primary?theme.primary:theme.control;
    COLORREF border=primary?theme.primary:theme.controlBorder;
    COLORREF text=primary?theme.primaryText:theme.text;
    if(capture && !primary) fill=theme.card;
    if(tertiary) { fill=inCard?theme.card:inFooter?theme.footer:theme.window; border=fill; text=theme.mutedText; }
    if(key) { fill=theme.dark&&!theme.highContrast?theme.window:theme.elevated; border=theme.controlBorder; }
    if(recording==id) { fill=theme.highContrast?theme.card:Mix(theme.card,theme.primary,12); border=theme.primary; text=theme.text; }
    if(hot) { fill=primary?theme.primaryHover:theme.controlHover; border=primary?theme.primaryBorderHover:theme.controlBorderHover; if(tertiary) text=theme.text; }
    if(down) { fill=theme.highContrast?fill:Mix(fill,theme.dark?RGB(0,0,0):theme.text,12); border=primary?theme.primary:theme.controlBorderHover; }
    if(disabled) { fill=theme.card; border=theme.cardBorder; text=theme.disabledText; }
    Surface(item->hDC,r,key?6:inFooter?17:18,fill,border);
    wchar_t value[256]={}; GetWindowTextW(item->hwndItem,value,256);
    RECT textRect=r;
    if(capture) {
        Icon(item->hDC,id==Region?RegionGlyph:FullscreenGlyph,r.left+ui_dpi::Scale(12),
             r.top+(r.bottom-r.top-ui_dpi::Scale(17))/2,ui_dpi::Scale(17),text);
        textRect.left+=ui_dpi::Scale(36); textRect.right-=ui_dpi::Scale(8);
        TextIn(item->hDC,value,textRect,font,text,DT_LEFT|DT_VCENTER|DT_SINGLELINE);
    } else {
        InflateRect(&textRect,-ui_dpi::Scale(8),0);
        if(key && recording!=id && (id==RegionKey?draft.screenshotHotkeyVk:draft.fullscreenHotkeyVk)!=0)
            ShortcutCaps(item->hDC,value,r);
        else if(key) WrappedText(item->hDC,value,textRect,smallFont,text,DT_CENTER);
        else TextIn(item->hDC,value,textRect,font,text,DT_CENTER|DT_VCENTER|DT_SINGLELINE);
    }
    if(item->itemState&ODS_FOCUS) FocusRing(item->hDC,r,key?6:inFooter?17:18,primary?theme.primaryText:CLR_INVALID);
    RestoreDC(item->hDC,saved);
}
void PaintButton(const DRAWITEMSTRUCT* item) {
    // Native owner-draw/PrintWindow DCs can carry a nontrivial inherited clip.
    // Draw text and vector surfaces together in a fresh local DC before copying.
    int width=item->rcItem.right-item->rcItem.left, height=item->rcItem.bottom-item->rcItem.top;
    if(width<=0 || height<=0) return;
    HDC memory=CreateCompatibleDC(item->hDC);
    HBITMAP bitmap=CreateCompatibleBitmap(item->hDC,width,height);
    if(!memory || !bitmap) {
        if(bitmap) DeleteObject(bitmap);
        if(memory) DeleteDC(memory);
        DrawButton(item); return;
    }
    HGDIOBJ previous=SelectObject(memory,bitmap);
    DRAWITEMSTRUCT buffered=*item; buffered.hDC=memory; buffered.rcItem={0,0,width,height};
    DrawButton(&buffered);
    BitBlt(item->hDC,item->rcItem.left,item->rcItem.top,width,height,memory,0,0,SRCCOPY);
    SelectObject(memory,previous); DeleteObject(bitmap); DeleteDC(memory);
}
void PaintToggle(HWND control, HDC dc) {
    int saved=SaveDC(dc), id=GetDlgCtrlID(control);
    RECT r; GetClientRect(control,&r); FillRect(dc,&r,card);
    bool checked=SendMessageW(control,BM_GETCHECK,0,0)==BST_CHECKED;
    bool down=(SendMessageW(control,BM_GETSTATE,0,0)&BST_PUSHED)!=0;
    bool enabled=IsWindowEnabled(control)!=FALSE;
    if(hovered[id] || down) Surface(dc,r,6,theme.cardHover,theme.cardHover);
    RECT track={r.right-ui_dpi::Scale(48),(r.bottom-ui_dpi::Scale(20))/2,
                r.right-ui_dpi::Scale(8),(r.bottom+ui_dpi::Scale(20))/2};
    COLORREF fill=checked?theme.primary:(hovered[id]?theme.trackHover:theme.track);
    if(!enabled) fill=theme.control;
    if(down) fill=Mix(fill,theme.text,12);
    Surface(dc,track,11,fill,checked?fill:theme.controlBorderHover);
    int diameter=ui_dpi::Scale(12), inset=ui_dpi::Scale(4);
    int left=checked?track.right-inset-diameter:track.left+inset;
    {
        // Finish GDI+ work before touching this HDC through GDI again.
        Gdiplus::Graphics g(dc); g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        Gdiplus::SolidBrush knob(Color(enabled?(checked?theme.primaryText:theme.highContrast?theme.knob:theme.mutedText):theme.disabledText));
        g.FillEllipse(&knob,left,track.top+inset,diameter,diameter);
    }
    Icon(dc,id==Copy?CopyGlyph:id==Startup?StartupGlyph:EditorGlyph,ui_dpi::Scale(10),(r.bottom-ui_dpi::Scale(20))/2,ui_dpi::Scale(20),theme.text);
    RECT text=r; text.left+=ui_dpi::Scale(42); text.right-=ui_dpi::Scale(100);
    wchar_t value[256]={}; GetWindowTextW(control,value,256);
    WrappedText(dc,value,text,font,enabled?theme.text:theme.disabledText);
    RECT state=r; state.left=track.left-ui_dpi::Scale(44); state.right=track.left-ui_dpi::Scale(8);
    TextIn(dc,T(checked?TxtSwitchOn:TxtSwitchOff),state,smallFont,theme.mutedText,DT_RIGHT|DT_VCENTER|DT_SINGLELINE);
    if(GetFocus()==control) FocusRing(dc,r);
    RestoreDC(dc,saved);
}
void PaintCombo(HWND control, HDC dc) {
    int saved=SaveDC(dc); RECT r; GetClientRect(control,&r); FillRect(dc,&r,card);
    bool active=GetFocus()==control || SendMessageW(control,CB_GETDROPPEDSTATE,0,0);
    COLORREF border=active?theme.primary:(hovered[Language]?theme.controlBorderHover:theme.controlBorder);
    Surface(dc,r,16,hovered[Language]?theme.controlHover:theme.control,border);
    wchar_t value[160]={};
    int selected=static_cast<int>(SendMessageW(control,CB_GETCURSEL,0,0));
    if(selected!=CB_ERR) SendMessageW(control,CB_GETLBTEXT,selected,reinterpret_cast<LPARAM>(value));
    RECT text=r; text.left+=ui_dpi::Scale(12); text.right-=ui_dpi::Scale(32);
    TextIn(dc,value,text,font,IsWindowEnabled(control)?theme.text:theme.disabledText,DT_LEFT|DT_VCENTER|DT_SINGLELINE);
    Icon(dc,ChevronGlyph,r.right-ui_dpi::Scale(27),(r.bottom-ui_dpi::Scale(18))/2,ui_dpi::Scale(18),theme.mutedText,
         SendMessageW(control,CB_GETDROPPEDSTATE,0,0)!=0);
    if(active) FocusRing(dc,r,16);
    RestoreDC(dc,saved);
}
LRESULT CALLBACK ControlProc(HWND control, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR, DWORD_PTR) {
    int id=GetDlgCtrlID(control);
    if(msg==WM_SETFOCUS && window) {
        RECT child={},client={};GetWindowRect(control,&child);
        MapWindowPoints(nullptr,window,reinterpret_cast<POINT*>(&child),2);GetClientRect(window,&client);
        if(child.top<0 || child.bottom>client.bottom) {
            scrollOffset+=ui_dpi::Unscale(child.top<0?child.top:child.bottom-client.bottom);
            scrollOffset=(std::max)(0,scrollOffset);Layout();
        }
    }
    bool command=(GetWindowLongPtrW(control,GWL_STYLE)&BS_TYPEMASK)==BS_OWNERDRAW;
    // BS_OWNERDRAW reports only DLGC_BUTTON, not a native pushbutton Enter role.
    // Let just the focused command own Enter, keeping dialog/combo routing intact.
    if(command && msg==WM_GETDLGCODE && wp==VK_RETURN)
        return DefSubclassProc(control,msg,wp,lp)|DLGC_WANTMESSAGE;
    if(command && msg==WM_KEYDOWN && wp==VK_RETURN) {
        SendMessageW(control,BM_CLICK,0,0); return 0;
    }
    bool custom=id==Copy || id==Editor || id==Startup || id==Language;
    if(custom && (msg==WM_PAINT || msg==WM_PRINTCLIENT || (msg==WM_PRINT && (lp&PRF_CLIENT)))) {
        PAINTSTRUCT ps={};
        HDC dc=msg==WM_PAINT?BeginPaint(control,&ps):reinterpret_cast<HDC>(wp);
        if(id==Language) PaintCombo(control,dc); else PaintToggle(control,dc);
        if(msg==WM_PAINT) EndPaint(control,&ps);
        return 0;
    }
    if(custom && msg==WM_ERASEBKGND) return 1;
    if(msg==WM_MOUSEMOVE && !hovered[id]) {
        hovered[id]=true; TRACKMOUSEEVENT track={sizeof(track),TME_LEAVE,control,0}; TrackMouseEvent(&track);
        InvalidateRect(control,nullptr,FALSE);
    }
    if(msg==WM_MOUSELEAVE) { hovered[id]=false; InvalidateRect(control,nullptr,FALSE); }
    LRESULT result=DefSubclassProc(control,msg,wp,lp);
    if(msg==WM_SETFOCUS || msg==WM_KILLFOCUS || msg==WM_ENABLE || msg==BM_SETCHECK ||
       msg==WM_LBUTTONDOWN || msg==WM_LBUTTONUP || msg==WM_KEYDOWN || msg==WM_KEYUP ||
       msg==WM_UPDATEUISTATE || msg==CB_SETCURSEL) InvalidateRect(control,nullptr,FALSE);
    return result;
}
void ThemeControls() {
    // The native dropdown list/scrollbar still belongs to COMBOBOX; only its visuals change.
    HMODULE library=LoadLibraryW(L"uxtheme.dll");
    if(library) {
        using ThemeFn=HRESULT(WINAPI*)(HWND,LPCWSTR,LPCWSTR);
        auto setTheme=reinterpret_cast<ThemeFn>(GetProcAddress(library,"SetWindowTheme"));
        if(setTheme) setTheme(controls[Language],theme.dark?L"DarkMode_Explorer":L"Explorer",nullptr);
        FreeLibrary(library);
    }
    COMBOBOXINFO info={}; info.cbSize=sizeof(info);
    if(GetComboBoxInfo(controls[Language],&info) && info.hwndList) InvalidateRect(info.hwndList,nullptr,TRUE);
    for(HWND control:controls) if(control) InvalidateRect(control,nullptr,FALSE);
}
void DrawTextAt(HDC dc, TextId id, int x,int y,int w,int h, HFONT face, COLORREF color, UINT flags=DT_LEFT|DT_VCENTER|DT_SINGLELINE) {
    TextIn(dc,T(id),ui_dpi::Box(x,y,w,h),face,color,flags);
}
void Paint(HWND hwnd) {
    PAINTSTRUCT ps; HDC target=BeginPaint(hwnd,&ps);
    RECT rc; GetClientRect(hwnd,&rc);
    HDC dc=CreateCompatibleDC(target); HBITMAP bitmap=CreateCompatibleBitmap(target,rc.right,rc.bottom);
    HGDIOBJ oldBitmap=SelectObject(dc,bitmap); int saved=SaveDC(dc);
    FillRect(dc,&rc,background); SetBkMode(dc,TRANSPARENT);
    SetViewportOrgEx(dc,0,-ui_dpi::Scale(scrollOffset),nullptr);
    int w=ui_dpi::Unscale(rc.right);
    HICON mark=static_cast<HICON>(LoadImageW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(1),IMAGE_ICON,
        ui_dpi::Scale(40),ui_dpi::Scale(40),LR_DEFAULTCOLOR|LR_SHARED));
    if(mark) DrawIconEx(dc,ui_dpi::Scale(28),ui_dpi::Scale(22),mark,ui_dpi::Scale(40),ui_dpi::Scale(40),0,nullptr,DI_NORMAL);
    DrawTextAt(dc,TxtPanelHeading,80,10,w-108,42,heading,theme.titleText);
    DrawTextAt(dc,TxtSettingsSubtitle,80,54,w-108,22,smallFont,theme.mutedText);
    Surface(dc,ui_dpi::Box(28,92,w-56,104),8,theme.card,theme.cardBorder);
    DrawTextAt(dc,TxtCaptureHeading,48,106,w-96,24,labelFont,theme.titleText);
    Surface(dc,ui_dpi::Box(28,208,w-56,178),8,theme.card,theme.cardBorder);
    DrawTextAt(dc,TxtHotkeyGroup,48,222,w-96,24,labelFont,theme.titleText);
    int labelWidth=w-336-(std::max)(40,TextWidth(T(TxtClear))+20);
    Icon(dc,RegionGlyph,ui_dpi::Scale(46),ui_dpi::Scale(266),ui_dpi::Scale(20),theme.text);
    Icon(dc,FullscreenGlyph,ui_dpi::Scale(46),ui_dpi::Scale(320),ui_dpi::Scale(20),theme.text);
    RECT regionLabel=ui_dpi::Box(78,255,labelWidth,42), fullLabel=ui_dpi::Box(78,309,labelWidth,42);
    WrappedText(dc,T(TxtHotkeyScreenshot),regionLabel,font,theme.text);
    WrappedText(dc,T(TxtHotkeyFullscreen),fullLabel,font,theme.text);
    DrawTextAt(dc,TxtShortcutHint,48,356,w-96,26,smallFont,theme.mutedText,DT_LEFT|DT_WORDBREAK);
    Surface(dc,ui_dpi::Box(28,398,w-56,238),8,theme.card,theme.cardBorder);
    DrawTextAt(dc,TxtGeneralGroup,48,412,w-96,24,labelFont,theme.titleText);
    Icon(dc,LanguageGlyph,ui_dpi::Scale(46),ui_dpi::Scale(446),ui_dpi::Scale(20),theme.text);
    DrawTextAt(dc,TxtLanguage,78,440,w-314,32,font,theme.text);
    RestoreDC(dc,saved);
    BitBlt(target,0,0,rc.right,rc.bottom,dc,0,0,SRCCOPY);
    SelectObject(dc,oldBitmap); DeleteObject(bitmap); DeleteDC(dc); EndPaint(hwnd,&ps);
}
LRESULT CALLBACK Proc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp) {
    switch(msg) {
    case WM_CREATE:
        window=hwnd; ui_dpi::RefreshForWindow(hwnd); theme=ui_theme::BuildTheme();
        { Gdiplus::GdiplusStartupInput graphicsInput; Gdiplus::GdiplusStartup(&graphicsToken,&graphicsInput,nullptr); }
        background=CreateSolidBrush(theme.window); card=CreateSolidBrush(theme.card);
        ui_window::ApplyModernFrame(hwnd,theme.dark,theme.window,theme.text);
        // Creation order matches A's visual reading order and native dialog Tab order.
        for(int id : {Region,Fullscreen,RegionKey,ClearRegion,FullscreenKey,ClearFullscreen}) CreateControl(id,L"BUTTON",BS_OWNERDRAW);
        CreateControl(Language,L"COMBOBOX",CBS_DROPDOWNLIST|CBS_OWNERDRAWFIXED|CBS_HASSTRINGS|WS_VSCROLL);
        CreateControl(Copy,L"BUTTON",BS_AUTOCHECKBOX|BS_MULTILINE);
        CreateControl(Editor,L"BUTTON",BS_AUTOCHECKBOX|BS_MULTILINE);
        CreateControl(Startup,L"BUTTON",BS_AUTOCHECKBOX|BS_MULTILINE);
        for(int id : {Confirm,Apply,Cancel}) CreateControl(id,L"BUTTON",BS_OWNERDRAW);
        for(HWND control:controls) if(control) SetWindowSubclass(control,ControlProc,1,0);
        RebuildFonts(); ThemeControls(); return 0;
    case WM_SIZE: Layout(); return 0;
    case WM_VSCROLL: {
        RECT rc={};GetClientRect(hwnd,&rc);
        int page=ui_dpi::Unscale(rc.bottom);
        SCROLLINFO scrolling={sizeof(scrolling),SIF_TRACKPOS};GetScrollInfo(hwnd,SB_VERT,&scrolling);
        switch(LOWORD(wp)) {
        case SB_TOP:scrollOffset=0;break;
        case SB_BOTTOM:scrollOffset=virtualHeight-page;break;
        case SB_LINEUP:scrollOffset-=24;break;case SB_LINEDOWN:scrollOffset+=24;break;
        case SB_PAGEUP:scrollOffset-=page;break;case SB_PAGEDOWN:scrollOffset+=page;break;
        case SB_THUMBTRACK:case SB_THUMBPOSITION:scrollOffset=scrolling.nTrackPos;break;
        }
        scrollOffset=(std::max)(0,(std::min)(scrollOffset,virtualHeight-page));Layout();return 0;
    }
    case WM_MOUSEWHEEL:
        if(virtualHeight>694 || GetScrollPos(hwnd,SB_VERT) || GetWindowLongPtrW(hwnd,GWL_STYLE)&WS_VSCROLL) {
            scrollOffset=(std::max)(0,scrollOffset-GET_WHEEL_DELTA_WPARAM(wp)/WHEEL_DELTA*72);Layout();return 0;
        }
        break;
    case WM_PAINT: Paint(hwnd); return 0;
    case WM_DRAWITEM:
        if(reinterpret_cast<DRAWITEMSTRUCT*>(lp)->CtlType==ODT_BUTTON) {
            PaintButton(reinterpret_cast<DRAWITEMSTRUCT*>(lp)); return TRUE;
        }
        if(reinterpret_cast<DRAWITEMSTRUCT*>(lp)->CtlType==ODT_COMBOBOX) {
            auto item=reinterpret_cast<DRAWITEMSTRUCT*>(lp); int saved=SaveDC(item->hDC);
            bool selected=(item->itemState&ODS_SELECTED)!=0;
            HBRUSH brush=CreateSolidBrush(selected?theme.primary:theme.control);
            FillRect(item->hDC,&item->rcItem,brush); DeleteObject(brush);
            wchar_t value[160]={};
            if(item->itemID!=static_cast<UINT>(-1)) SendMessageW(item->hwndItem,CB_GETLBTEXT,item->itemID,reinterpret_cast<LPARAM>(value));
            RECT text=item->rcItem; text.left+=ui_dpi::Scale(12); text.right-=ui_dpi::Scale(8);
            TextIn(item->hDC,value,text,font,selected?theme.primaryText:theme.text,DT_LEFT|DT_VCENTER|DT_SINGLELINE);
            if(item->itemState&ODS_FOCUS) FocusRing(item->hDC,item->rcItem,6,selected?theme.primaryText:CLR_INVALID);
            RestoreDC(item->hDC,saved); return TRUE;
        }
        break;
    case WM_MEASUREITEM:
        if(reinterpret_cast<MEASUREITEMSTRUCT*>(lp)->CtlType==ODT_COMBOBOX) {
            reinterpret_cast<MEASUREITEMSTRUCT*>(lp)->itemHeight=ui_dpi::Scale(30); return TRUE;
        }
        break;
    case WM_CTLCOLORLISTBOX:
        SetTextColor(reinterpret_cast<HDC>(wp),theme.text); SetBkColor(reinterpret_cast<HDC>(wp),theme.control);
        return reinterpret_cast<LRESULT>(card);
    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLORBTN:
        SetTextColor(reinterpret_cast<HDC>(wp),theme.text); SetBkColor(reinterpret_cast<HDC>(wp),theme.card);
        return reinterpret_cast<LRESULT>(card);
    case WM_ERASEBKGND: return 1;
    case WM_GETMINMAXINFO: {
        auto info=reinterpret_cast<MINMAXINFO*>(lp);
        info->ptMinTrackSize.x=ui_dpi::Scale(580); info->ptMinTrackSize.y=ui_dpi::Scale(400); return 0;
    }
    case WM_DPICHANGED: {
        ui_dpi::Set(LOWORD(wp),HIWORD(wp)); auto r=reinterpret_cast<RECT*>(lp);
        SetWindowPos(hwnd,nullptr,r->left,r->top,r->right-r->left,r->bottom-r->top,SWP_NOZORDER|SWP_NOACTIVATE);
        RefreshIcons(hwnd); RebuildFonts(); Layout(); return 0;
    }
    case WM_THEMECHANGED:
    case WM_SETTINGCHANGE:
        theme=ui_theme::BuildTheme(); DeleteObject(background); DeleteObject(card);
        background=CreateSolidBrush(theme.window); card=CreateSolidBrush(theme.card);
        ui_window::ApplyModernFrame(hwnd,theme.dark,theme.window,theme.text); ThemeControls(); InvalidateRect(hwnd,nullptr,FALSE); return 0;
    case WM_ACTIVATE:
        if(LOWORD(wp)==WA_INACTIVE) { StopRecording(); Refresh(); }
        return 0;
    case WM_KILLFOCUS:
        if(recording) { StopRecording(); Refresh(); } return 0;
    case WM_SYSKEYDOWN:
    case WM_KEYDOWN:
        if(recording) {
            UINT vk=static_cast<UINT>(wp);
            if(vk==VK_ESCAPE) { StopRecording(); Refresh(); return 0; }
            if(vk==VK_CONTROL||vk==VK_SHIFT||vk==VK_MENU||vk==VK_LWIN||vk==VK_RWIN) return 0;
            UINT mod=0;
            if(GetKeyState(VK_CONTROL)&0x8000) mod|=MOD_CONTROL;
            if(GetKeyState(VK_SHIFT)&0x8000) mod|=MOD_SHIFT;
            if(GetKeyState(VK_MENU)&0x8000) mod|=MOD_ALT;
            if((GetKeyState(VK_LWIN)|GetKeyState(VK_RWIN))&0x8000) mod|=MOD_WIN;
            if(vk==VK_DELETE||vk==VK_BACK) { mod=0; vk=0; }
            else if(!mod) return 0;
            if(recording==RegionKey) { draft.screenshotHotkeyMod=mod; draft.screenshotHotkeyVk=vk; }
            else { draft.fullscreenHotkeyMod=mod; draft.fullscreenHotkeyVk=vk; }
            StopRecording(); Refresh(); SetFocus(controls[Apply]); return 0;
        }
        if(wp==VK_ESCAPE) { draft=committed; HideSettingsWindow(); return 0; }
        break;
    case WM_COMMAND: {
        int id=LOWORD(wp);
        // Retired command IDs must not reach generic draft/recording handling.
        if(id==103 || id==113) return 0;
        if(id==IDOK) {
            if(recording || SendMessageW(controls[Language],CB_GETDROPPEDSTATE,0,0)) return 0;
            id=Confirm;
        }
        // IsDialogMessage translates Escape into the standard dialog command.
        // During recording it is bypassed, so Escape still only stops recording.
        if(id==IDCANCEL) {
            StopRecording(); draft=committed; HideSettingsWindow(); return 0;
        }
        if(id==Language && HIWORD(wp)==CBN_SELCHANGE) {
            int row=static_cast<int>(SendMessageW(controls[Language],CB_GETCURSEL,0,0));
            draft.language=static_cast<int>(SendMessageW(controls[Language],CB_GETITEMDATA,row,0)); Refresh(); Layout(); return 0;
        }
        if(id==Language && (HIWORD(wp)==CBN_DROPDOWN || HIWORD(wp)==CBN_CLOSEUP)) {
            InvalidateRect(controls[Language],nullptr,FALSE); return 0;
        }
        if(HIWORD(wp)!=BN_CLICKED) break;
        if(id==RegionKey||id==FullscreenKey) {
            StopRecording(); recording=id; SetFocus(hwnd);
            if(actions.recordingChanged) actions.recordingChanged(true);
            Refresh(); return 0;
        }
        StopRecording();
        if(id==ClearRegion) { draft.screenshotHotkeyMod=0; draft.screenshotHotkeyVk=0; }
        else if(id==ClearFullscreen) { draft.fullscreenHotkeyMod=0; draft.fullscreenHotkeyVk=0; }
        else if(id==Copy) draft.copyToClipboard=SendMessageW(controls[Copy],BM_GETCHECK,0,0)==BST_CHECKED;
        else if(id==Editor) draft.openEditor=SendMessageW(controls[Editor],BM_GETCHECK,0,0)==BST_CHECKED;
        else if(id==Startup) draft.startupEnabled=SendMessageW(controls[Startup],BM_GETCHECK,0,0)==BST_CHECKED;
        else if(id==Apply || id==Confirm) {
            std::wstring error;
            if(actions.apply && actions.apply(draft,&error)) {
                committed=draft;
                if(id==Confirm) HideSettingsWindow();
            }
            else MessageBoxW(hwnd,error.empty()?T(TxtApplyError):error.c_str(),T(TxtSettingsTitle),MB_OK|MB_ICONWARNING);
        } else if(id==Cancel) { draft=committed; HideSettingsWindow(); }
        else if(id==Region && actions.captureRegion) actions.captureRegion();
        else if(id==Fullscreen && actions.captureFullscreen) actions.captureFullscreen();
        if(window) Refresh();
        return 0;
    }
    case WM_CLOSE: draft=committed; HideSettingsWindow(); return 0;
    case WM_DESTROY:
        StopRecording(); DeleteObject(font); DeleteObject(heading); DeleteObject(labelFont); DeleteObject(smallFont); DeleteObject(background); DeleteObject(card);
        font=heading=labelFont=smallFont=nullptr; background=card=nullptr; window=nullptr;
        if(graphicsToken) Gdiplus::GdiplusShutdown(graphicsToken);
        graphicsToken=0;
        scrollOffset=0;
        for(HWND& c:controls)c=nullptr;
        for(bool& hot:hovered) hot=false;
        return 0;
    }
    return DefWindowProcW(hwnd,msg,wp,lp);
}
}
int ResolveUiLanguage(int choice) {
    choice=NormalizeLanguageChoice(choice);
    if(choice!=LangAuto) return choice;
    LANGID lang=GetUserDefaultUILanguage();
    switch(PRIMARYLANGID(lang)) {
    case LANG_CHINESE: return (SUBLANGID(lang)==SUBLANG_CHINESE_TRADITIONAL||SUBLANGID(lang)==SUBLANG_CHINESE_HONGKONG||SUBLANGID(lang)==SUBLANG_CHINESE_MACAU)?LangChineseTraditional:LangChinese;
    case LANG_JAPANESE:return LangJapanese;
    case LANG_KOREAN:return LangKorean;
    case LANG_RUSSIAN:return LangRussian;
    case LANG_GERMAN:return LangGerman;
    default:return LangEnglish;
    }
}
void ShowSettingsWindow(HWND owner,const ScreenshotSettings& settings,const WindowActions& callbacks) {
    if(window && IsWindowVisible(window)) { RefreshSettingsStartupState(settings.startupEnabled); ShowWindow(window,SW_RESTORE); SetForegroundWindow(window); return; }
    StopRecording(); committed=draft=settings; actions=callbacks;
    if(!window) {
        ui_dpi::EnablePerMonitorV2(); ui_dpi::RefreshForNewTopLevelWindow(owner);
        WNDCLASSEXW cls={}; cls.cbSize=sizeof(cls); cls.lpfnWndProc=Proc; cls.hInstance=GetModuleHandleW(nullptr);
        cls.hCursor=LoadCursorW(nullptr,IDC_ARROW); cls.lpszClassName=L"HdrScreenshotAssistant.Settings";
        cls.hIcon=LoadIconW(nullptr,IDI_APPLICATION); cls.hIconSm=cls.hIcon;
        RegisterClassExW(&cls);
        POINT cursor={};GetCursorPos(&cursor);
        MONITORINFO monitor={};monitor.cbSize=sizeof(monitor);
        int width=ui_dpi::Scale(580),height=ui_dpi::Scale(732),left=CW_USEDEFAULT,top=CW_USEDEFAULT;
        if(GetMonitorInfoW(MonitorFromPoint(cursor,MONITOR_DEFAULTTONEAREST),&monitor)) {
            height=(std::min)(height,static_cast<int>(monitor.rcWork.bottom-monitor.rcWork.top));
            left=monitor.rcWork.left+(monitor.rcWork.right-monitor.rcWork.left-width)/2;
            top=monitor.rcWork.top+(monitor.rcWork.bottom-monitor.rcWork.top-height)/2;
        }
        CreateWindowExW(WS_EX_CONTROLPARENT|WS_EX_APPWINDOW,cls.lpszClassName,L"HDR Screenshot Assistant",WS_OVERLAPPEDWINDOW|WS_CLIPCHILDREN,
            left,top,width,height,owner,nullptr,cls.hInstance,nullptr);
    }
    if(!window) return;
    RefreshIcons(window);
    Refresh(); Layout(); ShowWindow(window,SW_RESTORE); SetForegroundWindow(window); SetFocus(controls[Region]);
}
void HideSettingsWindow() { StopRecording(); if(window) ShowWindow(window,SW_HIDE); }
void CloseSettingsWindow() { StopRecording(); if(window) DestroyWindow(window); }
void RefreshSettingsStartupState(bool enabled) {
    if(!window) return;
    if(draft.startupEnabled==committed.startupEnabled) draft.startupEnabled=enabled;
    committed.startupEnabled=enabled;
    Refresh();
}
HWND GetSettingsWindow() { return window; }
bool HandleSettingsMessage(MSG* message) {
    return window && !recording && message && IsDialogMessageW(window, message) != FALSE;
}
}
