# qflutter_window

一个给 QFlutter 宿主用的 Flutter 窗口控制插件（MethodChannel：`qflutter/window`）。

A Flutter plugin that controls the host window of the QFlutter embedder.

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
```

尺寸单位是逻辑像素（与 `MediaQuery.size` 一致），返回值为实际生效的窗口尺寸。

Sizes are in logical pixels (same as `MediaQuery.size`); `setSize` returns the
size that was actually applied.

## 原生实现 / Native implementation

通道由 QFlutter 宿主的 `FlutterContext` 通过 Embedder API 的
`FlutterProjectArgs.platform_message_callback` 实现，支持的方法：

| Method | Arguments | Result |
|---|---|---|
| `getSize` | none | `[width, height]` |
| `setSize` | `{width, height}` | `[width, height]` |
| `setMinSize` | `{width, height}` | `null` |
| `center` | none | `null` |
