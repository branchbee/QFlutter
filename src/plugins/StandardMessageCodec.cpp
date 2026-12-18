#include "plugins/StandardMessageCodec.h"

#include <cstring>
#include <limits>
#include <utility>

namespace {

// Type discriminators from flutter/lib/src/services/message_codecs.dart.
constexpr uint8_t kValueNull = 0;
constexpr uint8_t kValueTrue = 1;
constexpr uint8_t kValueFalse = 2;
constexpr uint8_t kValueInt32 = 3;
constexpr uint8_t kValueInt64 = 4;
constexpr uint8_t kValueLargeInt = 5;
constexpr uint8_t kValueFloat64 = 6;
constexpr uint8_t kValueString = 7;
constexpr uint8_t kValueUint8List = 8;
constexpr uint8_t kValueInt32List = 9;
constexpr uint8_t kValueInt64List = 10;
constexpr uint8_t kValueFloat64List = 11;
constexpr uint8_t kValueList = 12;
constexpr uint8_t kValueMap = 13;
constexpr uint8_t kValueFloat32List = 14;

constexpr int kMaxNestingDepth = 256;

}  // namespace

void StandardMessageCodec::Writer::writeByte(uint8_t value) {
    if (!m_ok) return;
    m_data.append(static_cast<char>(value));
}

void StandardMessageCodec::Writer::alignTo(size_t alignment) {
    if (!m_ok) return;
    while (static_cast<size_t>(m_data.size()) % alignment != 0) m_data.append('\0');
}

void StandardMessageCodec::Writer::writeLittle(uint64_t value, size_t bytes) {
    if (!m_ok) return;
    for (size_t i = 0; i < bytes; ++i) {
        m_data.append(static_cast<char>((value >> (8 * i)) & 0xff));
    }
}

void StandardMessageCodec::Writer::writeSize(uint32_t value) {
    if (!m_ok) return;
    if (value < 254) {
        writeByte(static_cast<uint8_t>(value));
    } else if (value <= 0xffff) {
        writeByte(254);
        writeLittle(value, 2);
    } else {
        writeByte(255);
        writeLittle(value, 4);
    }
}

QByteArray StandardMessageCodec::Writer::takeData() {
    return std::move(m_data);
}

void StandardMessageCodec::Writer::writeValue(const FlutterValue& value) {
    if (!m_ok) return;
    writeValueAtDepth(value, 0);
}

void StandardMessageCodec::Writer::writeValueAtDepth(const FlutterValue& value, int depth) {
    if (!m_ok) return;
    if (depth > kMaxNestingDepth) {
        m_ok = false;
        return;
    }
    switch (value.type) {
    case FlutterValue::Type::Null:
        writeByte(kValueNull);
        break;
    case FlutterValue::Type::Bool:
        writeByte(value.boolValue ? kValueTrue : kValueFalse);
        break;
    case FlutterValue::Type::Int32:
        writeByte(kValueInt32);
        writeLittle(static_cast<uint32_t>(static_cast<int32_t>(value.intValue)), 4);
        break;
    case FlutterValue::Type::Int64:
        writeByte(kValueInt64);
        writeLittle(static_cast<uint64_t>(value.intValue), 8);
        break;
    case FlutterValue::Type::Float64: {
        writeByte(kValueFloat64);
        alignTo(8);
        uint64_t bits = 0;
        std::memcpy(&bits, &value.doubleValue, sizeof(bits));
        writeLittle(bits, 8);
        break;
    }
    case FlutterValue::Type::String: {
        writeByte(kValueString);
        const QByteArray utf8 = value.stringValue.toUtf8();
        writeSize(static_cast<uint32_t>(utf8.size()));
        m_data.append(utf8);
        break;
    }
    case FlutterValue::Type::Uint8List:
        writeByte(kValueUint8List);
        writeSize(static_cast<uint32_t>(value.bytesValue.size()));
        m_data.append(value.bytesValue);
        break;
    case FlutterValue::Type::Int32List:
        writeByte(kValueInt32List);
        writeSize(static_cast<uint32_t>(value.int32ListValue.size()));
        alignTo(4);
        for (qint32 item : value.int32ListValue) {
            writeLittle(static_cast<uint32_t>(static_cast<int32_t>(item)), 4);
        }
        break;
    case FlutterValue::Type::Int64List:
        writeByte(kValueInt64List);
        writeSize(static_cast<uint32_t>(value.int64ListValue.size()));
        alignTo(8);
        for (qint64 item : value.int64ListValue) {
            writeLittle(static_cast<uint64_t>(item), 8);
        }
        break;
    case FlutterValue::Type::Float32List:
        writeByte(kValueFloat32List);
        writeSize(static_cast<uint32_t>(value.float32ListValue.size()));
        alignTo(4);
        for (float item : value.float32ListValue) {
            uint32_t bits = 0;
            std::memcpy(&bits, &item, sizeof(bits));
            writeLittle(bits, 4);
        }
        break;
    case FlutterValue::Type::Float64List:
        writeByte(kValueFloat64List);
        writeSize(static_cast<uint32_t>(value.float64ListValue.size()));
        alignTo(8);
        for (double item : value.float64ListValue) {
            uint64_t bits = 0;
            std::memcpy(&bits, &item, sizeof(bits));
            writeLittle(bits, 8);
        }
        break;
    case FlutterValue::Type::List:
        writeByte(kValueList);
        writeSize(static_cast<uint32_t>(value.listValue.size()));
        for (const FlutterValue& item : value.listValue) writeValueAtDepth(item, depth + 1);
        break;
    case FlutterValue::Type::Map:
        writeByte(kValueMap);
        writeSize(static_cast<uint32_t>(value.mapValue.size()));
        for (const auto& entry : value.mapValue) {
            writeValueAtDepth(entry.first, depth + 1);
            writeValueAtDepth(entry.second, depth + 1);
        }
        break;
    }
}

