# QFlutter 视频播放插件方案（纹理优先 + 可选原生叠层）

> 状态：**M1 已实现（仅 texture 模式；overlay 模式不做，`mode` 字段保留）**
> 适用工程：`D:/workspace/QFlutter`（Qt 6.12.1 MinGW + Flutter Embedder，单引擎多窗口，已有外部纹理管线 WebView2 / 音频频谱插件）

---

## 1. 目标与范围

做一个 **Qt 侧解码 / Flutter 侧 UI** 的视频播放插件，沿用现有两个成熟模式：

- `AudioPlugin`（`qflutter/audio`）的 **会话式 API + 事件回推** 风格（open/play/pause/seek/volume/loop/pickFile + `onState`/`onSpectrum`）；
- `WebTexturePlugin`（`qflutter/webtexture`）的 **`textureId` 句柄 + 遥测** 风格（create/destroy/getInfo + 统计计数器）。

"同时支持纹理方案" 在方案里落成 **同一会话核心、两种呈现模式**：

| 模式 | 画面去向 | 优点 | 代价 | 定位 |
|---|---|---|---|---|
| **`texture`（默认，首选）** | `QVideoSink` → RGBA8888 → `TextureManager` → Flutter `Texture` 控件 | 可被 Flutter 任意布局裁剪/圆角/变换/叠层；多窗口天然支持；交互/进度条/字幕全部走 Flutter；与现有 `TextureManager` 直接复用 | 每帧 CPU 转换 + 上传（带宽）；4K60 需优化；首帧前需要占位 | **MVP 主路径** |
| **`overlay`（可选，M4）** | 同级无边框原生 `QWindow`，`QPainter` 直接 `QVideoFrame::paint`（或 `QVideoWidget`，需引入 Qt6::Widgets） | 不做 CPU 拷贝，接近播放器原生性能；可播放硬件直出流 | 不能被 Flutter 裁剪/遮挡（永远浮在画面之上）；窗口移动/缩放要同步 rect；会抢走该区域的鼠标事件；滚动容器里要自行隐藏 | 仅当 4K60 或硬件直出成为硬需求时再做 |

> 建议先只做 `texture`，但 **API 从第一天就按双模式留口**（`videoId` 句柄 + `mode` 字段 + `textureId` 可为 0），后加 overlay 不改 Dart 契约。

非目标（v1 不做）：网络流（HLS/RTSP）、字幕轨样式、HDR 精确色调映射、逐帧精确 seek、多音轨切换、DRM。

---

## 2. 可复用的现有资产

| 资产 | 位置 | 用途 |
|---|---|---|
| `TextureManager` | `include/TextureManager.h` | `createTexture(w,h)` / `submitRgbaFrame(id,w,h,QByteArray&&)`（零额外拷贝移动语义）/ `destroyTexture`；**只保留最新帧**（`generation`），raster 线程上传时自动丢弃陈旧帧；`Stats{framesSubmitted, framesUploaded, glReady}` 直接当遥测 |
| 帧回调 | `src/TextureManager.cpp::acquireFrame` | raster 线程在引擎 GL 上下文内把 `pixels` 上传为 `GL_RGBA8` 纹理，尺寸变化时惰性重建 GL 纹理 —— 分辨率切换/首帧尺寸变化无需重建 textureId |
| 音频会话经验 | `src/plugins/AudioPlugin.cpp` | `QMediaPlayer + QAudioOutput`；`EndOfMedia` + `setLoops(Infinite)` 循环兜底；`setLoop` 后主动 `pushState` 防状态覆盖；`GetOpenFileNameW` 文件对话框；33 ms `PreciseTimer` 事件推送；`QAudioBufferOutput` 抓 PCM → `SpectrumAnalyzer` |
| 纹理插件范式 | `src/plugins/WebTexturePlugin.cpp` | 句柄 map、错误码风格（`INVALID_ARGS`/`CREATE_FAILED`/`NO_ENGINE`）、`getInfo` 遥测字段、`onEngineStopping`/`shutdown` 清理、资源路径写法 |
| 依赖与部署 | `CMakeLists.txt`、`dist/` | 已链接 `Qt6::Multimedia`，已部署 `Qt6Multimedia/Qt6Network + ffmpegmediaplugin + av*/sw* DLL` —— 视频解码**不需要新增任何运行库** |
| Dart 范式 | `flutter_app/lib/audio_spectrum_page.dart` + `test/audio_spectrum_page_test.dart` | MethodChannel 事件处理、`_FileAssetBundle` 注入、`formatAudioTime()` 可直接复用、widget 测试驱动方式（`handlePlatformMessage` 模拟宿主事件） |
| 主窗口入口 | `flutter_app/lib/main.dart` | `*Views` 集合 + `_open*Window()` + 按钮模式，照抄 `audioSpectrumViews` |

