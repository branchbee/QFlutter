#include "plugins/VideoSession.h"

#include "FlutterEngineManager.h"
#include "TextureManager.h"
#include "log/log.h"

#include <QAudioOutput>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QMediaMetaData>
#include <QMediaPlayer>
#include <QTimer>
#include <QUrl>
#include <QVideoFrame>
#include <QVideoFrameFormat>
#include <QVideoSink>

#include <algorithm>
#include <initializer_list>
#include <utility>

using namespace QFlutterLog;

namespace {

constexpr int kTickIntervalMs = 33;
constexpr const char* kStateStopped = "stopped";
constexpr const char* kStateLoading = "loading";
constexpr const char* kStateReady = "ready";
constexpr const char* kStatePlaying = "playing";
constexpr const char* kStatePaused = "paused";
constexpr const char* kStateEnded = "ended";
constexpr const char* kStateError = "error";

QVector<QPair<FlutterValue, FlutterValue>> entriesWith(
    std::initializer_list<std::pair<const char*, FlutterValue>> items) {
    QVector<QPair<FlutterValue, FlutterValue>> entries;
    entries.reserve(static_cast<int>(items.size()));
    for (const auto& item : items) {
        entries.append({FlutterValue::string(QString::fromLatin1(item.first)), item.second});
    }
    return entries;
}

}  // namespace

VideoSession::VideoSession(FlutterEngineManager* engine, TextureManager* textures, int64_t videoId,
                           int64_t textureId, const VideoSessionOptions& options, QObject* parent)
    : QObject(parent),
      m_engine(engine),
      m_textures(textures),
      m_videoId(videoId),
      m_textureId(textureId),
      m_options(options) {
    m_volume = static_cast<float>(VideoPacing::clampVolume(options.volume));
    m_loop = options.loop;
    m_muted = options.muted;
    m_rate = VideoPacing::clampRate(options.rate);
    const QString backend = QString::fromLocal8Bit(qgetenv("QT_MEDIA_BACKEND")).trimmed();
    m_backend = backend.isEmpty() ? QStringLiteral("ffmpeg") : backend;

    m_player = new QMediaPlayer(this);
    m_audioOutput = new QAudioOutput(this);
    m_audioOutput->setVolume(m_volume);
    m_audioOutput->setMuted(m_muted);
    m_player->setAudioOutput(m_audioOutput);
    m_player->setPlaybackRate(m_rate);

    m_sink = new QVideoSink(this);
    m_player->setVideoSink(m_sink);

    connect(m_sink, &QVideoSink::videoFrameChanged, this,
            [this](const QVideoFrame& frame) { onVideoFrame(frame); });
    connect(m_player, &QMediaPlayer::playbackStateChanged, this,
            [this](QMediaPlayer::PlaybackState) { pushState(); });
    connect(m_player, &QMediaPlayer::mediaStatusChanged, this,
            [this](QMediaPlayer::MediaStatus status) { onMediaStatus(static_cast<int>(status)); });
    connect(m_player, &QMediaPlayer::hasVideoChanged, this, [this](bool hasVideo) {
        m_hasVideo = hasVideo;
        pushState();
    });
    connect(m_player, &QMediaPlayer::errorOccurred, this,
            [this](QMediaPlayer::Error, const QString& message) {
                m_error = message;
                logW(kPlatform) << "video player error:" << message;
                pushState();
            });
    connect(m_player, &QMediaPlayer::durationChanged, this, [this](qint64 durationMs) {
        if (durationMs >= 0 && m_error.isEmpty()) m_durationMs = durationMs;
    });
    connect(m_player, &QMediaPlayer::metaDataChanged, this, [this] { readMeta(); });

    m_tick = new QTimer(this);
    m_tick->setInterval(kTickIntervalMs);
    m_tick->setTimerType(Qt::PreciseTimer);
    connect(m_tick, &QTimer::timeout, this, [this] { onTick(); });
}

VideoSession::~VideoSession() {
    if (m_tick) m_tick->stop();
    if (m_player) {
        m_player->stop();
        m_player->setSource(QUrl());
    }
}

