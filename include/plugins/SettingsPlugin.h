#pragma once

#include "plugins/FlutterPlugin.h"
#include "plugins/SystemSettings.h"

#include <QObject>
#include <QTimer>

class FlutterEngineManager;

/// Host side of Flutter's "flutter/settings" channel (JSONMessageCodec).
///
/// The engine intercepts "flutter/settings" messages and forwards the raw JSON
/// payload to Dart's PlatformDispatcher, so the plugin sends the settings
/// object directly (see SystemSettings.h). It mirrors the Windows embedder's
/// SettingsPlugin: reads the Windows light/dark preference (or high-contrast
/// window luminance), the accessibility text scale factor and the 24-hour
/// clock preference, sends them when the engine starts and re-sends them when
/// any value changes (polled once per second).
class SettingsPlugin final : public QObject, public FlutterPlugin {
    Q_OBJECT
public:
    explicit SettingsPlugin(QObject* parent = nullptr);
    ~SettingsPlugin() override;

    QString channel() const override;
    bool initialize(const PluginContext& context) override;
    void onEngineStarted() override;
    void onEngineStopping() override;
    void shutdown() override;

private:
    void sendSettings(bool force);
    void pollSettings();

    FlutterEngineManager* m_engine = nullptr;
    QTimer m_pollTimer;
    bool m_engineActive = false;
    bool m_hasLastSent = false;
    SystemSettingsValues m_lastSent;
};