---

## 3. 总体架构

```
Flutter (Dart)                                        Qt Host (GUI thread)
┌─────────────────────────────┐                      ┌──────────────────────────────────────────┐
│ VideoPlayerPage             │                      │ VideoPlugin (qflutter/video)             │
│  ├─ VideoTexture widget     │  MethodChannel       │  └─ map<videoId, VideoSession>           │
│  │   ├─ mode=texture ───────┼── invoke('create'…) ─→│       ├─ QMediaPlayer                    │
│  │   │    Texture(textureId)│ ←─ onVideoState ─────│       ├─ QAudioOutput (+QAudioBufferOutput)│
│  │   └─ mode=overlay        │                      │       ├─ QVideoSink                      │
│  │        SizedBox + rect ──┼── invoke('setRect'…) →│       │    └─ videoFrameChanged(frame)     │
│  └─ 控制条 / 进度 / 遥测     │                      │       ├─ VideoFrameConverter (QImage→RGBA) │
└─────────────────────────────┘                      │       └─ publish → TextureManager ────────┼─→ Flutter Engine
                                                     │                                    raster 线程上传 GL 纹理
                                                     └──────────────────────────────────────────┘
```

数据流（texture 模式，一帧的生命周期）：

1. `QMediaPlayer` 解码（ffmpeg 后端，Windows 下自动 D3D11VA 硬解）→ `QVideoSink::videoFrameChanged(const QVideoFrame&)`（**GUI 线程**）。
2. `VideoFrameConverter`：`frame.toImage()` →（必要时）`convertToFormat(QImage::Format_RGBA8888)` → 按旋转/缩放策略处理 → 拷成紧致 `QByteArray`（w×h×4）。
3. 背压与节流：跳过重复时间戳帧；`TextureManager` 只保留最新帧，raster 慢时自动覆盖旧帧（丢弃计数）。
4. `TextureManager::submitRgbaFrame(textureId, w, h, std::move(bytes))` → 引擎下一次合成在 raster 线程上传 GL 并绘制 `Texture`。
5. 每 33 ms（及状态变化时）宿主推送 `onVideoState`：进度、时长、状态、实际帧尺寸/旋转、帧计数、转换耗时、错误等。

---

## 4. 宿主侧详细设计

### 4.1 文件规划

```
include/plugins/VideoPlugin.h        # qflutter/video 通道：参数校验、句柄表、事件编码
include/plugins/VideoSession.h       # 单个视频会话：player + sinks + 状态机 + 遥测
include/plugins/VideoFrameConverter.h# 纯转换逻辑（QImage → 紧致 RGBA8888），可单测
src/plugins/VideoPlugin.cpp
src/plugins/VideoSession.cpp
src/plugins/VideoFrameConverter.cpp
src/plugins/PluginLoader.cpp         # 注册
tests/video_tests.cpp                # qflutter_video_tests（链接 Qt6::Core Qt6::Gui）
```

### 4.2 `VideoSession`（每视频一个）

| 成员 | 说明 |
|---|---|
| `QMediaPlayer* player` | 音视频统一由 Qt Multimedia 播放，负责 A/V 同步、seek、循环、倍速 |
| `QAudioOutput* audio` | 音量 0..1、静音；**M3 可选** 挂 `QAudioBufferOutput` + `SpectrumAnalyzer`（`audioSpectrum=true` 才开） |
| `QVideoSink* sink` | `player->setVideoSink(sink)`；`connect(sink, &QVideoSink::videoFrameChanged, …)`；`subtitleTextChanged`（6.12 自带，未来可把字幕文本交给 Flutter 排版） |
| `QTimer tick(33ms, PreciseTimer)` | 推送 `onVideoState`（同音频插件的节拍） |
| `int64_t textureId` | texture 模式为 `TextureManager` id；overlay 模式为 0 |
| 状态机 | `idle → loading → ready → playing ⇄ paused → ended`；异常 → `error`（复用音频插件字符串，Dart 端一套文案） |
| 遥测 | `framesDelivered`（进入会话）、`framesPublished`（成功提交纹理）、`framesSkippedDuplicate`、`convertMicros` 最近/均值、`audioBuffers`、`decodedFrames`、`videoWidth/Height`、`rotation`、`streamFrameRate`、`pixelFormat` |

