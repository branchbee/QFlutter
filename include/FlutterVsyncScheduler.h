#pragma once

#include <atomic>
#include <cstdint>
#include <deque>
#include <thread>
#include <vector>

#include <QMutex>
#include <QWaitCondition>
#include <QtGlobal>

#include <embedder.h>

class FlutterEngineManager;
class QObject;

/// Private window message posted to a registered native window when a vsync
/// tick is ready. QtWindow handles it on the GUI thread and delivers the tick
/// immediately; this bypasses Qt's queued-event delivery, which Windows'
/// native modal move/resize loop can stall.
inline constexpr unsigned kFlutterVsyncWakeMessage = 0x8051u;  // WM_APP + 0x51

/// Drives vsync for the Flutter engine from the display's actual refresh rate.
///
/// The engine requests the next vsync through vsyncCallback() (invoked on an
/// engine-managed thread). This scheduler queues the baton and returns it via
/// FlutterEngineOnVsync() on the platform (GUI) thread at the next refresh
/// boundary of the window's screen. Ticks sit on an absolute timeline grid so
/// GUI-thread jitter never accumulates into drift; a dedicated vsync thread
/// does the waiting and uses a high-resolution waitable timer on Windows.
///
/// Frame pacing is owned solely by this scheduler: FlutterRenderer sets the
/// presentation context's swap interval to 0, so swapBuffers() never blocks on
/// the driver's vertical blank. Otherwise timer vsync plus a blocking swap
/// would double-throttle frames (and stall the raster thread whenever the
/// timer cadence and monitor refresh disagree).
class FlutterVsyncScheduler final {
public:
    FlutterVsyncScheduler(FlutterEngineManager* engine, QObject* platformContext);
    ~FlutterVsyncScheduler();

    FlutterVsyncScheduler(const FlutterVsyncScheduler&) = delete;
    FlutterVsyncScheduler& operator=(const FlutterVsyncScheduler&) = delete;

    /// Passed as FlutterProjectArgs.vsync_callback; user_data is
    /// FlutterEngineBaton*.
    static void vsyncCallback(void* userData, intptr_t baton);

    /// Display refresh rate (Hz) used to derive the frame interval. Values
    /// that are not finite or <= 0 fall back to 60 Hz. Safe to call from the
    /// platform thread while the engine is running.
    void setRefreshRate(qreal hertz);
    qreal refreshRate() const;
    uint64_t frameIntervalNanos() const;

    /// Delivers vsync ticks that are already due directly on the calling
    /// platform (GUI) thread, bypassing the queued platform event. Windows
    /// runs a native modal loop while the user drags a window border; Qt's
    /// queued events and timers do not run inside that loop, so without this
    /// the engine receives no vsync and renders nothing until the drag ends.
    /// Safe to call frequently; does nothing when no tick is ready.
    void deliverPendingOnPlatformThread();

    /// Registers a native window handle (HWND on Windows) that receives
    /// kFlutterVsyncWakeMessage whenever a tick becomes ready, so the GUI
    /// thread can deliver it synchronously even inside a native modal loop.
    /// Idempotent; no-op on non-Windows platforms.
    void addWakeupWindow(quintptr handle);
    void removeWakeupWindow(quintptr handle);

    /// Interactive resize mode (between the native size/move loop's enter and
    /// exit notifications). While active, frames are paced by "one refresh
    /// interval after the last delivered frame" instead of the fixed grid, so
    /// a frame requested by a window resize starts as soon as the next refresh
    /// slot opens rather than waiting for the grid phase.
    void setInteractiveMode(bool interactive);

    /// Stops the vsync thread and returns every outstanding baton to the
    /// engine on the calling (platform) thread. Must be called before
    /// FlutterEngineShutdown() so no baton is leaked. Idempotent.
    void shutdown();

private:
    static constexpr qreal kFallbackRefreshRateHz = 60.0;

    struct ReadyTick {
        std::vector<intptr_t> batons;
        uint64_t frameStartNs = 0;
        uint64_t frameTargetNs = 0;
    };

    struct Step {
        bool hasTick = false;
        std::vector<intptr_t> batons;
        uint64_t frameStartNs = 0;
        uint64_t frameTargetNs = 0;
        uint64_t waitUntilNs = 0;  // 0 = wait indefinitely for a request
    };

    void requestVsync(intptr_t baton);
    void run();
    Step computeStepLocked();
    void publishTick(std::vector<intptr_t> batons, uint64_t frameStartNs,
                     uint64_t frameTargetNs);
    void deliverReadyOnPlatformThread();
    void wakeThread();
    uint64_t intervalNanos() const;

    FlutterEngineManager* m_engine = nullptr;
    QObject* m_context = nullptr;

    QMutex m_mutex;
    QWaitCondition m_wake;
    std::deque<intptr_t> m_batons;  // requested, waiting for the next tick
    std::deque<ReadyTick> m_ready;  // ticks waiting for the platform thread
    bool m_readyPosted = false;
    bool m_stop = false;
    uint64_t m_nextTickNs = 0;  // absolute grid point (engine clock)
    uint64_t m_lastTickNs = 0;  // when the last tick was actually issued
    std::vector<quintptr> m_wakeupWindows;  // HWNDs notified on ready ticks
    std::atomic<bool> m_interactive{false};

    std::thread m_thread;
    void* m_wakeEvent = nullptr;  // Win32 auto-reset event

    std::atomic<uint64_t> m_intervalNs{16666667ULL};
};
