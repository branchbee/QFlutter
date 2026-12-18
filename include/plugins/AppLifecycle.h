#pragma once

#include <QSet>
#include <QtGlobal>

/// Application lifecycle states used by Flutter's "flutter/lifecycle" channel.
/// Wire values are the string forms of Dart's AppLifecycleState enum.
enum class AppLifecycleState {
    Detached,
    Resumed,
    Inactive,
    Hidden,
    Paused,
};

/// Returns the string Dart's AppLifecycleState parser expects, e.g.
/// "AppLifecycleState.resumed".
const char* appLifecycleStateName(AppLifecycleState state);

/// Tracks which top-level windows of this process are visible and focused and
/// derives the Flutter application lifecycle state from them, mirroring the
/// Windows embedder's WindowsLifecycleManager:
///
///   - no visible window      -> hidden
///   - visible, none focused  -> inactive
///   - at least one focused   -> resumed
///
/// Windows are identified by an opaque key (the QtWindow pointer cast to
/// quintptr). This is pure Qt Core logic so it can be unit-tested without a
/// GUI or engine.
class AppLifecycleTracker final {
public:
    /// Marks |window| visible or hidden. Hiding a window also clears its focus,
    /// matching the embedder's kHide handling.
    void setWindowVisible(quintptr window, bool visible);
    /// Marks |window| focused or unfocused. Only visible windows can be
    /// focused; focusing a hidden window is ignored.
    void setWindowFocused(quintptr window, bool focused);
    /// Removes |window| from both the visible and focused sets.
    void removeWindow(quintptr window);
    void clear();

    /// Current application lifecycle state derived from the tracked windows.
    AppLifecycleState state() const;

    int visibleWindowCount() const { return static_cast<int>(m_visible.size()); }
    int focusedWindowCount() const { return static_cast<int>(m_focused.size()); }

private:
    QSet<quintptr> m_visible;
    QSet<quintptr> m_focused;
};
