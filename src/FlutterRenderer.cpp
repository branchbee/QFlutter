#include "FlutterRenderer.h"
#include "FlutterEngineManager.h"
#include "FlutterViewManager.h"
#include "QtWindow.h"
#include "TextureManager.h"
#include "log/log.h"

#include <QOffscreenSurface>
#include <QOpenGLContext>
#include <QOpenGLExtraFunctions>
#include <QSize>
#include <QSurfaceFormat>
#include <QWindow>

#include <cmath>

using namespace QFlutterLog;

thread_local QOpenGLContext* FlutterRenderer::s_renderContext = nullptr;
thread_local QOpenGLContext* FlutterRenderer::s_resourceContext = nullptr;

FlutterRenderer::FlutterRenderer() {
    m_compositor = {};
    m_compositor.struct_size = sizeof(FlutterCompositor);
    m_compositor.user_data = this;
    m_compositor.create_backing_store_callback = &FlutterRenderer::createBackingStoreCallback;
    m_compositor.collect_backing_store_callback = &FlutterRenderer::collectBackingStoreCallback;
    m_compositor.present_view_callback = &FlutterRenderer::presentViewCallback;
    m_compositor.avoid_backing_store_cache = false;
}

FlutterRenderer::~FlutterRenderer() {
    shutdown();
}

bool FlutterRenderer::initialize(QWindow* mainWindow) {
    if (!mainWindow) return false;
    if (m_shareContext && m_resourceSurface && m_renderSurface) return true;

    QSurfaceFormat format = mainWindow->requestedFormat();
    // Frame pacing is owned solely by FlutterVsyncScheduler (display refresh
    // timer). Ask for a non-blocking swap (interval 0) so swapBuffers() never
    // blocks on the driver's vertical blank - otherwise timer vsync plus a
    // blocking swap would double-throttle frames and stall present whenever the
    // timer cadence differs from the monitor refresh. Child contexts inherit
    // this format, so the presentation context in presentView() is covered too.
    format.setSwapInterval(0);

    // Create a root context on the GUI thread; render/resource threads create
    // contexts in the same share group.
    m_shareContext = new QOpenGLContext();
    m_shareContext->setFormat(format);
    if (!m_shareContext->create() || !m_shareContext->makeCurrent(mainWindow)) {
        logW(kRender) << "failed to create OpenGL share context";
        shutdown();
        return false;
    }
    m_shareContext->doneCurrent();
    logD(kRender) << "created shared OpenGL context";

    m_resourceSurface = createOffscreenSurface(format);
    if (!m_resourceSurface) {
        logW(kRender) << "failed to create offscreen surface for resource context";
        shutdown();
        return false;
    }
    m_renderSurface = createOffscreenSurface(format);
    if (!m_renderSurface) {
        logW(kRender) << "failed to create offscreen surface for render context";
        shutdown();
        return false;
    }
    // Small offscreen surface used by the GUI/shared context for texture and
    // framebuffer cleanup (snapshot cache) without touching the engine's
    // render/resource surfaces.
    m_guiSurface = createOffscreenSurface(format);
    if (!m_guiSurface) {
        logW(kRender) << "failed to create offscreen surface for gui context";
        shutdown();
        return false;
    }
    logD(kRender) << "offscreen surfaces ready (resource + render + gui)";
    return true;
}

