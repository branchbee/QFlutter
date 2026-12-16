#pragma once

#include <QtGlobal>
#include <qopengl.h>

#include <embedder.h>

class QOpenGLContext;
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

    /// Engine configuration built from the callbacks below.
    FlutterRendererConfig rendererConfig() const;
    FlutterCompositor* compositor() { return &m_compositor; }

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

    FlutterViewManager* m_views = nullptr;
    QOpenGLContext* m_shareContext = nullptr;
    QOffscreenSurface* m_resourceSurface = nullptr;
    /// Offscreen surface the engine's render context is current on. Flutter
    /// renders views into compositor backing stores (FBOs), then presentView()
    /// switches the context to each window's surface to blit and swap.
    QOffscreenSurface* m_renderSurface = nullptr;
    FlutterCompositor m_compositor{};

    // Each engine callback thread gets its own Qt context sharing with the
    // root context.
    static thread_local QOpenGLContext* s_renderContext;
    static thread_local QOpenGLContext* s_resourceContext;
};
