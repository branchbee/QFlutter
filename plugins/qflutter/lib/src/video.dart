import 'dart:async';

import 'package:flutter/services.dart';

import 'audio.dart' show MediaState;
import 'core.dart';

/// Full video session state pushed by the host (`onVideoState`) or via getInfo.
class VideoState {
  const VideoState({
    this.state = MediaState.stopped,
    this.videoId = 0,
    this.title = '',
    this.artist = '',
    this.album = '',
    this.path = '',
    this.durationMs = 0,
    this.positionMs = 0,
    this.volume = 0.8,
    this.loop = false,
    this.muted = false,
    this.rate = 1,
    this.hasVideo = false,
    this.hasFrame = false,
    this.videoWidth = 0,
    this.videoHeight = 0,
    this.rotation = 0,
    this.streamFrameRate = 0,
    this.pixelFormat = '',
    this.backend = '',
    this.framesDelivered = 0,
    this.framesPublished = 0,
    this.framesSkippedDuplicate = 0,
    this.framesDropped = 0,
    this.framesUploaded = 0,
    this.glReady = false,
    this.convertMicrosAvg = 0,
    this.convertMicrosMax = 0,
    this.error = '',
    this.mode = '',
    this.textureId = 0,
    this.textureWidth = 0,
    this.textureHeight = 0,
    this.textureFramesSubmitted = 0,
    this.convertFailures = 0,
  });

  factory VideoState.fromMap(Map<Object?, Object?> map) => VideoState(
        state: MediaState.fromWire(map['state']),
        videoId: qInt(map['videoId']),
        title: qStr(map['title']),
        artist: qStr(map['artist']),
        album: qStr(map['album']),
        path: qStr(map['path']),
        durationMs: qInt(map['durationMs']),
        positionMs: qInt(map['positionMs']),
        volume: qNum(map['volume'], 0.8).clamp(0.0, 1.0),
        loop: qBool(map['loop']),
        muted: qBool(map['muted']),
        rate: qNum(map['rate'], 1).clamp(0.25, 4.0),
        hasVideo: qBool(map['hasVideo']),
        hasFrame: qBool(map['hasFrame']),
        videoWidth: qInt(map['videoWidth']),
        videoHeight: qInt(map['videoHeight']),
        rotation: qInt(map['rotation']),
        streamFrameRate: qNum(map['streamFrameRate']),
        pixelFormat: qStr(map['pixelFormat']),
        backend: qStr(map['backend']),
        framesDelivered: qInt(map['framesDelivered']),
        framesPublished: qInt(map['framesPublished']),
        framesSkippedDuplicate: qInt(map['framesSkippedDuplicate']),
        framesDropped: qInt(map['framesDropped']),
        framesUploaded: qInt(map['framesUploaded']),
        glReady: qBool(map['glReady']),
        convertMicrosAvg: qInt(map['convertMicrosAvg']),
        convertMicrosMax: qInt(map['convertMicrosMax']),
        error: qStr(map['error']),
        mode: qStr(map['mode']),
        textureId: qInt(map['textureId']),
        textureWidth: qInt(map['textureWidth']),
        textureHeight: qInt(map['textureHeight']),
        textureFramesSubmitted: qInt(map['textureFramesSubmitted']),
        convertFailures: qInt(map['convertFailures']),
      );

  final MediaState state;
  final int videoId;
  final String title;
  final String artist;
  final String album;
  final String path;
  final int durationMs;
  final int positionMs;
  final double volume;
  final bool loop;
  final bool muted;
  final double rate;
  final bool hasVideo;
  final bool hasFrame;
  final int videoWidth;
  final int videoHeight;
  final int rotation;
  final double streamFrameRate;
  final String pixelFormat;
  final String backend;
  final int framesDelivered;
  final int framesPublished;
  final int framesSkippedDuplicate;
  final int framesDropped;
  final int framesUploaded;
  final bool glReady;
  final int convertMicrosAvg;
  final int convertMicrosMax;
  final String error;
  final String mode;
  final int textureId;
  final int textureWidth;
  final int textureHeight;
  final int textureFramesSubmitted;
  final int convertFailures;

  bool get isPlaying => state == MediaState.playing;
  bool get isPaused => state == MediaState.paused;
  bool get isEnded => state == MediaState.ended;
  bool get hasSource => path.isNotEmpty;

