#include "plugins/AudioPlugin.h"

#include "FlutterEngineManager.h"
#include "log/log.h"
#include "plugins/FlutterMethodCodec.h"
#include "plugins/SpectrumAnalyzer.h"
#include "plugins/StandardMessageCodec.h"

#include <QAudioBuffer>
#include <QAudioBufferOutput>
#include <QAudioFormat>
#include <QAudioOutput>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTextStream>
#include <QMediaMetaData>
#include <QMediaPlayer>
#include <QTimer>
#include <QUrl>

#ifdef Q_OS_WIN
#include <qt_windows.h>
#include <commdlg.h>
#endif

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <utility>
#include <vector>

using namespace QFlutterLog;

namespace {

constexpr int kTickIntervalMs = 33;
constexpr const char* kChannel = "qflutter/audio";
constexpr const char* kEventState = "onState";
constexpr const char* kEventSpectrum = "onSpectrum";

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

FlutterValue floatList(const std::vector<float>& values) {
    QVector<double> out;
    out.reserve(static_cast<int>(values.size()));
    for (float v : values) out.append(static_cast<double>(v));
    return FlutterValue::float64List(std::move(out));
}

}  // namespace

/// Owns the Qt Multimedia objects and translates player signals / PCM taps
/// into `qflutter/audio` events. Lives on the platform (GUI) thread.
class AudioEngine final : public QObject {
public:
    explicit AudioEngine(FlutterEngineManager* engine, QObject* parent = nullptr)
        : QObject(parent), m_engine(engine) {
        m_player = new QMediaPlayer(this);
        m_audioOutput = new QAudioOutput(this);
        m_audioOutput->setVolume(m_volume);
        m_player->setAudioOutput(m_audioOutput);

        m_bufferOutput = new QAudioBufferOutput(this);
        m_player->setAudioBufferOutput(m_bufferOutput);

        connect(m_bufferOutput, &QAudioBufferOutput::audioBufferReceived, this,
                [this](const QAudioBuffer& buffer) { onAudioBuffer(buffer); });
        connect(m_player, &QMediaPlayer::playbackStateChanged, this,
                [this](QMediaPlayer::PlaybackState) { pushState(); });
        connect(m_player, &QMediaPlayer::mediaStatusChanged, this,
                [this](QMediaPlayer::MediaStatus status) { onMediaStatus(status); });
        connect(m_player, &QMediaPlayer::errorOccurred, this,
                [this](QMediaPlayer::Error, const QString& message) {
                    m_error = message;
                    logW(kPlatform) << "audio player error:" << message;
                    pushState();
                });
        connect(m_player, &QMediaPlayer::durationChanged, this,
                [this](qint64 durationMs) {
                    if (durationMs >= 0) m_durationMs = durationMs;
                });
        connect(m_player, &QMediaPlayer::metaDataChanged, this, [this] { readMeta(); });

        m_tick = new QTimer(this);
        m_tick->setInterval(kTickIntervalMs);
        m_tick->setTimerType(Qt::PreciseTimer);
        connect(m_tick, &QTimer::timeout, this, [this] { onTick(); });
    }

    ~AudioEngine() override {
        if (m_tick) m_tick->stop();
        if (m_player) {
            m_player->stop();
            m_player->setSource(QUrl());
        }
    }

    bool open(const QString& rawPath, QString* errorOut) {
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
        m_buffersReceived = 0;
        m_decodedFrames = 0;
        m_analyzer.reset(44100);
        m_sampleRate = 0;
        m_channels = 0;
        m_sampleFormat.clear();

        m_player->stop();
        m_player->setSource(QUrl::fromLocalFile(path));
        m_player->setLoops(m_loop ? QMediaPlayer::Infinite : 1);
        readMeta();
        logI(kPlatform) << "audio open:" << path << "title:" << m_title;
        pushState();
        if (!m_tick->isActive()) m_tick->start();
        return true;
    }

    void play() {
        if (!m_hasSource || !m_player) return;
        m_player->play();
        if (!m_tick->isActive()) m_tick->start();
    }

    void pause() {
        if (m_player) m_player->pause();
    }

    void stop() {
        if (!m_player) return;
        m_player->stop();
        m_player->setPosition(0);
    }

