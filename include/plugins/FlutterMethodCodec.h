#pragma once

#include <QByteArray>
#include <QString>

#include <cstddef>
#include <cstdint>
#include <map>

/// A decoded StandardMessageCodec scalar value (the subset used by the host).
struct ChannelArg {
    enum class Type { Null, Number, String };
    Type type = Type::Null;
    double number = 0.0;
    QString string;
};

/// Decoded arguments of a platform channel method call: name -> scalar.
using ChannelArgs = std::map<QString, ChannelArg>;

/// A decoded MethodChannel invocation (method name + arguments map), with
/// typed accessors so plugins do not parse the raw argument map themselves.
class FlutterMethodCall {
public:
    FlutterMethodCall() = default;
    FlutterMethodCall(QString method, ChannelArgs args);

    const QString& method() const { return m_method; }
    const ChannelArgs& args() const { return m_args; }

    /// True when |key| is present with a finite numeric value.
    bool hasNumber(const QString& key) const;
    /// Returns the numeric argument |key|, or |fallback| when absent/not a number.
    double number(const QString& key, double fallback) const;
    /// Returns the non-empty string argument |key|, or |fallback|.
    QString string(const QString& key, const QString& fallback) const;

private:
    QString m_method;
    ChannelArgs m_args;
};

/// Minimal StandardMethodCodec support for the host.
///
/// A method call payload is a StandardMessageCodec string (method name)
/// followed by the arguments value; a reply is an envelope byte
/// (0 success / 1 error / 2 not implemented) followed by encoded values.
/// Only the subset needed by the host's channels is handled. Desktop targets
/// are little-endian, matching Dart's host-endian encoding.
class FlutterMethodCodec final {
public:
    FlutterMethodCodec() = delete;

    /// Decodes a complete method-call payload. Returns false when malformed.
    static bool decodeMethodCall(const uint8_t* data, size_t length, FlutterMethodCall& out);

    /// Reply envelopes.
    static QByteArray encodeSuccessVoid();
    static QByteArray encodeSuccessNumber(double value);
    static QByteArray encodeSuccessSize(int width, int height);
    static QByteArray encodeError(const QString& code, const QString& message);
};
