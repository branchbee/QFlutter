# QFlutter

**中文** | 用 Qt 6 `QWindow` 作为原生窗口，通过 Flutter Embedder C API 在窗口里运行 Flutter 界面的跨平台宿主框架实验项目，支持单引擎多窗口（多视图）。

**English** | An experimental cross-platform host that owns native windows with Qt 6 `QWindow` and runs Flutter UI inside them through the Flutter Embedder C API, with single-engine multi-window (multi-view) support.

![QFlutter running on Windows](docs/gifs/01_launch_interaction.gif)

---

## 简介 / Overview

**中文**

- Qt `QWindow` 负责窗口创建、尺寸变化、DPI 与鼠标/滚轮输入；
- Flutter Engine 通过 Embedder API（OpenGL 后端）渲染到同一个窗口表面；
- Flutter 视图尺寸与原生客户区实时同步，窗口缩放/最大化时画面始终铺满窗口；
- 单个 Flutter Engine 通过 `FlutterEngineAddView` / `FlutterEngineRemoveView` 与 `FlutterCompositor` 驱动多个原生窗口，每个窗口拥有独立的 `FlutterView`、事件与 DPI；
- 构建时自动把引擎库、ICU 数据和 `flutter_assets` 复制到可执行文件旁边，启动时自动查找；
- 支持两种 Dart 运行模式：JIT（`kernel_blob.bin`）与 AOT（`app.so` 预编译快照），通过 `--mode auto|jit|aot` 选择。

**English**

- Qt `QWindow` owns the native window, resize/DPI handling and mouse/wheel input;
- Flutter Engine renders into the same window surface via the Embedder API (OpenGL backend);
- Flutter's view metrics stay in sync with the native client area, so the frame always fills the window on resize/maximize;
- One Flutter Engine drives multiple native windows via `FlutterEngineAddView` / `FlutterEngineRemoveView` and a `FlutterCompositor`; every window has its own `FlutterView`, input events and DPI;
- Engine library, ICU data and `flutter_assets` are copied beside the executable at build time and auto-detected at startup;
- Two Dart launch modes: JIT (`kernel_blob.bin`) and AOT (precompiled `app.so` snapshot), selected with `--mode auto|jit|aot`.

## 功能演示 / Feature demos

> 以下动图均由脚本驱动真实的 `QFlutter.exe` 并逐帧截取窗口画面合成（文字与状态均来自实际运行）。

**启动与主窗口交互 / Launch & main-window interaction**

![Launch and main-window interaction](docs/gifs/01_launch_interaction.gif)

Flutter 画面铺满 Qt `QWindow`；鼠标悬停（`New Window` 按钮高亮）与点击（FAB 计数 0 → 3）通过 Qt 指针事件送入引擎。

Flutter content fills the Qt `QWindow`; hover (the `New Window` button highlights) and clicks (FAB counter 0 → 3) are delivered to the engine as Qt pointer events.

**窗口控制与视图铺满 / Window controls & fill-on-resize**

![Window controls](docs/gifs/02_window_controls.gif)

通过 `qflutter_window` 插件依次调用 `setSize(900, 600)`、`setSize(1280, 800)`、`center()`，再双击标题栏最大化/还原；每次窗口尺寸变化后 Flutter 视图重新布局并铺满客户区，界面上的 `Window size` 文本同步更新。

The `qflutter_window` plugin calls `setSize(900, 600)`, `setSize(1280, 800)` and `center()`, then the title bar is double-clicked to maximize/restore; after every size change the Flutter view re-lays out to fill the client area and the on-screen `Window size` text updates.

**单引擎多窗口 / One engine, multiple windows**

![Single engine multi-window](docs/gifs/03_multi_window.gif)

主窗口（View 0，紫色）点击 `New Window` 创建副窗口（View 1、View 2，橙色主题）；三个窗口共享同一个引擎但各自拥有独立页面树与计数器；在副窗口里点 `Close Window` 会调用 `FlutterEngineRemoveView` 移除对应视图并销毁窗口，主窗口仍可继续交互。

`New Window` in the main window (View 0, purple) creates secondary windows (View 1 and View 2, orange theme). All windows share one engine but each keeps its own widget tree and counter; `Close Window` in a secondary window calls `FlutterEngineRemoveView`, removes that view and destroys the window, while the main window keeps running.

**运行日志 / Runtime log**

![Runtime log](docs/gifs/04_logs_lifecycle.gif)

`logD/logI/logW/logE` 输出的真实日志：从 JIT 启动、引擎就绪、`view added 1`、`view removed 1`，到关闭主窗口后的引擎停止与 `exit code 0`；不同模块（`app` / `engine` / `view` / `window` / `platform`）用不同颜色区分。

Real output of `logD/logI/logW/logE`: JIT startup, engine ready, `view added 1`, `view removed 1`, and after closing the main window the engine shutdown and `exit code 0`; each module (`app` / `engine` / `view` / `window` / `platform`) has its own colour.

## 架构 / Architecture

