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

## 主要功能 / Main features

**中文**

- **单引擎多窗口**：一个 `FlutterEngine` 通过 `FlutterEngineAddView` / `FlutterEngineRemoveView` + `FlutterCompositor` 驱动多个 Qt `QWindow`，每个窗口拥有独立 `FlutterView`、页面树、DPI 与输入；`qflutter/window` 提供 `openWindow` / `closeWindow` / `getSize` / `setSize` / `setMinSize` / `center`。
- **窗口壳与无边框自绘标题栏**：`qflutter/window` 新增置顶、透明度、全屏、无边框创建、最小化 / 最大化 / 还原、位置与 bounds、多屏列表、原生交互拖拽 `startSystemMove` 与八向缩放 `startSystemResize`，并推送 `onWindowState`；`package:qflutter` 导出 `WindowTitleBar` / `DragToMoveArea` / `WindowControlButtons` / `WindowResizeBorder`，飞书聊天窗口改为 `frameless: true` 自绘标题栏与缩放边框。
- **外部纹理（Texture）**：`TextureManager` + `TexturePlugin` + `TextureDemoRenderer` 在 GUI 线程用 `QPainter` 逐帧绘制 RGBA8888，经引擎光栅线程上传为 OpenGL 外部纹理，显示到 Flutter `Texture` 控件；测试页可切换分辨率（192 / 256 / 320）、帧率（15 / 30 / 60）、暂停 / 重建，并显示原生帧、已提交帧、GL 上传次数与状态。
- **WebView2 离屏外部纹理**：`WebViewTexture` + `WebTexturePlugin` 把无可见窗口的 WebView2 合成到 DirectComposition Visual，用 `Windows.Graphics.Capture` 在 GPU 上捕获，再经 `TextureManager::submitRgbaFrame` 零额外拷贝交给 Flutter `Texture`；首页默认 `https://cn.bing.com/`，支持输入 URL、切回内置演示页、切换纹理尺寸（960×540 / 1280×720 / 640×360）、鼠标移动 / 左右键 / 中键 / 滚轮转发与完整遥测。
- **键盘与 IME 输入**：`TextInputPlugin` 接入系统输入法（组合输入预编辑、候选、选区、密码框、多行换行、Tab 切换焦点），并把按键事件转发给所有宿主窗口（方向键、Shift 选区、Home / End、Ctrl+A/C/X/V 等）。
- **鼠标光标**：`MouseCursorPlugin` 把 `SystemMouseCursors` 映射为 Qt 光标（手型、I 型、缩放箭头、隐藏等）。
- **编解码器**：完整实现 `StandardMessageCodec` 与 `JSONMessageCodec`，内置自测页通过 `qflutter/codec/standard` 与 `qflutter/codec/json` 回显校验（35 + 24 项全部通过）。
- **生命周期与系统设置**：`LifecyclePlugin` + `SettingsPlugin` 同步 `resumed` / `inactive` / `hidden`、系统深浅色、文字缩放与 24 小时制。
- **Flutter + Flame 小游戏**：内置 Brick Breaker（砖块破坏者），包含挡板、多球、道具、暂停与关卡，验证 Flutter 渲染栈在嵌入器上的表现。
- **飞书风格聊天列表**：纯 Flutter 组件复刻飞书桌面端即时消息界面 —— 应用导航栏、消息分组栏（消息 / 未读 / @我 / 单聊 / 群聊 / 话题 / 机器人 / 免打扰，实时计数、可折叠）、会话列表（置顶、群头像九宫格、免打扰红点、未读数、`[有人@我]` / `[草稿]` 高亮、机器人 / 服务台 / 外部标签）与聊天面板（消息气泡、已读回执、表情回应、文件卡片、输入框草稿同步与发送）。
- **音频频谱播放器（Qt Multimedia）**：`AudioPlugin`（`qflutter/audio`）用 `QMediaPlayer` + `QAudioOutput` 播放，并通过 `QAudioBufferOutput` 在播放同时抓取解码后的 PCM；自研 `SpectrumAnalyzer`（2048 点 Hann 窗 radix-2 FFT → 64 个对数频段 30 Hz~16 kHz）每 33 ms 推送频谱、电平与低音能量；Flutter 端 `AudioSpectrumPage` 以 60 Hz `Ticker` + `CustomPainter` 渲染频谱柱（含镜像反射、粒子与频率刻度）、旋转黑胶 / 合成波封面、发光滑块与 LRC 同步歌词（渐变高亮、自动滚动、上下渐隐），支持播放 / 暂停 / 定位 / 音量 / 单曲循环与打开本地音频文件。
- **剪贴板与统一 Dart 封装包**：`ClipboardPlugin`（`qflutter/clipboard`）读写系统剪贴板（文本 / 是否有文本 / 格式列表 / 清空，8 MiB 上限）；`plugins/qflutter/` 包以 `QFlutter.*` 门面统一封装全部宿主插件（窗口、音频、视频、纹理、WebView 纹理、鼠标光标、生命周期、系统设置、文本输入、编解码、剪贴板），`flutter_app/lib` 内所有平台调用均已迁移到该门面；输入测试页新增「复制单行 / 粘贴到多行」剪贴板演示按钮。
- **应用图标**：`resources/app.ico`（多尺寸）编入 `QFlutter.exe`，`resources/qflutter.qrc` 的 PNG 在运行时设为应用 / 窗口图标，并设置独立 AppUserModelID 让所有窗口在任务栏归组显示同一图标；图标由 `resources/render_icon.py` 生成（蓝紫渐变圆角底 + 白色「Q」字标）。
- **运行日志与窗口控制**：分模块彩色日志（`app` / `engine` / `view` / `window` / `platform` 等）、窗口缩放 / 居中 / 最大化、关闭窗口时干净退出。

**English**

- **One engine, multiple windows**: one `FlutterEngine` drives several Qt `QWindow`s through `FlutterEngineAddView` / `FlutterEngineRemoveView` and a `FlutterCompositor`; each window has its own `FlutterView`, widget tree, DPI and input. `qflutter/window` exposes `openWindow` / `closeWindow` / `getSize` / `setSize` / `setMinSize` / `center`.
- **Window shell & frameless custom title bars**: `qflutter/window` adds always-on-top, opacity, full screen, frameless creation, minimize / maximize / restore, position and bounds, multi-screen list, native interactive move `startSystemMove` and eight-way resize `startSystemResize`, plus `onWindowState` pushes; `package:qflutter` ships `WindowTitleBar` / `DragToMoveArea` / `WindowControlButtons` / `WindowResizeBorder`. The Feishu chat window uses `frameless: true` with a self-drawn title bar and resize border.
- **External textures**: `TextureManager` + `TexturePlugin` + `TextureDemoRenderer` paint RGBA8888 frames with `QPainter` on the GUI thread; the engine raster thread uploads them as an OpenGL external texture shown in a Flutter `Texture` widget. The test page switches resolution (192 / 256 / 320), fps (15 / 30 / 60), pause / recreate and reports native frames, submitted frames, GL uploads and state.
- **WebView2 offscreen external texture**: `WebViewTexture` + `WebTexturePlugin` compose a windowless WebView2 into a DirectComposition visual, capture it on the GPU with `Windows.Graphics.Capture` and hand the frame over with zero extra copy via `TextureManager::submitRgbaFrame`. The homepage defaults to `https://cn.bing.com/`; it supports arbitrary URLs, switching back to the bundled demo page, texture sizes (960x540 / 1280x720 / 640x360), mouse move / buttons / wheel forwarding and full telemetry.
- **Keyboard & IME input**: `TextInputPlugin` wires the system IME (pre-edit, candidates, selection, password fields, multiline, Tab focus traversal) and forwards key events to every host window (arrows, Shift selection, Home / End, Ctrl+A/C/X/V, ...).
- **Mouse cursors**: `MouseCursorPlugin` maps `SystemMouseCursors` onto Qt cursors (click, text, resize arrows, none, ...).
- **Codecs**: full `StandardMessageCodec` and `JSONMessageCodec` implementations; the built-in test page round-trips 35 + 24 cases through `qflutter/codec/standard` and `qflutter/codec/json`.
- **Lifecycle & system settings**: `LifecyclePlugin` + `SettingsPlugin` report `resumed` / `inactive` / `hidden`, light / dark theme, text scale factor and 24-hour clock.
- **Flutter + Flame mini game**: a built-in Brick Breaker (paddle, multi-ball, power-ups, pause, levels) exercising the Flutter rendering stack on the embedder.
- **Feishu-style chat list**: a pure-Flutter recreation of the Feishu desktop messenger — app nav rail, message-group rail (消息 / 未读 / @我 / 单聊 / 群聊 / 话题 / 机器人 / 免打扰 with live counts and a collapse toggle), conversation list (pinned section, 2×2 group avatars, muted red dots, unread badges, highlighted `[有人@我]` / `[草稿]` previews, bot / service / external tags) and chat pane (bubbles, read receipts, reactions, file cards, draft-synced composer with send).
- **Audio spectrum player (Qt Multimedia)**: `AudioPlugin` (`qflutter/audio`) plays audio with `QMediaPlayer` + `QAudioOutput` and taps decoded PCM in parallel through `QAudioBufferOutput`; the in-house `SpectrumAnalyzer` (2048-point Hann-windowed radix-2 FFT mapped onto 64 logarithmic bands from 30 Hz to 16 kHz) pushes bands, level and bass energy every 33 ms. On the Flutter side `AudioSpectrumPage` renders with a 60 Hz `Ticker` + `CustomPainter`: spectrum bars with mirrored reflections, particles and frequency ticks, a spinning vinyl / synthwave cover, glowing sliders and LRC-synced lyrics (gradient highlight, auto-scroll, top/bottom fade), plus play / pause / seek / volume / single-track loop and opening local audio files.
- **Clipboard & unified Dart package**: `ClipboardPlugin` (`qflutter/clipboard`) reads/writes the system clipboard (text, has-text, formats, clear, 8 MiB text cap); the `plugins/qflutter/` package exposes every host plugin (window, audio, video, texture, WebView texture, mouse cursor, lifecycle, settings, text input, codec, clipboard) through one `QFlutter.*` facade, and all platform calls under `flutter_app/lib` now go through it; the input test page gained copy-to-clipboard / paste-into-multiline demo buttons.
- **Application icon**: a multi-size `resources/app.ico` is compiled into `QFlutter.exe`, PNG sizes in `resources/qflutter.qrc` become the runtime application / window icon, and a dedicated AppUserModelID groups every window under one taskbar button with that icon; the artwork is generated by `resources/render_icon.py` (blue-indigo gradient squircle with a white "Q" monogram).
- **Logging & window control**: per-module coloured logs, resize / center / maximize and a clean shutdown.

### 截图 / Screenshots

以下截图均由真实 `QFlutter.exe` 运行时截取（1:1 逻辑像素）。All screenshots are captured from the real `QFlutter.exe` at 1:1 logical pixels.

**主窗口与功能入口 / Main window** — 小游戏、纹理测试、WebView 纹理、飞书聊天列表、音频频谱、新窗口、IME、光标、编解码、生命周期 / 设置与窗口尺寸控制。

![Main window](docs/images/01_main_window.png)

**外部纹理测试 / External texture test** — `QPainter` 原生逐帧绘制 → `TextureManager` → 引擎光栅线程上传 OpenGL 外部纹理；遥测实时增长。

![External texture test](docs/images/02_texture_test.png)

**WebView2 离屏外部纹理 / WebView2 offscreen texture** — 默认首页 `https://cn.bing.com/` 在 Flutter `Texture` 中实时渲染并可点击交互；右侧显示 WebView2 版本、像素格式、捕获帧、已提交、GL 上传、回读耗时与帧率等真实遥测（图中为自动 `--no-sandbox` 回退时的运行画面）。

![WebView2 texture](docs/images/03_webview_texture.png)

**砖块破坏者 / Brick Breaker (Flutter + Flame)**

![Brick Breaker](docs/images/04_brick_breaker.png)

**键盘 / IME 输入测试 / Keyboard & IME input test**

![IME input test](docs/images/05_input_ime.png)

**编解码测试 / Codec test** — `StandardMessageCodec` 35 项与 `JSONMessageCodec` 24 项回显校验全部通过。

![Codec test](docs/images/06_codec_test.png)

**生命周期与系统设置 / Lifecycle & settings**

![Lifecycle & settings](docs/images/07_system_test.png)

**飞书风格聊天列表 / Feishu-style chat list** — 应用导航栏 + 消息分组栏 + 会话列表 + 聊天面板四栏布局，选中会话、未读 / @我 / 草稿高亮、免打扰红点、置顶分区与群聊详情。

![Feishu-style chat list](docs/images/08_feishu_chat.png)

**音频频谱播放器 / Audio spectrum player** — Qt Multimedia 播放并抓取 PCM，`SpectrumAnalyzer` 输出 64 段对数频谱；Flutter 侧 60 Hz 实时渲染频谱柱 / 镜像反射 / 粒子、旋转黑胶封面与 LRC 歌词（当前行渐变高亮、逐行自动滚动、上下渐隐），右侧遥测实时显示 LEVEL / BASS / POS。

![Audio spectrum player](docs/images/09_audio_spectrum.png)

> 交互动图见下一节「功能演示 / Feature demos」。

## 功能演示 / Feature demos

> 以下动图均由脚本驱动真实的 `QFlutter.exe` 并逐帧截取窗口画面合成（文字与状态均来自实际运行）。

**启动与主窗口交互 / Launch & main-window interaction**

![Launch and main-window interaction](docs/gifs/01_launch_interaction.gif)

Flutter 画面铺满 Qt `QWindow`；主窗口集中了全部功能入口（小游戏、纹理测试、WebView 纹理、新窗口、IME、光标、编解码、生命周期/设置）与窗口尺寸按钮；鼠标悬停（`New Window` 按钮高亮）与点击（FAB 计数 0 → 3）通过 Qt 指针事件送入引擎。