关键行为：

- **打开**：`player->stop(); player->setSource(QUrl::fromLocalFile(path)); player->setLoops(loop ? Infinite : 1);` 与音频一致；本地文件先做存在性/空文件校验（`FILE_NOT_FOUND` / `OPEN_FAILED`）。
- **循环**：`setLoops(Infinite)` + `EndOfMedia` 兜底 `QTimer::singleShot(0, …) { setPosition(0); play(); }`，并在 `setLoop` 后 `pushState()`（吸收音频插件被 `pushState` 覆盖 `_loop` 的教训）。
- **seek**：`setPosition(clamp(ms, 0, duration))`；暂停状态下 seek 后 Qt 仍会送一帧新画面 → 纹理自动更新为 seek 目标帧（需实测确认，若 Qt 不送帧，可在 seek 完成后 `player->play(); pause()` 或标记状态）。
- **首帧前**：`TextureManager` 里没有像素时 `frameCallback` 返回 false，Dart `Texture` 不绘制；页面显示占位图/加载指示，直到 `onVideoState` 中 `hasFrame=true`。
- **窗口关闭/销毁**：Dart `dispose()` 发 `destroyVideo`（停 tick → `player->stop()` → `setSource({})` → `textures->destroyTexture` → 移除 map）；`onEngineStopping` 停所有 tick；`shutdown` 释放全部会话（与音频、WebView 纹理一致）。

### 4.3 `VideoFrameConverter`

```cpp
struct ConvertResult {
    QByteArray rgba;      // 紧致 RGBA8888，w*h*4
    int width = 0, height = 0;
    bool rotated = false; // 是否应用了旋转元数据
    qint64 micros = 0;    // 转换耗时
};
ConvertResult convert(const QVideoFrame& frame, const ConvertOptions& opt);
```

- **v1 实现**：`QImage img = frame.toImage();` → 目标格式非 `Format_RGBA8888` 则 `img = img.convertToFormat(QImage::Format_RGBA8888);` → 逐行 `memcpy`（`QImage::Format_RGBA8888` 的 `bytesPerLine()` 可能带对齐，仍按行拷）→ 返回。
- **旋转**：Qt 6.12 `QVideoFrame::rotation()` 明确存在，但 `toImage()` 是否已应用旋转需**实测一个带 90° 旋转元数据的竖屏样片**。若未应用：优先在转换阶段用 `QImage::transformed(QTransform().rotate(90))`（成本一次额外拷贝），或在 Dart 用 `RotatedBox`（零成本，但 `Texture` 尺寸按原始宽高比传给 `AspectRatio` 时要交换分子分母）。建议：**Dart 端 `RotatedBox`，转换阶段只输出原始像素**，并把 `rotation` 放进遥测。
- **可选缩放**：参数 `maxWidth`（0=不缩放），`img.scaledToWidth(maxWidth, Qt::SmoothTransformation)`；默认关闭，4K 源在小窗显示时可减半带宽。
- **色彩**：v1 假设 SDR / `toImage()` 输出按 Qt 的颜色管理转到 sRGB；HDR/10-bit 源会有截断/色偏风险，列为风险 R4，遥测里记录源 `QVideoFrameFormat::colorSpace()/colorTransfer()`（若有 API 可用，实测确认）。

### 4.4 背压、去重与性能预算

- **去重**：记录上一次 `startTime()`；`QVideoSink` 在显示刷新率高于视频帧率时会重复送同一帧（尤其 24/30 fps 源），重复帧直接 `framesSkippedDuplicate++` 返回，不做转换与提交。
- **只留最新帧**：`TextureManager::submitRgbaFrame` 用 `std::move` 覆盖旧槽位；引擎 raster 消费不过来时旧帧被覆盖 → 天然丢帧策略，配合 `framesSubmitted - framesUploaded` 得丢帧数。
- **转换线程**：v1 在 GUI 线程同步转换（1080p 预期 2~6 ms，需实测）；若 p95 > 8 ms 或出现掉帧：
  - 软解帧（`frame.handleType() == NoHandle`）可把 `QVideoFrame`（隐式共享、引用计数）排到工作线程转换，再回 GUI 线程提交纹理；
  - 硬解帧（`RhiTextureHandle`）的 `toImage()` 涉及 GPU 回读，必须留在 GUI 线程或与 `QVideoSink::setRhi` 协作（见 4.6）。