  /// Layout aspect ratio of the displayed picture: the host converter emits
  /// raw pixels and reports [rotation] in metadata, so 90/270 degree videos
  /// swap width and height in the layout.
  double get displayAspectRatio {
    if (videoWidth <= 0 || videoHeight <= 0) return 16 / 9;
    final bool swap = rotation == 90 || rotation == 270;
    return swap ? videoHeight / videoWidth : videoWidth / videoHeight;
  }

  VideoState copyWith({
    MediaState? state,
    int? videoId,
    String? title,
    String? artist,
    String? album,
    String? path,
    int? durationMs,
    int? positionMs,
    double? volume,
    bool? loop,
    bool? muted,
    double? rate,
    bool? hasVideo,
    bool? hasFrame,
    int? videoWidth,
    int? videoHeight,
    int? rotation,
    double? streamFrameRate,
    String? pixelFormat,
    String? backend,
    int? framesDelivered,
    int? framesPublished,
    int? framesSkippedDuplicate,
    int? framesDropped,
    int? framesUploaded,
    bool? glReady,
    int? convertMicrosAvg,
    int? convertMicrosMax,
    String? error,
    String? mode,
    int? textureId,
    int? textureWidth,
    int? textureHeight,
    int? textureFramesSubmitted,
    int? convertFailures,
  }) {
    return VideoState(
      state: state ?? this.state,
      videoId: videoId ?? this.videoId,
      title: title ?? this.title,
      artist: artist ?? this.artist,
      album: album ?? this.album,
      path: path ?? this.path,
      durationMs: durationMs ?? this.durationMs,
      positionMs: positionMs ?? this.positionMs,
      volume: (volume ?? this.volume).clamp(0.0, 1.0),
      loop: loop ?? this.loop,
      muted: muted ?? this.muted,
      rate: (rate ?? this.rate).clamp(0.25, 4.0),
      hasVideo: hasVideo ?? this.hasVideo,
      hasFrame: hasFrame ?? this.hasFrame,
      videoWidth: videoWidth ?? this.videoWidth,
      videoHeight: videoHeight ?? this.videoHeight,
      rotation: rotation ?? this.rotation,
      streamFrameRate: streamFrameRate ?? this.streamFrameRate,
      pixelFormat: pixelFormat ?? this.pixelFormat,
      backend: backend ?? this.backend,
      framesDelivered: framesDelivered ?? this.framesDelivered,
      framesPublished: framesPublished ?? this.framesPublished,
      framesSkippedDuplicate: framesSkippedDuplicate ?? this.framesSkippedDuplicate,
      framesDropped: framesDropped ?? this.framesDropped,
      framesUploaded: framesUploaded ?? this.framesUploaded,
      glReady: glReady ?? this.glReady,
      convertMicrosAvg: convertMicrosAvg ?? this.convertMicrosAvg,
      convertMicrosMax: convertMicrosMax ?? this.convertMicrosMax,
      error: error ?? this.error,
      mode: mode ?? this.mode,
      textureId: textureId ?? this.textureId,
      textureWidth: textureWidth ?? this.textureWidth,
      textureHeight: textureHeight ?? this.textureHeight,
      textureFramesSubmitted: textureFramesSubmitted ?? this.textureFramesSubmitted,
      convertFailures: convertFailures ?? this.convertFailures,
    );
  }
}

/// Result of creating a video session.
class VideoCreated {
  const VideoCreated({
    required this.videoId,
    required this.textureId,
    required this.mode,
    required this.width,
    required this.height,
  });

  final int videoId;
  final int textureId;
  final String mode;
  final int width;
  final int height;
}

/// Result of opening a video file.
class VideoOpenResult {
  const VideoOpenResult({required this.path, required this.title});
  final String path;
  final String title;
}

/// Video playback rendered into an external texture (`qflutter/video`).
///
/// The host pushes `onVideoState` method calls back on the same channel;
/// [onVideoState] exposes them as a broadcast stream.
class VideoApi {
  VideoApi() {
    _channel.setMethodCallHandler(_handleHostCall);
  }

  static const MethodChannel _channel = MethodChannel('qflutter/video');

  final StreamController<VideoState> _stateController =
      StreamController<VideoState>.broadcast();

  final Map<int, VideoState> _lastStates = <int, VideoState>{};

  /// Video session state changes pushed by the host.
  Stream<VideoState> get onVideoState => _stateController.stream;

  /// The most recent state received for [videoId], if any.
  VideoState? lastState(int videoId) => _lastStates[videoId];

