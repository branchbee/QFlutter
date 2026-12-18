#include "FlutterPlatformChannel.h"

#include "FlutterEngineManager.h"
#include "log/log.h"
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

    // Each plugin owns the codec of its channel (StandardMethodCodec by
    // default, JSONMethodCodec for flutter/textinput).
    sendResponse(message, plugin->handleMessage(message->message, message->message_size));
}

void FlutterPlatformChannel::sendResponse(const FlutterPlatformMessage* message,
                                          const QByteArray& payload) {
    if (!m_engine || !message || !message->response_handle) return;
    if (payload.isNull()) {
        // A null QByteArray encodes a null platform message (Dart receives
        // null instead of an empty byte buffer). Codecs such as
        // JSONMessageCodec use this for a null reply.
        m_engine->sendPlatformMessageResponse(message->response_handle, nullptr, 0);
        return;
    }
    m_engine->sendPlatformMessageResponse(
        message->response_handle,
        reinterpret_cast<const uint8_t*>(payload.constData()),
        static_cast<size_t>(payload.size()));
}

void FlutterPlatformChannel::sendEmptyResponse(const FlutterPlatformMessage* message) {
    if (!m_engine || !message || !message->response_handle) return;
    m_engine->sendPlatformMessageResponse(message->response_handle, nullptr, 0);
}