Flutter content fills the Qt `QWindow`; the main window hosts every feature entry (Brick Breaker, Texture Test, WebView Texture, New Window, IME, Cursor, Codec, Lifecycle/Settings) plus the window size buttons; hover (the `New Window` button highlights) and clicks (FAB counter 0 → 3) are delivered to the engine as Qt pointer events.

**窗口控制与视图铺满 / Window controls & fill-on-resize**

![Window controls](docs/gifs/02_window_controls.gif)

通过 `qflutter_window` 插件依次调用 `setSize(900, 600)`、`setSize(1280, 800)`、再切回 `setSize(900, 600)`；每次尺寸变化后 Flutter 视图重新布局并铺满客户区，界面上的 `Window size` 文本与按钮排布同步更新。

The `qflutter_window` plugin calls `setSize(900, 600)`, `setSize(1280, 800)` and then `setSize(900, 600)` again; after every size change the Flutter view re-lays out to fill the client area and the on-screen `Window size` text and button layout update accordingly.

**单引擎多窗口 / One engine, multiple windows**

![Single engine multi-window](docs/gifs/03_multi_window.gif)

主窗口（View 0，紫色）点击 `New Window` 创建副窗口（View 1，橙色主题，800×600）；两个窗口共享同一个引擎但各自拥有独立页面树与计数器，各自点击 FAB 独立计数；在副窗口点击 `Close Window` 会调用 `FlutterEngineRemoveView` 移除对应视图并销毁窗口，主窗口仍可继续交互。

`New Window` in the main window (View 0, purple) creates a secondary window (View 1, orange theme, 800×600). Both windows share one engine but each keeps its own widget tree and counter, so the FAB increments independently in each; `Close Window` in the secondary window calls `FlutterEngineRemoveView`, removes that view and destroys the window, while the main window keeps running.

**运行日志 / Runtime log**

![Runtime log](docs/gifs/04_logs_lifecycle.gif)

`logD/logI/logW/logE` 输出的真实日志（含 `qflutter/webtexture` 插件）：9 个插件加载、JIT 启动、引擎就绪、`view added 1`、`texture 1 registered`、WebView2 纹理创建 / 捕获 / 导航 / 首帧 GL 上传、`view removed 1`、纹理销毁，到关闭主窗口后的引擎停止与 `exit code 0`；不同模块（`app` / `engine` / `view` / `window` / `render` / `platform`）用不同颜色区分。

Real output of `logD/logI/logW/logE` (including the `qflutter/webtexture` plugin): 9 plugins loaded, JIT startup, engine ready, `view added 1`, `texture 1 registered`, WebView2 texture create / capture / navigation / first GL upload, `view removed 1`, texture destroyed, and after closing the main window the engine shutdown and `exit code 0`; each module (`app` / `engine` / `view` / `window` / `render` / `platform`) has its own colour.

**WebView2 离屏纹理 / WebView2 offscreen texture**

![WebView2 offscreen texture](docs/gifs/05_webview_texture.gif)

点击主窗口 `WebView 纹理 / WebView Texture` 打开 1120×780 窗口：离屏 WebView2 首页加载 `https://cn.bing.com/`（不截屏、不编码图片、无可见浏览器窗口）；鼠标在预览画面上点击「图片」进入必应图片搜索，再点击首张图片打开图片详情，事件经 `SendMouseInput` 转发；右侧遥测实时显示就绪状态、WebView2 版本、捕获帧、已提交帧、GL 上传、回读耗时与捕获帧率。

`WebView 纹理 / WebView Texture` in the main window opens a 1120x780 window: the offscreen WebView2 loads `https://cn.bing.com/` on startup (no screen capture, no image encoding, no visible browser window). Clicking "图片" in the preview navigates to Bing image search and clicking the first result opens the image detail overlay; pointer events are forwarded through `SendMouseInput`. The telemetry panel on the right shows readiness, WebView2 version, pool/submitted frames, GL uploads, readback time and capture fps live.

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
| `FlutterEngineManager` | 持有 `FlutterEngine` 句柄与 AOT 数据句柄，负责两阶段启动与关闭（AOT 模式下创建/释放 `FlutterEngineAOTData`），并统一提供发送窗口指标、焦点、指针事件和平台消息响应的接口，以及外部纹理的注册 / 注销 / 标记新帧接口（`FlutterEngineRegisterExternalTexture` / `UnregisterExternalTexture` / `MarkExternalTextureFrameAvailable`） |
| `FlutterViewManager` | 维护视图表（`viewId -> QtWindow`）、分配 `viewId`、调用 `FlutterEngineAddView` / `FlutterEngineRemoveView`，按视图派发事件 |
| `QtWindowManager` | 创建 / 显示 / 激活 / 销毁原生 `QtWindow`，提供缩放、最小尺寸、居中操作 |
| `FlutterRenderer` | 管理共享 OpenGL 上下文与离屏表面，实现 `FlutterCompositor`：FBO backing store 创建/回收、`present_view` blit 与 `swapBuffers`；上下文格式设 `swapInterval = 0`（不阻塞等垂直同步，帧节奏只由 `FlutterVsyncScheduler` 控制）；挂接 `gl_external_texture_frame_callback` 把外部纹理帧回调路由到 `TextureManager`，并提供在 GUI 线程共享上下文上删除 GL 纹理的 `deleteTexture` |
| `TextureManager` / `TextureFrame` | 外部纹理核心服务：维护 `textureId -> 帧缓冲` 表，向生产者暴露 `createTexture` / `updateTexture` / `destroyTexture`（GUI 线程）；`updateTexture` 用 `TextureFrame::packRgba` 校验并紧致打包 RGBA8888 帧（尺寸 1..4096、支持带行跨度输入）后通知引擎。引擎光栅线程在 `gl_external_texture_frame_callback` 中调用 `frameCallback`，按需在 OpenGL 上下文内创建/更新 GL 纹理并保存/恢复 GL 状态（纹理单元、绑定、`GL_UNPACK_ALIGNMENT`），返回 `FlutterOpenGLTexture`；卸载时在共享上下文释放 GL 纹理。任意能产出 RGBA8888 像素的原生源（`QPainter`/`QImage`、视频/摄像头帧、`QWidget` 抓图）都可复用这条管线 |
| `FlutterTaskRunner` | 用 Qt 事件循环驱动平台任务队列（`FlutterEngineRunTask`） |
| `FlutterVsyncScheduler` | 帧调度：按主窗口所在屏幕的 `QScreen::refreshRate()` 生成 vsync 时间网格，独立 vsync 线程用高精度等待（Windows 高分辨率可等待定时器）计时，在下一个刷新边界回到平台（GUI）线程调用 `FlutterEngineOnVsync`；屏幕切换/刷新率变化时自动更新，关闭时归还所有未返回的 baton |
| `FlutterPlatformChannel` | 平台通道通用调度层：解码 StandardMethodCodec 方法调用、按通道名路由到已加载插件、回发响应（不包含具体业务） |
| `PluginLoader` | 插件加载器：创建并初始化内置插件、按 MethodChannel 名建立索引、卸载时统一释放 |
| `WindowPlugin` | 插件类：实现 `qflutter/window` 通道（`getSize` / `setSize` / `setMinSize` / `center` / `createWindow` / `closeWindow`） |
| `TextInputPlugin` | 键盘 / 文本输入（IME）插件：实现 `flutter/textinput` 通道（JSONMethodCodec），处理 `setClient` / `show` / `hide` / `setEditingState` / `setCaretRect` / `setEditableSizeAndTransform`，回推 `updateEditingState` / `performAction`，并把导航键与修饰键转发给框架（`FlutterEngineSendKeyEvent` + `flutter/keyevent` 原始键事件）；按键事件覆盖所有宿主窗口（不仅是挂载了文本输入框的窗口），普通控件、快捷键与游戏也能收到键盘输入 |
| `MouseCursorPlugin` | 鼠标光标插件：实现 `flutter/mousecursor` 通道（StandardMethodCodec），处理 `activateSystemCursor`，把框架 `SystemMouseCursors` 的 kind（`click` / `text` / `grab` / `resize*` 等）映射为 `Qt::CursorShape`，按 device（即 viewId）调用 `QWindow::setCursor`，使按钮悬停变手型、文本框变 I 型光标等 |
| `LifecyclePlugin` | 应用生命周期插件：实现 `flutter/lifecycle` 通道（StringCodec），监听所有 `QtWindow` 的可见/最小化/焦点状态，通过 `AppLifecycleTracker` 计算应用状态（有焦点→`resumed`、仅可见→`inactive`、全部隐藏/最小化→`hidden`），在下一事件循环轮次合并发送 `AppLifecycleState.*`，避免窗口间切换焦点时出现瞬态 `inactive`；引擎启动时推送初始状态 |
| `SettingsPlugin` | 系统设置插件：实现 `flutter/settings` 通道（JSONMessageCodec），按 Windows 嵌入器语义读取系统深浅色（`AppsUseLightTheme` / 高对比度窗口亮度）、无障碍文字缩放（`TextScaleFactor`）与 24 小时制（`LOCALE_STIMEFORMAT`），编码为 `{textScaleFactor, alwaysUse24HourFormat, platformBrightness}` JSON 推送给引擎；引擎启动时发送并在值变化时每秒轮询重发 |
| `TexturePlugin` / `TextureDemoRenderer` | 外部纹理演示插件：实现 `qflutter/texture` 通道（`createTexture` / `destroyTexture` / `setPlaying` / `getInfo`，默认 256×256、30fps，尺寸 16..1024、帧率 1..120），每个纹理由 GUI 线程 `QTimer` 驱动，`TextureDemoRenderer` 用 `QPainter` 绘制动画帧（星环、旋转光带、轨道光点、扫描线、原生文字与帧号）到 `QImage(RGBA8888)`，再经 `TextureManager` 显示到 Flutter `Texture(textureId: id)`；停止引擎前在 `onEngineStopping` 中停止计时器并注销全部纹理 |
| `WebViewTexture` / `WebTexturePlugin` | WebView2 离屏外部纹理：动态加载 `WebView2Loader.dll`，用 `ICoreWebView2Environment3::CreateCoreWebView2CompositionController` 在隐藏宿主窗口上创建离屏 WebView2（无可见浏览器窗口），把 WebView2 Visual 挂到 WinRT DirectComposition `ContainerVisual`（`RasterizationScale=1`、`BoundsMode=USE_RAW_PIXELS`，1 CSS px = 1 捕获像素），再用 `Windows.Graphics.Capture` 的 `GraphicsCaptureItem::CreateFromVisual` + `Direct3D11CaptureFramePool`（RGBA8、2 缓冲）在 GPU 上捕获；GUI 线程 4ms `QTimer` 轮询 `TryGetNextFrame`（不做事件回调跨线程封送），D3D11 staging 纹理 `CopyResource` + `Map` 回读（仅 BGRA8 时顺带 swizzle），紧密 RGBA8888 经 `TextureManager::submitRgbaFrame` 零额外拷贝移交引擎光栅线程上传 OpenGL；`qflutter/webtexture` 通道提供 `createWebTexture` / `destroyWebTexture` / `loadUrl` / `loadHtml` / `sendMouse` / `getInfo`，鼠标移动/按键/滚轮用 `SendMouseInput` 转发（纹理像素坐标）。受限环境中沙箱渲染进程无法启动时自动以 `--no-sandbox` + 独立用户数据目录重试一次并记录 `sandboxFallback`；全程不编码 PNG/JPEG、不截屏、不创建屏幕窗口 |
| `StandardMessageCodec` / `JSONMessageCodec` | 通用消息编解码器：完整实现 Dart `StandardMessageCodec`（null / bool / int32 / int64 / float64 / String / Uint8List / Int32List / Int64List / Float32List / Float64List / List / Map（任意键），含对齐与小端字节序）与 `JSONMessageCodec`（UTF-8 JSON，保留 int/double 与 -0.0 区分，校验非法 UTF-8 / JSON），顶层 null 按 Dart 约定编码为 null 消息 |
| `CodecTestPlugin` | 编解码测试插件：为 `qflutter/codec/standard`（StandardMessageCodec）与 `qflutter/codec/json`（JSONMessageCodec）两个 BasicMessageChannel 提供回显（解码来包后按对应编码回发），配合测试页验证宿主与 Dart 编解码互通 |
| `FlutterPlugin` / `FlutterMethodCodec` / `FlutterJSONMethodCodec` | 插件基类，以及基于 `StandardMessageCodec` 流式 `Reader` / `Writer` 的 `StandardMethodCodec`（`FlutterMethodCall` 保留完整 `FlutterValue` 参数并提供 `number` / `string` / `boolean` 等兼容访问器）与基于 `JSONMessageCodec` 的 `JSONMethodCodec` |

模块通过 `FlutterEngineBaton`（传给 `FlutterEngineInitialize` 的 `user_data`）把引擎回调路由到对应模块。

**English**

The host is split into logical modules (separate `.h/.cpp` files in one executable):

