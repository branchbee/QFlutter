#include "FlutterVsyncScheduler.h"

#include "FlutterEngineManager.h"
#include "log/log.h"

#include <QMetaObject>

#include <cmath>
#include <utility>

#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#ifndef CREATE_WAITABLE_TIMER_HIGH_RESOLUTION
#define CREATE_WAITABLE_TIMER_HIGH_RESOLUTION 0x00000002
#endif
#endif

using namespace QFlutterLog;

FlutterVsyncScheduler::FlutterVsyncScheduler(FlutterEngineManager* engine,
                                             QObject* platformContext)
    : m_engine(engine), m_context(platformContext) {
    m_intervalNs.store(static_cast<uint64_t>(std::llround(1e9 / kFallbackRefreshRateHz)),
                       std::memory_order_relaxed);
#ifdef Q_OS_WIN
    m_wakeEvent = ::CreateEventW(nullptr, FALSE, FALSE, nullptr);
#endif
}

FlutterVsyncScheduler::~FlutterVsyncScheduler() {
    shutdown();
#ifdef Q_OS_WIN
    if (m_wakeEvent) {
        ::CloseHandle(static_cast<HANDLE>(m_wakeEvent));
        m_wakeEvent = nullptr;
    }
#endif
}

void FlutterVsyncScheduler::vsyncCallback(void* userData, intptr_t baton) {
    auto* engineBaton = static_cast<FlutterEngineBaton*>(userData);
    FlutterVsyncScheduler* self = engineBaton ? engineBaton->vsync : nullptr;
    if (self) self->requestVsync(baton);
}

void FlutterVsyncScheduler::setRefreshRate(qreal hertz) {
    if (!std::isfinite(hertz) || hertz <= 0.0) hertz = kFallbackRefreshRateHz;
    hertz = qBound<qreal>(1.0, hertz, 1000.0);
    const uint64_t interval = static_cast<uint64_t>(std::llround(1e9 / hertz));
    m_intervalNs.store(interval, std::memory_order_relaxed);
}

qreal FlutterVsyncScheduler::refreshRate() const {
    return 1e9 / static_cast<double>(intervalNanos());
}

uint64_t FlutterVsyncScheduler::frameIntervalNanos() const {
    return intervalNanos();
}

uint64_t FlutterVsyncScheduler::intervalNanos() const {
    return m_intervalNs.load(std::memory_order_relaxed);
}

// Called by the engine on an engine-managed thread. Only queues the baton and
// wakes the vsync thread; the baton is returned to the engine from the
// platform thread (FlutterEngineOnVsync must run on the engine's platform
// thread).
void FlutterVsyncScheduler::requestVsync(intptr_t baton) {
    {
        QMutexLocker locker(&m_mutex);
        if (m_stop) return;
        m_batons.push_back(baton);
        if (!m_thread.joinable()) {
            m_thread = std::thread(&FlutterVsyncScheduler::run, this);
        }
    }
    wakeThread();
}

void FlutterVsyncScheduler::wakeThread() {
#ifdef Q_OS_WIN
    if (m_wakeEvent) ::SetEvent(static_cast<HANDLE>(m_wakeEvent));
#else
    QMutexLocker locker(&m_mutex);
    m_wake.wakeOne();
#endif
}

// Called with m_mutex held. Either produces a tick that is already due or
// returns the absolute time to wait until next (0 = idle, wait for a request).
FlutterVsyncScheduler::Step FlutterVsyncScheduler::computeStepLocked() {
    Step step;
    const uint64_t now = FlutterEngineGetCurrentTime();
    const uint64_t interval = intervalNanos();

    if (m_batons.empty()) {
        if (m_nextTickNs == 0) return step;
        // Keep the grid alive for one frame so the engine's next request
        // (which arrives shortly after the previous OnVsync) stays on cadence.
        const uint64_t grace = m_nextTickNs + interval;
        if (now >= grace) {
            m_nextTickNs = 0;
            return step;
        }
        step.waitUntilNs = grace;
        return step;
    }

    if (m_nextTickNs == 0) {
        // First request after idle: deliver at the next opportunity.
        m_nextTickNs = now;
    }
    if (now >= m_nextTickNs) {
        step.hasTick = true;
        step.batons.assign(m_batons.begin(), m_batons.end());
        m_batons.clear();
        step.frameStartNs = m_nextTickNs;
        step.frameTargetNs = m_nextTickNs + interval;
        uint64_t next = m_nextTickNs + interval;
        if (next <= now) next = now + interval;  // skip missed ticks after a stall
        m_nextTickNs = next;
    } else {
        step.waitUntilNs = m_nextTickNs;
    }
    return step;
}

