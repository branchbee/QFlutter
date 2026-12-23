#pragma once

#include "plugins/FlutterPlugin.h"
#include "plugins/LocaleResolver.h"

#include <QObject>
#include <QByteArray>
#include <QString>
#include <QTimer>

class FlutterEngineManager;

/// Host side of Flutter localization. Covers the two layers the framework
/// actually relies on:
///
///  1. Engine-level locale reporting. On start it pushes the current OS UI
///     locale through `FlutterEngineUpdateLocales` so `PlatformDispatcher.locales`
///     is populated and `Localizations` / `MaterialApp` resolve the OS language,
///     and re-checks periodically because the UI locale can change at runtime.
///     The engine's `compute_platform_resolved_locale_callback` is provided by
///     locale_resolver (wired into FlutterProjectArgs at startup).
///  2. The optional "flutter/localization" JSON MethodChannel. This SDK version
///     only documents `Localization.getStringResource`; a desktop host ships no
///     native string resources, so it answers that with `null` and reports
///     resource resolution as disabled.
class LocalizationPlugin final : public QObject, public FlutterPlugin {
    Q_OBJECT
public:
    explicit LocalizationPlugin(QObject* parent = nullptr);
    ~LocalizationPlugin() override;

    QString channel() const override;
    bool initialize(const PluginContext& context) override;
    void onEngineStarted() override;
    void onEngineStopping() override;
    void shutdown() override;
    QByteArray handleMessage(const uint8_t* data, size_t length) override;

private:
    void pushLocales();
    void pollLocale();

    FlutterEngineManager* m_engine = nullptr;
    QTimer m_pollTimer;
    bool m_engineActive = false;
    bool m_hasLast = false;
    locale_resolver::Locale m_last;
};
