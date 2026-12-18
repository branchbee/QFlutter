#pragma once

#include "plugins/FlutterMethodCodec.h"

#include <QByteArray>
#include <QString>

class FlutterEngineManager;
class FlutterViewManager;
class QtWindowManager;
class TextureManager;

/// Core services exposed by the host to the plugins it loads. Pointers are
/// owned by QFlutterApplication and stay valid for the plugin's lifetime.
struct PluginContext {
    FlutterEngineManager* engine = nullptr;
    FlutterViewManager* views = nullptr;
    QtWindowManager* windows = nullptr;
    TextureManager* textures = nullptr;
};

/// Base class of a host-side platform plugin: one MethodChannel handler per
/// plugin (e.g. WindowPlugin serves "qflutter/window").
///
/// Lifecycle: constructed -> PluginLoader::load() -> initialize(context) ->
/// handleMessage() for each incoming platform message -> shutdown() before
/// destruction.
///
/// By default handleMessage() decodes the payload with StandardMethodCodec and
/// forwards it to handleMethodCall(); plugins that use another codec (for
/// example JSONMethodCodec on "flutter/textinput") override handleMessage().
class FlutterPlugin {
public:
    virtual ~FlutterPlugin() = default;

    FlutterPlugin(const FlutterPlugin&) = delete;
    FlutterPlugin& operator=(const FlutterPlugin&) = delete;

    /// Name of the MethodChannel this plugin serves, e.g. "qflutter/window".
    virtual QString channel() const = 0;

    /// Called once by the loader with the host services. Returning false
    /// aborts loading and the plugin is discarded.
    virtual bool initialize(const PluginContext& context) {
        (void)context;
        return true;
    }

    /// Called on the platform (GUI) thread once the Flutter engine is running
    /// and the implicit view is ready. Plugins that push state to Dart (for
    /// example flutter/lifecycle and flutter/settings) send their initial
    /// state here; the engine caches messages received before the Dart isolate
    /// is running and flushes them on startup.
    virtual void onEngineStarted() {}

    /// Called on the platform (GUI) thread before the engine is stopped, while
    /// it is still running. Plugins should stop timers and pending pushes here.
    virtual void onEngineStopping() {}

    /// Handles a raw platform message payload and returns the encoded reply
    /// envelope for the plugin's channel codec. The default implementation
    /// decodes StandardMethodCodec and calls handleMethodCall().
    virtual QByteArray handleMessage(const uint8_t* data, size_t length);

    /// Handles a decoded StandardMethodCodec call and returns the encoded reply
    /// envelope (see FlutterMethodCodec).
    virtual QByteArray handleMethodCall(const FlutterMethodCall& call);

    /// Called when the loader unloads the plugin; release host references.
    virtual void shutdown() {}

protected:
    FlutterPlugin() = default;
};
