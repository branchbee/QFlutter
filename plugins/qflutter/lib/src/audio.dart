import 'dart:async';
import 'dart:typed_data';

import 'package:flutter/services.dart';

import 'core.dart';

/// Playback state vocabulary shared by audio and video.
enum MediaState {
  error('error'),
  stopped('stopped'),
  playing('playing'),
  paused('paused'),
  ended('ended'),
  loading('loading'),
  ready('ready');

  const MediaState(this.wire);
  final String wire;

  static MediaState fromWire(Object? value) {
    final name = qStr(value);
    return MediaState.values.firstWhere(
      (s) => s.wire == name,
      orElse: () => MediaState.stopped,
    );
  }
}

List<double> _bands(Object? value) {
  if (value is Float64List) return value;
  if (value is List) return value.map((e) => qNum(e)).toList(growable: false);
  return const <double>[];
}

/// Full audio player state pushed by the host (`onState`) or read via getState.
class AudioState {
  const AudioState({
    required this.state,
    this.title = '',
    this.artist = '',
    this.album = '',
    this.path = '',
    this.durationMs = 0,
    this.positionMs = 0,
    this.volume = 0,
    this.loop = false,
    this.sampleRate = 0,
    this.channels = 0,
    this.sampleFormat = '',
    this.hasMedia = false,
    this.error = '',
    this.bands = const <double>[],
    this.level = 0,
    this.bass = 0,
    this.audioBuffers = 0,
    this.decodedFrames = 0,
  });

  factory AudioState.fromMap(Map<Object?, Object?> map) => AudioState(
        state: MediaState.fromWire(map['state']),
        title: qStr(map['title']),
        artist: qStr(map['artist']),
        album: qStr(map['album']),
        path: qStr(map['path']),
        durationMs: qInt(map['durationMs']),
        positionMs: qInt(map['positionMs']),
        volume: qNum(map['volume']),
        loop: qBool(map['loop']),
        sampleRate: qInt(map['sampleRate']),
        channels: qInt(map['channels']),
        sampleFormat: qStr(map['sampleFormat']),
        hasMedia: qBool(map['hasMedia']),
        error: qStr(map['error']),
        bands: _bands(map['bands']),
        level: qNum(map['level']),
        bass: qNum(map['bass']),
        audioBuffers: qInt(map['audioBuffers']),
        decodedFrames: qInt(map['decodedFrames']),
      );

  final MediaState state;
  final String title;
  final String artist;
  final String album;
  final String path;
  final int durationMs;
  final int positionMs;
  final double volume;
  final bool loop;
  final int sampleRate;
  final int channels;
  final String sampleFormat;
  final bool hasMedia;
  final String error;
  final List<double> bands;
  final double level;
  final double bass;
  final int audioBuffers;
  final int decodedFrames;
}

/// Lightweight spectrum sample pushed every ~33 ms while a source is open.
class AudioSpectrum {
  const AudioSpectrum({
    required this.bands,
    required this.level,
    required this.bass,
    required this.positionMs,
    required this.durationMs,
    required this.state,
    this.audioBuffers = 0,
    this.sampleRate = 0,
    this.channels = 0,
    this.sampleFormat = '',
  });

  factory AudioSpectrum.fromMap(Map<Object?, Object?> map) => AudioSpectrum(
        bands: _bands(map['bands']),
        level: qNum(map['level']),
        bass: qNum(map['bass']),
        positionMs: qInt(map['positionMs']),
        durationMs: qInt(map['durationMs']),
        state: MediaState.fromWire(map['state']),
        audioBuffers: qInt(map['audioBuffers']),
        sampleRate: qInt(map['sampleRate']),
        channels: qInt(map['channels']),
        sampleFormat: qStr(map['sampleFormat']),
      );

  final List<double> bands;
  final double level;
  final double bass;
  final int positionMs;
  final int durationMs;
  final MediaState state;
  final int audioBuffers;
  final int sampleRate;
  final int channels;
  final String sampleFormat;
}

/// Result of opening an audio file.
class AudioOpenResult {
  const AudioOpenResult({required this.path, required this.title});
  final String path;
  final String title;
}

/// Audio playback + spectrum analysis (`qflutter/audio`).
///
/// The host pushes `onState` and `onSpectrum` method calls back on the same
/// channel; [onState] and [onSpectrum] expose them as broadcast streams.
class AudioApi {
  AudioApi() {
    _channel.setMethodCallHandler(_handleHostCall);
  }

  static const MethodChannel _channel = MethodChannel('qflutter/audio');

  final StreamController<AudioState> _stateController =
      StreamController<AudioState>.broadcast();
  final StreamController<AudioSpectrum> _spectrumController =
      StreamController<AudioSpectrum>.broadcast();

  AudioState? _lastState;

  /// Player state changes pushed by the host.
  Stream<AudioState> get onState => _stateController.stream;

  /// Spectrum samples pushed by the host (~30 Hz while playing).
  Stream<AudioSpectrum> get onSpectrum => _spectrumController.stream;

  /// The most recent state received, if any.
  AudioState? get lastState => _lastState;

  Future<void> _handleHostCall(MethodCall call) async {
    final args = call.arguments;
    if (args is! Map) return;
    switch (call.method) {
      case 'onState':
        final state = AudioState.fromMap(args);
        _lastState = state;
        _stateController.add(state);
        break;
      case 'onSpectrum':
        _spectrumController.add(AudioSpectrum.fromMap(args));
        break;
    }
  }

  /// Opens [path] for playback; returns the resolved path and title.
  Future<AudioOpenResult> open(String path) async {
    final result = await qInvoke<Map<Object?, Object?>>(_channel, 'open', {'path': path});
    return AudioOpenResult(path: qStr(result['path']), title: qStr(result['title']));
  }

  Future<void> play() => qInvokeVoid(_channel, 'play');
  Future<void> pause() => qInvokeVoid(_channel, 'pause');
  Future<void> stop() => qInvokeVoid(_channel, 'stop');

  /// Seeks to [positionMs]; returns the applied position.
  Future<int> seek(num positionMs) async {
    final result = await qInvoke<Map<Object?, Object?>>(
      _channel,
      'seek',
      {'positionMs': positionMs.toDouble()},
    );
    return qInt(result['positionMs']);
  }

  /// Sets volume (0..1); returns the applied volume.
  Future<double> setVolume(num volume) async {
    final result = await qInvoke<Map<Object?, Object?>>(
      _channel,
      'setVolume',
      {'volume': volume.toDouble()},
    );
    return qNum(result['volume']);
  }

  /// Enables/disables looping; returns the applied flag.
  Future<bool> setLoop(bool enabled) async {
    final result = await qInvoke<Map<Object?, Object?>>(
      _channel,
      'setLoop',
      {'enabled': enabled},
    );
    return qBool(result['loop'], enabled);
  }

  /// Reads the full current player state.
  Future<AudioState> getState() async {
    final result = await qInvoke<Map<Object?, Object?>>(_channel, 'getState');
    return AudioState.fromMap(result);
  }

  /// Opens a native file picker; returns the chosen path ('' if cancelled).
  Future<String> pickFile() async {
    final result = await qInvoke<Map<Object?, Object?>>(_channel, 'pickFile');
    return qStr(result['path']);
  }

  /// Releases the player and native resources.
  Future<void> release() => qInvokeVoid(_channel, 'release');
}