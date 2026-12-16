# QFlutter

**中文** | 用 Qt 6 `QWindow` 作为原生窗口，通过 Flutter Embedder C API 在窗口里运行 Flutter 界面的跨平台宿主框架实验项目。

**English** | An experimental cross-platform host that owns a native window with Qt 6 `QWindow` and runs Flutter UI inside it through the Flutter Embedder C API.

![QFlutter running on Windows](docs/screenshot.png)

---

## 简介 / Overview

**中文**

- Qt `QWindow` 负责窗口创建、尺寸变化、DPI 与鼠标/滚轮输入；
- Flutter Engine 通过 Embedder API（OpenGL 后端）渲染到同一个窗口表面；
- Flutter 视图尺寸与原生客户区实时同步，窗口缩放/最大化时画面始终铺满窗口；
- 构建时自动把引擎库、ICU 数据和 `flutter_assets` 复制到可执行文件旁边，启动时自动查找。

**English**

- Qt `QWindow` owns the native window, resize/DPI handling and mouse/wheel input;
- Flutter Engine renders into the same window surface via the Embedder API (OpenGL backend);
- Flutter's view metrics stay in sync with the native client area, so the frame always fills the window on resize/maximize;
- Engine library, ICU data and `flutter_assets` are copied beside the executable at build time and auto-detected at startup.

## 项目结构 / Project layout

```
QFlutter/
├── src/
│   ├── main.cpp               # 应用入口与参数/资源路径探测 (entry & asset lookup)
│   ├── QtWindow.h/.cpp        # QWindow 子类：事件与指针输入 (window & input)
│   └── FlutterContext.h/.cpp   # Embedder 引擎上下文与 GL 上下文 (embedder context)
├── flutter_app/               # Flutter 示例工程 (demo Flutter app)
├── plugins/qflutter_window/   # 窗口大小控制插件 (window size plugin)
├── flutter_embedder_sdk/      # embedder.h / flutter_engine.dll / icudtl.dat
├── docs/screenshot.png        # 运行截图 (screenshot)
└── CMakeLists.txt
```

## 依赖 / Requirements

- CMake 3.24+
- Qt 6.5+（Core、Gui、OpenGL 模块）
- C++17 编译器（Windows 下使用 MinGW 64-bit）
- Flutter SDK（用于构建 Dart bundle）
- `flutter_embedder_sdk/` 中与引擎版本匹配的 `embedder.h`、引擎库和 `icudtl.dat`

## 构建与运行 / Build & Run

**中文**

1. 构建 Flutter 资源包：

   ```bash
   cd flutter_app
   flutter pub get
   flutter build bundle
   ```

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

**English**

1. Build the Flutter asset bundle:

   ```bash
   cd flutter_app
   flutter pub get
   flutter build bundle
   ```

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

> Windows 上可执行 `cmake --build build --target deploy` 调用 `windeployqt`，把 Qt 运行库复制到程序旁边，便于脱离 Qt Creator 直接运行。

## 当前状态 / Status

**已实现 (Implemented)**

- 窗口创建、缩放、最大化、关闭与干净退出
- Flutter 视图铺满窗口，支持 DPI 变化
- 鼠标移动、悬停、按下、松开、滚轮事件
- 自动复制与探测引擎库、ICU、Flutter 资源
- 平台通道示例插件 `qflutter_window`：`getSize` / `setSize` / `setMinSize` / `center`

**未完成 (Not yet implemented)**

- 键盘/文本输入（IME）、剪贴板、无障碍、平台通道
- 生命周期暂停/恢复
- Linux / macOS 实测（目前仅在 Windows 上验证）
- 多窗口支持

## 许可证 / License

未指定。 / Not specified.
