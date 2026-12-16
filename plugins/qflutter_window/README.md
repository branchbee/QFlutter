# qflutter_window

一个给 QFlutter 宿主用的 Flutter 窗口控制插件（MethodChannel：`qflutter/window`），支持单引擎多窗口。

A Flutter plugin that controls the native windows of the QFlutter embedder, including single-engine multi-window.

## 用法 / Usage

在 `pubspec.yaml` 中通过本地路径引入：

```yaml
dependencies:
  qflutter_window:
    path: ../plugins/qflutter_window
```

```dart
import 'package:qflutter_window/qflutter_window.dart';

final current = await QFlutterWindow.getSize();
final applied = await QFlutterWindow.setSize(900, 600);
await QFlutterWindow.setMinSize(480, 320);
await QFlutterWindow.center();

// Multi-window: create a new native window backed by a new Flutter view.
final viewId = await QFlutterWindow.openWindow(
  width: 800,
  height: 600,
  title: 'QFlutter Window',
);
final otherSize = await QFlutterWindow.getSize(viewId: viewId);
await QFlutterWindow.setSize(1000, 700, viewId: viewId);
await QFlutterWindow.closeWindow(viewId);
```

尺寸单位是逻辑像素（与 `MediaQuery.size` 一致），返回值为实际生效的窗口尺寸。
`viewId` 省略时操作隐式视图（主窗口，id 为 0）；`openWindow` 返回新视图的 id。

Sizes are in logical pixels (same as `MediaQuery.size`); `setSize` returns the
size that was actually applied. When `viewId` is omitted, operations target the
implicit view (main window, id 0). `openWindow` returns the new view id.

## 原生实现 / Native implementation

通道由 QFlutter 宿主的 `FlutterPlatformChannel` 通过 Embedder API 的
`FlutterProjectArgs.platform_message_callback` 实现（消息编解码与分发在该模块内，
窗口与视图操作分别委托给 `QtWindowManager` 和 `FlutterViewManager`），支持的方法：

| Method | Arguments | Result |
|---|---|---|
| `getSize` | `{viewId?}` | `[width, height]` |
| `setSize` | `{width, height, viewId?}` | `[width, height]` |
| `setMinSize` | `{width, height, viewId?}` | `null` |
| `center` | `{viewId?}` | `null` |
| `createWindow` | `{width?, height?, title?}` | `viewId` |
| `closeWindow` | `{viewId}` | `null` |

多窗口由单个 `FlutterEngine` 的 `FlutterEngineAddView` / `FlutterEngineRemoveView`
支持，每个视图有独立的 `QtWindow`、`FlutterView`、指标（metrics）和输入事件；
渲染通过 `FlutterCompositor` 的 OpenGL backing store 完成，各视图的帧在
`present_view_callback` 中分别 blit 到对应窗口并交换缓冲。

Multi-view is backed by one `FlutterEngine` using `FlutterEngineAddView` /
`FlutterEngineRemoveView`. Each view has its own `QtWindow`, `FlutterView`,
metrics and input events; rendering uses OpenGL backing stores via
`FlutterCompositor`, and `present_view_callback` blits each view's frame into
its own window and swaps buffers.
