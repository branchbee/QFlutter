#include "plugins/LifecyclePlugin.h"

#include "FlutterEngineManager.h"
#include "QtWindow.h"
#include "QtWindowManager.h"
#include "log/log.h"

#include <QTimer>
#include <QWindow>

using namespace QFlutterLog;

namespace {

quintptr windowKey(const QtWindow* window) {
    return reinterpret_cast<quintptr>(window);
}

bool isWindowShown(const QtWindow* window) {
    if (!window || !window->isVisible()) return false;
    // Minimized windows count as hidden, matching the Windows embedder
    // (WM_SIZE SIZE_MINIMIZED -> kHide).
    return !(window->windowState() & Qt::WindowMinimized);
}

}  // namespace

LifecyclePlugin::LifecyclePlugin(QObject* parent) : QObject(parent) {}

LifecyclePlugin::~LifecyclePlugin() {
    shutdown();
}

QString LifecyclePlugin::channel() const {
    return QStringLiteral("flutter/lifecycle");
}

bool LifecyclePlugin::initialize(const PluginContext& context) {
    if (!context.engine || !context.windows) {
        logE(kPlatform) << "lifecycle plugin requires engine and window managers";
        return false;
    }
    m_engine = context.engine;
    m_windows = context.windows;
    connect(m_windows, &QtWindowManager::windowCreated, this,
            [this](QtWindow* window) { attachWindow(window); });
    for (QtWindow* window : m_windows->windows()) attachWindow(window);
    return true;
}

void LifecyclePlugin::attachWindow(QtWindow* window) {
    if (!window || m_attachedWindows.contains(window)) return;
    m_attachedWindows.insert(window);
    connect(window, &QWindow::activeChanged, this, [this, window] { syncWindow(window); });
    connect(window, &QWindow::visibleChanged, this, [this, window] { syncWindow(window); });
    connect(window, &QWindow::windowStateChanged, this,
            [this, window] { syncWindow(window); });
    connect(window, &QObject::destroyed, this, [this, window] {
        const quintptr key = windowKey(window);
        m_attachedWindows.remove(window);
        removeWindow(key);
    });
    syncWindow(window);
}

void LifecyclePlugin::refreshWindowState(QtWindow* window) {
    if (!window) return;
    const quintptr key = windowKey(window);
    const bool visible = isWindowShown(window);
    m_tracker.setWindowVisible(key, visible);
    m_tracker.setWindowFocused(key, visible && window->isActive());
}

void LifecyclePlugin::syncWindow(QtWindow* window) {
    refreshWindowState(window);
    scheduleStateUpdate();
}

void LifecyclePlugin::removeWindow(quintptr key) {
    m_tracker.removeWindow(key);
    scheduleStateUpdate();
}

void LifecyclePlugin::scheduleStateUpdate() {
    if (m_updateScheduled) return;
    m_updateScheduled = true;
    QTimer::singleShot(0, this, [this] {
        m_updateScheduled = false;
        updateState();
    });
}

void LifecyclePlugin::updateState() {
    if (!m_engineActive || !m_engine) return;
    const AppLifecycleState state = m_tracker.state();
    if (state == m_lastSentState) return;
    sendState(state);
}

void LifecyclePlugin::sendState(AppLifecycleState state) {
    if (!m_engine || !m_engine->isRunning()) return;
    const char* name = appLifecycleStateName(state);
    if (!m_engine->sendPlatformMessage("flutter/lifecycle", QByteArray(name))) {
        logW(kPlatform) << "failed to send lifecycle state" << name;
        return;
    }
    m_lastSentState = state;
    logI(kPlatform) << "lifecycle ->" << name << "(visible windows"
                    << m_tracker.visibleWindowCount() << ", focused windows"
                    << m_tracker.focusedWindowCount() << ")";
}

void LifecyclePlugin::onEngineStarted() {
    // Resync every window in case events happened while the engine was down,
    // then push the initial state even if it equals the previous run's state.
    for (QtWindow* window : m_attachedWindows) refreshWindowState(window);
    m_engineActive = true;
    m_lastSentState = AppLifecycleState::Detached;
    updateState();
}

void LifecyclePlugin::onEngineStopping() {
    m_engineActive = false;
    m_lastSentState = AppLifecycleState::Detached;
}

void LifecyclePlugin::shutdown() {
    m_engineActive = false;
    if (m_windows) disconnect(m_windows, nullptr, this, nullptr);
    for (QtWindow* window : m_attachedWindows) {
        if (window) disconnect(window, nullptr, this, nullptr);
    }
    m_attachedWindows.clear();
    m_tracker.clear();
    m_windows = nullptr;
    m_engine = nullptr;
    m_lastSentState = AppLifecycleState::Detached;
}
