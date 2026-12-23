<p align="center"><img src="docs/favicon.svg" alt="HDR Screenshot Assistant icon" width="96" height="96"></p>

# HDR Screenshot Assistant

[English](#english) | [中文](#中文)

## English

**From version 1.0.2:** capture the display under your pointer, one display at a time.

Keep HDR on and reduce washed-out or blown-out screenshots. HDR Screenshot Assistant captures a region or the whole display under your pointer, then lets you copy or save a PNG that is easier to share. Add annotations or mosaic sensitive details when needed—all locally.

<a href="https://apps.microsoft.com/detail/9N9ZRJ2FKKS9?cid=github-readme-en"><img src="docs/assets/store-badge-en.svg" alt="Get it from Microsoft" width="200"></a>

One-time purchase · No trial.

[Available on Microsoft Store](https://apps.microsoft.com/detail/9N9ZRJ2FKKS9?cid=github-readme-en) · [Website](https://yinjunonly.github.io/hdr-screenshot-assistant/) · [Support / issues](https://github.com/yinjunonly/hdr-screenshot-assistant/issues)

| Windows Snipping Tool | HDR Screenshot Assistant |
| --- | --- |
| [![Lamp-shop scene captured with Windows Snipping Tool](docs/assets/product/lantern-snipping-tool-preview.webp)](docs/assets/product/lantern-snipping-tool.webp) | [![The same lamp-shop scene captured with HDR Screenshot Assistant](docs/assets/product/lantern-hdr-assistant-preview.webp)](docs/assets/product/lantern-hdr-assistant.webp) |
| [Open full-size screenshot](docs/assets/product/lantern-snipping-tool.webp) | [Open full-size screenshot](docs/assets/product/lantern-hdr-assistant.webp) |

The same HDR scene captured with two screenshot tools. Output is tone-mapped SDR; results vary with content and HDR setup.

### Quick start

1. Launch the app, then press **Ctrl+Alt+S** to select a region.
2. Add annotations or mosaic sensitive details in the editor if needed.
3. Copy the image or save it as a PNG to share.

For the whole display under your pointer, use **Ctrl+Alt+Shift+S**. Shortcuts are configurable; conflicts with another app may prevent registration.

### Features

- Region capture opens the selection/editor flow; fullscreen editing is optional.
- Draw annotations, apply pixel mosaic, undo/redo, then copy or save a PNG.
- Image tone controls affect captured pixels only, not your display settings.
- Configurable global shortcuts, a light/dark tray menu, and optional start with Windows (off by default).
- English, Simplified Chinese, Traditional Chinese, German, Japanese, Korean and Russian; Auto follows Windows.

Requires Windows 10 version 2004 (build 19041) or later, including Windows 11, x64.

<details>
<summary>Settings screenshots and everyday-use details</summary>

<p>
  <img src="docs/assets/product/settings-dark-en.png" alt="HDR Screenshot Assistant settings in English, dark theme" width="360">
  <img src="docs/assets/product/settings-light-en.png" alt="HDR Screenshot Assistant settings in English, light theme" width="360">
</p>

Open settings from the tray, choose region or fullscreen capture, or configure shortcuts. Defaults are Ctrl+Alt+S (region) and Ctrl+Alt+Shift+S (fullscreen); shortcut conflicts may prevent registration. OK saves and hides settings, Apply saves without hiding, and Cancel/Escape/close discards unapplied edits. The native minimize button puts settings on the taskbar while the tray remains available; choose Exit in the tray to quit.

Automatic clipboard copy and fullscreen editor are enabled by default and configurable. There is no capture-history browser or reopen-last action. Temporary BMPs support the current capture/editor workflow; they are not a private encrypted photo library.

Multi-monitor capture: place the pointer on the display you want to capture before starting. Region selection stays within that display; selections spanning displays are not supported.

</details>

### Color and privacy

Output is SDR PNG, not a full-HDR archival format. Tone mapping changes brightness/color; it cannot promise exact original HDR reproduction or remove source text-rendering color fringes. Results depend on Windows/monitor HDR configuration and calibration. The app does not change monitor brightness or Windows SDR brightness and does not replace Windows HDR Calibration.

No account, telemetry, cloud image storage or network image upload is used. Settings live in the user's Windows registry; capture/edit temporary BMPs remain local. The automatic clipboard preference can put captured content on the Windows clipboard; Windows clipboard history/sync and other apps are outside this app's control. See [privacy](https://yinjunonly.github.io/hdr-screenshot-assistant/privacy.html).

<details>
<summary>Build and verify</summary>

Windows x64, MinGW-w64 g++, and the Windows SDK are required. Build locally:

~~~powershell
powershell -ExecutionPolicy Bypass -File .\build.ps1
powershell -ExecutionPolicy Bypass -File .\verify.ps1
~~~

The three executables are emitted to bin/. Command/settings tests use an isolated registry hive; image/render tests use synthetic fixtures. Optional native GUI contracts use -IncludeGuiTests on verify.ps1 and do not establish physical mixed-monitor behavior. Live capture/clipboard/startup tests need separate consent. MSIX packaging requires explicit confirmed Partner Center identity arguments and runs the complete verification gate; it never signs, installs or uploads automatically.

</details>

### License and availability

Source is [MIT](LICENSE), retaining upstream contributors' copyright. Adapted Fluent icon notices are in [third-party notices](res/THIRD_PARTY_NOTICES.md). The Microsoft Store distribution is a paid one-time purchase, with no trial. Source availability does not promise a free prebuilt binary download; no binary GitHub release is currently offered.

## 中文

**1.0.2 起：**截取鼠标所在显示器，每次截取一个屏幕。

开着 HDR 截图，也不容易发白过曝。HDR Screenshot Assistant 不用先关 HDR，就能截取区域或鼠标所在的整个显示器，减少截图发白和过曝，直接复制或保存便于分享的 PNG。需要时还能加标注、用马赛克遮住敏感信息，处理均在本机完成。

<a href="https://apps.microsoft.com/detail/9N9ZRJ2FKKS9?cid=github-readme-zh"><img src="docs/assets/store-badge-zh.svg" alt="从 Microsoft 获取" width="200"></a>

一次性付费 · 无试用。

[Microsoft Store（已上架）](https://apps.microsoft.com/detail/9N9ZRJ2FKKS9?cid=github-readme-zh) · [产品网站](https://yinjunonly.github.io/hdr-screenshot-assistant/zh-cn.html) · [问题反馈](https://github.com/yinjunonly/hdr-screenshot-assistant/issues)

| Windows 截图工具 | HDR 截图助手 |
| --- | --- |
| [![Windows 截图工具截取的灯具店画面](docs/assets/product/lantern-snipping-tool-preview.webp)](docs/assets/product/lantern-snipping-tool.webp) | [![HDR 截图助手截取的同一灯具店画面](docs/assets/product/lantern-hdr-assistant-preview.webp)](docs/assets/product/lantern-hdr-assistant.webp) |
| [查看原尺寸截图](docs/assets/product/lantern-snipping-tool.webp) | [查看原尺寸截图](docs/assets/product/lantern-hdr-assistant.webp) |

同一 HDR 画面，两种截图工具。输出为色调映射后的 SDR，实际效果随内容与 HDR 设置而异。

### 快速开始

1. 启动应用，按 **Ctrl+Alt+S** 选择截图区域。
2. 按需在编辑器中添加标注，或用马赛克遮住敏感信息。
3. 复制图片，或保存为 PNG 后分享。

截取鼠标所在的整个显示器可按 **Ctrl+Alt+Shift+S**。快捷键可修改；被其他程序占用时可能无法注册。

### 功能与使用

- 区域截图始终打开选区编辑器；全屏截图可选择是否打开编辑器。
- 支持标注、像素马赛克、撤销/重做，以及复制或保存 PNG。
- 默认区域快捷键 Ctrl+Alt+S、全屏 Ctrl+Alt+Shift+S，可修改；被其他程序占用时可能无法注册。
- 托盘菜单跟随亮/暗主题；开机自启为可选项，默认关闭。
- 支持简中、繁中、英语、德语、日语、韩语、俄语，自动模式跟随 Windows。

需要 Windows 10 2004（内部版本 19041）或更新系统（含 Windows 11），x64。

<details>
<summary>设置截图与日常使用细节</summary>

<p>
  <img src="docs/assets/product/settings-dark-zh.png" alt="HDR Screenshot Assistant 简体中文设置，深色主题" width="360">
  <img src="docs/assets/product/settings-light-zh.png" alt="HDR Screenshot Assistant 简体中文设置，浅色主题" width="360">
</p>

从托盘打开设置。确定保存并收起设置，应用保存但不收起，取消/Esc/关闭窗口丢弃未应用的修改；原生最小化按钮会将设置放到任务栏，同时保留托盘入口；从托盘“退出”才能结束。

自动复制到剪贴板、全屏截图后打开编辑器默认开启，均可在设置中关闭。没有截图历史浏览器或“编辑上次截图”。

多显示器截图：启动截图前，将鼠标放在目标显示器上。区域框选限于该显示器，暂不支持跨屏框选。

</details>

### 色彩与隐私边界

导出的是色调映射后的 SDR PNG，不是完整 HDR 存档；不会调节显示器或 Windows SDR 亮度，不能替代 Windows HDR Calibration。效果因设备设置与校准而异，不承诺任意 HDR 内容或字体色值完全保真。原内容已有的文字彩边可能保留。

不使用账号、遥测、云端图片存储或网络上传。设置保存在当前用户注册表，当前截图编辑流程使用本地临时 BMP；临时文件不是加密相册。自动复制开启时，图片会进入系统剪贴板；Windows 剪贴板历史/同步及其他应用的访问由系统控制。详见[隐私说明](https://yinjunonly.github.io/hdr-screenshot-assistant/privacy.html)。

### 构建与许可

构建/验证命令见上方英文部分。源码采用 MIT，保留原项目贡献者版权和 Fluent 图标第三方声明。Store 为一次性付费、无试用；公开源码不代表提供免费预编译版本，目前不提供 GitHub 二进制发布下载。
