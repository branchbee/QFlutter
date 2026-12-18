#pragma once

#include <QByteArray>

/// System settings pushed to Flutter on the "flutter/settings" channel.
///
/// The engine intercepts messages on "flutter/settings" and feeds the raw JSON
/// payload to Dart's PlatformDispatcher (see Engine::HandleSettingsPlatformMessage
/// and PlatformDispatcher._updateUserSettingsData), so the payload is a plain
/// JSON object with at least:
///   - "textScaleFactor": number
///   - "alwaysUse24HourFormat": bool
///   - "platformBrightness": "light" | "dark"
struct SystemSettingsValues {
    double textScaleFactor = 1.0;
    bool alwaysUse24HourFormat = false;
    bool darkMode = false;

    bool operator==(const SystemSettingsValues& other) const;
    bool operator!=(const SystemSettingsValues& other) const { return !(*this == other); }
};

/// Encodes |values| as the JSON object Dart expects on "flutter/settings".
/// Returns false when the values cannot be encoded (e.g. a non-finite or
/// non-positive text scale factor).
bool encodeSystemSettingsMessage(const SystemSettingsValues& values, QByteArray& out);
