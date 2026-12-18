#include "plugins/FlutterJSONMethodCodec.h"

#include <utility>

namespace {

constexpr int kEnvelopeSuccess = 0;
constexpr int kEnvelopeError = 1;

QByteArray encodeEnvelope(const QVector<FlutterValue>& values) {
    QByteArray out;
    if (!JSONMessageCodec::encodeMessage(FlutterValue::list(values), out)) {
        return QByteArray();
    }
    return out;
}

const FlutterValue* mapValueForStringKey(const FlutterValue& map, const QString& key) {
    if (map.type != FlutterValue::Type::Map) return nullptr;
    for (int i = map.mapValue.size() - 1; i >= 0; --i) {
        const auto& entry = map.mapValue.at(i);
        if (entry.first.type == FlutterValue::Type::String &&
            entry.first.stringValue == key) {
            return &entry.second;
        }
    }
    return nullptr;
}

}  // namespace

bool FlutterJSONMethodCodec::decodeMethodCall(const uint8_t* data, size_t length,
                                              FlutterMethodCall& out) {
    FlutterValue decoded;
    if (!JSONMessageCodec::decodeMessage(data, length, decoded)) return false;
    if (decoded.type != FlutterValue::Type::Map) return false;
    const FlutterValue* method = mapValueForStringKey(decoded, QStringLiteral("method"));
    if (!method || method->type != FlutterValue::Type::String) return false;
    const FlutterValue* args = mapValueForStringKey(decoded, QStringLiteral("args"));
    out = FlutterMethodCall(method->stringValue,
                            args ? *args : FlutterValue::nullValue());
    return true;
}

QByteArray FlutterJSONMethodCodec::encodeSuccess(const FlutterValue& result) {
    QVector<FlutterValue> values;
    values.append(FlutterValue::int32(kEnvelopeSuccess));
    values.append(result);
    return encodeEnvelope(values);
}

QByteArray FlutterJSONMethodCodec::encodeSuccessVoid() {
    return encodeSuccess(FlutterValue::nullValue());
}

QByteArray FlutterJSONMethodCodec::encodeSuccessNumber(double value) {
    return encodeSuccess(FlutterValue::float64(value));
}

QByteArray FlutterJSONMethodCodec::encodeSuccessSize(int width, int height) {
    QVector<FlutterValue> size;
    size.append(FlutterValue::float64(static_cast<double>(width)));
    size.append(FlutterValue::float64(static_cast<double>(height)));
    return encodeSuccess(FlutterValue::list(std::move(size)));
}

QByteArray FlutterJSONMethodCodec::encodeError(const QString& code, const QString& message) {
    return encodeError(code, message, FlutterValue::nullValue());
}

QByteArray FlutterJSONMethodCodec::encodeError(const QString& code, const QString& message,
                                               const FlutterValue& details) {
    QVector<FlutterValue> values;
    values.append(FlutterValue::int32(kEnvelopeError));
    values.append(FlutterValue::string(code));
    values.append(FlutterValue::string(message));
    values.append(details);
    return encodeEnvelope(values);
}
