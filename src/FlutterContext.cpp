#include "FlutterContext.h"
#include "QtWindow.h"

#include <QOpenGLContext>
#include <QOffscreenSurface>
#include <QSurfaceFormat>
#include <QGuiApplication>
#include <QScreen>
#include <QThread>
#include <QMetaObject>
#include <QDebug>
#include <QSize>
#include <QTimer>
#include <QMutex>
#include <QMutexLocker>
#include <QtMath>

#ifdef Q_OS_WIN
#include <qt_windows.h>
#endif

#include <embedder.h>
#include <atomic>
#include <cmath>
#include <cstring>
#include <limits>
#include <deque>
#include <map>

namespace {

// The implicit view is assigned view id 0 by the embedder engine.
constexpr FlutterViewId kImplicitViewId = 0;
constexpr uint64_t kDefaultFrameIntervalNanos = 16'666'667ULL;
constexpr size_t kMaxWindowDimension = 100000;

// --- Minimal StandardMethodCodec support -----------------------------------
// Flutter's MethodChannel uses StandardMethodCodec: a method call is a
// StandardMessageCodec string followed by the arguments value; a reply is an
// envelope byte (0 success / 1 error / 2 not implemented) followed by encoded
// values. Only the subset needed by the "qflutter/window" channel is handled.
// Desktop targets are little-endian, matching Dart's host-endian encoding.

constexpr uint8_t kValueNull = 0;
constexpr uint8_t kValueTrue = 1;
constexpr uint8_t kValueFalse = 2;
constexpr uint8_t kValueInt32 = 3;
constexpr uint8_t kValueInt64 = 4;
constexpr uint8_t kValueFloat64 = 6;
constexpr uint8_t kValueString = 7;
constexpr uint8_t kValueList = 12;
constexpr uint8_t kValueMap = 13;

class StdReader {
public:
    StdReader(const uint8_t* data, size_t length)
        : data_(data), length_(length ? length : 0) {}

    bool ok() const { return ok_; }
    bool atEnd() const { return ok_ && pos_ == length_; }

    uint8_t u8() {
        if (!require(1)) return 0;
        return data_[pos_++];
    }

    double f64() {
        // Dart's WriteBuffer/ReadBuffer align float64 values to 8 bytes.
        alignTo(8);
        const uint64_t bits = readLittle(8);
        double value = 0.0;
        std::memcpy(&value, &bits, sizeof(value));
        return value;
    }

    uint32_t sizeField() {
        const uint8_t first = u8();
        if (!ok_) return 0;
        if (first < 254) return first;
        if (first == 254) return static_cast<uint32_t>(readLittle(2));
        return static_cast<uint32_t>(readLittle(4));
    }

    QString string() {
        const uint32_t len = sizeField();
        if (!ok_ || len > length_ - pos_) {
            ok_ = false;
            return {};
        }
        const QString value = QString::fromUtf8(
            reinterpret_cast<const char*>(data_ + pos_), static_cast<int>(len));
        pos_ += len;
        return value;
    }

    // Reads the arguments value as a string -> number map (null is allowed and
    // yields an empty map). Other container types are rejected.
    bool readNumberMap(std::map<QString, double>& out) {
        const uint8_t type = u8();
        if (!ok_ || type == kValueNull) return ok_;
        if (type != kValueMap) {
            ok_ = false;
            return false;
        }
        const uint32_t count = sizeField();
        for (uint32_t i = 0; i < count && ok_; ++i) {
            if (u8() != kValueString) {
                ok_ = false;
                break;
            }
            const QString key = string();
            const uint8_t valueType = u8();
            double value = 0.0;
            switch (valueType) {
            case kValueNull:
                value = std::numeric_limits<double>::quiet_NaN();
                break;
            case kValueTrue:
                value = 1.0;
                break;
            case kValueFalse:
                value = 0.0;
                break;
            case kValueInt32:
                value = static_cast<double>(static_cast<int32_t>(readLittle(4)));
                break;
            case kValueInt64:
                value = static_cast<double>(static_cast<int64_t>(readLittle(8)));
                break;
            case kValueFloat64:
                value = f64();
                break;
            default:
                ok_ = false;
                break;
            }
            if (ok_) out[key] = value;
        }
        return ok_;
    }

private:
    bool require(size_t n) {
        if (!ok_ || n > length_ - pos_) {
            ok_ = false;
            return false;
        }
        return true;
    }

