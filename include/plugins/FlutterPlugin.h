#pragma once

#include "plugins/FlutterMethodCodec.h"

#include <QByteArray>
#include <QString>

class FlutterEngineManager;
class FlutterViewManager;
class QtWindowManager;

/// Core services exposed by the host to the plugins it loads. Pointers are
/// owned by QFlutterApplication and stay valid for the plugin's lifetime.
struct PluginContext {
    FlutterEngineManager* engine = nullptr;
    FlutterViewManager* views = nullptr;
    QtWindowManager* windows = nullptr;
};

/// Base class of a host-side platform plugin: one MethodChannel handler per
/// plugin (e.g. WindowPlugin serves "qflutter/window").
///
/// Lifecycle: constructed -> PluginLoader::load() -> initialize(context) ->
/// handleMethodCall() for each invocation -> shutdown() before destruction.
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

    /// Handles a decoded call and returns the encoded StandardMethodCodec
    /// reply envelope (see FlutterMethodCodec).
    virtual QByteArray handleMethodCall(const FlutterMethodCall& call) = 0;

    /// Called when the loader unloads the plugin; release host references.
    virtual void shutdown() {}

protected:
    FlutterPlugin() = default;
};
