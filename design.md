# QFlutter

**Qt Native Host + Flutter UI Runtime**

一个基于 Qt 6 和 Flutter Embedder C API 构建的跨平台桌面应用框架。

QFlutter 将 Qt 强大的原生系统集成能力与 Flutter 高性能跨平台 UI 能力结合起来，通过 Flutter Engine Embedder 接口，让 Flutter UI 运行在 Qt 管理的原生窗口中。

项目目标不仅是将 Flutter 渲染到 Qt 窗口，而是构建一个可扩展、可复用、支持多窗口和原生插件的 Flutter Desktop Runtime。

---

## 1. 项目愿景

传统 Flutter Desktop 主要依赖 Flutter 自身的平台窗口和系统集成机制，而 Qt 拥有成熟的跨平台原生窗口管理、文件系统、进程管理、系统托盘及硬件接口能力。

QFlutter 希望融合两者的优势：

- **Qt**：负责原生窗口、系统 API、文件系统、进程管理和平台适配。
- **Flutter**：负责 UI、动画、布局和交互体验。
- **Flutter Embedder**：连接 Flutter Engine 与 Qt Native Host。
- **Platform Channel**：实现 Dart 与 C++ 双向通信。
- **Plugin System**：提供可扩展的原生能力。

最终形成一套基于 Qt 和 Flutter 的跨平台桌面应用开发框架。

## 2. 核心架构

```text
                 Flutter Application
                         |
                    Dart / Widgets
                         |
                Platform Channel
                         |
                  QFlutter Bridge
                         |
                 QFlutter Framework
                         |
       +-----------------+------------------+
       |                 |                  |
 EngineManager     WindowManager       PluginManager
       |                 |                  |
       +-----------------+------------------+
                         |
                  Renderer / FBO
                         |
                Flutter Embedder C API
                         |
                  Flutter Engine
                         |
                  Qt Native Host
                         |
       +-----------------+------------------+
       |                 |                  |
    Windows            Linux              macOS
       |                 |                  |
    Qt / Win32       Qt / Wayland        Qt / Cocoa
```

### 2.1 Engine Manager

负责 Flutter Engine 的统一管理。

主要职责：

- Engine 初始化和关闭。
- Engine 生命周期管理。
- Flutter Project 配置。
- Dart EntryPoint 管理。
- JIT / AOT 运行模式支持。
- Engine 异常处理和恢复。
- Task Runner 管理。

### 2.2 Window Manager

负责 Qt 原生窗口与 Flutter View 的映射关系。

主要职责：

- 原生窗口创建和销毁。
- Flutter View 创建和销毁。
- FlutterEngineAddView / FlutterEngineRemoveView。
- 窗口尺寸和 DPI 同步。
- 多显示器管理。
- 窗口状态管理。
- 窗口间消息通信。

计划支持：

- MainWindow
- SubWindow
- DialogWindow
- FloatingWindow
- TransparentWindow

### 2.3 Renderer

负责 Flutter Engine 与 Qt 图形系统之间的渲染衔接。

初期采用 OpenGL FBO 方案：

```text
Flutter Engine
      |
      v
Flutter Compositor
      |
      v
Backing Store / FBO
      |
      v
Qt OpenGL Context
      |
      v
OpenGL Texture / Blit
      |
      v
Qt Native Window
```

主要职责：

- OpenGL Context 管理。
- FBO 创建和回收。
- Texture 资源管理。
- Flutter Compositor 对接。
- VSync 同步。
- GPU 资源生命周期管理。
- 多窗口渲染调度。

未来评估 Vulkan、Metal 和 Direct3D 等图形后端。

### 2.4 Input Manager

统一管理 Qt 原生输入事件，并转换为 Flutter Embedder 输入事件。

支持：

- Keyboard
- Mouse
- Touch
- Scroll
- Keyboard Modifier
- Key Repeat
- Text Input
- IME
- 中文输入法
- 剪贴板快捷键