  Future<void> _handleHostCall(MethodCall call) async {
    if (call.method != 'onVideoState') return;
    final args = call.arguments;
    if (args is! Map) return;
    final state = VideoState.fromMap(args);
    _lastStates[state.videoId] = state;
    _stateController.add(state);
  }

  /// Creates a video session (texture mode); returns ids and dimensions.
  Future<VideoCreated> createVideo({
    String mode = 'texture',
    num? width,
    num? height,
    num? volume,
    num? rate,
    bool loop = false,
    bool muted = false,
  }) async {
    final result = await qInvoke<Map<Object?, Object?>>(
      _channel,
      'createVideo',
      <String, Object?>{
        'mode': mode,
        if (width != null) 'width': width.toDouble(),
        if (height != null) 'height': height.toDouble(),
        if (volume != null) 'volume': volume.toDouble(),
        if (rate != null) 'rate': rate.toDouble(),
        'loop': loop,
        'muted': muted,
      },
    );
    return VideoCreated(
      videoId: qInt(result['videoId']),
      textureId: qInt(result['textureId']),
      mode: qStr(result['mode'], 'texture'),
      width: qInt(result['width']),
      height: qInt(result['height']),
    );
  }

  /// Destroys a video session (idempotent on the host).
  Future<void> destroyVideo(int videoId) {
    _lastStates.remove(videoId);
    return qInvokeVoid(_channel, 'destroyVideo', {'videoId': videoId.toDouble()});
  }

  /// Opens [path] in the session; returns the resolved path and title.
  Future<VideoOpenResult> open(int videoId, String path) async {
    final result = await qInvoke<Map<Object?, Object?>>(
      _channel,
      'open',
      {'videoId': videoId.toDouble(), 'path': path},
    );
    return VideoOpenResult(path: qStr(result['path']), title: qStr(result['title']));
  }

  Future<void> play(int videoId) =>
      qInvokeVoid(_channel, 'play', {'videoId': videoId.toDouble()});
  Future<void> pause(int videoId) =>
      qInvokeVoid(_channel, 'pause', {'videoId': videoId.toDouble()});
  Future<void> stop(int videoId) =>
      qInvokeVoid(_channel, 'stop', {'videoId': videoId.toDouble()});

  /// Seeks to [positionMs]; returns the applied position.
  Future<int> seek(int videoId, num positionMs) async {
    final result = await qInvoke<Map<Object?, Object?>>(
      _channel,
      'seek',
      {'videoId': videoId.toDouble(), 'positionMs': positionMs.toDouble()},
    );
    return qInt(result['positionMs']);
  }

  /// Sets volume (0..1); returns the applied volume.
  Future<double> setVolume(int videoId, num volume) async {
    final result = await qInvoke<Map<Object?, Object?>>(
      _channel,
      'setVolume',
      {'videoId': videoId.toDouble(), 'volume': volume.toDouble()},
    );
    return qNum(result['volume']);
  }

  /// Mutes/unmutes; returns the applied flag.
  Future<bool> setMuted(int videoId, bool muted) async {
    final result = await qInvoke<Map<Object?, Object?>>(
      _channel,
      'setMuted',
      {'videoId': videoId.toDouble(), 'muted': muted},
    );
    return qBool(result['muted'], muted);
  }

  /// Enables/disables looping; returns the applied flag.
  Future<bool> setLoop(int videoId, bool enabled) async {
    final result = await qInvoke<Map<Object?, Object?>>(
      _channel,
      'setLoop',
      {'videoId': videoId.toDouble(), 'enabled': enabled},
    );
    return qBool(result['loop'], enabled);
  }

  /// Sets playback rate; returns the applied rate.
  Future<double> setRate(int videoId, num rate) async {
    final result = await qInvoke<Map<Object?, Object?>>(
      _channel,
      'setRate',
      {'videoId': videoId.toDouble(), 'rate': rate.toDouble()},
    );
    return qNum(result['rate'], 1);
  }

  /// Reads the full current session info (state + texture details).
  Future<VideoState> getInfo(int videoId) async {
    final result = await qInvoke<Map<Object?, Object?>>(
      _channel,
      'getInfo',
      {'videoId': videoId.toDouble()},
    );
    return VideoState.fromMap(result);
  }

  /// Opens a native file picker; returns the chosen path ('' if cancelled).
  Future<String> pickFile() async {
    final result = await qInvoke<Map<Object?, Object?>>(_channel, 'pickFile');
    return qStr(result['path']);
  }
}