#pragma once

#include "plugins/FlutterPlugin.h"

#include <QString>

#include <cstdint>
#include <map>
#include <memory>

class TextureManager;
class WebViewTexture;

/// Host side of the "qflutter/webtexture" MethodChannel.
///
/// Renders an offscreen WebView2 instance (CompositionController + DirectComposition
/// visual) and captures it on the GPU with Windows.Graphics.Capture, publishing
/// each frame through TextureManager so Dart can display it with
/// `Texture(textureId: id)`.
///
/// Methods:
///   createWebTexture({width, height, html?, url?}) -> {textureId, width, height}
///   destroyWebTexture({textureId})                 -> null
///   loadUrl({textureId, url})                      -> {ok: true}
///   loadHtml({textureId, html})                    -> {ok: true}
///   sendMouse({textureId, kind, x, y, wheel?})     -> null
///   getInfo({textureId})                           -> telemetry map
///
/// Input kinds: move, leave, leftDown, leftUp, rightDown, rightUp, middleDown,
/// middleUp, wheel. Coordinates are in texture pixels.
class WebTexturePlugin final : public FlutterPlugin {
public:
    WebTexturePlugin();
    ~WebTexturePlugin() override;

    QString channel() const override;
    bool initialize(const PluginContext& context) override;
    QByteArray handleMethodCall(const FlutterMethodCall& call) override;
    void onEngineStopping() override;
    void shutdown() override;

    static constexpr int kDefaultWidth = 960;
    static constexpr int kDefaultHeight = 540;
    static constexpr int kMinSize = 64;
    static constexpr int kMaxSize = 2560;

private:
    QByteArray handleCreate(const FlutterMethodCall& call);
    QByteArray handleDestroy(const FlutterMethodCall& call);
    QByteArray handleLoadUrl(const FlutterMethodCall& call);
    QByteArray handleLoadHtml(const FlutterMethodCall& call);
    QByteArray handleSendMouse(const FlutterMethodCall& call);
    QByteArray handleGetInfo(const FlutterMethodCall& call);

    WebViewTexture* findTexture(const FlutterMethodCall& call, int64_t* idOut) const;
    void destroyAllTextures();

    TextureManager* m_manager = nullptr;
    std::map<int64_t, std::unique_ptr<WebViewTexture>> m_textures;
};
