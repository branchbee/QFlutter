#pragma once

#include <QByteArray>
#include <QString>

#include <embedder.h>

class FlutterEngineManager;
class PluginLoader;

/// Host side of Dart's platform channels: decodes StandardMethodCodec calls
/// arriving on MethodChannels, routes them to the plugin loaded for the
/// channel (see PluginLoader) and sends the encoded replies back to Dart.
///
/// Channel-agnostic: channel implementations live in plugins
/// (e.g. WindowPlugin for "qflutter/window").
class FlutterPlatformChannel final {
public:
    FlutterPlatformChannel(FlutterEngineManager* engine, PluginLoader* plugins);
    ~FlutterPlatformChannel() = default;

    FlutterPlatformChannel(const FlutterPlatformChannel&) = delete;
    FlutterPlatformChannel& operator=(const FlutterPlatformChannel&) = delete;

    /// Passed as FlutterProjectArgs.platform_message_callback (user_data is
    /// FlutterEngineBaton*).
    static void messageCallback(const FlutterPlatformMessage* message, void* userData);

    void handleMessage(const FlutterPlatformMessage* message);

private:
    void sendResponse(const FlutterPlatformMessage* message, const QByteArray& payload);
    void sendEmptyResponse(const FlutterPlatformMessage* message);

    FlutterEngineManager* m_engine = nullptr;
    PluginLoader* m_plugins = nullptr;
};
