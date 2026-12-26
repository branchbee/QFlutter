#pragma once

#include "plugins/FlutterPlugin.h"

#include <QObject>
#include <QSet>

class FlutterEngineManager;
class FlutterViewManager;
class QtWindowManager;
class QtWindow;

/// Host side of the "qflutter/window" MethodChannel.
///
/// Basic geometry: getSize, setSize, setMinSize, setMaxSize, center,
/// createWindow, closeWindow. Window-shell capabilities for custom title bars:
/// setAlwaysOnTop, setOpacity, setFrameless, setFullScreen, setResizable,
/// minimize, maximize, restore, toggleMaximize, getWindowState, getPosition,
/// setPosition, getBounds, setBounds, getScreens, startSystemMove,
/// startSystemResize. Title/icon: setTitle, getTitle, setIcon, and
/// requestAttention (flashes the taskbar entry).
///
/// The plugin also pushes "onWindowState" method calls back to Dart whenever a
/// window's state (maximized/minimized/fullscreen/active/visible/geometry)
/// changes, so a self-drawn title bar can stay in sync with OS-driven changes.
/// All sizes/positions are logical pixels.
class WindowPlugin final : public QObject, public FlutterPlugin {
    Q_OBJECT
public:
    WindowPlugin() = default;
    ~WindowPlugin() override;

    QString channel() const override;
    bool initialize(const PluginContext& context) override;
    void onEngineStarted() override;
    void onEngineStopping() override;
    QByteArray handleMethodCall(const FlutterMethodCall& call) override;
    void shutdown() override;

private:
    QByteArray handleGetSize(const FlutterMethodCall& call);
    QByteArray handleSetSize(const FlutterMethodCall& call);
    QByteArray handleSetMinSize(const FlutterMethodCall& call);
    QByteArray handleCenter(const FlutterMethodCall& call);
    QByteArray handleCreateWindow(const FlutterMethodCall& call);
    QByteArray handleCloseWindow(const FlutterMethodCall& call);

    QByteArray handleSetAlwaysOnTop(const FlutterMethodCall& call);
    QByteArray handleSetOpacity(const FlutterMethodCall& call);
    QByteArray handleSetFrameless(const FlutterMethodCall& call);
    QByteArray handleSetFullScreen(const FlutterMethodCall& call);
    QByteArray handleSetTitle(const FlutterMethodCall& call);
    QByteArray handleGetTitle(const FlutterMethodCall& call);
    QByteArray handleSetMaxSize(const FlutterMethodCall& call);
    QByteArray handleSetResizable(const FlutterMethodCall& call);
    QByteArray handleSetIcon(const FlutterMethodCall& call);
    QByteArray handleRequestAttention(const FlutterMethodCall& call);
    QByteArray handleMinimize(const FlutterMethodCall& call);
    QByteArray handleMaximize(const FlutterMethodCall& call);
    QByteArray handleRestore(const FlutterMethodCall& call);
    QByteArray handleToggleMaximize(const FlutterMethodCall& call);
    QByteArray handleGetWindowState(const FlutterMethodCall& call);
    QByteArray handleGetPosition(const FlutterMethodCall& call);
    QByteArray handleSetPosition(const FlutterMethodCall& call);
    QByteArray handleGetBounds(const FlutterMethodCall& call);
    QByteArray handleSetBounds(const FlutterMethodCall& call);
    QByteArray handleGetScreens(const FlutterMethodCall& call);
    QByteArray handleStartSystemMove(const FlutterMethodCall& call);
    QByteArray handleStartSystemResize(const FlutterMethodCall& call);

    QtWindow* windowForCall(const FlutterMethodCall& call);
    FlutterValue windowStateValue(QtWindow* win) const;
    void attachWindow(QtWindow* window);
    void markDirty(QtWindow* window);
    void flushDirty();
    void pushWindowState(QtWindow* window);

    FlutterEngineManager* m_engine = nullptr;
    FlutterViewManager* m_views = nullptr;
    QtWindowManager* m_windows = nullptr;
    QSet<QtWindow*> m_attached;
    QSet<QtWindow*> m_dirty;
    bool m_engineActive = false;
    bool m_flushScheduled = false;
};