```
QFlutterApplication        应用入口、全局配置、生命周期
        │
FlutterEngineManager       Engine 创建、运行、停止、资源管理
        │
┌───────────────────────┬────────────────────────┐
FlutterViewManager       QtWindowManager
View ID、添加、删除、映射   窗口创建、关闭、激活
├───────────────────────┼────────────────────────┤
FlutterRenderer          FlutterTaskRunner
OpenGL、Compositor、FBO   Platform Thread、任务队列
├───────────────────────┼────────────────────────┤
FlutterVsyncScheduler    FlutterPlatformChannel
显示刷新率 VSync 定时      MethodChannel、消息编解码
└───────────────────────┴────────────────────────┘
```

**中文**

按职责拆分为逻辑模块（同一可执行文件内，各自独立的 `.h/.cpp`）：

| 模块 | 职责 |
|---|---|
| `QFlutterApplication` | 应用入口与组装根：解析 `--assets` / `--mode` / `--app-so` / `--icu` 配置、自动识别 JIT/AOT 资源、创建主窗口、在窗口 expose 后启动引擎、关闭时停止并释放资源 |
| `FlutterEngineManager` | 持有 `FlutterEngine` 句柄与 AOT 数据句柄，负责两阶段启动与关闭（AOT 模式下创建/释放 `FlutterEngineAOTData`），并统一提供发送窗口指标、焦点、指针事件和平台消息响应的接口 |
| `FlutterViewManager` | 维护视图表（`viewId -> QtWindow`）、分配 `viewId`、调用 `FlutterEngineAddView` / `FlutterEngineRemoveView`，按视图派发事件 |
| `QtWindowManager` | 创建 / 显示 / 激活 / 销毁原生 `QtWindow`，提供缩放、最小尺寸、居中操作 |
| `FlutterRenderer` | 管理共享 OpenGL 上下文与离屏表面，实现 `FlutterCompositor`：FBO backing store 创建/回收、`present_view` blit 与 `swapBuffers`；上下文格式设 `swapInterval = 0`（不阻塞等垂直同步，帧节奏只由 `FlutterVsyncScheduler` 控制） |
| `FlutterTaskRunner` | 用 Qt 事件循环驱动平台任务队列（`FlutterEngineRunTask`） |
| `FlutterVsyncScheduler` | 帧调度：按主窗口所在屏幕的 `QScreen::refreshRate()` 生成 vsync 时间网格，独立 vsync 线程用高精度等待（Windows 高分辨率可等待定时器）计时，在下一个刷新边界回到平台（GUI）线程调用 `FlutterEngineOnVsync`；屏幕切换/刷新率变化时自动更新，关闭时归还所有未返回的 baton |
| `FlutterPlatformChannel` | 平台通道通用调度层：解码 StandardMethodCodec 方法调用、按通道名路由到已加载插件、回发响应（不包含具体业务） |
| `PluginLoader` | 插件加载器：创建并初始化内置插件、按 MethodChannel 名建立索引、卸载时统一释放 |
| `WindowPlugin` | 插件类：实现 `qflutter/window` 通道（`getSize` / `setSize` / `setMinSize` / `center` / `createWindow` / `closeWindow`） |
| `TextInputPlugin` | 键盘 / 文本输入（IME）插件：实现 `flutter/textinput` 通道（JSONMethodCodec），处理 `setClient` / `show` / `hide` / `setEditingState` / `setCaretRect` / `setEditableSizeAndTransform`，回推 `updateEditingState` / `performAction`，并把导航键与修饰键转发给框架（`FlutterEngineSendKeyEvent` + `flutter/keyevent` 原始键事件）；按键事件覆盖所有宿主窗口（不仅是挂载了文本输入框的窗口），普通控件、快捷键与游戏也能收到键盘输入 |
| `MouseCursorPlugin` | 鼠标光标插件：实现 `flutter/mousecursor` 通道（StandardMethodCodec），处理 `activateSystemCursor`，把框架 `SystemMouseCursors` 的 kind（`click` / `text` / `grab` / `resize*` 等）映射为 `Qt::CursorShape`，按 device（即 viewId）调用 `QWindow::setCursor`，使按钮悬停变手型、文本框变 I 型光标等 |
| `LifecyclePlugin` | 应用生命周期插件：实现 `flutter/lifecycle` 通道（StringCodec），监听所有 `QtWindow` 的可见/最小化/焦点状态，通过 `AppLifecycleTracker` 计算应用状态（有焦点→`resumed`、仅可见→`inactive`、全部隐藏/最小化→`hidden`），在下一事件循环轮次合并发送 `AppLifecycleState.*`，避免窗口间切换焦点时出现瞬态 `inactive`；引擎启动时推送初始状态 |
| `SettingsPlugin` | 系统设置插件：实现 `flutter/settings` 通道（JSONMessageCodec），按 Windows 嵌入器语义读取系统深浅色（`AppsUseLightTheme` / 高对比度窗口亮度）、无障碍文字缩放（`TextScaleFactor`）与 24 小时制（`LOCALE_STIMEFORMAT`），编码为 `{textScaleFactor, alwaysUse24HourFormat, platformBrightness}` JSON 推送给引擎；引擎启动时发送并在值变化时每秒轮询重发 |
| `StandardMessageCodec` / `JSONMessageCodec` | 通用消息编解码器：完整实现 Dart `StandardMessageCodec`（null / bool / int32 / int64 / float64 / String / Uint8List / Int32List / Int64List / Float32List / Float64List / List / Map（任意键），含对齐与小端字节序）与 `JSONMessageCodec`（UTF-8 JSON，保留 int/double 与 -0.0 区分，校验非法 UTF-8 / JSON），顶层 null 按 Dart 约定编码为 null 消息 |
| `CodecTestPlugin` | 编解码测试插件：为 `qflutter/codec/standard`（StandardMessageCodec）与 `qflutter/codec/json`（JSONMessageCodec）两个 BasicMessageChannel 提供回显（解码来包后按对应编码回发），配合测试页验证宿主与 Dart 编解码互通 |
| `FlutterPlugin` / `FlutterMethodCodec` / `FlutterJSONMethodCodec` | 插件基类，以及基于 `StandardMessageCodec` 流式 `Reader` / `Writer` 的 `StandardMethodCodec`（`FlutterMethodCall` 保留完整 `FlutterValue` 参数并提供 `number` / `string` / `boolean` 等兼容访问器）与基于 `JSONMessageCodec` 的 `JSONMethodCodec` |

