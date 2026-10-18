#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <algorithm>
#include <vector>

#include "capture_color_context.h"
#include <sstream>

namespace {

const UINT32 kQdcOnlyActivePaths = 0x00000002;
const UINT32 kDisplayConfigPathActive = 0x00000001;
const UINT32 kDisplayConfigGetAdvancedColorInfo = 9;
const UINT32 kDisplayConfigGetSdrWhiteLevel = 11;

struct AppDisplayConfigPathSourceInfo {
    LUID adapterId;
    UINT32 id;
    UINT32 modeInfoIdx;
    UINT32 statusFlags;
};

struct AppDisplayConfigRational {
    UINT32 Numerator;
    UINT32 Denominator;
};

struct AppDisplayConfigPathTargetInfo {
    LUID adapterId;
    UINT32 id;
    UINT32 modeInfoIdx;
    UINT32 outputTechnology;
    UINT32 rotation;
    UINT32 scaling;
    AppDisplayConfigRational refreshRate;
    UINT32 scanLineOrdering;
    BOOL targetAvailable;
    UINT32 statusFlags;
};

struct AppDisplayConfigPathInfo {
    AppDisplayConfigPathSourceInfo sourceInfo;
    AppDisplayConfigPathTargetInfo targetInfo;
    UINT32 flags;
};

struct AppDisplayConfigModeInfo {
    UINT32 infoType;
    UINT32 id;
    LUID adapterId;
    BYTE modeInfo[48];
};

struct AppDisplayConfigDeviceInfoHeader {
    UINT32 type;
    UINT32 size;
    LUID adapterId;
    UINT32 id;
};

struct AppDisplayConfigGetAdvancedColorInfo {
    AppDisplayConfigDeviceInfoHeader header;
    UINT32 value;
    UINT32 colorEncoding;
    UINT32 bitsPerColorChannel;
};

struct AppDisplayConfigSdrWhiteLevel {
    AppDisplayConfigDeviceInfoHeader header;
    ULONG SDRWhiteLevel;
};


typedef LONG(WINAPI* GetDisplayConfigBufferSizesFn)(UINT32, UINT32*, UINT32*);
typedef LONG(WINAPI* QueryDisplayConfigFn)(UINT32, UINT32*, AppDisplayConfigPathInfo*, UINT32*,
                                           AppDisplayConfigModeInfo*, UINT32*);
typedef LONG(WINAPI* DisplayConfigGetDeviceInfoFn)(AppDisplayConfigDeviceInfoHeader*);

struct DisplayConfigApi {
    GetDisplayConfigBufferSizesFn getBufferSizes;
    QueryDisplayConfigFn query;
    DisplayConfigGetDeviceInfoFn getDeviceInfo;
};


static_assert(sizeof(AppDisplayConfigPathSourceInfo) == 20, "Unexpected DISPLAYCONFIG source size");
static_assert(sizeof(AppDisplayConfigPathTargetInfo) == 48, "Unexpected DISPLAYCONFIG target size");
static_assert(sizeof(AppDisplayConfigPathInfo) == 72, "Unexpected DISPLAYCONFIG path size");
static_assert(sizeof(AppDisplayConfigModeInfo) == 64, "Unexpected DISPLAYCONFIG mode size");
static_assert(sizeof(AppDisplayConfigDeviceInfoHeader) == 20, "Unexpected DISPLAYCONFIG header size");
static_assert(sizeof(AppDisplayConfigGetAdvancedColorInfo) == 32, "Unexpected advanced color size");
static_assert(sizeof(AppDisplayConfigSdrWhiteLevel) == 24, "Unexpected SDR white level size");


bool LoadDisplayConfigApi(DisplayConfigApi* api) {
    HMODULE user32 = GetModuleHandleW(L"user32.dll");
    if (!user32) user32 = LoadLibraryW(L"user32.dll");
    if (!user32) return false;

    api->getBufferSizes = reinterpret_cast<GetDisplayConfigBufferSizesFn>(
        GetProcAddress(user32, "GetDisplayConfigBufferSizes"));
    api->query = reinterpret_cast<QueryDisplayConfigFn>(GetProcAddress(user32, "QueryDisplayConfig"));
    api->getDeviceInfo = reinterpret_cast<DisplayConfigGetDeviceInfoFn>(
        GetProcAddress(user32, "DisplayConfigGetDeviceInfo"));

    return api->getBufferSizes && api->query && api->getDeviceInfo;
}

bool QueryActivePaths(DisplayConfigApi* api, std::vector<AppDisplayConfigPathInfo>* paths) {
    UINT32 pathCount = 0;
    UINT32 modeCount = 0;
    LONG rc = api->getBufferSizes(kQdcOnlyActivePaths, &pathCount, &modeCount);
    if (rc != ERROR_SUCCESS || pathCount == 0) return false;

    for (int attempt = 0; attempt < 3; ++attempt) {
        std::vector<AppDisplayConfigPathInfo> pathBuffer(pathCount);
        std::vector<AppDisplayConfigModeInfo> modeBuffer(modeCount);
        UINT32 queryPathCount = pathCount;
        UINT32 queryModeCount = modeCount;
        rc = api->query(kQdcOnlyActivePaths, &queryPathCount, pathBuffer.data(), &queryModeCount,
                        modeBuffer.data(), NULL);
        if (rc == ERROR_SUCCESS) {
            pathBuffer.resize(queryPathCount);
            paths->swap(pathBuffer);
            return true;
        }
        if (rc != ERROR_INSUFFICIENT_BUFFER) return false;
        rc = api->getBufferSizes(kQdcOnlyActivePaths, &pathCount, &modeCount);
        if (rc != ERROR_SUCCESS) return false;
    }

    return false;
}

bool IsHdrEnabled(DisplayConfigApi* api, const AppDisplayConfigPathInfo& path) {
    AppDisplayConfigGetAdvancedColorInfo info = {};
    info.header.type = kDisplayConfigGetAdvancedColorInfo;
    info.header.size = sizeof(info);
    info.header.adapterId = path.targetInfo.adapterId;
    info.header.id = path.targetInfo.id;

    LONG rc = api->getDeviceInfo(&info.header);
    if (rc != ERROR_SUCCESS) return false;
    return (info.value & 0x2u) != 0;
}

bool GetSdrWhiteLevel(DisplayConfigApi* api, const AppDisplayConfigPathInfo& path, UINT32* level) {
    AppDisplayConfigSdrWhiteLevel info = {};
    info.header.type = kDisplayConfigGetSdrWhiteLevel;
    info.header.size = sizeof(info);
    info.header.adapterId = path.targetInfo.adapterId;
    info.header.id = path.targetInfo.id;

    LONG rc = api->getDeviceInfo(&info.header);
    if (rc != ERROR_SUCCESS) return false;
    *level = info.SDRWhiteLevel;
    return true;
}

struct SourceDeviceName {
    AppDisplayConfigDeviceInfoHeader header;
    wchar_t viewGdiDeviceName[CCHDEVICENAME];
};
}  // namespace