void FlutterRenderer::shutdown() {
    {
        std::lock_guard<std::mutex> lock(m_presentMutex);
        if (m_shareContext && m_guiSurface && m_shareContext->makeCurrent(m_guiSurface)) {
            for (auto& kv : m_snapshots) {
                ViewSnapshot& snap = kv.second;
                if (snap.uiFbo) {
                    if (QOpenGLExtraFunctions* gl = m_shareContext->extraFunctions()) {
                        gl->glDeleteFramebuffers(1, &snap.uiFbo);
                    }
                    snap.uiFbo = 0;
                }
                if (snap.texture) {
                    if (QOpenGLExtraFunctions* gl = m_shareContext->extraFunctions()) {
                        gl->glDeleteTextures(1, &snap.texture);
                    }
                    snap.texture = 0;
                }
                // readySync was created in the raster context; drop the handle.
                snap.readySync = nullptr;
            }
            m_shareContext->doneCurrent();
        }
        m_snapshots.clear();
    }
    delete m_guiSurface;
    m_guiSurface = nullptr;
    delete m_renderSurface;
    m_renderSurface = nullptr;
    delete m_resourceSurface;
    m_resourceSurface = nullptr;
    if (m_shareContext) {
        m_shareContext->doneCurrent();
        delete m_shareContext;
        m_shareContext = nullptr;
    }
}

FlutterRendererConfig FlutterRenderer::rendererConfig() const {
    FlutterRendererConfig config{};
    config.type = kOpenGL;
    config.open_gl.struct_size = sizeof(FlutterOpenGLRendererConfig);
    config.open_gl.make_current = &FlutterRenderer::makeCurrentCallback;
    config.open_gl.clear_current = &FlutterRenderer::clearCurrentCallback;
    config.open_gl.present = &FlutterRenderer::presentCallback;
    config.open_gl.fbo_callback = &FlutterRenderer::fboCallback;
    config.open_gl.make_resource_current = &FlutterRenderer::makeResourceCurrentCallback;
    config.open_gl.gl_proc_resolver = &FlutterRenderer::resolveGLCallback;
    config.open_gl.gl_external_texture_frame_callback = &TextureManager::frameCallback;
    return config;
}

bool FlutterRenderer::makeRenderContextCurrent() {
    return makeCurrent();
}

void FlutterRenderer::deleteTexture(unsigned int texture) {
    if (!texture || !m_shareContext || !m_guiSurface) return;
    std::lock_guard<std::mutex> lock(m_presentMutex);
    if (!m_shareContext || !m_guiSurface) return;
    if (!m_shareContext->makeCurrent(m_guiSurface)) return;
    if (QOpenGLExtraFunctions* gl = m_shareContext->extraFunctions()) {
        GLuint name = texture;
        gl->glDeleteTextures(1, &name);
    }
    m_shareContext->doneCurrent();
}

QOffscreenSurface* FlutterRenderer::createOffscreenSurface(const QSurfaceFormat& format) const {
    auto* surface = new QOffscreenSurface();
    surface->setFormat(format);
    surface->create();
    if (!surface->isValid()) {
        delete surface;
        return nullptr;
    }
    return surface;
}

QOpenGLContext* FlutterRenderer::createSharedContext() const {
    auto* ctx = new QOpenGLContext();
    ctx->setFormat(m_shareContext->format());
    ctx->setShareContext(m_shareContext);
    if (!ctx->create()) {
        delete ctx;
        return nullptr;
    }
    return ctx;
}

bool FlutterRenderer::makeCurrent() {
    if (!s_renderContext) {
        s_renderContext = createSharedContext();
        if (!s_renderContext) return false;
    }
    QSurface* surface = m_renderSurface
                            ? static_cast<QSurface*>(m_renderSurface)
                            : (m_resourceSurface ? static_cast<QSurface*>(m_resourceSurface)
                                                 : nullptr);
    if (!surface) return false;
    return s_renderContext->makeCurrent(surface);
}

bool FlutterRenderer::makeResourceCurrent() {
    if (!m_resourceSurface || !m_shareContext) return false;
    if (!s_resourceContext) {
        s_resourceContext = createSharedContext();
        if (!s_resourceContext) return false;
    }
    return s_resourceContext->makeCurrent(m_resourceSurface);
}

bool FlutterRenderer::makeCurrentCallback(void* userData) {
    auto* baton = static_cast<FlutterEngineBaton*>(userData);
    FlutterRenderer* self = baton ? baton->renderer : nullptr;
    return self && self->makeCurrent();
}

