#pragma once

#include <QtGlobal>
#include <qopengl.h>

#include <embedder.h>

#include <map>
#include <mutex>

class QOpenGLContext;
class QOpenGLExtraFunctions;
class QOffscreenSurface;
class QSurfaceFormat;
class QWindow;
class QtWindow;
class FlutterViewManager;

/// Owns the OpenGL resources shared with the engine and implements the
/// compositor: each Flutter view is rendered into an offscreen FBO backing
/// store and blitted into its QtWindow when the frame is presented.
class FlutterRenderer final {
public:
    FlutterRenderer();
    ~FlutterRenderer();

    FlutterRenderer(const FlutterRenderer&) = delete;
    FlutterRenderer& operator=(const FlutterRenderer&) = delete;

    /// Creates the shared GL context and the offscreen surfaces used by the
    /// engine's render and resource threads.
    bool initialize(QWindow* mainWindow);
    void shutdown();

    /// Resolves the QtWindow hosting a Flutter view (used when presenting).
    void setViewManager(FlutterViewManager* views) { m_views = views; }

    /// Re-presents the last completed frame of |viewId| stretched to the
    /// window's current size. Called synchronously from the GUI thread on
    /// resize/expose so newly exposed window edges are covered immediately
    /// with the previous frame instead of staying black until the engine's
    /// next frame arrives.
    void presentCachedView(FlutterViewId viewId, QtWindow* window);

    /// Releases the cached frame snapshot of a view (GUI thread).
    void discardViewSnapshot(FlutterViewId viewId);

    /// Engine configuration built from the callbacks below.
    FlutterRendererConfig rendererConfig() const;
    FlutterCompositor* compositor() { return &m_compositor; }

    /// Makes the calling engine thread's render context current (raster /
    /// resource threads). Used by TextureManager if the external texture
    /// frame callback runs before the engine binds its context.
    bool makeRenderContextCurrent();

    /// Deletes a GL texture name (for example a released external texture)
    /// using the GUI-thread shared context. No-op when |texture| is 0 or the
    /// shared context has been shut down.
    void deleteTexture(unsigned int texture);

    // --- OpenGL renderer callbacks (user_data is FlutterEngineBaton*) --------
    static bool makeCurrentCallback(void* userData);
    static bool clearCurrentCallback(void* userData);
    static bool presentCallback(void* userData);
    static uint32_t fboCallback(void* userData);
    static bool makeResourceCurrentCallback(void* userData);
    static void* resolveGLCallback(void* userData, const char* name);

private:
    struct BackingStore {
        GLuint fbo = 0;
        GLuint texture = 0;
        GLuint depthStencil = 0;
        int width = 0;
        int height = 0;
    };

    // Last presented frame of a view, kept in a texture so a resize can
    // synchronously repaint the window with the old content stretched to the
    // new size while the engine renders a frame for the new metrics.
    struct ViewSnapshot {
        GLuint texture = 0;
        GLuint uiFbo = 0;  // created in the GUI/shared context, attaches texture
        GLsync readySync = nullptr;
        int width = 0;
        int height = 0;
        quint64 generation = 0;
        quint64 uiFboGeneration = 0;
    };

    QOpenGLContext* createSharedContext() const;
    QOffscreenSurface* createOffscreenSurface(const QSurfaceFormat& format) const;
    bool makeCurrent();
    bool makeResourceCurrent();

    // --- Compositor callbacks (user_data is the renderer via compositor) ----
    static bool createBackingStoreCallback(const FlutterBackingStoreConfig* config,
                                           FlutterBackingStore* out, void* userData);
    static bool collectBackingStoreCallback(const FlutterBackingStore* store,
                                            void* userData);
    static bool presentViewCallback(const FlutterPresentViewInfo* info);
    bool presentView(const FlutterPresentViewInfo* info);
    /// Copies the current window framebuffer into the view's snapshot texture
    /// (raster thread, render context current, m_presentMutex held).
    void captureSnapshot(FlutterViewId viewId, QOpenGLContext* ctx, int width,
                         int height);

    FlutterViewManager* m_views = nullptr;
    QOpenGLContext* m_shareContext = nullptr;
    QOffscreenSurface* m_guiSurface = nullptr;
    QOffscreenSurface* m_resourceSurface = nullptr;
    /// Offscreen surface the engine's render context is current on. Flutter
    /// renders views into compositor backing stores (FBOs), then presentView()
    /// switches the context to each window's surface to blit and swap.
    QOffscreenSurface* m_renderSurface = nullptr;
    FlutterCompositor m_compositor{};

    // Serializes all presentation of frames to window surfaces between the
    // engine's raster thread (presentView) and the GUI thread
    // (presentCachedView), and guards m_snapshots.
    std::mutex m_presentMutex;
    std::map<FlutterViewId, ViewSnapshot> m_snapshots;

    // Each engine callback thread gets its own Qt context sharing with the
    // root context.
    static thread_local QOpenGLContext* s_renderContext;
    static thread_local QOpenGLContext* s_resourceContext;
};
