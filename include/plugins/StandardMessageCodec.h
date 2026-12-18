#pragma once

#include <QByteArray>
#include <QPair>
#include <QString>
#include <QVector>

#include <cstddef>
#include <cstdint>
#include <utility>

/// A dynamic value exchanged over Flutter platform channels using
/// StandardMessageCodec / JSONMessageCodec (see message_codecs.dart).
///
/// Supports every value type of Dart's StandardMessageCodec, plus the subset
/// accepted by JSONMessageCodec. Map entries keep insertion order and map keys
/// may be any FlutterValue (Dart allows arbitrary keys in StandardMessageCodec
/// maps, unlike JSON where keys are strings).
struct FlutterValue {
    enum class Type {
        Null,
        Bool,
        Int32,
        Int64,
        Float64,
        String,
        Uint8List,
        Int32List,
        Int64List,
        Float32List,
        Float64List,
        List,
        Map,
    };

    Type type = Type::Null;

    bool boolValue = false;
    qint64 intValue = 0;
    double doubleValue = 0.0;
    QString stringValue;
    QByteArray bytesValue;
    QVector<qint32> int32ListValue;
    QVector<qint64> int64ListValue;
    QVector<float> float32ListValue;
    QVector<double> float64ListValue;
    QVector<FlutterValue> listValue;
    QVector<QPair<FlutterValue, FlutterValue>> mapValue;

    bool isNull() const { return type == Type::Null; }
    bool isInt() const { return type == Type::Int32 || type == Type::Int64; }

    static FlutterValue nullValue() { return FlutterValue{}; }

    static FlutterValue boolean(bool value) {
        FlutterValue v;
        v.type = Type::Bool;
        v.boolValue = value;
        return v;
    }

    /// Chooses Int32 when |value| fits in 32 bits, matching Dart's
    /// StandardMessageCodec encoding of ints.
    static FlutterValue integer(qint64 value) {
        return value >= (-2147483647LL - 1) && value <= 2147483647LL
                   ? int32(static_cast<qint32>(value))
                   : int64(value);
    }

    static FlutterValue int32(qint32 value) {
        FlutterValue v;
        v.type = Type::Int32;
        v.intValue = value;
        return v;
    }

    static FlutterValue int64(qint64 value) {
        FlutterValue v;
        v.type = Type::Int64;
        v.intValue = value;
        return v;
    }

    static FlutterValue float64(double value) {
        FlutterValue v;
        v.type = Type::Float64;
        v.doubleValue = value;
        return v;
    }

    static FlutterValue string(QString value) {
        FlutterValue v;
        v.type = Type::String;
        v.stringValue = std::move(value);
        return v;
    }

    static FlutterValue uint8List(QByteArray value) {
        FlutterValue v;
        v.type = Type::Uint8List;
        v.bytesValue = std::move(value);
        return v;
    }

    static FlutterValue int32List(QVector<qint32> value) {
        FlutterValue v;
        v.type = Type::Int32List;
        v.int32ListValue = std::move(value);
        return v;
    }

    static FlutterValue int64List(QVector<qint64> value) {
        FlutterValue v;
        v.type = Type::Int64List;
        v.int64ListValue = std::move(value);
        return v;
    }

    static FlutterValue float32List(QVector<float> value) {
        FlutterValue v;
        v.type = Type::Float32List;
        v.float32ListValue = std::move(value);
        return v;
    }

    static FlutterValue float64List(QVector<double> value) {
        FlutterValue v;
        v.type = Type::Float64List;
        v.float64ListValue = std::move(value);
        return v;
    }

    static FlutterValue list(QVector<FlutterValue> value) {
        FlutterValue v;
        v.type = Type::List;
        v.listValue = std::move(value);
        return v;
    }

    static FlutterValue map(QVector<QPair<FlutterValue, FlutterValue>> entries) {
        FlutterValue v;
        v.type = Type::Map;
        v.mapValue = std::move(entries);
        return v;
    }
};

/// Host-side implementation of Dart's StandardMessageCodec (the binary codec
/// used by BasicMessageChannel with StandardMessageCodec and as the payload
/// format of StandardMethodCodec).
///
/// The wire format matches flutter/lib/src/services/message_codecs.dart:
/// a type discriminator byte followed by the value; numbers/lengths use host
/// (little-endian) byte order and doubles/typed lists are aligned to their
/// element size relative to the start of the whole message.
///
/// Top-level null messages: Dart encodes a null message as no bytes at all, so
/// encodeMessage(null) returns a null QByteArray (to be sent as a null reply)
/// and decodeMessage(nullptr, 0) produces a null value. A single 0x00 byte is
/// also accepted when decoding as the null value tag.
class StandardMessageCodec final {
public:
    /// Incremental encoder for a stream of StandardMessageCodec values.
    /// Used by MethodCodec envelopes that prepend a raw marker byte before
    /// encoding values; alignment stays relative to the start of the stream.
    class Writer {
    public:
        /// Appends a raw byte (e.g. a MethodCodec envelope marker).
        void writeByte(uint8_t value);
        /// Encodes one complete value (a null value emits its 0x00 tag).
        void writeValue(const FlutterValue& value);

        bool ok() const { return m_ok; }
        const QByteArray& data() const { return m_data; }
        QByteArray takeData();

    private:
        void alignTo(size_t alignment);
        void writeLittle(uint64_t value, size_t bytes);
        void writeSize(uint32_t value);
        void writeValueAtDepth(const FlutterValue& value, int depth);

        QByteArray m_data;
        bool m_ok = true;
    };

    /// Incremental decoder for a stream of StandardMessageCodec values.
    /// Decoding is all-or-nothing per call: once an error occurs, ok() is
    /// false and later reads fail.
    class Reader {
    public:
        /// |data| may be null only when |length| is 0.
        Reader(const uint8_t* data, size_t length);

        /// Reads a raw byte (e.g. a MethodCodec envelope marker).
        bool readByte(uint8_t& out);
        /// Decodes one complete value from the current stream position.
        bool readValue(FlutterValue& out);

        bool ok() const { return m_ok; }
        bool atEnd() const { return m_ok && m_pos == m_length; }
        size_t remaining() const { return m_ok ? m_length - m_pos : 0; }

    private:
        bool readValueAtDepth(FlutterValue& out, int depth);
        bool require(size_t count);
        bool alignTo(size_t alignment);
        bool readLittle(size_t bytes, uint64_t& out);
        bool readSize(uint32_t& out);
        bool readString(QString& out);

        const uint8_t* m_data = nullptr;
        size_t m_length = 0;
        size_t m_pos = 0;
        bool m_ok = true;
    };

    StandardMessageCodec() = delete;

    /// Decodes one complete message. Returns false on malformed input
    /// (truncated data, trailing bytes, unknown type tag, bad UTF-8 or too
    /// deep nesting).
    static bool decodeMessage(const uint8_t* data, size_t length, FlutterValue& out);

    /// Encodes one complete message. A null value yields a null QByteArray
    /// (Dart's representation of a null message).
    static QByteArray encodeMessage(const FlutterValue& value);
};
