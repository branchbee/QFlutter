#include "plugins/FlutterMethodCodec.h"

#include <cmath>
#include <cstring>
#include <utility>

namespace {

constexpr uint8_t kValueNull = 0;
constexpr uint8_t kValueTrue = 1;
constexpr uint8_t kValueFalse = 2;
constexpr uint8_t kValueInt32 = 3;
constexpr uint8_t kValueInt64 = 4;
constexpr uint8_t kValueFloat64 = 6;
constexpr uint8_t kValueString = 7;
constexpr uint8_t kValueList = 12;
constexpr uint8_t kValueMap = 13;

class StdReader {
public:
    StdReader(const uint8_t* data, size_t length)
        : data_(data), length_(length ? length : 0) {}

    bool ok() const { return ok_; }
    bool atEnd() const { return ok_ && pos_ == length_; }

    uint8_t u8() {
        if (!require(1)) return 0;
        return data_[pos_++];
    }

    double f64() {
        // Dart's WriteBuffer/ReadBuffer align float64 values to 8 bytes.
        alignTo(8);
        const uint64_t bits = readLittle(8);
        double value = 0.0;
        std::memcpy(&value, &bits, sizeof(value));
        return value;
    }

    uint32_t sizeField() {
        const uint8_t first = u8();
        if (!ok_) return 0;
        if (first < 254) return first;
        if (first == 254) return static_cast<uint32_t>(readLittle(2));
        return static_cast<uint32_t>(readLittle(4));
    }

    QString string() {
        const uint32_t len = sizeField();
        if (!ok_ || len > length_ - pos_) {
            ok_ = false;
            return {};
        }
        const QString value = QString::fromUtf8(
            reinterpret_cast<const char*>(data_ + pos_), static_cast<int>(len));
        pos_ += len;
        return value;
    }

    // Reads the arguments value as a string -> (number|string) map. Null is
    // allowed and yields an empty map. Other container/value types are rejected.
    bool readArgs(ChannelArgs& out) {
        const uint8_t type = u8();
        if (!ok_ || type == kValueNull) return ok_;
        if (type != kValueMap) {
            ok_ = false;
            return false;
        }
        const uint32_t count = sizeField();
        for (uint32_t i = 0; i < count && ok_; ++i) {
            if (u8() != kValueString) {
                ok_ = false;
                break;
            }
            const QString key = string();
            ChannelArg value;
            const uint8_t valueType = u8();
            switch (valueType) {
            case kValueNull:
                value.type = ChannelArg::Type::Null;
                break;
            case kValueTrue:
                value.type = ChannelArg::Type::Number;
                value.number = 1.0;
                break;
            case kValueFalse:
                value.type = ChannelArg::Type::Number;
                value.number = 0.0;
                break;
            case kValueInt32:
                value.type = ChannelArg::Type::Number;
                value.number = static_cast<double>(static_cast<int32_t>(readLittle(4)));
                break;
            case kValueInt64:
                value.type = ChannelArg::Type::Number;
                value.number = static_cast<double>(static_cast<int64_t>(readLittle(8)));
                break;
            case kValueFloat64:
                value.type = ChannelArg::Type::Number;
                value.number = f64();
                break;
            case kValueString:
                value.type = ChannelArg::Type::String;
                value.string = string();
                break;
            default:
                ok_ = false;
                break;
            }
            if (ok_) out[key] = value;
        }
        return ok_;
    }

private:
    bool require(size_t n) {
        if (!ok_ || n > length_ - pos_) {
            ok_ = false;
            return false;
        }
        return true;
    }

    void alignTo(size_t alignment) {
        if (!ok_) return;
        const size_t rem = pos_ % alignment;
        if (rem == 0) return;
        const size_t pad = alignment - rem;
        if (pad > length_ - pos_) {
            ok_ = false;
            return;
        }
        pos_ += pad;
    }