void FlutterVsyncScheduler::publishTick(std::vector<intptr_t> batons,
                                        uint64_t frameStartNs,
                                        uint64_t frameTargetNs) {
    bool post = false;
    {
        QMutexLocker locker(&m_mutex);
        if (m_stop) {
            // Shutdown is in progress: hand the batons back so shutdown()
            // returns them to the engine.
            for (intptr_t baton : batons) m_batons.push_back(baton);
            return;
        }
        m_ready.push_back(ReadyTick{std::move(batons), frameStartNs, frameTargetNs});
        if (!m_readyPosted) {
            m_readyPosted = true;
            post = true;
        }
    }
    if (post && m_context) {
        QMetaObject::invokeMethod(
            m_context, [this] { deliverReadyOnPlatformThread(); }, Qt::QueuedConnection);
    }
}

void FlutterVsyncScheduler::deliverReadyOnPlatformThread() {
    std::deque<ReadyTick> ticks;
    {
        QMutexLocker locker(&m_mutex);
        m_readyPosted = false;
        if (m_stop) return;  // shutdown() flushes the ticks itself
        ticks.swap(m_ready);
    }
    if (!m_engine) return;
    for (const ReadyTick& tick : ticks) {
        for (intptr_t baton : tick.batons) {
            m_engine->sendVsync(baton, tick.frameStartNs, tick.frameTargetNs);
        }
    }
}

void FlutterVsyncScheduler::shutdown() {
    {
        QMutexLocker locker(&m_mutex);
        m_stop = true;
    }
    wakeThread();
    if (m_thread.joinable()) m_thread.join();

    std::deque<intptr_t> pending;
    std::deque<ReadyTick> ready;
    {
        QMutexLocker locker(&m_mutex);
        pending.swap(m_batons);
        ready.swap(m_ready);
        m_readyPosted = false;
        m_nextTickNs = 0;
    }
    if (!m_engine) return;

    // The embedder contract requires every baton handed out by the engine to
    // be returned before FlutterEngineShutdown(). We are on the platform
    // thread here, so return whatever is still outstanding right away.
    const uint64_t interval = intervalNanos();
    const uint64_t now = FlutterEngineGetCurrentTime();
    for (const ReadyTick& tick : ready) {
        for (intptr_t baton : tick.batons) {
            m_engine->sendVsync(baton, tick.frameStartNs, tick.frameTargetNs);
        }
    }
    for (intptr_t baton : pending) {
        m_engine->sendVsync(baton, now, now + interval);
    }
}

void FlutterVsyncScheduler::run() {
#ifdef Q_OS_WIN
    const HANDLE wakeEvent = static_cast<HANDLE>(m_wakeEvent);
    HANDLE timer = ::CreateWaitableTimerExW(nullptr, nullptr,
                                            CREATE_WAITABLE_TIMER_HIGH_RESOLUTION,
                                            TIMER_ALL_ACCESS);
    if (!timer) timer = ::CreateWaitableTimerW(nullptr, FALSE, nullptr);

    for (;;) {
        Step step;
        {
            QMutexLocker locker(&m_mutex);
            if (m_stop) break;
            step = computeStepLocked();
        }
        if (step.hasTick) {
            publishTick(std::move(step.batons), step.frameStartNs, step.frameTargetNs);
            continue;
        }
        if (step.waitUntilNs == 0 || !wakeEvent) {
            if (wakeEvent) {
                ::WaitForSingleObject(wakeEvent, INFINITE);
            } else {
                ::Sleep(1);
            }
            continue;
        }
        const uint64_t now = FlutterEngineGetCurrentTime();
        if (step.waitUntilNs <= now) continue;
        const uint64_t remainingNs = step.waitUntilNs - now;
        if (timer) {
            LARGE_INTEGER due{};
            // Relative due time in 100 ns units; round up so we wake at or just
            // after the grid point rather than early.
            due.QuadPart = -static_cast<LONGLONG>(
                qMax<uint64_t>(1, (remainingNs + 99ULL) / 100ULL));
            if (::SetWaitableTimer(timer, &due, 0, nullptr, nullptr, FALSE)) {
                HANDLE handles[2] = {timer, wakeEvent};
                ::WaitForMultipleObjects(2, handles, FALSE, INFINITE);
                continue;
            }
        }
        ::Sleep(1);
    }
    if (timer) ::CloseHandle(timer);
#else
    for (;;) {
        Step step;
        {
            QMutexLocker locker(&m_mutex);
            if (m_stop) break;
            step = computeStepLocked();
            if (step.hasTick) {
                locker.unlock();
                publishTick(std::move(step.batons), step.frameStartNs,
                            step.frameTargetNs);
                continue;
            }
            if (step.waitUntilNs == 0) {
                m_wake.wait(&m_mutex);
            } else {
                const uint64_t now = FlutterEngineGetCurrentTime();
                if (step.waitUntilNs > now) {
                    const uint64_t remainingMs =
                        (step.waitUntilNs - now + 999999ULL) / 1000000ULL;
                    m_wake.wait(&m_mutex, static_cast<unsigned long>(
                                              qBound<uint64_t>(1, remainingMs, 50)));
                }
            }
        }
    }
#endif
}
