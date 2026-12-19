#include "FlutterViewManager.h"
#include "FlutterEngineManager.h"
#include "FlutterRenderer.h"
#include "FlutterVsyncScheduler.h"
#include "QtWindow.h"
#include "QtWindowManager.h"
#include "log/log.h"

#include <QMetaObject>
#include <QObject>
#include <QMutexLocker>
#include <QSize>

#include <vector>

using namespace QFlutterLog;

FlutterViewManager::FlutterViewManager(FlutterEngineManager* engine,
                                       QtWindowManager* windows, QObject* owner)
    : m_engine(engine), m_windows(windows), m_owner(owner) {}

FlutterViewManager::~FlutterViewManager() = default;

void FlutterViewManager::setMainWindow(QtWindow* window) {
    if (!window) return;
    m_mainWindow = window;

    auto entry = std::make_shared<ViewEntry>();
    entry->viewId = kImplicitViewId;
    entry->window = window;
    {
        QMutexLocker locker(&m_viewsMutex);
        m_views.emplace(kImplicitViewId, entry);
        m_windowViews.insert(window, kImplicitViewId);
    }
    window->setViewId(kImplicitViewId);
    attachWindow(window, kImplicitViewId, /*implicit=*/true);
    logD(kView) << "bound implicit view" << kImplicitViewId << "to main window";
}

void FlutterViewManager::onEngineStarted() {
    // The implicit view (id 0) is created by the engine at startup. Mark it
    // usable and push the initial metrics of the main window.
    {
        QMutexLocker locker(&m_viewsMutex);
        auto it = m_views.find(kImplicitViewId);
        if (it != m_views.end() && it->second) {
            it->second->added = true;
            it->second->removing = false;
            it->second->pointerAdded = false;
            it->second->hasMetrics = false;
        }
    }
    sendMetrics(kImplicitViewId, m_mainWindow);
}

FlutterViewManager::ViewPtr FlutterViewManager::findView(FlutterViewId viewId) {
    QMutexLocker locker(&m_viewsMutex);
    auto it = m_views.find(viewId);
    return it == m_views.end() ? nullptr : it->second;
}

QtWindow* FlutterViewManager::windowForView(FlutterViewId viewId) {
    ViewPtr entry = findView(viewId);
    if (!entry || entry->removing) return nullptr;
    return entry->window;
}

bool FlutterViewManager::withViewWindow(FlutterViewId viewId,
                                        const std::function<void(QtWindow*)>& fn) {
    QMutexLocker locker(&m_viewsMutex);
    auto it = m_views.find(viewId);
    if (it == m_views.end() || !it->second || !it->second->window) return false;
    if (it->second->removing) return false;
    fn(it->second->window);
    return true;
}

FlutterWindowMetricsEvent FlutterViewManager::makeMetrics(QtWindow* win,
                                                          FlutterViewId viewId) const {
    FlutterWindowMetricsEvent event{};
    event.struct_size = sizeof(event);
    const QSize physical = win ? win->physicalPixelSize() : QSize();
    event.width = static_cast<size_t>(qMax(1, physical.width()));
    event.height = static_cast<size_t>(qMax(1, physical.height()));
    event.pixel_ratio = win ? win->devicePixelRatio() : 1.0;
    event.view_id = viewId;
    return event;
}

void FlutterViewManager::attachWindow(QtWindow* win, FlutterViewId viewId, bool implicit) {
    if (!win) return;
    QObject::connect(win, &QtWindow::metricsChanged, m_owner, [this, viewId, win] {
        // Tell the engine about the new size first so it can start producing
        // the resized frame as early as possible, then cover the newly exposed
        // window area synchronously with the last frame (stretched) so live
        // resizing does not flash black on the edges.
        sendMetrics(viewId, win);
        if (m_renderer) m_renderer->presentCachedView(viewId, win);
        // Hands over any vsync tick that became due while the GUI thread was
        // busy (or inside Windows' modal resize loop) right away.
        if (m_vsync) m_vsync->deliverPendingOnPlatformThread();
    });
    // Native window proc pumps vsync during the modal move/size loop, where
    // Qt's queued events (and thus normal vsync delivery) are stalled.
    QObject::connect(win, &QtWindow::vsyncPumpRequested, m_owner, [this] {
        if (m_vsync) m_vsync->deliverPendingOnPlatformThread();
    });
    QObject::connect(win, &QtWindow::nativeHandleChanged, m_owner,
                     [this, win](quintptr handle) {
                         if (!m_vsync) return;
                         quintptr previous = 0;
                         {
                             QMutexLocker locker(&m_viewsMutex);
                             previous = m_windowHandles.value(win, 0);
                             if (handle) {
                                 m_windowHandles.insert(win, handle);
                             } else {
                                 m_windowHandles.remove(win);
                             }
                         }
                         if (previous && previous != handle) {
                             m_vsync->removeWakeupWindow(previous);
                         }
                         if (handle) m_vsync->addWakeupWindow(handle);
                     });
    QObject::connect(win, &QtWindow::nativeInteractiveResize, m_owner,
                     [this](bool active) {
                         if (m_vsync) m_vsync->setInteractiveMode(active);
                     });
    QObject::connect(win, &QtWindow::pointerEvent, m_owner,
            [this, viewId, win](double x, double y, int phase, int buttons,
                                double scrollX, double scrollY) {
                sendPointer(viewId, win, x, y, phase, buttons, scrollX, scrollY);
            });
    QObject::connect(win, &QWindow::activeChanged, m_owner, [this, viewId, win] {
        sendFocus(viewId, win);
    });
    if (!implicit) {
        QObject::connect(win, &QtWindow::windowClosing, m_owner, [this, viewId] {
            logD(kView) << "window closing for view" << viewId;
            requestRemoveView(viewId);
        });
    }
}

