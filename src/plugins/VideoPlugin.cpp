#include "plugins/VideoPlugin.h"

#include "FlutterEngineManager.h"
#include "TextureManager.h"
#include "log/log.h"
#include "plugins/FlutterMethodCodec.h"
#include "plugins/StandardMessageCodec.h"
#include "plugins/VideoPacing.h"

#include <QFileInfo>
#include <QString>

#ifdef Q_OS_WIN
#include <qt_windows.h>
#include <commdlg.h>
#endif

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <utility>

using namespace QFlutterLog;

namespace {

constexpr const char* kChannel = "qflutter/video";
constexpr const char* kEventVideoState = "onVideoState";

FlutterValue makeMap(std::initializer_list<std::pair<const char*, FlutterValue>> items) {
    QVector<QPair<FlutterValue, FlutterValue>> entries;
    entries.reserve(static_cast<int>(items.size()));
    for (const auto& item : items) {
        entries.append({FlutterValue::string(QString::fromLatin1(item.first)), item.second});
    }
    return FlutterValue::map(std::move(entries));
}

QByteArray encodeMethodCall(const QString& method, const FlutterValue& args) {
    StandardMessageCodec::Writer writer;
    writer.writeValue(FlutterValue::string(method));
    writer.writeValue(args);
    return writer.takeData();
}

QByteArray errorNoSuchSession(int64_t id) {
    return FlutterMethodCodec::encodeError(
        QStringLiteral("NO_SUCH_VIDEO"),
        QStringLiteral("The requested video session (%1) does not exist.").arg(id));
}

QByteArray okTrue() {
    return FlutterMethodCodec::encodeSuccess(makeMap({{"ok", FlutterValue::boolean(true)}}));
}

QString pickVideoFile() {
#ifdef Q_OS_WIN
    wchar_t buffer[4096] = {0};
    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = nullptr;
    ofn.lpstrFilter =
        L"Video Files\0*.mp4;*.m4v;*.mkv;*.webm;*.mov;*.avi;*.wmv;*.ts;*.flv;*.mpg;*.mpeg\0"
        L"Audio Files\0*.mp3;*.wav;*.m4a;*.flac;*.ogg;*.aac;*.opus\0"
        L"All Files\0*.*\0";
    ofn.lpstrFile = buffer;
    ofn.nMaxFile = 4096;
    ofn.lpstrTitle = L"Open Video File";
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    if (::GetOpenFileNameW(&ofn)) return QString::fromWCharArray(buffer);
    return {};
#else
    return {};
#endif
}

}  // namespace

VideoPlugin::VideoPlugin() = default;
VideoPlugin::~VideoPlugin() {
    destroyAllSessions();
}

QString VideoPlugin::channel() const {
    return QString::fromLatin1(kChannel);
}

bool VideoPlugin::initialize(const PluginContext& context) {
    if (!context.engine || !context.textures) {
        logE(kPlatform) << "video plugin requires the engine and texture manager";
        return false;
    }
    m_engine = context.engine;
    m_textures = context.textures;
    logI(kPlatform) << "video plugin ready (Qt Multimedia + external texture)";
    return true;
}

QByteArray VideoPlugin::handleMethodCall(const FlutterMethodCall& call) {
    if (!m_engine || !m_textures) {
        return FlutterMethodCodec::encodeError(
            QStringLiteral("NO_ENGINE"), QStringLiteral("Video plugin is not initialized."));
    }
    const QString& method = call.method();
    if (method == QLatin1String("createVideo")) return handleCreateVideo(call);
    if (method == QLatin1String("destroyVideo")) return handleDestroyVideo(call);
    if (method == QLatin1String("open")) return handleOpen(call);
    if (method == QLatin1String("play")) return handlePlay(call);
    if (method == QLatin1String("pause")) return handlePause(call);
    if (method == QLatin1String("stop")) return handleStop(call);
    if (method == QLatin1String("seek")) return handleSeek(call);
    if (method == QLatin1String("setVolume")) return handleSetVolume(call);
    if (method == QLatin1String("setMuted")) return handleSetMuted(call);
    if (method == QLatin1String("setLoop")) return handleSetLoop(call);
    if (method == QLatin1String("setRate")) return handleSetRate(call);
    if (method == QLatin1String("getInfo")) return handleGetInfo(call);
    if (method == QLatin1String("pickFile")) return handlePickFile(call);

    logW(kPlatform) << "unknown method" << method << "on" << channel();
    return FlutterMethodCodec::encodeError(
        QStringLiteral("NO_SUCH_METHOD"),
        QStringLiteral("No implementation for method '%1'.").arg(method));
}

