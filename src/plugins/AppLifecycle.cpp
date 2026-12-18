#include "plugins/AppLifecycle.h"

const char* appLifecycleStateName(AppLifecycleState state) {
    switch (state) {
        case AppLifecycleState::Detached:
            return "AppLifecycleState.detached";
        case AppLifecycleState::Resumed:
            return "AppLifecycleState.resumed";
        case AppLifecycleState::Inactive:
            return "AppLifecycleState.inactive";
        case AppLifecycleState::Hidden:
            return "AppLifecycleState.hidden";
        case AppLifecycleState::Paused:
            return "AppLifecycleState.paused";
    }
    return "AppLifecycleState.detached";
}

void AppLifecycleTracker::setWindowVisible(quintptr window, bool visible) {
    if (visible) {
        m_visible.insert(window);
    } else {
        m_visible.remove(window);
        m_focused.remove(window);
    }
}

void AppLifecycleTracker::setWindowFocused(quintptr window, bool focused) {
    if (!focused) {
        m_focused.remove(window);
        return;
    }
    if (m_visible.contains(window)) m_focused.insert(window);
}

void AppLifecycleTracker::removeWindow(quintptr window) {
    m_visible.remove(window);
    m_focused.remove(window);
}

void AppLifecycleTracker::clear() {
    m_visible.clear();
    m_focused.clear();
}

AppLifecycleState AppLifecycleTracker::state() const {
    if (m_visible.isEmpty()) return AppLifecycleState::Hidden;
    if (m_focused.isEmpty()) return AppLifecycleState::Inactive;
    return AppLifecycleState::Resumed;
}