| Module | Responsibility |
|---|---|
| `QFlutterApplication` | Entry point and composition root: parses `--assets` / `--mode` / `--app-so` / `--icu`, auto-detects JIT/AOT resources, creates the main window, starts the engine once exposed, stops and releases resources on exit |
| `FlutterEngineManager` | Owns the `FlutterEngine` handle and the AOT data handle, performs two-phase start/stop (creates/releases `FlutterEngineAOTData` in AOT mode), and is the single entry point for metrics, focus, pointer events and platform message responses, plus external-texture registration / unregistration / frame-available calls (`FlutterEngineRegisterExternalTexture` / `UnregisterExternalTexture` / `MarkExternalTextureFrameAvailable`) |
| `FlutterViewManager` | Keeps the view table (`viewId -> QtWindow`), allocates view ids, calls `FlutterEngineAddView` / `FlutterEngineRemoveView` and routes per-view events |
| `QtWindowManager` | Creates / shows / activates / destroys native `QtWindow`s and provides resize, minimum-size and center operations |
| `FlutterRenderer` | Owns the shared OpenGL contexts and offscreen surfaces and implements the `FlutterCompositor`: FBO backing store create/collect, `present_view` blit and `swapBuffers`; the context format sets `swapInterval = 0` so swaps never block on vblank (frame pacing is owned by `FlutterVsyncScheduler` only); wires `gl_external_texture_frame_callback` to `TextureManager` and provides `deleteTexture` to release GL texture names on the GUI-thread shared context |
| `TextureManager` / `TextureFrame` | Core external-texture service: keeps the `textureId -> frame` table and exposes `createTexture` / `updateTexture` / `destroyTexture` to producers on the GUI thread; `updateTexture` validates and tightly packs RGBA8888 frames with `TextureFrame::packRgba` (sizes 1..4096, strided input supported) and notifies the engine. On the engine's raster thread `frameCallback` runs from `gl_external_texture_frame_callback`, lazily creates / uploads the GL texture inside the current OpenGL context while saving and restoring the GL state it touches (active unit, texture binding, `GL_UNPACK_ALIGNMENT`), and returns a `FlutterOpenGLTexture`; GL names are released on the shared context when a texture goes away. Any native source producing RGBA8888 pixels (`QPainter`/`QImage`, video/camera frames, `QWidget` grabs) can use the same pipeline |
| `FlutterTaskRunner` | Drives the platform task queue from the Qt event loop (`FlutterEngineRunTask`) |
| `FlutterVsyncScheduler` | Frame scheduling: builds a vsync timeline grid from the main window screen's `QScreen::refreshRate()`, a dedicated vsync thread waits with a high-resolution timer (Windows high-resolution waitable timer), and batons are returned on the platform (GUI) thread via `FlutterEngineOnVsync` at the next refresh boundary; follows screen/refresh-rate changes and returns outstanding batons on shutdown |
| `FlutterPlatformChannel` | Generic platform channel dispatcher: decodes StandardMethodCodec calls, routes them by channel name to the loaded plugin and sends the reply (no feature logic) |
| `PluginLoader` | Plugin loader: creates and initializes built-in plugins, indexes them by MethodChannel name and releases them on unload |
| `WindowPlugin` | Plugin class implementing the `qflutter/window` channel (`getSize` / `setSize` / `setMinSize` / `center` / `createWindow` / `closeWindow`) |
| `TextInputPlugin` | Keyboard / text input (IME) plugin implementing the `flutter/textinput` channel (JSONMethodCodec): handles `setClient` / `show` / `hide` / `setEditingState` / `setCaretRect` / `setEditableSizeAndTransform`, pushes `updateEditingState` / `performAction` back to Dart, and forwards navigation/modifier keys to the framework (`FlutterEngineSendKeyEvent` + raw `flutter/keyevent` key messages); key events are forwarded for every host window, not only the window with an active text input client, so plain widgets, shortcuts and games receive keyboard input too |
| `MouseCursorPlugin` | Mouse cursor plugin implementing the `flutter/mousecursor` channel (StandardMethodCodec): handles `activateSystemCursor`, maps the framework's `SystemMouseCursors` kind (`click` / `text` / `grab` / `resize*`, ...) to a `Qt::CursorShape` and applies it per device (the view id) via `QWindow::setCursor`, so hovering a button shows a hand cursor, a text field an I-beam, etc. |
| `LifecyclePlugin` | Application lifecycle plugin implementing the `flutter/lifecycle` channel (StringCodec): watches every `QtWindow`'s visible/minimized/focus state, derives the app state through `AppLifecycleTracker` (focused -> `resumed`, visible only -> `inactive`, all hidden/minimized -> `hidden`) and pushes `AppLifecycleState.*` coalesced on the next event-loop turn so switching focus between the app's windows does not emit a transient `inactive`; sends the initial state when the engine starts |
| `SettingsPlugin` | System settings plugin implementing the `flutter/settings` channel (JSONMessageCodec): reads the Windows light/dark preference (`AppsUseLightTheme` / high-contrast window luminance), accessibility text scale (`TextScaleFactor`) and 24-hour clock (`LOCALE_STIMEFORMAT`) like the Windows embedder, encodes them as the `{textScaleFactor, alwaysUse24HourFormat, platformBrightness}` JSON object the engine expects, sends them when the engine starts and re-sends on change (polled once per second) |
| `TexturePlugin` / `TextureDemoRenderer` | External-texture demo plugin implementing the `qflutter/texture` channel (`createTexture` / `destroyTexture` / `setPlaying` / `getInfo`; defaults 256x256 @ 30fps, sizes 16..1024, fps 1..120). Each texture is driven by a GUI-thread `QTimer`; `TextureDemoRenderer` paints an animated frame (neon ring, rotating sweep, orbiting beads, scan line, native text and frame number) with `QPainter` into a `QImage(RGBA8888)` that `TextureManager` exposes to Flutter via `Texture(textureId: id)`. `onEngineStopping` stops the timers and unregisters every texture before the engine stops |
| `WebViewTexture` / `WebTexturePlugin` | WebView2 offscreen external texture: dynamically loads `WebView2Loader.dll`, creates an offscreen WebView2 through `ICoreWebView2Environment3::CreateCoreWebView2CompositionController` on a hidden host window (no on-screen browser window) and attaches its visual to a WinRT DirectComposition `ContainerVisual` (`RasterizationScale=1`, `BoundsMode=USE_RAW_PIXELS`, so 1 CSS px = 1 captured px); captures it on the GPU with `Windows.Graphics.Capture` (`GraphicsCaptureItem::CreateFromVisual` + `Direct3D11CaptureFramePool`, RGBA8, 2 buffers). A GUI-thread 4ms `QTimer` polls `TryGetNextFrame` (no cross-thread event handler marshaling); frames are copied into a cached D3D11 staging texture (`CopyResource` + `Map`, swizzling only when BGRA8), packed tightly and handed over with zero extra copy via `TextureManager::submitRgbaFrame` for GL upload on the engine raster thread. The `qflutter/webtexture` channel exposes `createWebTexture` / `destroyWebTexture` / `loadUrl` / `loadHtml` / `sendMouse` / `getInfo`; mouse move/buttons/wheel are forwarded in texture-pixel coordinates through `SendMouseInput`. When the sandboxed renderer cannot start in restricted environments, it retries once with `--no-sandbox` in a separate user data folder and reports `sandboxFallback`. No PNG/JPEG encoding, no screen capture, no visible browser window |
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

## 窗口壳与自绘标题栏 / Window shell & custom title bar

**中文**

- **宿主能力（`qflutter/window`）**：`openWindow` 支持 `frameless` / `alwaysOnTop` / `opacity` 初始参数；新增 `setAlwaysOnTop` / `setOpacity`（0..1）/ `setFrameless` / `setFullScreen` / `minimize` / `maximize` / `restore` / `toggleMaximize` / `getWindowState` / `getPosition` / `setPosition` / `getBounds` / `setBounds` / `getScreens` / `startSystemMove` / `startSystemResize(edge)`。错误码沿用 `NO_SUCH_WINDOW` / `INVALID_ARGS` / `MOVE_FAILED` / `RESIZE_FAILED` / `NO_SCREEN` / `NO_ENGINE` / `CANNOT_CLOSE_IMPLICIT`。
- **状态推送**：`QtWindow` 在窗口移动、缩放、最大化、最小化、全屏、激活、可见性、置顶、透明度变化时发出信号，`WindowPlugin` 用 `QTimer::singleShot(0, ...)` 合并脏标记后经 `qflutter/window` 发送 `onWindowState`，Dart 侧 `QFlutter.window.onWindowState` 为广播流；`getWindowState` 返回 `viewId / maximized / minimized / fullScreen / active / visible / frameless / alwaysOnTop / opacity / x / y / width / height`。
- **Dart 控件（`package:qflutter/qflutter.dart`）**：`DragToMoveArea` 包裹自绘标题栏拖拽区（按 `viewId` 触发原生移动；500 ms 内同位置二次按下切换最大化/还原），`WindowTitleBar` 组合标题 / `leading` / 拖拽区 / `WindowControlButtons`（最小化、最大化/还原、关闭，订阅 `onWindowState` 同步图标），`WindowResizeBorder` 在内容四周提供 8 个透明缩放手柄（原生 `startSystemResize`）。演示见 `flutter_app/lib/feishu_chat_list_page.dart`：`frameless: true` + `WindowResizeBorder` + `WindowTitleBar`。
- **指针释放兜底**：标题栏点击会启动系统 move/size 模态循环，Windows 会吞掉鼠标抬起，且「按下未拖动」的点击甚至不会产生 `WM_EXITSIZEMOVE`。`QtWindow` 用 `m_pointerDown` 跟踪按下状态，在 `WM_EXITSIZEMOVE`、`WM_CANCELMODE`、`WM_CAPTURECHANGED`（鼠标键已松开时）与 `WA_INACTIVE` 时经 `flushPointerRelease` 补发一次 `kPointerUp`，并丢弃迟到的真实 `mouseReleaseEvent` 造成的重复抬起；`DragToMoveArea` / `WindowResizeBorder` 改用原始 `Listener` 指针事件而非手势竞技场，因此失焦 / 切后台 / 切回前台后仍能继续拖动与缩放。
- **测试**：`plugins/qflutter/test/qflutter_test.dart` 新增窗口壳与控件测试（状态解析、bounds、screens、resize 边、frameless 参数、透明度校验、丢抬起后仍可拖动、双击最大化、慢速二次按下拖动、缩放手柄），共 22 项通过；真实 `QFlutter.exe` 验证拖拽、切后台再切回后拖拽（含拖动中途失焦）、最小化恢复、双击最大化/还原、右边缘缩放均正常。

**English**

- **Host (`qflutter/window`)**: `openWindow` accepts `frameless` / `alwaysOnTop` / `opacity`; new methods `setAlwaysOnTop` / `setOpacity` (0..1) / `setFrameless` / `setFullScreen` / `minimize` / `maximize` / `restore` / `toggleMaximize` / `getWindowState` / `getPosition` / `setPosition` / `getBounds` / `setBounds` / `getScreens` / `startSystemMove` / `startSystemResize(edge)`. Error codes: `NO_SUCH_WINDOW` / `INVALID_ARGS` / `MOVE_FAILED` / `RESIZE_FAILED` / `NO_SCREEN` / `NO_ENGINE` / `CANNOT_CLOSE_IMPLICIT`.
- **State pushes**: `QtWindow` signals move / resize / maximize / minimize / full-screen / activation / visibility / always-on-top / opacity changes; `WindowPlugin` coalesces them with a dirty flag and a `QTimer::singleShot(0, ...)` and pushes `onWindowState` over `qflutter/window`; Dart exposes `QFlutter.window.onWindowState` as a broadcast stream. `getWindowState` returns `viewId / maximized / minimized / fullScreen / active / visible / frameless / alwaysOnTop / opacity / x / y / width / height`.
- **Dart widgets (`package:qflutter/qflutter.dart`)**: `DragToMoveArea` wraps the draggable title-bar region (starts native move for its `viewId`; a second press within 500 ms and 8 px toggles maximize/restore), `WindowTitleBar` composes title / `leading` / drag area / `WindowControlButtons` (minimize, maximize/restore, close, subscribed to `onWindowState`), and `WindowResizeBorder` adds eight transparent resize handles (`startSystemResize`). Demo: `flutter_app/lib/feishu_chat_list_page.dart` uses `frameless: true` + `WindowResizeBorder` + `WindowTitleBar`.
- **Pointer-release fallback**: a title-bar click starts the OS modal move/size loop, which consumes the mouse-up; a click without dragging does not even emit `WM_EXITSIZEMOVE`. `QtWindow` tracks `m_pointerDown` and calls `flushPointerRelease` on `WM_EXITSIZEMOVE`, `WM_CANCELMODE`, `WM_CAPTURECHANGED` (when the mouse button is already up) and `WA_INACTIVE`, sending exactly one synthetic `kPointerUp` and dropping the later real release; `DragToMoveArea` / `WindowResizeBorder` listen to raw `Listener` pointer events instead of gesture recognizers, so dragging and resizing keep working after deactivation / backgrounding.
- **Tests**: `plugins/qflutter/test/qflutter_test.dart` adds window-shell and widget tests (state parsing, bounds, screens, resize edge, frameless args, opacity validation, move after a lost release, double-press maximize, slow second press drag, resize handles), 22 passing; real `QFlutter.exe` verifies dragging, dragging after background/foreground switches (including losing focus mid-drag), minimize/restore, double-click maximize/restore and right-edge resizing.

## 外部纹理（Texture）方案 / External texture design

**中文**

Flutter 的 `Texture(textureId: id)` 不经过 Dart 图片解码或平台视图，而是把引擎里的一个外部 OpenGL 纹理直接合成到场景中。QFlutter 用 `TextureManager` 把「原生像素生产者」与 Flutter 连接起来：

```text
GUI 线程（生产者）                          引擎光栅线程                           Flutter
QPainter / 视频帧 / QWidget 抓图
        │ QImage(RGBA8888) → updateTexture(id, pixels, rowBytes)
        ▼
TextureManager  ← 保存最新帧与 generation（互斥保护，覆盖旧帧）
        │ FlutterEngineMarkExternalTextureFrameAvailable(id)
        └───────────────────────────► gl_external_texture_frame_callback
                                        TextureManager::frameCallback:
                                        按需 glGenTextures / glTexImage2D / glTexSubImage2D
                                        保存并恢复 GL 状态 → 返回 FlutterOpenGLTexture
                                                                              │
                                                                  Texture(textureId: id)
```

