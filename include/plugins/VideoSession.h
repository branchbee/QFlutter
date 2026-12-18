#pragma once

#include "plugins/FlutterMethodCodec.h"
#include "plugins/StandardMessageCodec.h"
#include "plugins/VideoFrameConverter.h"
#include "plugins/VideoPacing.h"

#include <QObject>
#include <QString>

#include <cstdint>
#include <functional>

class QAudioOutput;
class QMediaPlayer;
class QTimer;
class QVideoFrame;
class QVideoSink;
class FlutterEngineManager;
class TextureManager;

/// Options captured when a video session is created (see createVideo).
struct VideoSessionOptions {
    QString mode = QStringLiteral("texture");
    int width = 1280;
    int height = 720;
    bool loop = false;
    double volume = 0.8;
    bool muted = false;
    double rate = 1.0;
};

/// One video playback session: QMediaPlayer + QAudioOutput + QVideoSink.
///
/// Every frame delivered by the sink on the platform (GUI) thread is paced
/// (duplicate timestamps skipped), converted to packed RGBA8888
/// (VideoFrameConverter) and published into TextureManager under |textureId|,
/// so Dart can show it with `Texture(textureId: ...)`. State is pushed through
/// the |publish| callback (wired by VideoPlugin to `onVideoState`) on every
/// player state change and at ~30 Hz while a source is loaded.
///
/// Lives on the GUI thread and is owned by VideoPlugin's session map.
class VideoSession final : public QObject {
public:
    VideoSession(FlutterEngineManager* engine, TextureManager* textures, int64_t videoId,
                 int64_t textureId, const VideoSessionOptions& options,
                 QObject* parent = nullptr);
    ~VideoSession() override;

    /// Receives the encoded `onVideoState` map. Set by VideoPlugin.
    std::function<void(const FlutterValue&)> publish;

    int64_t videoId() const { return m_videoId; }
    int64_t textureId() const { return m_textureId; }
    const QString& mode() const { return m_options.mode; }
    QString title() const { return m_title; }

    /// Loads a local media file. Returns false with a human readable reason in
    /// |errorOut| when the file is missing/empty. Keeps loop/volume/muted/rate.
    bool open(const QString& rawPath, QString* errorOut);

    void play();
    void pause();
    void stop();
    /// Seeks within 0..duration and returns the clamped target in ms.
    qint64 seek(qint64 positionMs);
    void setVolume(double volume);
    void setMuted(bool muted);
    void setLoop(bool enabled);
    void setRate(double rate);

    /// Stops playback, unloads the source and resets media/frame telemetry
    /// (the texture registration is owned by the plugin and kept).
    void release();

    /// Engine is stopping: stop the state timer, pause the player.
    void stopTimers();

    /// Releases the engine reference so late signals do not push anything.
    void detachEngine();

    /// State map pushed as `onVideoState` (also returned by getInfo alongside
    /// a few identity/texture fields).
    FlutterValue stateValue() const;
    FlutterValue infoValue() const;

private:
    void readMeta();
    void onMediaStatus(int status);
    void onVideoFrame(const QVideoFrame& frame);
    void onTick();
    void pushState();
    QString stateString() const;
    void resetFrameTelemetry();
    void resetMediaState();
    struct TextureSnapshot {
        bool valid = false;
        int width = 0;
        int height = 0;
        quint64 framesSubmitted = 0;
        quint64 framesUploaded = 0;
        bool glReady = false;
    };
    TextureSnapshot textureSnapshot() const;
    FlutterValue buildStateMap(bool includeInfo, const TextureSnapshot& tex) const;

    FlutterEngineManager* m_engine = nullptr;
    TextureManager* m_textures = nullptr;
    int64_t m_videoId = 0;
    int64_t m_textureId = 0;
    VideoSessionOptions m_options;

    QMediaPlayer* m_player = nullptr;
    QAudioOutput* m_audioOutput = nullptr;
    QVideoSink* m_sink = nullptr;
    QTimer* m_tick = nullptr;

    VideoPacing::FramePacer m_pacer;
    VideoConvertOptions m_convertOptions;

    QString m_path;
    QString m_title;
    QString m_artist;
    QString m_album;
    QString m_error;
    QString m_pixelFormat;
    QString m_backend;
    float m_volume = 0.8f;
    bool m_loop = false;
    bool m_muted = false;
    double m_rate = 1.0;
    bool m_hasSource = false;
    bool m_loading = false;
    bool m_hasVideo = false;
    bool m_hasFrame = false;
    qint64 m_durationMs = 0;
    int m_videoWidth = 0;
    int m_videoHeight = 0;
    int m_rotation = 0;
    double m_streamFrameRate = 0.0;

    quint64 m_framesDelivered = 0;
    quint64 m_framesPublished = 0;
    quint64 m_framesSkippedDuplicate = 0;
    quint64 m_convertFailures = 0;
    quint64 m_convertCount = 0;
    quint64 m_convertSumMicros = 0;
    quint64 m_convertMaxMicros = 0;
    /// TextureManager upload counter when the current media was opened, so
    /// framesUploaded / framesDropped are scoped to this playback even though
    /// the texture registration outlives individual open() calls.
    quint64 m_textureUploadedBase = 0;
};