    uint64_t readLittle(size_t bytes) {
        if (!require(bytes)) return 0;
        uint64_t value = 0;
        for (size_t i = 0; i < bytes; ++i) {
            value |= static_cast<uint64_t>(data_[pos_ + i]) << (8 * i);
        }
        pos_ += bytes;
        return value;
    }

    const uint8_t* data_ = nullptr;
    size_t length_ = 0;
    size_t pos_ = 0;
    bool ok_ = true;
};

class StdWriter {
public:
    void putU8(uint8_t value) { data.append(static_cast<char>(value)); }

    void putSize(uint32_t value) {
        if (value < 254) {
            putU8(static_cast<uint8_t>(value));
        } else if (value <= 0xffff) {
            putU8(254);
            putLittle(value, 2);
        } else {
            putU8(255);
            putLittle(value, 4);
        }
    }

    void putString(const QString& value) {
        putU8(kValueString);
        const QByteArray utf8 = value.toUtf8();
        putSize(static_cast<uint32_t>(utf8.size()));
        data.append(utf8);
    }

    void putDouble(double value) {
        putU8(kValueFloat64);
        alignTo(8);
        uint64_t bits = 0;
        std::memcpy(&bits, &value, sizeof(bits));
        putLittle(bits, 8);
    }

    void putNull() { putU8(kValueNull); }

    void putDoubleList(double a, double b) {
        putU8(kValueList);
        putSize(2);
        putDouble(a);
        putDouble(b);
    }

    QByteArray data;

private:
    void alignTo(size_t alignment) {
        while (data.size() % alignment != 0) data.append('\0');
    }

    void putLittle(uint64_t value, size_t bytes) {
        for (size_t i = 0; i < bytes; ++i) {
            putU8(static_cast<uint8_t>((value >> (8 * i)) & 0xff));
        }
    }
};

}  // namespace

FlutterMethodCall::FlutterMethodCall(QString method, ChannelArgs args)
    : m_method(std::move(method)), m_args(std::move(args)) {}

bool FlutterMethodCall::hasNumber(const QString& key) const {
    const auto it = m_args.find(key);
    return it != m_args.end() && it->second.type == ChannelArg::Type::Number &&
           std::isfinite(it->second.number);
}

double FlutterMethodCall::number(const QString& key, double fallback) const {
    const auto it = m_args.find(key);
    if (it == m_args.end() || it->second.type != ChannelArg::Type::Number) return fallback;
    return it->second.number;
}

QString FlutterMethodCall::string(const QString& key, const QString& fallback) const {
    const auto it = m_args.find(key);
    if (it == m_args.end() || it->second.type != ChannelArg::Type::String ||
        it->second.string.isEmpty()) {
        return fallback;
    }
    return it->second.string;
}

bool FlutterMethodCodec::decodeMethodCall(const uint8_t* data, size_t length,
                                          FlutterMethodCall& out) {
    StdReader reader(data, length);
    if (reader.u8() != kValueString) return false;
    QString method = reader.string();
    ChannelArgs args;
    if (!reader.ok() || !reader.readArgs(args) || !reader.atEnd()) return false;
    out = FlutterMethodCall(std::move(method), std::move(args));
    return true;
}

QByteArray FlutterMethodCodec::encodeSuccessVoid() {
    StdWriter writer;
    writer.putU8(0);
    writer.putNull();
    return writer.data;
}

QByteArray FlutterMethodCodec::encodeSuccessNumber(double value) {
    StdWriter writer;
    writer.putU8(0);
    writer.putDouble(value);
    return writer.data;
}

QByteArray FlutterMethodCodec::encodeSuccessSize(int width, int height) {
    StdWriter writer;
    writer.putU8(0);
    writer.putDoubleList(static_cast<double>(width), static_cast<double>(height));
    return writer.data;
}

QByteArray FlutterMethodCodec::encodeError(const QString& code, const QString& message) {
    StdWriter writer;
    writer.putU8(1);
    writer.putString(code);
    writer.putString(message);
    writer.putNull();
    return writer.data;
}
