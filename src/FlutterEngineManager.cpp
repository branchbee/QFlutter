#include "FlutterEngineManager.h"
#include "log/log.h"

using namespace QFlutterLog;

FlutterEngineManager::~FlutterEngineManager() {
    stop();
}

bool FlutterEngineManager::start(const FlutterRendererConfig& renderer,
                                 const FlutterProjectArgs& projectArgs,
                                 void* userData,
                                 const QString& aotLibraryPath) {
    if (m_engine.load(std::memory_order_acquire)) {
        logD(kEngine) << "start ignored: engine is already running";
        return true;
    }

    const bool useAot = !aotLibraryPath.isEmpty();
    logI(kEngine) << "starting engine in" << (useAot ? "AOT" : "JIT") << "mode";
    m_shuttingDown.store(false, std::memory_order_release);

    // AOT mode: resolve app.so into an engine-owned snapshot handle and pass
    // it through FlutterProjectArgs::aot_data. The path buffer only has to
    // stay alive until FlutterEngineInitialize() returns.
    FlutterProjectArgs args = projectArgs;
    QByteArray aotPathUtf8;
    if (useAot) {
        aotPathUtf8 = aotLibraryPath.toUtf8();
        FlutterEngineAOTDataSource source{};
        source.type = kFlutterEngineAOTDataSourceTypeElfPath;
        source.elf_path = aotPathUtf8.constData();

        FlutterEngineAOTData aotData = nullptr;
        const auto aotResult = FlutterEngineCreateAOTData(&source, &aotData);
        if (aotResult != kSuccess || !aotData) {
            logE(kEngine) << "FlutterEngineCreateAOTData failed:" << static_cast<int>(aotResult)
                          << "snapshot:" << aotLibraryPath;
            logE(kEngine) << "The engine library must be an AOT-enabled (release/profile) build; "
                             "a debug/JIT engine cannot load app.so. Use --mode jit with the "
                             "current engine or deploy a matching AOT flutter_engine";
            return false;
        }
        m_aotData = aotData;
        args.aot_data = aotData;
        // Required before FlutterEngineCollectAOTData() may release the data.
        args.shutdown_dart_vm_when_done = true;
        logI(kEngine) << "AOT snapshot ready:" << aotLibraryPath;
    }

    // Two-phase startup: get a valid engine handle first so callbacks (notably
    // vsync) fired during startup already see the engine, then run it.
    FlutterEngine engine = nullptr;
    auto result = FlutterEngineInitialize(FLUTTER_ENGINE_VERSION, &renderer,
                                          &args, userData, &engine);
    if (result != kSuccess) {
        logE(kEngine) << "FlutterEngineInitialize failed:" << static_cast<int>(result)
                      << "(check --assets points to flutter_assets, --icu to icudtl.dat"
                      << (useAot ? " and --app-so points to a matching AOT app.so)" : ")");
        releaseAotData();
        return false;
    }
    m_engine.store(engine, std::memory_order_release);
    logD(kEngine) << "engine handle acquired, running FlutterEngineRunInitialized";

    result = FlutterEngineRunInitialized(engine);
    if (result != kSuccess) {
        logE(kEngine) << "FlutterEngineRunInitialized failed:" << static_cast<int>(result);
        m_engine.store(nullptr, std::memory_order_release);
        FlutterEngineShutdown(engine);
        releaseAotData();
        return false;
    }
    return true;
}

void FlutterEngineManager::releaseAotData() {
    if (!m_aotData) return;
    const auto result = FlutterEngineCollectAOTData(m_aotData);
    m_aotData = nullptr;
    if (result != kSuccess) {
        logW(kEngine) << "FlutterEngineCollectAOTData failed:" << static_cast<int>(result);
    } else {
        logD(kEngine) << "AOT data collected";
    }
}

void FlutterEngineManager::stop() {
    FlutterEngine eng = m_engine.exchange(nullptr, std::memory_order_acq_rel);
    if (!eng) {
        logD(kEngine) << "stop ignored: engine is not running";
        releaseAotData();
        return;
    }

    logI(kEngine) << "stopping engine";
    m_shuttingDown.store(true, std::memory_order_release);

    FlutterEngineShutdown(eng);
    logD(kEngine) << "FlutterEngineShutdown completed, releasing views and GL resources";
    releaseAotData();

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

bool FlutterEngineManager::sendPlatformMessage(const char* channel,
                                               const QByteArray& payload) const {
    FlutterEngine eng = engine();
    if (!eng || !channel) return false;
    FlutterPlatformMessage message{};
    message.struct_size = sizeof(message);
    message.channel = channel;
    message.message = reinterpret_cast<const uint8_t*>(payload.constData());
    message.message_size = static_cast<size_t>(payload.size());
    message.response_handle = nullptr;
    return FlutterEngineSendPlatformMessage(eng, &message) == kSuccess;
}

bool FlutterEngineManager::sendKeyEvent(const FlutterKeyEvent& event) const {
    FlutterEngine eng = engine();
    if (!eng) return false;
    return FlutterEngineSendKeyEvent(eng, &event, nullptr, nullptr) == kSuccess;
}

bool FlutterEngineManager::sendVsync(intptr_t baton, uint64_t frameStartNanos,
                                     uint64_t frameTargetNanos) const {
    FlutterEngine eng = engine();
    if (!eng) return false;
    return FlutterEngineOnVsync(eng, baton, frameStartNanos, frameTargetNanos) ==
           kSuccess;
}

bool FlutterEngineManager::registerExternalTexture(int64_t textureId) const {
    FlutterEngine eng = engine();
    if (!eng) return false;
    const auto result = FlutterEngineRegisterExternalTexture(eng, textureId);
    if (result != kSuccess) {
        logW(kEngine) << "FlutterEngineRegisterExternalTexture failed:"
                      << static_cast<int>(result) << "texture" << textureId;
        return false;
    }
    return true;
}

bool FlutterEngineManager::unregisterExternalTexture(int64_t textureId) const {
    FlutterEngine eng = engine();
    if (!eng) return false;
    const auto result = FlutterEngineUnregisterExternalTexture(eng, textureId);
    if (result != kSuccess) {
        logW(kEngine) << "FlutterEngineUnregisterExternalTexture failed:"
                      << static_cast<int>(result) << "texture" << textureId;
        return false;
    }
    return true;
}

bool FlutterEngineManager::markExternalTextureFrameAvailable(int64_t textureId) const {
    FlutterEngine eng = engine();
    if (!eng) return false;
    const auto result = FlutterEngineMarkExternalTextureFrameAvailable(eng, textureId);
    if (result != kSuccess) {
        logW(kEngine) << "FlutterEngineMarkExternalTextureFrameAvailable failed:"
                      << static_cast<int>(result) << "texture" << textureId;
        return false;
    }
    return true;
}

bool FlutterEngineManager::updateLocales(const FlutterLocale** locales, size_t count) const {
    FlutterEngine eng = engine();
    if (!eng || !locales || count == 0) return false;
    const auto result = FlutterEngineUpdateLocales(eng, locales, count);
    if (result != kSuccess) {
        logW(kEngine) << "FlutterEngineUpdateLocales failed:" << static_cast<int>(result);
        return false;
    }
    return true;
}
