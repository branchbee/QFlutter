import 'package:flutter/services.dart';

import 'core.dart';

/// System mouse cursor activation (`flutter/mousecursor`).
///
/// The Flutter framework normally drives this channel through [MouseRegion] /
/// [SystemMouseCursor]; this API exposes direct activation for custom cases.
class MouseCursorApi {
  MouseCursorApi();

  static const MethodChannel _channel = MethodChannel('flutter/mousecursor');

  /// Activates a system cursor for [device] (the view id).
  ///
  /// [kind] is a `SystemMouseCursors` kind string (see [CursorKind]). Unknown
  /// kinds fall back to the arrow cursor on the host.
  Future<void> activateSystemCursor({required int device, required String kind}) {
    if (kind.isEmpty) {
      throw const QFlutterException('INVALID_ARGS', 'Cursor kind must not be empty.');
    }
    return qInvokeVoid(_channel, 'activateSystemCursor', <String, Object?>{
      'device': device.toDouble(),
      'kind': kind,
    });
  }
}

/// Kind strings accepted by `activateSystemCursor` (match `SystemMouseCursors`).
abstract final class CursorKind {
  static const String none = 'none';
  static const String basic = 'basic';
  static const String click = 'click';
  static const String forbidden = 'forbidden';
  static const String wait = 'wait';
  static const String progress = 'progress';
  static const String help = 'help';
  static const String text = 'text';
  static const String verticalText = 'verticalText';
  static const String cell = 'cell';
  static const String precise = 'precise';
  static const String move = 'move';
  static const String grab = 'grab';
  static const String grabbing = 'grabbing';
  static const String noDrop = 'noDrop';
  static const String alias = 'alias';
  static const String copy = 'copy';
  static const String allScroll = 'allScroll';
  static const String resizeLeftRight = 'resizeLeftRight';
  static const String resizeUpDown = 'resizeUpDown';
  static const String resizeUpLeftDownRight = 'resizeUpLeftDownRight';
  static const String resizeUpRightDownLeft = 'resizeUpRightDownLeft';
  static const String resizeUp = 'resizeUp';
  static const String resizeDown = 'resizeDown';
  static const String resizeLeft = 'resizeLeft';
  static const String resizeRight = 'resizeRight';
  static const String resizeUpLeft = 'resizeUpLeft';
  static const String resizeUpRight = 'resizeUpRight';
  static const String resizeDownLeft = 'resizeDownLeft';
  static const String resizeDownRight = 'resizeDownRight';
  static const String resizeColumn = 'resizeColumn';
  static const String resizeRow = 'resizeRow';
}