模块通过 `FlutterEngineBaton`（传给 `FlutterEngineInitialize` 的 `user_data`）把引擎回调路由到对应模块。

**English**

The host is split into logical modules (separate `.h/.cpp` files in one executable):

| Module | Responsibility |
|---|---|
| `QFlutterApplication` | Entry point and composition root: parses `--assets` / `--mode` / `--app-so` / `--icu`, auto-detects JIT/AOT resources, creates the main window, starts the engine once exposed, stops and releases resources on exit |
| `FlutterEngineManager` | Owns the `FlutterEngine` handle and the AOT data handle, performs two-phase start/stop (creates/releases `FlutterEngineAOTData` in AOT mode), and is the single entry point for metrics, focus, pointer events and platform message responses |
| `FlutterViewManager` | Keeps the view table (`viewId -> QtWindow`), allocates view ids, calls `FlutterEngineAddView` / `FlutterEngineRemoveView` and routes per-view events |
| `QtWindowManager` | Creates / shows / activates / destroys native `QtWindow`s and provides resize, minimum-size and center operations |
| `FlutterRenderer` | Owns the shared OpenGL contexts and offscreen surfaces and implements the `FlutterCompositor`: FBO backing store create/collect, `present_view` blit and `swapBuffers`; the context format sets `swapInterval = 0` so swaps never block on vblank (frame pacing is owned by `FlutterVsyncScheduler` only) |
| `FlutterTaskRunner` | Drives the platform task queue from the Qt event loop (`FlutterEngineRunTask`) |
| `FlutterVsyncScheduler` | Frame scheduling: builds a vsync timeline grid from the main window screen's `QScreen::refreshRate()`, a dedicated vsync thread waits with a high-resolution timer (Windows high-resolution waitable timer), and batons are returned on the platform (GUI) thread via `FlutterEngineOnVsync` at the next refresh boundary; follows screen/refresh-rate changes and returns outstanding batons on shutdown |
| `FlutterPlatformChannel` | Generic platform channel dispatcher: decodes StandardMethodCodec calls, routes them by channel name to the loaded plugin and sends the reply (no feature logic) |
| `PluginLoader` | Plugin loader: creates and initializes built-in plugins, indexes them by MethodChannel name and releases them on unload |
| `WindowPlugin` | Plugin class implementing the `qflutter/window` channel (`getSize` / `setSize` / `setMinSize` / `center` / `createWindow` / `closeWindow`) |
| `TextInputPlugin` | Keyboard / text input (IME) plugin implementing the `flutter/textinput` channel (JSONMethodCodec): handles `setClient` / `show` / `hide` / `setEditingState` / `setCaretRect` / `setEditableSizeAndTransform`, pushes `updateEditingState` / `performAction` back to Dart, and forwards navigation/modifier keys to the framework (`FlutterEngineSendKeyEvent` + raw `flutter/keyevent` key messages); key events are forwarded for every host window, not only the window with an active text input client, so plain widgets, shortcuts and games receive keyboard input too |
| `MouseCursorPlugin` | Mouse cursor plugin implementing the `flutter/mousecursor` channel (StandardMethodCodec): handles `activateSystemCursor`, maps the framework's `SystemMouseCursors` kind (`click` / `text` / `grab` / `resize*`, ...) to a `Qt::CursorShape` and applies it per device (the view id) via `QWindow::setCursor`, so hovering a button shows a hand cursor, a text field an I-beam, etc. |
| `LifecyclePlugin` | Application lifecycle plugin implementing the `flutter/lifecycle` channel (StringCodec): watches every `QtWindow`'s visible/minimized/focus state, derives the app state through `AppLifecycleTracker` (focused -> `resumed`, visible only -> `inactive`, all hidden/minimized -> `hidden`) and pushes `AppLifecycleState.*` coalesced on the next event-loop turn so switching focus between the app's windows does not emit a transient `inactive`; sends the initial state when the engine starts |
| `SettingsPlugin` | System settings plugin implementing the `flutter/settings` channel (JSONMessageCodec): reads the Windows light/dark preference (`AppsUseLightTheme` / high-contrast window luminance), accessibility text scale (`TextScaleFactor`) and 24-hour clock (`LOCALE_STIMEFORMAT`) like the Windows embedder, encodes them as the `{textScaleFactor, alwaysUse24HourFormat, platformBrightness}` JSON object the engine expects, sends them when the engine starts and re-sends on change (polled once per second) |
| `StandardMessageCodec` / `JSONMessageCodec` | General message codecs: full host implementations of Dart's `StandardMessageCodec` (null / bool / int32 / int64 / float64 / String / Uint8List / Int32List / Int64List / Float32List / Float64List / List / Map with arbitrary keys, including alignment and little-endian layout) and `JSONMessageCodec` (UTF-8 JSON preserving int vs double and -0.0, rejecting invalid UTF-8 / JSON); top-level null follows Dart's convention and encodes as a null message |
| `CodecTestPlugin` | Codec test plugin: echo plugins for two BasicMessageChannels, `qflutter/codec/standard` (StandardMessageCodec) and `qflutter/codec/json` (JSONMessageCodec), which decode each incoming message and re-encode the value with the matching codec; paired with the codec test page to verify host <-> Dart interoperability |
| `FlutterPlugin` / `FlutterMethodCodec` / `FlutterJSONMethodCodec` | Plugin base class plus `StandardMethodCodec` built on `StandardMessageCodec`'s streaming `Reader` / `Writer` (`FlutterMethodCall` keeps the full `FlutterValue` arguments and provides compatible `number` / `string` / `boolean` accessors) and `JSONMethodCodec` built on `JSONMessageCodec` |

