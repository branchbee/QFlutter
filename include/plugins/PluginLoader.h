#pragma once

#include "plugins/FlutterPlugin.h"

#include <QString>
#include <QStringList>

#include <memory>
#include <vector>

/// Loads and owns the host's platform plugins.
///
/// Built-in plugins are created by loadBuiltins() and receive the host
/// services through initialize(). Plugins are indexed by the MethodChannel
/// name they serve, so FlutterPlatformChannel only decodes/encodes and routes
/// calls without knowing about any specific channel.
class PluginLoader final {
public:
    PluginLoader() = default;
    ~PluginLoader();

    PluginLoader(const PluginLoader&) = delete;
    PluginLoader& operator=(const PluginLoader&) = delete;

    /// Sets the host services handed to plugins on initialize().
    void setContext(const PluginContext& context);

    /// Loads the plugins built into QFlutter (window, IME, mouse cursor,
    /// lifecycle, settings, texture and codec test channels). Returns the
    /// number of plugins loaded successfully.
    int loadBuiltins();

    /// Adds a plugin instance and initializes it. Takes ownership on success,
    /// and destroys the instance on failure (null, empty/duplicate channel or
    /// initialize() returning false).
    bool load(std::unique_ptr<FlutterPlugin> plugin);

    /// Returns the plugin serving |channel|, or nullptr if none is loaded.
    FlutterPlugin* pluginForChannel(const QString& channel) const;

    /// Channel names of all loaded plugins, in load order.
    QStringList channels() const;
    int size() const { return static_cast<int>(m_plugins.size()); }

    /// Calls onEngineStarted() on every loaded plugin (engine is running).
    void notifyEngineStarted();
    /// Calls onEngineStopping() on every loaded plugin (before engine stop).
    void notifyEngineStopping();

    /// Calls shutdown() on every plugin and destroys them. Idempotent.
    void unloadAll();

private:
    PluginContext m_context;
    std::vector<std::unique_ptr<FlutterPlugin>> m_plugins;
};
