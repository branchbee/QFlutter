#pragma once

#include "plugins/StandardMessageCodec.h"

#include <QByteArray>

#include <cstddef>
#include <cstdint>

/// Host-side implementation of Dart's JSONMessageCodec:
/// UTF-8 JSON text serialized as defined by dart:convert's json codec.
///
/// Supported values: null, bool, int, double, String, List and Map with string
/// keys. Unlike StandardMessageCodec it does not support typed data lists
/// (Uint8List, Int32List, ...), non-finite doubles (NaN / Infinity), or maps
/// with non-string keys.
///
/// Top-level null messages follow the same convention as StandardMessageCodec:
/// encodeMessage(null) produces a null QByteArray and decodeMessage(nullptr, 0)
/// produces a null value. The four bytes "null" also decode to null.
class JSONMessageCodec final {
public:
    JSONMessageCodec() = delete;

    /// Decodes one complete JSON message. Returns false on invalid UTF-8,
    /// malformed JSON, trailing content, or too deep nesting.
    static bool decodeMessage(const uint8_t* data, size_t length, FlutterValue& out);

    /// Encodes |value| as compact UTF-8 JSON in |out|. For a null value |out|
    /// is reset to a null QByteArray (a null message). Returns false when the
    /// value is not JSON-encodable (NaN/Infinity, typed data lists, non-string
    /// map keys).
    static bool encodeMessage(const FlutterValue& value, QByteArray& out);
};
