import 'package:flutter/services.dart';

import 'core.dart';

/// Direct access to the text input channel (`flutter/textinput`, JSON codec).
///
/// The Flutter framework's `TextInput` client normally drives this channel and
/// owns its inbound handler (editing-state updates, performed actions). This
/// API therefore only exposes outbound commands and never installs a competing
/// inbound handler, so it cannot break framework-managed text fields.
class TextInputApi {
  TextInputApi();

  static const MethodChannel _channel =
      MethodChannel('flutter/textinput', JSONMethodCodec());

  /// Binds a client id and its configuration object.
  Future<void> setClient(int clientId, Map<String, Object?> config) =>
      qInvokeVoid(_channel, 'TextInput.setClient', <Object?>[clientId, config]);

  /// Detaches the current client.
  Future<void> clearClient() => qInvokeVoid(_channel, 'TextInput.clearClient');

  /// Shows the input method editor.
  Future<void> show() => qInvokeVoid(_channel, 'TextInput.show');

  /// Hides the input method editor.
  Future<void> hide() => qInvokeVoid(_channel, 'TextInput.hide');

  /// Pushes an editing state (text + selection/composing ranges).
  Future<void> setEditingState({
    required String text,
    int selectionBase = -1,
    int selectionExtent = -1,
    int composingBase = -1,
    int composingExtent = -1,
  }) =>
      qInvokeVoid(_channel, 'TextInput.setEditingState', <String, Object?>{
        'text': text,
        'selectionBase': selectionBase,
        'selectionExtent': selectionExtent,
        'composingBase': composingBase,
        'composingExtent': composingExtent,
      });

  /// Updates the active client configuration.
  Future<void> updateConfig(Map<String, Object?> config) =>
      qInvokeVoid(_channel, 'TextInput.updateConfig', config);

  /// Sets the caret rectangle (logical pixels).
  Future<void> setCaretRect(num x, num y, num width, num height) =>
      qInvokeVoid(_channel, 'TextInput.setCaretRect', <String, Object?>{
        'x': x.toDouble(),
        'y': y.toDouble(),
        'width': width.toDouble(),
        'height': height.toDouble(),
      });

  /// Sets the marked-text rectangle (logical pixels).
  Future<void> setMarkedTextRect(num x, num y, num width, num height) =>
      qInvokeVoid(_channel, 'TextInput.setMarkedTextRect', <String, Object?>{
        'x': x.toDouble(),
        'y': y.toDouble(),
        'width': width.toDouble(),
        'height': height.toDouble(),
      });

  /// Sets the editable size and column-major 4x4 transform (16 doubles).
  Future<void> setEditableSizeAndTransform(List<double> transform) {
    if (transform.length != 16) {
      throw const QFlutterException('INVALID_ARGS', 'Transform must have exactly 16 values.');
    }
    return qInvokeVoid(
      _channel,
      'TextInput.setEditableSizeAndTransform',
      <String, Object?>{'transform': transform},
    );
  }
}