// Read-only extraction from the established DisplayConfig queries. Never changes display state.
UINT32 ReadCaptureSdrWhiteLevel() {
    DisplayConfigApi api{};
    if (!LoadDisplayConfigApi(&api)) return 0;
    MONITORINFOEXW primary{};
    primary.cbSize = sizeof(primary);
    if (!GetMonitorInfoW(MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY), &primary)) return 0;
    std::vector<AppDisplayConfigPathInfo> paths;
    if (!QueryActivePaths(&api, &paths)) return 0;
    for (const auto& path : paths) {
        SourceDeviceName source{};
        source.header.type = 1;  // DISPLAYCONFIG_DEVICE_INFO_GET_SOURCE_NAME
        source.header.size = sizeof(source);
        source.header.adapterId = path.sourceInfo.adapterId;
        source.header.id = path.sourceInfo.id;
        if (api.getDeviceInfo(&source.header) != ERROR_SUCCESS ||
            lstrcmpiW(source.viewGdiDeviceName, primary.szDevice) != 0) continue;
        if (!IsHdrEnabled(&api, path)) return 0;
        UINT32 level = 0;
        return GetSdrWhiteLevel(&api, path, &level) ? level : 0;
    }
    return 0;
}

std::wstring SdrWhiteArgumentFromLevel(UINT32 level) {
    if (level == 0) return L"";
    std::wstringstream ss;
    ss << (level / 1000u) << L".";
    UINT32 fraction = level % 1000u;
    if (fraction < 100u) ss << L"0";
    if (fraction < 10u) ss << L"0";
    ss << fraction;
    return ss.str();
}