Engine callbacks are routed to the owning module through `FlutterEngineBaton` (the `user_data` passed to `FlutterEngineInitialize`).

## 多窗口方案 / Multi-window design

![QFlutter multi-window](docs/gifs/03_multi_window.gif)

**中文**

- **单引擎多视图**：主窗口使用引擎的隐式视图 `0`，副窗口通过 `FlutterEngineAddView` 分配新 `viewId` 注册视图，关闭时调用 `FlutterEngineRemoveView` 移除。
- **viewId 作为关联键**：每个 `QtWindow` 持有自己的 `viewId`，`FlutterViewManager` 维护 `viewId -> QtWindow` 的视图表；窗口尺寸/DPI、指针、焦点事件都带上对应 `viewId` 发给引擎。
- **合成渲染**：使用 `FlutterCompositor` 为每个视图创建 OpenGL FBO backing store；`present_view_callback` 按 `view_id` 找到对应窗口，`makeCurrent` 后把视图画面 blit 到窗口默认帧缓冲并 `swapBuffers`，再切回离屏上下文。
- **Dart 侧页面**：`runWidget` + `ViewCollection` 遍历 `PlatformDispatcher.views`，每个 `FlutterView` 用 `View(key: ValueKey(viewId), view: view)` 包裹一棵独立页面树（示例中主窗口为紫色简洁布局，副窗口为橙色卡片布局，便于区分）。
- **插件操作**：`qflutter_window` 的 `openWindow` / `closeWindow` 创建、关闭副窗口；`getSize` / `setSize` / `setMinSize` / `center` 支持 `viewId` 指定目标窗口。关闭副窗口会移除对应视图并销毁窗口，关闭主窗口会停止引擎并清理所有副窗口。

```dart
ViewCollection(
  views: [
    for (final view in views)
      View(
        key: ValueKey<int>(view.viewId),
        view: view,
        child: FlutterDemoWindow(viewId: view.viewId),
      ),
  ],
)
```

**English**

- **One engine, many views**: the main window uses the engine's implicit view `0`; each secondary window registers a new view through `FlutterEngineAddView` with a fresh view id and is removed with `FlutterEngineRemoveView`.
- **`viewId` is the join key**: every `QtWindow` stores its own view id and `FlutterViewManager` keeps a `viewId -> QtWindow` table; metrics/DPI, pointer and focus events all carry that view id back to the engine.
- **Compositing**: a `FlutterCompositor` creates an OpenGL FBO backing store per view; `present_view_callback` looks up the window by `view_id`, calls `makeCurrent`, blits the view's layers into the window's default framebuffer, swaps buffers and restores the offscreen context.
- **Dart pages**: `runWidget` + `ViewCollection` iterates `PlatformDispatcher.views` and wraps each `FlutterView` in a `View(key: ValueKey(viewId), view: view, ...)` with its own widget tree (the demo uses a plain purple layout for the main window and an orange card layout for secondary windows so they are easy to tell apart).
- **Plugin**: `qflutter_window` exposes `openWindow` / `closeWindow` and accepts `viewId` in `getSize` / `setSize` / `setMinSize` / `center`. Closing a secondary window removes its view and destroys the window; closing the main window stops the engine and cleans up all secondary windows.

## 项目结构 / Project layout

