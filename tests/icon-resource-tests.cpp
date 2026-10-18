#include <windows.h>
#include <cstdio>
#include <cstring>
#include <vector>
#ifdef TEST_EDITOR_CLASSES
#include "preview_editor.h"
#include "region_selection.h"
#endif

// A missing resource link, a dropped size, or a wrong editor alias must fail here.
// Only resource loading is used: no executable entry point or user settings run.
#pragma pack(push, 1)
struct GroupEntry {
    BYTE width, height, colors, reserved;
    WORD planes, bits;
    DWORD bytes;
    WORD id;
};
struct GroupHeader { WORD reserved, type, count; };
#pragma pack(pop)

static bool Pixels(HICON icon, int size, std::vector<DWORD>& pixels) {
    ICONINFO info = {};
    if (!icon || !GetIconInfo(icon, &info)) return false;
    BITMAP bitmap = {};
    const bool dimensions = GetObjectW(info.hbmColor, sizeof(bitmap), &bitmap) &&
        bitmap.bmWidth == size && bitmap.bmHeight == size && bitmap.bmBitsPixel == 32;
    BITMAPINFO dib = {};
    dib.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    dib.bmiHeader.biWidth = size;
    dib.bmiHeader.biHeight = -size;
    dib.bmiHeader.biPlanes = 1;
    dib.bmiHeader.biBitCount = 32;
    dib.bmiHeader.biCompression = BI_RGB;
    pixels.resize(size * size);
    HDC dc = GetDC(nullptr);
    const bool extracted = dimensions && GetDIBits(dc, info.hbmColor, 0, size,
        pixels.data(), &dib, DIB_RGB_COLORS) == size;
    ReleaseDC(nullptr, dc);
    DeleteObject(info.hbmColor);
    DeleteObject(info.hbmMask);
    if (!extracted) return false;
    int opaque = 0, partial = 0;
    for (DWORD pixel : pixels) {
        const BYTE alpha = static_cast<BYTE>(pixel >> 24);
        opaque += alpha == 255;
        partial += alpha > 0 && alpha < 255;
    }
    // Rounded corners may be partially covered. Require transparent exterior,
    // not one particular corner or a transparent hole inside the artwork.
    bool transparentBorder = false;
    for (int edge = 0; edge < size; ++edge) {
        transparentBorder |= (pixels[edge] >> 24) == 0 ||
            (pixels[(size - 1) * size + edge] >> 24) == 0 ||
            (pixels[edge * size] >> 24) == 0 ||
            (pixels[edge * size + size - 1] >> 24) == 0;
    }
    // Small optical frames intentionally have substantial antialiasing; require
    // a meaningful opaque core without confusing coverage with full opacity.
    return transparentBorder && opaque > size * size / 10 && partial > 0;
}

static bool Check(const char* path, const char* icoPath) {
    HMODULE module = LoadLibraryExA(path, nullptr, LOAD_LIBRARY_AS_DATAFILE | LOAD_LIBRARY_AS_IMAGE_RESOURCE);
    if (!module) { std::printf("FAIL: cannot open resource module %s\n", path); return false; }
    const int sizes[] = {16, 20, 24, 32, 48, 64, 128, 256};
    bool passed = true;
    for (int alias : {1, 101}) {
        HRSRC resource = FindResourceW(module, MAKEINTRESOURCEW(alias), RT_GROUP_ICON);
        if (!resource) {
            std::printf("FAIL: %s missing application icon group %d\n", path, alias);
            passed = false;
            continue;
        }
        const DWORD bytes = SizeofResource(module, resource);
        const auto* header = static_cast<const GroupHeader*>(LockResource(LoadResource(module, resource)));
        if (!header || bytes < sizeof(GroupHeader) + 8 * sizeof(GroupEntry) ||
            header->type != 1 || header->count != 8) {
            std::printf("FAIL: group %d must contain eight icon sizes\n", alias);
            passed = false;
            continue;
        }
        const auto* entries = reinterpret_cast<const GroupEntry*>(header + 1);
        for (int size : sizes) {
            bool exactEntry = false;
            for (int i = 0; i < header->count; ++i) {
                const auto& entry = entries[i];
                if ((entry.width ? entry.width : 256) == size &&
                    (entry.height ? entry.height : 256) == size && entry.bits == 32) exactEntry = true;
            }
            HICON actual = static_cast<HICON>(LoadImageW(module, MAKEINTRESOURCEW(alias), IMAGE_ICON,
                size, size, LR_DEFAULTCOLOR));
            HICON expected = static_cast<HICON>(LoadImageA(nullptr, icoPath, IMAGE_ICON,
                size, size, LR_LOADFROMFILE));
            std::vector<DWORD> actualPixels, expectedPixels;
            const bool valid = exactEntry && Pixels(actual, size, actualPixels) &&
                Pixels(expected, size, expectedPixels) && actualPixels == expectedPixels;
            if (actual) DestroyIcon(actual);
            if (expected) DestroyIcon(expected);
            if (!valid) {
                std::printf("FAIL: %s group %d size %d: exact 32-bit alpha artwork\n", path, alias, size);
                passed = false;
            }
        }
    }
    FreeLibrary(module);
    if (passed) std::printf("PASS: %s aliases 1/101; eight exact-size 32-bit alpha resources\n", path);
    return passed;
}

#ifdef TEST_EDITOR_CLASSES
static bool CheckEditorClasses(const char* icoPath) {
    HINSTANCE instance = GetModuleHandleW(nullptr);
    editor::EditorOptions options;
    // Invalid images return before creating a window, but exercise real class
    // registration. No capture, clipboard, single-instance or settings entry runs.
    if (editor::ShowPreviewEditorWindow(instance, options, {}) != 8 ||
        editor::ShowRegionSelectionWindow(instance, options, {}) != 8) return false;
    bool passed = true;
    const int size = GetSystemMetrics(SM_CXSMICON);
    for (const wchar_t* name : {L"HdrScreenshotEditorPreviewWindow", L"HdrScreenshotEditorRegionWindow"}) {
        WNDCLASSEXW cls = {};
        cls.cbSize = sizeof(cls);
        HICON expected = static_cast<HICON>(LoadImageA(nullptr, icoPath, IMAGE_ICON,
            size, GetSystemMetrics(SM_CYSMICON), LR_LOADFROMFILE));
        std::vector<DWORD> actualPixels, expectedPixels;
        const bool valid = GetClassInfoExW(instance, name, &cls) &&
            Pixels(cls.hIconSm, size, actualPixels) && Pixels(expected, size, expectedPixels) &&
            actualPixels == expectedPixels;
        if (expected) DestroyIcon(expected);
        if (!valid) { std::printf("FAIL: editor class small icon must load %dpx optical resource\n", size); passed = false; }
        UnregisterClassW(name, instance);
    }
    if (passed) std::printf("PASS: both real editor classes load system-small %dpx optical icon\n", size);
    return passed;
}
#endif

int main(int argc, char** argv) {
    if (argc < 3) { std::puts("Usage: icon-resource-tests app.ico executable [executable...]"); return 2; }
    bool passed = true;
#ifdef TEST_EDITOR_CLASSES
    passed = CheckEditorClasses(argv[1]);
#endif
    for (int i = 2; i < argc; ++i) if (!Check(argv[i], argv[1])) passed = false;
    return passed ? 0 : 1;
}