    void alignTo(size_t alignment) {
        if (!ok_) return;
        const size_t rem = pos_ % alignment;
        if (rem == 0) return;
        const size_t pad = alignment - rem;
        if (pad > length_ - pos_) {
            ok_ = false;
            return;
        }
        pos_ += pad;
    }

    uint64_t readLittle(size_t bytes) {
        if (!require(bytes)) return 0;
        uint64_t value = 0;
        for (size_t i = 0; i < bytes; ++i) {
            value |= static_cast<uint64_t>(data_[pos_ + i]) << (8 * i);
        }
        pos_ += bytes;
        return value;
    }

    const uint8_t* data_ = nullptr;
    size_t length_ = 0;
    size_t pos_ = 0;
    bool ok_ = true;
};

class StdWriter {
public:
    void putU8(uint8_t value) { data.append(static_cast<char>(value)); }

    void putSize(uint32_t value) {
        if (value < 254) {
            putU8(static_cast<uint8_t>(value));
        } else if (value <= 0xffff) {
            putU8(254);
            putLittle(value, 2);
        } else {
            putU8(255);
            putLittle(value, 4);
        }
    }

    void putString(const QString& value) {
        putU8(kValueString);
        const QByteArray utf8 = value.toUtf8();
        putSize(static_cast<uint32_t>(utf8.size()));
        data.append(utf8);
    }

    void putDouble(double value) {
        putU8(kValueFloat64);
        alignTo(8);
        uint64_t bits = 0;
        std::memcpy(&bits, &value, sizeof(bits));
        putLittle(bits, 8);
    }

    void putNull() { putU8(kValueNull); }

    void putDoubleList(double a, double b) {
        putU8(kValueList);
        putSize(2);
        putDouble(a);
        putDouble(b);
    }

    QByteArray data;

private:
    void alignTo(size_t alignment) {
        while (data.size() % alignment != 0) data.append('\0');
    }

    void putLittle(uint64_t value, size_t bytes) {
        for (size_t i = 0; i < bytes; ++i) {
            putU8(static_cast<uint8_t>((value >> (8 * i)) & 0xff));
        }
    }
};

QByteArray successEnvelopeVoid() {
    StdWriter writer;
    writer.putU8(0);
    writer.putNull();
    return writer.data;
}

QByteArray successEnvelopeSize(int width, int height) {
    StdWriter writer;
    writer.putU8(0);
    writer.putDoubleList(static_cast<double>(width), static_cast<double>(height));
    return writer.data;
}

QByteArray errorEnvelope(const QString& code, const QString& message) {
    StdWriter writer;
    writer.putU8(1);
    writer.putString(code);
    writer.putString(message);
    writer.putNull();
    return writer.data;
}

}  // namespace

class FlutterContext::Impl {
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

    // Platform task runner serviced by the Qt GUI event loop. The Embedder
    // dispatches platform messages (and other platform-thread work) through this
    // task runner; without it those tasks never run.
    struct PendingTask {
        FlutterTask task;
        uint64_t targetTimeNanos;
    };
    QMutex taskMutex;
    std::deque<PendingTask> pendingTasks;
    FlutterTaskRunnerDescription platformTaskRunner{};
    FlutterCustomTaskRunners customTaskRunners{};
    bool taskDrainScheduled = false;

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

    static bool runsTaskOnCurrentThread(void* userData) {
        auto* self = static_cast<Impl*>(userData);
        return self && QThread::currentThread() == self->owner->thread();
    }

    // Called by the engine from any thread. Queue the task and wake up the GUI
    // thread through the Qt event loop. The engine requires the task to be
    // returned via FlutterEngineRunTask at or after targetTimeNanos.
    static void postPlatformTask(FlutterTask task, uint64_t targetTimeNanos,
                                 void* userData) {
        auto* self = static_cast<Impl*>(userData);
        if (!self || self->shuttingDown.load(std::memory_order_acquire)) return;
        {
            QMutexLocker locker(&self->taskMutex);
            self->pendingTasks.push_back({task, targetTimeNanos});
        }
        QMetaObject::invokeMethod(
            self->owner, [self] { self->drainPlatformTasks(); },
            Qt::QueuedConnection);
    }