```
QFlutter/
├── include/                         # 公共头文件 (public headers)
│   ├── QFlutterApplication.h        # 应用入口、全局配置、生命周期 (application & lifecycle)
│   ├── FlutterEngineManager.h       # 引擎创建、运行、停止、资源管理 (engine lifecycle)
│   ├── FlutterViewManager.h         # View ID、添加/删除、视图窗口映射 (view registry)
│   ├── QtWindowManager.h            # 窗口创建、关闭、激活与几何操作 (window management)
│   ├── FlutterRenderer.h            # OpenGL、Compositor、FBO (renderer & compositor)
│   ├── FlutterTaskRunner.h          # Platform Thread、任务队列 (task runner)
│   ├── FlutterVsyncScheduler.h      # 显示刷新率 VSync 调度 (vsync scheduler)
│   ├── FlutterPlatformChannel.h     # 平台通道调度层 (channel dispatcher)
│   ├── QtWindow.h                   # QWindow 子类：事件与指针输入 (window & input)
│   ├── plugins/
│   │   ├── FlutterPlugin.h          # 插件基类与宿主上下文 (plugin interface)
│   │   ├── FlutterMethodCodec.h     # StandardMethodCodec 基于 StandardMessageCodec (method codec)
│   │   ├── FlutterJSONMethodCodec.h # JSONMethodCodec 基于 JSONMessageCodec (JSON method codec)
│   │   ├── StandardMessageCodec.h   # StandardMessageCodec 值模型与流式 Reader/Writer (message codec)
│   │   ├── JSONMessageCodec.h       # JSONMessageCodec 编解码 (JSON message codec)
│   │   ├── PluginLoader.h           # 插件加载器 (plugin loader)
│   │   ├── WindowPlugin.h           # qflutter/window 插件 (window plugin)
│   │   ├── TextInputPlugin.h        # 键盘/文本输入（IME）插件 (text input plugin)
│   │   ├── MouseCursorPlugin.h      # flutter/mousecursor 鼠标光标插件 (mouse cursor plugin)
│   │   ├── LifecyclePlugin.h        # flutter/lifecycle 应用生命周期插件 (app lifecycle plugin)
│   │   ├── SettingsPlugin.h         # flutter/settings 系统设置插件 (system settings plugin)
│   │   ├── AppLifecycle.h           # 应用生命周期状态与窗口跟踪 (lifecycle state tracker)
│   │   ├── SystemSettings.h         # 系统设置值与 flutter/settings JSON 编码 (settings payload)
│   │   └── CodecTestPlugin.h        # 编解码回显测试插件 (codec test plugin)
│   └── log/
│       └── log.h                    # 日志模块接口：logD/logI/logW/logE (logging API)
├── src/                             # 源码实现 (implementations)
│   ├── main.cpp                     # 入口：创建 QGuiApplication 与 QFlutterApplication
│   ├── QFlutterApplication.cpp
│   ├── FlutterEngineManager.cpp
│   ├── FlutterViewManager.cpp
│   ├── QtWindowManager.cpp
│   ├── FlutterRenderer.cpp
│   ├── FlutterTaskRunner.cpp
│   ├── FlutterVsyncScheduler.cpp
│   ├── FlutterPlatformChannel.cpp
│   ├── QtWindow.cpp
│   ├── plugins/
│   │   ├── FlutterMethodCodec.cpp
│   │   ├── FlutterJSONMethodCodec.cpp   # JSON 方法通道信封 (JSON method codec)
│   │   ├── StandardMessageCodec.cpp     # 标准二进制消息编解码 (standard message codec)
│   │   ├── JSONMessageCodec.cpp         # UTF-8 JSON 消息编解码 (JSON message codec)
│   │   ├── PluginLoader.cpp
│   │   ├── WindowPlugin.cpp
│   │   ├── TextInputPlugin.cpp          # 插件实现 (plugin implementation)
│   │   ├── MouseCursorPlugin.cpp        # 鼠标光标插件 (mouse cursor plugin)
│   │   ├── LifecyclePlugin.cpp          # 应用生命周期插件 (app lifecycle plugin)
│   │   ├── SettingsPlugin.cpp           # 系统设置插件 (system settings plugin)
│   │   ├── AppLifecycle.cpp             # 生命周期状态跟踪 (lifecycle state tracker)
│   │   ├── SystemSettings.cpp           # flutter/settings JSON 编码 (settings payload)
│   │   └── CodecTestPlugin.cpp          # 编解码回显测试插件 (codec test plugin)
│   └── log/
│       └── log.cpp                  # 日志模块实现 (logging implementation)
├── flutter_app/               # Flutter 示例工程 (demo Flutter app)
│   ├── lib/games/brick_breaker/  # Flame 打砖块小游戏，改编自 MIT 开源 brick_breaker (Brick Breaker mini game adapted from MIT brick_breaker)
│   └── test/brick_breaker_test.dart # 游戏规则与 GameWidget 测试 (game rules + GameWidget tests)
├── plugins/qflutter_window/   # 窗口大小控制插件 (window size plugin)
├── tests/
│   ├── codec_tests.cpp        # 编解码单元测试：qflutter_codec_tests (codec unit tests)
│   └── plugin_tests.cpp       # 生命周期/设置单元测试：qflutter_plugin_tests (plugin unit tests)
├── flutter_embedder_sdk/      # include/embedder.h + lib/windows-x64/debug/{flutter_engine.dll, icudtl.dat}
├── docs/
│   └── gifs/                       # 功能演示动图 (feature demo GIFs)
│       ├── 01_launch_interaction.gif   # 启动与主窗口交互 (launch & interaction)
│       ├── 02_window_controls.gif      # 窗口缩放/居中/最大化 (window controls)
│       ├── 03_multi_window.gif         # 单引擎多窗口 (multi-window)
│       └── 04_logs_lifecycle.gif       # 运行日志与生命周期 (runtime log)
└── CMakeLists.txt
```

