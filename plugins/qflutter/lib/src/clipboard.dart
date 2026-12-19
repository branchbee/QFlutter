import 'package:flutter/services.dart';

import 'core.dart';

/// System clipboard access (`qflutter/clipboard`).
///
/// Text-only API backed by the host's native clipboard (QClipboard, so it
/// works on Windows, macOS and X11 without platform-specific Dart code).
class ClipboardApi {
  ClipboardApi();

  static const MethodChannel _channel = MethodChannel('qflutter/clipboard');

  /// Reads the plain-text contents; returns an empty string when the
  /// clipboard holds no text.
  Future<String> getText() async {
    final result = await qInvoke<Map<Object?, Object?>>(_channel, 'getText');
    return qStr(result['text']);
  }

  /// Replaces the clipboard contents with [text] (empty strings allowed).
  Future<void> setText(String text) =>
      qInvokeVoid(_channel, 'setText', <String, Object?>{'text': text});

  /// Whether the clipboard currently contains non-empty plain text.
  Future<bool> hasText() async {
    final result = await qInvoke<Map<Object?, Object?>>(_channel, 'hasText');
    return qBool(result['hasText']);
  }

  /// Clears the clipboard contents.
  Future<void> clear() => qInvokeVoid(_channel, 'clear');

  /// MIME formats currently offered by the clipboard (e.g. `text/plain`).
  Future<List<String>> getFormats() async {
    final result =
        await qInvoke<Map<Object?, Object?>>(_channel, 'getFormats');
    final formats = result['formats'];
    if (formats is List) {
      return formats.map((e) => qStr(e)).where((e) => e.isNotEmpty).toList(growable: false);
    }
    return const <String>[];
  }
}