StandardMessageCodec::Reader::Reader(const uint8_t* data, size_t length)
    : m_data(data), m_length(data ? length : 0) {
    if (!data && length != 0) m_ok = false;
}

bool StandardMessageCodec::Reader::readByte(uint8_t& out) {
    if (!require(1)) return false;
    out = m_data[m_pos++];
    return true;
}

bool StandardMessageCodec::Reader::readValue(FlutterValue& out) {
    return readValueAtDepth(out, 0);
}

bool StandardMessageCodec::Reader::readValueAtDepth(FlutterValue& out, int depth) {
    if (!m_ok || depth > kMaxNestingDepth) {
        m_ok = false;
        return false;
    }
    uint8_t tag = 0;
    if (!readByte(tag)) return false;
    switch (tag) {
    case kValueNull:
        out = FlutterValue::nullValue();
        return true;
    case kValueTrue:
        out = FlutterValue::boolean(true);
        return true;
    case kValueFalse:
        out = FlutterValue::boolean(false);
        return true;
    case kValueInt32: {
        uint64_t bits = 0;
        if (!readLittle(4, bits)) return false;
        out = FlutterValue::int32(static_cast<qint32>(static_cast<int32_t>(bits)));
        return true;
    }
    case kValueInt64: {
        uint64_t bits = 0;
        if (!readLittle(8, bits)) return false;
        qint64 value = 0;
        std::memcpy(&value, &bits, sizeof(value));
        out = FlutterValue::int64(value);
        return true;
    }
    case kValueLargeInt:
    case kValueString: {
        QString text;
        if (!readString(text)) return false;
        // Dart decodes the legacy "large int" tag as its hex string.
        out = FlutterValue::string(std::move(text));
        return true;
    }
    case kValueFloat64: {
        if (!alignTo(8)) return false;
        uint64_t bits = 0;
        if (!readLittle(8, bits)) return false;
        double value = 0.0;
        std::memcpy(&value, &bits, sizeof(value));
        out = FlutterValue::float64(value);
        return true;
    }
    case kValueUint8List: {
        uint32_t count = 0;
        if (!readSize(count)) return false;
        if (!require(count)) return false;
        QByteArray bytes(reinterpret_cast<const char*>(m_data + m_pos),
                         static_cast<int>(count));
        m_pos += count;
        out = FlutterValue::uint8List(std::move(bytes));
        return true;
    }
    case kValueInt32List: {
        uint32_t count = 0;
        if (!readSize(count) || !alignTo(4)) return false;
        if (count > std::numeric_limits<int>::max() ||
            static_cast<uint64_t>(count) * 4 > m_length - m_pos) {
            m_ok = false;
            return false;
        }
        QVector<qint32> values;
        values.reserve(static_cast<int>(count));
        for (uint32_t i = 0; i < count; ++i) {
            uint64_t bits = 0;
            if (!readLittle(4, bits)) return false;
            values.append(static_cast<qint32>(static_cast<int32_t>(bits)));
        }
        out = FlutterValue::int32List(std::move(values));
        return true;
    }
    case kValueInt64List: {
        uint32_t count = 0;
        if (!readSize(count) || !alignTo(8)) return false;
        if (count > std::numeric_limits<int>::max() ||
            static_cast<uint64_t>(count) * 8 > m_length - m_pos) {
            m_ok = false;
            return false;
        }
        QVector<qint64> values;
        values.reserve(static_cast<int>(count));
        for (uint32_t i = 0; i < count; ++i) {
            uint64_t bits = 0;
            if (!readLittle(8, bits)) return false;
            qint64 value = 0;
            std::memcpy(&value, &bits, sizeof(value));
            values.append(value);
        }
        out = FlutterValue::int64List(std::move(values));
        return true;
    }
    case kValueFloat32List: {
        uint32_t count = 0;
        if (!readSize(count) || !alignTo(4)) return false;
        if (count > std::numeric_limits<int>::max() ||
            static_cast<uint64_t>(count) * 4 > m_length - m_pos) {
            m_ok = false;
            return false;
        }
        QVector<float> values;
        values.reserve(static_cast<int>(count));
        for (uint32_t i = 0; i < count; ++i) {
            uint64_t bits = 0;
            if (!readLittle(4, bits)) return false;
            const uint32_t raw = static_cast<uint32_t>(bits);
            float value = 0.0f;
            std::memcpy(&value, &raw, sizeof(value));
            values.append(value);
        }
        out = FlutterValue::float32List(std::move(values));
        return true;
    }
    case kValueFloat64List: {
        uint32_t count = 0;
        if (!readSize(count) || !alignTo(8)) return false;
        if (count > std::numeric_limits<int>::max() ||
            static_cast<uint64_t>(count) * 8 > m_length - m_pos) {
            m_ok = false;
            return false;
        }
        QVector<double> values;
        values.reserve(static_cast<int>(count));
        for (uint32_t i = 0; i < count; ++i) {
            uint64_t bits = 0;
            if (!readLittle(8, bits)) return false;
            double value = 0.0;
            std::memcpy(&value, &bits, sizeof(value));
            values.append(value);
        }
        out = FlutterValue::float64List(std::move(values));
        return true;
    }
    case kValueList: {
        uint32_t count = 0;
        if (!readSize(count)) return false;
        // Every element needs at least its one-byte type tag.
        if (count > m_length - m_pos) {
            m_ok = false;
            return false;
        }
        QVector<FlutterValue> values;
        values.reserve(static_cast<int>(count));
        for (uint32_t i = 0; i < count; ++i) {
            FlutterValue item;
            if (!readValueAtDepth(item, depth + 1)) return false;
            values.append(std::move(item));
        }
        out = FlutterValue::list(std::move(values));
        return true;
    }
    case kValueMap: {
        uint32_t count = 0;
        if (!readSize(count)) return false;
        // Every entry needs at least a key tag and a value tag.
        if (count > (m_length - m_pos) / 2) {
            m_ok = false;
            return false;
        }
        QVector<QPair<FlutterValue, FlutterValue>> entries;
        entries.reserve(static_cast<int>(count));
        for (uint32_t i = 0; i < count; ++i) {
            FlutterValue key;
            FlutterValue value;
            if (!readValueAtDepth(key, depth + 1)) return false;
            if (!readValueAtDepth(value, depth + 1)) return false;
            entries.append({std::move(key), std::move(value)});
        }
        out = FlutterValue::map(std::move(entries));
        return true;
    }
    default:
        m_ok = false;
        return false;
    }
}