bool VideoSession::open(const QString& rawPath, QString* errorOut) {
    const QString path = QFileInfo(rawPath).absoluteFilePath();
    const QFileInfo info(path);
    if (rawPath.trimmed().isEmpty() || !info.exists() || !info.isFile()) {
        if (errorOut) *errorOut = QStringLiteral("File not found: %1").arg(rawPath);
        return false;
    }
    if (info.size() <= 0) {
        if (errorOut) *errorOut = QStringLiteral("File is empty: %1").arg(rawPath);
        return false;
    }

    m_error.clear();
    m_title = info.completeBaseName();
    m_artist.clear();
    m_album.clear();
    m_path = path;
    m_durationMs = 0;
    m_loading = true;
    m_hasSource = true;
    m_hasVideo = false;
    resetFrameTelemetry();

    m_player->stop();
    m_player->setSource(QUrl::fromLocalFile(path));
    m_player->setLoops(m_loop ? QMediaPlayer::Infinite : 1);
    m_player->setPlaybackRate(m_rate);
    m_audioOutput->setVolume(m_volume);
    m_audioOutput->setMuted(m_muted);
    readMeta();
    logI(kPlatform) << "video open:" << path << "title:" << m_title
                    << "texture:" << m_textureId;
    pushState();
    if (!m_tick->isActive()) m_tick->start();
    return true;
}

void VideoSession::play() {
    if (!m_hasSource || !m_player) return;
    m_player->play();
    if (!m_tick->isActive()) m_tick->start();
}

void VideoSession::pause() {
    if (m_player) m_player->pause();
}

void VideoSession::stop() {
    if (!m_player) return;
    m_player->stop();
    m_player->setPosition(0);
    m_pacer.reset();
    pushState();
}

qint64 VideoSession::seek(qint64 positionMs) {
    if (!m_player || !m_hasSource) return 0;
    const qint64 target = VideoPacing::clampSeekMs(positionMs, m_durationMs);
    // The next frame may legitimately reuse the previous timestamp after a
    // backwards seek, so forget the pacing state.
    m_pacer.reset();
    m_player->setPosition(target);
    return target;
}

void VideoSession::setVolume(double volume) {
    m_volume = static_cast<float>(VideoPacing::clampVolume(volume, static_cast<double>(m_volume)));
    if (m_audioOutput) m_audioOutput->setVolume(m_volume);
    pushState();
}

void VideoSession::setMuted(bool muted) {
    m_muted = muted;
    if (m_audioOutput) m_audioOutput->setMuted(m_muted);
    pushState();
}

void VideoSession::setLoop(bool enabled) {
    m_loop = enabled;
    if (m_player) m_player->setLoops(enabled ? QMediaPlayer::Infinite : 1);
    pushState();
}

void VideoSession::setRate(double rate) {
    m_rate = VideoPacing::clampRate(rate);
    if (m_player) m_player->setPlaybackRate(m_rate);
    pushState();
}

void VideoSession::release() {
    if (m_tick) m_tick->stop();
    if (m_player) {
        m_player->stop();
        m_player->setSource(QUrl());
    }
    resetMediaState();
    resetFrameTelemetry();
    pushState();
}

void VideoSession::stopTimers() {
    if (m_tick) m_tick->stop();
    if (m_player) m_player->pause();
}

void VideoSession::detachEngine() {
    stopTimers();
    m_engine = nullptr;
    publish = nullptr;
}

void VideoSession::readMeta() {
    if (!m_player) return;
    const QMediaMetaData meta = m_player->metaData();
    const QString title = meta.value(QMediaMetaData::Title).toString().trimmed();
    if (!title.isEmpty()) m_title = title;
    QString artist = meta.value(QMediaMetaData::Author).toString().trimmed();
    if (artist.isEmpty()) {
        artist = meta.value(QMediaMetaData::AlbumArtist).toString().trimmed();
    }
    if (!artist.isEmpty()) m_artist = artist;
    const QString album = meta.value(QMediaMetaData::AlbumTitle).toString().trimmed();
    if (!album.isEmpty()) m_album = album;
}

void VideoSession::onMediaStatus(int rawStatus) {
    const QMediaPlayer::MediaStatus status = static_cast<QMediaPlayer::MediaStatus>(rawStatus);
    switch (status) {
        case QMediaPlayer::LoadingMedia:
            m_loading = true;
            break;
        case QMediaPlayer::LoadedMedia:
        case QMediaPlayer::BufferedMedia:
            m_loading = false;
            readMeta();
            if (m_player) {
                if (m_player->duration() > 0) m_durationMs = m_player->duration();
                m_hasVideo = m_player->hasVideo();
            }
            break;
        case QMediaPlayer::EndOfMedia:
            m_loading = false;
            if (m_loop) {
                // Some backends report EndOfMedia even with loops enabled;
                // restart from the beginning on the next event-loop turn.
                QTimer::singleShot(0, this, [this] {
                    if (!m_player || !m_loop) return;
                    m_pacer.reset();
                    m_player->setPosition(0);
                    m_player->play();
                });
                return;
            }
            break;
        case QMediaPlayer::InvalidMedia:
            m_loading = false;
            if (m_error.isEmpty() && m_player) m_error = m_player->errorString();
            m_hasVideo = false;
            break;
        default:
            return;
    }
    pushState();
}

