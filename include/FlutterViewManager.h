#pragma once

#include <QHash>
#include <QMutex>
#include <QString>

#include <embedder.h>

#include <functional>
#include <map>
#include <memory>

class QObject;
class QtWindow;
class QtWindowManager;
class FlutterEngineManager;
class FlutterRenderer;
class FlutterVsyncScheduler;

// The implicit view is assigned view id 0 by the embedder engine.
inline constexpr FlutterViewId kImplicitViewId = 0;
// Upper bound for user supplied window dimensions (logical pixels).
inline constexpr int kMaxWindowDimension = 100000;

/// Owns the Flutter view registry: view ids, adding/removing views with the
/// engine, the view <-> QtWindow mapping and delivery of window metrics,
/// pointer and focus events for each view.
class FlutterViewManager final {
public:
    FlutterViewManager(FlutterEngineManager* engine, QtWindowManager* windows,
                       QObject* owner);
    ~FlutterViewManager();

    FlutterViewManager(const FlutterViewManager&) = delete;
    FlutterViewManager& operator=(const FlutterViewManager&) = delete;

    /// Registers |window| as the implicit view (id 0) and hooks its events.
    void setMainWindow(QtWindow* window);
    /// Marks the implicit view usable after the engine started and sends the
    /// main window's initial metrics.
    void onEngineStarted();

    /// Creates a secondary native window and registers a new Flutter view for
    /// it. Returns the new view id, or -1 on failure. When |frameless| is true
    /// the window is created without a native title bar/border.
    FlutterViewId createView(int width, int height, const QString& title,
                             QString* errorCode, QString* errorMessage,
                             bool frameless = false);
    /// Requests removal of a secondary view; its window is destroyed once the
    /// engine confirms. Idempotent.
    void requestRemoveView(FlutterViewId viewId);
    /// Releases all secondary views/windows (used while stopping the engine).
    void clearAll();

    QtWindow* windowForView(FlutterViewId viewId);
    /// Optional renderer used to repaint the previous frame synchronously when
    /// a window is resized/exposed (hides black edges during live resize).
    void setRenderer(FlutterRenderer* renderer) { m_renderer = renderer; }
    /// Optional vsync scheduler pumped synchronously from window resize
    /// handling so frames keep flowing while the native modal resize loop
    /// stalls Qt's event queue.
    void setVsyncScheduler(FlutterVsyncScheduler* vsync) { m_vsync = vsync; }
    /// Runs fn(window) while holding the view table lock (used by the renderer
    /// when presenting, so the window cannot be destroyed mid-frame). Returns
    /// false if the view is unknown or being removed.
    bool withViewWindow(FlutterViewId viewId, const std::function<void(QtWindow*)>& fn);

    void sendMetrics(FlutterViewId viewId, QtWindow* window);
    void sendFocus(FlutterViewId viewId, QtWindow* window);
    void sendPointer(FlutterViewId viewId, QtWindow* window, double x, double y,
                     int phase, int buttons, double scrollX, double scrollY);

private:
    // One Flutter view backed by one native QtWindow. The implicit view 0 is
    // the main window passed to setMainWindow(); additional views are created
    // by createView() and registered with FlutterEngineAddView.
    struct ViewEntry {
        FlutterViewId viewId = kImplicitViewId;
        QtWindow* window = nullptr;
        bool added = false;
        bool removing = false;
        bool pointerAdded = false;
        // Last metrics pushed to the engine (dedupe repeated resize/expose
        // notifications for an unchanged size).
        bool hasMetrics = false;
        size_t lastWidth = 0;
        size_t lastHeight = 0;
        qreal lastPixelRatio = 0.0;
    };
    using ViewPtr = std::shared_ptr<ViewEntry>;

    struct AddViewRequest {
        FlutterViewManager* self = nullptr;
        FlutterViewId viewId = kImplicitViewId;
    };
    struct RemoveViewRequest {
        FlutterViewManager* self = nullptr;
        FlutterViewId viewId = kImplicitViewId;
    };

    ViewPtr findView(FlutterViewId viewId);
    void attachWindow(QtWindow* win, FlutterViewId viewId, bool implicit);
    FlutterWindowMetricsEvent makeMetrics(QtWindow* win, FlutterViewId viewId) const;
    void unregisterWindowHandle(QtWindow* win);

    void onViewAdded(FlutterViewId viewId, bool added);
    void onViewRemoved(FlutterViewId viewId, bool removed);
    void cleanupView(FlutterViewId viewId);
    static void addViewCallback(const FlutterAddViewResult* result);
    static void removeViewCallback(const FlutterRemoveViewResult* result);

    FlutterEngineManager* m_engine = nullptr;
    FlutterRenderer* m_renderer = nullptr;
    FlutterVsyncScheduler* m_vsync = nullptr;
    QtWindowManager* m_windows = nullptr;
    QObject* m_owner = nullptr;
    QtWindow* m_mainWindow = nullptr;

    QMutex m_viewsMutex;
    std::map<FlutterViewId, ViewPtr> m_views;
    QHash<QtWindow*, FlutterViewId> m_windowViews;
    QHash<QtWindow*, quintptr> m_windowHandles;  // native handle registered with scheduler
    FlutterViewId m_nextViewId = 1;
};
