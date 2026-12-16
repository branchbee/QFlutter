#include "FlutterContext.h"
#include "QtWindow.h"
#include "log/log.h"

#include <QOpenGLContext>
#include <QOpenGLExtraFunctions>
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
#include <QHash>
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
#include <memory>

using namespace QFlutterLog;

namespace {

// The implicit view is assigned view id 0 by the embedder engine.
constexpr FlutterViewId kImplicitViewId = 0;
constexpr uint64_t kDefaultFrameIntervalNanos = 16'666'667ULL;
constexpr size_t kMaxWindowDimension = 100000;
constexpr int kDefaultWindowWidth = 900;
constexpr int kDefaultWindowHeight = 600;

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

struct ArgValue {
    enum class Type { Null, Number, String };
    Type type = Type::Null;
    double number = 0.0;
    QString string;
};

using ArgMap = std::map<QString, ArgValue>;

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

    // Reads the arguments value as a string -> (number|string) map. Null is
    // allowed and yields an empty map. Other container/value types are rejected.
    bool readArgs(ArgMap& out) {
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
            ArgValue value;
            const uint8_t valueType = u8();
            switch (valueType) {
            case kValueNull:
                value.type = ArgValue::Type::Null;
                break;
            case kValueTrue:
                value.type = ArgValue::Type::Number;
                value.number = 1.0;
                break;
            case kValueFalse:
                value.type = ArgValue::Type::Number;
                value.number = 0.0;
                break;
            case kValueInt32:
                value.type = ArgValue::Type::Number;
                value.number = static_cast<double>(static_cast<int32_t>(readLittle(4)));
                break;
            case kValueInt64:
                value.type = ArgValue::Type::Number;
                value.number = static_cast<double>(static_cast<int64_t>(readLittle(8)));
                break;
            case kValueFloat64:
                value.type = ArgValue::Type::Number;
                value.number = f64();
                break;
            case kValueString:
                value.type = ArgValue::Type::String;
                value.string = string();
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

QByteArray successEnvelopeNumber(double value) {
    StdWriter writer;
    writer.putU8(0);
    writer.putDouble(value);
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
    // One Flutter view backed by one native QtWindow. The implicit view 0 is
    // the main window passed to FlutterContext; additional views are created by
    // "createWindow" and registered with FlutterEngineAddView.
    struct ViewEntry {
        FlutterViewId viewId = kImplicitViewId;
        QtWindow* window = nullptr;
        bool added = false;
        bool removing = false;
        bool pointerAdded = false;
    };
    using ViewPtr = std::shared_ptr<ViewEntry>;

    // GPU resources backing a FlutterLayer rendered into an offscreen FBO.
    struct BackingStore {
        GLuint fbo = 0;
        GLuint texture = 0;
        GLuint depthStencil = 0;
        int width = 0;
        int height = 0;
    };

    struct AddViewRequest {
        Impl* self = nullptr;
        FlutterViewId viewId = kImplicitViewId;
    };

    struct RemoveViewRequest {
        Impl* self = nullptr;
        FlutterViewId viewId = kImplicitViewId;
    };

    Impl(QtWindow* window, QObject* owner) : window(window), owner(owner) {
        if (window) {
            auto entry = std::make_shared<ViewEntry>();
            entry->viewId = kImplicitViewId;
            entry->window = window;
            views.emplace(kImplicitViewId, entry);
            windowViews.insert(window, kImplicitViewId);
            window->setViewId(kImplicitViewId);
            attachWindow(window, kImplicitViewId, /*implicit=*/true);
            logD(kView) << "bound implicit view" << kImplicitViewId
                                << "to main window";
        }
    }

    QtWindow* window = nullptr;  // implicit view (main window)
    QObject* owner = nullptr;
    std::atomic<FlutterEngine> engine{nullptr};
    // Root context created on the GUI thread; render/resource contexts share with it.
    QOpenGLContext* shareContext = nullptr;
    QOffscreenSurface* resourceSurface = nullptr;
    // Offscreen surface the engine's render context is current on. Flutter
    // renders views into compositor backing stores (FBOs), then presentView()
    // switches the context to each window's surface to blit and swap.
    QOffscreenSurface* renderSurface = nullptr;
    std::atomic<bool> shuttingDown{false};

    QMutex viewsMutex;
    std::map<FlutterViewId, ViewPtr> views;
    QHash<QtWindow*, FlutterViewId> windowViews;
    FlutterViewId nextViewId = 1;

    // FlutterCompositor used for multi-view rendering.
    FlutterCompositor compositor{};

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
        if (!self) return false;
        if (!tlsRenderContext) {
            tlsRenderContext = self->createSharedContext();
            if (!tlsRenderContext) return false;
        }
        QSurface* surface = self->renderSurface
                                ? static_cast<QSurface*>(self->renderSurface)
                                : (self->resourceSurface
                                       ? static_cast<QSurface*>(self->resourceSurface)
                                       : nullptr);
        if (!surface) return false;
        return tlsRenderContext->makeCurrent(surface);
    }

    static bool clearCurrent(void*) {
        if (auto* ctx = QOpenGLContext::currentContext()) ctx->doneCurrent();
        return true;
    }

    // With a FlutterCompositor the engine hands finished frames back through
    // presentViewCallback(); the renderer's present hook is not used to swap
    // window buffers, but the embedder ABI still requires one of present /
    // present_with_info to be set.
    static bool present(void*) { return true; }

    static uint32_t fbo(void*) {
        // Backing stores are created by the compositor; the default target is
        // the root surface (unused while a compositor is installed).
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

    // --- Compositor callbacks (invoked on the engine raster thread with the
    // render context current) ------------------------------------------------

    static bool createBackingStore(const FlutterBackingStoreConfig* config,
                                   FlutterBackingStore* out, void* userData) {
        Q_UNUSED(userData);
        if (!config || !out) return false;
        QOpenGLContext* ctx = QOpenGLContext::currentContext();
        if (!ctx) return false;
        QOpenGLExtraFunctions* gl = ctx->extraFunctions();
        if (!gl) return false;

        const int width = static_cast<int>(config->size.width);
        const int height = static_cast<int>(config->size.height);
        if (width <= 0 || height <= 0) return false;

        GLuint texture = 0;
        GLuint fbo = 0;
        GLuint depthStencil = 0;

        gl->glGenTextures(1, &texture);
        gl->glBindTexture(GL_TEXTURE_2D, texture);
        gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        gl->glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA,
                         GL_UNSIGNED_BYTE, nullptr);
        gl->glBindTexture(GL_TEXTURE_2D, 0);

        gl->glGenFramebuffers(1, &fbo);
        gl->glBindFramebuffer(GL_FRAMEBUFFER, fbo);
        gl->glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                                   GL_TEXTURE_2D, texture, 0);

        gl->glGenRenderbuffers(1, &depthStencil);
        gl->glBindRenderbuffer(GL_RENDERBUFFER, depthStencil);
        gl->glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, width, height);
        gl->glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT,
                                      GL_RENDERBUFFER, depthStencil);
        gl->glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_STENCIL_ATTACHMENT,
                                      GL_RENDERBUFFER, depthStencil);

        const GLenum status = gl->glCheckFramebufferStatus(GL_FRAMEBUFFER);
        gl->glBindFramebuffer(GL_FRAMEBUFFER, 0);
        gl->glBindRenderbuffer(GL_RENDERBUFFER, 0);

        if (status != GL_FRAMEBUFFER_COMPLETE) {
            if (fbo) gl->glDeleteFramebuffers(1, &fbo);
            if (texture) gl->glDeleteTextures(1, &texture);
            if (depthStencil) gl->glDeleteRenderbuffers(1, &depthStencil);
            logW(kRender) << "compositor backing store FBO incomplete, size"
                                 << width << "x" << height << "status" << Qt::hex
                                 << status;
            return false;
        }

        auto* store = new BackingStore{fbo, texture, depthStencil, width, height};
        *out = FlutterBackingStore{};
        out->struct_size = sizeof(FlutterBackingStore);
        out->type = kFlutterBackingStoreTypeOpenGL;
        out->user_data = store;
        out->open_gl.type = kFlutterOpenGLTargetTypeFramebuffer;
        out->open_gl.framebuffer.target = GL_RGBA8;
        out->open_gl.framebuffer.name = fbo;
        out->open_gl.framebuffer.user_data = store;
        // Actual cleanup happens in collectBackingStore(), matching the ABI
        // contract: the destruction callback is a no-op placeholder.
        out->open_gl.framebuffer.destruction_callback = [](void*) {};
        return true;
    }

    static bool collectBackingStore(const FlutterBackingStore* renderer, void* userData) {
        Q_UNUSED(userData);
        if (!renderer) return true;
        if (renderer->type != kFlutterBackingStoreTypeOpenGL ||
            renderer->open_gl.type != kFlutterOpenGLTargetTypeFramebuffer) {
            return true;
        }
        auto* store = static_cast<BackingStore*>(
            renderer->open_gl.framebuffer.user_data);
        if (!store) return true;
        if (QOpenGLContext* ctx = QOpenGLContext::currentContext()) {
            if (QOpenGLExtraFunctions* gl = ctx->extraFunctions()) {
                if (store->fbo) gl->glDeleteFramebuffers(1, &store->fbo);
                if (store->texture) gl->glDeleteTextures(1, &store->texture);
                if (store->depthStencil) gl->glDeleteRenderbuffers(1, &store->depthStencil);
            }
        }
        delete store;
        return true;
    }

    // Blit the view's layers from the compositor FBOs into the native window's
    // default framebuffer and present. Runs on the engine raster thread.
    static bool presentView(const FlutterPresentViewInfo* info) {
        if (!info) return false;
        auto* self = static_cast<Impl*>(info->user_data);
        if (!self) return false;
        QOpenGLContext* ctx = QOpenGLContext::currentContext();
        if (!ctx) {
            logW(kRender) << "present_view: no current OpenGL context";
            return false;
        }
        QOpenGLExtraFunctions* gl = ctx->extraFunctions();

        // Keep the lock while presenting so the window cannot be destroyed by
        // the GUI thread until we are done using its surface.
        QMutexLocker locker(&self->viewsMutex);
        auto it = self->views.find(info->view_id);
        if (it == self->views.end() || !it->second || !it->second->window) {
            logD(kRender) << "present_view: ignoring frame for unknown view"
                                  << info->view_id;
            return true;  // frame for a view that is already gone
        }
        ViewEntry& entry = *it->second;
        if (entry.removing) {
            logD(kRender) << "present_view: ignoring frame for removing view"
                                  << info->view_id;
            return true;
        }
        QtWindow* win = entry.window;
        if (!win->isVisible() || !win->isExposed()) return true;

        if (!ctx->makeCurrent(win)) {
            logW(kRender) << "present_view: makeCurrent failed for view"
                                 << info->view_id;
            return false;
        }
        gl = ctx->extraFunctions();
        if (!gl) {
            logW(kRender) << "present_view: no OpenGL functions for view"
                                 << info->view_id;
            if (self->renderSurface) ctx->makeCurrent(self->renderSurface);
            return false;
        }

        const QSize physical = physicalSurfaceSize(win);
        if (physical.isEmpty()) {
            logD(kRender) << "present_view: empty surface for view"
                                  << info->view_id;
            if (self->renderSurface) ctx->makeCurrent(self->renderSurface);
            return true;
        }

        gl->glDisable(GL_SCISSOR_TEST);
        gl->glViewport(0, 0, physical.width(), physical.height());
        gl->glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
        gl->glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
        gl->glClear(GL_COLOR_BUFFER_BIT);

        for (size_t i = 0; i < info->layers_count; ++i) {
            const FlutterLayer* layer = info->layers ? info->layers[i] : nullptr;
            if (!layer || layer->type != kFlutterLayerContentTypeBackingStore ||
                !layer->backing_store) {
                continue;
            }
            const FlutterBackingStore* backing = layer->backing_store;
            if (backing->type != kFlutterBackingStoreTypeOpenGL ||
                backing->open_gl.type != kFlutterOpenGLTargetTypeFramebuffer) {
                continue;
            }
            auto* store = static_cast<BackingStore*>(
                backing->open_gl.framebuffer.user_data);
            if (!store) continue;

            const GLint dstX0 = static_cast<GLint>(std::lround(layer->offset.x));
            const GLint dstY0 = static_cast<GLint>(std::lround(layer->offset.y));
            const GLint dstX1 = dstX0 + static_cast<GLint>(std::lround(layer->size.width));
            const GLint dstY1 = dstY0 + static_cast<GLint>(std::lround(layer->size.height));

            gl->glBindFramebuffer(GL_READ_FRAMEBUFFER, store->fbo);
            gl->glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
            gl->glBlitFramebuffer(0, 0, store->width, store->height,
                                  dstX0, dstY0, dstX1, dstY1,
                                  GL_COLOR_BUFFER_BIT, GL_NEAREST);
        }
        gl->glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
        gl->glBindFramebuffer(GL_FRAMEBUFFER, 0);

        ctx->swapBuffers(win);
        // Restore the engine's offscreen surface for the next view / frame.
        if (self->renderSurface) ctx->makeCurrent(self->renderSurface);
        return true;
    }

    static void addViewCallback(const FlutterAddViewResult* result) {
        if (!result) return;
        auto* req = static_cast<AddViewRequest*>(result->user_data);
        if (!req) return;
        Impl* self = req->self;
        const FlutterViewId viewId = req->viewId;
        const bool added = result->added;
        delete req;
        if (!self || !self->owner) return;
        QMetaObject::invokeMethod(
            self->owner,
            [self, viewId, added] { self->onViewAdded(viewId, added); },
            Qt::QueuedConnection);
    }

    static void removeViewCallback(const FlutterRemoveViewResult* result) {
        if (!result) return;
        auto* req = static_cast<RemoveViewRequest*>(result->user_data);
        if (!req) return;
        Impl* self = req->self;
        const FlutterViewId viewId = req->viewId;
        const bool removed = result->removed;
        delete req;
        if (!self || !self->owner) return;
        QMetaObject::invokeMethod(
            self->owner,
            [self, viewId, removed] { self->onViewRemoved(viewId, removed); },
            Qt::QueuedConnection);
    }

    // --- Engine thread runners / vsync ---------------------------------------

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

    void configureCompositor() {
        compositor = {};
        compositor.struct_size = sizeof(FlutterCompositor);
        compositor.user_data = this;
        compositor.create_backing_store_callback = &Impl::createBackingStore;
        compositor.collect_backing_store_callback = &Impl::collectBackingStore;
        compositor.present_view_callback = &Impl::presentView;
        compositor.avoid_backing_store_cache = false;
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

    // --- Window / view lifecycle (GUI thread) --------------------------------

    static QSize physicalSurfaceSize(QtWindow* win) {
        if (!win) return {};
#ifdef Q_OS_WIN
        if (HWND hwnd = reinterpret_cast<HWND>(win->winId())) {
            RECT rc{};
            if (::GetClientRect(hwnd, &rc)) {
                const int w = rc.right - rc.left;
                const int h = rc.bottom - rc.top;
                if (w > 0 && h > 0) return QSize(w, h);
            }
        }
#endif
        const qreal dpr = win->devicePixelRatio();
        return QSize(qRound(win->width() * dpr), qRound(win->height() * dpr));
    }

    FlutterWindowMetricsEvent makeMetrics(QtWindow* win, FlutterViewId viewId) const {
        FlutterWindowMetricsEvent event{};
        event.struct_size = sizeof(event);
        const QSize physical = physicalSurfaceSize(win);
        event.width = static_cast<size_t>(qMax(1, physical.width()));
        event.height = static_cast<size_t>(qMax(1, physical.height()));
        event.pixel_ratio = win ? win->devicePixelRatio() : 1.0;
        event.view_id = viewId;
        return event;
    }

    ViewPtr findView(FlutterViewId viewId) {
        QMutexLocker locker(&viewsMutex);
        auto it = views.find(viewId);
        return it == views.end() ? nullptr : it->second;
    }

    QtWindow* windowForView(FlutterViewId viewId) {
        ViewPtr entry = findView(viewId);
        if (!entry || entry->removing) return nullptr;
        return entry->window;
    }

    void attachWindow(QtWindow* win, FlutterViewId viewId, bool implicit) {
        if (!win) return;
        connect(win, &QtWindow::metricsChanged, owner, [this, viewId, win] {
            sendMetrics(viewId, win);
        });
        connect(win, &QtWindow::pointerEvent, owner,
            [this, viewId, win](double x, double y, int phase, int buttons,
                                double scrollX, double scrollY) {
                sendPointer(viewId, win, x, y, phase, buttons, scrollX, scrollY);
            });
        connect(win, &QWindow::activeChanged, owner, [this, viewId, win] {
            sendFocus(viewId, win);
        });
        if (!implicit) {
            connect(win, &QtWindow::windowClosing, owner, [this, viewId] {
                logD(kView) << "window closing for view" << viewId;
                requestRemoveView(viewId);
            });
        }
    }

    void onViewAdded(FlutterViewId viewId, bool added) {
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
            QMutexLocker locker(&viewsMutex);
            entry->added = true;
        }
        logI(kView) << "view added" << viewId << "(window"
                           << entry->window->width() << "x"
                           << entry->window->height() << "logical)";
        sendMetrics(viewId, entry->window);
        sendFocus(viewId, entry->window);
    }

    void onViewRemoved(FlutterViewId viewId, bool removed) {
        if (!removed) {
            logW(kView) << "FlutterEngineRemoveView reported failure for view"
                               << viewId;
        } else {
            logI(kView) << "view removed" << viewId;
        }
        cleanupView(viewId);
    }

    void cleanupView(FlutterViewId viewId) {
        ViewPtr entry;
        {
            QMutexLocker locker(&viewsMutex);
            auto it = views.find(viewId);
            if (it != views.end()) {
                entry = it->second;
                views.erase(it);
            }
            if (entry && entry->window) windowViews.remove(entry->window);
        }
        if (entry && entry->window && entry->window != window) {
            QtWindow* win = entry->window;
            entry->window = nullptr;
            logI(kWindow) << "destroying secondary window for view" << viewId;
            win->hide();
            win->deleteLater();
        } else if (entry) {
            logD(kView) << "view state released" << viewId;
        }
    }

    void clearViewsForStop() {
        std::vector<QtWindow*> toDelete;
        {
            QMutexLocker locker(&viewsMutex);
            for (auto& kv : views) {
                ViewPtr& entry = kv.second;
                if (!entry) continue;
                if (kv.first == kImplicitViewId) {
                    entry->added = false;
                    entry->removing = false;
                    entry->pointerAdded = false;
                    continue;
                }
                if (entry->window && entry->window != window) {
                    toDelete.push_back(entry->window);
                    windowViews.remove(entry->window);
                    entry->window = nullptr;
                }
            }
            for (auto it = views.begin(); it != views.end();) {
                if (it->first == kImplicitViewId) {
                    ++it;
                } else {
                    it = views.erase(it);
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
            win->hide();
            win->deleteLater();
        }
    }

    FlutterViewId createWindow(int width, int height, const QString& title,
                               QString* errorCode, QString* errorMessage) {
        FlutterEngine eng = engine.load(std::memory_order_acquire);
        if (!eng) {
            logW(kView) << "cannot create view: engine is not running";
            if (errorCode) *errorCode = QStringLiteral("NO_ENGINE");
            if (errorMessage) *errorMessage = QStringLiteral("Flutter engine is not running.");
            return -1;
        }
        if (width <= 0 || height <= 0 || width > static_cast<int>(kMaxWindowDimension) ||
            height > static_cast<int>(kMaxWindowDimension)) {
            logW(kView) << "cannot create view: invalid size" << width << "x"
                               << height;
            if (errorCode) *errorCode = QStringLiteral("INVALID_ARGS");
            if (errorMessage) *errorMessage = QStringLiteral("Window size must be positive and finite.");
            return -1;
        }

        const FlutterViewId viewId = nextViewId++;
        auto* win = new QtWindow();
        win->setViewId(viewId);
        win->setTitle(title.isEmpty() ? QStringLiteral("QFlutter Window") : title);
        win->resize(width, height);
        logI(kView) << "creating view" << viewId << "window" << win->title()
                           << width << "x" << height;

        auto entry = std::make_shared<ViewEntry>();
        entry->viewId = viewId;
        entry->window = win;
        {
            QMutexLocker locker(&viewsMutex);
            views.emplace(viewId, entry);
            windowViews.insert(win, viewId);
        }
        attachWindow(win, viewId, /*implicit=*/false);
        win->show();

        FlutterWindowMetricsEvent metrics = makeMetrics(win, viewId);
        auto* req = new AddViewRequest{this, viewId};
        FlutterAddViewInfo info{};
        info.struct_size = sizeof(FlutterAddViewInfo);
        info.view_id = viewId;
        info.view_metrics = &metrics;
        info.user_data = req;
        info.add_view_callback = &Impl::addViewCallback;

        const FlutterEngineResult result = FlutterEngineAddView(eng, &info);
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

    void requestRemoveView(FlutterViewId viewId) {
        if (viewId == kImplicitViewId) {
            logW(kView) << "ignoring remove request for implicit view"
                               << kImplicitViewId;
            return;
        }
        FlutterEngine eng = engine.load(std::memory_order_acquire);
        if (!eng) {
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
            QMutexLocker locker(&viewsMutex);
            auto it = views.find(viewId);
            if (it == views.end()) return;
            if (it->second->removing) {
                logD(kView) << "view removal already pending for view"
                                    << viewId;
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
        info.remove_view_callback = &Impl::removeViewCallback;
        const FlutterEngineResult result = FlutterEngineRemoveView(eng, &info);
        if (result != kSuccess) {
            logW(kView) << "FlutterEngineRemoveView call failed for view"
                               << viewId << "result" << static_cast<int>(result);
            delete req;
            cleanupView(viewId);
        }
    }

    // --- Metrics / pointer / focus -------------------------------------------

    void sendMetrics(FlutterViewId viewId, QtWindow* win) {
        if (!win) return;
        FlutterEngine eng = engine.load(std::memory_order_acquire);
        if (!eng) return;
        {
            QMutexLocker locker(&viewsMutex);
            auto it = views.find(viewId);
            if (it == views.end() || !it->second || !it->second->added ||
                it->second->removing) {
                return;
            }
        }
        if (!win->isExposed()) return;
        const QSize physical = physicalSurfaceSize(win);
        if (physical.isEmpty()) return;
        FlutterWindowMetricsEvent event = makeMetrics(win, viewId);
        FlutterEngineSendWindowMetricsEvent(eng, &event);
    }

    void sendFocus(FlutterViewId viewId, QtWindow* win) {
        if (!win) return;
        FlutterEngine eng = engine.load(std::memory_order_acquire);
        if (!eng) return;
        {
            QMutexLocker locker(&viewsMutex);
            auto it = views.find(viewId);
            if (it == views.end() || !it->second || !it->second->added ||
                it->second->removing) {
                return;
            }
        }
        FlutterViewFocusEvent event{};
        event.struct_size = sizeof(event);
        event.view_id = viewId;
        event.state = win->isActive() ? kFocused : kUnfocused;
        event.direction = kUndefined;
        FlutterEngineSendViewFocusEvent(eng, &event);
    }

    void sendPointer(FlutterViewId viewId, QtWindow* win, double x, double y,
                     int phase, int buttons, double scrollX, double scrollY) {
        FlutterEngine eng = engine.load(std::memory_order_acquire);
        if (!eng || !win) return;

        ViewPtr entry = findView(viewId);
        if (!entry || entry->removing) return;
        {
            QMutexLocker locker(&viewsMutex);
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
            FlutterEngineSendPointerEvent(eng, &event, 1);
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

    // --- MethodChannel: qflutter/window --------------------------------------

    // Platform message callback for Dart MethodChannels. The Embedder invokes
    // this on the thread that called FlutterEngineRun (the GUI thread here), so
    // creating/destroying QWindows and resizing them directly is safe.
    void handlePlatformMessage(const FlutterPlatformMessage* message) {
        if (!message || !message->channel) return;
        const QByteArray channel(message->channel);
        if (channel != "qflutter/window") {
            // Unhandled system channels (flutter/platform, flutter/keyboard, ...)
            // are answered with an empty reply so Dart sees a missing plugin
            // rather than a malformed envelope.
            logD(kPlatform) << "unhandled platform channel" << channel;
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
        ArgMap args;
        if (!reader.readArgs(args) || !reader.atEnd()) {
            sendPlatformResponse(message, errorEnvelope(QStringLiteral("BAD_ARGS"),
                                                        QStringLiteral("Malformed arguments.")));
            return;
        }

        auto numberArg = [&args](const QString& key, double fallback) -> double {
            const auto it = args.find(key);
            if (it == args.end() || it->second.type != ArgValue::Type::Number) return fallback;
            return it->second.number;
        };
        auto hasNumberArg = [&args](const QString& key) -> bool {
            const auto it = args.find(key);
            return it != args.end() && it->second.type == ArgValue::Type::Number &&
                   std::isfinite(it->second.number);
        };
        auto targetViewId = [&]() -> FlutterViewId {
            const double id = numberArg(QStringLiteral("viewId"),
                                        static_cast<double>(kImplicitViewId));
            if (!std::isfinite(id)) return kImplicitViewId;
            return static_cast<FlutterViewId>(std::llround(id));
        };

        logD(kPlatform) << "method call" << method << "viewId"
                                << targetViewId();

        if (method == QLatin1String("getSize")) {
            QtWindow* win = windowForView(targetViewId());
            if (!win) {
                logW(kPlatform) << "getSize: no window for view"
                                       << targetViewId();
                sendPlatformResponse(message, errorEnvelope(
                    QStringLiteral("NO_SUCH_WINDOW"),
                    QStringLiteral("The requested window does not exist.")));
                return;
            }
            sendPlatformResponse(message,
                                 successEnvelopeSize(win->width(), win->height()));
            return;
        }

        if (method == QLatin1String("setSize")) {
            QtWindow* win = windowForView(targetViewId());
            if (!win) {
                logW(kPlatform) << "setSize: no window for view"
                                       << targetViewId();
                sendPlatformResponse(message, errorEnvelope(
                    QStringLiteral("NO_SUCH_WINDOW"),
                    QStringLiteral("The requested window does not exist.")));
                return;
            }
            const double width = numberArg(QStringLiteral("width"), NAN);
            const double height = numberArg(QStringLiteral("height"), NAN);
            if (!std::isfinite(width) || !std::isfinite(height) || width <= 0.0 ||
                height <= 0.0 || width > kMaxWindowDimension ||
                height > kMaxWindowDimension) {
                logW(kPlatform) << "setSize: invalid size" << width << "x"
                                       << height;
                sendPlatformResponse(message,
                                     errorEnvelope(QStringLiteral("INVALID_ARGS"),
                                                   QStringLiteral("Window size must be positive and finite.")));
                return;
            }
            logD(kPlatform) << "resizing view" << targetViewId() << "to"
                                    << width << "x" << height;
            win->resize(static_cast<int>(qRound(width)),
                        static_cast<int>(qRound(height)));
            sendPlatformResponse(message,
                                 successEnvelopeSize(win->width(), win->height()));
            return;
        }

        if (method == QLatin1String("setMinSize")) {
            QtWindow* win = windowForView(targetViewId());
            if (!win) {
                logW(kPlatform) << "setMinSize: no window for view"
                                       << targetViewId();
                sendPlatformResponse(message, errorEnvelope(
                    QStringLiteral("NO_SUCH_WINDOW"),
                    QStringLiteral("The requested window does not exist.")));
                return;
            }
            const double width = numberArg(QStringLiteral("width"), NAN);
            const double height = numberArg(QStringLiteral("height"), NAN);
            if (!std::isfinite(width) || !std::isfinite(height) || width < 0.0 ||
                height < 0.0 || width > kMaxWindowDimension ||
                height > kMaxWindowDimension) {
                logW(kPlatform) << "setMinSize: invalid size" << width << "x"
                                       << height;
                sendPlatformResponse(message,
                                     errorEnvelope(QStringLiteral("INVALID_ARGS"),
                                                   QStringLiteral("Minimum size must be non-negative and finite.")));
                return;
            }
            logD(kPlatform) << "setting minimum size of view" << targetViewId()
                                    << "to" << width << "x" << height;
            win->setMinimumSize(QSize(static_cast<int>(qRound(width)),
                                      static_cast<int>(qRound(height))));
            sendPlatformResponse(message, successEnvelopeVoid());
            return;
        }

        if (method == QLatin1String("center")) {
            QtWindow* win = windowForView(targetViewId());
            if (!win) {
                logW(kPlatform) << "center: no window for view"
                                       << targetViewId();
                sendPlatformResponse(message, errorEnvelope(
                    QStringLiteral("NO_SUCH_WINDOW"),
                    QStringLiteral("The requested window does not exist.")));
                return;
            }
            QScreen* screen = win->screen();
            if (!screen) screen = QGuiApplication::primaryScreen();
            if (!screen) {
                logW(kPlatform) << "center: no screen available";
                sendPlatformResponse(message,
                                     errorEnvelope(QStringLiteral("NO_SCREEN"),
                                                   QStringLiteral("No screen is available.")));
                return;
            }
            const QRect area = screen->availableGeometry();
            const QPoint topLeft(area.center().x() - win->width() / 2,
                                 area.center().y() - win->height() / 2);
            logD(kPlatform) << "centering view" << targetViewId() << "at"
                                    << topLeft;
            win->setPosition(topLeft);
            sendPlatformResponse(message, successEnvelopeVoid());
            return;
        }

        if (method == QLatin1String("createWindow")) {
            const double width = numberArg(QStringLiteral("width"),
                                           static_cast<double>(kDefaultWindowWidth));
            const double height = numberArg(QStringLiteral("height"),
                                            static_cast<double>(kDefaultWindowHeight));
            QString title = QStringLiteral("QFlutter Window");
            const auto titleIt = args.find(QStringLiteral("title"));
            if (titleIt != args.end() && titleIt->second.type == ArgValue::Type::String &&
                !titleIt->second.string.isEmpty()) {
                title = titleIt->second.string;
            }
            if (!std::isfinite(width) || !std::isfinite(height)) {
                logW(kPlatform) << "createWindow: invalid size" << width << "x"
                                       << height;
                sendPlatformResponse(message, errorEnvelope(
                    QStringLiteral("INVALID_ARGS"),
                    QStringLiteral("Window size must be positive and finite.")));
                return;
            }
            QString errorCode;
            QString errorMessage;
            const FlutterViewId viewId = createWindow(
                static_cast<int>(qRound(width)), static_cast<int>(qRound(height)),
                title, &errorCode, &errorMessage);
            if (viewId < 0) {
                logW(kPlatform) << "createWindow failed:" << errorCode
                                       << errorMessage;
                sendPlatformResponse(message, errorEnvelope(errorCode, errorMessage));
                return;
            }
            sendPlatformResponse(message, successEnvelopeNumber(static_cast<double>(viewId)));
            return;
        }

        if (method == QLatin1String("closeWindow")) {
            if (!hasNumberArg(QStringLiteral("viewId"))) {
                logW(kPlatform) << "closeWindow: missing numeric viewId";
                sendPlatformResponse(message, errorEnvelope(
                    QStringLiteral("INVALID_ARGS"),
                    QStringLiteral("closeWindow requires a numeric viewId.")));
                return;
            }
            const FlutterViewId viewId = targetViewId();
            if (viewId == kImplicitViewId) {
                logW(kPlatform) << "closeWindow: refusing to close implicit view";
                sendPlatformResponse(message, errorEnvelope(
                    QStringLiteral("CANNOT_CLOSE_IMPLICIT"),
                    QStringLiteral("The implicit view cannot be closed.")));
                return;
            }
            if (!windowForView(viewId)) {
                logW(kPlatform) << "closeWindow: no window for view" << viewId;
                sendPlatformResponse(message, errorEnvelope(
                    QStringLiteral("NO_SUCH_WINDOW"),
                    QStringLiteral("The requested window does not exist.")));
                return;
            }
            requestRemoveView(viewId);
            sendPlatformResponse(message, successEnvelopeVoid());
            return;
        }

        logW(kPlatform) << "unknown method" << method << "on qflutter/window";

        sendPlatformResponse(
            message,
            errorEnvelope(QStringLiteral("NO_SUCH_METHOD"),
                          QStringLiteral("No implementation for method '%1'.").arg(method)));
    }

    static void platformMessage(const FlutterPlatformMessage* message, void* userData) {
        auto* self = static_cast<Impl*>(userData);
        if (self) self->handlePlatformMessage(message);
    }
};

thread_local QOpenGLContext* FlutterContext::Impl::tlsRenderContext = nullptr;
thread_local QOpenGLContext* FlutterContext::Impl::tlsResourceContext = nullptr;

FlutterContext::FlutterContext(QtWindow* window, QObject* parent)
    : QObject(parent), d(std::make_unique<Impl>(window, this)) {}

FlutterContext::~FlutterContext() { stop(); }

bool FlutterContext::start(const QString& assetsDirectory, const QString& icuDataPath) {
    if (d->engine.load(std::memory_order_acquire)) {
        logD(kEngine) << "start ignored: engine is already running";
        return true;
    }
    if (!d->window || !d->window->isExposed()) {
        logW(kEngine) << "cannot start: QWindow must be exposed first";
        return false;
    }

    logI(kEngine) << "starting engine";
    logD(kEngine) << "assets:" << assetsDirectory << "icu:" << icuDataPath;
    d->shuttingDown.store(false, std::memory_order_release);

    // Create a root context on the GUI thread; render/resource threads create
    // contexts in the same share group.
    d->shareContext = new QOpenGLContext();
    d->shareContext->setFormat(d->window->requestedFormat());
    if (!d->shareContext->create() || !d->shareContext->makeCurrent(d->window)) {
        logW(kEngine) << "failed to create OpenGL share context";
        delete d->shareContext;
        d->shareContext = nullptr;
        return false;
    }
    d->shareContext->doneCurrent();
    logD(kEngine) << "created shared OpenGL context";

    auto makeOffscreenSurface = [this]() -> QOffscreenSurface* {
        auto* surface = new QOffscreenSurface();
        surface->setFormat(d->window->requestedFormat());
        surface->create();
        if (!surface->isValid()) {
            delete surface;
            return nullptr;
        }
        return surface;
    };

    d->resourceSurface = makeOffscreenSurface();
    if (!d->resourceSurface) {
        logW(kEngine) << "failed to create offscreen surface for resource context";
        delete d->shareContext;
        d->shareContext = nullptr;
        return false;
    }
    d->renderSurface = makeOffscreenSurface();
    if (!d->renderSurface) {
        logW(kEngine) << "failed to create offscreen surface for render context";
        delete d->resourceSurface;
        d->resourceSurface = nullptr;
        delete d->shareContext;
        d->shareContext = nullptr;
        return false;
    }
    logD(kEngine) << "offscreen surfaces ready (resource + render)";

    FlutterRendererConfig renderer{};
    renderer.type = kOpenGL;
    renderer.open_gl.struct_size = sizeof(FlutterOpenGLRendererConfig);
    renderer.open_gl.make_current = &Impl::makeCurrent;
    renderer.open_gl.clear_current = &Impl::clearCurrent;
    renderer.open_gl.present = &Impl::present;
    renderer.open_gl.fbo_callback = &Impl::fbo;
    renderer.open_gl.make_resource_current = &Impl::makeResourceCurrent;
    renderer.open_gl.gl_proc_resolver = &Impl::resolveGL;

    d->configureCompositor();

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
    // Multi-view compositor: engine renders each view into an offscreen FBO
    // and asks us to present it through presentViewCallback().
    args.compositor = &d->compositor;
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
        logE(kEngine) << "FlutterEngineInitialize failed:" << static_cast<int>(result)
                             << "(check --assets points to flutter_assets and --icu to icudtl.dat)";
        delete d->renderSurface;
        d->renderSurface = nullptr;
        delete d->resourceSurface;
        d->resourceSurface = nullptr;
        delete d->shareContext;
        d->shareContext = nullptr;
        return false;
    }
    d->engine.store(engine, std::memory_order_release);
    logD(kEngine) << "engine handle acquired, running FlutterEngineRunInitialized";

    result = FlutterEngineRunInitialized(engine);
    if (result != kSuccess) {
        logE(kEngine) << "FlutterEngineRunInitialized failed:" << static_cast<int>(result);
        d->engine.store(nullptr, std::memory_order_release);
        FlutterEngineShutdown(engine);
        delete d->renderSurface;
        d->renderSurface = nullptr;
        delete d->resourceSurface;
        d->resourceSurface = nullptr;
        delete d->shareContext;
        d->shareContext = nullptr;
        return false;
    }

    // The implicit view (id 0) is created by the engine at startup. Mark it
    // usable and push the initial metrics of the main window.
    {
        FlutterContext::Impl::ViewPtr mainView = d->findView(kImplicitViewId);
        if (mainView) {
            QMutexLocker locker(&d->viewsMutex);
            mainView->added = true;
            mainView->removing = false;
            mainView->pointerAdded = false;
        }
    }
    d->sendMetrics(kImplicitViewId, d->window);
    logI(kEngine) << "engine started (implicit view" << kImplicitViewId
                         << "ready)";
    return true;
}

void FlutterContext::stop() {
    if (!d) return;
    FlutterEngine eng = d->engine.exchange(nullptr, std::memory_order_acq_rel);
    if (!eng) {
        logD(kEngine) << "stop ignored: engine is not running";
        return;
    }
    logI(kEngine) << "stopping engine";
    d->shuttingDown.store(true, std::memory_order_release);
    {
        QMutexLocker locker(&d->taskMutex);
        d->pendingTasks.clear();
    }

    FlutterEngineShutdown(eng);
    logD(kEngine) << "FlutterEngineShutdown completed, releasing views and GL resources";

    d->clearViewsForStop();
    if (d->renderSurface) {
        delete d->renderSurface;
        d->renderSurface = nullptr;
    }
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
    logI(kEngine) << "engine stopped";
}

bool FlutterContext::isRunning() const {
    return d && d->engine.load(std::memory_order_acquire) != nullptr;
}