VideoSession* VideoPlugin::findSession(const FlutterMethodCall& call, int64_t* idOut) const {
    if (!call.hasNumber(QStringLiteral("videoId"))) return nullptr;
    const double raw = call.number(QStringLiteral("videoId"), NAN);
    if (!std::isfinite(raw)) return nullptr;
    const int64_t id = static_cast<int64_t>(std::llround(raw));
    if (idOut) *idOut = id;
    auto it = m_sessions.find(id);
    return it == m_sessions.end() ? nullptr : it->second.get();
}

QByteArray VideoPlugin::handleCreateVideo(const FlutterMethodCall& call) {
    const QString mode = call.string(QStringLiteral("mode"), QStringLiteral("texture"))
                             .trimmed()
                             .toLower();
    if (mode != QLatin1String("texture")) {
        return FlutterMethodCodec::encodeError(
            QStringLiteral("VIDEO_UNSUPPORTED"),
            QStringLiteral("Video mode '%1' is not implemented; only 'texture' is supported.")
                .arg(mode));
    }

    const double rawWidth = call.number(QStringLiteral("width"), static_cast<double>(kDefaultWidth));
    const double rawHeight =
        call.number(QStringLiteral("height"), static_cast<double>(kDefaultHeight));
    const double rawVolume = call.number(QStringLiteral("volume"), VideoPacing::kDefaultVolume);
    const double rawRate = call.number(QStringLiteral("rate"), 1.0);
    if (!std::isfinite(rawWidth) || !std::isfinite(rawHeight) || !std::isfinite(rawVolume) ||
        !std::isfinite(rawRate)) {
        return FlutterMethodCodec::encodeError(
            QStringLiteral("INVALID_ARGS"),
            QStringLiteral("Video width, height, volume and rate must be finite numbers."));
    }
    const int width = static_cast<int>(std::lround(rawWidth));
    const int height = static_cast<int>(std::lround(rawHeight));
    if (width < kMinSize || width > kMaxSize || height < kMinSize || height > kMaxSize) {
        return FlutterMethodCodec::encodeError(
            QStringLiteral("INVALID_ARGS"),
            QStringLiteral("Video texture size must be %1..%2 pixels.")
                .arg(kMinSize)
                .arg(kMaxSize));
    }

    const int64_t textureId = m_textures->createTexture(width, height);
    if (textureId < 0) {
        return FlutterMethodCodec::encodeError(
            QStringLiteral("CREATE_FAILED"),
            QStringLiteral("Failed to register the external video texture."));
    }

    VideoSessionOptions options;
    options.mode = mode;
    options.width = width;
    options.height = height;
    options.loop = call.boolean(QStringLiteral("loop"), false);
    options.volume = VideoPacing::clampVolume(rawVolume);
    options.muted = call.boolean(QStringLiteral("muted"), false);
    options.rate = VideoPacing::clampRate(rawRate);

    const int64_t videoId = m_nextVideoId++;
    auto session = std::make_unique<VideoSession>(m_engine, m_textures, videoId, textureId,
                                                  options);
    session->publish = [this, videoId](const FlutterValue& value) {
        if (!m_engine || !m_engine->isRunning()) return;
        m_engine->sendPlatformMessage(kChannel, encodeMethodCall(kEventVideoState, value));
    };
    m_sessions.emplace(videoId, std::move(session));
    logI(kPlatform) << "video session" << videoId << "created via Dart; texture" << textureId
                    << width << "x" << height << "mode" << mode;
    return FlutterMethodCodec::encodeSuccess(makeMap({
        {"videoId", FlutterValue::integer(videoId)},
        {"textureId", FlutterValue::integer(textureId)},
        {"mode", FlutterValue::string(mode)},
        {"width", FlutterValue::integer(width)},
        {"height", FlutterValue::integer(height)},
    }));
}

