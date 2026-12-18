#include "TextureManager.h"

#include "FlutterEngineManager.h"
#include "FlutterRenderer.h"
#include "TextureFrame.h"
#include "log/log.h"

#include <QOpenGLContext>
#include <QOpenGLExtraFunctions>

#include <vector>

using namespace QFlutterLog;

TextureManager::~TextureManager() {
    shutdown();
}

void TextureManager::setHost(FlutterEngineManager* engine, FlutterRenderer* renderer) {
    std::lock_guard<std::mutex> lock(m_mutex);
    m_engine = engine;
    m_renderer = renderer;
}

int64_t TextureManager::createTexture(int width, int height) {
    if (!TextureFrame::isValidSize(width, height)) {
        logW(kRender) << "texture create rejected: invalid size" << width << "x" << height;
        return -1;
    }

    FlutterEngineManager* engine = nullptr;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        engine = m_engine;
    }
    if (!engine || !engine->isRunning()) {
        logW(kRender) << "texture create failed: engine is not running";
        return -1;
    }

    int64_t id = -1;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        id = m_nextId++;
        Entry entry;
        entry.width = width;
        entry.height = height;
        m_entries.emplace(id, std::move(entry));
    }

    if (!engine->registerExternalTexture(id)) {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_entries.erase(id);
        return -1;
    }
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        auto it = m_entries.find(id);
        if (it != m_entries.end()) it->second.registered = true;
    }
    logI(kRender) << "texture" << id << "registered" << width << "x" << height;
    return id;
}

bool TextureManager::updateTexture(int64_t id, int width, int height,
                                   const uint8_t* pixels, size_t rowBytes) {
    QByteArray packed;
    if (!TextureFrame::packRgba(width, height, pixels, rowBytes, &packed)) {
        logW(kRender) << "texture" << id << "update rejected: invalid frame" << width << "x"
                      << height << "rowBytes" << rowBytes;
        return false;
    }

    FlutterEngineManager* engine = nullptr;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        auto it = m_entries.find(id);
        if (it == m_entries.end()) {
            logW(kRender) << "texture" << id << "update for unknown texture";
            return false;
        }
        Entry& entry = it->second;
        entry.width = width;
        entry.height = height;
        entry.pixels = std::move(packed);
        ++entry.generation;
        ++entry.framesSubmitted;
        engine = m_engine;
    }

    if (!engine) return false;
    return engine->markExternalTextureFrameAvailable(id);
}

bool TextureManager::submitRgbaFrame(int64_t id, int width, int height,
                                     QByteArray&& rgba) {
    // The producer (e.g. WebView2 capture) hands over an already packed frame:
    // avoid TextureFrame::packRgba()'s defensive copy and just sanity-check.
    if (!TextureFrame::isValidSize(width, height) ||
        rgba.size() != static_cast<qsizetype>(width) * height * 4) {
        logW(kRender) << "texture" << id << "frame rejected: invalid buffer" << width << "x"
                      << height << "bytes" << rgba.size();
        return false;
    }

    FlutterEngineManager* engine = nullptr;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        auto it = m_entries.find(id);
        if (it == m_entries.end()) {
            logW(kRender) << "texture" << id << "frame for unknown texture";
            return false;
        }
        Entry& entry = it->second;
        entry.width = width;
        entry.height = height;
        entry.pixels = std::move(rgba);
        ++entry.generation;
        ++entry.framesSubmitted;
        engine = m_engine;
    }

    if (!engine) return false;
    return engine->markExternalTextureFrameAvailable(id);
}

bool TextureManager::destroyTexture(int64_t id) {
    uint32_t glName = 0;
    bool registered = false;
    FlutterEngineManager* engine = nullptr;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        auto it = m_entries.find(id);
        if (it == m_entries.end()) return false;
        glName = it->second.glTexture;
        registered = it->second.registered;
        engine = m_engine;
        m_entries.erase(it);
    }

    // Once the entry is gone frameCallback() can no longer hand this GL name
    // to the engine, so it is safe to unregister and delete it.
    if (registered && engine && engine->isRunning()) {
        engine->unregisterExternalTexture(id);
    }
    if (glName) releaseGlTexture(glName);
    logI(kRender) << "texture" << id << "destroyed";
    return true;
}

void TextureManager::destroyAll() {
    std::vector<int64_t> ids;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        ids.reserve(m_entries.size());
        for (const auto& kv : m_entries) ids.push_back(kv.first);
    }
    for (int64_t id : ids) destroyTexture(id);
}

void TextureManager::shutdown() {
    destroyAll();
    std::lock_guard<std::mutex> lock(m_mutex);
    m_entries.clear();
    m_engine = nullptr;
    m_renderer = nullptr;
}

bool TextureManager::stats(int64_t id, Stats* out) const {
    if (!out) return false;
    std::lock_guard<std::mutex> lock(m_mutex);
    auto it = m_entries.find(id);
    if (it == m_entries.end()) return false;
    const Entry& entry = it->second;
    out->width = entry.width;
    out->height = entry.height;
    out->framesSubmitted = entry.framesSubmitted;
    out->framesUploaded = entry.framesUploaded;
    out->glReady = entry.glTexture != 0;
    return true;
}

