#include <windows.h>
#include <shellapi.h>
#include <commdlg.h>
#include <objidl.h>
#include <gdiplus.h>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <string>
#include <vector>
#include "image_document.h"
#include "bmp_codec.h"

// Only system/UI boundaries are replaced. The actual host routes, command builders,
// editor parser, region commit, crop and image rendering run unchanged.
static std::wstring fixtureDirectory, launched, notification;
static std::vector<UINT_PTR> menuIds;
static int hidden=0, closed=0, destroyed=0, warnings=0, copied=0, saved=0, dialogs=0;
static bool copyResult=true, saveResult=true, dialogResult=true;
static editor::BgraImage delivered;
static bool SafeLaunch(const std::wstring& command,const std::wstring&) { launched=command; return true; }
static bool ForbiddenLaunch(const std::wstring&,const std::wstring&) { std::abort(); }
static BOOL SafeAppendMenu(HMENU,UINT flags,UINT_PTR id,LPCWSTR) { if(!(flags&MF_SEPARATOR)) menuIds.push_back(id); return TRUE; }
static HMENU SafeCreateMenu() { return reinterpret_cast<HMENU>(1); }
static BOOL SafeDestroyMenu(HMENU) { return TRUE; }
static BOOL SafeForeground(HWND) { return TRUE; }
static BOOL SafeCursor(LPPOINT point) { *point={0,0}; return TRUE; }
static BOOL SafeTrackMenu(HMENU,UINT,int,int,int,HWND,const RECT*) { return TRUE; }
static BOOL SafePost(HWND,UINT,WPARAM,LPARAM) { return TRUE; }
#define LaunchDetached SafeLaunch
#define LaunchDetachedHidden ForbiddenLaunch
#define CreatePopupMenu SafeCreateMenu
#define AppendMenuW SafeAppendMenu
#define DestroyMenu SafeDestroyMenu
#define SetForegroundWindow SafeForeground
#define GetCursorPos SafeCursor
#define TrackPopupMenu SafeTrackMenu
#define PostMessageW SafePost
#define WinMain UnusedProductMain
#include "../src/screenshot_app.cpp"
#undef WinMain
#undef LaunchDetached
#undef LaunchDetachedHidden
#undef CreatePopupMenu
#undef AppendMenuW
#undef DestroyMenu
#undef SetForegroundWindow
#undef GetCursorPos
#undef TrackPopupMenu
#undef PostMessageW

static BOOL SafeDestroy(HWND) { ++destroyed; return TRUE; }
static int SafeMessage(HWND,LPCWSTR,LPCWSTR,UINT flags) { if((flags&MB_ICONMASK)==MB_ICONWARNING) ++warnings; return IDOK; }
static BOOL SafeSaveDialog(OPENFILENAMEW* dialog) { ++dialogs; if(dialogResult) wcscpy(dialog->lpstrFile,L"synthetic-output.png"); return dialogResult; }
static HWND SafeSetCapture(HWND) { return nullptr; }
static BOOL SafeReleaseCapture() { return TRUE; }
static bool syntheticControl=false;
static SHORT SafeKeyState(int key) { return syntheticControl && key==VK_CONTROL?static_cast<SHORT>(0x8000):0; }
static HDC syntheticPaintDc=nullptr;
static HDC SafeBeginPaint(HWND,PAINTSTRUCT* paint) { paint->rcPaint={0,0,800,600}; return syntheticPaintDc; }
static BOOL SafeEndPaint(HWND,const PAINTSTRUCT*) { return TRUE; }
#define DestroyWindow SafeDestroy
#define MessageBoxW SafeMessage
#define GetSaveFileNameW SafeSaveDialog
#define SetCapture SafeSetCapture
#define ReleaseCapture SafeReleaseCapture
#define GetKeyState SafeKeyState
#define BeginPaint SafeBeginPaint
#define EndPaint SafeEndPaint
#include "../native_editor/region_selection.cpp"
#undef DestroyWindow
#undef MessageBoxW
#undef GetSaveFileNameW
#undef SetCapture
#undef ReleaseCapture
#undef GetKeyState
#undef BeginPaint
#undef EndPaint

