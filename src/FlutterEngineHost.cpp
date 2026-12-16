#include "FlutterEngineHost.h"
#include "QtWindow.h"

#include <QOpenGLContext>
#include <QOffscreenSurface>
#include <QSurfaceFormat>
#include <QScreen>
#include <QThread>
#include <QMetaObject>
#include <QDebug>
#include <QSize>
#include <QtMath>

#ifdef Q_OS_WIN
#include <qt_windows.h>
#endif

#include <embedder.h>
#include <atomic>

namespace {

// The implicit view is assigned view id 0 by the embedder engine.
constexpr FlutterViewId kImplicitViewId = 0;
constexpr uint64_t kDefaultFrameIntervalNanos = 16'666'667ULL;

}  // namespace

class FlutterEngineHost::Impl {
public:
    Impl(QtWindow* window, QObject* owner) : window(window), owner(owner) {}

    QtWindow* window = nullptr;
    QObject* owner = nullptr;
    std::atomic<FlutterEngine> engine{nullptr};
    // Root context created on the GUI thread; render/resource contexts share with it.
    QOpenGLContext* shareContext = nullptr;
    QOffscreenSurface* resourceSurface = nullptr;
    std::atomic<bool> shuttingDown{false};
    bool pointerAdded = false;

    // Each Engine callback thread gets its own Qt context sharing with the root context.
    static thread_local QOpenGLContext* tlsRenderContext;
    static thread_local QOpenGLContext* tlsResourceContext;

    QOpenGLContext* createSharedContext() const {
        auto* ctx = new QOpenGLContext();
        ctx->setFormat(shareContext->format());
        ctx->setShareContext(shareContext);
        if (!ctx->create()) {
            delete ctx;
            return nullptr;
        }
        return ctx;
    }

    static bool makeCurrent(void* userData) {
        auto* self = static_cast<Impl*>(userData);
        if (!self || !self->window) return false;
        if (!tlsRenderContext) {
            tlsRenderContext = self->createSharedContext();
            if (!tlsRenderContext) return false;
        }
        // During shutdown the native window may already be gone; fall back to the
        // offscreen surface so the engine can still make the context current and
        // release its GL resources.
        QSurface* surface = self->window->handle() ? static_cast<QSurface*>(self->window)
                                                   : static_cast<QSurface*>(self->resourceSurface);
        if (!surface) return false;
        return tlsRenderContext->makeCurrent(surface);
    }

    static bool clearCurrent(void*) {
        if (auto* ctx = QOpenGLContext::currentContext()) ctx->doneCurrent();
        return true;
    }

    static bool present(void* userData) {
        auto* self = static_cast<Impl*>(userData);
        if (!self || !self->window || !tlsRenderContext) return false;
        if (QOpenGLContext::currentContext() != tlsRenderContext) return false;
        tlsRenderContext->swapBuffers(self->window);
        return true;
    }

    static uint32_t fbo(void*) {
        // Flutter renders into the default framebuffer of the QWindow surface.
        return 0;
    }

    static bool makeResourceCurrent(void* userData) {
        auto* self = static_cast<Impl*>(userData);
        if (!self || !self->resourceSurface || !self->shareContext) return false;
        if (!tlsResourceContext) {
            tlsResourceContext = self->createSharedContext();
            if (!tlsResourceContext) return false;
        }
        return tlsResourceContext->makeCurrent(self->resourceSurface);
    }

    static void* resolveGL(void*, const char* name) {
        auto* ctx = QOpenGLContext::currentContext();
        if (!ctx || !name) return nullptr;
        return reinterpret_cast<void*>(ctx->getProcAddress(QByteArray(name)));
    }

    void deliverVsync(intptr_t baton, uint64_t frameStartNanos) {
        FlutterEngine eng = engine.load(std::memory_order_acquire);
        if (!eng || shuttingDown.load(std::memory_order_acquire)) return;
        FlutterEngineOnVsync(eng, baton, frameStartNanos,
                             frameStartNanos + kDefaultFrameIntervalNanos);
    }

    static void vsync(void* userData, intptr_t baton) {
        auto* self = static_cast<Impl*>(userData);
        if (!self || !self->engine.load(std::memory_order_acquire) ||
            self->shuttingDown.load(std::memory_order_acquire)) {
            return;
        }
        // FlutterEngineOnVsync must be called on the platform (GUI) thread, which is
        // the thread that called FlutterEngineRun. The engine invokes this callback
        // on one of its own threads, so marshal the baton back to the GUI thread.
        const uint64_t frameStart = FlutterEngineGetCurrentTime();
        if (QThread::currentThread() == self->owner->thread()) {
            self->deliverVsync(baton, frameStart);
        } else {
            QMetaObject::invokeMethod(
                self->owner,
                [self, baton, frameStart] { self->deliverVsync(baton, frameStart); },
                Qt::QueuedConnection);
        }
    }