bool TextureManager::contains(int64_t id) const {
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_entries.find(id) != m_entries.end();
}

void TextureManager::releaseGlTexture(uint32_t name) {
    if (!name) return;
    FlutterRenderer* renderer = nullptr;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        renderer = m_renderer;
    }
    if (renderer) renderer->deleteTexture(name);
}

bool TextureManager::frameCallback(void* userData, int64_t textureId, size_t width,
                                   size_t height, FlutterOpenGLTexture* textureOut) {
    Q_UNUSED(width);
    Q_UNUSED(height);
    auto* baton = static_cast<FlutterEngineBaton*>(userData);
    TextureManager* self = baton ? baton->textures : nullptr;
    if (!self || !textureOut) return false;
    return self->acquireFrame(textureId, textureOut);
}

bool TextureManager::acquireFrame(int64_t id, FlutterOpenGLTexture* out) {
    std::lock_guard<std::mutex> lock(m_mutex);
    auto it = m_entries.find(id);
    if (it == m_entries.end()) return false;
    Entry& entry = it->second;
    if (entry.pixels.isEmpty() || entry.width <= 0 || entry.height <= 0) {
        return false;
    }

    // The engine invokes this callback on its raster thread while the render
    // context is current; fall back to making the renderer's context current
    // in case the callback arrives before the engine binds it.
    QOpenGLContext* ctx = QOpenGLContext::currentContext();
    if (!ctx && m_renderer && m_renderer->makeRenderContextCurrent()) {
        ctx = QOpenGLContext::currentContext();
    }
    if (!ctx) {
        logW(kRender) << "texture" << id << "frame callback without an OpenGL context";
        return false;
    }
    QOpenGLExtraFunctions* gl = ctx->extraFunctions();
    if (!gl) return false;

    // Preserve the engine's GL state that we touch; the callback runs in the
    // middle of the engine's own compositing pass.
    GLint prevActiveTexture = GL_TEXTURE0;
    GLint prevTexture = 0;
    GLint prevUnpackAlignment = 4;
    gl->glGetIntegerv(GL_ACTIVE_TEXTURE, &prevActiveTexture);
    gl->glActiveTexture(GL_TEXTURE0);
    gl->glGetIntegerv(GL_TEXTURE_BINDING_2D, &prevTexture);
    gl->glGetIntegerv(GL_UNPACK_ALIGNMENT, &prevUnpackAlignment);

    bool ok = true;
    bool firstUpload = entry.framesUploaded == 0;
    const bool needsNewTexture =
        entry.glTexture == 0 || entry.glWidth != entry.width ||
        entry.glHeight != entry.height;

    if (needsNewTexture) {
        if (entry.glTexture) {
            gl->glDeleteTextures(1, &entry.glTexture);
            entry.glTexture = 0;
        }
        gl->glGenTextures(1, &entry.glTexture);
        if (entry.glTexture == 0) {
            ok = false;
        } else {
            gl->glBindTexture(GL_TEXTURE_2D, entry.glTexture);
            gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            gl->glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
            gl->glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, entry.width, entry.height, 0,
                             GL_RGBA, GL_UNSIGNED_BYTE, entry.pixels.constData());
            gl->glPixelStorei(GL_UNPACK_ALIGNMENT, prevUnpackAlignment);
            entry.glWidth = entry.width;
            entry.glHeight = entry.height;
            entry.uploadedGeneration = entry.generation;
            ++entry.framesUploaded;
        }
    } else if (entry.uploadedGeneration != entry.generation) {
        gl->glBindTexture(GL_TEXTURE_2D, entry.glTexture);
        gl->glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        gl->glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, entry.width, entry.height, GL_RGBA,
                            GL_UNSIGNED_BYTE, entry.pixels.constData());
        gl->glPixelStorei(GL_UNPACK_ALIGNMENT, prevUnpackAlignment);
        entry.uploadedGeneration = entry.generation;
        ++entry.framesUploaded;
    }

    gl->glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(prevTexture));
    gl->glActiveTexture(static_cast<GLenum>(prevActiveTexture));

    if (!ok) {
        logW(kRender) << "texture" << id << "failed to allocate GL texture";
        return false;
    }

    if (firstUpload && entry.framesUploaded > 0) {
        logI(kRender) << "texture" << id << "first GL upload" << entry.glWidth << "x"
                      << entry.glHeight;
    }

    *out = FlutterOpenGLTexture{};
    out->target = GL_TEXTURE_2D;
    out->name = entry.glTexture;
    out->format = GL_RGBA8;
    out->user_data = nullptr;
    // The manager owns the GL texture across frames and deletes it in
    // destroyTexture(); nothing to return to the engine on release.
    out->destruction_callback = nullptr;
    out->width = static_cast<size_t>(entry.glWidth);
    out->height = static_cast<size_t>(entry.glHeight);
    return true;
}