重点保证 Flutter Widget 的输入行为与原生桌面应用一致。

### 2.5 Channel Manager

负责 Dart 与 Qt C++ 之间的双向通信。

计划支持 Flutter 标准通信机制：

- MethodChannel
- EventChannel
- BasicMessageChannel

Codec：

- StandardMethodCodec
- StandardMessageCodec

通过统一的 Channel Manager，Qt 原生功能可以被 Flutter 应用直接调用。

### 2.6 Plugin Manager

建立可扩展的 Qt 原生插件机制。

计划提供以下插件：

| Plugin | 功能 |
|---|---|
| Window Plugin | 原生窗口管理 |
| Clipboard Plugin | 系统剪贴板 |
| File Plugin | 文件系统访问 |
| Screen Plugin | 显示器信息 |
| System Plugin | 系统信息 |
| Process Plugin | 进程管理 |
| Notification Plugin | 系统通知 |

插件采用 C++ 实现，通过 Platform Channel 向 Dart 暴露接口。

## 3. 技术特点

### 3.1 Native Window + Flutter UI

Qt 管理原生窗口，Flutter 负责 UI 渲染。

避免将 Qt 和 Flutter 作为两个独立应用运行，实现统一的桌面应用体验。

### 3.2 Multi-Window Runtime

基于 Flutter Embedder 的多 View 能力，实现一个 Engine 管理多个原生窗口。

目标：

- 多窗口共享 Engine。
- 每个窗口独立 View。
- 独立窗口生命周期。
- 独立尺寸和 DPI 管理。
- 窗口间事件通信。

### 3.3 Native Plugin Ecosystem

提供统一的 C++ 插件接口，使开发者可以使用 Qt 开发原生能力，并通过 Dart API 调用。

### 3.4 Cross-Platform Architecture

采用平台适配层，将 Qt 与 Flutter Engine 的交互进行抽象。

目标支持：

- Windows
- Linux
- macOS

### 3.5 Flexible Deployment

支持 Flutter 不同运行模式：

- Debug / JIT
- Profile
- Release / AOT

通过统一 SDK 管理机制，处理 Flutter Engine、Embedder Header、ICU Data 和 Flutter Assets 的版本匹配及部署。

## 4. 项目目录规划

```text
QFlutter/
├── core/
│   ├── engine/
│   │   ├── FlutterEngineManager.cpp
│   │   └── FlutterContext.cpp
│   ├── window/
│   │   ├── WindowManager.cpp
│   │   └── FlutterView.cpp
│   ├── renderer/
│   │   ├── Renderer.cpp
│   │   ├── OpenGLRenderer.cpp
│   │   └── BackingStore.cpp
│   ├── input/
│   │   ├── KeyboardManager.cpp
│   │   ├── MouseManager.cpp
│   │   └── TextInputManager.cpp
│   ├── channel/
│   │   ├── ChannelManager.cpp
│   │   └── StandardMethodCodec.cpp
│   ├── plugin/
│   │   └── PluginManager.cpp
│   └── task/
│       └── TaskRunner.cpp
├── platform/
│   ├── windows/
│   ├── linux/
│   └── macos/
├── plugins/
│   ├── window/
│   ├── clipboard/
│   ├── screen/
│   └── system/
├── examples/
├── tests/
├── flutter_app/
├── flutter_embedder_sdk/
├── CMakeLists.txt
└── README.md
```

以上为目标架构，目录将随着功能演进逐步完善。

## 5. 技术栈

| 技术 | 用途 |
|---|---|
| C++ | 核心框架 |
| Qt 6 | 原生窗口和系统集成 |
| Flutter Engine | UI Runtime |
| Flutter Embedder C API | Engine 嵌入接口 |
| Dart | UI 和业务逻辑 |
| OpenGL | 初期图形渲染 |
| CMake | 构建系统 |
| Platform Channel | 双向通信 |
