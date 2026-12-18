#include "plugins/SystemSettings.h"

#include "plugins/JSONMessageCodec.h"

#include <QPair>
#include <QString>
#include <QVector>

#include <cmath>
#include <utility>

bool SystemSettingsValues::operator==(const SystemSettingsValues& other) const {
    return qFuzzyCompare(1.0 + textScaleFactor, 1.0 + other.textScaleFactor) &&
           alwaysUse24HourFormat == other.alwaysUse24HourFormat &&
           darkMode == other.darkMode;
}

bool encodeSystemSettingsMessage(const SystemSettingsValues& values, QByteArray& out) {
    if (!std::isfinite(values.textScaleFactor) || values.textScaleFactor <= 0.0) {
        return false;
    }
    QVector<QPair<FlutterValue, FlutterValue>> entries;
    entries.append({FlutterValue::string(QStringLiteral("alwaysUse24HourFormat")),
                    FlutterValue::boolean(values.alwaysUse24HourFormat)});
    entries.append({FlutterValue::string(QStringLiteral("textScaleFactor")),
                    FlutterValue::float64(values.textScaleFactor)});
    entries.append({FlutterValue::string(QStringLiteral("platformBrightness")),
                    FlutterValue::string(values.darkMode ? QStringLiteral("dark")
                                                         : QStringLiteral("light"))});
    return JSONMessageCodec::encodeMessage(FlutterValue::map(std::move(entries)), out);
}
