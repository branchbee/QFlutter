import 'dart:async';

import 'package:flutter/services.dart';

import 'core.dart';

/// A snapshot of a window's shell state, pushed by the host on every change
/// (`onWindowState`) and returned by [WindowApi.getWindowState] /
/// [WindowApi.toggleMaximize]. All geometry is in logical pixels.
class WindowState {
  const WindowState({
    required this.viewId,
    required this.maximized,
    required this.minimized,
    required this.fullScreen,
    required this.active,
    required this.visible,
    required this.frameless,
    required this.alwaysOnTop,
    required this.opacity,
    required this.x,
    required this.y,
    required this.width,
    required this.height,
  });

  factory WindowState.fromMap(Map<Object?, Object?> map) {
    return WindowState(
      viewId: qInt(map['viewId']),
      maximized: qBool(map['maximized']),
      minimized: qBool(map['minimized']),
      fullScreen: qBool(map['fullScreen']),
      active: qBool(map['active']),
      visible: qBool(map['visible']),
      frameless: qBool(map['frameless']),
      alwaysOnTop: qBool(map['alwaysOnTop']),
      opacity: qNum(map['opacity'], 1),
      x: qInt(map['x']),
      y: qInt(map['y']),
      width: qInt(map['width']),
      height: qInt(map['height']),
    );
  }

  final int viewId;
  final bool maximized;
  final bool minimized;
  final bool fullScreen;
  final bool active;
  final bool visible;
  final bool frameless;
  final bool alwaysOnTop;
  final double opacity;
  final int x;
  final int y;
  final int width;
  final int height;

  Offset get position => Offset(x.toDouble(), y.toDouble());
  Size get size => Size(width.toDouble(), height.toDouble());
  Rect get bounds => Rect.fromLTWH(x.toDouble(), y.toDouble(), width.toDouble(), height.toDouble());
}

/// Description of a display returned by [WindowApi.getScreens]. Geometry is in
/// logical pixels relative to the virtual desktop origin.
class ScreenInfo {
  const ScreenInfo({
    required this.name,
    required this.x,
    required this.y,
    required this.width,
    required this.height,
    required this.devicePixelRatio,
    required this.isPrimary,
  });

  factory ScreenInfo.fromMap(Map<Object?, Object?> map) {
    return ScreenInfo(
      name: qStr(map['name']),
      x: qInt(map['x']),
      y: qInt(map['y']),
      width: qInt(map['width']),
      height: qInt(map['height']),
      devicePixelRatio: qNum(map['devicePixelRatio'], 1),
      isPrimary: qBool(map['isPrimary']),
    );
  }

  final String name;
  final int x;
  final int y;
  final int width;
  final int height;
  final double devicePixelRatio;
  final bool isPrimary;

  Rect get geometry =>
      Rect.fromLTWH(x.toDouble(), y.toDouble(), width.toDouble(), height.toDouble());
}

/// The edge/corner used to start a native interactive resize.
enum WindowEdge {
  left('left'),
  right('right'),
  top('top'),
  bottom('bottom'),
  topLeft('topLeft'),
  topRight('topRight'),
  bottomLeft('bottomLeft'),
  bottomRight('bottomRight');

  const WindowEdge(this.wire);
  final String wire;
}

/// Window management for QFlutter views (`qflutter/window`).
///
/// Every method accepts an optional [viewId]; omitting it targets the implicit
/// main view (id 0). Beyond basic geometry this exposes window-shell
/// capabilities (always-on-top, opacity, frameless, fullscreen, minimize /
/// maximize, position and multi-screen queries) plus native drag/resize hooks
/// for building a self-drawn title bar.
class WindowApi {
  WindowApi() {
    _channel.setMethodCallHandler(_handleHostCall);
  }

  static const MethodChannel _channel = MethodChannel('qflutter/window');

  final StreamController<WindowState> _stateController =
      StreamController<WindowState>.broadcast();

  /// Broadcast stream of window state changes pushed by the host.
  Stream<WindowState> get onWindowState => _stateController.stream;

  Future<dynamic> _handleHostCall(MethodCall call) async {
    if (call.method == 'onWindowState') {
      final args = call.arguments;
      if (args is Map) {
        _stateController.add(WindowState.fromMap(args));
      }
    }
    return null;
  }

  Map<String, Object?> _args(int? viewId, [Map<String, Object?> extra = const {}]) {
    return <String, Object?>{
      if (viewId != null) 'viewId': viewId.toDouble(),
      ...extra,
    };
  }

