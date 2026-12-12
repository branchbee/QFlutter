#include "FlutterPlatformChannel.h"

#include "FlutterEngineManager.h"
#include "log/log.h"
#include "plugins/FlutterMethodCodec.h"
#include "plugins/FlutterPlugin.h"
#include "plugins/PluginLoader.h"

using namespace QFlutterLog;

FlutterPlatformChannel::FlutterPlatformChannel(FlutterEngineManager* engine,
                                               PluginLoader* plugins)
    : m_engine(engine), m_plugins(plugins) {}

void FlutterPlatformChannel::messageCallback(const FlutterPlatformMessage* message,
                                             void* userData) {
    auto* engineBaton = static_cast<FlutterEngineBaton*>(userData);
    FlutterPlatformChannel* self = engineBaton ? engineBaton->platformChannel : nullptr;
    if (self) self->handleMessage(message);
}

// Platform message callback for Dart MethodChannels. The Embedder invokes this
// on the thread that called FlutterEngineRun (the GUI thread here), so the
// plugins can create, resize and close QWindows directly.
void FlutterPlatformChannel::handleMessage(const FlutterPlatformMessage* message) {
    if (!message || !message->channel) return;

    const QString channel = QString::fromUtf8(message->channel);
    FlutterPlugin* plugin = m_plugins ? m_plugins->pluginForChannel(channel) : nullptr;
    if (!plugin) {
        // Unhandled channels (flutter/platform, flutter/keyboard, ...) are
        // answered with an empty reply so Dart sees a missing plugin rather
        // than a malformed envelope.
        logD(kPlatform) << "unhandled platform channel" << channel;
        sendEmptyResponse(message);
        return;
    }

    FlutterMethodCall call;
    if (!FlutterMethodCodec::decodeMethodCall(message->message, message->message_size, call)) {
        logW(kPlatform) << "malformed method call on" << channel;
        sendResponse(message,
                     FlutterMethodCodec::encodeError(QStringLiteral("BAD_ARGS"),
                                                     QStringLiteral("Malformed arguments.")));
        return;
    }

    sendResponse(message, plugin->handleMethodCall(call));
}

void FlutterPlatformChannel::sendResponse(const FlutterPlatformMessage* message,
                                          const QByteArray& payload) {
    if (!m_engine || !message || !message->response_handle) return;
    m_engine->sendPlatformMessageResponse(
        message->response_handle,
        reinterpret_cast<const uint8_t*>(payload.constData()),
        static_cast<size_t>(payload.size()));
}

void FlutterPlatformChannel::sendEmptyResponse(const FlutterPlatformMessage* message) {
    if (!m_engine || !message || !message->response_handle) return;
    m_engine->sendPlatformMessageResponse(message->response_handle, nullptr, 0);
}