## 依赖 / Requirements

- CMake 3.24+
- Qt 6.5+（Core、Gui、OpenGL 模块）
- C++17 编译器（Windows 下使用 MinGW 64-bit）
- Flutter SDK（用于构建 Dart bundle）
- Flutter 依赖（`flutter_app/pubspec.yaml`）：`flame` 1.38.x、`flame_forge2d` 0.19.3+7（传递依赖 `forge2d` 0.14.x），首次 `flutter pub get` 自动下载
- `flutter_embedder_sdk/` 中与引擎版本匹配的 `include/embedder.h`、`lib/windows-x64/debug/flutter_engine.dll` 和 `lib/windows-x64/debug/icudtl.dat`（CMake 默认优先查找 `lib/<平台>/<debug|release|profile>/`，找不到时回退到旧的 `lib/` 平铺路径）

## 构建与运行 / Build & Run

**中文**

1. 首次拉取 Dart 依赖（之后无需手动打包）：

   ```bash
   cd flutter_app
   flutter pub get
   ```

   > `cmake --build` 会自动执行 `flutter build bundle` 并同步资源（`qflutter_bundle` + `qflutter_sync_assets` 目标）；
   > 仅当 `pubspec.yaml` / `lib/` 下 Dart 源码变化时才重新打包。flutter 不在 PATH 时可用
   > `-DFLUTTER_EXECUTABLE=<path to flutter>` 指定，或 `-DQFLUTTER_BUILD_BUNDLE=OFF` 关闭自动打包。

2. 配置并编译宿主程序（以 Windows + Qt 6.12.1 MinGW 为例）：

   ```bash
   cmake -S . -B build -G "MinGW Makefiles" \
     -DCMAKE_PREFIX_PATH="D:/software/QT/6.12.1/mingw_64" \
     -DCMAKE_BUILD_TYPE=Debug
   cmake --build build
   ```

3. 运行：

   ```bash
   ./build/QFlutter.exe
   # 也可显式指定资源路径：
   ./build/QFlutter.exe --assets "<path>/flutter_assets" --icu "<path>/icudtl.dat"
   ```

4. AOT 模式（可选，预编译 release 快照）：

   ```bash
   # 生成 build/aot_bundle/windows/app.so 与 build/aot_bundle/flutter_assets
   cd flutter_app
   flutter assemble --output=build/aot_bundle \
     -dTargetPlatform=windows-x64 -dBuildMode=release \
     -dTargetFile=lib/main.dart release_bundle_windows-x64_assets

   # 回到工程根目录重新构建：CMake 会自动把 AOT 包同步到运行目录的 flutter_aot/
   cmake --build build

   # 以 AOT 模式启动
   ./build/Desktop_Qt_6_12_1_MinGW_64_bit_Debug/QFlutter.exe --mode aot
   ```

   - `--mode auto`（默认）：优先使用带 `kernel_blob.bin` 的 JIT 资源，否则在找到 `app.so` 时使用 AOT；
   - `--mode jit` / `--mode aot`：强制指定模式，`--app-so <path>` 可显式指定快照并隐含 AOT；
   - AOT 资源查找顺序：`--assets` / `--app-so` → 可执行文件旁的 `flutter_aot/` → `flutter_app/build/aot_bundle/`。

   > **引擎要求**：`FlutterEngineCreateAOTData` 只能在启用 AOT 的 **release / profile** 引擎构建中调用。
   > 仓库当前自带的 `flutter_embedder_sdk/lib/windows-x64/debug/flutter_engine.dll` 是 debug/JIT 引擎，运行 `--mode aot`
   > 会返回 `kInvalidArguments`（日志提示 `AOT data can only be created in AOT mode`）。要实际运行 AOT，
   > 请将 `flutter_embedder_sdk/lib/windows-x64/debug/flutter_engine.dll`（或 CMake 的 `-DFLUTTER_ENGINE_LIBRARY=<path>`）
   > 换成与 Flutter 3.50.3 引擎版本匹配、导出 C Embedder API 的 AOT 版引擎。AOT 模式实现上通过
   > `FlutterEngineCreateAOTData(kFlutterEngineAOTDataSourceTypeElfPath)` + `FlutterProjectArgs::aot_data`
   > 启动，设置 `shutdown_dart_vm_when_done = true`，停止引擎后调用 `FlutterEngineCollectAOTData` 释放。

**English**

1. Fetch Dart dependencies once (no manual bundling needed afterwards):

   ```bash
   cd flutter_app
   flutter pub get
   ```

   > `cmake --build` runs `flutter build bundle` automatically and syncs the assets
   > (`qflutter_bundle` + `qflutter_sync_assets` targets); it only re-bundles when
   > `pubspec.yaml` or Dart sources under `lib/` change. If flutter is not on PATH, pass
   > `-DFLUTTER_EXECUTABLE=<path to flutter>` or disable with `-DQFLUTTER_BUILD_BUNDLE=OFF`.

2. Configure and build the host (Windows + Qt 6.12.1 MinGW example):

   ```bash
   cmake -S . -B build -G "MinGW Makefiles" \
     -DCMAKE_PREFIX_PATH="D:/software/QT/6.12.1/mingw_64" \
     -DCMAKE_BUILD_TYPE=Debug
   cmake --build build
   ```