- **内存带宽预算**（每帧 RGBA8888）：
  - 1080p30：8.3 MB × 30 = 250 MB/s 写 + GL 上传 250 MB/s ≈ 0.5 GB/s，可接受；
  - 1080p60：≈ 1 GB/s；4K60：≈ 4 GB/s —— 纯 CPU 双拷贝会顶到内存带宽，**4K60 是必须走 4.6 / overlay 的分界线**。
- 每次提交的 `QByteArray` 是 8 MB 级新分配；v2 可做缓冲池（`TextureManager` 消费完后把旧 buffer 还回池），减少堆抖动。

### 4.5 音视频协同

- 播放/暂停/seek/倍速/音量/静音全部复用 `QMediaPlayer`：`setPlaybackRate(double)`、`QAudioOutput::setMuted(bool)`、`setVolume`。
- A/V 同步由 `QMediaPlayer` 保证，我们的丢帧策略只影响"显示帧"，不影响音频时钟。
- 音频频谱（可选）：`audioSpectrum=true` 时挂 `QAudioBufferOutput`，复用 `SpectrumAnalyzer`，在 `onVideoState` 里附带 `bands`(Float64List 64)/`level`/`bass`（或单独 `onVideoSpectrum`）；默认关闭，避免不必要开销。
- 纯音频文件也能播（texture 模式无帧，Dart 显示音频可视化占位）——顺手获得"从视频页打开 mp3"的兜底能力。

### 4.6 后续高性能路径（不进 v1，评审时决定优先级）

| 路径 | 做法 | 风险/前提 |
|---|---|---|
| C. PBO / 缓冲池 | `TextureManager` 改 PBO 双缓冲或至少 buffer 池，减少 raster 上传 stall | 改动共享基础设施，需回归 texture/webtexture 测试 |
| B. D3D11 → GL 互操作 | 类似 `WebViewTexture`：硬解表面留在 D3D11，用 `WGL_NV_DX_interop` 绑到 GL 纹理，`TextureManager` 新增 `registerExternalGlTexture` 直接返回外部 GL 名（`FlutterOpenGLTexture.name`） | 扩展名在 NVIDIA/AMD 常见，Intel 驱动不保证；需要直接接触 Qt 内部 D3D11 句柄（Qt 6.12 只暴露 `RhiTextureHandle`，取原生句柄要 QRhi 私有接口，稳妥性差） |
| A. QRhi 共享 | `QVideoSink::setRhi(rhi)` 让 Qt 把帧渲染进我们提供的 QRhi 纹理；再与引擎共享 OpenGL 上下文做 GL 导入 | 需要以引擎 GL 上下文创建 QRhi OpenGL 后端并验证跨线程上传，属于 spike，不保证可行 |
| D. overlay 模式 | 见 §1 表；完全绕开每帧拷贝 | 仅适合"整块矩形视频区"，失去 Flutter 合成能力 |

**结论**：v1/M2 用 CPU RGBA，够 1080p30；若目标含 4K60 或高码率 60fps，优先做 C（成本最低、无兼容性风险）+ 可选降采样，把 A/B/overlay 留作 M4 调研。

---

## 5. 平台通道契约 `qflutter/video`

`StandardMethodCodec`，宿主用 `StandardMessageCodec::Writer` 手工编码事件（同 `AudioPlugin::encodeMethodCall`）。

### 5.1 方法

