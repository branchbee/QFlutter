#include "plugins/CodecTestPlugin.h"

#include "log/log.h"
#include "plugins/JSONMessageCodec.h"
#include "plugins/StandardMessageCodec.h"

#include <QByteArray>

#include <utility>

using namespace QFlutterLog;

namespace {

const char* typeName(FlutterValue::Type type) {
    switch (type) {
    case FlutterValue::Type::Null:
        return "null";
    case FlutterValue::Type::Bool:
        return "bool";
    case FlutterValue::Type::Int32:
        return "int32";
    case FlutterValue::Type::Int64:
        return "int64";
    case FlutterValue::Type::Float64:
        return "float64";
    case FlutterValue::Type::String:
        return "string";
    case FlutterValue::Type::Uint8List:
        return "uint8list";
    case FlutterValue::Type::Int32List:
        return "int32list";
    case FlutterValue::Type::Int64List:
        return "int64list";
    case FlutterValue::Type::Float32List:
        return "float32list";
    case FlutterValue::Type::Float64List:
        return "float64list";
    case FlutterValue::Type::List:
        return "list";
    case FlutterValue::Type::Map:
        return "map";
    }
    return "unknown";
}

}  // namespace

CodecTestPlugin::CodecTestPlugin(QString channel, Codec codec)
    : m_channel(std::move(channel)), m_codec(codec) {}

QByteArray CodecTestPlugin::handleMessage(const uint8_t* data, size_t length) {
    FlutterValue value;
    bool decoded = false;
    if (m_codec == Codec::Standard) {
        decoded = StandardMessageCodec::decodeMessage(data, length, value);
    } else {
        decoded = JSONMessageCodec::decodeMessage(data, length, value);
    }
    if (!decoded) {
        logW(kPlatform) << "codec test:" << m_channel << "failed to decode message of"
                        << (data ? length : 0) << "bytes";
        return QByteArray();
    }

    QByteArray reply;
    bool encoded = false;
    if (m_codec == Codec::Standard) {
        reply = StandardMessageCodec::encodeMessage(value);
        encoded = true;
    } else {
        encoded = JSONMessageCodec::encodeMessage(value, reply);
    }
    if (!encoded) {
        logW(kPlatform) << "codec test:" << m_channel << "failed to encode"
                        << typeName(value.type);
        return QByteArray();
    }
    logD(kPlatform) << "codec test:" << m_channel << "echo" << typeName(value.type) << length
                    << "->" << (reply.isNull() ? 0 : reply.size()) << "bytes";
    return reply;
}
