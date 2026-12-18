#pragma once

#include "plugins/FlutterMethodCodec.h"
#include "plugins/JSONMessageCodec.h"

#include <QByteArray>
#include <QString>

#include <cstddef>
#include <cstdint>

/// Host-side JSONMethodCodec support built on JSONMessageCodec.
///
/// Wire format (flutter/lib/src/services/message_codecs.dart):
///   - method call: JSON object {"method": String, "args": value}
///   - success envelope: JSON list [0, result]
///   - error envelope: JSON list [1, code, message, details]
///
/// Payloads are limited to JSON-compatible values (no typed data lists,
/// non-finite doubles or non-string map keys), matching JSONMessageCodec.
class FlutterJSONMethodCodec final {
public:
    FlutterJSONMethodCodec() = delete;

    /// Decodes a complete JSON method-call payload. Returns false when the
    /// JSON is malformed, not an object, or has a missing/non-string "method".
    static bool decodeMethodCall(const uint8_t* data, size_t length, FlutterMethodCall& out);

    /// Success envelope: JSON list [0, result].
    static QByteArray encodeSuccess(const FlutterValue& result);
    static QByteArray encodeSuccessVoid();
    static QByteArray encodeSuccessNumber(double value);
    static QByteArray encodeSuccessSize(int width, int height);

    /// Error envelope: JSON list [1, code, message, details].
    static QByteArray encodeError(const QString& code, const QString& message);
    static QByteArray encodeError(const QString& code, const QString& message,
                                  const FlutterValue& details);
};
