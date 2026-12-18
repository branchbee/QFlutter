#pragma once

#include <QObject>
#include <QString>
#include <cstdint>
#include <memory>

class QTimer;
class TextureManager;

/// One offscreen WebView2 instance whose content is captured on the GPU with
/// Windows.Graphics.Capture and published to Flutter as an external texture.
///
/// High-performance pipeline (Windows-only; other platforms report
/// `UNSUPPORTED_PLATFORM`):
///
///   WebView2 (CompositionController, no visible window)
///     -> WinRT DirectComposition ContainerVisual (960x540 e.g., GPU composited)
///     -> Windows.Graphics.Capture: GraphicsCaptureItem::CreateFromVisual()
///        + Direct3D11CaptureFramePool (R8G8B8A8, 2 buffers, 60 fps updates)
///     -> GUI-thread QTimer polls TryGetNextFrame() (no event/handler marshaling)
///     -> CopyResource into a cached D3D11 staging texture + Map (D2H readback)
///     -> QByteArray(RGBA8888, tightly packed)
///     -> TextureManager::submitRgbaFrame() moves the buffer (no extra copy)
///     -> engine raster thread uploads it to OpenGL -> Flutter `Texture` widget
///
/// No PNG/JPEG encoding, no browser window on screen, no CopyFromScreen.
/// Input (move / buttons / wheel) is forwarded to the composition controller
/// with SendMouseInput(). Page navigation runs asynchronously; frames are only
/// submitted after the first successful navigation.
class WebViewTexture : public QObject {
    Q_OBJECT
public:
    struct Options {
        int width = 960;
        int height = 540;
        /// Initial content: |html| (NavigateToString) wins over |url|.
        QString html;
        QString url;
    };

    struct Info {
        int64_t textureId = -1;
        int width = 0;
        int height = 0;
        /// True once a navigation completed and frames are being submitted.
        bool ready = false;
        /// Empty while healthy; otherwise one of:
        ///   UNSUPPORTED_PLATFORM, WEBVIEW2_LOADER_MISSING, WEBVIEW2_ENV_FAILED,
        ///   WEBVIEW2_CONTROLLER_FAILED, CAPTURE_INIT_FAILED,
        ///   NAVIGATION_FAILED, NAVIGATION_TIMEOUT, RENDERER_FAILED,
        ///   TEXTURE_CREATE_FAILED
        QString error;
        QString errorDetail;
        QString browserVersion;
        /// True when the sandboxed WebView2 renderer failed to start and the
        /// environment was recreated once with --no-sandbox.
        bool sandboxFallback = false;
        /// WGC pixel format actually used: 28 = R8G8B8A8, 87 = B8G8R8A8.
        int pixelFormat = 0;
        /// Frames delivered by the capture frame pool.
        quint64 poolFrames = 0;
        /// Frames copied, read back and submitted to TextureManager.
        quint64 framesSubmitted = 0;
        /// Last D2H readback + pack duration in microseconds.
        qint64 lastReadbackUs = 0;
        /// Smoothed readback duration in microseconds.
        double averageReadbackUs = 0.0;
        /// Captured frames per second (1 s window).
        double measuredFps = 0.0;
    };

    explicit WebViewTexture(TextureManager* textures, QObject* parent = nullptr);
    ~WebViewTexture() override;

    WebViewTexture(const WebViewTexture&) = delete;
    WebViewTexture& operator=(const WebViewTexture&) = delete;

    /// Registers the external texture and starts the asynchronous WebView2 and
    /// capture setup. Returns false (and fills |errorOut|) when the prerequisites
    /// are missing (non-Windows, WebView2Loader.dll, engine/texture service).
    bool start(const Options& options, int64_t* textureIdOut, QString* errorOut);

    bool isValid() const;

    void loadUrl(const QString& url);
    void loadHtml(const QString& html);

    /// kind: 0 = move, 1 = leave, 2 = left down, 3 = left up, 4 = right down,
    /// 5 = right up, 6 = middle down, 7 = middle up, 8 = wheel.
    /// Coordinates are in texture pixels (0..width-1 / 0..height-1).
    void sendMouse(int kind, int x, int y, int wheelDelta);

    /// Stops capture, closes WebView2 and destroys the external texture.
    /// Idempotent; called by the destructor.
    void shutdown();

    Info info() const;

    /// Opaque platform state (defined in the .cpp).
    struct State;

private:
    TextureManager* m_textures = nullptr;
    std::shared_ptr<State> m_state;
    QTimer* m_pumpTimer = nullptr;
};
