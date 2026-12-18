#include "plugins/WebTexturePlugin.h"

#include "TextureManager.h"
#include "log/log.h"
#include "plugins/FlutterMethodCodec.h"
#include "plugins/StandardMessageCodec.h"
#include "plugins/WebViewTexture.h"

#include <QPair>
#include <QVector>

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
        QStringLiteral("The requested WebView texture (%1) does not exist.").arg(id));
}

int mouseKindFromString(const QString& kind) {
    if (kind == QLatin1String("move")) return 0;
    if (kind == QLatin1String("leave")) return 1;
    if (kind == QLatin1String("leftDown")) return 2;
    if (kind == QLatin1String("leftUp")) return 3;
    if (kind == QLatin1String("rightDown")) return 4;
    if (kind == QLatin1String("rightUp")) return 5;
    if (kind == QLatin1String("middleDown")) return 6;
    if (kind == QLatin1String("middleUp")) return 7;
    if (kind == QLatin1String("wheel")) return 8;
    return -1;
}

}  // namespace

WebTexturePlugin::WebTexturePlugin() = default;

WebTexturePlugin::~WebTexturePlugin() {
    destroyAllTextures();
}

QString WebTexturePlugin::channel() const {
    return QStringLiteral("qflutter/webtexture");
}

bool WebTexturePlugin::initialize(const PluginContext& context) {
    if (!context.textures) {
        logE(kPlatform) << "webtexture plugin requires the texture manager";
        return false;
    }
    m_manager = context.textures;
    return true;
}

QByteArray WebTexturePlugin::handleMethodCall(const FlutterMethodCall& call) {
    const QString& method = call.method();
    if (method == QLatin1String("createWebTexture")) return handleCreate(call);
    if (method == QLatin1String("destroyWebTexture")) return handleDestroy(call);
    if (method == QLatin1String("loadUrl")) return handleLoadUrl(call);
    if (method == QLatin1String("loadHtml")) return handleLoadHtml(call);
    if (method == QLatin1String("sendMouse")) return handleSendMouse(call);
    if (method == QLatin1String("getInfo")) return handleGetInfo(call);

    logW(kPlatform) << "unknown method" << method << "on" << channel();
    return FlutterMethodCodec::encodeError(
        QStringLiteral("NO_SUCH_METHOD"),
        QStringLiteral("No implementation for method '%1'.").arg(method));
}

WebViewTexture* WebTexturePlugin::findTexture(const FlutterMethodCall& call,
                                              int64_t* idOut) const {
    if (!call.hasNumber(QStringLiteral("textureId"))) return nullptr;
    const double raw = call.number(QStringLiteral("textureId"), NAN);
    if (!std::isfinite(raw)) return nullptr;
    const int64_t id = static_cast<int64_t>(std::llround(raw));
    if (idOut) *idOut = id;
    auto it = m_textures.find(id);
    return it == m_textures.end() ? nullptr : it->second.get();
}

QByteArray WebTexturePlugin::handleCreate(const FlutterMethodCall& call) {
    const double rawWidth = call.number(QStringLiteral("width"),
                                        static_cast<double>(kDefaultWidth));
    const double rawHeight = call.number(QStringLiteral("height"),
                                         static_cast<double>(kDefaultHeight));
    if (!std::isfinite(rawWidth) || !std::isfinite(rawHeight)) {
        return FlutterMethodCodec::encodeError(
            QStringLiteral("INVALID_ARGS"),
            QStringLiteral("WebView texture width and height must be finite numbers."));
    }
    const int width = static_cast<int>(std::lround(rawWidth));
    const int height = static_cast<int>(std::lround(rawHeight));
    if (width < kMinSize || width > kMaxSize || height < kMinSize || height > kMaxSize) {
        return FlutterMethodCodec::encodeError(
            QStringLiteral("INVALID_ARGS"),
            QStringLiteral("WebView texture size must be %1..%2 pixels.")
                .arg(kMinSize)
                .arg(kMaxSize));
    }
    if (!m_manager) {
        return FlutterMethodCodec::encodeError(
            QStringLiteral("NO_ENGINE"), QStringLiteral("Texture service is not available."));
    }

    WebViewTexture::Options options;
    options.width = width;
    options.height = height;
    options.html = call.string(QStringLiteral("html"), QString());
    options.url = call.string(QStringLiteral("url"), QString());

    auto texture = std::make_unique<WebViewTexture>(m_manager);
    int64_t id = -1;
    QString error;
    if (!texture->start(options, &id, &error)) {
        logW(kPlatform) << "createWebTexture failed:" << error;
        const bool unsupported = error.contains(QLatin1String("WebView2Loader.dll"));
        return FlutterMethodCodec::encodeError(
            unsupported ? QStringLiteral("WEBVIEW2_UNAVAILABLE")
                        : QStringLiteral("WEBVIEW2_CREATE_FAILED"),
            error);
    }
    m_textures.emplace(id, std::move(texture));
    logI(kPlatform) << "webview texture" << id << "created via Dart" << width << "x" << height;
    return FlutterMethodCodec::encodeSuccess(makeMap({
        {"textureId", FlutterValue::integer(id)},
        {"width", FlutterValue::integer(width)},
        {"height", FlutterValue::integer(height)},
    }));
}