FlutterViewId FlutterViewManager::createView(int width, int height, const QString& title,
                                             QString* errorCode, QString* errorMessage,
                                             bool frameless) {
    if (!m_engine || !m_engine->isRunning()) {
        logW(kView) << "cannot create view: engine is not running";
        if (errorCode) *errorCode = QStringLiteral("NO_ENGINE");
        if (errorMessage) *errorMessage = QStringLiteral("Flutter engine is not running.");
        return -1;
    }
    if (width <= 0 || height <= 0 || width > kMaxWindowDimension ||
        height > kMaxWindowDimension) {
        logW(kView) << "cannot create view: invalid size" << width << "x" << height;
        if (errorCode) *errorCode = QStringLiteral("INVALID_ARGS");
        if (errorMessage) {
            *errorMessage = QStringLiteral("Window size must be positive and finite.");
        }
        return -1;
    }

    const FlutterViewId viewId = m_nextViewId++;
    QtWindow* win = m_windows->createWindow(
        viewId, title.isEmpty() ? QStringLiteral("QFlutter Window") : title, width, height,
        frameless);
    logI(kView) << "creating view" << viewId << "window" << win->title()
                << width << "x" << height;

    auto entry = std::make_shared<ViewEntry>();
    entry->viewId = viewId;
    entry->window = win;
    {
        QMutexLocker locker(&m_viewsMutex);
        m_views.emplace(viewId, entry);
        m_windowViews.insert(win, viewId);
    }
    attachWindow(win, viewId, /*implicit=*/false);
    m_windows->showWindow(win);

    FlutterWindowMetricsEvent metrics = makeMetrics(win, viewId);
    auto* req = new AddViewRequest{this, viewId};
    FlutterAddViewInfo info{};
    info.struct_size = sizeof(FlutterAddViewInfo);
    info.view_id = viewId;
    info.view_metrics = &metrics;
    info.user_data = req;
    info.add_view_callback = &FlutterViewManager::addViewCallback;

    const FlutterEngineResult result = FlutterEngineAddView(m_engine->engine(), &info);
    if (result != kSuccess) {
        logW(kView) << "FlutterEngineAddView call failed for view" << viewId
                    << "result" << static_cast<int>(result);
        delete req;
        cleanupView(viewId);
        if (errorCode) *errorCode = QStringLiteral("ADD_VIEW_FAILED");
        if (errorMessage) {
            *errorMessage = QStringLiteral("FlutterEngineAddView failed (%1).")
                                .arg(static_cast<int>(result));
        }
        return -1;
    }
    logD(kView) << "FlutterEngineAddView requested for view" << viewId;
    return viewId;
}

void FlutterViewManager::requestRemoveView(FlutterViewId viewId) {
    if (viewId == kImplicitViewId) {
        logW(kView) << "ignoring remove request for implicit view" << kImplicitViewId;
        return;
    }
    if (!m_engine) return;
    if (!m_engine->isRunning()) {
        logW(kView) << "engine not running; dropping view" << viewId
                    << "without engine removal";
        cleanupView(viewId);
        return;
    }
    ViewPtr entry = findView(viewId);
    if (!entry) {
        logD(kView) << "remove requested for unknown view" << viewId;
        return;
    }
    {
        QMutexLocker locker(&m_viewsMutex);
        auto it = m_views.find(viewId);
        if (it == m_views.end()) return;
        if (it->second->removing) {
            logD(kView) << "view removal already pending for view" << viewId;
            return;
        }
        it->second->removing = true;
    }

    logI(kView) << "requesting removal of view" << viewId;
    auto* req = new RemoveViewRequest{this, viewId};
    FlutterRemoveViewInfo info{};
    info.struct_size = sizeof(FlutterRemoveViewInfo);
    info.view_id = viewId;
    info.user_data = req;
    info.remove_view_callback = &FlutterViewManager::removeViewCallback;
    const FlutterEngineResult result = FlutterEngineRemoveView(m_engine->engine(), &info);
    if (result != kSuccess) {
        logW(kView) << "FlutterEngineRemoveView call failed for view" << viewId
                    << "result" << static_cast<int>(result);
        delete req;
        cleanupView(viewId);
    }
}

