#include "plugins/FlutterPlugin.h"

#include "log/log.h"

using namespace QFlutterLog;

QByteArray FlutterPlugin::handleMessage(const uint8_t* data, size_t length) {
    FlutterMethodCall call;
    if (!FlutterMethodCodec::decodeMethodCall(data, length, call)) {
        logW(kPlatform) << "malformed method call on" << channel();
        return FlutterMethodCodec::encodeError(QStringLiteral("BAD_ARGS"),
                                               QStringLiteral("Malformed method call."));
    }
    return handleMethodCall(call);
}

QByteArray FlutterPlugin::handleMethodCall(const FlutterMethodCall& call) {
    logW(kPlatform) << "unknown method" << call.method() << "on" << channel();
    return FlutterMethodCodec::encodeError(
        QStringLiteral("NO_SUCH_METHOD"),
        QStringLiteral("No implementation for method '%1'.").arg(call.method()));
}