3. Run:

   ```bash
   ./build/QFlutter.exe
   # or specify assets/ICU explicitly:
   ./build/QFlutter.exe --assets "<path>/flutter_assets" --icu "<path>/icudtl.dat"
   ```

4. AOT mode (optional, precompiled release snapshot):

   ```bash
   # Produces build/aot_bundle/windows/app.so and build/aot_bundle/flutter_assets
   cd flutter_app
   flutter assemble --output=build/aot_bundle \
     -dTargetPlatform=windows-x64 -dBuildMode=release \
     -dTargetFile=lib/main.dart release_bundle_windows-x64_assets

   # Rebuild from the project root: CMake syncs the AOT bundle into <runtime>/flutter_aot/
   cmake --build build

   # Launch in AOT mode
   ./build/Desktop_Qt_6_12_1_MinGW_64_bit_Debug/QFlutter.exe --mode aot
   ```

   - `--mode auto` (default): prefers JIT assets containing `kernel_blob.bin`, otherwise uses AOT when `app.so` is available;
   - `--mode jit` / `--mode aot`: force a mode; `--app-so <path>` selects the snapshot explicitly and implies AOT;
   - AOT lookup order: `--assets` / `--app-so` → `flutter_aot/` beside the executable → `flutter_app/build/aot_bundle/`.

   > **Engine requirement**: `FlutterEngineCreateAOTData` only succeeds with an AOT-enabled **release / profile**
   > engine build. The bundled `flutter_embedder_sdk/lib/windows-x64/debug/flutter_engine.dll` is a debug/JIT engine; running
   > `--mode aot` with it returns `kInvalidArguments` (`AOT data can only be created in AOT mode`). To run AOT,
   > replace it (or pass `-DFLUTTER_ENGINE_LIBRARY=<path>` to CMake) with an AOT-enabled C-embedder engine matching
   > the Flutter 3.50.3 engine revision. The host creates the snapshot with
   > `FlutterEngineCreateAOTData(kFlutterEngineAOTDataSourceTypeElfPath)`, passes `FlutterProjectArgs::aot_data`
   > with `shutdown_dart_vm_when_done = true`, and calls `FlutterEngineCollectAOTData` after engine shutdown.

> Windows 上可执行 `cmake --build build --target deploy` 调用 `windeployqt`，把 Qt 运行库复制到程序旁边，便于脱离 Qt Creator 直接运行。

## 当前状态 / Status

**已实现 (Implemented)**