void FlutterViewManager::onViewAdded(FlutterViewId viewId, bool added) {
    ViewPtr entry = findView(viewId);
    if (!entry || !entry->window) {
        logW(kView) << "add callback for unknown view" << viewId;
        return;
    }
    if (!added) {
        logW(kView) << "FlutterEngineAddView failed for view" << viewId;
        cleanupView(viewId);
        return;
    }
    {
        QMutexLocker locker(&m_viewsMutex);
        entry->added = true;
    }
    logI(kView) << "view added" << viewId << "(window" << entry->window->width()
                << "x" << entry->window->height() << "logical)";
    sendMetrics(viewId, entry->window);
    sendFocus(viewId, entry->window);
}

void FlutterViewManager::onViewRemoved(FlutterViewId viewId, bool removed) {
    if (!removed) {
        logW(kView) << "FlutterEngineRemoveView reported failure for view" << viewId;
    } else {
        logI(kView) << "view removed" << viewId;
    }
    cleanupView(viewId);
}

void FlutterViewManager::cleanupView(FlutterViewId viewId) {
    ViewPtr entry;
    {
        QMutexLocker locker(&m_viewsMutex);
        auto it = m_views.find(viewId);
        if (it != m_views.end()) {
            entry = it->second;
            m_views.erase(it);
        }
        if (entry && entry->window) m_windowViews.remove(entry->window);
    }
    if (m_renderer) m_renderer->discardViewSnapshot(viewId);
    if (entry && entry->window) unregisterWindowHandle(entry->window);
    if (entry && entry->window && entry->window != m_mainWindow) {
        QtWindow* win = entry->window;
        entry->window = nullptr;
        logI(kWindow) << "destroying secondary window for view" << viewId;
        if (m_windows) m_windows->destroyWindow(win);
    } else if (entry) {
        logD(kView) << "view state released" << viewId;
    }
}

void FlutterViewManager::unregisterWindowHandle(QtWindow* win) {
    if (!win || !m_vsync) return;
    quintptr handle = 0;
    {
        QMutexLocker locker(&m_viewsMutex);
        handle = m_windowHandles.take(win);
    }
    if (handle) m_vsync->removeWakeupWindow(handle);
}

void FlutterViewManager::clearAll() {
    std::vector<QtWindow*> toDelete;
    {
        QMutexLocker locker(&m_viewsMutex);
        for (auto& kv : m_views) {
            ViewPtr& entry = kv.second;
            if (!entry) continue;
            if (kv.first == kImplicitViewId) {
                entry->added = false;
                entry->removing = false;
                entry->pointerAdded = false;
                continue;
            }
            if (entry->window && entry->window != m_mainWindow) {
                toDelete.push_back(entry->window);
                m_windowViews.remove(entry->window);
                entry->window = nullptr;
            }
        }
        for (auto it = m_views.begin(); it != m_views.end();) {
            if (it->first == kImplicitViewId) {
                ++it;
            } else {
                it = m_views.erase(it);
            }
        }
    }
    if (!toDelete.empty()) {
        logI(kView) << "clearing" << static_cast<int>(toDelete.size())
                    << "secondary window(s) on shutdown";
    } else {
        logD(kView) << "no secondary windows to clear on shutdown";
    }
    for (QtWindow* win : toDelete) {
        unregisterWindowHandle(win);
        if (m_windows) m_windows->destroyWindow(win);
    }
}

void FlutterViewManager::addViewCallback(const FlutterAddViewResult* result) {
    if (!result) return;
    auto* req = static_cast<AddViewRequest*>(result->user_data);
    if (!req) return;
    FlutterViewManager* self = req->self;
    const FlutterViewId viewId = req->viewId;
    const bool added = result->added;
    delete req;
    if (!self || !self->m_owner) return;
    QMetaObject::invokeMethod(
        self->m_owner, [self, viewId, added] { self->onViewAdded(viewId, added); },
        Qt::QueuedConnection);
}

