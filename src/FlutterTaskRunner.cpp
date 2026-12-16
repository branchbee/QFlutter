#include "FlutterTaskRunner.h"
#include "FlutterEngineManager.h"
#include "log/log.h"

#include <QMetaObject>
#include <QObject>
#include <QThread>
#include <QTimer>
#include <QtGlobal>

using namespace QFlutterLog;

namespace {

constexpr uint64_t kDefaultFrameIntervalNanos = 16'666'667ULL;

}  // namespace

QFlutterTaskRunner::QFlutterTaskRunner(FlutterEngineManager* engine, QObject* owner)
    : m_engine(engine), m_owner(owner) {
    configure();
}

void QFlutterTaskRunner::configure() {
    m_platformTaskRunner = {};
    m_platformTaskRunner.struct_size = sizeof(FlutterTaskRunnerDescription);
    m_platformTaskRunner.user_data = this;
    m_platformTaskRunner.runs_task_on_current_thread_callback =
        &QFlutterTaskRunner::runsTaskOnCurrentThreadCallback;
    m_platformTaskRunner.post_task_callback = &QFlutterTaskRunner::postTaskCallback;
    m_platformTaskRunner.identifier = 1;

    m_customTaskRunners = {};
    m_customTaskRunners.struct_size = sizeof(FlutterCustomTaskRunners);
    m_customTaskRunners.platform_task_runner = &m_platformTaskRunner;
}

void QFlutterTaskRunner::clearPendingTasks() {
    QMutexLocker locker(&m_mutex);
    m_pendingTasks.clear();
}

bool QFlutterTaskRunner::runsTaskOnCurrentThreadCallback(void* userData) {
    auto* self = static_cast<QFlutterTaskRunner*>(userData);
    return self && self->m_owner && QThread::currentThread() == self->m_owner->thread();
}

// Called by the engine from any thread. Queue the task and wake up the GUI
// thread through the Qt event loop. The engine requires the task to be
// returned via FlutterEngineRunTask at or after targetTimeNanos.
void QFlutterTaskRunner::postTaskCallback(FlutterTask task, uint64_t targetTimeNanos,
                                         void* userData) {
    auto* self = static_cast<QFlutterTaskRunner*>(userData);
    if (!self || !self->m_engine || self->m_engine->isShuttingDown()) return;
    {
        QMutexLocker locker(&self->m_mutex);
        self->m_pendingTasks.push_back({task, targetTimeNanos});
    }
    QMetaObject::invokeMethod(
        self->m_owner, [self] { self->drainPlatformTasks(); }, Qt::QueuedConnection);
}

void QFlutterTaskRunner::drainPlatformTasks() {
    if (!m_engine || m_engine->isShuttingDown()) return;
    FlutterEngine eng = m_engine->engine();
    if (!eng) return;

    for (;;) {
        FlutterTask task{};
        bool haveTask = false;
        uint64_t delayNanos = 0;
        {
            QMutexLocker locker(&m_mutex);
            if (m_pendingTasks.empty()) return;
            const uint64_t now = FlutterEngineGetCurrentTime();
            const PendingTask& front = m_pendingTasks.front();
            if (front.targetTimeNanos <= now) {
                task = front.task;
                m_pendingTasks.pop_front();
                haveTask = true;
            } else {
                delayNanos = front.targetTimeNanos - now;
            }
        }
        if (!haveTask) {
            const auto delayMs = static_cast<int>(
                qBound<uint64_t>(1, (delayNanos + 999999ULL) / 1000000ULL, 1000ULL));
            QTimer::singleShot(delayMs, m_owner, [this] { drainPlatformTasks(); });
            return;
        }
        FlutterEngineRunTask(eng, &task);
    }
}

void QFlutterTaskRunner::vsyncCallback(void* userData, intptr_t baton) {
    auto* engineBaton = static_cast<FlutterEngineBaton*>(userData);
    QFlutterTaskRunner* self = engineBaton ? engineBaton->taskRunner : nullptr;
    if (self) self->handleVsync(baton);
}

void QFlutterTaskRunner::handleVsync(intptr_t baton) {
    if (!m_engine || !m_engine->isRunning() || m_engine->isShuttingDown()) return;
    // FlutterEngineOnVsync must be called on the platform (GUI) thread, which
    // is the thread that called FlutterEngineRun. The engine invokes this
    // callback on one of its own threads, so marshal the baton back to the GUI
    // thread.
    const uint64_t frameStart = FlutterEngineGetCurrentTime();
    if (QThread::currentThread() == m_owner->thread()) {
        deliverVsync(baton, frameStart);
    } else {
        QMetaObject::invokeMethod(
            m_owner, [this, baton, frameStart] { deliverVsync(baton, frameStart); },
            Qt::QueuedConnection);
    }
}

void QFlutterTaskRunner::deliverVsync(intptr_t baton, uint64_t frameStartNanos) {
    if (!m_engine) return;
    FlutterEngine eng = m_engine->engine();
    if (!eng || m_engine->isShuttingDown()) return;
    FlutterEngineOnVsync(eng, baton, frameStartNanos,
                         frameStartNanos + kDefaultFrameIntervalNanos);
}