| Method | 参数 | 返回 | 说明 |
|---|---|---|---|
| `createVideo` | `mode`=`"texture"`/`"overlay"`（默认 texture）；`width`/`height` 初始纹理尺寸（默认 1280×720，64..2560）；`loop` bool 默认 false；`volume` 0..1 默认 0.8；`muted` bool；`audioSpectrum` bool 默认 false；`rate` 默认 1.0 | `{videoId, textureId, mode, width, height}` | texture 模式立即 `createTexture(width,height)` 让 Dart 马上能挂 `Texture`；首帧到达后由 `TextureManager` 惰性按实际尺寸重建 GL 纹理。错误 `CREATE_FAILED`/`INVALID_ARGS` |
| `destroyVideo` | `videoId` | `null` | 停播、释放纹理、移除会话；幂等 |
| `open` | `videoId`；`path`（本地文件，v1）或 `url`（预留） | `{ok, path, title}` | 错误 `VIDEO_NOT_FOUND`/`OPEN_FAILED`/`INVALID_ARGS` |
| `play` / `pause` / `stop` | `videoId` | `{ok: true}` | `stop` 后位置归零并保留末帧 |
| `seek` | `videoId`、`positionMs` | `{ok, positionMs}` | 非有限值 `INVALID_ARGS` |
| `setVolume` / `setMuted` | `videoId`、`volume` / `muted` | `{ok, …}` | |
| `setLoop` | `videoId`、`enabled` | `{ok, loop}` | |
| `setRate` | `videoId`、`rate`（0.25..4.0） | `{ok, rate}` | 越界夹紧 |
| `setOverlayRect` | `videoId`、`x,y,w,h`（Flutter 逻辑像素，相对 view 客户区）、`visible` bool | `{ok}` | overlay 模式专用；texture 模式返回成功但忽略 |
| `pickFile` | — | `{path}` | Win32 `GetOpenFileNameW`，过滤 `mp4;m4v;mkv;webm;mov;avi;wmv;ts;flv;mp3;wav;m4a`；取消返回空串 |
| `getInfo` | `videoId` | 遥测 map | 字段见 5.3 |
| `releaseAll` | — | `null` | 可选：窗口关闭前批量清理 |

### 5.2 宿主 → Dart 事件

- **`onVideoState`**：状态/元数据/错误/首帧/尺寸变化时立即推，播放中每 33 ms 推一次（同音频插件节拍）。字段：

  | 字段 | 类型 | 说明 |
  |---|---|---|
  | `state` | String | `idle/loading/ready/playing/paused/ended/error` |
  | `videoId` | int | |
  | `title/artist/album/path` | String | `QMediaMetaData`（复用音频 `readMeta` 思路） |
  | `positionMs/durationMs` | int | |
  | `volume` | double | |
  | `loop` / `muted` / `rate` | bool/bool/double | |
  | `hasVideo/hasFrame` | bool | 有无视频轨 / 是否已出帧 |
  | `videoWidth/videoHeight` | int | 当前帧实际像素尺寸 |
  | `rotation` | int | 0/90/180/270（`QtVideo::Rotation` 映射） |
  | `streamFrameRate` | double | `QVideoFrame::streamFrameRate()`（0 表示未知） |
  | `pixelFormat` | String | 源 `QVideoFrameFormat::PixelFormat` 可读名（如 `NV12`/`YUV420P`/`RGBA64`） |
  | `backend` | String | `ffmpeg` / `windows`（来自 `QMediaPlayer` 或环境变量，实测后填） |
  | `framesDelivered/framesPublished/framesSkippedDuplicate/framesDropped` | int | 帧计数 |
  | `decodedFrames/audioBuffers` | int | PCM 遥测（挂 `QAudioBufferOutput` 时） |
  | `convertMicrosAvg/convertMicrosMax` | int | 转换耗时 |
  | `bands` (Float64List 64) / `level` / `bass` | 可选 | `audioSpectrum=true` 时附带 |
  | `error` | String | 空串表示无错误 |

- **`onVideoSpectrum`**（可选，若决定把频谱与状态拆开）：字段同 `AudioPlugin::onSpectrum`（`bands/level/bass/positionMs/durationMs/state`），复用 `AudioSpectrumPage` 里的 `BandSmoother` 与 `parseBands`。

### 5.3 错误码

`NO_ENGINE`、`INVALID_ARGS`、`VIDEO_NOT_FOUND`、`OPEN_FAILED`、`CREATE_FAILED`、`TEXTURE_FAILED`、`NO_SUCH_METHOD`、`VIDEO_UNSUPPORTED`（后端无法解码的格式/编码，来自 `QMediaPlayer::errorOccurred`）。

---

## 6. Dart 侧设计

```
flutter_app/lib/video_player_page.dart   # 页面 UI（或拆 video/ 子目录：controller + widget + page）
flutter_app/test/video_player_page_test.dart
flutter_app/assets/video/demo_reel.mp4   # 可选：内置演示片（H.264 + AAC，建议 ≤ 1.5 MB）
```

### 6.1 `VideoController`（`ChangeNotifier`）

