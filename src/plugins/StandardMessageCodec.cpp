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

class StdWriter {
public:
    QByteArray data;

    bool ok() const { return ok_; }

    void u8(uint8_t value) {
        if (!ok_) return;
        data.append(static_cast<char>(value));
    }

    void alignTo(size_t alignment) {
        if (!ok_) return;
        while (static_cast<size_t>(data.size()) % alignment != 0) data.append('\0');
    }

    void little(uint64_t value, size_t bytes) {
        if (!ok_) return;
        for (size_t i = 0; i < bytes; ++i) {
            data.append(static_cast<char>((value >> (8 * i)) & 0xff));
        }
    }

    void size(uint32_t value) {
        if (value < 254) {
            u8(static_cast<uint8_t>(value));
        } else if (value <= 0xffff) {
            u8(254);
            little(value, 2);
        } else {
            u8(255);
            little(value, 4);
        }
    }

    void writeValue(const FlutterValue& value, int depth) {
        if (!ok_) return;
        if (depth > kMaxNestingDepth) {
            ok_ = false;
            return;
        }
        switch (value.type) {
        case FlutterValue::Type::Null:
            u8(kValueNull);
            break;
        case FlutterValue::Type::Bool:
            u8(value.boolValue ? kValueTrue : kValueFalse);
            break;
        case FlutterValue::Type::Int32:
            u8(kValueInt32);
            little(static_cast<uint32_t>(static_cast<int32_t>(value.intValue)), 4);
            break;
        case FlutterValue::Type::Int64:
            u8(kValueInt64);
            little(static_cast<uint64_t>(value.intValue), 8);
            break;
        case FlutterValue::Type::Float64: {
            u8(kValueFloat64);
            alignTo(8);
            uint64_t bits = 0;
            std::memcpy(&bits, &value.doubleValue, sizeof(bits));
            little(bits, 8);
            break;
        }
        case FlutterValue::Type::String: {
            u8(kValueString);
            const QByteArray utf8 = value.stringValue.toUtf8();
            size(static_cast<uint32_t>(utf8.size()));
            data.append(utf8);
            break;
        }
        case FlutterValue::Type::Uint8List:
            u8(kValueUint8List);
            size(static_cast<uint32_t>(value.bytesValue.size()));
            data.append(value.bytesValue);
            break;
        case FlutterValue::Type::Int32List: {
            u8(kValueInt32List);
            size(static_cast<uint32_t>(value.int32ListValue.size()));
            alignTo(4);
            for (qint32 item : value.int32ListValue) {
                little(static_cast<uint32_t>(static_cast<int32_t>(item)), 4);
            }
            break;
        }
        case FlutterValue::Type::Int64List: {
            u8(kValueInt64List);
            size(static_cast<uint32_t>(value.int64ListValue.size()));
            alignTo(8);
            for (qint64 item : value.int64ListValue) {
                little(static_cast<uint64_t>(item), 8);
            }
            break;
        }
        case FlutterValue::Type::Float32List: {
            u8(kValueFloat32List);
            size(static_cast<uint32_t>(value.float32ListValue.size()));
            alignTo(4);
            for (float item : value.float32ListValue) {
                uint32_t bits = 0;
                std::memcpy(&bits, &item, sizeof(bits));
                little(bits, 4);
            }
            break;
        }
        case FlutterValue::Type::Float64List: {
            u8(kValueFloat64List);
            size(static_cast<uint32_t>(value.float64ListValue.size()));
            alignTo(8);
            for (double item : value.float64ListValue) {
                uint64_t bits = 0;
                std::memcpy(&bits, &item, sizeof(bits));
                little(bits, 8);
            }
            break;
        }
        case FlutterValue::Type::List:
            u8(kValueList);
            size(static_cast<uint32_t>(value.listValue.size()));
            for (const FlutterValue& item : value.listValue) writeValue(item, depth + 1);
            break;
        case FlutterValue::Type::Map:
            u8(kValueMap);
            size(static_cast<uint32_t>(value.mapValue.size()));
            for (const auto& entry : value.mapValue) {
                writeValue(entry.first, depth + 1);
                writeValue(entry.second, depth + 1);
            }
            break;
        }
    }

private:
    bool ok_ = true;
};

class StdReader {
public:
    StdReader(const uint8_t* data, size_t length)
        : data_(data), length_(data ? length : 0) {}

    bool ok() const { return ok_; }
    bool atEnd() const { return ok_ && pos_ == length_; }