QByteArray VideoPlugin::handleDestroyVideo(const FlutterMethodCall& call) {
    int64_t id = -1;
    if (!findSession(call, &id)) {
        // destroyVideo is idempotent (e.g. window closed after cleanup).
        return FlutterMethodCodec::encodeSuccessVoid();
    }
    destroySession(id);
    return FlutterMethodCodec::encodeSuccessVoid();
}

QByteArray VideoPlugin::handleOpen(const FlutterMethodCall& call) {
    int64_t id = -1;
    VideoSession* session = findSession(call, &id);
    if (!session) return errorNoSuchSession(id);
    const QString path = call.string(QStringLiteral("path"), QString()).trimmed();
    if (path.isEmpty()) {
        return FlutterMethodCodec::encodeError(
            QStringLiteral("INVALID_ARGS"), QStringLiteral("Video path must not be empty."));
    }
    QString error;
    if (!session->open(path, &error)) {
        const bool notFound = error.contains(QLatin1String("not found"));
        return FlutterMethodCodec::encodeError(
            notFound ? QStringLiteral("VIDEO_NOT_FOUND") : QStringLiteral("OPEN_FAILED"), error);
    }
    return FlutterMethodCodec::encodeSuccess(makeMap({
        {"ok", FlutterValue::boolean(true)},
        {"path", FlutterValue::string(QFileInfo(path).absoluteFilePath())},
        {"title", FlutterValue::string(session->title())},
    }));
}

QByteArray VideoPlugin::handlePlay(const FlutterMethodCall& call) {
    int64_t id = -1;
    VideoSession* session = findSession(call, &id);
    if (!session) return errorNoSuchSession(id);
    session->play();
    return okTrue();
}

QByteArray VideoPlugin::handlePause(const FlutterMethodCall& call) {
    int64_t id = -1;
    VideoSession* session = findSession(call, &id);
    if (!session) return errorNoSuchSession(id);
    session->pause();
    return okTrue();
}

QByteArray VideoPlugin::handleStop(const FlutterMethodCall& call) {
    int64_t id = -1;
    VideoSession* session = findSession(call, &id);
    if (!session) return errorNoSuchSession(id);
    session->stop();
    return okTrue();
}

QByteArray VideoPlugin::handleSeek(const FlutterMethodCall& call) {
    int64_t id = -1;
    VideoSession* session = findSession(call, &id);
    if (!session) return errorNoSuchSession(id);
    const double raw = call.number(QStringLiteral("positionMs"), 0.0);
    if (!std::isfinite(raw)) {
        return FlutterMethodCodec::encodeError(
            QStringLiteral("INVALID_ARGS"),
            QStringLiteral("positionMs must be finite."));
    }
    const qint64 target = static_cast<qint64>(std::llround(std::max(0.0, raw)));
    const qint64 applied = session->seek(target);
    return FlutterMethodCodec::encodeSuccess(makeMap({
        {"ok", FlutterValue::boolean(true)},
        {"positionMs", FlutterValue::integer(applied)},
    }));
}