QByteArray WebTexturePlugin::handleDestroy(const FlutterMethodCall& call) {
    int64_t id = -1;
    if (!findTexture(call, &id)) return errorNoSuchTexture(id);
    auto it = m_textures.find(id);
    it->second->shutdown();
    m_textures.erase(it);
    logI(kPlatform) << "webview texture" << id << "destroyed by Dart";
    return FlutterMethodCodec::encodeSuccessVoid();
}

QByteArray WebTexturePlugin::handleLoadUrl(const FlutterMethodCall& call) {
    int64_t id = -1;
    WebViewTexture* texture = findTexture(call, &id);
    if (!texture) return errorNoSuchTexture(id);
    const QString url = call.string(QStringLiteral("url"), QString()).trimmed();
    if (url.isEmpty()) {
        return FlutterMethodCodec::encodeError(
            QStringLiteral("INVALID_ARGS"), QStringLiteral("URL must not be empty."));
    }
    texture->loadUrl(url);
    logI(kPlatform) << "webview texture" << id << "loadUrl" << url;
    return FlutterMethodCodec::encodeSuccess(makeMap({{"ok", FlutterValue::boolean(true)}}));
}

QByteArray WebTexturePlugin::handleLoadHtml(const FlutterMethodCall& call) {
    int64_t id = -1;
    WebViewTexture* texture = findTexture(call, &id);
    if (!texture) return errorNoSuchTexture(id);
    const QString html = call.string(QStringLiteral("html"), QString());
    if (html.isEmpty()) {
        return FlutterMethodCodec::encodeError(
            QStringLiteral("INVALID_ARGS"), QStringLiteral("HTML must not be empty."));
    }
    texture->loadHtml(html);
    logI(kPlatform) << "webview texture" << id << "loadHtml" << html.size() << "chars";
    return FlutterMethodCodec::encodeSuccess(makeMap({{"ok", FlutterValue::boolean(true)}}));
}

QByteArray WebTexturePlugin::handleSendMouse(const FlutterMethodCall& call) {
    int64_t id = -1;
    WebViewTexture* texture = findTexture(call, &id);
    if (!texture) return errorNoSuchTexture(id);
    const QString kindName = call.string(QStringLiteral("kind"), QString());
    const int kind = mouseKindFromString(kindName);
    const double x = call.number(QStringLiteral("x"), NAN);
    const double y = call.number(QStringLiteral("y"), NAN);
    const double wheel = call.number(QStringLiteral("wheel"), 0.0);
    if (kind < 0 || !std::isfinite(x) || !std::isfinite(y) || !std::isfinite(wheel)) {
        return FlutterMethodCodec::encodeError(
            QStringLiteral("INVALID_ARGS"),
            QStringLiteral("Invalid mouse event arguments."));
    }
    texture->sendMouse(kind, static_cast<int>(std::lround(x)), static_cast<int>(std::lround(y)),
                       static_cast<int>(std::lround(wheel)));
    return FlutterMethodCodec::encodeSuccessVoid();
}

QByteArray WebTexturePlugin::handleGetInfo(const FlutterMethodCall& call) {
    int64_t id = -1;
    WebViewTexture* texture = findTexture(call, &id);
    if (!texture) return errorNoSuchTexture(id);
    const WebViewTexture::Info info = texture->info();
    TextureManager::Stats stats;
    if (m_manager) m_manager->stats(info.textureId, &stats);
    const QString format = info.pixelFormat == 87 ? QStringLiteral("BGRA8")
                         : info.pixelFormat == 28 ? QStringLiteral("RGBA8")
                                                  : QString();
    return FlutterMethodCodec::encodeSuccess(makeMap({
        {"textureId", FlutterValue::integer(info.textureId)},
        {"width", FlutterValue::integer(info.width)},
        {"height", FlutterValue::integer(info.height)},
        {"ready", FlutterValue::boolean(info.ready)},
        {"error", FlutterValue::string(info.error)},
        {"errorDetail", FlutterValue::string(info.errorDetail)},
        {"browserVersion", FlutterValue::string(info.browserVersion)},
        {"sandboxFallback", FlutterValue::boolean(info.sandboxFallback)},
        {"pixelFormat", FlutterValue::string(format)},
        {"poolFrames", FlutterValue::integer(static_cast<qint64>(info.poolFrames))},
        {"framesSubmitted", FlutterValue::integer(static_cast<qint64>(info.framesSubmitted))},
        {"framesUploaded", FlutterValue::integer(static_cast<qint64>(stats.framesUploaded))},
        {"glReady", FlutterValue::boolean(stats.glReady)},
        {"lastReadbackUs", FlutterValue::integer(info.lastReadbackUs)},
        {"averageReadbackUs", FlutterValue::float64(info.averageReadbackUs)},
        {"fps", FlutterValue::float64(info.measuredFps)},
    }));
}

void WebTexturePlugin::destroyAllTextures() {
    for (auto& kv : m_textures) {
        if (kv.second) kv.second->shutdown();
    }
    m_textures.clear();
}

void WebTexturePlugin::onEngineStopping() {
    destroyAllTextures();
}

void WebTexturePlugin::shutdown() {
    destroyAllTextures();
    m_manager = nullptr;
}