    void seek(qint64 ms) {
        if (!m_player || !m_hasSource) return;
        const qint64 limit = m_durationMs > 0 ? m_durationMs : 0;
        ms = std::clamp<qint64>(ms, 0, limit);
        m_player->setPosition(ms);
    }

    void setVolume(double volume) {
        m_volume = static_cast<float>(std::clamp(volume, 0.0, 1.0));
        if (m_audioOutput) m_audioOutput->setVolume(m_volume);
    }

    void setLoop(bool enabled) {
        m_loop = enabled;
        if (m_player) m_player->setLoops(enabled ? QMediaPlayer::Infinite : 1);
        pushState();
    }

    /// Pushes the current state map to Dart (used after loop/volume changes).
    void publishState() { pushState(); }

    void releaseMedia() {
        if (m_tick) m_tick->stop();
        if (m_player) {
            m_player->stop();
            m_player->setSource(QUrl());
        }
        m_hasSource = false;
        m_loading = false;
        m_error.clear();
        m_path.clear();
        m_title.clear();
        m_artist.clear();
        m_album.clear();
        m_durationMs = 0;
        m_buffersReceived = 0;
        m_decodedFrames = 0;
        m_sampleRate = 0;
        m_channels = 0;
        m_sampleFormat.clear();
        m_analyzer.reset(44100);
    }

    void stopTimers() {
        if (m_tick) m_tick->stop();
        if (m_player) m_player->stop();
    }

    void detachEngine() {
        stopTimers();
        m_engine = nullptr;
    }

    QString pickFile() const {
#ifdef Q_OS_WIN
        wchar_t buffer[4096] = {0};
        OPENFILENAMEW ofn{};
        ofn.lStructSize = sizeof(ofn);
        ofn.hwndOwner = nullptr;
        ofn.lpstrFilter =
            L"Audio Files\0*.mp3;*.wav;*.flac;*.ogg;*.m4a;*.aac;*.opus\0All Files\0*.*\0";
        ofn.lpstrFile = buffer;
        ofn.nMaxFile = 4096;
        ofn.lpstrTitle = L"Open Audio File";
        ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
        if (::GetOpenFileNameW(&ofn)) return QString::fromWCharArray(buffer);
        return {};
#else
        return {};
#endif
    }

    FlutterValue stateValue() const {
        double positionMs = 0.0;
        double durationMs = static_cast<double>(m_durationMs);
        if (m_player) {
            positionMs = static_cast<double>(m_player->position());
            if (m_durationMs <= 0 && m_player->duration() > 0) {
                durationMs = static_cast<double>(m_player->duration());
            }
        }
        return makeMap({
            {"state", FlutterValue::string(stateString())},
            {"title", FlutterValue::string(m_title)},
            {"artist", FlutterValue::string(m_artist)},
            {"album", FlutterValue::string(m_album)},
            {"path", FlutterValue::string(m_path)},
            {"durationMs", FlutterValue::integer(static_cast<qint64>(durationMs))},
            {"positionMs", FlutterValue::integer(static_cast<qint64>(positionMs))},
            {"volume", FlutterValue::float64(static_cast<double>(m_volume))},
            {"loop", FlutterValue::boolean(m_loop)},
            {"sampleRate", FlutterValue::integer(m_sampleRate)},
            {"channels", FlutterValue::integer(m_channels)},
            {"sampleFormat", FlutterValue::string(m_sampleFormat)},
            {"hasMedia", FlutterValue::boolean(m_hasSource)},
            {"error", FlutterValue::string(m_error)},
            {"bands",
             FlutterValue::float64List([this] {
                 QVector<double> out;
                 const auto& bands = m_analyzer.bands();
                 out.reserve(static_cast<int>(bands.size()));
                 for (float v : bands) out.append(static_cast<double>(v));
                 return out;
             }())},
            {"level", FlutterValue::float64(m_analyzer.level())},
            {"bass", FlutterValue::float64(m_analyzer.bass())},
            {"audioBuffers", FlutterValue::integer(m_buffersReceived)},
            {"decodedFrames", FlutterValue::integer(m_decodedFrames)},
        });
    }

private:
    QString stateString() const {
        if (!m_error.isEmpty()) return QStringLiteral("error");
        if (!m_hasSource) return QStringLiteral("stopped");
        const QMediaPlayer::PlaybackState playback =
            m_player ? m_player->playbackState() : QMediaPlayer::StoppedState;
        if (playback == QMediaPlayer::PlayingState) return QStringLiteral("playing");
        if (playback == QMediaPlayer::PausedState) return QStringLiteral("paused");
        if (m_player) {
            const QMediaPlayer::MediaStatus status = m_player->mediaStatus();
            if (status == QMediaPlayer::EndOfMedia) return QStringLiteral("ended");
            if (status == QMediaPlayer::InvalidMedia) return QStringLiteral("error");
        }
        if (m_loading) return QStringLiteral("loading");
        return QStringLiteral("ready");
    }

