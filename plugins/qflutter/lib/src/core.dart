import 'package:flutter/services.dart';

/// Unified error type for every QFlutter host API.
///
/// [code] mirrors the native plugin error code (e.g. `NO_SUCH_WINDOW`,
/// `INVALID_ARGS`, `NO_ENGINE`). A missing host implementation is reported as
/// `UNIMPLEMENTED`; an unexpected null reply as `BAD_RESULT`.
class QFlutterException implements Exception {
  const QFlutterException(this.code, [this.message]);

  final String code;
  final String? message;

  @override
  String toString() => 'QFlutterException($code): ${message ?? ''}';
}

/// Invokes [method] on [channel] and returns a non-null result of type [T].
Future<T> qInvoke<T>(
  MethodChannel channel,
  String method, [
  Object? arguments,
]) async {
  try {
    final result = await channel.invokeMethod<T>(method, arguments);
    if (result == null) {
      throw QFlutterException('BAD_RESULT', 'Unexpected null result for "$method".');
    }
    return result;
  } on MissingPluginException {
    throw QFlutterException('UNIMPLEMENTED', '"$method" is not implemented on this host.');
  } on PlatformException catch (error) {
    throw QFlutterException(error.code, error.message);
  }
}

/// Invokes [method] on [channel] for a void reply.
Future<void> qInvokeVoid(
  MethodChannel channel,
  String method, [
  Object? arguments,
]) async {
  try {
    await channel.invokeMethod<void>(method, arguments);
  } on MissingPluginException {
    throw QFlutterException('UNIMPLEMENTED', '"$method" is not implemented on this host.');
  } on PlatformException catch (error) {
    throw QFlutterException(error.code, error.message);
  }
}

/// Reads a finite positive size from a positional `[width, height]` reply.
(double, double) qParseSize(Object? result, String method) {
  if (result is List && result.length == 2) {
    final width = (result[0] as num).toDouble();
    final height = (result[1] as num).toDouble();
    if (width > 0 && height > 0 && width.isFinite && height.isFinite) {
      return (width, height);
    }
  }
  throw QFlutterException('BAD_RESULT', 'Invalid size result for "$method".');
}

double qNum(Object? value, [double fallback = 0]) =>
    value is num ? value.toDouble() : fallback;

int qInt(Object? value, [int fallback = 0]) =>
    value is num ? value.toInt() : fallback;

bool qBool(Object? value, [bool fallback = false]) =>
    value is bool ? value : fallback;

String qStr(Object? value, [String fallback = '']) =>
    value is String ? value : fallback;