  /// Current window size in logical pixels.
  Future<Size> getSize({int? viewId}) async {
    final result = await qInvoke<List<Object?>>(_channel, 'getSize', _args(viewId));
    final (w, h) = qParseSize(result, 'getSize');
    return Size(w, h);
  }

  /// Resizes the window; returns the actual applied size.
  Future<Size> setSize(num width, num height, {int? viewId}) async {
    _validateSize(width, height);
    final result = await qInvoke<List<Object?>>(
      _channel,
      'setSize',
      _args(viewId, {'width': width.toDouble(), 'height': height.toDouble()}),
    );
    final (w, h) = qParseSize(result, 'setSize');
    return Size(w, h);
  }

  /// Sets the minimum window size (0 disables the constraint).
  Future<void> setMinSize(num width, num height, {int? viewId}) async {
    if (!width.isFinite || !height.isFinite || width < 0 || height < 0) {
      throw const QFlutterException('INVALID_ARGS', 'Minimum size must be finite and non-negative.');
    }
    return qInvokeVoid(
      _channel,
      'setMinSize',
      _args(viewId, {'width': width.toDouble(), 'height': height.toDouble()}),
    );
  }

  /// Sets the maximum window size (0 for a dimension clears that upper bound).
  Future<void> setMaxSize(num width, num height, {int? viewId}) async {
    if (!width.isFinite || !height.isFinite || width < 0 || height < 0) {
      throw const QFlutterException('INVALID_ARGS', 'Maximum size must be finite and non-negative.');
    }
    return qInvokeVoid(
      _channel,
      'setMaxSize',
      _args(viewId, {'width': width.toDouble(), 'height': height.toDouble()}),
    );
  }

  /// Centers the window on its screen.
  Future<void> center({int? viewId}) => qInvokeVoid(_channel, 'center', _args(viewId));

  /// Opens a new window and returns its view id.
  ///
  /// Set [frameless] to create the window without a native title bar/border so
  /// the app can draw its own. [alwaysOnTop] and [opacity] are applied right
  /// after creation.
  Future<int> openWindow({
    num width = 900,
    num height = 600,
    String title = 'QFlutter Window',
    bool frameless = false,
    bool alwaysOnTop = false,
    double opacity = 1.0,
  }) async {
    _validateSize(width, height);
    _validateOpacity(opacity);
    final result = await qInvoke<num>(_channel, 'createWindow', <String, Object?>{
      'width': width.toDouble(),
      'height': height.toDouble(),
      'title': title,
      'frameless': frameless,
      'alwaysOnTop': alwaysOnTop,
      'opacity': opacity,
    });
    return result.toInt();
  }

  /// Closes a secondary window. The implicit main view cannot be closed.
  Future<void> closeWindow(int viewId) =>
      qInvokeVoid(_channel, 'closeWindow', _args(viewId));

  /// Keeps the window above (or below, when false) other windows.
  Future<void> setAlwaysOnTop(bool enabled, {int? viewId}) => qInvokeVoid(
        _channel,
        'setAlwaysOnTop',
        _args(viewId, {'enabled': enabled}),
      );

  /// Sets the whole-window opacity in `[0, 1]`.
  Future<void> setOpacity(double opacity, {int? viewId}) async {
    _validateOpacity(opacity);
    return qInvokeVoid(_channel, 'setOpacity', _args(viewId, {'opacity': opacity}));
  }

  /// Adds/removes the native frame (title bar + border). Toggling recreates the
  /// native window; rendering recovers automatically.
  Future<void> setFrameless(bool enabled, {int? viewId}) => qInvokeVoid(
        _channel,
        'setFrameless',
        _args(viewId, {'enabled': enabled}),
      );

  /// Enters/exits fullscreen.
  Future<void> setFullScreen(bool enabled, {int? viewId}) => qInvokeVoid(
        _channel,
        'setFullScreen',
        _args(viewId, {'enabled': enabled}),
      );

  /// Sets the native window title (shown by the OS title bar / taskbar).
  Future<void> setTitle(String title, {int? viewId}) =>
      qInvokeVoid(_channel, 'setTitle', _args(viewId, {'title': title}));

  /// Reads the current native window title.
  Future<String> getTitle({int? viewId}) async {
    final result = await qInvoke<Object?>(_channel, 'getTitle', _args(viewId));
    return qStr(result);
  }

  /// Enables/disables user resizing. On Windows this also toggles the
  /// maximize/minimize caption buttons; it is independent of [setSize].
  Future<void> setResizable(bool enabled, {int? viewId}) => qInvokeVoid(
        _channel,
        'setResizable',
        _args(viewId, {'enabled': enabled}),
      );