bool FlutterRenderer::clearCurrentCallback(void* userData) {
    Q_UNUSED(userData);
    if (auto* ctx = QOpenGLContext::currentContext()) ctx->doneCurrent();
    return true;
}

bool FlutterRenderer::presentCallback(void* userData) {
    Q_UNUSED(userData);
    // With a FlutterCompositor the engine hands finished frames back through
    // present_view_callback(); the renderer's present hook does not swap window
    // buffers, but the embedder ABI still requires one of present /
    // present_with_info to be set.
    return true;
}

uint32_t FlutterRenderer::fboCallback(void* userData) {
    Q_UNUSED(userData);
    // Backing stores are created by the compositor; the default target is the
    // root surface (unused while a compositor is installed).
    return 0;
}

bool FlutterRenderer::makeResourceCurrentCallback(void* userData) {
    auto* baton = static_cast<FlutterEngineBaton*>(userData);
    FlutterRenderer* self = baton ? baton->renderer : nullptr;
    return self && self->makeResourceCurrent();
}

void* FlutterRenderer::resolveGLCallback(void* userData, const char* name) {
    Q_UNUSED(userData);
    auto* ctx = QOpenGLContext::currentContext();
    if (!ctx || !name) return nullptr;
    return reinterpret_cast<void*>(ctx->getProcAddress(QByteArray(name)));
}

// --- Compositor -------------------------------------------------------------

