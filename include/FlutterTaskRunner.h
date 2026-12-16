#pragma once

#include <QMutex>

#include <embedder.h>

#include <deque>

class QObject;
class FlutterEngineManager;

/// Drives the engine's platform thread and vsync on the Qt GUI event loop:
/// platform tasks posted by the engine are queued and executed from the Qt
/// event loop, and vsync batons are marshalled back to the GUI thread.
class QFlutterTaskRunner final {
public:
    QFlutterTaskRunner(FlutterEngineManager* engine, QObject* owner);
    ~QFlutterTaskRunner() = default;

    QFlutterTaskRunner(const QFlutterTaskRunner&) = delete;
    QFlutterTaskRunner& operator=(const QFlutterTaskRunner&) = delete;

    /// Passed as FlutterProjectArgs.custom_task_runners.
    FlutterCustomTaskRunners* customTaskRunners() { return &m_customTaskRunners; }

    /// Passed as FlutterProjectArgs.vsync_callback (user_data is
    /// FlutterEngineBaton*).
    static void vsyncCallback(void* userData, intptr_t baton);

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
    void handleVsync(intptr_t baton);
    void deliverVsync(intptr_t baton, uint64_t frameStartNanos);
    void drainPlatformTasks();

    FlutterEngineManager* m_engine = nullptr;
    QObject* m_owner = nullptr;
    QMutex m_mutex;
    std::deque<PendingTask> m_pendingTasks;
    FlutterTaskRunnerDescription m_platformTaskRunner{};
    FlutterCustomTaskRunners m_customTaskRunners{};
};
