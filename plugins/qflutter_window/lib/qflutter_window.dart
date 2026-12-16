import 'dart:ui' show Size;

import 'package:flutter/services.dart';

/// Thrown when the native host rejects a window operation.
class QFlutterWindowException implements Exception {
  const QFlutterWindowException(this.code, this.message);

  final String code;
  final String message;

  @override
  String toString() => 'QFlutterWindowException($code): $message';
}

/// Controls the native Qt windows that host the Flutter views.
///
/// All sizes are expressed in logical pixels, i.e. the same coordinate space
/// as `MediaQuery.of(context).size` inside Flutter.
///
/// The optional [viewId] parameters select a Flutter view (see
/// `View.of(context).viewId`). When omitted, operations target the implicit
/// view (the main window, id 0).
class QFlutterWindow {
  QFlutterWindow._();

  static const MethodChannel _channel = MethodChannel('qflutter/window');

  /// Dart plugin registration hook (no native bridge needed; the channel is
  /// implemented directly in the QFlutter embedder host).
  static void registerWith() {}

  /// Returns the current logical size of the host window.
  static Future<Size> getSize({int? viewId}) async {
    final result = await _invoke<List<Object?>>('getSize', {
      if (viewId != null) 'viewId': viewId.toDouble(),
    });
    return _toSize(result);
  }

  /// Resizes the host window to [width] x [height] logical pixels and returns
  /// the size that was actually applied (clamped by the window manager or the
  /// minimum-size constraint).
  static Future<Size> setSize(num width, num height, {int? viewId}) async {
    _validateSize('width', width);
    _validateSize('height', height);
    final result = await _invoke<List<Object?>>('setSize', {
      'width': width.toDouble(),
      'height': height.toDouble(),
      if (viewId != null) 'viewId': viewId.toDouble(),
    });
    return _toSize(result);
  }

  /// Sets the minimum window size in logical pixels. Pass 0 for both values to
  /// clear the constraint.
  static Future<void> setMinSize(num width, num height, {int? viewId}) async {
    if (!width.isFinite || !height.isFinite || width < 0 || height < 0) {
      throw ArgumentError('Minimum size must be non-negative finite numbers.');
    }
    await _invokeVoid('setMinSize', {
      'width': width.toDouble(),
      'height': height.toDouble(),
      if (viewId != null) 'viewId': viewId.toDouble(),
    });
  }

  /// Centers the host window on its current screen.
  static Future<void> center({int? viewId}) async {
    await _invokeVoid('center', {
      if (viewId != null) 'viewId': viewId.toDouble(),
    });
  }

  /// Creates a new native window backed by a new Flutter view and returns the
  /// new view's id.
  ///
  /// The engine adds the view asynchronously; once it is ready,
  /// `PlatformDispatcher.views` / `WidgetsBindingObserver.didChangeMetrics`
  /// reflect the new view and the app can render a `View` for it.
  static Future<int> openWindow({
    num width = 900,
    num height = 600,
    String title = 'QFlutter Window',
  }) async {
    _validateSize('width', width);
    _validateSize('height', height);
    final result = await _invoke<num>('createWindow', {
      'width': width.toDouble(),
      'height': height.toDouble(),
      'title': title,
    });
    return result.toInt();
  }

  /// Closes the window that hosts [viewId] and removes its Flutter view.
  ///
  /// The implicit view (the main window) cannot be closed through this method.
  static Future<void> closeWindow(int viewId) async {
    if (viewId < 0) {
      throw ArgumentError.value(viewId, 'viewId', 'View id must be non-negative.');
    }
    await _invokeVoid('closeWindow', {'viewId': viewId.toDouble()});
  }

  static Future<T> _invoke<T>(String method, [Object? arguments]) async {
    try {
      final result = await _channel.invokeMethod<T>(method, arguments);
      if (result == null) {
        throw QFlutterWindowException(
          'BAD_RESULT',
          'Native host returned no result for "$method".',
        );
      }
      return result;
    } on MissingPluginException catch (e) {
      throw QFlutterWindowException(
        'UNIMPLEMENTED',
        'The QFlutter host does not implement "$method": ${e.message}',
      );
    } on PlatformException catch (e) {
      throw QFlutterWindowException(
        e.code,
        e.message ?? 'Native host failed to handle "$method".',
      );
    }
  }

  static Future<void> _invokeVoid(String method, [Object? arguments]) async {
    try {
      await _channel.invokeMethod<void>(method, arguments);
    } on MissingPluginException catch (e) {
      throw QFlutterWindowException(
        'UNIMPLEMENTED',
        'The QFlutter host does not implement "$method": ${e.message}',
      );
    } on PlatformException catch (e) {
      throw QFlutterWindowException(
        e.code,
        e.message ?? 'Native host failed to handle "$method".',
      );
    }
  }

  static Size _toSize(List<Object?>? values) {
    if (values == null || values.length != 2) {
      throw const QFlutterWindowException(
        'BAD_RESULT',
        'Native host returned an invalid window size.',
      );
    }
    final width = (values[0] as num?)?.toDouble();
    final height = (values[1] as num?)?.toDouble();
    if (width == null || height == null) {
      throw const QFlutterWindowException(
        'BAD_RESULT',
        'Native host returned a non-numeric window size.',
      );
    }
    return Size(width, height);
  }

  static void _validateSize(String name, num value) {
    if (!value.isFinite || value <= 0) {
      throw ArgumentError.value(
        value,
        name,
        'Window size must be a positive finite number.',
      );
    }
  }
}