- 包装 `MethodChannel('qflutter/video')`，`setMethodCallHandler` 接收 `onVideoState` / 可选 `onVideoSpectrum`。
- API：`create({mode, loop, volume, audioSpectrum})` → 得 `videoId/textureId`；`open(path)`、`play()/pause()/stop()`、`seekToFraction(f)`、`setVolume(v)`、`setMuted(b)`、`setLoop(b)`、`setRate(r)`、`pickFile()`、`dispose()`（发 `destroyVideo`）。
- 字段：`VideoState`（状态、进度、视频宽高、旋转、遥测计数、错误）。
- 竞态防护沿用音频页经验：`open` 后用快照回写 `_loop/_volume/_muted` 并 `setState`（宿主 `pushState` 会用宿主默认值覆盖 Dart 侧开关）。

### 6.2 `VideoSurface` widget（双模式）

```dart
VideoSurface(
  controller: ctrl,
  fit: BoxFit.contain,          // AspectRatio(视频宽高比，考虑 rotation 交换) + FittedBox
  borderRadius: BorderRadius.zero,
  placeholder: ...,
)
```

- `texture` 模式：`AspectRatio(aspect, child: ClipRRect(Texture(textureId: id)))`；无帧时叠 `placeholder` + 加载圈；`Texture` 本身不吃手势，手势由外层 `GestureDetector`（点击播放/暂停、双击全屏）处理。
- `overlay` 模式：`AspectRatio` 占位 + `LayoutBuilder`/`RenderBox.localToGlobal` 计算矩形，在 `postFrameCallback` 里 `setOverlayRect(...)`，并在滚动/遮挡/不可见时传 `visible=false`；不承诺可裁剪。

### 6.3 `VideoPlayerPage`（与音频页一致的深色视觉语言）

- 打开 1200×800 副窗口 `QFlutter Video Player`，从 `main.dart` 的「视频播放 / Video Player」按钮进入（`videoViews` ValueNotifier + `_openVideoWindow()`）。
- 左侧播放区：`VideoSurface` + 控制条（播放/暂停、重播、循环、进度条 seek、音量、倍速菜单、`打开视频…` 文件按钮）。
- 右侧信息卡：标题/分辨率/旋转/后端/像素格式/帧率、遥测（delivered/published/skipped/dropped、转换耗时 avg/max、纹理 `framesUploaded`、GL 就绪、按 `stats()` 或 `getInfo` 刷新）、错误提示。
- 可选：内置演示片 + 片单；可选「弹出新窗口」按钮再开一个 800×600 副窗口播放第二个视频（展示单引擎多窗口各自 `Texture` 的能力，类似多标签播放器）。
- 复用 `formatAudioTime()`；若启用频谱，可直接复用 `parseBands` / `BandSmoother`（建议把它们抽到 `lib/audio/` 或保持同文件 export）。

### 6.4 Widget 测试（约 10~12 项）

1. 启动 `createVideo` 参数正确（mode/loop/volume/初始尺寸），返回后 `Texture` 挂上 textureId；
2. `onVideoState(playing, hasFrame=true, videoWidth/Height)` 后占位消失、`AspectRatio` 比值正确；
3. 播放/暂停/重播按钮随状态切换并发出正确方法调用；
4. 进度条点击 → `seek` 参数换算；拖动时不被宿主事件回弹；
5. 音量拖动、静音、倍速、循环开关 → 对应 `set*` 调用；
6. `pickFile` → `open` → 自动播放，标题更新；
7. 错误态（`open` 失败 / `error` 事件）显示错误文本并可重试；
8. 旋转元数据 90° → `AspectRatio` 比值交换 / `RotatedBox`；
9. `dispose` 发送 `destroyVideo`；
10. 遥测字段渲染。

---

## 7. 线程、生命周期与多窗口

- 所有 Qt Multimedia 对象（`QMediaPlayer`/`QVideoSink`/`QAudioOutput`）都活在 GUI 线程，由 `VideoPlugin` 父对象托管；`QVideoSink::videoFrameChanged` 在 GUI 线程同步回调（转换也在该线程完成后再提交纹理，`TextureManager` 自带 mutex）。
- 引擎停止顺序：`onEngineStopping` → 停 tick / 暂停所有会话；`TextureManager::shutdown` 会在引擎停止前销毁纹理；`VideoPlugin::shutdown` 释放会话与 status 对象（destructor 里 `player->stop(); player->setVideoOutput(nullptr)`）。
- 纹理销毁与 raster 线程竞态：`TextureManager::destroyTexture` 仅标记并延迟到 GUI 线程 `deleteTexture`（现有机制，WebView2 已验证）。
- 多窗口：每个副窗口的 Dart `State` 自己 `dispose()` 发 `destroyVideo`；额外兜底 `onEngineStopping` 全清。建议在 `createVideo` 里带可选 `viewId`，为将来"窗口被强关未触发 dispose"预留自动清理钩子（v1 可先不做）。
- 隐藏/最小化：可选 `WidgetsBindingObserver` → 页面不可见时 `pause()`，恢复时按 `wasPlaying` 续播（省电/省解码）。
- 同一时刻多路视频：`TextureManager` 每条纹理独立槽位；建议页面层限制并发（如 ≤ 4），其余自动暂停。

