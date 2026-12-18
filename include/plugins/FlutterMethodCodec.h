#pragma once

#include "plugins/StandardMessageCodec.h"

#include <QByteArray>
#include <QString>

#include <cstddef>
#include <cstdint>

/// A decoded StandardMethodCodec invocation: method name plus the full
/// argument value (normally a Map, or Null when no arguments were sent).
///
/// Accessors look up string keys in the arguments map without the caller
/// having to walk FlutterValue. Unsupported types fall back like a missing key.
class FlutterMethodCall {
public:
    FlutterMethodCall() = default;
    FlutterMethodCall(QString method, FlutterValue arguments);

    const QString& method() const { return m_method; }
    /// The complete decoded arguments value (Map or Null).
    const FlutterValue& arguments() const { return m_arguments; }

    /// Returns the argument value for string |key|, or nullptr when absent.
    const FlutterValue* argument(const QString& key) const;
    bool hasArgument(const QString& key) const;

    /// True when |key| is present with a finite numeric value.
    bool hasNumber(const QString& key) const;
    /// Returns the numeric argument |key| (Int32/Int64/Float64), or |fallback|
    /// when absent or not a number.
    double number(const QString& key, double fallback) const;
    /// Returns the non-empty string argument |key|, or |fallback|.
    QString string(const QString& key, const QString& fallback) const;
    /// Returns the boolean argument |key|, or |fallback| when not a bool.
    bool boolean(const QString& key, bool fallback) const;

private:
    QString m_method;
    FlutterValue m_arguments;
};

/// Host-side StandardMethodCodec support built on StandardMessageCodec.
///
/// A method call payload is two StandardMessageCodec values: the method name
/// (string) followed by the arguments value (Map or Null). Reply envelopes are
/// a raw marker byte (0 success / 1 error) followed by StandardMessageCodec
/// values whose alignment stays relative to the start of the whole message,
/// matching Dart's flutter/lib/src/services/message_codecs.dart.
class FlutterMethodCodec final {
public:
    FlutterMethodCodec() = delete;

    /// Decodes a complete method-call payload. Returns false when malformed
    /// (invalid StandardMessageCodec values, wrong value count/types, or
    /// trailing bytes).
    static bool decodeMethodCall(const uint8_t* data, size_t length, FlutterMethodCall& out);

    /// Success envelope: marker 0 followed by |result|.
    static QByteArray encodeSuccess(const FlutterValue& result);
    static QByteArray encodeSuccessVoid();
    static QByteArray encodeSuccessNumber(double value);
    static QByteArray encodeSuccessSize(int width, int height);

    /// Error envelope: marker 1, code, message and details (null by default).
    static QByteArray encodeError(const QString& code, const QString& message);
    static QByteArray encodeError(const QString& code, const QString& message,
                                  const FlutterValue& details);
};