    // Physical pixel size of the actual window surface Flutter presents into.
    // Qt reports geometry in device-independent pixels; multiplying by the
    // device pixel ratio can drift from the native surface by a pixel when the
    // scale factor is fractional, leaving a strip of the window unpainted.
    // On Windows ask the native window for its exact client rect instead.
    QSize physicalSurfaceSize() const {
        if (!window) return {};
#ifdef Q_OS_WIN
        if (HWND hwnd = reinterpret_cast<HWND>(window->winId())) {
            RECT rc{};
            if (::GetClientRect(hwnd, &rc)) {
                const int w = rc.right - rc.left;
                const int h = rc.bottom - rc.top;
                if (w > 0 && h > 0) return QSize(w, h);
            }
        }
#endif
        const qreal dpr = window->devicePixelRatio();
        return QSize(qRound(window->width() * dpr), qRound(window->height() * dpr));
    }

    void sendMetrics() {
        FlutterEngine eng = engine.load(std::memory_order_acquire);
        if (!eng || !window || !window->isExposed()) return;
        const QSize physical = physicalSurfaceSize();
        if (physical.isEmpty()) return;
        const qreal dpr = window->devicePixelRatio();
        FlutterWindowMetricsEvent event{};
        event.struct_size = sizeof(event);
        event.width = static_cast<size_t>(physical.width());
        event.height = static_cast<size_t>(physical.height());
        event.pixel_ratio = dpr;
        event.view_id = kImplicitViewId;
        FlutterEngineSendWindowMetricsEvent(eng, &event);
    }

    void sendPointer(double x, double y, int phase, int buttons,
                     double scrollX, double scrollY) {
        FlutterEngine eng = engine.load(std::memory_order_acquire);
        if (!eng || !window) return;

        const qreal dpr = window->devicePixelRatio();
        const auto timestamp = static_cast<size_t>(FlutterEngineGetCurrentTime() / 1000ULL);

        auto send = [&](FlutterPointerPhase p, int btnMask, double sx, double sy,
                        FlutterPointerSignalKind kind) {
            FlutterPointerEvent event{};
            event.struct_size = sizeof(event);
            event.phase = p;
            event.timestamp = timestamp;
            event.x = x * dpr;
            event.y = y * dpr;
            event.device = 0;
            event.signal_kind = kind;
            event.scroll_delta_x = sx * dpr;
            event.scroll_delta_y = sy * dpr;
            event.device_kind = kFlutterPointerDeviceKindMouse;
            event.buttons = btnMask;
            event.view_id = kImplicitViewId;
            FlutterEngineSendPointerEvent(eng, &event, 1);
        };

        if (phase == kRemove) {
            if (pointerAdded) {
                send(kRemove, 0, 0.0, 0.0, kFlutterPointerSignalKindNone);
                pointerAdded = false;
            }
            return;
        }
        if (phase == kAdd) {
            pointerAdded = true;
            send(kAdd, 0, 0.0, 0.0, kFlutterPointerSignalKindNone);
            return;
        }
        // Flutter requires an add event before any other event for a pointer.
        if (!pointerAdded) {
            pointerAdded = true;
            send(kAdd, 0, 0.0, 0.0, kFlutterPointerSignalKindNone);
        }
        const bool scrolling = scrollX != 0.0 || scrollY != 0.0;
        send(static_cast<FlutterPointerPhase>(phase), buttons, scrollX, scrollY,
             scrolling ? kFlutterPointerSignalKindScroll : kFlutterPointerSignalKindNone);
    }
};

thread_local QOpenGLContext* FlutterEngineHost::Impl::tlsRenderContext = nullptr;
thread_local QOpenGLContext* FlutterEngineHost::Impl::tlsResourceContext = nullptr;

FlutterEngineHost::FlutterEngineHost(QtWindow* window, QObject* parent)
    : QObject(parent), d(std::make_unique<Impl>(window, this)) {
    if (!window) return;
    connect(window, &QtWindow::metricsChanged, this, [this] { d->sendMetrics(); });
    connect(window, &QtWindow::pointerEvent, this,
        [this](double x, double y, int phase, int buttons, double scrollX, double scrollY) {
            d->sendPointer(x, y, phase, buttons, scrollX, scrollY);
        });
}

