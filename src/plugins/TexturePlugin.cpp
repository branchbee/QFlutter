#include "plugins/TexturePlugin.h"

#include "TextureManager.h"
#include "log/log.h"
#include "plugins/FlutterMethodCodec.h"
#include "plugins/StandardMessageCodec.h"
#include "plugins/TextureDemoRenderer.h"

#include <QImage>
#include <QObject>
#include <QTimer>

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <utility>

using namespace QFlutterLog;

namespace {

FlutterValue makeMap(std::initializer_list<std::pair<const char*, FlutterValue>> items) {
    QVector<QPair<FlutterValue, FlutterValue>> entries;
    entries.reserve(static_cast<int>(items.size()));
    for (const auto& item : items) {
        entries.append({FlutterValue::string(QString::fromLatin1(item.first)), item.second});
    }
    return FlutterValue::map(std::move(entries));
}

QByteArray errorNoSuchTexture(int64_t id) {
    return FlutterMethodCodec::encodeError(
        QStringLiteral("NO_SUCH_TEXTURE"),
        QStringLiteral("The requested texture (%1) does not exist.").arg(id));
}

}  // namespace

TexturePlugin::DemoTexture::~DemoTexture() {
    stopTimer();
}

void TexturePlugin::DemoTexture::stopTimer() {
    if (timer) {
        timer->stop();
        QObject::disconnect(timer, nullptr, nullptr, nullptr);
        delete timer;
        timer = nullptr;
    }
}

QString TexturePlugin::channel() const {
    return QStringLiteral("qflutter/texture");
}

bool TexturePlugin::initialize(const PluginContext& context) {
    if (!context.textures) {
        logE(kPlatform) << "texture plugin requires the texture manager";
        return false;
    }
    m_manager = context.textures;
    return true;
}

QByteArray TexturePlugin::handleMethodCall(const FlutterMethodCall& call) {
    const QString& method = call.method();
    if (method == QLatin1String("createTexture")) return handleCreateTexture(call);
    if (method == QLatin1String("destroyTexture")) return handleDestroyTexture(call);
    if (method == QLatin1String("setPlaying")) return handleSetPlaying(call);
    if (method == QLatin1String("getInfo")) return handleGetInfo(call);

    logW(kPlatform) << "unknown method" << method << "on" << channel();
    return FlutterMethodCodec::encodeError(
        QStringLiteral("NO_SUCH_METHOD"),
        QStringLiteral("No implementation for method '%1'.").arg(method));
}

TexturePlugin::DemoTexture* TexturePlugin::findTexture(const FlutterMethodCall& call,
                                                       int64_t* idOut) const {
    if (!call.hasNumber(QStringLiteral("textureId"))) return nullptr;
    const double raw = call.number(QStringLiteral("textureId"), NAN);
    if (!std::isfinite(raw)) return nullptr;
    const int64_t id = static_cast<int64_t>(std::llround(raw));
    if (idOut) *idOut = id;
    auto it = m_textures.find(id);
    return it == m_textures.end() ? nullptr : it->second.get();
}

double TexturePlugin::elapsedAt(const DemoTexture& texture) const {
    double elapsed = texture.elapsedSeconds;
    if (texture.playing && texture.clock.isValid()) {
        elapsed += static_cast<double>(texture.clock.nsecsElapsed()) / 1e9;
    }
    return elapsed;
}

void TexturePlugin::renderFrame(DemoTexture& texture) {
    const double t = elapsedAt(texture);
    const QImage frame =
        renderTextureDemoFrame(texture.width, texture.height, t, texture.frameIndex);
    if (frame.isNull()) return;
    if (m_manager) {
        m_manager->updateTexture(texture.id, frame.width(), frame.height(),
                                 reinterpret_cast<const uint8_t*>(frame.constBits()),
                                 static_cast<size_t>(frame.bytesPerLine()));
    }
    ++texture.frameIndex;
}

void TexturePlugin::onTick(int64_t id) {
    auto it = m_textures.find(id);
    if (it == m_textures.end() || !it->second->playing) return;
    renderFrame(*it->second);
}