QByteArray VideoPlugin::handleSetVolume(const FlutterMethodCall& call) {
    int64_t id = -1;
    VideoSession* session = findSession(call, &id);
    if (!session) return errorNoSuchSession(id);
    const double raw = call.number(QStringLiteral("volume"), VideoPacing::kDefaultVolume);
    if (!std::isfinite(raw)) {
        return FlutterMethodCodec::encodeError(
            QStringLiteral("INVALID_ARGS"), QStringLiteral("volume must be finite."));
    }
    const double volume = VideoPacing::clampVolume(raw);
    session->setVolume(volume);
    return FlutterMethodCodec::encodeSuccess(makeMap({
        {"ok", FlutterValue::boolean(true)},
        {"volume", FlutterValue::float64(volume)},
    }));
}

QByteArray VideoPlugin::handleSetMuted(const FlutterMethodCall& call) {
    int64_t id = -1;
    VideoSession* session = findSession(call, &id);
    if (!session) return errorNoSuchSession(id);
    const bool muted = call.boolean(QStringLiteral("muted"), false);
    session->setMuted(muted);
    return FlutterMethodCodec::encodeSuccess(makeMap({
        {"ok", FlutterValue::boolean(true)},
        {"muted", FlutterValue::boolean(muted)},
    }));
}

QByteArray VideoPlugin::handleSetLoop(const FlutterMethodCall& call) {
    int64_t id = -1;
    VideoSession* session = findSession(call, &id);
    if (!session) return errorNoSuchSession(id);
    const bool enabled = call.boolean(QStringLiteral("enabled"), false);
    session->setLoop(enabled);
    return FlutterMethodCodec::encodeSuccess(makeMap({
        {"ok", FlutterValue::boolean(true)},
        {"loop", FlutterValue::boolean(enabled)},
    }));
}

QByteArray VideoPlugin::handleSetRate(const FlutterMethodCall& call) {
    int64_t id = -1;
    VideoSession* session = findSession(call, &id);
    if (!session) return errorNoSuchSession(id);
    const double raw = call.number(QStringLiteral("rate"), 1.0);
    if (!std::isfinite(raw)) {
        return FlutterMethodCodec::encodeError(
            QStringLiteral("INVALID_ARGS"), QStringLiteral("rate must be finite."));
    }
    const double rate = VideoPacing::clampRate(raw);
    session->setRate(rate);
    return FlutterMethodCodec::encodeSuccess(makeMap({
        {"ok", FlutterValue::boolean(true)},
        {"rate", FlutterValue::float64(rate)},
    }));
}

QByteArray VideoPlugin::handleGetInfo(const FlutterMethodCall& call) {
    int64_t id = -1;
    VideoSession* session = findSession(call, &id);
    if (!session) return errorNoSuchSession(id);
    return FlutterMethodCodec::encodeSuccess(session->infoValue());
}

QByteArray VideoPlugin::handlePickFile(const FlutterMethodCall& call) {
    (void)call;
    const QString path = pickVideoFile();
    return FlutterMethodCodec::encodeSuccess(makeMap({
        {"path", FlutterValue::string(path)},
    }));
}

void VideoPlugin::destroySession(int64_t id) {
    auto it = m_sessions.find(id);
    if (it == m_sessions.end()) return;
    const int64_t textureId = it->second->textureId();
    it->second->detachEngine();
    it->second->release();
    if (m_textures && textureId > 0) m_textures->destroyTexture(textureId);
    m_sessions.erase(it);
    logI(kPlatform) << "video session" << id << "destroyed by Dart; texture" << textureId;
}

void VideoPlugin::destroyAllSessions() {
    for (auto& kv : m_sessions) {
        if (!kv.second) continue;
        const int64_t textureId = kv.second->textureId();
        kv.second->detachEngine();
        kv.second->release();
        if (m_textures && textureId > 0) m_textures->destroyTexture(textureId);
    }
    m_sessions.clear();
}

void VideoPlugin::onEngineStopping() {
    for (auto& kv : m_sessions) {
        if (kv.second) kv.second->stopTimers();
    }
}

void VideoPlugin::shutdown() {
    destroyAllSessions();
    m_engine = nullptr;
    m_textures = nullptr;
}