void FlutterViewManager::removeViewCallback(const FlutterRemoveViewResult* result) {
    if (!result) return;
    auto* req = static_cast<RemoveViewRequest*>(result->user_data);
    if (!req) return;
    FlutterViewManager* self = req->self;
    const FlutterViewId viewId = req->viewId;
    const bool removed = result->removed;
    delete req;
    if (!self || !self->m_owner) return;
    QMetaObject::invokeMethod(
        self->m_owner, [self, viewId, removed] { self->onViewRemoved(viewId, removed); },
        Qt::QueuedConnection);
}

// --- Metrics / pointer / focus ---------------------------------------------

void FlutterViewManager::sendMetrics(FlutterViewId viewId, QtWindow* win) {
    if (!win || !m_engine || !m_engine->isRunning()) return;
    if (!win->isExposed()) return;
    if (win->physicalPixelSize().isEmpty()) return;
    const FlutterWindowMetricsEvent metrics = makeMetrics(win, viewId);
    {
        QMutexLocker locker(&m_viewsMutex);
        auto it = m_views.find(viewId);
        if (it == m_views.end() || !it->second || !it->second->added ||
            it->second->removing) {
            return;
        }
        ViewEntry* entry = it->second.get();
        if (entry->hasMetrics && entry->lastWidth == metrics.width &&
            entry->lastHeight == metrics.height &&
            qFuzzyCompare(entry->lastPixelRatio, metrics.pixel_ratio)) {
            // Resize and expose notifications often fire back-to-back for the
            // same geometry; pushing the same metrics again only makes the
            // engine schedule a redundant frame.
            return;
        }
        entry->hasMetrics = true;
        entry->lastWidth = metrics.width;
        entry->lastHeight = metrics.height;
        entry->lastPixelRatio = metrics.pixel_ratio;
    }
    m_engine->sendWindowMetrics(metrics);
}

void FlutterViewManager::sendFocus(FlutterViewId viewId, QtWindow* win) {
    if (!win || !m_engine || !m_engine->isRunning()) return;
    {
        QMutexLocker locker(&m_viewsMutex);
        auto it = m_views.find(viewId);
        if (it == m_views.end() || !it->second || !it->second->added ||
            it->second->removing) {
            return;
        }
    }
    FlutterViewFocusEvent event{};
    event.struct_size = sizeof(event);
    event.view_id = viewId;
    event.state = win->isActive() ? kFocused : kUnfocused;
    event.direction = kUndefined;
    m_engine->sendViewFocus(event);
}

void FlutterViewManager::sendPointer(FlutterViewId viewId, QtWindow* win,
                                     double x, double y, int phase, int buttons,
                                     double scrollX, double scrollY) {
    if (!win || !m_engine || !m_engine->isRunning()) return;

    ViewPtr entry = findView(viewId);
    if (!entry || entry->removing) return;
    {
        QMutexLocker locker(&m_viewsMutex);
        if (!entry->added) return;
    }

    const qreal dpr = win->devicePixelRatio();
    const auto timestamp =
        static_cast<size_t>(FlutterEngineGetCurrentTime() / 1000ULL);

    auto send = [&](FlutterPointerPhase p, int btnMask, double sx, double sy,
                    FlutterPointerSignalKind kind) {
        FlutterPointerEvent event{};
        event.struct_size = sizeof(event);
        event.phase = p;
        event.timestamp = timestamp;
        event.x = x * dpr;
        event.y = y * dpr;
        event.device = viewId;
        event.signal_kind = kind;
        event.scroll_delta_x = sx * dpr;
        event.scroll_delta_y = sy * dpr;
        event.device_kind = kFlutterPointerDeviceKindMouse;
        event.buttons = btnMask;
        event.view_id = viewId;
        m_engine->sendPointer(event);
    };

    if (phase == kRemove) {
        if (entry->pointerAdded) {
            send(kRemove, 0, 0.0, 0.0, kFlutterPointerSignalKindNone);
            entry->pointerAdded = false;
        }
        return;
    }
    if (phase == kAdd) {
        entry->pointerAdded = true;
        send(kAdd, 0, 0.0, 0.0, kFlutterPointerSignalKindNone);
        return;
    }
    // Flutter requires an add event before any other event for a pointer.
    if (!entry->pointerAdded) {
        entry->pointerAdded = true;
        send(kAdd, 0, 0.0, 0.0, kFlutterPointerSignalKindNone);
    }
    const bool scrolling = scrollX != 0.0 || scrollY != 0.0;
    send(static_cast<FlutterPointerPhase>(phase), buttons, scrollX, scrollY,
         scrolling ? kFlutterPointerSignalKindScroll : kFlutterPointerSignalKindNone);
}