    void drainPlatformTasks() {
        if (shuttingDown.load(std::memory_order_acquire)) return;
        FlutterEngine eng = engine.load(std::memory_order_acquire);
        if (!eng) return;

        for (;;) {
            FlutterTask task{};
            bool haveTask = false;
            uint64_t delayNanos = 0;
            {
                QMutexLocker locker(&taskMutex);
                if (pendingTasks.empty()) return;
                const uint64_t now = FlutterEngineGetCurrentTime();
                const PendingTask& front = pendingTasks.front();
                if (front.targetTimeNanos <= now) {
                    task = front.task;
                    pendingTasks.pop_front();
                    haveTask = true;
                } else {
                    delayNanos = front.targetTimeNanos - now;
                }
            }
            if (!haveTask) {
                const auto delayMs = static_cast<int>(
                    qBound<uint64_t>(1, (delayNanos + 999999ULL) / 1000000ULL, 1000ULL));
                QTimer::singleShot(delayMs, owner, [this] { drainPlatformTasks(); });
                return;
            }
            FlutterEngineRunTask(eng, &task);
        }
    }

    void configureTaskRunners() {
        platformTaskRunner = {};
        platformTaskRunner.struct_size = sizeof(FlutterTaskRunnerDescription);
        platformTaskRunner.user_data = this;
        platformTaskRunner.runs_task_on_current_thread_callback =
            &Impl::runsTaskOnCurrentThread;
        platformTaskRunner.post_task_callback = &Impl::postPlatformTask;
        platformTaskRunner.identifier = 1;

        customTaskRunners = {};
        customTaskRunners.struct_size = sizeof(FlutterCustomTaskRunners);
        customTaskRunners.platform_task_runner = &platformTaskRunner;
    }

    void sendPlatformResponse(const FlutterPlatformMessage* message,
                              const QByteArray& payload) {
        FlutterEngine eng = engine.load(std::memory_order_acquire);
        if (!eng || !message || !message->response_handle) return;
        FlutterEngineSendPlatformMessageResponse(
            eng, message->response_handle,
            reinterpret_cast<const uint8_t*>(payload.constData()),
            static_cast<size_t>(payload.size()));
    }

    void sendEmptyPlatformResponse(const FlutterPlatformMessage* message) {
        FlutterEngine eng = engine.load(std::memory_order_acquire);
        if (!eng || !message || !message->response_handle) return;
        FlutterEngineSendPlatformMessageResponse(eng, message->response_handle,
                                                 nullptr, 0);
    }