- **线程模型**：生产者（插件、视频解码、抓图）都在 GUI 线程调用 `createTexture` / `updateTexture` / `destroyTexture`；`updateTexture` 只做校验、拷贝和 `FlutterEngineMarkExternalTextureFrameAvailable`，不直接碰 GL。真正创建/更新 GL 纹理发生在引擎光栅线程的帧回调里（此时引擎的 OpenGL 上下文已 current；若未绑定则回退到 `FlutterRenderer::makeRenderContextCurrent()`），因此不会和引擎渲染线程争用上下文。
- **帧合并**：每个纹理只保留最新一帧（`generation` 递增）；引擎按 vsync 消费，若生产者帧率高于消费速度会自动丢旧帧，不会排队堆积内存。
- **GL 状态隔离**：上传前后保存/恢复 `GL_ACTIVE_TEXTURE`、`GL_TEXTURE_BINDING_2D` 与 `GL_UNPACK_ALIGNMENT`，纹理设 `GL_LINEAR` + `CLAMP_TO_EDGE`，不影响引擎自己的合成状态。
- **生命周期**：`destroyTexture` 先把条目从表中移除（此后帧回调返回 `false`），再 `FlutterEngineUnregisterExternalTexture`，最后在 GUI 线程共享上下文（`FlutterRenderer::deleteTexture`）删除 GL 纹理名；应用退出时 `onEngineStopping` 停掉计时器、`TextureManager::shutdown()` 在引擎停止和渲染器关闭之前清理全部纹理，`TextureManager` 析构/重复调用幂等。
- **尺寸与格式**：仅接受紧致或带行跨度的 RGBA8888（左上角为原点、alpha 预乘），边长 1..4096；`getInfo` 返回的 `nativeFrames` 是原生绘制帧数，`framesSubmitted` 是提交给引擎的帧数，`framesUploaded` 是光栅线程真正上传到 GL 的帧数（三者可用于确认生产者/引擎节流关系）。
- **复用方式**：其他插件从 `PluginContext::textures` 拿到 `TextureManager`，调用 `createTexture(width, height)` 得到 id，之后按需 `updateTexture(...)` 推任意 RGBA 帧，Dart 侧用 `Texture(textureId: id)` 显示即可；`TexturePlugin` 只是内置的 `QPainter` 动画演示生产者。

`qflutter/texture` 通道（`StandardMethodCodec`）：

| 方法 | 参数 | 返回 |
|---|---|---|
| `createTexture` | `width`（默认 256）、`height`（默认 256）、`fps`（默认 30）、`playing`（默认 true） | `{textureId, width, height, fps, playing, nativeFrames, framesSubmitted, framesUploaded, glReady, elapsedSeconds}` |
| `destroyTexture` | `textureId` | `null` |
| `setPlaying` | `textureId`、`playing` | `{textureId, playing}`（暂停时累加已播放时间，恢复后动画不跳变） |
| `getInfo` | `textureId` | 与 `createTexture` 相同的信息表（页面每 400ms 轮询刷新遥测） |

主窗口点击「纹理测试 / Texture Test」打开 800×700 独立窗口：左侧 `Texture(textureId: id)` 实时显示原生动画，右侧可暂停/继续、重新创建、切换分辨率（192 / 256 / 320）与帧率（15 / 30 / 60 fps），并显示 Texture ID、状态、原生帧、已提交帧、GL 上传次数与 GL 纹理是否就绪；切换参数会先销毁旧纹理再创建新纹理，关闭窗口或退出应用时自动注销并释放 GL 资源。

**English**

Flutter's `Texture(textureId: id)` composites an external OpenGL texture directly, without Dart image decoding or platform views. QFlutter connects native pixel producers to Flutter through `TextureManager`:

```text
GUI thread (producer)                       engine raster thread                    Flutter
QPainter / video frame / QWidget grab
        │ QImage(RGBA8888) -> updateTexture(id, pixels, rowBytes)
        ▼
TextureManager  <- latest frame + generation (mutex-protected, overwrites old frames)
        │ FlutterEngineMarkExternalTextureFrameAvailable(id)
        └───────────────────────────► gl_external_texture_frame_callback
                                        TextureManager::frameCallback:
                                        lazily glGenTextures / glTexImage2D / glTexSubImage2D,
                                        saves & restores GL state, returns FlutterOpenGLTexture
                                                                              │
                                                                  Texture(textureId: id)
```

- **Threading**: producers (plugins, video decoders, screen grabs) call `createTexture` / `updateTexture` / `destroyTexture` on the GUI thread; `updateTexture` only validates, copies and marks a frame available, never touching GL. The GL texture is created / uploaded on the engine's raster thread inside the frame callback (the engine's OpenGL context is current; if not, the callback falls back to `FlutterRenderer::makeRenderContextCurrent()`), so it never competes with the engine for the context.
- **Frame coalescing**: each texture keeps only its latest frame (a `generation` counter increments); the engine consumes at vsync, so faster producers overwrite old frames instead of queueing memory.
- **GL state isolation**: `GL_ACTIVE_TEXTURE`, `GL_TEXTURE_BINDING_2D` and `GL_UNPACK_ALIGNMENT` are saved and restored around uploads; textures use `GL_LINEAR` + `CLAMP_TO_EDGE` and do not disturb the engine's own compositing state.
- **Lifetime**: `destroyTexture` removes the entry first (the frame callback returns `false` afterwards), then calls `FlutterEngineUnregisterExternalTexture` and finally deletes the GL name on the GUI-thread shared context (`FlutterRenderer::deleteTexture`). On exit `onEngineStopping` stops timers and `TextureManager::shutdown()` releases every texture before the engine stops and the renderer shuts down; repeated calls / destruction are idempotent.
- **Format & limits**: tightly packed or strided RGBA8888 (top-left origin, premultiplied alpha), edges 1..4096. In `getInfo`, `nativeFrames` counts natively painted frames, `framesSubmitted` counts frames handed to the engine and `framesUploaded` counts raster-thread GL uploads (useful to observe producer / engine throttling).
- **Reuse**: other plugins obtain `TextureManager` from `PluginContext::textures`, call `createTexture(width, height)`, push arbitrary RGBA frames with `updateTexture(...)` and display them in Dart with `Texture(textureId: id)`; `TexturePlugin` is only the built-in `QPainter` animation producer.

The `qflutter/texture` channel (`StandardMethodCodec`):

| Method | Arguments | Result |
|---|---|---|
| `createTexture` | `width` (default 256), `height` (default 256), `fps` (default 30), `playing` (default true) | `{textureId, width, height, fps, playing, nativeFrames, framesSubmitted, framesUploaded, glReady, elapsedSeconds}` |
| `destroyTexture` | `textureId` | `null` |
| `setPlaying` | `textureId`, `playing` | `{textureId, playing}` (pause accumulates elapsed time so resuming does not jump) |
| `getInfo` | `textureId` | Same telemetry map as `createTexture` (the page polls every 400ms) |

Clicking "纹理测试 / Texture Test" in the main window opens an 800x700 secondary window: the left side shows the live native animation via `Texture(textureId: id)`; the right side offers pause/resume, recreate, resolution (192 / 256 / 320) and fps (15 / 30 / 60) choices plus telemetry (Texture ID, state, native frames, submitted frames, GL uploads, GL texture ready). Changing parameters destroys the old texture before creating a new one; closing the window or exiting the app unregisters the texture and releases its GL resources.

## WebView2 外部纹理方案 / WebView2 external texture design

**中文**

把任意网页做成 Flutter 里的 `Texture`，不走平台视图、不截屏、不编码图片，核心管线：

```
WebView2 CompositionController（隐藏宿主 HWND，IsVisible=true，Bounds=宽x高，raw pixels）
        │ put_RootVisualTarget(DirectComposition root Visual)
        ▼
WinRT Compositor ContainerVisual（子 Visual RelativeSizeAdjustment=1x1，GPU 合成）
        │ Windows.Graphics.Capture: GraphicsCaptureItem::CreateFromVisual(root)
        │ Direct3D11CaptureFramePool(D3D11 设备, R8G8B8A8, 2 buffers)
        ▼
GUI 线程 4ms QTimer → TryGetNextFrame（每次最多 3 帧）
        │ IDirect3D11CaptureFrame → IDirect3DXGIInterfaceAccess → ID3D11Texture2D
        │ CopyResource → 按尺寸缓存的 USAGE_STAGING 纹理 → Map(READ)
        ▼
QByteArray(RGBA8888，紧密打包，仅 BGRA8 回退时逐像素 swizzle)
        │ TextureManager::submitRgbaFrame(id, w, h, std::move(buf))  ← 移动语义，无额外拷贝
        ▼
引擎光栅线程 gl_external_texture_frame_callback → glTexSubImage2D → Flutter Texture 控件
```

- **为什么高效**：WebView2 由 Chromium 合成器直接合成到 DirectComposition Visual，再从 Visual 做 GPU 级 WGC 捕获，只回读一次；没有 `CapturePreview`（只能输出 PNG/JPEG）、没有 `BitBlt`/屏幕抓取、没有中间编码解码；帧池 2 缓冲、只保留最新帧（`TextureManager` 覆盖旧帧不排队）；D3D11 staging 纹理按尺寸复用，回读仅 `CopyResource + Map + memcpy`；GUI 线程每 4ms 最多取 3 帧，不依赖 `FrameArrived` 事件回调跨线程封送；`submitRgbaFrame` 直接移动 `QByteArray`，避免 `updateTexture` 的再次打包拷贝。
- **像素 1:1**：`ICoreWebView2Controller3` 设置 `ShouldDetectMonitorScaleChanges=false`、`RasterizationScale=1.0`、`BoundsMode=COREWEBVIEW2_BOUNDS_MODE_USE_RAW_PIXELS`，捕获宽高等于纹理宽高（默认 960×540，可选 640×360 / 1280×720，范围 64..2560），CSS 像素与捕获像素一致，DPI 缩放不会改变输出分辨率。
- **输入转发**：Dart 把预览控件上的指针事件换算成纹理像素坐标，经 `qflutter/webtexture.sendMouse` 调用 `ICoreWebView2CompositionController::SendMouseInput`（move / leave / left / right / middle down·up / wheel，滚轮高 16 位为带符号 delta），页面内按钮点击、文本选择、滚动列表都按真实浏览器行为响应。
- **导航与就绪**：创建后立即 `NavigateToString(html)` 或 `Navigate(url)`；首帧在 `NavigationCompleted(ok)` 之后才开始提交（此前仍持续从帧池取帧以保持 WGC 出帧）。`loadUrl` / `loadHtml` 可随时切换内容并重置就绪状态。
- **沙箱回退与遥测**：某些受限环境（如受限令牌/沙箱中的自动化会话）下 WebView2 沙箱渲染进程无法启动（`ProcessFailed` / 导航不提交 / 3.5s 导航超时），此时自动改用独立用户数据目录并附带 `--no-sandbox` 参数重建环境一次，之后本进程内新建的纹理也直接沿用该模式；`getInfo` 返回 `sandboxFallback`、`browserVersion`、`pixelFormat`（`RGBA8`/`BGRA8`）、`poolFrames`、`framesSubmitted`、`framesUploaded`、`glReady`、`lastReadbackUs`、`averageReadbackUs`、`fps` 等遥测。正常桌面环境首次即可成功且 `sandboxFallback=false`。
- **生命周期**：`destroyWebTexture` / 窗口关闭 / 引擎停止时都会停止捕获会话、释放帧池与 Visual、`ICoreWebView2Controller::Close()`、销毁宿主窗口并 `TextureManager::destroyTexture`；`WebTexturePlugin::onEngineStopping` 在引擎停止前销毁全部 WebView 纹理。
- **依赖**：WebView2 SDK 头文件与 x64 `WebView2Loader.dll` 已随仓库放在 `third_party/webview2/`（WebView2 SDK 1.0.4402.50，CMake 在 Windows 上自动把 Loader 复制到可执行文件旁）；WebView2 Runtime 使用系统已安装的 Evergreen Runtime（Windows 11 自带 / 安装 Edge 即有），不随包分发；非 Windows 平台创建时返回 `UNSUPPORTED_PLATFORM`。
- **环境变量**：`QFLUTTER_WEBVIEW2_NO_SANDBOX=1` 强制首次即用 `--no-sandbox`；`QFLUTTER_WEBVIEW2_REQUIRE_SANDBOX=1` 禁止自动回退；`QFLUTTER_WEBVIEW2_BROWSER_ARGS=<args>` 追加额外浏览器参数（设置后不自动回退）。

`qflutter/webtexture` 通道（`StandardMethodCodec`）：

| 方法 | 参数 | 返回 |
|---|---|---|
| `createWebTexture` | `width`（默认 960）、`height`（默认 540，64..2560）、`html` 或 `url`（可选初始内容，`html` 优先） | `{textureId, width, height}`；失败错误码 `WEBVIEW2_UNAVAILABLE` / `WEBVIEW2_CREATE_FAILED` |
| `destroyWebTexture` | `textureId` | `null` |
| `loadUrl` | `textureId`、`url` | `{ok: true}` |
| `loadHtml` | `textureId`、`html` | `{ok: true}` |
| `sendMouse` | `textureId`、`kind`（`move`/`leave`/`leftDown`/`leftUp`/`rightDown`/`rightUp`/`middleDown`/`middleUp`/`wheel`）、`x`、`y`（纹理像素）、`wheel`（可选 delta） | `null` |
| `getInfo` | `textureId` | 遥测表（同上） |

主窗口点击「WebView 纹理 / WebView Texture」打开 1120×780 独立窗口：左侧实时显示离屏 WebView2（**首页默认加载 `https://cn.bing.com/`**，也可点「加载演示页面」切回内置演示页：动画 canvas、Click me 计数器与可滚动列表），鼠标移动/点击/右键/滚轮直接转发给页面；右侧 URL 输入框默认 `https://cn.bing.com/`，可输入其他 URL 加载任意网页、重新加载演示页、切换纹理尺寸（960×540 / 1280×720 / 640×360，重建纹理）并显示就绪状态、错误码、WebView2 版本、沙箱回退、像素格式、捕获帧数、已提交帧、GL 上传次数、回读耗时与捕获帧率。

![WebView2 纹理窗口](docs/images/03_webview_texture.png)