bool StandardMessageCodec::Reader::require(size_t count) {
    if (!m_ok || count > m_length - m_pos) {
        m_ok = false;
        return false;
    }
    return true;
}

bool StandardMessageCodec::Reader::alignTo(size_t alignment) {
    if (!m_ok) return false;
    const size_t remainder = m_pos % alignment;
    if (remainder == 0) return true;
    const size_t pad = alignment - remainder;
    if (pad > m_length - m_pos) {
        m_ok = false;
        return false;
    }
    m_pos += pad;
    return true;
}

bool StandardMessageCodec::Reader::readLittle(size_t bytes, uint64_t& out) {
    if (!require(bytes)) return false;
    uint64_t value = 0;
    for (size_t i = 0; i < bytes; ++i) {
        value |= static_cast<uint64_t>(m_data[m_pos + i]) << (8 * i);
    }
    m_pos += bytes;
    out = value;
    return true;
}

bool StandardMessageCodec::Reader::readSize(uint32_t& out) {
    uint8_t first = 0;
    if (!readByte(first)) return false;
    if (first < 254) {
        out = first;
        return true;
    }
    uint64_t value = 0;
    if (first == 254) {
        if (!readLittle(2, value)) return false;
    } else {
        if (!readLittle(4, value)) return false;
    }
    out = static_cast<uint32_t>(value);
    return true;
}

bool StandardMessageCodec::Reader::readString(QString& out) {
    uint32_t length = 0;
    if (!readSize(length)) return false;
    if (static_cast<size_t>(length) > m_length - m_pos ||
        length > static_cast<uint32_t>(std::numeric_limits<int>::max())) {
        m_ok = false;
        return false;
    }
    const QByteArray raw(reinterpret_cast<const char*>(m_data + m_pos),
                         static_cast<int>(length));
    m_pos += length;
    const QString text = QString::fromUtf8(raw);
    // Reject invalid UTF-8 the same way Dart's utf8 decoder does.
    if (text.toUtf8() != raw) {
        m_ok = false;
        return false;
    }
    out = text;
    return true;
}

bool StandardMessageCodec::decodeMessage(const uint8_t* data, size_t length,
                                         FlutterValue& out) {
    if (!data) {
        if (length != 0) return false;
        out = FlutterValue::nullValue();
        return true;
    }
    if (length == 0) return false;
    Reader reader(data, length);
    FlutterValue value;
    if (!reader.readValue(value) || !reader.atEnd()) return false;
    out = std::move(value);
    return true;
}

QByteArray StandardMessageCodec::encodeMessage(const FlutterValue& value) {
    if (value.type == FlutterValue::Type::Null) return QByteArray();
    Writer writer;
    writer.writeValue(value);
    if (!writer.ok()) return QByteArray();
    return writer.takeData();
}