    void readMeta() {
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

    void onMediaStatus(QMediaPlayer::MediaStatus status) {
        switch (status) {
            case QMediaPlayer::LoadingMedia:
                m_loading = true;
                break;
            case QMediaPlayer::LoadedMedia:
            case QMediaPlayer::BufferedMedia:
                m_loading = false;
                readMeta();
                if (m_player && m_player->duration() > 0) m_durationMs = m_player->duration();
                break;
            case QMediaPlayer::EndOfMedia:
                m_loading = false;
                if (m_loop) {
                    // Some backends report EndOfMedia even with loops enabled;
                    // restart from the beginning on the next event-loop turn.
                    QTimer::singleShot(0, this, [this] {
                        if (!m_player || !m_loop) return;
                        m_player->setPosition(0);
                        m_player->play();
                    });
                    return;
                }
                break;
            case QMediaPlayer::InvalidMedia:
                m_loading = false;
                if (m_error.isEmpty() && m_player) m_error = m_player->errorString();
                break;
            default:
                return;
        }
        pushState();
    }

    void onAudioBuffer(const QAudioBuffer& buffer) {
        const QAudioFormat format = buffer.format();
        const int frames = static_cast<int>(buffer.frameCount());
        if (!format.isValid() || frames <= 0) return;
        const int channels = std::max(1, format.channelCount());
        const int rate = format.sampleRate();
        if (rate <= 0) return;

        if (rate != m_analyzer.sampleRate()) {
            m_analyzer.reset(rate);
        }
        m_sampleRate = rate;
        m_channels = channels;

        switch (format.sampleFormat()) {
            case QAudioFormat::Float: {
                m_sampleFormat = QStringLiteral("float32");
                const float* data = buffer.constData<float>();
                if (data) m_analyzer.pushFloat(data, frames, channels);
                break;
            }
            case QAudioFormat::Int16: {
                m_sampleFormat = QStringLiteral("int16");
                const qint16* data = buffer.constData<qint16>();
                if (data) m_analyzer.pushInt16(data, frames, channels);
                break;
            }
            case QAudioFormat::Int32: {
                m_sampleFormat = QStringLiteral("int32");
                const qint32* data = buffer.constData<qint32>();
                if (!data) break;
                std::vector<float> scratch(static_cast<size_t>(frames) * channels);
                const float scale = 1.0f / 2147483648.0f;
                for (size_t i = 0; i < scratch.size(); ++i) {
                    scratch[i] = static_cast<float>(data[i]) * scale;
                }
                m_analyzer.pushFloat(scratch.data(), frames, channels);
                break;
            }
            case QAudioFormat::UInt8: {
                m_sampleFormat = QStringLiteral("uint8");
                const quint8* data = buffer.constData<quint8>();
                if (!data) break;
                std::vector<float> scratch(static_cast<size_t>(frames) * channels);
                for (size_t i = 0; i < scratch.size(); ++i) {
                    scratch[i] = (static_cast<float>(data[i]) - 128.0f) / 128.0f;
                }
                m_analyzer.pushFloat(scratch.data(), frames, channels);
                break;
            }
            default:
                m_sampleFormat = QStringLiteral("unknown");
                break;
        }
        ++m_buffersReceived;
        m_decodedFrames += static_cast<qint64>(frames);
    }

    void onTick() {
        if (!m_hasSource) return;
        m_analyzer.update();
        if (!m_engine || !m_engine->isRunning()) return;

        double positionMs = 0.0;
        double durationMs = static_cast<double>(m_durationMs);
        if (m_player) {
            positionMs = static_cast<double>(m_player->position());
            if (m_durationMs <= 0 && m_player->duration() > 0) {
                durationMs = static_cast<double>(m_player->duration());
            }
        }
        const FlutterValue args = makeMap({
            {"bands", floatList(m_analyzer.bands())},
            {"level", FlutterValue::float64(m_analyzer.level())},
            {"bass", FlutterValue::float64(m_analyzer.bass())},
            {"positionMs", FlutterValue::integer(static_cast<qint64>(positionMs))},
            {"durationMs", FlutterValue::integer(static_cast<qint64>(durationMs))},
            {"state", FlutterValue::string(stateString())},
            {"audioBuffers", FlutterValue::integer(m_buffersReceived)},
            {"sampleRate", FlutterValue::integer(m_sampleRate)},
            {"channels", FlutterValue::integer(m_channels)},
            {"sampleFormat", FlutterValue::string(m_sampleFormat)},
        });
        m_engine->sendPlatformMessage(kChannel, encodeMethodCall(kEventSpectrum, args));

    }

    void pushState() {
        if (!m_engine || !m_engine->isRunning()) return;
        m_engine->sendPlatformMessage(kChannel, encodeMethodCall(kEventState, stateValue()));
    }

    FlutterEngineManager* m_engine = nullptr;
    QMediaPlayer* m_player = nullptr;
    QAudioOutput* m_audioOutput = nullptr;
    QAudioBufferOutput* m_bufferOutput = nullptr;
    QTimer* m_tick = nullptr;

    SpectrumAnalyzer m_analyzer{44100};
    QString m_path;
    QString m_title;
    QString m_artist;
    QString m_album;
    QString m_error;
    QString m_sampleFormat;
    float m_volume = 0.8f;
    bool m_loop = false;
    bool m_hasSource = false;
    bool m_loading = false;
    qint64 m_durationMs = 0;
    qint64 m_buffersReceived = 0;
    qint64 m_decodedFrames = 0;
    int m_sampleRate = 0;
    int m_channels = 0;
};

// ----------------------------------------------------------------------------
// AudioPlugin: MethodChannel dispatch into AudioEngine.
// ----------------------------------------------------------------------------

AudioPlugin::AudioPlugin() = default;
AudioPlugin::~AudioPlugin() = default;

QString AudioPlugin::channel() const {
    return QString::fromLatin1(kChannel);
}

bool AudioPlugin::initialize(const PluginContext& context) {
    m_engine = context.engine;
    m_audio = std::make_unique<AudioEngine>(m_engine);
    logI(kPlatform) << "audio plugin ready (Qt Multimedia backend)";
    return true;
}

QByteArray AudioPlugin::handleMethodCall(const FlutterMethodCall& call) {
    if (!m_audio) {
        return FlutterMethodCodec::encodeError(QStringLiteral("NO_ENGINE"),
                                               QStringLiteral("Audio plugin is not initialized."));
    }
    const QString& method = call.method();
    if (method == QLatin1String("open")) return handleOpen(call);
    if (method == QLatin1String("play")) return handlePlay(call);
    if (method == QLatin1String("pause")) return handlePause(call);
    if (method == QLatin1String("stop")) return handleStop(call);
    if (method == QLatin1String("seek")) return handleSeek(call);
    if (method == QLatin1String("setVolume")) return handleSetVolume(call);
    if (method == QLatin1String("setLoop")) return handleSetLoop(call);
    if (method == QLatin1String("getState")) return handleGetState(call);
    if (method == QLatin1String("pickFile")) return handlePickFile(call);
    if (method == QLatin1String("release")) return handleRelease(call);

    logW(kPlatform) << "unknown method" << method << "on" << channel();
    return FlutterMethodCodec::encodeError(
        QStringLiteral("NO_SUCH_METHOD"),
        QStringLiteral("No implementation for method '%1'.").arg(method));
}

QByteArray AudioPlugin::handleOpen(const FlutterMethodCall& call) {
    const QString path = call.string(QStringLiteral("path"), QString());
    QString error;
    if (!m_audio->open(path, &error)) {
        return FlutterMethodCodec::encodeError(
            error.contains(QLatin1String("not found")) ? QStringLiteral("FILE_NOT_FOUND")
                                                      : QStringLiteral("OPEN_FAILED"),
            error);
    }
    return FlutterMethodCodec::encodeSuccess(makeMap({
        {"ok", FlutterValue::boolean(true)},
        {"path", FlutterValue::string(QFileInfo(path).absoluteFilePath())},
        {"title", FlutterValue::string(QFileInfo(path).completeBaseName())},
    }));
}

QByteArray AudioPlugin::handlePlay(const FlutterMethodCall& call) {
    (void)call;
    m_audio->play();
    return FlutterMethodCodec::encodeSuccess(makeMap({{"ok", FlutterValue::boolean(true)}}));
}

QByteArray AudioPlugin::handlePause(const FlutterMethodCall& call) {
    (void)call;
    m_audio->pause();
    return FlutterMethodCodec::encodeSuccess(makeMap({{"ok", FlutterValue::boolean(true)}}));
}

QByteArray AudioPlugin::handleStop(const FlutterMethodCall& call) {
    (void)call;
    m_audio->stop();
    return FlutterMethodCodec::encodeSuccess(makeMap({{"ok", FlutterValue::boolean(true)}}));
}

QByteArray AudioPlugin::handleSeek(const FlutterMethodCall& call) {
    const double raw = call.number(QStringLiteral("positionMs"), 0.0);
    if (!std::isfinite(raw)) {
        return FlutterMethodCodec::encodeError(QStringLiteral("INVALID_ARGS"),
                                               QStringLiteral("positionMs must be finite."));
    }
    m_audio->seek(static_cast<qint64>(std::llround(raw)));
    return FlutterMethodCodec::encodeSuccess(makeMap({
        {"ok", FlutterValue::boolean(true)},
        {"positionMs", FlutterValue::integer(static_cast<qint64>(std::llround(std::max(0.0, raw))))},
    }));
}

QByteArray AudioPlugin::handleSetVolume(const FlutterMethodCall& call) {
    const double raw = call.number(QStringLiteral("volume"), 0.8);
    if (!std::isfinite(raw)) {
        return FlutterMethodCodec::encodeError(QStringLiteral("INVALID_ARGS"),
                                               QStringLiteral("volume must be finite."));
    }
    const double volume = std::clamp(raw, 0.0, 1.0);
    m_audio->setVolume(volume);
    return FlutterMethodCodec::encodeSuccess(makeMap({
        {"ok", FlutterValue::boolean(true)},
        {"volume", FlutterValue::float64(volume)},
    }));
}

QByteArray AudioPlugin::handleSetLoop(const FlutterMethodCall& call) {
    const bool enabled = call.boolean(QStringLiteral("enabled"), false);
    m_audio->setLoop(enabled);
    return FlutterMethodCodec::encodeSuccess(makeMap({
        {"ok", FlutterValue::boolean(true)},
        {"loop", FlutterValue::boolean(enabled)},
    }));
}

QByteArray AudioPlugin::handleGetState(const FlutterMethodCall& call) {
    (void)call;
    return FlutterMethodCodec::encodeSuccess(m_audio->stateValue());
}

QByteArray AudioPlugin::handlePickFile(const FlutterMethodCall& call) {
    (void)call;
    const QString path = m_audio->pickFile();
    return FlutterMethodCodec::encodeSuccess(makeMap({
        {"path", FlutterValue::string(path)},
    }));
}

QByteArray AudioPlugin::handleRelease(const FlutterMethodCall& call) {
    (void)call;
    m_audio->releaseMedia();
    return FlutterMethodCodec::encodeSuccess(makeMap({{"ok", FlutterValue::boolean(true)}}));
}

void AudioPlugin::onEngineStopping() {
    if (m_audio) m_audio->stopTimers();
}

void AudioPlugin::shutdown() {
    if (m_audio) {
        m_audio->detachEngine();
        m_audio.reset();
    }
    m_engine = nullptr;
}