FlutterEngineHost::~FlutterEngineHost() { stop(); }

bool FlutterEngineHost::start(const QString& assetsDirectory, const QString& icuDataPath) {
    if (d->engine.load(std::memory_order_acquire)) return true;
    if (!d->window || !d->window->isExposed()) {
        qWarning() << "QWindow must be exposed before starting Flutter.";
        return false;
    }

    d->shuttingDown.store(false, std::memory_order_release);

    // Create a root context on the GUI thread; render/resource threads create
    // contexts in the same share group.
    d->shareContext = new QOpenGLContext();
    d->shareContext->setFormat(d->window->requestedFormat());
    if (!d->shareContext->create() || !d->shareContext->makeCurrent(d->window)) {
        qWarning() << "Failed to create Qt OpenGL share context.";
        delete d->shareContext;
        d->shareContext = nullptr;
        return false;
    }
    d->shareContext->doneCurrent();

    d->resourceSurface = new QOffscreenSurface();
    d->resourceSurface->setFormat(d->window->requestedFormat());
    d->resourceSurface->create();
    if (!d->resourceSurface->isValid()) {
        qWarning() << "Failed to create offscreen surface for the resource context.";
        delete d->resourceSurface;
        d->resourceSurface = nullptr;
        delete d->shareContext;
        d->shareContext = nullptr;
        return false;
    }

    FlutterRendererConfig renderer{};
    renderer.type = kOpenGL;
    renderer.open_gl.struct_size = sizeof(FlutterOpenGLRendererConfig);
    renderer.open_gl.make_current = &Impl::makeCurrent;
    renderer.open_gl.clear_current = &Impl::clearCurrent;
    renderer.open_gl.present = &Impl::present;
    renderer.open_gl.fbo_callback = &Impl::fbo;
    renderer.open_gl.make_resource_current = &Impl::makeResourceCurrent;
    renderer.open_gl.gl_proc_resolver = &Impl::resolveGL;

    const QByteArray assets = assetsDirectory.toUtf8();
    const QByteArray icu = icuDataPath.toUtf8();
    FlutterProjectArgs args{};
    args.struct_size = sizeof(FlutterProjectArgs);
    args.assets_path = assets.constData();
    args.icu_data_path = icu.constData();
    // VsyncCallback receives the user_data passed to FlutterEngineRun (d.get()).
    args.vsync_callback = &Impl::vsync;

    // Two-phase startup: get a valid engine handle first so callbacks (notably
    // vsync) fired during startup already see the engine, then run it.
    FlutterEngine engine = nullptr;
    auto result = FlutterEngineInitialize(FLUTTER_ENGINE_VERSION, &renderer,
                                          &args, d.get(), &engine);
    if (result != kSuccess) {
        qWarning() << "FlutterEngineInitialize failed:" << result
                   << "(check --assets points to flutter_assets and --icu to icudtl.dat)";
        delete d->resourceSurface;
        d->resourceSurface = nullptr;
        delete d->shareContext;
        d->shareContext = nullptr;
        return false;
    }
    d->engine.store(engine, std::memory_order_release);

    result = FlutterEngineRunInitialized(engine);
    if (result != kSuccess) {
        qWarning() << "FlutterEngineRunInitialized failed:" << result;
        d->engine.store(nullptr, std::memory_order_release);
        FlutterEngineShutdown(engine);
        delete d->resourceSurface;
        d->resourceSurface = nullptr;
        delete d->shareContext;
        d->shareContext = nullptr;
        return false;
    }

    d->sendMetrics();
    return true;
}

void FlutterEngineHost::stop() {
    if (!d) return;
    FlutterEngine eng = d->engine.exchange(nullptr, std::memory_order_acq_rel);
    if (!eng) return;
    d->shuttingDown.store(true, std::memory_order_release);

    FlutterEngineShutdown(eng);

    d->pointerAdded = false;
    if (d->resourceSurface) {
        delete d->resourceSurface;
        d->resourceSurface = nullptr;
    }
    if (d->shareContext) {
        d->shareContext->doneCurrent();
        delete d->shareContext;
        d->shareContext = nullptr;
    }
    d->shuttingDown.store(false, std::memory_order_release);
}

bool FlutterEngineHost::isRunning() const {
    return d && d->engine.load(std::memory_order_acquire) != nullptr;
}
