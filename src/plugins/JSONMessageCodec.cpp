#include "plugins/JSONMessageCodec.h"

#include <cmath>
#include <limits>
#include <utility>

namespace {

constexpr int kMaxJsonDepth = 512;

bool isJsonWhitespace(QChar ch) {
    const ushort c = ch.unicode();
    return c == ' ' || c == '\t' || c == '\n' || c == '\r';
}

bool isDigit(QChar ch) {
    const ushort c = ch.unicode();
    return c >= '0' && c <= '9';
}

int hexDigit(QChar ch) {
    const ushort c = ch.unicode();
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

/// Recursive-descent parser producing FlutterValue, preserving Dart's int vs
/// double distinction (integers without fraction/exponent become int, numbers
/// with '.' or an exponent become double; Dart objects become maps with string
/// keys, arrays become lists).
class JsonParser {
public:
    explicit JsonParser(QString text) : text_(std::move(text)) {}

    bool parse(FlutterValue& out) {
        skipWhitespace();
        FlutterValue value;
        if (!parseValue(value, 0)) return false;
        skipWhitespace();
        if (pos_ != text_.size()) return false;
        out = std::move(value);
        return true;
    }

private:
    void skipWhitespace() {
        while (pos_ < text_.size() && isJsonWhitespace(text_.at(pos_))) ++pos_;
    }

    bool parseValue(FlutterValue& out, int depth) {
        if (depth > kMaxJsonDepth || pos_ >= text_.size()) return false;
        const QChar c = text_.at(pos_);
        if (c == '{') return parseObject(out, depth);
        if (c == '[') return parseArray(out, depth);
        if (c == '"') {
            QString text;
            if (!parseString(text)) return false;
            out = FlutterValue::string(std::move(text));
            return true;
        }
        if (c == 't') {
            if (!consumeLiteral("true", 4)) return false;
            out = FlutterValue::boolean(true);
            return true;
        }
        if (c == 'f') {
            if (!consumeLiteral("false", 5)) return false;
            out = FlutterValue::boolean(false);
            return true;
        }
        if (c == 'n') {
            if (!consumeLiteral("null", 4)) return false;
            out = FlutterValue::nullValue();
            return true;
        }
        if (c == '-' || isDigit(c)) return parseNumber(out);
        return false;
    }

    bool consumeLiteral(const char* literal, int length) {
        if (pos_ + length > text_.size()) return false;
        for (int i = 0; i < length; ++i) {
            if (text_.at(pos_ + i).unicode() !=
                static_cast<ushort>(static_cast<unsigned char>(literal[i]))) {
                return false;
            }
        }
        pos_ += length;
        return true;
    }

    bool parseString(QString& out) {
        if (pos_ >= text_.size() || text_.at(pos_) != '"') return false;
        ++pos_;
        out.clear();
        while (pos_ < text_.size()) {
            const ushort ch = text_.at(pos_++).unicode();
            if (ch == '"') return true;
            if (ch < 0x20) return false;
            if (ch != '\\') {
                out.append(QChar(ch));
                continue;
            }
            if (pos_ >= text_.size()) return false;
            const ushort esc = text_.at(pos_++).unicode();
            switch (esc) {
            case '"':
                out.append(QLatin1Char('"'));
                break;
            case '\\':
                out.append(QLatin1Char('\\'));
                break;
            case '/':
                out.append(QLatin1Char('/'));
                break;
            case 'b':
                out.append(QLatin1Char('\b'));
                break;
            case 'f':
                out.append(QLatin1Char('\f'));
                break;
            case 'n':
                out.append(QLatin1Char('\n'));
                break;
            case 'r':
                out.append(QLatin1Char('\r'));
                break;
            case 't':
                out.append(QLatin1Char('\t'));
                break;
            case 'u': {
                if (pos_ + 4 > text_.size()) return false;
                ushort code = 0;
                for (int i = 0; i < 4; ++i) {
                    const int digit = hexDigit(text_.at(pos_++));
                    if (digit < 0) return false;
                    code = static_cast<ushort>((code << 4) | digit);
                }
                out.append(QChar(code));
                break;
            }
            default:
                return false;
            }
        }
        return false;  // unterminated string
    }

    bool parseArray(FlutterValue& out, int depth) {
        ++pos_;  // '['
        skipWhitespace();
        QVector<FlutterValue> items;
        if (pos_ < text_.size() && text_.at(pos_) == ']') {
            ++pos_;
            out = FlutterValue::list(std::move(items));
            return true;
        }
        while (true) {
            skipWhitespace();
            FlutterValue item;
            if (!parseValue(item, depth + 1)) return false;
            items.append(std::move(item));
            skipWhitespace();
            if (pos_ >= text_.size()) return false;
            const QChar separator = text_.at(pos_++);
            if (separator == ']') break;
            if (separator != ',') return false;
        }
        out = FlutterValue::list(std::move(items));
        return true;
    }

    bool parseObject(FlutterValue& out, int depth) {
        ++pos_;  // '{'
        skipWhitespace();
        QVector<QPair<FlutterValue, FlutterValue>> entries;
        if (pos_ < text_.size() && text_.at(pos_) == '}') {
            ++pos_;
            out = FlutterValue::map(std::move(entries));
            return true;
        }
        while (true) {
            skipWhitespace();
            QString key;
            if (!parseString(key)) return false;
            skipWhitespace();
            if (pos_ >= text_.size() || text_.at(pos_) != ':') return false;
            ++pos_;
            skipWhitespace();
            FlutterValue value;
            if (!parseValue(value, depth + 1)) return false;
            // Dart's jsonDecode keeps the last value for duplicate keys.
            bool replaced = false;
            for (auto& entry : entries) {
                if (entry.first.stringValue == key) {
                    entry.second = std::move(value);
                    replaced = true;
                    break;
                }
            }
            if (!replaced) entries.append({FlutterValue::string(std::move(key)), std::move(value)});
            skipWhitespace();
            if (pos_ >= text_.size()) return false;
            const QChar separator = text_.at(pos_++);
            if (separator == '}') break;
            if (separator != ',') return false;
        }
        out = FlutterValue::map(std::move(entries));
        return true;
    }

    bool parseNumber(FlutterValue& out) {
        const int start = pos_;
        if (text_.at(pos_) == '-') ++pos_;
        if (pos_ >= text_.size()) return false;
        if (text_.at(pos_) == '0') {
            ++pos_;
            if (pos_ < text_.size() && isDigit(text_.at(pos_))) return false;
        } else if (text_.at(pos_) >= '1' && text_.at(pos_) <= '9') {
            while (pos_ < text_.size() && isDigit(text_.at(pos_))) ++pos_;
        } else {
            return false;
        }
        bool isDouble = false;
        if (pos_ < text_.size() && text_.at(pos_) == '.') {
            isDouble = true;
            ++pos_;
            if (pos_ >= text_.size() || !isDigit(text_.at(pos_))) return false;
            while (pos_ < text_.size() && isDigit(text_.at(pos_))) ++pos_;
        }
        if (pos_ < text_.size() &&
            (text_.at(pos_) == 'e' || text_.at(pos_) == 'E')) {
            isDouble = true;
            ++pos_;
            if (pos_ < text_.size() &&
                (text_.at(pos_) == '+' || text_.at(pos_) == '-')) {
                ++pos_;
            }
            if (pos_ >= text_.size() || !isDigit(text_.at(pos_))) return false;
            while (pos_ < text_.size() && isDigit(text_.at(pos_))) ++pos_;
        }
        const QString token = text_.mid(start, pos_ - start);
        if (!isDouble) {
            bool ok = false;
            const qint64 integer = token.toLongLong(&ok);
            if (ok) {
                out = FlutterValue::integer(integer);
                return true;
            }
        }
        bool ok = false;
        double number = token.toDouble(&ok);
        if (!ok || !std::isfinite(number)) return false;
        // Preserve the sign of negative zero (-0.0 / -0e0); some parsers
        // collapse it to +0.0.
        if (number == 0.0 && token.startsWith(QLatin1Char('-'))) number = -0.0;
        out = FlutterValue::float64(number);
        return true;
    }

    QString text_;
    int pos_ = 0;
};

bool encodeString(QByteArray& out, const QString& value) {
    const QByteArray utf8 = value.toUtf8();
    out.append('"');
    for (const char ch : utf8) {
        const unsigned char c = static_cast<unsigned char>(ch);
        switch (c) {
        case '"':
            out.append("\\\"");
            break;
        case '\\':
            out.append("\\\\");
            break;
        case '\b':
            out.append("\\b");
            break;
        case '\f':
            out.append("\\f");
            break;
        case '\n':
            out.append("\\n");
            break;
        case '\r':
            out.append("\\r");
            break;
        case '\t':
            out.append("\\t");
            break;
        default:
            if (c < 0x20) {
                static const char kHex[] = "0123456789abcdef";
                const char escape[6] = {'\\', 'u', '0', '0', kHex[c >> 4], kHex[c & 0x0f]};
                out.append(escape, 6);
            } else {
                out.append(ch);
            }
            break;
        }
    }
    out.append('"');
    return true;
}

/// Formats a finite double so that Dart's jsonDecode reads it back as a double
/// with the exact same value (shortest round-trip representation). jsonDecode
/// only produces doubles for numbers containing '.' or an exponent, so whole
/// numbers get ".0" appended (e.g. 1.0 -> "1.0", -0.0 -> "-0.0").
bool appendDouble(QByteArray& out, double value) {
    if (!std::isfinite(value)) return false;
    // QByteArray::number() drops the sign of -0.0, which Dart preserves, so
    // encode signed zero explicitly.
    if (value == 0.0) {
        out.append(std::signbit(value) ? "-0.0" : "0.0");
        return true;
    }
    // 17 significant digits always round-trip an IEEE-754 double. Using
    // QByteArray::number avoids locale-dependent decimal separators.
    QByteArray text = QByteArray::number(value, 'g', 17);
    if (!text.contains('.') && !text.contains('e') && !text.contains('E')) {
        text.append(".0");
    }
    out.append(text);
    return true;
}

bool encodeValue(QByteArray& out, const FlutterValue& value, int depth) {
    if (depth > kMaxJsonDepth) return false;
    switch (value.type) {
    case FlutterValue::Type::Null:
        out.append("null");
        return true;
    case FlutterValue::Type::Bool:
        out.append(value.boolValue ? "true" : "false");
        return true;
    case FlutterValue::Type::Int32:
    case FlutterValue::Type::Int64:
        out.append(QByteArray::number(static_cast<qlonglong>(value.intValue)));
        return true;
    case FlutterValue::Type::Float64:
        return appendDouble(out, value.doubleValue);
    case FlutterValue::Type::String:
        return encodeString(out, value.stringValue);
    case FlutterValue::Type::List: {
        out.append('[');
        bool first = true;
        for (const FlutterValue& item : value.listValue) {
            if (!first) out.append(',');
            first = false;
            if (!encodeValue(out, item, depth + 1)) return false;
        }
        out.append(']');
        return true;
    }
    case FlutterValue::Type::Map: {
        out.append('{');
        bool first = true;
        for (const auto& entry : value.mapValue) {
            if (entry.first.type != FlutterValue::Type::String) return false;
            if (!first) out.append(',');
            first = false;
            encodeString(out, entry.first.stringValue);
            out.append(':');
            if (!encodeValue(out, entry.second, depth + 1)) return false;
        }
        out.append('}');
        return true;
    }
    case FlutterValue::Type::Uint8List:
    case FlutterValue::Type::Int32List:
    case FlutterValue::Type::Int64List:
    case FlutterValue::Type::Float32List:
    case FlutterValue::Type::Float64List:
        // Dart's JSONMessageCodec cannot encode typed data lists.
        return false;
    }
    return false;
}

}  // namespace

bool JSONMessageCodec::decodeMessage(const uint8_t* data, size_t length,
                                     FlutterValue& out) {
    if (!data) {
        if (length != 0) return false;
        out = FlutterValue::nullValue();
        return true;
    }
    if (length == 0 || length > static_cast<size_t>(std::numeric_limits<int>::max())) {
        return false;
    }
    const QByteArray raw(reinterpret_cast<const char*>(data), static_cast<int>(length));
    const QString text = QString::fromUtf8(raw);
    // Invalid UTF-8 would be replaced by U+FFFD; reject instead of accepting a
    // different message than Dart would.
    if (text.toUtf8() != raw) return false;
    JsonParser parser(text);
    FlutterValue value;
    if (!parser.parse(value)) return false;
    out = std::move(value);
    return true;
}

bool JSONMessageCodec::encodeMessage(const FlutterValue& value, QByteArray& out) {
    if (value.type == FlutterValue::Type::Null) {
        out = QByteArray();
        return true;
    }
    QByteArray encoded;
    if (!encodeValue(encoded, value, 0)) return false;
    out = encoded;
    return true;
}