- 窗口创建、缩放、最大化、关闭与干净退出
- Flutter 视图铺满窗口，支持 DPI 变化
- 鼠标移动、悬停、按下、松开、滚轮事件
- 自动复制与探测引擎库、ICU、Flutter 资源
- JIT / AOT 双启动模式：`--mode auto|jit|aot`、`--app-so`，AOT 通过 `FlutterEngineCreateAOTData` / `aot_data` / `FlutterEngineCollectAOTData` 管理快照生命周期，CMake 自动同步 `flutter_aot/`（当前引擎 SDK 为 JIT 构建，实际运行 AOT 需替换为 AOT 版引擎）
- 单引擎多窗口：`FlutterEngineAddView` / `FlutterEngineRemoveView` + OpenGL `FlutterCompositor`，支持创建/关闭副窗口、窗口间独立渲染与输入
- 显示刷新率 VSync 调度：`FlutterVsyncScheduler` 按 `QScreen::refreshRate()`（60Hz 实测帧间隔 16.67ms、投递延迟中位数约 0.6ms）生成绝对时间网格，独立线程高精度定时 + GUI 线程投递 `FlutterEngineOnVsync`；OpenGL 上下文 `swapInterval = 0` 只保留单一节流机制；窗口切换显示器/刷新率变化自动跟随，引擎关闭前归还全部 baton
- 模块化架构：`QFlutterApplication` / `FlutterEngineManager` / `FlutterViewManager` / `QtWindowManager` / `FlutterRenderer` / `FlutterTaskRunner` / `FlutterVsyncScheduler` / `FlutterPlatformChannel`
- 插件化平台通道：`FlutterPlugin` 插件基类 + `PluginLoader` 加载器 + `WindowPlugin`（`qflutter/window`）+ `TextInputPlugin`（`flutter/textinput`）+ `MouseCursorPlugin`（`flutter/mousecursor`）+ `LifecyclePlugin`（`flutter/lifecycle`）+ `SettingsPlugin`（`flutter/settings`），新增通道只需实现插件类并在 `PluginLoader::loadBuiltins()` 注册；插件基类提供 `onEngineStarted` / `onEngineStopping` 钩子，供需要向 Dart 推送状态的插件在引擎就绪时发送初始值
- 键盘 / 文本输入（IME）：原生 IME 组合（候选窗定位到 Flutter 光标、密码框 `obscureText`）、英文字符与中文提交、Backspace / Delete / Enter（单行 `done` 提交、多行换行）、方向键 / Home / End / Tab 焦点切换 / Shift 选区 / Ctrl+A·C·X·V（导航与快捷键转发到 Flutter 框架执行）；所有宿主窗口的按键都会转发给 Flutter，普通控件、快捷键与游戏无需激活文本框也能接收键盘输入；`flutter_app/lib/input_test_page.dart` 提供单行 / 多行 / 密码测试页，主窗口 `输入测试窗口 / IME Test` 按钮打开独立子窗口测试
- 鼠标光标：`MouseCursorPlugin` 实现 `flutter/mousecursor` 通道的 `activateSystemCursor`，把框架 `SystemMouseCursors` 的全部 kind 映射为 Qt 光标（`click`→手型、`text`→I 型、`grab`/`grabbing`→抓手、`resize*`→方向/对角箭头、`none`→隐藏等），按 device（即 viewId）对相应窗口 `QWindow::setCursor`，按钮悬停、文本框、拖拽等场景光标随框架切换；`flutter_app/lib/cursor_test_page.dart` 提供逐秒循环全部 kind 的光标测试页（主界面「光标测试 / Cursor Test」按钮打开，或构建时加 `--dart-define=QFLUTTER_CURSOR_TEST=true` 直接作为主页面）
- 应用生命周期与系统设置：`LifecyclePlugin` 监听全部窗口的可见/最小化/焦点变化并通过 `AppLifecycleTracker` 推导 `resumed` / `inactive` / `hidden`，合并同一轮事件后经 `flutter/lifecycle`（StringCodec）发送；`SettingsPlugin` 读取 Windows 深浅色/高对比度、文字缩放与 24 小时制，经 `flutter/settings`（JSONMessageCodec 原始 JSON 对象，由引擎转发到 Dart `PlatformDispatcher`）在启动时及变化时推送。`flutter_app/lib/system_test_page.dart` 测试页（主界面「生命周期/设置 / Lifecycle & Settings」按钮打开）实时显示 Dart 收到的生命周期状态、平台亮度、文字缩放与 24 小时制，并记录生命周期迁移历史；`tests/plugin_tests.cpp`（目标 `qflutter_plugin_tests`）覆盖状态机、消息名称与设置 JSON 编码
- 消息编解码与 BasicMessageChannel：`StandardMessageCodec`（13 种类型标签、8/4 字节对齐、嵌套/类型化数组、任意类型 Map key，并暴露流式 `Reader` / `Writer`）与 `JSONMessageCodec`（UTF-8 JSON，保留 int/double/-0.0，拒绝 NaN/Infinity 与非字符串 Map key）已实现为可复用宿主编解码器；`FlutterMethodCodec` 复用 `StandardMessageCodec` 实现 `StandardMethodCodec`（方法调用解码、0/1 响应信封，`FlutterMethodCall` 保留完整 `FlutterValue` 参数），`FlutterJSONMethodCodec` 基于 `JSONMessageCodec` 实现 JSON 方法通道；`CodecTestPlugin` 提供 `qflutter/codec/standard` 与 `qflutter/codec/json` 两个回显通道，`flutter_app/lib/codec_test_page.dart` 测试页（主界面「编解码测试 / Codec Test」按钮打开）逐项校验 35 个 Standard 用例与 24 个 JSON 用例的往返类型与内容；`tests/codec_tests.cpp`（目标 `qflutter_codec_tests`）覆盖值往返、流式对齐、方法调用/信封字节格式与 JSON 方法通道
- Flutter + Flame 小游戏（打砖块）：`flutter_app/lib/games/brick_breaker/` 改编自 MIT 开源项目 [`ufrshubham/brick_breaker`](https://github.com/ufrshubham/brick_breaker)（许可证与署名见该目录 `LICENSE.md`），使用 Flame 1.38 + flame_forge2d 碰撞物理；支持发球准备、9×6 彩色砖块（分值按行递减）、3 条生命、过关 / 失败判定、击碎砖块后球速递增、挡板反弹角度控制、暂停与重开；鼠标悬停 / 拖拽移动挡板，`A`/`D` 或 `←`/`→` 键盘操作，`空格` 发球，`P` 暂停，`R` 重开；界面包含得分 / 剩余砖块 / 生命 HUD 与发球提示、暂停、胜利、失败卡片；主界面「砖块破坏者小游戏 / Brick Breaker」按钮打开 560×720 独立窗口；`flutter_app/test/brick_breaker_test.dart` 含 7 项规则单测与 6 项 GameWidget 集成测试（含真实物理碰撞破砖）
- 日志模块 `include/log/log.h`：提供 `logD` / `logI` / `logW` / `logE` 函数（分别对应 `qDebug` / `qInfo` / `qWarning` / `qCritical`），统一输出 `[QFlutter][scope] ...`（scope：`app` / `engine` / `view` / `window` / `render` / `platform` / `input`），记录引擎生命周期、视图添加/移除、窗口事件与平台通道调用
- 平台通道示例插件 `qflutter_window`：`getSize` / `setSize` / `setMinSize` / `center`（可指定 `viewId`）、`openWindow` / `closeWindow`

**未完成 (Not yet implemented)**

- 无障碍
- 应用退出请求（`System.requestAppExit`）与 `paused` / `detached` 生命周期状态（桌面端当前只推送 `resumed` / `inactive` / `hidden`）
- Linux / macOS 实测（目前仅在 Windows 上验证）
- 平台视图（platform views）合成；多窗口下的完整焦点/窗口层级 API

## 许可证 / License

未指定。 / Not specified.