namespace screenshot_app {
int ResolveUiLanguage(int value) { return value; }
bool SaveScreenshotSettings(const ScreenshotSettings&) { std::abort(); }
bool LoadScreenshotSettings(ScreenshotSettings*) { std::abort(); }
bool ScreenshotSettingsRollbackFailed() { return false; }
void RefreshSettingsStartupState(bool) {}
void HideSettingsWindow() { ++hidden; }
void CloseSettingsWindow() { std::abort(); }
void ShowSettingsWindow(HWND,const ScreenshotSettings&,const WindowActions&) {}
HWND GetSettingsWindow() { return nullptr; }
bool HandleSettingsMessage(MSG*) { return false; }
}
namespace app_hotkeys {
bool Register(HWND,int,Binding,int,Binding) { std::abort(); }
void Unregister(HWND,int,int) { std::abort(); }
}
namespace ui_dpi { bool EnablePerMonitorV2() { std::abort(); } }
namespace startup_registration {
State Query() { return {}; }
State SetEnabled(bool) { std::abort(); }
bool IsBackgroundInvocation(const wchar_t*) { return false; }
}
namespace ui_theme {
Theme BuildTheme() { return {}; }
void ApplySystemMenuTheme(bool,bool) {}
}
namespace editor_window_control { int CloseAll() { ++closed; return 0; } }
namespace capture_paths {
std::wstring FullscreenNotificationBmpPath() { std::abort(); }
std::wstring RegionEditBmpPath() { std::abort(); }
std::wstring ReplaceExtension(const std::wstring& path,const std::wstring& extension) { return path+extension; }
}
namespace capture_pipe {
bool SendCommandForExitCodeToPipe(const std::wstring&,const std::wstring&,DWORD,DWORD*,const std::atomic<bool>*) { std::abort(); }
}
namespace tray_icon {
TrayIcon::TrayIcon():data_{},trayIcon_(nullptr),notificationIcon_(nullptr),added_(false) {}
TrayIcon::~TrayIcon() {}
void TrayIcon::ShowNotification(const std::wstring&,const std::wstring& body) { notification=body; }
void TrayIcon::Add(HINSTANCE,HWND,UINT,int,const std::wstring&) { std::abort(); }
void TrayIcon::Remove() { std::abort(); }
}
namespace editor {
bool CopyImageToClipboard(HWND,const BgraImage& image,std::wstring* error) { ++copied; delivered=image; if(!copyResult) *error=L"synthetic copy failure"; return copyResult; }
bool SavePng(const std::wstring&,const BgraImage& image,std::wstring* error) { ++saved; delivered=image; if(!saveResult) *error=L"synthetic save failure"; return saveResult; }
}
static void WriteFixture(const std::wstring& path) {
    BITMAPFILEHEADER file{}; file.bfType=0x4d42; file.bfOffBits=54; file.bfSize=70;
    BITMAPINFOHEADER info{}; info.biSize=40; info.biWidth=2; info.biHeight=-2;
    info.biPlanes=1; info.biBitCount=32; info.biSizeImage=16;
    DWORD count=0; BYTE pixels[16]={};
    HANDLE handle=CreateFileW(path.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,0,nullptr);
    if(handle==INVALID_HANDLE_VALUE) std::abort();
    WriteFile(handle,&file,sizeof(file),&count,nullptr); WriteFile(handle,&info,sizeof(info),&count,nullptr);
    WriteFile(handle,pixels,16,&count,nullptr); CloseHandle(handle);
}
static int FileCount() {
    WIN32_FIND_DATAW data{}; HANDLE search=FindFirstFileW((fixtureDirectory+L"\\*").c_str(),&data); int count=0;
    if(search==INVALID_HANDLE_VALUE) return 0;
    do { if(!(data.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY)) ++count; } while(FindNextFileW(search,&data));
    FindClose(search); return count;
}
template<typename Check> static void CheckRegionReselection(Check check) {
    WNDCLASSW wc{}; wc.lpfnWndProc=DefWindowProcW; wc.hInstance=GetModuleHandleW(nullptr);
    wc.lpszClassName=L"HsaSyntheticReselectionNoDesktopOrCapture";
    RegisterClassW(&wc);
    HWND hwnd=CreateWindowExW(0,wc.lpszClassName,L"hidden anonymous region regression",WS_POPUP,0,0,800,600,nullptr,nullptr,wc.hInstance,nullptr);
    check(hwnd!=nullptr,"reselection uses hidden synthetic window without focus or mouse capture");
    if(!hwnd) return;
    editor::BgraImage source; source.width=800; source.height=600; source.pixels.assign(800*600*4,40);
    for(size_t i=3;i<source.pixels.size();i+=4) source.pixels[i]=255;
    for(int y=198;y<203;++y) for(int x=198;x<203;++x) {
        size_t i=(y*800+x)*4; source.pixels[i]=source.pixels[i+1]=source.pixels[i+2]=255;
    }
    for(auto tone:{editor::ImageTone::Balanced,editor::ImageTone::Low,editor::ImageTone::High}) {
        editor::EditorOptions options; editor::RegionState state(options,source);
        SetWindowLongPtrW(hwnd,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(&state));
        state.selection={100,100,600,450}; state.selectionReady=true;
        state.toolbar=editor::LayoutSelectionToolbar(state.selection,800,600);
        state.document.SetImageTone(tone); editor::Rebuild(&state);
        editor::ImageDocument resetDocument(source); resetDocument.SetImageTone(tone);
        const auto resetImage=resetDocument.Render();
        for(int round=0;round<2;++round) {
            auto drag=[&](POINT from,POINT to) {
                editor::RegionWndProc(hwnd,WM_LBUTTONDOWN,0,MAKELPARAM(from.x,from.y));
                editor::RegionWndProc(hwnd,WM_MOUSEMOVE,MK_LBUTTON,MAKELPARAM(to.x,to.y));
                editor::RegionWndProc(hwnd,WM_LBUTTONUP,0,MAKELPARAM(to.x,to.y));
            };
            editor::ExecuteToolbarAction(hwnd,&state,editor::ToolbarAction::ToolMarker);
            drag({180,180},{220,220});
            editor::ExecuteToolbarAction(hwnd,&state,editor::ToolbarAction::ToolMosaic);
            drag({180,190},{220,210});
            const size_t privateOffset=(200*800+200)*4;
            check(state.document.OperationCount()==2 && editor::CurrentImage(&state).pixels[privateOffset]!=resetImage.pixels[privateOffset],
                "real region mouse editing creates marker and privacy mosaic over anonymous feature");
            // Leave room below both selections for the real 62px toolbar;
            // otherwise its intentional overlay would obscure compared pixels.
            drag(round==0?POINT{60,60}:POINT{30,30},round==0?POINT{650,500}:POINT{680,510});
            check(state.selectionReady && state.document.OperationCount()==0 && state.document.GetImageTone()==tone,
                "new selection intentionally clears edits while retaining each image tone");
            editor::DibSurface painted; painted.Ensure(800,600); syntheticPaintDc=painted.Dc();
            editor::RegionWndProc(hwnd,WM_PAINT,0,0); GdiFlush(); syntheticPaintDc=nullptr;
            editor::BgraImage expected; editor::CropImage(resetImage,state.selection,&expected);
            bool resetPixels=editor::CurrentImage(&state).pixels==resetImage.pixels;
            check(resetPixels,"reset current image matches clean source with retained tone");
            // Only selection chrome (8px) is excluded. Toolbar is outside this
            // interior. Compare actual WM_PAINT pixels, not internal caches.
            auto previewMatches=[&](const editor::BgraImage& image) {
                if(!image.IsValid() || image.width!=expected.width || image.height!=expected.height) return false;
                const BYTE* pixels=static_cast<const BYTE*>(painted.Bits());
                for(UINT y=8;y+8<image.height;++y) for(UINT x=8;x+8<image.width;++x) {
                    size_t preview=((y+state.selection.top)*800+x+state.selection.left)*4;
                    size_t output=(y*image.width+x)*4;
                    if(std::memcmp(pixels+preview,image.pixels.data()+output,3)!=0) return false;
                }
                return true;
            };
            const BYTE* preview=static_cast<const BYTE*>(painted.Bits());
            std::printf("RESELECT tone=%d round=%d previewFeature=%u outputFeature=%u\n",static_cast<int>(tone),round,preview[privateOffset],resetImage.pixels[privateOffset]);
            check(previewMatches(expected),"actual WM_PAINT immediately shows reset pixels rather than stale marker/mosaic");
            for(int scenario=0;scenario<5;++scenario) {
                int before=FileCount(); bool save=scenario>=2;
                copyResult=scenario!=1; saveResult=scenario!=3; dialogResult=scenario!=4;
                copied=saved=dialogs=destroyed=warnings=0; state.accepted=false; delivered={};
                syntheticControl=save;
                editor::RegionWndProc(hwnd,WM_KEYDOWN,save?'S':VK_RETURN,0);
                syntheticControl=false;
                bool success=scenario==0 || scenario==2;
                check(state.accepted==success && destroyed==static_cast<int>(success) && copied==static_cast<int>(!save) &&
                    saved==static_cast<int>(save && dialogResult) && dialogs==static_cast<int>(save),
                    "immediate real-key copy/save preserves success failure and dialog-cancel behavior after reselect");
                check(scenario==4 || (delivered.pixels==expected.pixels && previewMatches(delivered)),
                    "actual delivered crop equals freshly painted preview after reselect including marker/mosaic area");
                check(FileCount()==before && warnings==0,"reselection commit never recreates history files or warnings");
            }
            copied=saved=dialogs=destroyed=0; state.accepted=false;
            editor::RegionWndProc(hwnd,WM_KEYDOWN,VK_ESCAPE,0);
            check(!state.accepted && destroyed==1 && !copied && !saved && !dialogs,"Escape after reselect cancels without output");
        }
    }
    copyResult=saveResult=dialogResult=true;
    SetWindowLongPtrW(hwnd,GWLP_USERDATA,0); DestroyWindow(hwnd);
}
int main(int argc,char** argv) {
    int failures=0;
    auto check=[&](bool ok,const char* text) { std::printf("%s: %s\n",ok?"PASS":"FAIL",text); if(!ok) ++failures; };
    if(argc<3) return 2;
    fixtureDirectory=std::wstring(argv[2],argv[2]+strlen(argv[2]));
    if(std::strcmp(argv[1],"host")==0) {
        ShowMenu(nullptr);
        check(menuIds==std::vector<UINT_PTR>({1001,1002,1006,1003,1005}),"actual tray menu retains capture/startup/settings/exit without history1004");
        const auto input=fixtureDirectory+L"\\fullscreen-current.bmp"; WriteFixture(input);
        auto request=g_regionCaptureRequests.Request();
        auto result=new CaptureResult{request.generation,true,true,false,false,g_settings,input,L"current-editor-command",L"fixture-display"};
        result->settings.copyToClipboard=false; result->settings.openEditor=false;
        WindowProc(nullptr,kFullscreenCaptureDoneMessage,0,reinterpret_cast<LPARAM>(result));
        check(!notification.empty() && launched.empty(),"accepted current fullscreen remains informational with OpenEditor=false");
        auto active=g_regionCaptureRequests.Request(); hidden=closed=0; launched.clear();
        WindowProc(nullptr,WM_COMMAND,1004,0); WindowProc(nullptr,WM_COMMAND,103,0);
        WindowProc(nullptr,kTrayMessage,0,MAKELPARAM(NIN_BALLOONUSERCLICK,0));
        check(launched.empty() && hidden==0 && closed==0,"old103/1004 and notification click cannot launch/hide/close editor");
        check(g_regionCaptureRequests.Complete(active.generation).action==capture_request::CompletionAction::ShowResult,"notification click and retired commands do not cancel the current capture");
        for(bool copy:{false,true}) for(bool open:{false,true}) {
            request=g_regionCaptureRequests.Request(); launched.clear();
            result=new CaptureResult{request.generation,true,true,false,false,g_settings,input,L"current-editor-command",L"fixture-display"};
            result->settings.copyToClipboard=copy; result->settings.openEditor=open;
            WindowProc(nullptr,kFullscreenCaptureDoneMessage,0,reinterpret_cast<LPARAM>(result));
            check(launched==(open?L"current-editor-command":L"") && notification==LocalizedText(ResolveUiLanguage(g_settings.language),copy&&!open?TxtHotkeyCopied:TxtCaptureReady),"actual fullscreen completion preserves current openEditor/copy choices and informational notification");
        }
    } else if(std::strcmp(argv[1],"commands")==0) {
        for(bool fullscreen:{false,true}) for(bool copy:{false,true}) for(bool open:{false,true}) {
            ScreenshotSettings settings; settings.copyToClipboard=copy; settings.openEditor=open; settings.language=7;
            const auto command=EditorCommand(fullscreen,L"synthetic input.bmp",settings,L"fixture-display");
            check(command.find(L"--monitor-device \"fixture-display\"")!=std::wstring::npos,"editor command retains selected monitor");
            check(command.find(fullscreen?L"--edit-file":L"--select-file")!=std::wstring::npos && command.find(L"--output")!=std::wstring::npos && command.find(L"--lang 7")!=std::wstring::npos,"current capture preserves editor mode/output/language across copy/editor settings");
            check((command.find(L"--skip-initial-copy")!=std::wstring::npos)==!copy,"current capture preserves copy policy");
            check(command.find(L"--recent-output")==std::wstring::npos,"current capture never requests history-only output");
        }
        editor::EditorOptions options; std::wstring error;
        check(editor::ParseEditorOptions(&options,&error) && options.imagePath==L"synthetic input.bmp" && options.outputPath==L"synthetic output.png" && options.language==7 && options.monitorDevice==L"fixture-display" && options.skipInitialCopy && !options.selectMode,"actual parser retains current fullscreen edit-file/output/language/copy options");
    } else if(std::strcmp(argv[1],"region")==0) {
        Gdiplus::GdiplusStartupInput startup; ULONG_PTR token=0;
        if(Gdiplus::GdiplusStartup(&token,&startup,nullptr)!=Gdiplus::Ok) return 3;
        CheckRegionReselection(check);
        {
            WNDCLASSW wc{}; wc.lpfnWndProc=DefWindowProcW; wc.hInstance=GetModuleHandleW(nullptr); wc.lpszClassName=L"HsaEditLastRemovalHiddenFixture";
            RegisterClassW(&wc); HWND hwnd=CreateWindowExW(0,wc.lpszClassName,L"private synthetic fixture",WS_POPUP,0,0,80,60,nullptr,nullptr,wc.hInstance,nullptr);
            if(!hwnd) return 4;
            editor::EditorOptions options; std::wstring error;
            if(!editor::ParseEditorOptions(&options,&error)) return 5;
            editor::BgraImage source; source.width=80; source.height=60; source.pixels.assign(80*60*4,90);
            for(size_t i=3;i<source.pixels.size();i+=4) source.pixels[i]=255;
            editor::RegionState state(options,source); state.selection={5,5,70,50}; state.selectionReady=true;
            editor::EditOperation pen; pen.type=editor::EditOperationType::Pen; pen.points={{10,10},{40,30}}; pen.strokeWidth=4; pen.color=RGB(255,0,0); state.document.AddOperation(pen);
            editor::EditOperation mosaic; mosaic.type=editor::EditOperationType::Mosaic; mosaic.points={{12,12},{35,25}}; mosaic.strokeWidth=12; state.document.AddOperation(mosaic);
            state.document.SetImageTone(editor::ImageTone::Low); editor::Rebuild(&state);
            editor::BgraImage expected; editor::CropImage(editor::CurrentImage(&state),state.selection,&expected);
            check(expected.IsValid() && expected.width==65 && expected.height==45 && editor::CurrentImage(&state).pixels!=source.pixels,"region fixture exercises current tone/annotation/mosaic render and selected crop");
            for(int scenario=0;scenario<5;++scenario) {
                const int before=FileCount();
                bool save=scenario>=2; copyResult=scenario!=1; saveResult=scenario!=3; dialogResult=scenario!=4;
                copied=saved=dialogs=destroyed=warnings=0; state.accepted=false; delivered={};
                bool success=editor::Commit(hwnd,&state,save); bool expectedSuccess=scenario==0 || scenario==2;
                check(success==expectedSuccess && state.accepted==expectedSuccess && destroyed==static_cast<int>(expectedSuccess),"actual region commit preserves success/failure/cancel acceptance and close behavior");
                check(copied==static_cast<int>(!save) && dialogs==static_cast<int>(save) && saved==static_cast<int>(save && dialogResult),"ordinary copy/save/dialog boundaries remain correctly selected");
                check((scenario==4 || delivered.pixels==expected.pixels) && FileCount()==before && warnings==0,"region commit delivers current cropped render without history/pending write or warning");
            }
            const int beforeCancel=FileCount(); copied=saved=dialogs=destroyed=0; state.accepted=false;
            SetWindowLongPtrW(hwnd,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(&state));
            editor::RegionWndProc(hwnd,WM_KEYDOWN,VK_ESCAPE,0);
            check(!state.accepted && destroyed==1 && copied==0 && saved==0 && dialogs==0 && FileCount()==beforeCancel,"actual Escape cancels region without publishing, copy, save or history writes");
            SetWindowLongPtrW(hwnd,GWLP_USERDATA,0);
            editor::BgraImage decoded;
            const auto bmp=fixtureDirectory+L"\\decode-current.bmp"; WriteFixture(bmp);
            check(editor::LoadBmp(bmp,&decoded,&error) && decoded.width==2,"current editor retains valid BMP decode");
            HANDLE file=CreateFileW(bmp.c_str(),GENERIC_WRITE,0,nullptr,OPEN_EXISTING,0,nullptr); DWORD count=0,offset=0;
            SetFilePointer(file,10,nullptr,FILE_BEGIN); WriteFile(file,&offset,4,&count,nullptr); CloseHandle(file);
            check(!editor::LoadBmp(bmp,&decoded,&error),"current editor still rejects header-overlapping BMP pixel offsets");
            for(int invalid=0;invalid<3;++invalid) {
                const auto bad=fixtureDirectory+L"\\decode-invalid-"+std::to_wstring(invalid)+L".bmp"; WriteFixture(bad);
                file=CreateFileW(bad.c_str(),GENERIC_WRITE,0,nullptr,OPEN_EXISTING,0,nullptr);
                if(invalid==0) { SetFilePointer(file,55,nullptr,FILE_BEGIN); SetEndOfFile(file); }
                else { LONG value=invalid==1?0:LONG_MIN; SetFilePointer(file,invalid==1?18:22,nullptr,FILE_BEGIN); WriteFile(file,&value,4,&count,nullptr); }
                CloseHandle(file);
                check(!editor::LoadBmp(bad,&decoded,&error),"current editor retains truncated/zero-width/overflow-height BMP rejection");
            }
            DestroyWindow(hwnd);
        }
        Gdiplus::GdiplusShutdown(token);
    } else return 2;
    for(int language=0;language<8;++language) {
        bool valid=true;
        for(int id=0;id<TxtTextCount;++id) { const auto text=LocalizedText(language,static_cast<TextId>(id)); valid=valid && text && *text; }
        for(int id=0;id<static_cast<int>(editor::EditorTextId::Count);++id) { const auto text=editor::GetEditorText(language,static_cast<editor::EditorTextId>(id)); valid=valid && text && *text; }
        check(valid,"all retained host/editor text IDs remain populated for every language choice");
    }
    return failures?1:0;
}
