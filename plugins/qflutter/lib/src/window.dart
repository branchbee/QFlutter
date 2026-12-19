import 'package:flutter/services.dart';

import 'core.dart';

/// Window management for QFlutter views (`qflutter/window`).
///
/// Every method accepts an optional [viewId]; omitting it targets the implicit
/// main view (id 0).
class WindowApi {
  WindowApi();

  static const MethodChannel _channel = MethodChannel('qflutter/window');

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
  Future<void> setMinSize(num width, num height, {int? viewId}) {
    if (!width.isFinite || !height.isFinite || width < 0 || height < 0) {
      throw const QFlutterException('INVALID_ARGS', 'Minimum size must be finite and non-negative.');
    }
    return qInvokeVoid(
      _channel,
      'setMinSize',
      _args(viewId, {'width': width.toDouble(), 'height': height.toDouble()}),
    );
  }

  /// Centers the window on its screen.
  Future<void> center({int? viewId}) => qInvokeVoid(_channel, 'center', _args(viewId));

  /// Opens a new window and returns its view id.
  Future<int> openWindow({
    num width = 900,
    num height = 600,
    String title = 'QFlutter Window',
  }) async {
    _validateSize(width, height);
    final result = await qInvoke<num>(_channel, 'createWindow', <String, Object?>{
      'width': width.toDouble(),
      'height': height.toDouble(),
      'title': title,
    });
    return result.toInt();
  }

  /// Closes a secondary window. The implicit main view cannot be closed.
  Future<void> closeWindow(int viewId) =>
      qInvokeVoid(_channel, 'closeWindow', _args(viewId));

  void _validateSize(num width, num height) {
    if (!width.isFinite || !height.isFinite || width <= 0 || height <= 0) {
      throw const QFlutterException('INVALID_ARGS', 'Window size must be positive and finite.');
    }
  }
}