#pragma once

#include "plugins/AppLifecycle.h"
#include "plugins/FlutterPlugin.h"

#include <QObject>
#include <QSet>

class FlutterEngineManager;
class QtWindow;
class QtWindowManager;

/// Host side of Flutter's "flutter/lifecycle" channel (StringCodec).
///
/// Flutter's Windows embedder sends the application lifecycle state as a raw
/// UTF-8 string ("AppLifecycleState.resumed" / ".inactive" / ".hidden") on
/// "flutter/lifecycle". This plugin mirrors that behavior with Qt windows: it
/// watches every QtWindow created by QtWindowManager, derives the state from
/// which windows are visible (shown and not minimized) and focused, and pushes
/// changes on the next event-loop turn so rapid focus changes between this
/// app's windows do not produce a transient inactive state.
class LifecyclePlugin final : public QObject, public FlutterPlugin {
    Q_OBJECT
public:
    explicit LifecyclePlugin(QObject* parent = nullptr);
    ~LifecyclePlugin() override;

    QString channel() const override;
    bool initialize(const PluginContext& context) override;
    void onEngineStarted() override;
    void onEngineStopping() override;
    void shutdown() override;

private:
    void attachWindow(QtWindow* window);
    void refreshWindowState(QtWindow* window);
    void syncWindow(QtWindow* window);
    void removeWindow(quintptr key);
    void scheduleStateUpdate();
    void updateState();
    void sendState(AppLifecycleState state);

    FlutterEngineManager* m_engine = nullptr;
    QtWindowManager* m_windows = nullptr;
    AppLifecycleTracker m_tracker;
    QSet<QtWindow*> m_attachedWindows;
    AppLifecycleState m_lastSentState = AppLifecycleState::Detached;
    bool m_engineActive = false;
    bool m_updateScheduled = false;
};