**English**

Rendering arbitrary web content into a Flutter `Texture` without platform views, screen capture or image encoding:

```
WebView2 CompositionController (hidden host HWND, IsVisible=true, Bounds=WxH, raw pixels)
        │ put_RootVisualTarget(DirectComposition root Visual)
        ▼
WinRT Compositor ContainerVisual (child Visual RelativeSizeAdjustment=1x1, GPU composed)
        │ Windows.Graphics.Capture: GraphicsCaptureItem::CreateFromVisual(root)
        │ Direct3D11CaptureFramePool(D3D11 device, R8G8B8A8, 2 buffers)
        ▼
GUI-thread 4ms QTimer -> TryGetNextFrame (up to 3 frames per tick)
        │ IDirect3D11CaptureFrame -> IDirect3DDxgiInterfaceAccess -> ID3D11Texture2D
        │ CopyResource -> cached USAGE_STAGING texture -> Map(READ)
        ▼
QByteArray (tightly packed RGBA8888; per-pixel swizzle only on the BGRA8 fallback)
        │ TextureManager::submitRgbaFrame(id, w, h, std::move(buf))  <- move, no extra copy
        ▼
Engine raster thread gl_external_texture_frame_callback -> glTexSubImage2D -> Flutter Texture widget
```

- **Why it is fast**: Chromium's compositor draws into a DirectComposition visual, Windows.Graphics.Capture grabs that visual on the GPU, and the frame is read back exactly once. There is no `CapturePreview` (PNG/JPEG bytes only), no `BitBlt`/screen scraping and no encode/decode round trip. The frame pool has 2 buffers and only the latest frame is kept (`TextureManager` overwrites, never queues); the D3D11 staging texture is cached per size and readback is just `CopyResource + Map + memcpy`; the GUI thread polls at 4ms and takes at most 3 frames per tick instead of marshaling `FrameArrived` events; `submitRgbaFrame` moves the `QByteArray` so there is no second packing copy like `updateTexture`.
- **1:1 pixels**: `ICoreWebView2Controller3` uses `ShouldDetectMonitorScaleChanges=false`, `RasterizationScale=1.0` and `COREWEBVIEW2_BOUNDS_MODE_USE_RAW_PIXELS`, so the captured size equals the texture size (default 960x540; 640x360 / 1280x720 selectable, range 64..2560) and CSS pixels map directly to captured pixels regardless of display DPI.
- **Input forwarding**: Dart converts pointer events on the preview into texture-pixel coordinates and sends them through `qflutter/webtexture.sendMouse` to `ICoreWebView2CompositionController::SendMouseInput` (move / leave / left / right / middle down and up / wheel with a signed high-word delta), so buttons, text selection and scrolling behave like a real browser.
- **Navigation & readiness**: the initial `NavigateToString(html)` or `Navigate(url)` runs immediately; frames are only submitted after `NavigationCompleted(ok)` (the pool is still drained before that to keep WGC producing). `loadUrl` / `loadHtml` can switch content at any time and reset readiness.
- **Sandbox fallback & telemetry**: in restricted environments (e.g. automation sessions with a restricted token) the sandboxed WebView2 renderer may fail to start (`ProcessFailed`, navigation never commits, or a 3.5s navigation timeout). The host then recreates the environment once with `--no-sandbox` in a separate user data folder; later textures in the same process reuse that mode directly. `getInfo` reports `sandboxFallback`, `browserVersion`, `pixelFormat` (`RGBA8`/`BGRA8`), `poolFrames`, `framesSubmitted`, `framesUploaded`, `glReady`, `lastReadbackUs`, `averageReadbackUs`, `fps`, etc. On a normal desktop the first attempt succeeds with `sandboxFallback=false`.
- **Lifetime**: `destroyWebTexture`, window close and engine stop all stop the capture session, release the pool and visual, call `ICoreWebView2Controller::Close()`, destroy the host window and call `TextureManager::destroyTexture`; `WebTexturePlugin::onEngineStopping` destroys every WebView texture before the engine stops.
- **Dependencies**: the WebView2 SDK headers and x64 `WebView2Loader.dll` are vendored under `third_party/webview2/` (WebView2 SDK 1.0.4402.50; CMake copies the loader beside the executable on Windows). The WebView2 Runtime itself is the system Evergreen Runtime (bundled with Windows 11 / installed with Edge) and is not redistributed. On non-Windows platforms creation returns `UNSUPPORTED_PLATFORM`.
- **Environment variables**: `QFLUTTER_WEBVIEW2_NO_SANDBOX=1` starts with `--no-sandbox` immediately; `QFLUTTER_WEBVIEW2_REQUIRE_SANDBOX=1` disables the automatic fallback; `QFLUTTER_WEBVIEW2_BROWSER_ARGS=<args>` appends extra browser arguments (disables the automatic fallback).

The `qflutter/webtexture` channel (`StandardMethodCodec`):

| Method | Arguments | Result |
|---|---|---|
| `createWebTexture` | `width` (default 960), `height` (default 540, 64..2560), optional `html` or `url` (html wins) | `{textureId, width, height}`; errors `WEBVIEW2_UNAVAILABLE` / `WEBVIEW2_CREATE_FAILED` |
| `destroyWebTexture` | `textureId` | `null` |
| `loadUrl` | `textureId`, `url` | `{ok: true}` |
| `loadHtml` | `textureId`, `html` | `{ok: true}` |
| `sendMouse` | `textureId`, `kind` (`move`/`leave`/`leftDown`/`leftUp`/`rightDown`/`rightUp`/`middleDown`/`middleUp`/`wheel`), `x`, `y` (texture pixels), optional `wheel` delta | `null` |
| `getInfo` | `textureId` | telemetry map (see above) |

"WebView 纹理 / WebView Texture" in the main window opens a 1120x780 secondary window: the left side shows the offscreen WebView2 live (**the homepage defaults to `https://cn.bing.com/`**; the "加载演示页面 / Demo HTML" button switches to the built-in demo page with an animated canvas, a Click me counter and a scrollable list) and forwards mouse move/clicks/right-click/wheel straight to the page; the right side pre-fills the URL field with `https://cn.bing.com/` and lets you load any URL, reload the demo page, switch the texture size (960x540 / 1280x720 / 640x360, recreating the texture) and shows readiness, error code, WebView2 version, sandbox fallback, pixel format, captured frames, submitted frames, GL uploads, readback time and capture fps.

## 飞书风格聊天列表 / Feishu-style chat list

`flutter_app/lib/feishu_chat_list_page.dart` 用纯 Flutter 组件（无图片资源、无第三方包）复刻飞书桌面端即时消息界面，主界面「飞书聊天列表 / Feishu Chat」按钮打开 1200×800 独立窗口。布局与配色取自飞书浅色主题（品牌蓝 `#3370FF`、选中行 `#E1EAFF`、危险红 `#F54A45`、文字 `#1F2329 / #8F959E`、边框 `#E5E6EB`、自己的气泡 `#D6E4FF`），字体优先 `Microsoft YaHei`。

- **应用导航栏**：头像 + 在线状态点、消息 / 视频会议 / 日历（红点）/ 云文档 / 多维表格 / 工作台 / 通讯录 / 更多、底部帮助与设置；当前项蓝色高亮，消息图标带未读总数（超过 99 显示 `99+`），悬停有背景反馈与 Tooltip；点击其他入口显示占位页。
- **消息分组栏**：分组图标 + 名称 + 红色计数（未读会话数、@我 数），点击按分组过滤会话，左上角按钮可折叠 / 展开分组栏。
- **会话列表**：搜索框（`Ctrl+K` 聚焦、清空按钮、实时按名称 / 预览 / 草稿过滤、空状态提示）；置顶分区；40px 圆角方形头像（个人首字渐变、群聊 2×2 宫格）；名称 + 机器人 / 服务台 / 外部标签 + 时间；预览支持 `[草稿]`、`[有人@我]` 红色高亮，长时间与长预览省略；免打扰图标 + 红点或数字未读徽标（`99+` 封顶）；选中行高亮、悬停行浅灰；滚动条。
- **聊天面板**：标题 + 成员数 + 标签与搜索 / 语音（视频）/ 更多按钮；消息气泡（时间分隔、发送者名称与头像、自己的浅蓝气泡、已读回执、表情回应、文件卡片）；输入框（工具栏、草稿自动回填并同步到列表预览、发送后追加气泡并把列表预览 / 时间更新为「我: …」「刚刚」、按钮禁用 / 悬停态）。
- **交互与测试**：`flutter_app/test/feishu_chat_list_page_test.dart` 7 项 widget 测试覆盖布局与徽标、选中清除未读、搜索与 `Ctrl+K` 及空状态、全部分组过滤、草稿同步与发送、分组栏折叠展开、导航切换；`flutter analyze` 无问题，`flutter test` 52 项全部通过；真实 `QFlutter.exe` 验证窗口打开、点击群聊 / 文件会话渲染、分组筛选、输入草稿实时回显与发送气泡。

A pure-Flutter recreation of the Feishu desktop messenger (no image assets, no third-party packages), opened from the main window's "飞书聊天列表 / Feishu Chat" button in a 1200x800 window. It reproduces the light-theme palette (`#3370FF` brand blue, `#E1EAFF` selected row, `#F54A45` danger red, `#1F2329 / #8F959E` text, `#E5E6EB` borders, `#D6E4FF` own bubbles) with `Microsoft YaHei` as the preferred font.

- **App nav rail**: avatar with presence dot, 消息 / 视频会议 / 日历 / 云文档 / 多维表格 / 工作台 / 通讯录 / 更多, help and settings at the bottom; the active item is blue-highlighted, 消息 carries the total unread count (`99+` cap), hover feedback and tooltips; other entries show a placeholder page.
- **Message-group rail**: icon + label + red count (unread conversations, @-mentions); clicking filters the conversation list; the header button collapses / expands the rail.
- **Conversation list**: search box (`Ctrl+K` to focus, clear button, live filtering over name / preview / draft, empty state), pinned section, 40px rounded-square avatars (gradient initial for people, 2×2 grid for groups), name + 机器人 / 服务台 / 外部 tag + time, preview with red `[草稿]` / `[有人@我]` highlights, mute icon with red dot or numeric unread badge (`99+` cap), selected-row tint, hover state and scrollbar.
- **Chat pane**: title + member count + tag with search / call / more actions; message bubbles (time separators, sender name and avatar, light-blue own bubbles, read receipts, reactions, file cards); composer (toolbar, draft restored from and mirrored into the list preview, sending appends a bubble and updates the preview / time to "我: …" / "刚刚", disabled / hover states on the send button).
- **Tests**: 7 widget tests in `flutter_app/test/feishu_chat_list_page_test.dart` cover layout and badges, selecting a chat clears unread, search / `Ctrl+K` / empty state, group filters, draft sync and sending, collapsing the group rail and nav switching; `flutter analyze` is clean and all 52 `flutter test` cases pass; the real `QFlutter.exe` was used to verify opening the window, rendering group and file chats, group filtering, live draft preview and sending.

## 音频频谱播放器 / Audio spectrum player

音视频能力交给 Qt Multimedia，可视化与交互全部在 Flutter 侧完成。主界面「音频频谱 / Audio Spectrum」按钮打开 1200×800 独立窗口 `QFlutter Audio Spectrum`，启动后自动加载内置演示曲目 `assets/audio/neon_horizon.mp3`（原创 34 s / 120 BPM synthwave，内嵌 `title` / `artist` / `album` 元数据）与同名 `neon_horizon.lrc` 歌词（内置 LRC，`[ti]/[ar]/[al]/[total]` 元数据 + 中英文两行同时间戳歌词）。

**宿主机侧（C++ / Qt）**

- `AudioPlugin`（通道 `qflutter/audio`，`StandardMethodCodec`）：`QMediaPlayer` + `QAudioOutput` 播放，`pickFile` 用 Win32 `GetOpenFileNameW` 选择本地音频（`mp3;wav;flac;ogg;m4a;aac;opus`）。
- PCM 抓取管线：`m_player->setAudioBufferOutput(new QAudioBufferOutput)` + `audioBufferReceived(const QAudioBuffer&)`（Qt 6.8+），播放的同时拿到已解码缓冲；按 `sampleFormat()` 分派 Float32 / Int16 / Int32 / UInt8，下混为单声道 float 后喂给分析器，并记录采样率、声道数、格式与缓冲 / 帧计数。Qt 6.12 的 ffmpeg 后端在此路径上输出单声道 float32，采样率随曲目自适应。
- `SpectrumAnalyzer`（独立可测，不依赖 Qt）：2048 点 Hann 窗 radix-2 FFT（位反转表 + cos/sin 表 + 窗口表预计算），64 个对数频段覆盖 30 Hz~16 kHz（上界随采样率收缩到 Nyquist，如 16 kHz 采样率时只到 8 kHz），单边幅度归一化 `2/sumW` 后映射 dB（`kFloorDb = -58` → 1.0）并做高频 tilt；频段包络快攻 `0.60` / 慢衰 `0.86`，`level = rms × 2.2`（快攻 0.90）、`bass` 取最低 12 段均值（慢衰 0.86），避免逐帧闪烁。
- 事件回推：`QTimer`（33 ms，`Qt::PreciseTimer`）每帧推送 `onSpectrum`（`bands: Float64List(64)`、`level`、`bass`、`positionMs`、`durationMs`、`state`、`audioBuffers`、`sampleRate`、`channels`、`sampleFormat`）；播放状态 / 元数据 / 错误变化时推送 `onState`（`state` ∈ `stopped/loading/ready/playing/paused/ended/error`、`title`、`artist`、`album`、`path`、`durationMs`、`positionMs`、`volume`、`loop`、`sampleRate`、`channels`、`sampleFormat`、`hasMedia`、`error`、`bands`、`level`、`bass` 等）。
- 单曲循环：`setLoop` 映射为 `QMediaPlayer::setLoops(Infinite / 1)`，`EndOfMedia` 时兜底重播，并在 `setLoop` 后主动 `pushState()`，避免宿主状态覆盖 Dart 侧开关。

