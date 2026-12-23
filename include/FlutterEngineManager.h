#pragma once

#include <atomic>

#include <QByteArray>
#include <QString>

#include <embedder.h>

class FlutterRenderer;
class FlutterVsyncScheduler;
class QFlutterTaskRunner;
class FlutterPlatformChannel;
class TextureManager;

/// Baton passed as user_data to FlutterEngineInitialize(); the embedder hands
/// it back to engine callbacks, letting the static trampolines route to the
/// owning logical module.
struct FlutterEngineBaton {
    FlutterRenderer* renderer = nullptr;
    FlutterVsyncScheduler* vsync = nullptr;
    QFlutterTaskRunner* taskRunner = nullptr;
    FlutterPlatformChannel* platformChannel = nullptr;
    TextureManager* textures = nullptr;
};

/// Engine lifecycle and resource owner: creates, runs and stops the
/// FlutterEngine and is the single place that sends engine events/messages.
class FlutterEngineManager final {
public:
    FlutterEngineManager() = default;
    ~FlutterEngineManager();

    FlutterEngineManager(const FlutterEngineManager&) = delete;
    FlutterEngineManager& operator=(const FlutterEngineManager&) = delete;

    /// Two-phase startup (FlutterEngineInitialize + FlutterEngineRunInitialized).
    /// |userData| is the baton handed to engine callbacks (FlutterEngineBaton*).
    /// When |aotLibraryPath| is non-empty the Dart code is loaded from that
    /// AOT snapshot (app.so) via FlutterEngineCreateAOTData() instead of the
    /// JIT kernel blob inside the assets directory.
    bool start(const FlutterRendererConfig& renderer,
               const FlutterProjectArgs& projectArgs,
               void* userData,
               const QString& aotLibraryPath = {});

    /// Shuts the engine down and releases the handle. Idempotent.
    void stop();

    bool isRunning() const;
    FlutterEngine engine() const { return m_engine.load(std::memory_order_acquire); }
    bool isShuttingDown() const { return m_shuttingDown.load(std::memory_order_acquire); }

    // --- Engine event / message entry points --------------------------------
    bool sendWindowMetrics(const FlutterWindowMetricsEvent& event) const;
    bool sendViewFocus(const FlutterViewFocusEvent& event) const;
    bool sendPointer(const FlutterPointerEvent& event) const;
    bool sendPlatformMessageResponse(const FlutterPlatformMessageResponseHandle* handle,
                                     const uint8_t* data, size_t length) const;
    /// Sends a platform message to Dart on |channel| (no response expected).
    bool sendPlatformMessage(const char* channel, const QByteArray& payload) const;
    /// Sends a key event to the framework (FlutterEngineSendKeyEvent).
    bool sendKeyEvent(const FlutterKeyEvent& event) const;
    /// Returns a vsync baton to the engine (FlutterEngineOnVsync). Must be
    /// called on the platform thread.
    bool sendVsync(intptr_t baton, uint64_t frameStartNanos,
                   uint64_t frameTargetNanos) const;
    /// External texture registry ("Texture" widget): register/unregister a
    /// texture id and announce that a new frame is ready to be acquired.
    bool registerExternalTexture(int64_t textureId) const;
    bool unregisterExternalTexture(int64_t textureId) const;
    bool markExternalTextureFrameAvailable(int64_t textureId) const;

    /// Reports the platform's preferred locales to the engine
    /// (FlutterEngineUpdateLocales) so PlatformDispatcher.locales is populated.
    /// |locales| and its FlutterLocale entries must stay valid for the call.
    /// Must be called on the platform (GUI) thread.
    bool updateLocales(const FlutterLocale** locales, size_t count) const;

private:
    void releaseAotData();

    std::atomic<FlutterEngine> m_engine{nullptr};
    std::atomic<bool> m_shuttingDown{false};
    // Owned AOT snapshot handle (only set in AOT mode), released on stop.
    FlutterEngineAOTData m_aotData = nullptr;
};
