#include "plugins/FlutterMethodCodec.h"

#include <cmath>
#include <utility>

namespace {

constexpr uint8_t kEnvelopeSuccess = 0;
constexpr uint8_t kEnvelopeError = 1;

QByteArray finish(StandardMessageCodec::Writer& writer) {
    if (!writer.ok()) return QByteArray();
    return writer.takeData();
}

}  // namespace

FlutterMethodCall::FlutterMethodCall(QString method, FlutterValue arguments)
    : m_method(std::move(method)), m_arguments(std::move(arguments)) {}

const FlutterValue* FlutterMethodCall::argument(const QString& key) const {
    if (m_arguments.type != FlutterValue::Type::Map) return nullptr;
    // Last matching entry wins, matching Dart Map decoding semantics.
    for (int i = m_arguments.mapValue.size() - 1; i >= 0; --i) {
        const auto& entry = m_arguments.mapValue.at(i);
        if (entry.first.type == FlutterValue::Type::String &&
            entry.first.stringValue == key) {
            return &entry.second;
        }
    }
    return nullptr;
}

bool FlutterMethodCall::hasArgument(const QString& key) const {
    return argument(key) != nullptr;
}

bool FlutterMethodCall::hasNumber(const QString& key) const {
    const FlutterValue* value = argument(key);
    if (!value) return false;
    switch (value->type) {
    case FlutterValue::Type::Int32:
    case FlutterValue::Type::Int64:
        return true;
    case FlutterValue::Type::Float64:
        return std::isfinite(value->doubleValue);
    default:
        return false;
    }
}

double FlutterMethodCall::number(const QString& key, double fallback) const {
    const FlutterValue* value = argument(key);
    if (!value) return fallback;
    switch (value->type) {
    case FlutterValue::Type::Int32:
    case FlutterValue::Type::Int64:
        return static_cast<double>(value->intValue);
    case FlutterValue::Type::Float64:
        return value->doubleValue;
    default:
        return fallback;
    }
}

QString FlutterMethodCall::string(const QString& key, const QString& fallback) const {
    const FlutterValue* value = argument(key);
    if (!value || value->type != FlutterValue::Type::String ||
        value->stringValue.isEmpty()) {
        return fallback;
    }
    return value->stringValue;
}

bool FlutterMethodCall::boolean(const QString& key, bool fallback) const {
    const FlutterValue* value = argument(key);
    if (!value || value->type != FlutterValue::Type::Bool) return fallback;
    return value->boolValue;
}

bool FlutterMethodCodec::decodeMethodCall(const uint8_t* data, size_t length,
                                          FlutterMethodCall& out) {
    StandardMessageCodec::Reader reader(data, length);
    FlutterValue method;
    FlutterValue arguments;
    if (!reader.readValue(method) || !reader.readValue(arguments) || !reader.atEnd()) {
        return false;
    }
    if (method.type != FlutterValue::Type::String) return false;
    if (arguments.type != FlutterValue::Type::Map &&
        arguments.type != FlutterValue::Type::Null) {
        return false;
    }
    out = FlutterMethodCall(std::move(method.stringValue), std::move(arguments));
    return true;
}

QByteArray FlutterMethodCodec::encodeSuccess(const FlutterValue& result) {
    StandardMessageCodec::Writer writer;
    writer.writeByte(kEnvelopeSuccess);
    writer.writeValue(result);
    return finish(writer);
}

QByteArray FlutterMethodCodec::encodeSuccessVoid() {
    return encodeSuccess(FlutterValue::nullValue());
}

QByteArray FlutterMethodCodec::encodeSuccessNumber(double value) {
    return encodeSuccess(FlutterValue::float64(value));
}

QByteArray FlutterMethodCodec::encodeSuccessSize(int width, int height) {
    QVector<FlutterValue> size;
    size.append(FlutterValue::float64(static_cast<double>(width)));
    size.append(FlutterValue::float64(static_cast<double>(height)));
    return encodeSuccess(FlutterValue::list(std::move(size)));
}

QByteArray FlutterMethodCodec::encodeError(const QString& code, const QString& message) {
    return encodeError(code, message, FlutterValue::nullValue());
}

QByteArray FlutterMethodCodec::encodeError(const QString& code, const QString& message,
                                           const FlutterValue& details) {
    StandardMessageCodec::Writer writer;
    writer.writeByte(kEnvelopeError);
    writer.writeValue(FlutterValue::string(code));
    writer.writeValue(FlutterValue::string(message));
    writer.writeValue(details);
    return finish(writer);
}
