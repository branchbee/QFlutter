#include "plugins/PluginLoader.h"

#include "log/log.h"
#include "plugins/AudioPlugin.h"
#include "plugins/ClipboardPlugin.h"
#include "plugins/CodecTestPlugin.h"
#include "plugins/LifecyclePlugin.h"
#include "plugins/LocalizationPlugin.h"
#include "plugins/MouseCursorPlugin.h"
#include "plugins/SettingsPlugin.h"
#include "plugins/TextInputPlugin.h"
#include "plugins/TexturePlugin.h"
#include "plugins/VideoPlugin.h"
#include "plugins/WebTexturePlugin.h"
#include "plugins/WindowPlugin.h"

#include <utility>

using namespace QFlutterLog;

PluginLoader::~PluginLoader() {
    unloadAll();
}

void PluginLoader::setContext(const PluginContext& context) {
    m_context = context;
}

int PluginLoader::loadBuiltins() {
    int loaded = 0;
    // Each built-in plugin is registered here; add new channels by appending
    // another load(std::make_unique<...>()) call.
    if (load(std::make_unique<WindowPlugin>())) ++loaded;
    if (load(std::make_unique<TextInputPlugin>())) ++loaded;
    if (load(std::make_unique<MouseCursorPlugin>())) ++loaded;
    if (load(std::make_unique<LifecyclePlugin>())) ++loaded;
    if (load(std::make_unique<SettingsPlugin>())) ++loaded;
    if (load(std::make_unique<LocalizationPlugin>())) ++loaded;
    if (load(std::make_unique<TexturePlugin>())) ++loaded;
    if (load(std::make_unique<WebTexturePlugin>())) ++loaded;
    if (load(std::make_unique<AudioPlugin>())) ++loaded;
    if (load(std::make_unique<VideoPlugin>())) ++loaded;
    if (load(std::make_unique<ClipboardPlugin>())) ++loaded;
    if (load(std::make_unique<CodecTestPlugin>(QStringLiteral("qflutter/codec/standard"),
                                               CodecTestPlugin::Codec::Standard))) {
        ++loaded;
    }
    if (load(std::make_unique<CodecTestPlugin>(QStringLiteral("qflutter/codec/json"),
                                               CodecTestPlugin::Codec::Json))) {
        ++loaded;
    }

    if (loaded > 0) {
        logI(kPlatform) << "loaded" << loaded << "plugin(s):" << channels().join(QStringLiteral(", "));
    } else {
        logW(kPlatform) << "no built-in plugins loaded";
    }
    return loaded;
}

bool PluginLoader::load(std::unique_ptr<FlutterPlugin> plugin) {
    if (!plugin) return false;

    const QString channel = plugin->channel();
    if (channel.isEmpty()) {
        logW(kPlatform) << "plugin has an empty channel name; skipped";
        return false;
    }
    if (pluginForChannel(channel)) {
        logW(kPlatform) << "duplicate plugin channel" << channel << "; skipped";
        return false;
    }
    if (!plugin->initialize(m_context)) {
        logE(kPlatform) << "plugin" << channel << "failed to initialize; skipped";
        plugin->shutdown();
        return false;
    }

    logD(kPlatform) << "plugin loaded:" << channel;
    m_plugins.push_back(std::move(plugin));
    return true;
}

FlutterPlugin* PluginLoader::pluginForChannel(const QString& channel) const {
    for (const auto& plugin : m_plugins) {
        if (plugin->channel() == channel) return plugin.get();
    }
    return nullptr;
}

QStringList PluginLoader::channels() const {
    QStringList names;
    for (const auto& plugin : m_plugins) names.append(plugin->channel());
    return names;
}

void PluginLoader::notifyEngineStarted() {
    for (const auto& plugin : m_plugins) {
        if (plugin) plugin->onEngineStarted();
    }
}

void PluginLoader::notifyEngineStopping() {
    for (const auto& plugin : m_plugins) {
        if (plugin) plugin->onEngineStopping();
    }
}

void PluginLoader::unloadAll() {
    for (auto it = m_plugins.rbegin(); it != m_plugins.rend(); ++it) {
        if (*it) {
            logD(kPlatform) << "unloading plugin:" << (*it)->channel();
            (*it)->shutdown();
        }
    }
    m_plugins.clear();
}
