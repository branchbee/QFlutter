import 'package:flutter/services.dart';

import 'core.dart';

/// Codec round-trip test channels (`qflutter/codec/standard`, `qflutter/codec/json`).
///
/// The host echoes back whatever value is sent, encoded with the channel's
/// message codec. Useful for verifying codec fidelity end to end.
class CodecApi {
  CodecApi();

  static const BasicMessageChannel<Object?> _standard =
      BasicMessageChannel<Object?>('qflutter/codec/standard', StandardMessageCodec());
  static const BasicMessageChannel<Object?> _json =
      BasicMessageChannel<Object?>('qflutter/codec/json', JSONMessageCodec());

  /// Sends [value] over the Standard message codec and returns the echoed value.
  Future<Object?> echoStandard(Object? value) => _send(_standard, value);

  /// Sends [value] over the JSON message codec and returns the echoed value.
  Future<Object?> echoJson(Object? value) => _send(_json, value);

  Future<Object?> _send(BasicMessageChannel<Object?> channel, Object? value) async {
    try {
      return await channel.send(value);
    } on MissingPluginException {
      throw const QFlutterException('UNIMPLEMENTED', 'Codec echo is not implemented on this host.');
    } on PlatformException catch (error) {
      throw QFlutterException(error.code, error.message);
    }
  }
}