void VideoSession::onVideoFrame(const QVideoFrame& frame) {
    ++m_framesDelivered;
    if (!frame.isValid()) return;
    if (!m_pacer.accept(frame.startTime())) {
        ++m_framesSkippedDuplicate;
        return;
    }

    VideoConvertResult result = VideoFrameConverter::convert(frame, m_convertOptions);
    ++m_convertCount;
    const quint64 micros = static_cast<quint64>(std::max<qint64>(0, result.micros));
    m_convertSumMicros += micros;
    m_convertMaxMicros = std::max(m_convertMaxMicros, micros);
    if (!result.ok()) {
        ++m_convertFailures;
        if (m_error.isEmpty() && !result.error.isEmpty()) {
            m_error = result.error;
            logW(kPlatform) << "video frame conversion failed:" << result.error;
            pushState();
        }
        return;
    }

    m_hasVideo = true;
    m_rotation = result.rotation;
    m_streamFrameRate = frame.streamFrameRate();
    const QString formatName = QVideoFrameFormat::pixelFormatToString(frame.pixelFormat());
    if (!formatName.isEmpty()) m_pixelFormat = formatName;

    bool published = false;
    if (m_textures && m_textureId > 0) {
        published = m_textures->submitRgbaFrame(m_textureId, result.width, result.height,
                                                std::move(result.rgba));
    }
    const bool firstFrame = !m_hasFrame;
    const bool sizeChanged = m_videoWidth != result.width || m_videoHeight != result.height;
    if (published) {
        ++m_framesPublished;
        m_hasFrame = true;
    }
    m_videoWidth = result.width;
    m_videoHeight = result.height;
    if (firstFrame || sizeChanged) pushState();
}

void VideoSession::onTick() {
    if (!m_hasSource || !m_player) return;
    // Position/telemetry refreshes are only needed while the clock advances;
    // state changes (pause, seek, loop, volume, ...) push immediately.
    if (m_player->playbackState() == QMediaPlayer::PlayingState) pushState();
}

void VideoSession::pushState() {
    if (!publish) return;
    if (!m_engine || !m_engine->isRunning()) return;
    publish(stateValue());
}

QString VideoSession::stateString() const {
    if (!m_error.isEmpty()) return QString::fromLatin1(kStateError);
    if (!m_hasSource) return QString::fromLatin1(kStateStopped);
    const QMediaPlayer::PlaybackState playback =
        m_player ? m_player->playbackState() : QMediaPlayer::StoppedState;
    if (playback == QMediaPlayer::PlayingState) return QString::fromLatin1(kStatePlaying);
    if (playback == QMediaPlayer::PausedState) return QString::fromLatin1(kStatePaused);
    if (m_player) {
        const QMediaPlayer::MediaStatus status = m_player->mediaStatus();
        if (status == QMediaPlayer::EndOfMedia) return QString::fromLatin1(kStateEnded);
        if (status == QMediaPlayer::InvalidMedia) return QString::fromLatin1(kStateError);
    }
    if (m_loading) return QString::fromLatin1(kStateLoading);
    return QString::fromLatin1(kStateReady);
}

void VideoSession::resetMediaState() {
    m_hasSource = false;
    m_loading = false;
    m_error.clear();
    m_path.clear();
    m_title.clear();
    m_artist.clear();
    m_album.clear();
    m_durationMs = 0;
    m_hasVideo = false;
}

void VideoSession::resetFrameTelemetry() {
    m_hasFrame = false;
    m_videoWidth = 0;
    m_videoHeight = 0;
    m_rotation = 0;
    m_streamFrameRate = 0.0;
    m_pixelFormat.clear();
    m_framesDelivered = 0;
    m_framesPublished = 0;
    m_framesSkippedDuplicate = 0;
    m_convertFailures = 0;
    m_convertCount = 0;
    m_convertSumMicros = 0;
    m_convertMaxMicros = 0;
    m_pacer.reset();
    const TextureSnapshot snap = textureSnapshot();
    m_textureUploadedBase = snap.framesUploaded;
}

