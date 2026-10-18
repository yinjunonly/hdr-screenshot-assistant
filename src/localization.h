#pragma once

#include <initializer_list>
#include <string>
#include <vector>

enum LanguageChoice {
    LangAuto = 0,
    LangEnglish = 1,
    LangChinese = 2,
    LangKorean = 3,
    LangJapanese = 4,
    LangRussian = 5,
    LangChineseTraditional = 6,
    LangGerman = 7
};

enum TextId {
    TxtMenuHdrScreenshot,
    TxtHotkeyScreenshot,
    TxtHotkeyFullscreen,
    TxtMenuSettings,
    TxtMenuExit,
    TxtSettingsTitle,
    TxtCaptureHelperMissing,
    TxtCaptureLaunchFailed,
    TxtHotkeyCopied,
    TxtCaptureStarted,
    TxtLanguage,
    TxtLanguageAuto,
    TxtLanguageEnglish,
    TxtLanguageChinese,
    TxtLanguageKorean,
    TxtLanguageJapanese,
    TxtLanguageRussian,
    TxtLanguageChineseTraditional,
    TxtLanguageGerman,
    TxtHotkeyGroup,
    TxtHotkeyRecording,
    TxtHotkeyNone,
    TxtApply,
    TxtCancel,
    TxtUnsavedChanges,
    TxtSettingsSubtitle,
    TxtCopyClipboard,
    TxtOpenEditor,
    TxtClear,
    TxtApplyError,
    TxtShortcutHint,
    TxtCaptureReady,
    TxtPanelHeading,
    TxtCaptureHeading,
    TxtGeneralGroup,
    TxtCaptureRegionCommand,
    TxtCaptureFullscreenCommand,
    TxtSwitchOn,
    TxtSwitchOff,
    TxtConfirm,
    TxtStartWithWindows,
    TxtStartupError,
    TxtStartupRollbackError,
    TxtTextCount
};

struct LanguageOption {
    int id;
};

int NormalizeLanguageChoice(int language);
const LanguageOption* LanguageOptions();
int LanguageOptionCount();
const wchar_t* LocalizedText(int language, TextId id);
const wchar_t* LocalizedLanguageName(int uiLanguage, int language);
bool IsLocalizedTextValue(TextId id, const std::wstring& value);
std::wstring FormatLocalizedText(int language, TextId id, const std::vector<std::wstring>& args);
std::wstring FormatLocalizedText(int language, TextId id, std::initializer_list<std::wstring> args);
