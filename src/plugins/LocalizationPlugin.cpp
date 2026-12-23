#include "plugins/LocalizationPlugin.h"

#include "FlutterEngineManager.h"
#include "log/log.h"
#include "plugins/FlutterJSONMethodCodec.h"

#include <QString>
#include <QTimer>

using namespace QFlutterLog;

namespace {
constexpr int kPollIntervalMs = 2000;
}  // namespace

LocalizationPlugin::LocalizationPlugin(QObject* parent) : QObject(parent) {
    connect(&m_pollTimer, &QTimer::timeout, this, &LocalizationPlugin::pollLocale);
    m_pollTimer.setInterval(kPollIntervalMs);
}

LocalizationPlugin::~LocalizationPlugin() = default;

QString LocalizationPlugin::channel() const {
    return QStringLiteral("flutter/localization");
}

bool LocalizationPlugin::initialize(const PluginContext& context) {
    m_engine = context.engine;
    return m_engine != nullptr;
}

void LocalizationPlugin::onEngineStarted() {
    m_engineActive = true;
    pushLocales();
    m_pollTimer.start();
    QString tag = m_last.language;
    if (!m_last.script.isEmpty()) tag += QLatin1Char('-') + m_last.script;
    if (!m_last.country.isEmpty()) tag += QLatin1Char('-') + m_last.country;
    logI(kPlatform) << "localization: pushed UI locale" << tag;
}

void LocalizationPlugin::onEngineStopping() {
    m_pollTimer.stop();
    m_engineActive = false;
}

void LocalizationPlugin::shutdown() {
    m_pollTimer.stop();
    m_engineActive = false;
}

void LocalizationPlugin::pushLocales() {
    if (!m_engine || !m_engineActive) return;

    const locale_resolver::Locale cur = locale_resolver::currentLocale();
    QByteArray lang =
        (cur.language.isEmpty() ? QStringLiteral("en") : cur.language).toUtf8();
    QByteArray script = cur.script.toUtf8();
    QByteArray country = cur.country.toUtf8();

    FlutterLocale locale{};
    locale.struct_size = sizeof(FlutterLocale);
    locale.language_code = lang.constData();
    locale.script_code = script.isEmpty() ? nullptr : script.constData();
    locale.country_code = country.isEmpty() ? nullptr : country.constData();
    locale.variant_code = nullptr;

    const FlutterLocale* locales[] = {&locale};
    if (m_engine->updateLocales(locales, 1)) {
        m_last = cur;
        m_hasLast = true;
    } else {
        logW(kPlatform) << "localization: FlutterEngineUpdateLocales failed";
    }
}

void LocalizationPlugin::pollLocale() {
    const locale_resolver::Locale cur = locale_resolver::currentLocale();
    if (m_hasLast && cur == m_last) return;
    pushLocales();
}

QByteArray LocalizationPlugin::handleMessage(const uint8_t* data, size_t length) {
    FlutterMethodCall call;
    if (!FlutterJSONMethodCodec::decodeMethodCall(data, length, call)) {
        return FlutterJSONMethodCodec::encodeError(
            QStringLiteral("BAD_ARGS"), QStringLiteral("Malformed localization method call."));
    }

    const QString& method = call.method();
    if (method == QLatin1String("Localization.getStringResource")) {
        // No native string resources on this host; the framework uses its Dart
        // delegates (MaterialLocalizations / CupertinoLocalizations) instead.
        return FlutterJSONMethodCodec::encodeSuccess(FlutterValue::nullValue());
    }
    if (method == QLatin1String("Localization.isResourceResolutionEnabled")) {
        return FlutterJSONMethodCodec::encodeSuccess(FlutterValue::boolean(false));
    }

    logD(kPlatform) << "localization: unknown method" << method;
    return FlutterJSONMethodCodec::encodeError(
        QStringLiteral("NOT_IMPLEMENTED"),
        QStringLiteral("No implementation for method '%1'.").arg(method));
}