| Method | Arguments | Result |
|---|---|---|
| `open` | `path`（本地音频文件） | `{ok, path, title}`；错误 `FILE_NOT_FOUND` / `OPEN_FAILED` |
| `play` / `pause` / `stop` | — | `{ok: true}` |
| `seek` | `positionMs` | `{ok, positionMs}`；非有限值返回 `INVALID_ARGS` |
| `setVolume` | `volume`（0..1） | `{ok, volume}`；非有限值返回 `INVALID_ARGS` |
| `setLoop` | `enabled` | `{ok, loop}` |
| `getState` | — | 当前状态 map（字段同 `onState`） |
| `pickFile` | — | `{path}`（取消时为空串） |
| `release` | — | `{ok: true}`，停止定时器并清空媒体与遥测 |

**Flutter 侧（`flutter_app/lib/audio_spectrum_page.dart`）**

- 演示资源资产化：`pubspec.yaml` 声明 `assets: - assets/audio/`，运行时从 `AssetBundle` 读出写入临时目录 `qflutter_audio_demo/`，再把本地路径交给 `QMediaPlayer`（媒体库无法直接播放打包资源）；页面支持注入 `AssetBundle` 便于测试。
- 实时渲染：`Ticker` 驱动 60 Hz `BandSmoother`（快起慢落）平滑 64 段频谱，`CustomPainter` 分层绘制星空渐变背景、频谱柱（渐变色 + 镜像反射 + 粒子 + `60 Hz / 150 Hz / 400 Hz / 1 kHz / 2.5 kHz / 6 kHz / 14 kHz` 刻度）、旋转黑胶封面（旋转速度随 `level`、尺寸随 `bass` 脉动、内圈为合成波太阳 + 网格）以及发光滑块。
- 歌词：`LrcDocument` 解析元数据、多时间标签与同时间戳翻译行；`positionMs` 驱动当前行判定，激活行用 `ShaderMask` 渐变文字，列表（`itemExtent: 76`）自动滚动并把激活行居中，上下边缘以 `ShaderMask(BlendMode.dstIn)` 渐隐；打开本地文件时读取同名 `.lrc`，没有则显示「暂无歌词」。
- 交互：播放 / 暂停（`ended` / `stopped` 先归零再播）、停止重播、单曲循环、进度条点击定位、音量滑块、播放列表（内置曲目 / 打开本地音频…）、`打开音频…` 文件对话框，遥测胶囊实时显示 `采样率 · 声道 · 采样格式 · 64 bands @ 30 Hz`。
- 测试：`tests/spectrum_tests.cpp`（目标 `qflutter_spectrum_tests`）7 组共 832 项断言覆盖频段布局、静音、440 Hz 单音、80 Hz 低音能量、立体声下混与 int16 一致性、静音衰减单调性、`reset` / 采样率回退 / 16 kHz 布局；`flutter_app/test/audio_spectrum_page_test.dart` 12 项覆盖 LRC 解析、`BandSmoother` 与页面 7 项（启动加载演示曲 + 歌词并自动播放、播放 / 暂停 / 结束重播、`onSpectrum` 驱动进度与歌词高亮、循环与音量、重播、打开本地文件与同名 LRC、打开失败报错）；`flutter analyze` 无问题，`flutter test` 52 项全过，`ctest` 4/4 通过；真实 `QFlutter.exe` 验证打开窗口、自动播放、频谱 / 粒子 / 封面 / 歌词同步与滚动、暂停恢复、点击进度条定位到 0:18、拖动音量到 28%、单曲循环（0:18 → 结尾 → 回到 0:08）。

Audio playback is delegated to Qt Multimedia while all visualisation and interaction live in Flutter. The main window's "音频频谱 / Audio Spectrum" button opens a 1200x800 `QFlutter Audio Spectrum` window which auto-loads the bundled demo track `assets/audio/neon_horizon.mp3` (an original 34 s / 120 BPM synthwave piece with embedded `title` / `artist` / `album` metadata) and its `neon_horizon.lrc` (metadata plus paired Chinese / English lines sharing timestamps).

- **Host side (C++ / Qt)**: `AudioPlugin` (`qflutter/audio`, `StandardMessageCodec`) plays through `QMediaPlayer` + `QAudioOutput` and picks local files with Win32 `GetOpenFileNameW`; decoded PCM is tapped in parallel via `QAudioBufferOutput::audioBufferReceived` (Float32 / Int16 / Int32 / UInt8 downmixed to mono float); `SpectrumAnalyzer` (2048-point Hann radix-2 FFT, 64 logarithmic bands from 30 Hz to 16 kHz clamped to Nyquist, dB mapping from `kFloorDb = -58`, high-frequency tilt, fast-attack / slow-decay envelopes) runs every 33 ms and pushes `onSpectrum` (`bands: Float64List(64)`, `level`, `bass`, `positionMs`, `durationMs`, `state`, telemetry) and `onState` (state / metadata / error / volume / loop / audio format); single-track loop maps to `QMediaPlayer::setLoops(Infinite)` with an `EndOfMedia` fallback and a state push after `setLoop`.
- **Flutter side**: the demo track is bundled under `assets/audio/`, copied to a temp directory at runtime so `QMediaPlayer` gets a local path, and the page accepts an injectable `AssetBundle` for tests; a 60 Hz `Ticker` + `BandSmoother` feed a `CustomPainter` (gradient bars with mirrored reflections, particles, frequency ticks, spinning vinyl / synthwave cover pulsing with bass, glowing sliders); `LrcDocument` parses metadata, multi-timestamp lines and translation rows, highlights the active line with a `ShaderMask` gradient, auto-scrolls the 76 px list and fades its top / bottom edges; play / pause / restart / loop / seek / volume / playlist / "打开音频…" cover all transport controls, and the telemetry pill reports `sample rate · channels · sample format · 64 bands @ 30 Hz`.
- **Tests**: `tests/spectrum_tests.cpp` (target `qflutter_spectrum_tests`, 7 groups / 832 checks) covers band layout, silence, a 440 Hz tone, 80 Hz bass energy, stereo downmix matching int16, monotonic decay and `reset` / sample-rate fallback / 16 kHz layout; `flutter_app/test/audio_spectrum_page_test.dart` adds 12 tests (LRC parsing, `BandSmoother`, and 7 page tests for startup load + auto-play, play / pause / replay, `onSpectrum`-driven progress and lyric highlight, loop and volume, restart, opening a local file with sidecar LRC and error reporting). `flutter analyze` is clean, all 52 `flutter test` cases pass, `ctest` is 4/4, and the real `QFlutter.exe` was used to verify playback, spectrum / particles / cover / lyric sync and scrolling, pause / resume, seeking to 0:18, volume drag to 28% and single-track loop (0:18 → end → back to 0:08).

## 剪贴板插件与统一 Dart 封装包 / Clipboard plugin & unified Dart package

**中文**

- **宿主插件 `ClipboardPlugin`**（通道 `qflutter/clipboard`，`StandardMethodCodec`）：基于 `QGuiApplication::clipboard()`，在 `PluginLoader::loadBuiltins()` 注册。

| 方法 | 参数 | 返回 | 说明 |
| --- | --- | --- | --- |
| `getText` | — | `{ok, text: String}` | 读取文本（无文本时为空串） |
| `setText` | `{text: String}` | `{ok, chars: int}` | 写入文本（允许空串清除内容；上限 `kMaxTextLength = 8 MiB`（UTF-8 字节）） |
| `hasText` | — | `{ok, hasText: bool}` | 剪贴板是否有非空文本 |
| `clear` | — | `{ok}` | 清空剪贴板 |
| `getFormats` | — | `{ok, formats: List<String>}` | 当前 MIME 格式列表（如 `text/plain`） |

错误码：`INVALID_ARGS`（缺少 / 类型错误的参数）、`CLIPBOARD_TOO_LARGE`（文本超过 8 MiB）、`CLIPBOARD_UNAVAILABLE`（无法访问剪贴板）、`NO_SUCH_METHOD`。

- **Dart 包 `plugins/qflutter/`**（包名 `qflutter`，`import 'package:qflutter/qflutter.dart';`）：单一门面 `QFlutter` 按需懒加载各子 API —— `window` / `audio` / `video` / `texture` / `webTexture` / `mouseCursor` / `lifecycle` / `settings` / `textInput` / `codec` / `clipboard`；统一错误 `QFlutterException(code, message)`（宿主未实现 → `UNIMPLEMENTED`，空结果 → `BAD_RESULT`，其余保留宿主错误码）。`flutter_app` 中 `main.dart`、`audio_spectrum_page.dart`、`video_player_page.dart`、`texture_test_page.dart`、`webview_texture_page.dart`、`system_test_page.dart`、`cursor_test_page.dart`、`codec_test_page.dart`、`input_test_page.dart` 与打砖块页面均已改用 `QFlutter.*`，页面内重复的 `TextureInfo` / `WebTextureInfo` / `VideoState` / `VideoController` 等模型改为复用包内类型或薄封装；`input_test_page.dart` 用 `QFlutter.clipboard` 实现复制单行、粘贴到多行。

```dart
import 'package:qflutter/qflutter.dart';

await QFlutter.clipboard.setText('hello');
final text = await QFlutter.clipboard.getText();
final hasText = await QFlutter.clipboard.hasText();
final formats = await QFlutter.clipboard.getFormats();
await QFlutter.clipboard.clear();
```

- **测试**：`tests/clipboard_tests.cpp`（目标 `qflutter_clipboard_tests`，`QT_QPA_PLATFORM=offscreen`）覆盖通道名、空剪贴板、中文 / emoji 往返与格式 / 覆盖写 / 空串 / `clear`、缺参 / 类型错误 / 超长 / 未知方法错误码且不污染剪贴板（39 项断言）；`plugins/qflutter/test/qflutter_test.dart` 22 项覆盖窗口几何与窗口壳、窗口壳控件、编解码、生命周期、文本输入、音频事件、视频事件与 `copyWith`、剪贴板往返与错误映射；`flutter_app/test/` 共 64 项（新增 `input_test_page_test.dart` 3 项剪贴板按钮测试，并适配迁移后的音频 / 视频 / 系统设置 / 光标页面测试）；`flutter analyze` 与 `dart analyze lib test` 均无问题，`ctest` 6/6 通过。

**English**