---

## 8. 测试与验收

### 8.1 C++ 单测（`tests/video_tests.cpp`，目标 `qflutter_video_tests`，链接 `Qt6::Core Qt6::Gui`）

- `VideoFrameConverter`：RGBA 输入直通、ARGB32/BGRA 输入转 RGBA 通道顺序正确、宽高非 4 对齐时的紧致打包、行跨度（`bytesPerLine` 带 padding 的 QImage）按行拷贝、旋转标记/交换尺寸逻辑、缩放选项、耗时字段非负。
- 帧节流状态机（把"是否转换/提交"抽成 `FramePacer` 纯逻辑）：同 `startTime` 重复帧跳过、首帧必过、`reset` 后重新接收。
- 状态机：`setLoops`/`EndOfMedia` 重播判定、`setRate`/`setVolume` 夹紧、`seek` 越界夹紧（纯逻辑不依赖播放器实例）。
- 目标 ≥ 100 checks；`ctest` 从 4 项变 5 项。

### 8.2 E2E（真实 `QFlutter.exe`）

1. 生成演示片（开发期用 ffmpeg 一次性生成，提交为资产）：约 10 s、1280×720、30 fps、H.264 Baseline/Main + AAC 48 kHz，例如合成的 synthwave 网格日落动画（与 `neon_horizon` 视觉一致），文件 ≤ 1.5 MB。
2. 主窗口「视频播放 / Video Player」→ 副窗口打开并自动播放演示片：**间隔 0.5 s 截两张窗口图，视频区域像素不同**（证明纹理在刷新）；遥测 `framesUploaded` 持续增长且接近源帧率。
3. 暂停 → 末帧保留；再播放 → 继续；点击进度条 seek 到 50% → 画面跳到中段且 `positionMs` 对应；开循环 → 播到结尾回 0:00；调音量/静音/倍速 → 状态正确。
4. 「打开视频…」选一个本地 mp4（含竖屏旋转样片更好）→ 标题/分辨率/旋转更新，画面比例正确。
5. 关闭副窗口 → 宿主日志无纹理/会话泄漏、进程退出码 0；再测同时两个视频窗口各自纹理独立。
6. 性能打点（1080p30/60）：`convertMicros` p95、`framesDropped`、页面截图时 UI 是否顺滑；若 p95>8 ms 触发 4.4 的优化分支。
7. 音频验证：视频带音轨能听到声音；开 `audioSpectrum=true` 时 `bands/level/bass` 非零。

### 8.3 文档与交付

- `README.md` 新增「视频播放插件 / Video player plugin」章节（通道方法/事件表、纹理管线、与 WebView2/音频插件关系、性能数据）、主要功能中英文条目、`docs/images/10_video_player.png`、项目树、测试计数（Flutter 测试数 +1 文件 10~12 项，`ctest` 5/5）、当前状态。
- `dist/` 同步（无新增运行库，只需新 exe + 新 `flutter_assets` 若带演示视频），重打包 zip。

---

## 9. 风险清单

