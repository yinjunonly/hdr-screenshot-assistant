#include "localization.h"
#include <cwchar>
namespace {
const LanguageOption kLanguageOptions[] = {{LangAuto},{LangChinese},{LangChineseTraditional},{LangEnglish},{LangKorean},{LangJapanese},{LangRussian},{LangGerman}};
const wchar_t* const kTextEn[TxtTextCount] = {
    L"Capture HDR screenshot",
    L"Region screenshot",
    L"Fullscreen screenshot",
    L"Settings...",
    L"Exit",
    L"HDR Screenshot Assistant",
    L"The capture helper is missing. Check the application installation or reinstall it.",
    L"Could not start the HDR screenshot helper.",
    L"Screenshot copied to clipboard",
    L"Select a region, then edit or save the capture.",
    L"Language",
    L"Auto",
    L"English",
    L"Chinese",
    L"Korean",
    L"Japanese",
    L"Russian",
    L"Traditional Chinese",
    L"German",
    L"Hotkeys",
    L"Press a key combination...",
    L"None",
    L"Apply",
    L"Cancel",
    L"Unsaved changes",
    L"Capture, edit and share HDR screenshots.",
    L"Copy captures to the clipboard",
    L"Open editor after fullscreen capture",
    L"Clear",
    L"Unable to apply settings. Check shortcut conflicts or permissions.",
    L"Click a shortcut, then press a combination. Esc cancels; Delete clears.",
    L"Screenshot ready.",
    L"HDR Screenshot",
    L"Capture", L"General", L"Capture region", L"Fullscreen", L"On", L"Off",
    L"OK",
    L"Start with Windows",
    L"Unable to change startup. Check Windows Settings > Apps > Startup or your administrator's policy. Other settings were not applied; your draft is kept.",
    L"Startup or shortcut rollback failed. The Windows state may have changed. Check Settings > Apps > Startup and shortcuts. Your draft is kept.",
};
const wchar_t* const kTextZh[TxtTextCount] = {
    L"截取 HDR 截图",
    L"区域截图",
    L"全屏截图",
    L"设置...",
    L"退出",
    L"HDR Screenshot Assistant",
    L"找不到截图组件，请检查应用安装或重新安装。",
    L"无法启动 HDR 截图助手。",
    L"截图已复制到剪贴板",
    L"请选择截图区域，然后编辑或保存截图。",
    L"语言",
    L"自动",
    L"English",
    L"中文",
    L"한국어",
    L"日本語",
    L"Русский",
    L"繁體中文",
    L"Deutsch",
    L"快捷键",
    L"请按下快捷键...",
    L"无",
    L"应用",
    L"取消",
    L"有未保存更改",
    L"捕获、编辑和分享 HDR 截图。",
    L"将截图复制到剪贴板",
    L"全屏截图后打开编辑器",
    L"清除",
    L"无法应用设置，请检查快捷键冲突或权限。",
    L"点击快捷键后按组合键；Esc 取消，Delete 清除。",
    L"截图已就绪。",
    L"HDR 截图助手",
    L"截图", L"常规", L"区域截图", L"全屏截图", L"开", L"关",
    L"确定",
    L"开机自动启动",
    L"无法更改自启动。请检查 Windows 设置 > 应用 > 启动或管理员策略。其他设置未应用，草稿已保留。",
    L"无法还原自启动或快捷键，Windows 实际状态可能已改变。请检查设置 > 应用 > 启动及快捷键，草稿已保留。",
};
const wchar_t* const kTextZhTw[TxtTextCount] = {
    L"擷取 HDR 截圖",
    L"區域截圖",
    L"全螢幕截圖",
    L"設定...",
    L"結束",
    L"HDR Screenshot Assistant",
    L"找不到截圖元件，請檢查應用程式安裝或重新安裝。",
    L"無法啟動 HDR 截圖助手。",
    L"截圖已複製到剪貼簿",
    L"請選取截圖範圍，然後編輯或儲存截圖。",
    L"語言",
    L"自動",
    L"English",
    L"中文",
    L"한국어",
    L"日本語",
    L"Русский",
    L"繁體中文",
    L"Deutsch",
    L"快捷鍵",
    L"請按下快捷鍵...",
    L"無",
    L"套用",
    L"取消",
    L"有未儲存的變更",
    L"擷取、編輯及分享 HDR 截圖。",
    L"將截圖複製到剪貼簿",
    L"全螢幕截圖後開啟編輯器",
    L"清除",
    L"無法套用設定，請檢查快捷鍵衝突或權限。",
    L"點選快捷鍵後按組合鍵；Esc 取消，Delete 清除。",
    L"截圖已就緒。",
    L"HDR 截圖助手",
    L"截圖", L"一般", L"區域截圖", L"全螢幕截圖", L"開", L"關",
    L"確定",
    L"開機自動啟動",
    L"無法變更自動啟動。請檢查 Windows 設定 > 應用程式 > 啟動或管理員原則。其他設定未套用，草稿已保留。",
    L"無法還原啟動或快捷鍵，Windows 實際狀態可能已改變。請檢查設定 > 應用程式 > 啟動及快捷鍵；草稿已保留。",
};
const wchar_t* const kTextKo[TxtTextCount] = {
    L"HDR 스크린샷 캡처",
    L"영역 캡처",
    L"전체 화면 캡처",
    L"설정...",
    L"종료",
    L"HDR Screenshot Assistant",
    L"캡처 구성 요소가 없습니다. 앱 설치를 확인하거나 다시 설치하세요.",
    L"HDR 스크린샷 도우미를 시작할 수 없습니다.",
    L"스크린샷이 클립보드에 복사됨",
    L"영역을 선택한 다음 캡처를 편집하거나 저장하세요.",
    L"언어",
    L"자동",
    L"English",
    L"中文",
    L"한국어",
    L"日本語",
    L"Русский",
    L"繁體中文",
    L"Deutsch",
    L"단축키",
    L"키 조합을 누르세요...",
    L"없음",
    L"적용",
    L"취소",
    L"저장되지 않은 변경 사항",
    L"HDR 스크린샷을 캡처, 편집하고 공유하세요.",
    L"캡처를 클립보드에 복사",
    L"전체 화면 캡처 후 편집기 열기",
    L"지우기",
    L"설정을 적용할 수 없습니다. 단축키 충돌 또는 권한을 확인하세요.",
    L"단축키를 누르고 키 조합을 입력하세요. Esc: 취소, Delete: 지우기.",
    L"스크린샷이 준비되었습니다.",
    L"HDR 스크린샷",
    L"캡처", L"일반", L"영역 캡처", L"전체 화면", L"켬", L"끔",
    L"확인",
    L"Windows 시작 시 실행",
    L"시작 설정을 변경할 수 없습니다. Windows 설정 > 앱 > 시작 프로그램 또는 관리자 정책을 확인하세요. 다른 설정은 적용되지 않았으며 초안은 유지됩니다.",
    L"시작 또는 단축키를 복원하지 못했습니다. 실제 Windows 상태가 변경되었을 수 있습니다. 시작 프로그램과 단축키를 확인하세요. 초안은 유지됩니다.",
};
const wchar_t* const kTextJa[TxtTextCount] = {
    L"HDR スクリーンショットを撮影",
    L"範囲スクリーンショット",
    L"全画面スクリーンショット",
    L"設定...",
    L"終了",
    L"HDR Screenshot Assistant",
    L"キャプチャ用コンポーネントがありません。インストールを確認するか、再インストールしてください。",
    L"HDR スクリーンショット ヘルパーを起動できません。",
    L"スクリーンショットをクリップボードにコピーしました",
    L"範囲を選択し、キャプチャを編集または保存してください。",
    L"言語",
    L"自動",
    L"English",
    L"中文",
    L"한국어",
    L"日本語",
    L"Русский",
    L"繁體中文",
    L"Deutsch",
    L"ホットキー",
    L"キーの組み合わせを押してください...",
    L"なし",
    L"適用",
    L"キャンセル",
    L"未保存の変更",
    L"HDR スクリーンショットを撮影、編集、共有。",
    L"キャプチャをクリップボードにコピー",
    L"全画面キャプチャ後にエディターを開く",
    L"クリア",
    L"設定を適用できません。ショートカットの競合または権限を確認してください。",
    L"ショートカットをクリックしてキーを入力。Esc: キャンセル、Delete: クリア。",
    L"スクリーンショットの準備ができました。",
    L"HDR スクリーンショット",
    L"撮影", L"一般", L"範囲を撮影", L"全画面を撮影", L"オン", L"オフ",
    L"OK",
    L"Windows 起動時に実行",
    L"自動起動を変更できません。Windows の設定 > アプリ > スタートアップ、または管理者のポリシーを確認してください。他の設定は適用されず、下書きは保持されます。",
    L"自動起動またはショートカットを復元できません。実際の状態が変わった可能性があります。Windows のスタートアップとショートカットを確認してください。下書きは保持されます。",
};
const wchar_t* const kTextRu[TxtTextCount] = {
    L"Сделать HDR-снимок экрана",
    L"Снимок области",
    L"Снимок экрана",
    L"Настройки...",
    L"Выход",
    L"HDR Screenshot Assistant",
    L"Компонент захвата не найден. Проверьте установку или переустановите приложение.",
    L"Не удалось запустить помощник HDR-снимков.",
    L"Снимок скопирован в буфер обмена",
    L"Выберите область, затем измените или сохраните снимок.",
    L"Язык",
    L"Авто",
    L"English",
    L"中文",
    L"한국어",
    L"日本語",
    L"Русский",
    L"繁體中文",
    L"Deutsch",
    L"Горячие клавиши",
    L"Нажмите комбинацию клавиш...",
    L"Нет",
    L"Применить",
    L"Отмена",
    L"Не сохранено",
    L"Снимайте, редактируйте и делитесь снимками HDR.",
    L"Копировать снимки в буфер обмена",
    L"Открыть редактор после снимка всего экрана",
    L"Сбросить",
    L"Не удалось применить настройки. Проверьте сочетания клавиш и разрешения.",
    L"Нажмите сочетание, затем клавиши. Esc — отмена; Delete — сброс.",
    L"Снимок готов.",
    L"HDR-снимок",
    L"Снимок", L"Общие", L"Область", L"Весь экран", L"Вкл.", L"Выкл.",
    L"ОК",
    L"Запускать вместе с Windows",
    L"Не удалось изменить автозапуск. Проверьте Параметры Windows > Приложения > Автозагрузка или политику администратора. Другие настройки не применены; черновик сохранён.",
    L"Не удалось восстановить автозапуск или сочетания клавиш. Состояние Windows могло измениться. Проверьте автозагрузку и сочетания клавиш. Черновик сохранён.",
};
const wchar_t* const kTextDe[TxtTextCount] = {
    L"HDR-Screenshot aufnehmen",
    L"Bereichs-Screenshot",
    L"Vollbild-Screenshot",
    L"Einstellungen...",
    L"Beenden",
    L"HDR Screenshot Assistant",
    L"Die Aufnahmekomponente fehlt. Prüfe die Installation oder installiere die App erneut.",
    L"HDR-Screenshot-Helfer konnte nicht gestartet werden.",
    L"Screenshot in Zwischenablage kopiert",
    L"Bereich auswählen und die Aufnahme bearbeiten oder speichern.",
    L"Sprache",
    L"Automatisch",
    L"English",
    L"中文",
    L"한국어",
    L"日本語",
    L"Русский",
    L"繁體中文",
    L"Deutsch",
    L"Tastenkombinationen",
    L"Tastenkombination drücken...",
    L"Kein",
    L"Anwenden",
    L"Abbrechen",
    L"Nicht gespeicherte Änderungen",
    L"HDR-Screenshots aufnehmen, bearbeiten und teilen.",
    L"Aufnahmen in die Zwischenablage kopieren",
    L"Editor nach Vollbildaufnahme öffnen",
    L"Löschen",
    L"Einstellungen konnten nicht angewendet werden. Prüfe Tastenkonflikte und Berechtigungen.",
    L"Kürzel anklicken und Kombination drücken. Esc: Abbrechen; Entf: Löschen.",
    L"Screenshot ist bereit.",
    L"HDR-Screenshot",
    L"Aufnahme", L"Allgemein", L"Bereich", L"Vollbild", L"Ein", L"Aus",
    L"OK",
    L"Mit Windows starten",
    L"Autostart konnte nicht geändert werden. Prüfe Windows-Einstellungen > Apps > Autostart oder die Administratorrichtlinie. Andere Einstellungen wurden nicht angewendet; der Entwurf bleibt erhalten.",
    L"Autostart oder Tastenkürzel konnten nicht wiederhergestellt werden. Der Windows-Zustand kann sich geändert haben. Prüfe Autostart und Tastenkürzel. Der Entwurf bleibt erhalten.",
};
const wchar_t* const* TextTableForLanguage(int language) {
    switch (NormalizeLanguageChoice(language)) {
    case LangChinese:
        return kTextZh;
    case LangChineseTraditional:
        return kTextZhTw;
    case LangKorean:
        return kTextKo;
    case LangJapanese:
        return kTextJa;
    case LangRussian:
        return kTextRu;
    case LangGerman:
        return kTextDe;
    case LangEnglish:
    case LangAuto:
    default:
        return kTextEn;
    }
}

void ReplaceAll(std::wstring* text, const std::wstring& needle, const std::wstring& replacement) {
    if (!text || needle.empty()) return;

    size_t pos = 0;
    while ((pos = text->find(needle, pos)) != std::wstring::npos) {
        text->replace(pos, needle.size(), replacement);
        pos += replacement.size();
    }
}

}  // namespace

