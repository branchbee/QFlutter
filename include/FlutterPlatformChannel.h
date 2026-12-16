#pragma once

#include <QByteArray>
#include <QString>

#include <embedder.h>

#include <map>

class FlutterEngineManager;
class FlutterViewManager;
class QtWindowManager;

/// A decoded StandardMessageCodec scalar value (the subset used by the host).
struct ChannelArg {
    enum class Type { Null, Number, String };
    Type type = Type::Null;
    double number = 0.0;
    QString string;
};

/// Decoded arguments of a platform channel method call: name -> scalar.
using ChannelArgs = std::map<QString, ChannelArg>;

/// Host side of Dart's platform channels: decodes StandardMethodCodec calls
/// arriving on MethodChannels, dispatches them to handlers and sends encoded
/// replies back to Dart. Registers the "qflutter/window" channel; the codec and
/// dispatch layer is reusable for further MethodChannels and EventChannels.
class FlutterPlatformChannel final {
public:
    FlutterPlatformChannel(FlutterEngineManager* engine, FlutterViewManager* views,
                           QtWindowManager* windows);
    ~FlutterPlatformChannel() = default;

    FlutterPlatformChannel(const FlutterPlatformChannel&) = delete;
    FlutterPlatformChannel& operator=(const FlutterPlatformChannel&) = delete;

    /// Passed as FlutterProjectArgs.platform_message_callback (user_data is
    /// FlutterEngineBaton*).
    static void messageCallback(const FlutterPlatformMessage* message, void* userData);

    void handleMessage(const FlutterPlatformMessage* message);

private:
    QByteArray dispatch(const QString& method, const ChannelArgs& args);
    QByteArray handleGetSize(const ChannelArgs& args);
    QByteArray handleSetSize(const ChannelArgs& args);
    QByteArray handleSetMinSize(const ChannelArgs& args);
    QByteArray handleCenter(const ChannelArgs& args);
    QByteArray handleCreateWindow(const ChannelArgs& args);
    QByteArray handleCloseWindow(const ChannelArgs& args);

    void sendResponse(const FlutterPlatformMessage* message, const QByteArray& payload);
    void sendEmptyResponse(const FlutterPlatformMessage* message);

    FlutterEngineManager* m_engine = nullptr;
    FlutterViewManager* m_views = nullptr;
    QtWindowManager* m_windows = nullptr;
};