QByteArray TexturePlugin::handleCreateTexture(const FlutterMethodCall& call) {
    const double rawWidth = call.number(QStringLiteral("width"),
                                        static_cast<double>(kDefaultSize));
    const double rawHeight = call.number(QStringLiteral("height"),
                                         static_cast<double>(kDefaultSize));
    const double rawFps = call.number(QStringLiteral("fps"),
                                      static_cast<double>(kDefaultFps));
    const bool playing = call.boolean(QStringLiteral("playing"), true);

    if (!std::isfinite(rawWidth) || !std::isfinite(rawHeight) || !std::isfinite(rawFps)) {
        return FlutterMethodCodec::encodeError(
            QStringLiteral("INVALID_ARGS"),
            QStringLiteral("Texture width, height and fps must be finite numbers."));
    }
    const int width = static_cast<int>(std::lround(rawWidth));
    const int height = static_cast<int>(std::lround(rawHeight));
    const int fps = static_cast<int>(std::lround(rawFps));
    if (width < kMinSize || width > kMaxSize || height < kMinSize || height > kMaxSize ||
        fps < kMinFps || fps > kMaxFps) {
        logW(kPlatform) << "createTexture: invalid args" << width << "x" << height << fps;
        return FlutterMethodCodec::encodeError(
            QStringLiteral("INVALID_ARGS"),
            QStringLiteral("Texture size must be %1..%2 and fps %3..%4.")
                .arg(kMinSize)
                .arg(kMaxSize)
                .arg(kMinFps)
                .arg(kMaxFps));
    }

    if (!m_manager) {
        return FlutterMethodCodec::encodeError(
            QStringLiteral("NO_ENGINE"), QStringLiteral("Texture service is not available."));
    }
    const int64_t id = m_manager->createTexture(width, height);
    if (id < 0) {
        logW(kPlatform) << "createTexture: engine rejected texture" << width << "x" << height;
        return FlutterMethodCodec::encodeError(
            QStringLiteral("TEXTURE_CREATE_FAILED"),
            QStringLiteral("Could not register the external texture (engine not running?)."));
    }

    auto texture = std::make_unique<DemoTexture>();
    texture->id = id;
    texture->width = width;
    texture->height = height;
    texture->fps = fps;
    texture->timer = new QTimer();
    texture->timer->setTimerType(Qt::PreciseTimer);
    texture->timer->setInterval(std::max(1, static_cast<int>(std::lround(1000.0 / fps))));
    QObject::connect(texture->timer, &QTimer::timeout, texture->timer,
                     [this, id]() { onTick(id); });

    // Publish frame 0 synchronously so the texture already has content when
    // Dart receives the reply and builds its `Texture` widget.
    renderFrame(*texture);

    if (playing) {
        texture->playing = true;
        texture->clock.start();
        texture->timer->start();
    }

    const FlutterValue info = encodeInfo(*texture);
    m_textures.emplace(id, std::move(texture));
    logI(kPlatform) << "texture" << id << "created (native demo)" << width << "x" << height
                    << "fps" << fps << (playing ? "playing" : "paused");
    return FlutterMethodCodec::encodeSuccess(info);
}

QByteArray TexturePlugin::handleDestroyTexture(const FlutterMethodCall& call) {
    int64_t id = -1;
    if (!findTexture(call, &id)) {
        return errorNoSuchTexture(id);
    }
    auto it = m_textures.find(id);
    it->second->stopTimer();
    m_textures.erase(it);
    if (m_manager) m_manager->destroyTexture(id);
    logI(kPlatform) << "texture" << id << "destroyed by Dart";
    return FlutterMethodCodec::encodeSuccessVoid();
}

QByteArray TexturePlugin::handleSetPlaying(const FlutterMethodCall& call) {
    int64_t id = -1;
    DemoTexture* texture = findTexture(call, &id);
    if (!texture) return errorNoSuchTexture(id);
    const bool playing = call.boolean(QStringLiteral("playing"), true);
    if (playing == texture->playing) {
        return FlutterMethodCodec::encodeSuccess(makeMap({
            {"textureId", FlutterValue::integer(id)},
            {"playing", FlutterValue::boolean(texture->playing)},
        }));
    }
    if (playing) {
        texture->playing = true;
        texture->clock.start();
        if (texture->timer) texture->timer->start();
    } else {
        if (texture->clock.isValid()) {
            texture->elapsedSeconds +=
                static_cast<double>(texture->clock.nsecsElapsed()) / 1e9;
        }
        texture->clock.invalidate();
        texture->playing = false;
        if (texture->timer) texture->timer->stop();
    }
    logI(kPlatform) << "texture" << id << (playing ? "resumed" : "paused");
    return FlutterMethodCodec::encodeSuccess(makeMap({
        {"textureId", FlutterValue::integer(id)},
        {"playing", FlutterValue::boolean(texture->playing)},
    }));
}

QByteArray TexturePlugin::handleGetInfo(const FlutterMethodCall& call) {
    int64_t id = -1;
    const DemoTexture* texture = findTexture(call, &id);
    if (!texture) return errorNoSuchTexture(id);
    return FlutterMethodCodec::encodeSuccess(encodeInfo(*texture));
}

FlutterValue TexturePlugin::encodeInfo(const DemoTexture& texture) const {
    TextureManager::Stats stats;
    if (m_manager) m_manager->stats(texture.id, &stats);
    return makeMap({
        {"textureId", FlutterValue::integer(texture.id)},
        {"width", FlutterValue::integer(texture.width)},
        {"height", FlutterValue::integer(texture.height)},
        {"fps", FlutterValue::integer(texture.fps)},
        {"playing", FlutterValue::boolean(texture.playing)},
        {"nativeFrames", FlutterValue::integer(static_cast<qint64>(texture.frameIndex))},
        {"framesSubmitted", FlutterValue::integer(static_cast<qint64>(stats.framesSubmitted))},
        {"framesUploaded", FlutterValue::integer(static_cast<qint64>(stats.framesUploaded))},
        {"glReady", FlutterValue::boolean(stats.glReady)},
        {"elapsedSeconds", FlutterValue::float64(elapsedAt(texture))},
    });
}

void TexturePlugin::destroyAllTextures() {
    for (auto& kv : m_textures) {
        if (kv.second) kv.second->stopTimer();
        if (m_manager) m_manager->destroyTexture(kv.first);
    }
    m_textures.clear();
}

void TexturePlugin::onEngineStopping() {
    destroyAllTextures();
}

void TexturePlugin::shutdown() {
    destroyAllTextures();
    m_manager = nullptr;
}

TexturePlugin::~TexturePlugin() {
    destroyAllTextures();
}
