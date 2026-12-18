#pragma once

#include "plugins/FlutterPlugin.h"
#include "plugins/VideoSession.h"

#include <map>
#include <memory>

class FlutterEngineManager;
class TextureManager;

/// Host side of the "qflutter/video" MethodChannel: video playback decoded by
/// Qt Multimedia and displayed in Flutter through an external texture.
///
/// VideoSession owns QMediaPlayer + QAudioOutput + QVideoSink; every decoded
/// frame is converted to RGBA8888 and published through TextureManager, so
/// Dart shows it with `Texture(textureId: id)`. Only the `texture` mode is
/// implemented; the `mode` argument is kept so more presentation modes can be
/// added without changing the Dart contract.
///
/// Methods (Dart -> host):
///   createVideo({mode?, width?, height?, loop?, volume?, muted?, rate?})
///       -> {videoId, textureId, mode, width, height}
///   destroyVideo({videoId})      -> null (idempotent)
///   open({videoId, path})        -> {ok, path, title}
///   play({videoId})              -> {ok}
///   pause({videoId})             -> {ok}
///   stop({videoId})              -> {ok}
///   seek({videoId, positionMs})  -> {ok, positionMs}
///   setVolume({videoId, volume}) -> {ok, volume}
///   setMuted({videoId, muted})   -> {ok, muted}
///   setLoop({videoId, enabled})  -> {ok, loop}
///   setRate({videoId, rate})     -> {ok, rate}
///   getInfo({videoId})           -> telemetry map (state map + identity)
///   pickFile()                   -> {path}   native open dialog
///
/// Events (host -> Dart, same MethodChannel):
///   onVideoState({state, videoId, title, artist, album, path, durationMs,
///                 positionMs, volume, loop, muted, rate, hasVideo, hasFrame,
///                 videoWidth, videoHeight, rotation, streamFrameRate,
///                 pixelFormat, backend, framesDelivered, framesPublished,
///                 framesSkippedDuplicate, framesDropped, framesUploaded,
///                 glReady, convertMicrosAvg, convertMicrosMax, error})
///
/// States: stopped, loading, ready, playing, paused, ended, error.
/// Error codes: NO_ENGINE, INVALID_ARGS, VIDEO_NOT_FOUND, OPEN_FAILED,
///   CREATE_FAILED, TEXTURE_FAILED, VIDEO_UNSUPPORTED, NO_SUCH_VIDEO,
///   NO_SUCH_METHOD.
class VideoPlugin final : public FlutterPlugin {
public:
    VideoPlugin();
    ~VideoPlugin() override;

    QString channel() const override;
    bool initialize(const PluginContext& context) override;
    QByteArray handleMethodCall(const FlutterMethodCall& call) override;
    void onEngineStopping() override;
    void shutdown() override;

    static constexpr int kDefaultWidth = 1280;
    static constexpr int kDefaultHeight = 720;
    static constexpr int kMinSize = 64;
    static constexpr int kMaxSize = 2560;

private:
    QByteArray handleCreateVideo(const FlutterMethodCall& call);
    QByteArray handleDestroyVideo(const FlutterMethodCall& call);
    QByteArray handleOpen(const FlutterMethodCall& call);
    QByteArray handlePlay(const FlutterMethodCall& call);
    QByteArray handlePause(const FlutterMethodCall& call);
    QByteArray handleStop(const FlutterMethodCall& call);
    QByteArray handleSeek(const FlutterMethodCall& call);
    QByteArray handleSetVolume(const FlutterMethodCall& call);
    QByteArray handleSetMuted(const FlutterMethodCall& call);
    QByteArray handleSetLoop(const FlutterMethodCall& call);
    QByteArray handleSetRate(const FlutterMethodCall& call);
    QByteArray handleGetInfo(const FlutterMethodCall& call);
    QByteArray handlePickFile(const FlutterMethodCall& call);

    VideoSession* findSession(const FlutterMethodCall& call, int64_t* idOut) const;
    void destroySession(int64_t id);
    void destroyAllSessions();

    FlutterEngineManager* m_engine = nullptr;
    TextureManager* m_textures = nullptr;
    std::map<int64_t, std::unique_ptr<VideoSession>> m_sessions;
    int64_t m_nextVideoId = 1;
};