    // Platform message callback for Dart MethodChannels. The Embedder invokes
    // this on the thread that called FlutterEngineRun (the GUI thread here), so
    // resizing the QWindow directly is safe.
    void handlePlatformMessage(const FlutterPlatformMessage* message) {
        if (!message || !message->channel) return;
        const QByteArray channel(message->channel);
        if (channel != "qflutter/window") {
            // Unhandled system channels (flutter/platform, flutter/keyboard, ...)
            // are answered with an empty reply so Dart sees a missing plugin
            // rather than a malformed envelope.
            sendEmptyPlatformResponse(message);
            return;
        }

        StdReader reader(message->message, message->message_size);
        if (reader.u8() != kValueString) {
            sendPlatformResponse(message, errorEnvelope(QStringLiteral("BAD_ARGS"),
                                                        QStringLiteral("Malformed method call.")));
            return;
        }
        const QString method = reader.string();
        std::map<QString, double> args;
        if (!reader.readNumberMap(args) || !reader.atEnd()) {
            sendPlatformResponse(message, errorEnvelope(QStringLiteral("BAD_ARGS"),
                                                        QStringLiteral("Malformed arguments.")));
            return;
        }
        if (!window) {
            sendPlatformResponse(message, errorEnvelope(QStringLiteral("NO_WINDOW"),
                                                        QStringLiteral("Host window is not available.")));
            return;
        }

        if (method == QLatin1String("getSize")) {
            sendPlatformResponse(message,
                                 successEnvelopeSize(window->width(), window->height()));
            return;
        }

        if (method == QLatin1String("setSize")) {
            const auto widthIt = args.find(QStringLiteral("width"));
            const auto heightIt = args.find(QStringLiteral("height"));
            const double width = widthIt != args.end() ? widthIt->second : NAN;
            const double height = heightIt != args.end() ? heightIt->second : NAN;
            if (!std::isfinite(width) || !std::isfinite(height) || width <= 0.0 ||
                height <= 0.0 || width > kMaxWindowDimension ||
                height > kMaxWindowDimension) {
                sendPlatformResponse(message,
                                     errorEnvelope(QStringLiteral("INVALID_ARGS"),
                                                   QStringLiteral("Window size must be positive and finite.")));
                return;
            }
            window->resize(static_cast<int>(qRound(width)),
                           static_cast<int>(qRound(height)));
            sendPlatformResponse(message,
                                 successEnvelopeSize(window->width(), window->height()));
            return;
        }

        if (method == QLatin1String("setMinSize")) {
            const auto widthIt = args.find(QStringLiteral("width"));
            const auto heightIt = args.find(QStringLiteral("height"));
            const double width = widthIt != args.end() ? widthIt->second : NAN;
            const double height = heightIt != args.end() ? heightIt->second : NAN;
            if (!std::isfinite(width) || !std::isfinite(height) || width < 0.0 ||
                height < 0.0 || width > kMaxWindowDimension ||
                height > kMaxWindowDimension) {
                sendPlatformResponse(message,
                                     errorEnvelope(QStringLiteral("INVALID_ARGS"),
                                                   QStringLiteral("Minimum size must be non-negative and finite.")));
                return;
            }
            window->setMinimumSize(QSize(static_cast<int>(qRound(width)),
                                         static_cast<int>(qRound(height))));
            sendPlatformResponse(message, successEnvelopeVoid());
            return;
        }

        if (method == QLatin1String("center")) {
            QScreen* screen = window->screen();
            if (!screen) screen = QGuiApplication::primaryScreen();
            if (!screen) {
                sendPlatformResponse(message,
                                     errorEnvelope(QStringLiteral("NO_SCREEN"),
                                                   QStringLiteral("No screen is available.")));
                return;
            }
            const QRect area = screen->availableGeometry();
            const QPoint topLeft(area.center().x() - window->width() / 2,
                                 area.center().y() - window->height() / 2);
            window->setPosition(topLeft);
            sendPlatformResponse(message, successEnvelopeVoid());
            return;
        }

        sendPlatformResponse(
            message,
            errorEnvelope(QStringLiteral("NO_SUCH_METHOD"),
                          QStringLiteral("No implementation for method '%1'.").arg(method)));
    }

    static void platformMessage(const FlutterPlatformMessage* message, void* userData) {
        auto* self = static_cast<Impl*>(userData);
        if (self) self->handlePlatformMessage(message);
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

thread_local QOpenGLContext* FlutterContext::Impl::tlsRenderContext = nullptr;
thread_local QOpenGLContext* FlutterContext::Impl::tlsResourceContext = nullptr;

FlutterContext::FlutterContext(QtWindow* window, QObject* parent)
    : QObject(parent), d(std::make_unique<Impl>(window, this)) {
    if (!window) return;
    connect(window, &QtWindow::metricsChanged, this, [this] { d->sendMetrics(); });
    connect(window, &QtWindow::pointerEvent, this,
        [this](double x, double y, int phase, int buttons, double scrollX, double scrollY) {
            d->sendPointer(x, y, phase, buttons, scrollX, scrollY);
        });
}

FlutterContext::~FlutterContext() { stop(); }

bool FlutterContext::start(const QString& assetsDirectory, const QString& icuDataPath) {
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
    // Dart MethodChannel bridge (implements the "qflutter/window" plugin channel).
    args.platform_message_callback = &Impl::platformMessage;
    // Route platform-thread tasks (including platform messages/MethodChannels)
    // through the Qt event loop. Without a platform task runner the engine
    // queues these tasks on its own internal message loop that nothing pumps.
    d->configureTaskRunners();
    args.custom_task_runners = &d->customTaskRunners;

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

void FlutterContext::stop() {
    if (!d) return;
    FlutterEngine eng = d->engine.exchange(nullptr, std::memory_order_acq_rel);
    if (!eng) return;
    d->shuttingDown.store(true, std::memory_order_release);
    {
        QMutexLocker locker(&d->taskMutex);
        d->pendingTasks.clear();
    }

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

bool FlutterContext::isRunning() const {
    return d && d->engine.load(std::memory_order_acquire) != nullptr;
}
