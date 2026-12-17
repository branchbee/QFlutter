#pragma once

#include <QMutex>

#include <embedder.h>

#include <deque>

class QObject;
class FlutterEngineManager;

/// Drives the engine's platform thread on the Qt GUI event loop: platform
/// tasks posted by the engine are queued and executed from the Qt event loop.
/// (Frame pacing / vsync lives in FlutterVsyncScheduler.)
class QFlutterTaskRunner final {
public:
    QFlutterTaskRunner(FlutterEngineManager* engine, QObject* owner);
    ~QFlutterTaskRunner() = default;

    QFlutterTaskRunner(const QFlutterTaskRunner&) = delete;
    QFlutterTaskRunner& operator=(const QFlutterTaskRunner&) = delete;

    /// Passed as FlutterProjectArgs.custom_task_runners.
    FlutterCustomTaskRunners* customTaskRunners() { return &m_customTaskRunners; }

    /// Drops queued platform tasks (used while stopping the engine).
    void clearPendingTasks();

private:
    struct PendingTask {
        FlutterTask task;
        uint64_t targetTimeNanos;
    };

    static bool runsTaskOnCurrentThreadCallback(void* userData);
    static void postTaskCallback(FlutterTask task, uint64_t targetTimeNanos,
                                 void* userData);

    void configure();
    void drainPlatformTasks();

    FlutterEngineManager* m_engine = nullptr;
    QObject* m_owner = nullptr;
    QMutex m_mutex;
    std::deque<PendingTask> m_pendingTasks;
    FlutterTaskRunnerDescription m_platformTaskRunner{};
    FlutterCustomTaskRunners m_customTaskRunners{};
};
