#include "bmp_codec.h"
#include "image_document.h"
#include "wic_png.h"

#include <windows.h>
#include <objbase.h>
#include <objidl.h>
#include <gdiplus.h>

#include <array>
#include <cstdio>
#include <string>
#include <vector>

namespace {

bool WriteFixtureBmp(const std::wstring& path) {
    constexpr LONG kWidth = 16;
    constexpr LONG kHeight = 16;
    std::vector<BYTE> pixels(static_cast<size_t>(kWidth) * kHeight * 4);
    for (LONG y = 0; y < kHeight; ++y) {
        for (LONG x = 0; x < kWidth; ++x) {
            size_t index = static_cast<size_t>(y * kWidth + x) * 4;
            pixels[index] = static_cast<BYTE>(x * 13);
            pixels[index + 1] = static_cast<BYTE>(y * 13);
            pixels[index + 2] = static_cast<BYTE>((x + y) * 7);
            pixels[index + 3] = 255;
        }
    }

    BITMAPFILEHEADER fileHeader{};
    BITMAPINFOHEADER infoHeader{};
    fileHeader.bfType = 0x4d42;
    fileHeader.bfOffBits = sizeof(fileHeader) + sizeof(infoHeader);
    fileHeader.bfSize = fileHeader.bfOffBits + static_cast<DWORD>(pixels.size());
    infoHeader.biSize = sizeof(infoHeader);
    infoHeader.biWidth = kWidth;
    infoHeader.biHeight = -kHeight;
    infoHeader.biPlanes = 1;
    infoHeader.biBitCount = 32;
    infoHeader.biCompression = BI_RGB;
    infoHeader.biSizeImage = static_cast<DWORD>(pixels.size());

    HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                              FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return false;
    DWORD written = 0;
    bool ok = WriteFile(file, &fileHeader, sizeof(fileHeader), &written, nullptr) &&
              written == sizeof(fileHeader) &&
              WriteFile(file, &infoHeader, sizeof(infoHeader), &written, nullptr) &&
              written == sizeof(infoHeader) &&
              WriteFile(file, pixels.data(), static_cast<DWORD>(pixels.size()), &written, nullptr) &&
              written == pixels.size();
    CloseHandle(file);
    return ok;
}

bool HasPngSignature(const std::wstring& path) {
    std::array<BYTE, 8> actual{};
    const std::array<BYTE, 8> expected{0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a};
    HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                              FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return false;
    DWORD read = 0;
    bool ok = ReadFile(file, actual.data(), static_cast<DWORD>(actual.size()), &read, nullptr) &&
              read == actual.size() && actual == expected;
    CloseHandle(file);
    return ok;
}

int Fail(const wchar_t* message) {
    std::fwprintf(stderr, L"FAIL: %ls\n", message);
    return 1;
}

}  // namespace

int main() {
    HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    if (FAILED(com) && com != RPC_E_CHANGED_MODE) return Fail(L"could not initialize COM");
    Gdiplus::GdiplusStartupInput startupInput;
    ULONG_PTR gdiplusToken = 0;
    if (Gdiplus::GdiplusStartup(&gdiplusToken, &startupInput, nullptr) != Gdiplus::Ok) {
        if (SUCCEEDED(com)) CoUninitialize();
        return Fail(L"could not initialize GDI+");
    }
    CreateDirectoryW(L"obj", nullptr);
    CreateDirectoryW(L"obj\\smoke", nullptr);
    const std::wstring input = L"obj\\smoke\\lower-level-input.bmp";
    const std::wstring output = L"obj\\smoke\\lower-level-edited.png";
    if (!WriteFixtureBmp(input)) return Fail(L"could not create BMP fixture");

    editor::BgraImage image;
    std::wstring error;
    if (!editor::LoadBmp(input, &image, &error) || image.width != 16 || image.height != 16) {
        Gdiplus::GdiplusShutdown(gdiplusToken);
        if (SUCCEEDED(com)) CoUninitialize();
        return Fail(L"could not load the BMP fixture");
    }

    editor::ImageDocument document(std::move(image));
    editor::EditOperation annotation;
    annotation.type = editor::EditOperationType::Marker;
    annotation.rect = RECT{1, 1, 7, 7};
    annotation.strokeWidth = 2;
    document.AddOperation(annotation);

    editor::EditOperation mosaic;
    mosaic.type = editor::EditOperationType::Mosaic;
    mosaic.rect = RECT{8, 8, 16, 16};
    mosaic.strokeWidth = 4;
    document.AddOperation(mosaic);

    editor::BgraImage rendered = document.Render();
    if (!rendered.IsValid() || document.OperationCount() != 2 ||
        rendered.pixels == document.Source().pixels) {
        Gdiplus::GdiplusShutdown(gdiplusToken);
        if (SUCCEEDED(com)) CoUninitialize();
        return Fail(L"annotation and mosaic did not alter the decoded image");
    }
    if (!editor::SavePng(output, rendered, &error) || !HasPngSignature(output)) {
        Gdiplus::GdiplusShutdown(gdiplusToken);
        if (SUCCEEDED(com)) CoUninitialize();
        return Fail(L"could not save a valid annotated PNG");
    }
    std::wprintf(L"PASS: %ls\n", output.c_str());
    Gdiplus::GdiplusShutdown(gdiplusToken);
    if (SUCCEEDED(com)) CoUninitialize();
    return 0;
}
