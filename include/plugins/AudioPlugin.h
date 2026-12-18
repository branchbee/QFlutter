#pragma once

#include "plugins/FlutterPlugin.h"

#include <memory>

class FlutterEngineManager;
class AudioEngine;

/// Host side of the "qflutter/audio" MethodChannel: Qt Multimedia playback
/// (QMediaPlayer + QAudioOutput) with a real-time spectrum tap.
///
/// QAudioBufferOutput hands us the decoded PCM buffers while the player keeps
/// playing through the default audio device; SpectrumAnalyzer (FFT + log band
/// mapping + attack/decay smoothing) turns them into |kBandCount| values that
/// are pushed to Dart as `onSpectrum` method calls at ~30 Hz.
///
/// Methods (Dart -> host):
///   open({path})            -> {ok, path, title, state}     load a local file
///   play()                  -> {ok}
///   pause()                 -> {ok}
///   stop()                  -> {ok}
///   seek({positionMs})      -> {ok, positionMs}
///   setVolume({volume})     -> {ok, volume}
///   setLoop({enabled})      -> {ok, loop}
///   getState()              -> state map (see onState below)
///   pickFile()              -> {path}                       native open dialog
///   release()               -> {ok}                         unload media, stop timers
///
/// Events (host -> Dart, same MethodChannel):
///   onState({state, title, artist, album, path, durationMs, positionMs,
///            volume, loop, sampleRate, channels, sampleFormat, hasMedia,
///            error, bands, audioBuffers, decodedFrames})
///   onSpectrum({bands: Float64List(kBandCount), level, bass, positionMs,
///               durationMs, state, audioBuffers})
///
/// States: stopped, loading, ready, playing, paused, ended, error.
class AudioPlugin final : public FlutterPlugin {
public:
    AudioPlugin();
    ~AudioPlugin() override;

    QString channel() const override;
    bool initialize(const PluginContext& context) override;
    QByteArray handleMethodCall(const FlutterMethodCall& call) override;
    void onEngineStopping() override;
    void shutdown() override;

    static constexpr int kBandCount = 64;

private:
    QByteArray handleOpen(const FlutterMethodCall& call);
    QByteArray handlePlay(const FlutterMethodCall& call);
    QByteArray handlePause(const FlutterMethodCall& call);
    QByteArray handleStop(const FlutterMethodCall& call);
    QByteArray handleSeek(const FlutterMethodCall& call);
    QByteArray handleSetVolume(const FlutterMethodCall& call);
    QByteArray handleSetLoop(const FlutterMethodCall& call);
    QByteArray handleGetState(const FlutterMethodCall& call);
    QByteArray handlePickFile(const FlutterMethodCall& call);
    QByteArray handleRelease(const FlutterMethodCall& call);

    FlutterEngineManager* m_engine = nullptr;
    std::unique_ptr<AudioEngine> m_audio;
};
