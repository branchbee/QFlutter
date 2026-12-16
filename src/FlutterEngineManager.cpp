#include "FlutterEngineManager.h"
#include "log/log.h"

using namespace QFlutterLog;

FlutterEngineManager::~FlutterEngineManager() {
    stop();
}

bool FlutterEngineManager::start(const FlutterRendererConfig& renderer,
                                 const FlutterProjectArgs& projectArgs,
                                 void* userData) {
    if (m_engine.load(std::memory_order_acquire)) {
        logD(kEngine) << "start ignored: engine is already running";
        return true;
    }

    logI(kEngine) << "starting engine";
    m_shuttingDown.store(false, std::memory_order_release);

    // Two-phase startup: get a valid engine handle first so callbacks (notably
    // vsync) fired during startup already see the engine, then run it.
    FlutterEngine engine = nullptr;
    auto result = FlutterEngineInitialize(FLUTTER_ENGINE_VERSION, &renderer,
                                          &projectArgs, userData, &engine);
    if (result != kSuccess) {
        logE(kEngine) << "FlutterEngineInitialize failed:" << static_cast<int>(result)
                      << "(check --assets points to flutter_assets and --icu to icudtl.dat)";
        return false;
    }
    m_engine.store(engine, std::memory_order_release);
    logD(kEngine) << "engine handle acquired, running FlutterEngineRunInitialized";

    result = FlutterEngineRunInitialized(engine);
    if (result != kSuccess) {
        logE(kEngine) << "FlutterEngineRunInitialized failed:" << static_cast<int>(result);
        m_engine.store(nullptr, std::memory_order_release);
        FlutterEngineShutdown(engine);
        return false;
    }
    return true;
}

void FlutterEngineManager::stop() {
    FlutterEngine eng = m_engine.exchange(nullptr, std::memory_order_acq_rel);
    if (!eng) {
        logD(kEngine) << "stop ignored: engine is not running";
        return;
    }

    logI(kEngine) << "stopping engine";
    m_shuttingDown.store(true, std::memory_order_release);

    FlutterEngineShutdown(eng);
    logD(kEngine) << "FlutterEngineShutdown completed, releasing views and GL resources";

    m_shuttingDown.store(false, std::memory_order_release);
    logI(kEngine) << "engine stopped";
}

bool FlutterEngineManager::isRunning() const {
    return m_engine.load(std::memory_order_acquire) != nullptr;
}

bool FlutterEngineManager::sendWindowMetrics(const FlutterWindowMetricsEvent& event) const {
    FlutterEngine eng = engine();
    if (!eng) return false;
    return FlutterEngineSendWindowMetricsEvent(eng, &event) == kSuccess;
}

bool FlutterEngineManager::sendViewFocus(const FlutterViewFocusEvent& event) const {
    FlutterEngine eng = engine();
    if (!eng) return false;
    return FlutterEngineSendViewFocusEvent(eng, &event) == kSuccess;
}

bool FlutterEngineManager::sendPointer(const FlutterPointerEvent& event) const {
    FlutterEngine eng = engine();
    if (!eng) return false;
    return FlutterEngineSendPointerEvent(eng, &event, 1) == kSuccess;
}

bool FlutterEngineManager::sendPlatformMessageResponse(
    const FlutterPlatformMessageResponseHandle* handle,
    const uint8_t* data, size_t length) const {
    FlutterEngine eng = engine();
    if (!eng || !handle) return false;
    return FlutterEngineSendPlatformMessageResponse(eng, handle, data, length) == kSuccess;
}
