#pragma once
#include <windows.h>
#include <string>
// Zero means unavailable: preserve the retained native helper's existing fallback.
UINT32 ReadCaptureSdrWhiteLevel();
std::wstring SdrWhiteArgumentFromLevel(UINT32 level);
