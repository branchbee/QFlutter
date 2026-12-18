#include "plugins/AppLifecycle.h"
#include "plugins/JSONMessageCodec.h"
#include "plugins/SystemSettings.h"

#include <QByteArray>
#include <QString>

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>

namespace {

int g_checks = 0;
int g_failures = 0;

#define CHECK(condition)                                                             \
    do {                                                                             \
        ++g_checks;                                                                  \
        if (!(condition)) {                                                          \
            ++g_failures;                                                            \
            std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition); \
        }                                                                            \
    } while (false)

const FlutterValue* mapStringKey(const FlutterValue& map, const QString& key) {
    if (map.type != FlutterValue::Type::Map) return nullptr;
    for (const auto& entry : map.mapValue) {
        if (entry.first.type == FlutterValue::Type::String &&
            entry.first.stringValue == key) {
            return &entry.second;
        }
    }
    return nullptr;
}

void testLifecycleStateNames() {
    CHECK(std::strcmp(appLifecycleStateName(AppLifecycleState::Detached),
                      "AppLifecycleState.detached") == 0);
    CHECK(std::strcmp(appLifecycleStateName(AppLifecycleState::Resumed),
                      "AppLifecycleState.resumed") == 0);
    CHECK(std::strcmp(appLifecycleStateName(AppLifecycleState::Inactive),
                      "AppLifecycleState.inactive") == 0);
    CHECK(std::strcmp(appLifecycleStateName(AppLifecycleState::Hidden),
                      "AppLifecycleState.hidden") == 0);
    CHECK(std::strcmp(appLifecycleStateName(AppLifecycleState::Paused),
                      "AppLifecycleState.paused") == 0);
}

void testLifecycleTrackerBasics() {
    AppLifecycleTracker tracker;
    CHECK(tracker.state() == AppLifecycleState::Hidden);
    CHECK(tracker.visibleWindowCount() == 0);
    CHECK(tracker.focusedWindowCount() == 0);

    // A single visible and focused window means the app is resumed.
    tracker.setWindowVisible(1, true);
    CHECK(tracker.state() == AppLifecycleState::Inactive);
    tracker.setWindowFocused(1, true);
    CHECK(tracker.state() == AppLifecycleState::Resumed);
    CHECK(tracker.visibleWindowCount() == 1);
    CHECK(tracker.focusedWindowCount() == 1);

    // Losing focus while still visible means inactive.
    tracker.setWindowFocused(1, false);
    CHECK(tracker.state() == AppLifecycleState::Inactive);

    // Hiding removes the window from both sets.
    tracker.setWindowFocused(1, true);
    tracker.setWindowVisible(1, false);
    CHECK(tracker.visibleWindowCount() == 0);
    CHECK(tracker.focusedWindowCount() == 0);
    CHECK(tracker.state() == AppLifecycleState::Hidden);
}

void testLifecycleTrackerMultipleWindows() {
    AppLifecycleTracker tracker;
    // Window 1 shown and focused, window 2 shown unfocused.
    tracker.setWindowVisible(1, true);
    tracker.setWindowFocused(1, true);
    tracker.setWindowVisible(2, true);
    CHECK(tracker.state() == AppLifecycleState::Resumed);

    // Moving focus between the app's own windows stays resumed.
    tracker.setWindowFocused(2, true);
    tracker.setWindowFocused(1, false);
    CHECK(tracker.state() == AppLifecycleState::Resumed);
    CHECK(tracker.visibleWindowCount() == 2);
    CHECK(tracker.focusedWindowCount() == 1);

    // Hiding the focused window leaves the other visible window -> inactive.
    tracker.setWindowVisible(2, false);
    CHECK(tracker.visibleWindowCount() == 1);
    CHECK(tracker.focusedWindowCount() == 0);
    CHECK(tracker.state() == AppLifecycleState::Inactive);

    // Focusing a hidden window is ignored.
    tracker.setWindowFocused(2, true);
    CHECK(tracker.focusedWindowCount() == 0);
    CHECK(tracker.state() == AppLifecycleState::Inactive);

    // Focusing the remaining visible window resumes.
    tracker.setWindowFocused(1, true);
    CHECK(tracker.state() == AppLifecycleState::Resumed);

    // Removing the focused window drops focus too.
    tracker.removeWindow(1);
    CHECK(tracker.state() == AppLifecycleState::Hidden);
    CHECK(tracker.visibleWindowCount() == 0);
    CHECK(tracker.focusedWindowCount() == 0);

    // clear() resets everything.
    tracker.setWindowVisible(3, true);
    tracker.setWindowFocused(3, true);
    tracker.clear();
    CHECK(tracker.state() == AppLifecycleState::Hidden);
    CHECK(tracker.visibleWindowCount() == 0);
    CHECK(tracker.focusedWindowCount() == 0);
}

void testSettingsEncoding() {
    SystemSettingsValues values;
    values.textScaleFactor = 1.0;
    values.alwaysUse24HourFormat = false;
    values.darkMode = false;

    QByteArray payload;
    CHECK(encodeSystemSettingsMessage(values, payload));
    CHECK(payload == QByteArray("{\"alwaysUse24HourFormat\":false,"
                                "\"textScaleFactor\":1.0,"
                                "\"platformBrightness\":\"light\"}"));

    values.textScaleFactor = 1.25;
    values.alwaysUse24HourFormat = true;
    values.darkMode = true;
    CHECK(encodeSystemSettingsMessage(values, payload));

    FlutterValue decoded;
    CHECK(JSONMessageCodec::decodeMessage(
        reinterpret_cast<const uint8_t*>(payload.constData()),
        static_cast<size_t>(payload.size()), decoded));
    CHECK(decoded.type == FlutterValue::Type::Map);
    const FlutterValue* textScale = mapStringKey(decoded, QStringLiteral("textScaleFactor"));
    CHECK(textScale && textScale->type == FlutterValue::Type::Float64);
    CHECK(textScale && std::fabs(textScale->doubleValue - 1.25) < 1e-12);
    const FlutterValue* use24 = mapStringKey(decoded, QStringLiteral("alwaysUse24HourFormat"));
    CHECK(use24 && use24->type == FlutterValue::Type::Bool && use24->boolValue);
    const FlutterValue* brightness = mapStringKey(decoded, QStringLiteral("platformBrightness"));
    CHECK(brightness && brightness->type == FlutterValue::Type::String &&
          brightness->stringValue == QStringLiteral("dark"));

    // Invalid values are rejected.
    SystemSettingsValues invalid;
    invalid.textScaleFactor = 0.0;
    CHECK(!encodeSystemSettingsMessage(invalid, payload));
    invalid.textScaleFactor = -1.0;
    CHECK(!encodeSystemSettingsMessage(invalid, payload));
    invalid.textScaleFactor = NAN;
    CHECK(!encodeSystemSettingsMessage(invalid, payload));

    // Equality compares all fields.
    SystemSettingsValues a;
    SystemSettingsValues b;
    CHECK(a == b);
    b.darkMode = true;
    CHECK(a != b);
    b = a;
    b.alwaysUse24HourFormat = true;
    CHECK(a != b);
    b = a;
    b.textScaleFactor = 1.25;
    CHECK(a != b);
}

}  // namespace

int main() {
    testLifecycleStateNames();
    testLifecycleTrackerBasics();
    testLifecycleTrackerMultipleWindows();
    testSettingsEncoding();

    std::printf("%d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
