#pragma once

#include <embedder.h>

#include <QByteArray>

#include <cstddef>
#include <cstdint>
#include <map>
#include <mutex>

class FlutterEngineManager;
class FlutterRenderer;

/// Core external-texture service behind Flutter's `Texture` widget
/// (`FlutterEngineRegisterExternalTexture` + `gl_external_texture_frame_callback`).
///
/// Threading model:
///   - Producers (plugins / native renderers) run on the platform (GUI) thread
///     and call createTexture() / updateTexture() / destroyTexture().
///   - updateTexture() copies the RGBA8888 frame and calls
///     FlutterEngineMarkExternalTextureFrameAvailable(); the engine then asks
///     for the frame on its raster thread through frameCallback() while the
///     engine's OpenGL context is current. The pending frame is uploaded into a
///     GL texture owned by this manager (lazily created / resized) and returned
///     to the engine, which composites it wherever Dart paints `Texture`.
///   - GL texture deletion happens on the GUI thread through
///     FlutterRenderer::deleteTexture() (shared OpenGL context).
///
/// Any native source that can produce RGBA8888 pixels (Qt-painted QImage,
/// video/camera frames, QWidget grabs, ...) can be exposed to Flutter through
/// this single pipeline; TexturePlugin is the built-in demo producer.
class TextureManager final {
public:
    struct Stats {
        int width = 0;
        int height = 0;
        /// Accepted updateTexture() calls (frames published by the producer).
        quint64 framesSubmitted = 0;
        /// Raster-thread uploads into the GL texture (frames actually consumed).
        quint64 framesUploaded = 0;
        /// True once a GL texture name has been created on the raster thread.
        bool glReady = false;
    };

    TextureManager() = default;
    ~TextureManager();

    TextureManager(const TextureManager&) = delete;
    TextureManager& operator=(const TextureManager&) = delete;

    /// Wires the host services. Called once by QFlutterApplication before the
    /// engine starts; either pointer may be null.
    void setHost(FlutterEngineManager* engine, FlutterRenderer* renderer);

    /// Registers a new external texture and returns its engine-wide id (>= 1),
    /// or -1 when the engine is not running or the size is invalid.
    int64_t createTexture(int width, int height);

    /// Publishes a new RGBA8888 frame (top-left origin, stride |rowBytes|) as
    /// the texture's current content and marks a frame available on the engine.
    /// Returns false for unknown ids, invalid sizes/buffers or a failed mark.
    bool updateTexture(int64_t id, int width, int height, const uint8_t* pixels,
                       size_t rowBytes);

    /// Zero-extra-copy variant of updateTexture(): |rgba| must already be a
    /// tightly packed RGBA8888 frame of width * height * 4 bytes. The buffer is
    /// moved into the texture slot (no validation copy), so producers that
    /// already build packed frames (WebView2/WGC capture, GPU readback) save
    /// one full-frame memcpy per update. Returns false for invalid sizes/buffer
    /// length, unknown ids or a failed mark.
    bool submitRgbaFrame(int64_t id, int width, int height, QByteArray&& rgba);

    /// Unregisters a texture and releases its GL name. Idempotent.
    bool destroyTexture(int64_t id);

    /// Destroys every registered texture.
    void destroyAll();

    /// Destroys all textures and forgets the host services. Called before the
    /// engine stops and the renderer shuts down. Idempotent.
    void shutdown();

    bool stats(int64_t id, Stats* out) const;
    bool contains(int64_t id) const;

    /// FlutterRendererConfig.open_gl.gl_external_texture_frame_callback;
    /// |userData| is the FlutterEngineBaton* passed to FlutterEngineInitialize.
    static bool frameCallback(void* userData, int64_t textureId, size_t width,
                              size_t height, FlutterOpenGLTexture* textureOut);

private:
    struct Entry {
        int width = 0;
        int height = 0;
        QByteArray pixels;  // tightly packed RGBA8888, empty until first update
        uint64_t generation = 0;
        uint64_t uploadedGeneration = 0;
        uint64_t framesSubmitted = 0;
        uint64_t framesUploaded = 0;
        uint32_t glTexture = 0;
        int glWidth = 0;
        int glHeight = 0;
        bool registered = false;
    };

    /// Raster-thread half: uploads the latest pending frame (if any) and fills
    /// |out| with the GL texture description. Returns false when the id is
    /// unknown, has no frame yet, or no OpenGL context is available.
    bool acquireFrame(int64_t id, FlutterOpenGLTexture* out);
    void releaseGlTexture(uint32_t name);

    mutable std::mutex m_mutex;
    std::map<int64_t, Entry> m_entries;
    int64_t m_nextId = 1;
    FlutterEngineManager* m_engine = nullptr;
    FlutterRenderer* m_renderer = nullptr;
};
