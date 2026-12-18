#include "plugins/SettingsPlugin.h"

#include "FlutterEngineManager.h"
#include "log/log.h"

#include <QGuiApplication>
#include <QLocale>
#include <QStyleHints>

#ifdef Q_OS_WIN
#include <qt_windows.h>
#endif

using namespace QFlutterLog;

namespace {

constexpr int kPollIntervalMs = 1000;

#ifdef Q_OS_WIN

bool readRegistryDword(HKEY root, const wchar_t* subKey, const wchar_t* valueName,
                       DWORD* out) {
    DWORD value = 0;
    DWORD size = sizeof(value);
    const LONG result = RegGetValueW(root, subKey, valueName, RRF_RT_REG_DWORD, nullptr,
                                     &value, &size);
    if (result != ERROR_SUCCESS) return false;
    *out = value;
    return true;
}

bool highContrastEnabled() {
    HIGHCONTRASTW hc{};
    hc.cbSize = sizeof(hc);
    if (!SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof(hc), &hc, 0)) return false;
    return (hc.dwFlags & HCF_HIGHCONTRASTON) != 0;
}

bool preferredDarkMode() {
    if (highContrastEnabled()) {
        // Mirror the Windows embedder: derive brightness from the luminance of
        // the system window color while high contrast is active.
        const COLORREF color = GetSysColor(COLOR_WINDOW);
        const int luminance = (GetRValue(color) * 3 + GetBValue(color) +
                               (GetGValue(color) << 2)) >> 3;
        return luminance < 127;
    }
    DWORD lightTheme = 1;
    if (readRegistryDword(HKEY_CURRENT_USER,
                          L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                          L"AppsUseLightTheme", &lightTheme)) {
        return lightTheme == 0;
    }
    // Older Windows without a light/dark preference defaults to light.
    return false;
}

double textScaleFactor() {
    DWORD scale = 100;
    if (!readRegistryDword(HKEY_CURRENT_USER, L"Software\\Microsoft\\Accessibility",
                           L"TextScaleFactor", &scale) ||
        scale == 0) {
        return 1.0;
    }
    return static_cast<double>(scale) / 100.0;
}

bool alwaysUse24HourFormat() {
    wchar_t buffer[100];
    if (::GetLocaleInfoEx(LOCALE_NAME_USER_DEFAULT, LOCALE_STIMEFORMAT, buffer, 100) == 0) {
        return false;
    }
    return wcsstr(buffer, L"H") != nullptr;
}

#else

double textScaleFactor() {
    return 1.0;
}

bool alwaysUse24HourFormat() {
    return QLocale::system().timeFormat(QLocale::ShortFormat).contains(QLatin1Char('H'));
}

bool preferredDarkMode() {
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
    return QGuiApplication::styleHints()->colorScheme() == Qt::ColorScheme::Dark;
#else
    return false;
#endif
}

#endif

SystemSettingsValues readSystemSettings() {
    SystemSettingsValues values;
    values.textScaleFactor = textScaleFactor();
    values.alwaysUse24HourFormat = alwaysUse24HourFormat();
    values.darkMode = preferredDarkMode();
    return values;
}

}  // namespace

SettingsPlugin::SettingsPlugin(QObject* parent) : QObject(parent) {
    m_pollTimer.setInterval(kPollIntervalMs);
    connect(&m_pollTimer, &QTimer::timeout, this, &SettingsPlugin::pollSettings);
}

SettingsPlugin::~SettingsPlugin() {
    shutdown();
}

QString SettingsPlugin::channel() const {
    return QStringLiteral("flutter/settings");
}

bool SettingsPlugin::initialize(const PluginContext& context) {
    if (!context.engine) {
        logE(kPlatform) << "settings plugin requires the engine manager";
        return false;
    }
    m_engine = context.engine;
    return true;
}

void SettingsPlugin::onEngineStarted() {
    m_engineActive = true;
    m_hasLastSent = false;
    sendSettings(true);
    if (!m_pollTimer.isActive()) m_pollTimer.start();
}

void SettingsPlugin::onEngineStopping() {
    m_pollTimer.stop();
    m_engineActive = false;
    m_hasLastSent = false;
}

void SettingsPlugin::shutdown() {
    m_pollTimer.stop();
    m_engineActive = false;
    m_hasLastSent = false;
    m_engine = nullptr;
}

void SettingsPlugin::pollSettings() {
    sendSettings(false);
}

void SettingsPlugin::sendSettings(bool force) {
    if (!m_engineActive || !m_engine || !m_engine->isRunning()) return;
    const SystemSettingsValues values = readSystemSettings();
    if (!force && m_hasLastSent && values == m_lastSent) return;

    QByteArray payload;
    if (!encodeSystemSettingsMessage(values, payload)) {
        logW(kPlatform) << "failed to encode flutter/settings message";
        return;
    }
    if (!m_engine->sendPlatformMessage("flutter/settings", payload)) {
        logW(kPlatform) << "failed to send flutter/settings message";
        return;
    }
    m_lastSent = values;
    m_hasLastSent = true;
    logI(kPlatform) << "settings -> textScaleFactor" << values.textScaleFactor
                    << "platformBrightness" << (values.darkMode ? "dark" : "light")
                    << "alwaysUse24HourFormat" << values.alwaysUse24HourFormat;
}
