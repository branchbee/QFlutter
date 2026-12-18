#pragma once

#include "plugins/FlutterPlugin.h"

#include <QElapsedTimer>
#include <QString>

#include <cstdint>
#include <map>
#include <memory>

class TextureManager;
class QTimer;

/// Host side of the "qflutter/texture" MethodChannel.
///
/// Exposes Flutter external textures rendered natively with QPainter:
///   createTexture({width, height, fps, playing}) -> info map (see getInfo)
///   destroyTexture({textureId})                  -> null
///   setPlaying({textureId, playing})             -> {textureId, playing}
///   getInfo({textureId})                         -> telemetry map
///
/// Pipeline per texture: QTimer on the GUI thread renders a deterministic
/// animated frame with QPainter into a QImage(RGBA8888), then
/// TextureManager::updateTexture() copies it and marks a frame available; the
/// engine's raster thread uploads it into a GL texture that Dart displays with
/// `Texture(textureId: id)`.
class TexturePlugin final : public FlutterPlugin {
public:
    TexturePlugin() = default;
    ~TexturePlugin() override;

    QString channel() const override;
    bool initialize(const PluginContext& context) override;
    QByteArray handleMethodCall(const FlutterMethodCall& call) override;
    void onEngineStopping() override;
    void shutdown() override;

    /// Defaults / accepted ranges of createTexture().
    static constexpr int kDefaultSize = 256;
    static constexpr int kMinSize = 16;
    static constexpr int kMaxSize = 1024;
    static constexpr int kDefaultFps = 30;
    static constexpr int kMinFps = 1;
    static constexpr int kMaxFps = 120;

private:
    struct DemoTexture {
        int64_t id = -1;
        int width = kDefaultSize;
        int height = kDefaultSize;
        int fps = kDefaultFps;
        bool playing = false;
        quint64 frameIndex = 0;
        double elapsedSeconds = 0.0;  // accumulated while playing
        QElapsedTimer clock;          // runs only while playing
        QTimer* timer = nullptr;
        ~DemoTexture();
        void stopTimer();
    };

    QByteArray handleCreateTexture(const FlutterMethodCall& call);
    QByteArray handleDestroyTexture(const FlutterMethodCall& call);
    QByteArray handleSetPlaying(const FlutterMethodCall& call);
    QByteArray handleGetInfo(const FlutterMethodCall& call);

    DemoTexture* findTexture(const FlutterMethodCall& call, int64_t* idOut) const;
    double elapsedAt(const DemoTexture& texture) const;
    void renderFrame(DemoTexture& texture);
    void onTick(int64_t id);
    void destroyAllTextures();
    FlutterValue encodeInfo(const DemoTexture& texture) const;

    TextureManager* m_manager = nullptr;
    std::map<int64_t, std::unique_ptr<DemoTexture>> m_textures;
};
