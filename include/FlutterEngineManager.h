#pragma once

#include <atomic>

#include <embedder.h>

class FlutterRenderer;
class QFlutterTaskRunner;
class FlutterPlatformChannel;

/// Baton passed as user_data to FlutterEngineInitialize(); the embedder hands
/// it back to engine callbacks, letting the static trampolines route to the
/// owning logical module.
struct FlutterEngineBaton {
    FlutterRenderer* renderer = nullptr;
    QFlutterTaskRunner* taskRunner = nullptr;
    FlutterPlatformChannel* platformChannel = nullptr;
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
    bool start(const FlutterRendererConfig& renderer,
               const FlutterProjectArgs& projectArgs,
               void* userData);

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

private:
    std::atomic<FlutterEngine> m_engine{nullptr};
    std::atomic<bool> m_shuttingDown{false};
};