  /// Sets the window/taskbar icon from a file or `:/` resource [path].
  /// Pass null or an empty string to restore the default application icon.
  Future<void> setIcon(String? path, {int? viewId}) =>
      qInvokeVoid(_channel, 'setIcon', _args(viewId, {'path': path ?? ''}));

  /// Flashes the taskbar button / title bar to grab attention without stealing
  /// focus. [continuous] keeps flashing until the window is brought forward;
  /// otherwise it flashes [count] times.
  Future<void> requestAttention({int count = 3, bool continuous = false, int? viewId}) async {
    if (!continuous && (count < 1 || count > 100)) {
      throw const QFlutterException('INVALID_ARGS', 'Flash count must be within [1, 100].');
    }
    return qInvokeVoid(
      _channel,
      'requestAttention',
      _args(viewId, {'count': count.toDouble(), 'continuous': continuous}),
    );
  }

  Future<void> minimize({int? viewId}) => qInvokeVoid(_channel, 'minimize', _args(viewId));
  Future<void> maximize({int? viewId}) => qInvokeVoid(_channel, 'maximize', _args(viewId));
  Future<void> restore({int? viewId}) => qInvokeVoid(_channel, 'restore', _args(viewId));

  /// Toggles between maximized and restored; returns the resulting state.
  Future<WindowState> toggleMaximize({int? viewId}) async {
    final result = await qInvoke<Map<Object?, Object?>>(
        _channel, 'toggleMaximize', _args(viewId));
    return WindowState.fromMap(result);
  }

  /// Reads the current window state.
  Future<WindowState> getWindowState({int? viewId}) async {
    final result = await qInvoke<Map<Object?, Object?>>(
        _channel, 'getWindowState', _args(viewId));
    return WindowState.fromMap(result);
  }

  /// Window top-left position in logical desktop pixels.
  Future<Offset> getPosition({int? viewId}) async {
    final result = await qInvoke<Map<Object?, Object?>>(_channel, 'getPosition', _args(viewId));
    return Offset(qNum(result['x']), qNum(result['y']));
  }

  /// Moves the window to a logical desktop position (can span monitors).
  Future<void> setPosition(num x, num y, {int? viewId}) async {
    if (!x.isFinite || !y.isFinite) {
      throw const QFlutterException('INVALID_ARGS', 'Position must be finite.');
    }
    return qInvokeVoid(
      _channel,
      'setPosition',
      _args(viewId, {'x': x.toDouble(), 'y': y.toDouble()}),
    );
  }

  /// Window bounds (position + size) in logical desktop pixels.
  Future<Rect> getBounds({int? viewId}) async {
    final result = await qInvoke<Map<Object?, Object?>>(_channel, 'getBounds', _args(viewId));
    return Rect.fromLTWH(
        qNum(result['x']), qNum(result['y']), qNum(result['width']), qNum(result['height']));
  }

  /// Sets position and size in one call.
  Future<void> setBounds(Rect bounds, {int? viewId}) async {
    _validateSize(bounds.width, bounds.height);
    return qInvokeVoid(_channel, 'setBounds', _args(viewId, {
      'x': bounds.left,
      'y': bounds.top,
      'width': bounds.width,
      'height': bounds.height,
    }));
  }

  /// Lists all displays with their logical geometry and scale factor.
  Future<List<ScreenInfo>> getScreens() async {
    final result = await qInvoke<List<Object?>>(_channel, 'getScreens');
    return result
        .whereType<Map<Object?, Object?>>()
        .map(ScreenInfo.fromMap)
        .toList(growable: false);
  }

  /// Starts a native interactive move (call from a title-bar drag gesture).
  Future<void> startSystemMove({int? viewId}) =>
      qInvokeVoid(_channel, 'startSystemMove', _args(viewId));

  /// Starts a native interactive resize on [edge] (call from an edge gesture).
  Future<void> startSystemResize(WindowEdge edge, {int? viewId}) => qInvokeVoid(
        _channel,
        'startSystemResize',
        _args(viewId, {'edge': edge.wire}),
      );

  void _validateSize(num width, num height) {
    if (!width.isFinite || !height.isFinite || width <= 0 || height <= 0) {
      throw const QFlutterException('INVALID_ARGS', 'Window size must be positive and finite.');
    }
  }

  void _validateOpacity(double opacity) {
    if (!opacity.isFinite || opacity < 0 || opacity > 1) {
      throw const QFlutterException('INVALID_ARGS', 'Opacity must be within [0, 1].');
    }
  }
}