| # | 风险 | 影响 | 缓解 |
|---|---|---|---|
| R1 | 1080p 在 GUI 线程转换 `toImage()` 耗时超预期（尤其硬解帧 GPU 回读） | UI 卡顿、掉帧 | 先实测；超阈值则软解帧挪工作线程 / 降采样 / PBO / 池化；4K60 直接上 §4.6 |
| R2 | `QVideoSink` 帧率跟随显示刷新率，24/30fps 源出现重复帧 | 浪费转换/上传 | `startTime()` 去重 |
| R3 | 旋转元数据是否已被 `toImage()` 应用在 6.12 未确认 | 竖屏视频方向/比例错 | 单测样片确认；默认 Dart `RotatedBox`，宿主持只输出原始像素 |
| R4 | HDR / 10-bit / 非 BT.709 源的色彩转换 | 画面偏灰/色偏/条带 | v1 明确仅支持 SDR；遥测记录源色彩；后续按 Qt 色彩管理 API 处理 |
| R5 | ffmpeg 插件 vs windows 后端行为差异（seek 精度、格式、首帧时机、`EndOfMedia` 触发） | 循环/seek/状态错乱 | 固定默认后端（ffmpeg，与音频一致），遥测暴露 `backend`；测试覆盖两个环境变量 |
| R6 | `TextureManager` 只保留最新帧，seek/暂停时快速多帧会被覆盖 | 最终帧正确即可，但 E2E 需等稳定 | 已在语义内；测试用帧计数与 `positionMs` 而非单帧截图判断 |
| R7 | 每帧 8 MB `QByteArray` 分配抖动 | 偶发长帧 | 预留池化优化（M3）；v1 先用 `reserve`/复用局部缓冲 |
| R8 | overlay 模式（若做）裁剪/遮挡/输入冲突 | 体验割裂 | 仅作整块播放区；输入事件从 overlay 转发或让 Flutter 控件浮在独立条上；默认不启用 |
| R9 | 副窗口被系统强关时 Dart `dispose` 未必执行 | 纹理/会话泄漏 | `onEngineStopping` 全清 + 可选 `viewId` 绑定自动回收 |

---

## 10. 里程碑（建议）

| 阶段 | 内容 | 产出一旦完成即可验证 |
|---|---|---|
| **M1 骨架** | `VideoPlugin` + `VideoSession` + `VideoFrameConverter` + channel（create/destroy/open/play/pause/stop/seek/setVolume/setLoop/getInfo/pickFile）；texture 模式；Dart `VideoController` + 最简页面 + 主界面入口 | 真实 exe 打开本地 mp4 在 `Texture` 里播放；`ctest` 新增 `video_tests` 全过 |
| **M2 体验** | 完整播放页（进度/音量/倍速/静音/循环/循环兜底/错误态/占位/旋转）、内置演示片、遥测面板、10~12 项 widget 测试、README/截图/dist | `flutter analyze` 干净、全部测试过、E2E 全流程通过 |
| **M3 性能与音谱** | `FramePacer` 去重、耗时统计与优化（工作线程转换 / 降采样 / PBO 或缓冲池）、可选 `audioSpectrum` + 页面频谱可视化、可选的可见性自动暂停 | 1080p30/60 帧率稳定、掉帧与耗时有量化数据 |
| **M4 可选** | overlay 模式（`mode=overlay` + `setOverlayRect`）、D3D11→GL 零拷贝调研、字幕文本渲染、网络流、HDR | 视评审决定是否启动 |

---

## 11. 需要你定的决策点

1. **首版是否要 overlay 原生叠层模式？** 只要 texture 的话 M4 可整体砍掉，API 仍保留 `mode` 字段。
2. **是否内置演示视频资产？**（约 1~1.5 MB 进仓库与 zip；好处是"打开即可播放"演示，坏处是仓库变大）
3. **视频页要不要联动音频频谱**（复用 `SpectrumAnalyzer` + `BandSmoother`，把频谱柱叠在视频页底部）？
4. **性能目标**：1080p30 够用，还是必须 4K60？——直接决定 M3 是否升级到零拷贝路线。
5. **是否需要网络流**（http/HLS/RTSP）？需要则状态机加 `buffering`、加超时/重试/缓存策略。
6. **是否需要多视频同时播放 / 画中画副窗口**？多窗口架构天然支持，但页面交互与资源上限要先约定。
7. **后端偏好**：默认 ffmpeg（与音频插件一致、已部署），还是允许 `QT_MEDIA_BACKEND=windows` 让用户切 WMF？

---

### 附：一句话版本

> `VideoPlugin`（`qflutter/video`）用 `QMediaPlayer + QAudioOutput + QVideoSink` 解码（复用已有 QtMultimedia 部署），`QVideoSink` 每帧经 `VideoFrameConverter` 转 RGBA8888 后 `TextureManager::submitRgbaFrame` 零额外拷贝进 Flutter 外部纹理，Dart `Texture` 控件承载画面，进度条/控制条/字幕/遥测全部 Flutter 绘制；API 按 `videoId` 会话 + `mode=texture|overlay` 设计，先交付 texture，4K60 再评估 PBO/零拷贝/overlay。