    bool readValue(FlutterValue& out, int depth) {
        if (!ok_ || depth > kMaxNestingDepth) {
            ok_ = false;
            return false;
        }
        uint8_t tag = 0;
        if (!u8(tag)) return false;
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
            if (!need(count)) return false;
            QByteArray bytes(reinterpret_cast<const char*>(data_ + pos_),
                             static_cast<int>(count));
            pos_ += count;
            out = FlutterValue::uint8List(std::move(bytes));
            return true;
        }
        case kValueInt32List: {
            uint32_t count = 0;
            if (!readSize(count) || !alignTo(4)) return false;
            if (count > std::numeric_limits<int>::max() ||
                static_cast<uint64_t>(count) * 4 > length_ - pos_) {
                ok_ = false;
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
                static_cast<uint64_t>(count) * 8 > length_ - pos_) {
                ok_ = false;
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
                static_cast<uint64_t>(count) * 4 > length_ - pos_) {
                ok_ = false;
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
                static_cast<uint64_t>(count) * 8 > length_ - pos_) {
                ok_ = false;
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
            if (count > length_ - pos_) {
                ok_ = false;
                return false;
            }
            QVector<FlutterValue> values;
            values.reserve(static_cast<int>(count));
            for (uint32_t i = 0; i < count; ++i) {
                FlutterValue item;
                if (!readValue(item, depth + 1)) return false;
                values.append(std::move(item));
            }
            out = FlutterValue::list(std::move(values));
            return true;
        }
        case kValueMap: {
            uint32_t count = 0;
            if (!readSize(count)) return false;
            // Every entry needs at least a key tag and a value tag.
            if (count > (length_ - pos_) / 2) {
                ok_ = false;
                return false;
            }
            QVector<QPair<FlutterValue, FlutterValue>> entries;
            entries.reserve(static_cast<int>(count));
            for (uint32_t i = 0; i < count; ++i) {
                FlutterValue key;
                FlutterValue value;
                if (!readValue(key, depth + 1)) return false;
                if (!readValue(value, depth + 1)) return false;
                entries.append({std::move(key), std::move(value)});
            }
            out = FlutterValue::map(std::move(entries));
            return true;
        }
        default:
            ok_ = false;
            return false;
        }
    }

private:
    bool need(size_t count) {
        if (!ok_ || count > length_ - pos_) {
            ok_ = false;
            return false;
        }
        return true;
    }

    bool u8(uint8_t& out) {
        if (!need(1)) return false;
        out = data_[pos_++];
        return true;
    }

    bool readLittle(size_t bytes, uint64_t& out) {
        if (!need(bytes)) return false;
        uint64_t value = 0;
        for (size_t i = 0; i < bytes; ++i) {
            value |= static_cast<uint64_t>(data_[pos_ + i]) << (8 * i);
        }
        pos_ += bytes;
        out = value;
        return true;
    }

    bool readSize(uint32_t& out) {
        uint8_t first = 0;
        if (!u8(first)) return false;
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

    bool alignTo(size_t alignment) {
        if (!ok_) return false;
        const size_t remainder = pos_ % alignment;
        if (remainder == 0) return true;
        const size_t pad = alignment - remainder;
        if (pad > length_ - pos_) {
            ok_ = false;
            return false;
        }
        pos_ += pad;
        return true;
    }

    bool readString(QString& out) {
        uint32_t length = 0;
        if (!readSize(length)) return false;
        if (static_cast<size_t>(length) > length_ - pos_ ||
            length > static_cast<uint32_t>(std::numeric_limits<int>::max())) {
            ok_ = false;
            return false;
        }
        const QByteArray raw(reinterpret_cast<const char*>(data_ + pos_),
                             static_cast<int>(length));
        pos_ += length;
        const QString text = QString::fromUtf8(raw);
        // Reject invalid UTF-8 the same way Dart's utf8 decoder does.
        if (text.toUtf8() != raw) {
            ok_ = false;
            return false;
        }
        out = text;
        return true;
    }

    const uint8_t* data_ = nullptr;
    size_t length_ = 0;
    size_t pos_ = 0;
    bool ok_ = true;
};

}  // namespace

bool StandardMessageCodec::decodeMessage(const uint8_t* data, size_t length,
                                         FlutterValue& out) {
    if (!data) {
        if (length != 0) return false;
        out = FlutterValue::nullValue();
        return true;
    }
    if (length == 0) return false;
    StdReader reader(data, length);
    FlutterValue value;
    if (!reader.readValue(value, 0) || !reader.atEnd()) return false;
    out = std::move(value);
    return true;
}

QByteArray StandardMessageCodec::encodeMessage(const FlutterValue& value) {
    if (value.type == FlutterValue::Type::Null) return QByteArray();
    StdWriter writer;
    writer.writeValue(value, 0);
    if (!writer.ok()) return QByteArray();
    return writer.data;
}