bool FlutterRenderer::createBackingStoreCallback(const FlutterBackingStoreConfig* config,
                                                 FlutterBackingStore* out,
                                                 void* userData) {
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
                      << width << "x" << height << "status" << Qt::hex << status;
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

bool FlutterRenderer::collectBackingStoreCallback(const FlutterBackingStore* renderer,
                                                  void* userData) {
    Q_UNUSED(userData);
    if (!renderer) return true;
    if (renderer->type != kFlutterBackingStoreTypeOpenGL ||
        renderer->open_gl.type != kFlutterOpenGLTargetTypeFramebuffer) {
        return true;
    }
    auto* store = static_cast<BackingStore*>(renderer->open_gl.framebuffer.user_data);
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

bool FlutterRenderer::presentViewCallback(const FlutterPresentViewInfo* info) {
    if (!info) return false;
    auto* self = static_cast<FlutterRenderer*>(info->user_data);
    return self && self->presentView(info);
}

bool FlutterRenderer::presentView(const FlutterPresentViewInfo* info) {
    if (!info) return false;
    QOpenGLContext* ctx = QOpenGLContext::currentContext();
    if (!ctx) {
        logW(kRender) << "present_view: no current OpenGL context";
        return false;
    }
    if (!m_views) return true;

    bool ok = true;
    // Keep the view table locked while presenting so the window cannot be
    // destroyed by the GUI thread until we are done using its surface.
    const bool found = m_views->withViewWindow(info->view_id, [&](QtWindow* win) {
        if (!win->isVisible() || !win->isExposed()) return;

        std::lock_guard<std::mutex> presentLock(m_presentMutex);
        if (!ctx->makeCurrent(win)) {
            logW(kRender) << "present_view: makeCurrent failed for view" << info->view_id;
            ok = false;
            return;
        }
        QOpenGLExtraFunctions* gl = ctx->extraFunctions();
        if (!gl) {
            logW(kRender) << "present_view: no OpenGL functions for view" << info->view_id;
            if (m_renderSurface) ctx->makeCurrent(m_renderSurface);
            ok = false;
            return;
        }

        const QSize physical = win->physicalPixelSize();
        if (physical.isEmpty()) {
            logD(kRender) << "present_view: empty surface for view" << info->view_id;
            if (m_renderSurface) ctx->makeCurrent(m_renderSurface);
            return;
        }

        gl->glDisable(GL_SCISSOR_TEST);
        gl->glViewport(0, 0, physical.width(), physical.height());
        gl->glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
        gl->glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
        gl->glClear(GL_COLOR_BUFFER_BIT);

        // Flutter renders layers for the view metrics that were current when
        // the frame was produced. While the user drags a window border the
        // native window is already larger than that frame, so a 1:1 blit
        // leaves the newly exposed edges untouched (black) until the engine
        // catches up. For the common single full-view layer, stretch the last
        // frame over the whole window during such a transient mismatch; once
        // the engine renders at the new size the blit is 1:1 again.
        int contentLayers = 0;
        for (size_t i = 0; i < info->layers_count; ++i) {
            const FlutterLayer* layer = info->layers ? info->layers[i] : nullptr;
            if (!layer || layer->type != kFlutterLayerContentTypeBackingStore ||
                !layer->backing_store) {
                continue;
            }
            const FlutterBackingStore* backing = layer->backing_store;
            if (backing->type == kFlutterBackingStoreTypeOpenGL &&
                backing->open_gl.type == kFlutterOpenGLTargetTypeFramebuffer) {
                ++contentLayers;
            }
        }
        const bool singleLayer = contentLayers == 1;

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

            GLint dstX0 = static_cast<GLint>(std::lround(layer->offset.x));
            GLint dstY0 = static_cast<GLint>(std::lround(layer->offset.y));
            GLint dstX1 = dstX0 + static_cast<GLint>(std::lround(layer->size.width));
            GLint dstY1 = dstY0 + static_cast<GLint>(std::lround(layer->size.height));
            if (singleLayer &&
                (dstX0 > 0 || dstY0 > 0 || dstX1 < physical.width() ||
                 dstY1 < physical.height())) {
                dstX0 = 0;
                dstY0 = 0;
                dstX1 = physical.width();
                dstY1 = physical.height();
            }

            gl->glBindFramebuffer(GL_READ_FRAMEBUFFER, store->fbo);
            gl->glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
            gl->glBlitFramebuffer(0, 0, store->width, store->height,
                                  dstX0, dstY0, dstX1, dstY1,
                                  GL_COLOR_BUFFER_BIT, GL_NEAREST);
        }
        gl->glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
        gl->glBindFramebuffer(GL_FRAMEBUFFER, 0);

        // Keep a snapshot of what is being presented so a resize event can
        // repaint the window immediately with the last frame (stretched) while
        // the engine renders the new-size frame.
        captureSnapshot(info->view_id, ctx, physical.width(), physical.height());

        ctx->swapBuffers(win);
        // Restore the engine's offscreen surface for the next view / frame.
        if (m_renderSurface) ctx->makeCurrent(m_renderSurface);
    });

    if (!found) {
        logD(kRender) << "present_view: ignoring frame for unknown or removing view"
                      << info->view_id;
        return true;  // frame for a view that is already gone or being removed
    }
    return ok;
}


// --- Last-frame snapshot (resize flicker hiding) -----------------------------

void FlutterRenderer::captureSnapshot(FlutterViewId viewId, QOpenGLContext* ctx,
                                      int width, int height) {
    if (!ctx || width <= 0 || height <= 0) return;
    QOpenGLExtraFunctions* gl = ctx->extraFunctions();
    if (!gl) return;

    ViewSnapshot& snap = m_snapshots[viewId];
    if (snap.texture == 0 || snap.width != width || snap.height != height) {
        if (snap.readySync) {
            gl->glDeleteSync(snap.readySync);
            snap.readySync = nullptr;
        }
        if (snap.texture) gl->glDeleteTextures(1, &snap.texture);
        gl->glGenTextures(1, &snap.texture);
        gl->glBindTexture(GL_TEXTURE_2D, snap.texture);
        gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        gl->glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA,
                         GL_UNSIGNED_BYTE, nullptr);
        snap.width = width;
        snap.height = height;
        ++snap.generation;
    }

    // Copy the freshly composited back buffer (the default framebuffer with
    // all layers drawn) into the snapshot texture.
    gl->glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
    gl->glBindTexture(GL_TEXTURE_2D, snap.texture);
    gl->glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, width, height);
    gl->glBindTexture(GL_TEXTURE_2D, 0);

    if (snap.readySync) gl->glDeleteSync(snap.readySync);
    snap.readySync = gl->glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
    gl->glFlush();
}

