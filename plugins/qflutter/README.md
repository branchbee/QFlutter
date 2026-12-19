# qflutter

QFlutter 全部宿主插件的统一 Dart API。应用侧只需 `import 'package:qflutter/qflutter.dart';`，
通过单一门面 `QFlutter.*` 调用所有能力。本包只封装各插件的平台通道；配套宿主插件见仓库 `include/plugins/` 与 `src/plugins/`（如剪贴板 `ClipboardPlugin`）。

## 安装

在应用 `pubspec.yaml` 中以路径依赖引入：

```yaml
dependencies:
  qflutter:
    path: ../plugins/qflutter
```

## 门面与子 API

| 入口 | 通道 | 能力 |
| --- | --- | --- |
| `QFlutter.window` | `qflutter/window` | `getSize` / `setSize` / `setMinSize` / `center` / `openWindow` / `closeWindow` |
| `QFlutter.audio` | `qflutter/audio` | `open` / `play` / `pause` / `stop` / `seek` / `setVolume` / `setLoop` / `getState` / `pickFile` / `release`；事件流 `onState` / `onSpectrum` |
| `QFlutter.video` | `qflutter/video` | `createVideo` / `destroyVideo` / `open` / `play` / `pause` / `stop` / `seek` / `setVolume` / `setMuted` / `setLoop` / `setRate` / `getInfo` / `pickFile`；事件流 `onVideoState` |
| `QFlutter.texture` | `qflutter/texture` | `createTexture` / `destroyTexture` / `setPlaying` / `getInfo` |
| `QFlutter.webTexture` | `qflutter/webtexture` | `createWebTexture` / `destroyWebTexture` / `loadUrl` / `loadHtml` / `sendMouse` / `getInfo` |
| `QFlutter.mouseCursor` | `flutter/mousecursor` | `activateSystemCursor`（`CursorKind` 常量） |
| `QFlutter.lifecycle` | `flutter/lifecycle` | `states` 流 / `current` |
| `QFlutter.settings` | `flutter/settings` | `current` / `changes` 流 |
| `QFlutter.textInput` | `flutter/textinput` | `setClient` / `clearClient` / `show` / `hide` / `setEditingState` / `updateConfig` / `setCaretRect` / `setMarkedTextRect` / `setEditableSizeAndTransform` |
| `QFlutter.codec` | `qflutter/codec/standard`、`qflutter/codec/json` | `echoStandard` / `echoJson` |
| `QFlutter.clipboard` | `qflutter/clipboard` | `getText` / `setText` / `hasText` / `clear` / `getFormats` |

所有宿主错误统一抛 `QFlutterException(code, message)`：`code` 与原生插件错误码一致
（如 `NO_SUCH_WINDOW`、`INVALID_ARGS`、`NO_ENGINE`）；宿主未实现该通道时为 `UNIMPLEMENTED`，
返回异常空结果为 `BAD_RESULT`。

## 示例

```dart
import 'package:qflutter/qflutter.dart';

// 窗口
final size = await QFlutter.window.getSize();
final viewId = await QFlutter.window.openWindow(width: 1024, height: 768, title: '子窗口');
await QFlutter.window.closeWindow(viewId);

// 音频 + 频谱
await QFlutter.audio.open(path);
await QFlutter.audio.play();
final sub = QFlutter.audio.onSpectrum.listen((s) => renderBands(s.bands));
final state = await QFlutter.audio.getState();

// 视频
final v = await QFlutter.video.createVideo(width: 1280, height: 720);
await QFlutter.video.open(v.videoId, path);
await QFlutter.video.play(v.videoId);
QFlutter.video.onVideoState.listen((s) { /* s.positionMs / s.state ... */ });
await QFlutter.video.destroyVideo(v.videoId);

// WebView 纹理
final web = await QFlutter.webTexture.createWebTexture(url: 'https://example.com');
await QFlutter.webTexture.sendMouse(web.textureId, WebMouseKind.move, 10, 20);

// 剪贴板
await QFlutter.clipboard.setText('hello');
final text = await QFlutter.clipboard.getText();
final formats = await QFlutter.clipboard.getFormats();

// 生命周期 / 系统设置
QFlutter.lifecycle.states.listen((s) { /* AppLifecycleState */ });
final settings = QFlutter.settings.current; // textScaleFactor / platformBrightness / alwaysUse24HourFormat
```

## 设计说明

- **单一门面、按需懒加载**：每个子 API 在首次访问时创建。Audio/Video 在构造时注册
  `setMethodCallHandler` 接收宿主推送（`onState`/`onSpectrum`/`onVideoState`），并以广播流暴露。
- **数值约定**：与原生一致，id/尺寸等以 `double` 传递；`getSize`/`setSize` 返回位置列表
  `[width, height]`，已封装为 `dart:ui` 的 `Size`。
- **框架托管通道的安全接入**：`flutter/lifecycle`、`flutter/settings`、`flutter/textinput`
  的入站消息处理器由 Flutter 框架持有。为避免覆盖框架处理器导致文本输入/生命周期/设置失效：
  - `lifecycle` 通过框架的 `AppLifecycleListener` 观察状态，不重新处理原始通道；
  - `settings` 读取框架已应用到 `PlatformDispatcher` 的值，并用**追加式** `WidgetsBindingObserver`
    监听变化，不替换框架处理器；
  - `textInput` 仅暴露出站命令，不安装入站处理器。
  - `mouseCursor` 为出站调用，框架不持有其入站处理器，可安全直接调用。
- **与 `qflutter_window` 的关系**：`QFlutter.window` 提供等价能力，应用可逐步从
  `QFlutterWindow` 迁移到统一门面；现有 `qflutter_window` 仍可用，不受影响。