- **Host plugin `ClipboardPlugin`** (channel `qflutter/clipboard`, `StandardMethodCodec`) is built on `QGuiApplication::clipboard()` and registered in `PluginLoader::loadBuiltins()`. Methods: `getText -> {ok, text}`, `setText {text} -> {ok, chars}` (empty string allowed; 8 MiB UTF-8 cap), `hasText -> {ok, hasText}`, `clear -> {ok}`, `getFormats -> {ok, formats}`. Errors: `INVALID_ARGS`, `CLIPBOARD_TOO_LARGE`, `CLIPBOARD_UNAVAILABLE`, `NO_SUCH_METHOD`.
- **Dart package `plugins/qflutter/`** (package `qflutter`) exposes one lazily-built `QFlutter` facade over every host plugin — `window`, `audio`, `video`, `texture`, `webTexture`, `mouseCursor`, `lifecycle`, `settings`, `textInput`, `codec`, `clipboard` — with a unified `QFlutterException(code, message)` (`UNIMPLEMENTED`, `BAD_RESULT`, or the host error code). Every platform call under `flutter_app/lib` now uses `QFlutter.*`; page-local copies of `TextureInfo` / `WebTextureInfo` / `VideoState` were replaced by package models (the video page keeps a thin `VideoController` stateful wrapper over `QFlutter.video`). `input_test_page.dart` demonstrates `QFlutter.clipboard` with copy-single-line and paste-to-multiline buttons.
- **Tests**: `tests/clipboard_tests.cpp` (`qflutter_clipboard_tests`, 39 checks under `QT_QPA_PLATFORM=offscreen`); `plugins/qflutter/test/qflutter_test.dart` (22 tests incl. window shell & widgets); 64 `flutter test` cases in `flutter_app` (including 3 new clipboard button tests); `flutter analyze` and `dart analyze` clean; `ctest` 6/6.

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
│   ├── TextureManager.h             # 外部纹理服务：注册、帧队列、GL 上传 (external texture service)
│   ├── TextureFrame.h               # RGBA8888 帧校验与打包 (texture frame packing)
│   ├── WebView2WinRt.h              # WinRT Composition / Windows.Graphics.Capture 最小接口声明 (minimal WinRT interop)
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
│   │   ├── TexturePlugin.h          # qflutter/texture 外部纹理插件 (external texture plugin)
│   │   ├── TextureDemoRenderer.h    # QPainter 原生演示帧渲染 (native demo frame renderer)
│   │   ├── WebTexturePlugin.h       # qflutter/webtexture 插件 (WebView2 texture plugin)
│   │   ├── AudioPlugin.h            # qflutter/audio 插件：Qt Multimedia 播放 + PCM 抓取 (audio playback plugin)
│   │   ├── ClipboardPlugin.h        # qflutter/clipboard 剪贴板插件 (clipboard plugin)
│   │   ├── SpectrumAnalyzer.h       # 2048 点 FFT + 64 对数频段频谱分析器 (FFT spectrum analyzer)
│   │   ├── WebViewTexture.h         # WebView2 离屏捕获到外部纹理 (offscreen WebView2 -> texture)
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
│   ├── TextureManager.cpp           # 外部纹理注册/帧回调/GL 上传 (external texture manager)
│   ├── TextureFrame.cpp             # RGBA8888 校验与紧致打包 (frame packing)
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
│   │   ├── TexturePlugin.cpp            # 外部纹理插件 (external texture plugin)
│   │   ├── TextureDemoRenderer.cpp      # QPainter 原生演示帧 (native demo renderer)
│   │   ├── WebTexturePlugin.cpp         # WebView2 纹理插件 (WebView2 texture plugin)
│   │   ├── WebViewTexture.cpp           # WebView2 + WGC 捕获 + D3D11 回读 (WebView2 + WGC capture + D3D11 readback)
│   │   ├── AudioPlugin.cpp              # 音频播放插件：QMediaPlayer + QAudioBufferOutput + 频谱事件 (audio playback + spectrum plugin)
│   │   ├── ClipboardPlugin.cpp          # 剪贴板插件：QClipboard 读写文本/格式/清空 (clipboard plugin)
│   │   ├── SpectrumAnalyzer.cpp         # Hann 窗 radix-2 FFT、频段映射、包络与 level/bass (FFT analyzer implementation)
│   │   ├── AppLifecycle.cpp             # 生命周期状态跟踪 (lifecycle state tracker)
│   │   ├── SystemSettings.cpp           # flutter/settings JSON 编码 (settings payload)
│   │   └── CodecTestPlugin.cpp          # 编解码回显测试插件 (codec test plugin)
│   └── log/
│       └── log.cpp                  # 日志模块实现 (logging implementation)
├── flutter_app/               # Flutter 示例工程 (demo Flutter app)
│   ├── lib/texture_test_page.dart # 外部纹理测试页：Texture 控件 + 遥测/控制 (external texture test page)
│   ├── lib/webview_texture_page.dart # WebView2 纹理测试页：网页内容 + 输入转发 + 遥测 (WebView2 texture test page)
│   ├── lib/feishu_chat_list_page.dart # 飞书风格聊天列表：导航栏 + 分组 + 会话列表 + 聊天面板 (Feishu-style chat list)
│   ├── lib/audio_spectrum_page.dart # 音频频谱播放器：频谱柱 / 封面 / LRC 歌词 / 播放控制 (audio spectrum player)
│   ├── assets/audio/            # 内置演示曲目与歌词 (bundled demo track + LRC lyrics)
│   │   ├── neon_horizon.mp3         # 原创 34 s synthwave 演示曲 (original 34 s synthwave demo)
│   │   └── neon_horizon.lrc         # 中英文同时间戳歌词 + 元数据 (bilingual LRC with metadata)
│   ├── lib/games/brick_breaker/  # Flame 打砖块小游戏，改编自 MIT 开源 brick_breaker (Brick Breaker mini game adapted from MIT brick_breaker)
│   └── test/brick_breaker_test.dart # 游戏规则与 GameWidget 测试 (game rules + GameWidget tests)
├── plugins/qflutter/          # 统一 Dart API 包：QFlutter 门面 + 窗口/音频/视频/... API 与窗口壳控件 (lib/src/window.dart, lib/src/widgets.dart)
├── plugins/qflutter_window/   # 窗口大小控制插件 (window size plugin)
├── resources/                 # 应用图标资源 (application icon assets)
│   ├── render_icon.py         # 图标生成脚本：渐变圆角底 + 白色 Q 字标，输出 PNG 与多尺寸 ICO (icon generator)
│   ├── app.ico                # Windows 可执行文件图标：16~256 px 多尺寸 (multi-size exe icon)
│   ├── app.rc                 # 把 app.ico 编入 QFlutter.exe 的资源脚本 (icon resource script)
│   ├── qflutter.qrc           # 运行时窗口/任务栏图标 PNG（32 / 64 / 256）(Qt resource bundle)
│   └── icons/                 # app_1024 / 512 / 256 / 64 / 32.png
├── tests/
│   ├── codec_tests.cpp        # 编解码单元测试：qflutter_codec_tests (codec unit tests)
│   ├── plugin_tests.cpp       # 生命周期/设置单元测试：qflutter_plugin_tests (plugin unit tests)
│   ├── texture_tests.cpp      # 帧打包与演示帧单元测试：qflutter_texture_tests (texture unit tests)
│   ├── spectrum_tests.cpp     # 频谱分析器单元测试：qflutter_spectrum_tests (spectrum analyzer unit tests)
│   └── clipboard_tests.cpp    # 剪贴板单元测试：qflutter_clipboard_tests (clipboard unit tests)
├── flutter_embedder_sdk/      # include/embedder.h + lib/windows-x64/debug/{flutter_engine.dll, icudtl.dat}
├── third_party/webview2/      # WebView2 SDK 头文件 WebView2.h、x64/WebView2Loader.dll、许可证与说明 (vendored WebView2 SDK)
├── docs/
│   ├── gifs/                       # 功能演示动图 (feature demo GIFs)
│   │   ├── 01_launch_interaction.gif   # 启动与主窗口交互 (launch & interaction)
│   │   ├── 02_window_controls.gif      # 窗口尺寸切换与视图铺满 (window controls)
│   │   ├── 03_multi_window.gif         # 单引擎多窗口 (multi-window)
│   │   ├── 04_logs_lifecycle.gif       # 运行日志与生命周期 (runtime log)
│   │   └── 05_webview_texture.gif      # WebView2 离屏纹理交互 (WebView2 offscreen texture)
│   └── images/                     # 功能截图 (feature screenshots)
│       ├── 01_main_window.png          # 主窗口与功能入口 (main window)
│       ├── 02_texture_test.png         # 外部纹理测试 (external texture test)
│       ├── 03_webview_texture.png      # WebView2 离屏纹理 (WebView2 offscreen texture)
│       ├── 04_brick_breaker.png        # 砖块破坏者小游戏 (Brick Breaker)
│       ├── 05_input_ime.png            # 键盘 / IME 输入测试 (IME input test)
│       ├── 06_codec_test.png           # 编解码测试 (codec test)
│       ├── 07_system_test.png          # 生命周期与系统设置 (lifecycle & settings)
│       ├── 08_feishu_chat.png          # 飞书风格聊天列表 (Feishu-style chat list)
│       └── 09_audio_spectrum.png       # 音频频谱播放器 (audio spectrum player)
├── scripts/
│   ├── package.sh                      # 一键构建 + 测试 + 部署 + 打包脚本 (build/deploy/zip)
│   └── package.bat                     # Windows 下经 Git Bash 调用 package.sh
└── CMakeLists.txt
```

## 依赖 / Requirements

- CMake 3.24+
- Qt 6.8+（Core、Gui、OpenGL、Multimedia 模块；音频播放插件使用的 `QAudioBufferOutput` 需要 6.8+，实测环境为 Qt 6.12.1 MinGW）
- Qt Multimedia 运行库（仅 Windows 部署时）：除 `Qt6Multimedia.dll` 外还需 `Qt6Network.dll`（被 Multimedia 依赖），以及插件 `plugins/multimedia/ffmpegmediaplugin.dll`（Qt 6.12 默认后端）与其 FFmpeg 依赖 `avcodec-63.dll`、`avformat-63.dll`、`avutil-61.dll`、`swresample-7.dll`、`swscale-10.dll`；这些都在 Qt 安装目录的 `bin/` 下。`cmake --build build --target deploy`（`windeployqt`）会自动拷贝，仓库 `dist/QFlutter-debug-win64` 也已随附
- C++17 编译器（Windows 下使用 MinGW 64-bit）
- Flutter SDK（用于构建 Dart bundle）
- Flutter 依赖（`flutter_app/pubspec.yaml`）：`flame` 1.38.x、`flame_forge2d` 0.19.3+7（传递依赖 `forge2d` 0.14.x），首次 `flutter pub get` 自动下载
- WebView2 外部纹理（仅 Windows）：系统需安装 Microsoft Edge WebView2 Runtime（Windows 11 自带，或随 Edge 安装；也可用 Evergreen Bootstrapper 安装）；构建所需的 `WebView2.h` 与 x64 `WebView2Loader.dll` 已放在 `third_party/webview2/`，无需联网下载 NuGet 包；CMake 在 Windows 上链接 `d3d11` / `dxgi` / `ole32` / `uuid` / `user32` / `gdi32` / `advapi32`，并在构建后自动把 `WebView2Loader.dll` 复制到可执行文件旁
- `flutter_embedder_sdk/` 中与引擎版本匹配的 `include/embedder.h`、`lib/windows-x64/debug/flutter_engine.dll` 和 `lib/windows-x64/debug/icudtl.dat`（CMake 默认优先查找 `lib/<平台>/<debug|release|profile>/`，找不到时回退到旧的 `lib/` 平铺路径）
- **应用图标**：`resources/app.ico` 经 `resources/app.rc` 编入 `QFlutter.exe`（资源管理器 / 快捷方式 / 任务栏图标），`resources/qflutter.qrc` 内嵌的 32 / 64 / 256 PNG 供运行时 `QGuiApplication::setWindowIcon` 使用（标题栏、Alt-Tab 与副窗口），并在 `main.cpp` 中调用 `SetCurrentProcessExplicitAppUserModelID("QFlutter.QFlutter.Desktop")` 让同一进程的所有窗口在任务栏归为一组。当前图标为蓝色渐变圆角方块 + 白色「Q」字标；要改图标，编辑 `resources/render_icon.py`（Pillow 生成 1024 母版并导出各尺寸 PNG 与 ICO）后运行 `python resources/render_icon.py`，再重新构建即可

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

### 一键打包 / One-command packaging

**中文**

`scripts/package.sh`（Git Bash 中运行；Windows 也可通过 `scripts\package.bat` 启动）串联完整打包流程：按需配置 CMake（`MinGW Makefiles`）→ 构建全部目标（含 `flutter build bundle` 与资源同步）→ 运行 `ctest` → 用 `windeployqt` 部署 Qt 运行库、平台/多媒体插件、FFmpeg 与 MinGW 运行库 → 复制 `QFlutter.exe`、`flutter_engine.dll`、`icudtl.dat`、`WebView2Loader.dll` 与 `flutter_assets/` → 校验必需文件 → 生成 `dist/QFlutter-debug-win64.zip`。

```bash
./scripts/package.sh                        # Debug 构建 + 测试 + 打包 zip
./scripts/package.sh --skip-build           # 复用现有构建产物，仅重新部署打包
./scripts/package.sh --release --no-tests   # Release 构建，不跑测试
./scripts/package.sh --with-aot --name QFlutter-debug-aot-win64
./scripts/package.sh --no-zip               # 只保留 dist/<name>/ 目录
```

- 工具链自动探测：Qt（`--qt` / `$QT_ROOT` / CMakeCache `CMAKE_PREFIX_PATH` / `D:/software/QT/*/mingw_64` 等）、MinGW（`--mingw-bin` / CMakeCache `CMAKE_CXX_COMPILER` / Qt `Tools/mingw*_64`）、CMake（`--cmake` / PATH / CMakeCache / Qt `Tools/CMake*`）、Flutter（`--flutter` / `$FLUTTER_EXECUTABLE` / CMakeCache / PATH）；可用 `--build-dir`、`--dist`、`-j` 覆盖，`--help` 查看全部选项。
- 默认每次清空并重建 `dist/<name>/`；构建目录不存在时会自动 `cmake -S . -B <build-dir> -G "MinGW Makefiles"`，首次缺少 `flutter_app/.dart_tool/package_config.json` 时先执行 `flutter pub get`。仓库自带的 `flutter_engine.dll` 是 debug/JIT 引擎；`--with-aot` 仅把 `flutter_aot/` 一并放入包内（实际运行 AOT 仍需 AOT 版引擎）。

**English**

`scripts/package.sh` (run from Git Bash, or launch `scripts\package.bat` on Windows) chains the full packaging pipeline: configure CMake on demand (`MinGW Makefiles`) → build all targets (including `flutter build bundle` and asset sync) → run `ctest` → deploy the Qt runtime, platform/multimedia plugins, FFmpeg and MinGW runtime with `windeployqt` → copy `QFlutter.exe`, `flutter_engine.dll`, `icudtl.dat`, `WebView2Loader.dll` and `flutter_assets/` → verify required files → produce `dist/QFlutter-debug-win64.zip`.

```bash
./scripts/package.sh                        # Debug build + tests + zip
./scripts/package.sh --skip-build           # repackage from existing build output
./scripts/package.sh --release --no-tests   # Release build without tests
./scripts/package.sh --with-aot --name QFlutter-debug-aot-win64
./scripts/package.sh --no-zip               # keep only dist/<name>/
```

- Toolchain auto-detection: Qt (`--qt` / `$QT_ROOT` / CMakeCache `CMAKE_PREFIX_PATH` / `D:/software/QT/*/mingw_64`, ...), MinGW (`--mingw-bin` / CMakeCache `CMAKE_CXX_COMPILER` / Qt `Tools/mingw*_64`), CMake (`--cmake` / PATH / CMakeCache / Qt `Tools/CMake*`), Flutter (`--flutter` / `$FLUTTER_EXECUTABLE` / CMakeCache / PATH). Override with `--build-dir`, `--dist`, `-j`; see `--help` for every option.
- Each run wipes and rebuilds `dist/<name>/`. A missing build directory is configured automatically with `cmake -S . -B <build-dir> -G "MinGW Makefiles"`, and `flutter pub get` runs first when `flutter_app/.dart_tool/package_config.json` is absent. The bundled `flutter_engine.dll` is a debug/JIT engine; `--with-aot` only adds `flutter_aot/` to the package (running AOT still requires an AOT-enabled engine).

## 当前状态 / Status

**已实现 (Implemented)**

- 窗口创建、缩放、最大化、关闭与干净退出
- Flutter 视图铺满窗口，支持 DPI 变化
- 鼠标移动、悬停、按下、松开、滚轮事件
- 自动复制与探测引擎库、ICU、Flutter 资源
- JIT / AOT 双启动模式：`--mode auto|jit|aot`、`--app-so`，AOT 通过 `FlutterEngineCreateAOTData` / `aot_data` / `FlutterEngineCollectAOTData` 管理快照生命周期，CMake 自动同步 `flutter_aot/`（当前引擎 SDK 为 JIT 构建，实际运行 AOT 需替换为 AOT 版引擎）
- 单引擎多窗口：`FlutterEngineAddView` / `FlutterEngineRemoveView` + OpenGL `FlutterCompositor`，支持创建/关闭副窗口、窗口间独立渲染与输入
- 显示刷新率 VSync 调度：`FlutterVsyncScheduler` 按 `QScreen::refreshRate()`（60Hz 实测帧间隔 16.67ms、投递延迟中位数约 0.6ms）生成绝对时间网格，独立线程高精度定时 + GUI 线程投递 `FlutterEngineOnVsync`；OpenGL 上下文 `swapInterval = 0` 只保留单一节流机制；窗口切换显示器/刷新率变化自动跟随，引擎关闭前归还全部 baton
- 模块化架构：`QFlutterApplication` / `FlutterEngineManager` / `FlutterViewManager` / `QtWindowManager` / `FlutterRenderer` / `TextureManager` / `FlutterTaskRunner` / `FlutterVsyncScheduler` / `FlutterPlatformChannel`
- 插件化平台通道：`FlutterPlugin` 插件基类 + `PluginLoader` 加载器 + `WindowPlugin`（`qflutter/window`）+ `TextInputPlugin`（`flutter/textinput`）+ `MouseCursorPlugin`（`flutter/mousecursor`）+ `LifecyclePlugin`（`flutter/lifecycle`）+ `SettingsPlugin`（`flutter/settings`）+ `TexturePlugin`（`qflutter/texture`），新增通道只需实现插件类并在 `PluginLoader::loadBuiltins()` 注册；插件基类提供 `onEngineStarted` / `onEngineStopping` 钩子，供需要向 Dart 推送状态的插件在引擎就绪时发送初始值
- 键盘 / 文本输入（IME）：原生 IME 组合（候选窗定位到 Flutter 光标、密码框 `obscureText`）、英文字符与中文提交、Backspace / Delete / Enter（单行 `done` 提交、多行换行）、方向键 / Home / End / Tab 焦点切换 / Shift 选区 / Ctrl+A·C·X·V（导航与快捷键转发到 Flutter 框架执行）；所有宿主窗口的按键都会转发给 Flutter，普通控件、快捷键与游戏无需激活文本框也能接收键盘输入；`flutter_app/lib/input_test_page.dart` 提供单行 / 多行 / 密码测试页，主窗口 `输入测试窗口 / IME Test` 按钮打开独立子窗口测试
- 鼠标光标：`MouseCursorPlugin` 实现 `flutter/mousecursor` 通道的 `activateSystemCursor`，把框架 `SystemMouseCursors` 的全部 kind 映射为 Qt 光标（`click`→手型、`text`→I 型、`grab`/`grabbing`→抓手、`resize*`→方向/对角箭头、`none`→隐藏等），按 device（即 viewId）对相应窗口 `QWindow::setCursor`，按钮悬停、文本框、拖拽等场景光标随框架切换；`flutter_app/lib/cursor_test_page.dart` 提供逐秒循环全部 kind 的光标测试页（主界面「光标测试 / Cursor Test」按钮打开，或构建时加 `--dart-define=QFLUTTER_CURSOR_TEST=true` 直接作为主页面）
- 应用生命周期与系统设置：`LifecyclePlugin` 监听全部窗口的可见/最小化/焦点变化并通过 `AppLifecycleTracker` 推导 `resumed` / `inactive` / `hidden`，合并同一轮事件后经 `flutter/lifecycle`（StringCodec）发送；`SettingsPlugin` 读取 Windows 深浅色/高对比度、文字缩放与 24 小时制，经 `flutter/settings`（JSONMessageCodec 原始 JSON 对象，由引擎转发到 Dart `PlatformDispatcher`）在启动时及变化时推送。`flutter_app/lib/system_test_page.dart` 测试页（主界面「生命周期/设置 / Lifecycle & Settings」按钮打开）实时显示 Dart 收到的生命周期状态、平台亮度、文字缩放与 24 小时制，并记录生命周期迁移历史；`tests/plugin_tests.cpp`（目标 `qflutter_plugin_tests`）覆盖状态机、消息名称与设置 JSON 编码
- 消息编解码与 BasicMessageChannel：`StandardMessageCodec`（13 种类型标签、8/4 字节对齐、嵌套/类型化数组、任意类型 Map key，并暴露流式 `Reader` / `Writer`）与 `JSONMessageCodec`（UTF-8 JSON，保留 int/double/-0.0，拒绝 NaN/Infinity 与非字符串 Map key）已实现为可复用宿主编解码器；`FlutterMethodCodec` 复用 `StandardMessageCodec` 实现 `StandardMethodCodec`（方法调用解码、0/1 响应信封，`FlutterMethodCall` 保留完整 `FlutterValue` 参数），`FlutterJSONMethodCodec` 基于 `JSONMessageCodec` 实现 JSON 方法通道；`CodecTestPlugin` 提供 `qflutter/codec/standard` 与 `qflutter/codec/json` 两个回显通道，`flutter_app/lib/codec_test_page.dart` 测试页（主界面「编解码测试 / Codec Test」按钮打开）逐项校验 35 个 Standard 用例与 24 个 JSON 用例的往返类型与内容；`tests/codec_tests.cpp`（目标 `qflutter_codec_tests`）覆盖值往返、流式对齐、方法调用/信封字节格式与 JSON 方法通道
- Flutter + Flame 小游戏（打砖块）：`flutter_app/lib/games/brick_breaker/` 改编自 MIT 开源项目 [`ufrshubham/brick_breaker`](https://github.com/ufrshubham/brick_breaker)（许可证与署名见该目录 `LICENSE.md`），使用 Flame 1.38 + flame_forge2d 碰撞物理；支持发球准备、9×6 彩色砖块（分值按行递减）、3 条生命、过关 / 失败判定、击碎砖块后球速递增、挡板反弹角度控制、暂停与重开；鼠标悬停 / 拖拽移动挡板，`A`/`D` 或 `←`/`→` 键盘操作，`空格` 发球，`P` 暂停，`R` 重开；界面包含得分 / 剩余砖块 / 生命 HUD 与发球提示、暂停、胜利、失败卡片；主界面「砖块破坏者小游戏 / Brick Breaker」按钮打开 560×720 独立窗口；`flutter_app/test/brick_breaker_test.dart` 含 7 项规则单测与 6 项 GameWidget 集成测试（含真实物理碰撞破砖）
- 外部纹理（Flutter `Texture` 控件）：`TextureManager` 实现外部纹理完整管线 —— `createTexture` / `updateTexture` / `destroyTexture`（GUI 线程，RGBA8888 校验与紧致打包），`FlutterEngineRegisterExternalTexture` / `MarkExternalTextureFrameAvailable`，引擎光栅线程 `gl_external_texture_frame_callback` 内按需创建/更新 GL 纹理并恢复 GL 状态，`present_view` 正常合成 `Texture` 图层；`destroy` 与退出时在共享上下文释放 GL 纹理。`TexturePlugin`（`qflutter/texture`）用 `QTimer` + `QPainter`（`TextureDemoRenderer`）原生绘制动画帧演示，`flutter_app/lib/texture_test_page.dart`（主界面「纹理测试 / Texture Test」按钮打开 800×700 窗口）显示 `Texture(textureId: id)` 并支持暂停/继续、重新创建、分辨率（192/256/320）与帧率（15/30/60）切换，以及原生帧/已提交帧/GL 上传遥测；`tests/texture_tests.cpp`（目标 `qflutter_texture_tests`，70 checks）覆盖尺寸校验、紧致/带行跨度打包、拒绝非法输入、演示帧格式/不透明/确定性/动画变化；`flutter_app/test/texture_test_page_test.dart` 4 项 widget 测试覆盖创建与遥测轮询、暂停/继续、重建与销毁、失败重试
- 剪贴板与统一 Dart 封装包：`ClipboardPlugin`（`qflutter/clipboard`）提供 `getText` / `setText` / `hasText` / `clear` / `getFormats`（文本上限 8 MiB），`tests/clipboard_tests.cpp` 39 项断言在 offscreen 平台通过；`plugins/qflutter/` 以 `QFlutter.*` 门面封装窗口 / 音频 / 视频 / 纹理 / WebView 纹理 / 鼠标光标 / 生命周期 / 系统设置 / 文本输入 / 编解码 / 剪贴板，`flutter_app/lib` 所有调用点均已迁移（`qflutter_window` 旧包保留但不再被页面直接使用），输入测试页新增复制 / 粘贴剪贴板演示；`flutter_app/test` 64 项、`plugins/qflutter/test` 22 项、`ctest` 6/6 全过
- WebView2 外部纹理（`qflutter/webtexture`）：`WebViewTexture` + `WebTexturePlugin` 把离屏 WebView2（CompositionController + DirectComposition Visual，无可见窗口）经 `Windows.Graphics.Capture` 在 GPU 上捕获，D3D11 staging 回读为 RGBA8888 后通过 `TextureManager::submitRgbaFrame` 零额外拷贝交给引擎光栅线程上传 OpenGL；支持任意尺寸（64..2560）、加载 URL / HTML、鼠标移动/按键/滚轮转发（`SendMouseInput`，纹理像素坐标）、每 400ms 遥测（就绪状态、错误、WebView2 版本、沙箱回退、像素格式、捕获帧/已提交帧/GL 上传、回读耗时、捕获帧率）；受限环境自动 `--no-sandbox` 回退（独立用户数据目录并沿用到后续纹理）；`flutter_app/lib/webview_texture_page.dart`（主界面「WebView 纹理 / WebView Texture」按钮打开 1120×780 窗口，首页默认加载 `https://cn.bing.com/`，演示页按钮可切回内置动画 canvas + Click me 计数 + 滚动列表），`flutter_app/test/webview_texture_page_test.dart` 5 项 widget 测试覆盖创建/遥测/销毁、指针/滚轮/离开事件坐标换算、loadUrl/loadHtml、尺寸重建与失败重试；真实 `QFlutter.exe` E2E 验证首帧显示、点击页面按钮计数 0→1、重建/切 640×360、关闭窗口与主窗口退出（退出码 0）
- 飞书风格聊天列表页面：`flutter_app/lib/feishu_chat_list_page.dart`（主界面「飞书聊天列表 / Feishu Chat」按钮打开 1200×800 窗口）用纯 Flutter 组件复刻飞书桌面端即时消息三栏 + 聊天面板界面：导航栏、可折叠消息分组栏（实时未读 / @我 计数）、会话列表（置顶、搜索 `Ctrl+K`、未读徽标、免打扰红点、`[草稿]` / `[有人@我]` 高亮、群聊九宫格头像、标签）、聊天面板（气泡、已读、回应、文件卡片、草稿同步与发送）；`flutter_app/test/feishu_chat_list_page_test.dart` 7 项 widget 测试覆盖布局 / 徽标、选中清除未读、搜索与空状态、分组过滤、草稿与发送、分组折叠、导航切换；`flutter analyze` 无问题、`flutter test` 52 项全过，真实 `QFlutter.exe` 验证打开、群聊 / 文件会话渲染、分组筛选、草稿回显与发送
- 音频频谱播放器（`qflutter/audio`）：`AudioPlugin` 以 `QMediaPlayer` + `QAudioOutput` 播放音频并通过 `QAudioBufferOutput::audioBufferReceived` 同步抓取解码 PCM（Float32 / Int16 / Int32 / UInt8 下混为单声道，遥测采样率 / 声道 / 格式 / 缓冲与帧计数），`SpectrumAnalyzer` 以 2048 点 Hann 窗 radix-2 FFT 输出 64 个对数频段（30 Hz~16 kHz，上界随采样率收缩）、`level` 与 `bass`（快攻慢衰包络），33 ms 定时推送 `onSpectrum`、状态变化推送 `onState`，支持播放 / 暂停 / 停止 / 定位 / 音量 / 单曲循环（`setLoops(Infinite)` + `EndOfMedia` 兜底）/ `getState` / `pickFile` / `release`；`flutter_app/lib/audio_spectrum_page.dart`（主界面「音频频谱 / Audio Spectrum」按钮打开 1200×800 窗口）用 `Ticker` 60 Hz 平滑 + `CustomPainter` 渲染频谱柱 / 镜像反射 / 粒子 / 频率刻度、随 `level` 旋转随 `bass` 脉动的黑胶合成波封面、发光滑块与 LRC 同步歌词（`ShaderMask` 渐变高亮、自动滚动、上下渐隐），内置原创演示曲 `assets/audio/neon_horizon.mp3` 与中英文歌词 `neon_horizon.lrc`（运行时写入临时目录交给 QMediaPlayer），支持打开本地音频并读取同名 `.lrc`；`tests/spectrum_tests.cpp`（目标 `qflutter_spectrum_tests`，7 组 832 项断言）与 `flutter_app/test/audio_spectrum_page_test.dart` 12 项测试覆盖分析器与页面交互，`flutter analyze` 无问题、`flutter test` 52 项全过、`ctest` 4/4 通过，真实 `QFlutter.exe` 验证播放、频谱 / 歌词同步、暂停恢复、定位、音量与单曲循环
- 日志模块 `include/log/log.h`：提供 `logD` / `logI` / `logW` / `logE` 函数（分别对应 `qDebug` / `qInfo` / `qWarning` / `qCritical`），统一输出 `[QFlutter][scope] ...`（scope：`app` / `engine` / `view` / `window` / `render` / `platform` / `input`），记录引擎生命周期、视图添加/移除、窗口事件与平台通道调用
- 平台通道示例插件 `qflutter_window`：`getSize` / `setSize` / `setMinSize` / `center`（可指定 `viewId`）、`openWindow` / `closeWindow`

**未完成 (Not yet implemented)**

- 无障碍
- 应用退出请求（`System.requestAppExit`）与 `paused` / `detached` 生命周期状态（桌面端当前只推送 `resumed` / `inactive` / `hidden`）
- Linux / macOS 实测（目前仅在 Windows 上验证）
- 平台视图（platform views）合成；多窗口下的完整焦点/窗口层级 API

## 许可证 / License

未指定。 / Not specified.