VideoSession::TextureSnapshot VideoSession::textureSnapshot() const {
    TextureSnapshot snap;
    if (!m_textures || m_textureId <= 0) return snap;
    TextureManager::Stats stats;
    if (m_textures->stats(m_textureId, &stats)) {
        snap.valid = true;
        snap.width = stats.width;
        snap.height = stats.height;
        snap.framesSubmitted = stats.framesSubmitted;
        snap.framesUploaded = stats.framesUploaded;
        snap.glReady = stats.glReady;
    }
    return snap;
}

FlutterValue VideoSession::buildStateMap(bool includeInfo, const TextureSnapshot& tex) const {
    qint64 positionMs = 0;
    qint64 durationMs = m_durationMs;
    if (m_player) {
        positionMs = m_player->position();
        // Do not fall back to the player's duration in the error state: after
        // a failed open() the backend may still report the previous duration.
        if (durationMs <= 0 && m_error.isEmpty() && m_player->duration() > 0) {
            durationMs = m_player->duration();
        }
    }
    if (!m_error.isEmpty()) {
        // A failed open can leave the previous media's duration/position in
        // the backend; report a clean zeroed timeline in the error state.
        positionMs = 0;
        durationMs = 0;
    }
    const quint64 uploadedSinceOpen = tex.framesUploaded > m_textureUploadedBase
                                          ? tex.framesUploaded - m_textureUploadedBase
                                          : 0;
    const quint64 framesDropped =
        m_framesPublished > uploadedSinceOpen ? m_framesPublished - uploadedSinceOpen : 0;
    const quint64 convertAvg = m_convertCount > 0 ? m_convertSumMicros / m_convertCount : 0;

    QVector<QPair<FlutterValue, FlutterValue>> entries = entriesWith({
        {"state", FlutterValue::string(stateString())},
        {"videoId", FlutterValue::integer(m_videoId)},
        {"title", FlutterValue::string(m_title)},
        {"artist", FlutterValue::string(m_artist)},
        {"album", FlutterValue::string(m_album)},
        {"path", FlutterValue::string(m_path)},
        {"durationMs", FlutterValue::integer(durationMs)},
        {"positionMs", FlutterValue::integer(positionMs)},
        {"volume", FlutterValue::float64(static_cast<double>(m_volume))},
        {"loop", FlutterValue::boolean(m_loop)},
        {"muted", FlutterValue::boolean(m_muted)},
        {"rate", FlutterValue::float64(m_rate)},
        {"hasVideo", FlutterValue::boolean(m_hasVideo)},
        {"hasFrame", FlutterValue::boolean(m_hasFrame)},
        {"videoWidth", FlutterValue::integer(m_videoWidth)},
        {"videoHeight", FlutterValue::integer(m_videoHeight)},
        {"rotation", FlutterValue::integer(m_rotation)},
        {"streamFrameRate", FlutterValue::float64(m_streamFrameRate)},
        {"pixelFormat", FlutterValue::string(m_pixelFormat)},
        {"backend", FlutterValue::string(m_backend)},
        {"framesDelivered", FlutterValue::integer(static_cast<qint64>(m_framesDelivered))},
        {"framesPublished", FlutterValue::integer(static_cast<qint64>(m_framesPublished))},
        {"framesSkippedDuplicate", FlutterValue::integer(static_cast<qint64>(m_framesSkippedDuplicate))},
        {"framesDropped", FlutterValue::integer(static_cast<qint64>(framesDropped))},
        {"framesUploaded", FlutterValue::integer(static_cast<qint64>(uploadedSinceOpen))},
        {"glReady", FlutterValue::boolean(tex.glReady)},
        {"convertMicrosAvg", FlutterValue::integer(static_cast<qint64>(convertAvg))},
        {"convertMicrosMax", FlutterValue::integer(static_cast<qint64>(m_convertMaxMicros))},
        {"error", FlutterValue::string(m_error)},
    });
    if (includeInfo) {
        auto append = [&entries](const char* key, FlutterValue value) {
            entries.append({FlutterValue::string(QString::fromLatin1(key)), std::move(value)});
        };
        append("mode", FlutterValue::string(m_options.mode));
        append("textureId", FlutterValue::integer(m_textureId));
        append("textureWidth", FlutterValue::integer(tex.width));
        append("textureHeight", FlutterValue::integer(tex.height));
        append("textureFramesSubmitted", FlutterValue::integer(static_cast<qint64>(tex.framesSubmitted)));
        append("convertFailures", FlutterValue::integer(static_cast<qint64>(m_convertFailures)));
    }
    return FlutterValue::map(std::move(entries));
}

FlutterValue VideoSession::stateValue() const {
    return buildStateMap(false, textureSnapshot());
}

FlutterValue VideoSession::infoValue() const {
    return buildStateMap(true, textureSnapshot());
}