int NormalizeLanguageChoice(int language) {
    for (int i = 0; i < LanguageOptionCount(); ++i) {
        if (kLanguageOptions[i].id == language) return language;
    }
    return LangAuto;
}

const LanguageOption* LanguageOptions() {
    return kLanguageOptions;
}

int LanguageOptionCount() {
    return static_cast<int>(sizeof(kLanguageOptions) / sizeof(kLanguageOptions[0]));
}

const wchar_t* LocalizedText(int language, TextId id) {
    if (id < 0 || id >= TxtTextCount) return L"";
    return TextTableForLanguage(language)[id];
}

const wchar_t* LocalizedLanguageName(int uiLanguage, int language) {
    switch (NormalizeLanguageChoice(language)) {
    case LangEnglish:
        return LocalizedText(uiLanguage, TxtLanguageEnglish);
    case LangChinese:
        return LocalizedText(uiLanguage, TxtLanguageChinese);
    case LangKorean:
        return LocalizedText(uiLanguage, TxtLanguageKorean);
    case LangJapanese:
        return LocalizedText(uiLanguage, TxtLanguageJapanese);
    case LangRussian:
        return LocalizedText(uiLanguage, TxtLanguageRussian);
    case LangChineseTraditional:
        return LocalizedText(uiLanguage, TxtLanguageChineseTraditional);
    case LangGerman:
        return LocalizedText(uiLanguage, TxtLanguageGerman);
    case LangAuto:
    default:
        return LocalizedText(uiLanguage, TxtLanguageAuto);
    }
}

bool IsLocalizedTextValue(TextId id, const std::wstring& value) {
    return value == LocalizedText(LangEnglish, id) ||
           value == LocalizedText(LangChinese, id) ||
           value == LocalizedText(LangKorean, id) ||
           value == LocalizedText(LangJapanese, id) ||
           value == LocalizedText(LangRussian, id) ||
           value == LocalizedText(LangChineseTraditional, id) ||
           value == LocalizedText(LangGerman, id);
}

std::wstring FormatLocalizedText(int language, TextId id, const std::vector<std::wstring>& args) {
    std::wstring text = LocalizedText(language, id);
    for (size_t i = 0; i < args.size(); ++i) {
        wchar_t token[8] = {};
        swprintf(token, L"{%u}", static_cast<unsigned>(i));
        ReplaceAll(&text, token, args[i]);
    }
    return text;
}

std::wstring FormatLocalizedText(int language, TextId id, std::initializer_list<std::wstring> args) {
    return FormatLocalizedText(language, id, std::vector<std::wstring>(args));
}