void FlutterRenderer::presentCachedView(FlutterViewId viewId, QtWindow* window) {
    if (!window || !m_shareContext) return;
    if (!window->isVisible() || !window->isExposed()) return;
    const QSize physical = window->physicalPixelSize();
    if (physical.isEmpty()) return;

    std::lock_guard<std::mutex> lock(m_presentMutex);
    auto it = m_snapshots.find(viewId);
    if (it == m_snapshots.end()) return;
    ViewSnapshot& snap = it->second;
    if (!snap.texture || snap.width <= 0 || snap.height <= 0) return;

    if (!m_shareContext->makeCurrent(window)) return;
    QOpenGLExtraFunctions* gl = m_shareContext->extraFunctions();
    if (!gl) {
        m_shareContext->doneCurrent();
        return;
    }

    if (snap.uiFbo == 0 || snap.uiFboGeneration != snap.generation) {
        if (snap.uiFbo) gl->glDeleteFramebuffers(1, &snap.uiFbo);
        gl->glGenFramebuffers(1, &snap.uiFbo);
        gl->glBindFramebuffer(GL_FRAMEBUFFER, snap.uiFbo);
        gl->glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                                   GL_TEXTURE_2D, snap.texture, 0);
        const GLenum status = gl->glCheckFramebufferStatus(GL_FRAMEBUFFER);
        if (status != GL_FRAMEBUFFER_COMPLETE) {
            logW(kRender) << "snapshot FBO incomplete, status" << Qt::hex << status;
            gl->glBindFramebuffer(GL_FRAMEBUFFER, 0);
            gl->glDeleteFramebuffers(1, &snap.uiFbo);
            snap.uiFbo = 0;
            m_shareContext->doneCurrent();
            return;
        }
        snap.uiFboGeneration = snap.generation;
    }

    // Wait on the GPU (without blocking the GUI thread) until the raster
    // thread's copy into the snapshot texture has completed.
    if (snap.readySync) gl->glWaitSync(snap.readySync, 0, GL_TIMEOUT_IGNORED);

    gl->glDisable(GL_SCISSOR_TEST);
    gl->glViewport(0, 0, physical.width(), physical.height());
    gl->glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
    gl->glBindFramebuffer(GL_READ_FRAMEBUFFER, snap.uiFbo);
    gl->glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    gl->glClear(GL_COLOR_BUFFER_BIT);
    // Stretch the old frame over the whole new window: no black edges while
    // the engine catches up with the new view metrics.
    gl->glBlitFramebuffer(0, 0, snap.width, snap.height, 0, 0,
                          physical.width(), physical.height(),
                          GL_COLOR_BUFFER_BIT, GL_NEAREST);
    gl->glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
    gl->glBindFramebuffer(GL_FRAMEBUFFER, 0);

    m_shareContext->swapBuffers(window);
    m_shareContext->doneCurrent();
}

void FlutterRenderer::discardViewSnapshot(FlutterViewId viewId) {
    std::lock_guard<std::mutex> lock(m_presentMutex);
    auto it = m_snapshots.find(viewId);
    if (it == m_snapshots.end()) return;
    ViewSnapshot& snap = it->second;
    if (m_shareContext && m_guiSurface && m_shareContext->makeCurrent(m_guiSurface)) {
        if (QOpenGLExtraFunctions* gl = m_shareContext->extraFunctions()) {
            if (snap.uiFbo) gl->glDeleteFramebuffers(1, &snap.uiFbo);
            if (snap.texture) gl->glDeleteTextures(1, &snap.texture);
        }
        m_shareContext->doneCurrent();
    }
    m_snapshots.erase(it);
}
