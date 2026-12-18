import 'package:flutter/services.dart';
import 'package:material_ui/material_ui.dart';

import 'audio_spectrum_page.dart' show formatAudioTime;

/// MethodChannel shared with the host `VideoPlugin` (`qflutter/video`).
const String kVideoChannel = 'qflutter/video';
const int kVideoDefaultWidth = 1280;
const int kVideoDefaultHeight = 720;

int _asInt(Object? value, [int fallback = 0]) {
  if (value is int) return value;
  if (value is num) return value.round();
  return fallback;
}

double _asDouble(Object? value, [double fallback = 0]) {
  if (value is num) return value.toDouble();
  return fallback;
}

bool _asBool(Object? value, [bool fallback = false]) =>
    value is bool ? value : fallback;

String _asString(Object? value, [String fallback = '']) =>
    value is String ? value : fallback;

Map<Object?, Object?> _asMap(Object? value) =>
    value is Map ? value.cast<Object?, Object?>() : <Object?, Object?>{};

/// Immutable snapshot of the host `onVideoState` / `getInfo` map.
class VideoState {
  const VideoState({
    this.state = 'stopped',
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
    this.rate = 1.0,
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
  });

  factory VideoState.initial() => const VideoState();

  factory VideoState.fromMap(Map<Object?, Object?> map) {
    return VideoState(
      state: _asString(map['state'], 'stopped'),
      videoId: _asInt(map['videoId']),
      title: _asString(map['title']),
      artist: _asString(map['artist']),
      album: _asString(map['album']),
      path: _asString(map['path']),
      durationMs: _asInt(map['durationMs']),
      positionMs: _asInt(map['positionMs']),
      volume: _asDouble(map['volume'], 0.8).clamp(0.0, 1.0),
      loop: _asBool(map['loop']),
      muted: _asBool(map['muted']),
      rate: _asDouble(map['rate'], 1.0).clamp(0.25, 4.0),
      hasVideo: _asBool(map['hasVideo']),
      hasFrame: _asBool(map['hasFrame']),
      videoWidth: _asInt(map['videoWidth']),
      videoHeight: _asInt(map['videoHeight']),
      rotation: _asInt(map['rotation']),
      streamFrameRate: _asDouble(map['streamFrameRate']),
      pixelFormat: _asString(map['pixelFormat']),
      backend: _asString(map['backend']),
      framesDelivered: _asInt(map['framesDelivered']),
      framesPublished: _asInt(map['framesPublished']),
      framesSkippedDuplicate: _asInt(map['framesSkippedDuplicate']),
      framesDropped: _asInt(map['framesDropped']),
      framesUploaded: _asInt(map['framesUploaded']),
      glReady: _asBool(map['glReady']),
      convertMicrosAvg: _asInt(map['convertMicrosAvg']),
      convertMicrosMax: _asInt(map['convertMicrosMax']),
      error: _asString(map['error']),
    );
  }

  final String state;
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

  bool get isPlaying => state == 'playing';
  bool get isPaused => state == 'paused';
  bool get isEnded => state == 'ended';
  bool get hasSource => path.isNotEmpty;

  /// Layout aspect ratio of the *displayed* picture: the host converter emits
  /// raw pixels and reports `rotation` in metadata, so a 90/270 degree video
  /// swaps width and height in the layout.
  double get displayAspectRatio {
    if (videoWidth <= 0 || videoHeight <= 0) return 16 / 9;
    final bool swap = rotation == 90 || rotation == 270;
    return swap ? videoHeight / videoWidth : videoWidth / videoHeight;
  }

  VideoState copyWith({
    String? state,
    int? videoId,
    String? title,
    String? path,
    int? positionMs,
    double? volume,
    bool? loop,
    bool? muted,
    double? rate,
    String? error,
  }) {
    return VideoState(
      state: state ?? this.state,
      videoId: videoId ?? this.videoId,
      title: title ?? this.title,
      artist: artist,
      album: album,
      path: path ?? this.path,
      durationMs: durationMs,
      positionMs: positionMs ?? this.positionMs,
      volume: volume ?? this.volume,
      loop: loop ?? this.loop,
      muted: muted ?? this.muted,
      rate: rate ?? this.rate,
      hasVideo: hasVideo,
      hasFrame: hasFrame,
      videoWidth: videoWidth,
      videoHeight: videoHeight,
      rotation: rotation,
      streamFrameRate: streamFrameRate,
      pixelFormat: pixelFormat,
      backend: backend,
      framesDelivered: framesDelivered,
      framesPublished: framesPublished,
      framesSkippedDuplicate: framesSkippedDuplicate,
      framesDropped: framesDropped,
      framesUploaded: framesUploaded,
      glReady: glReady,
      convertMicrosAvg: convertMicrosAvg,
      convertMicrosMax: convertMicrosMax,
      error: error ?? this.error,
    );
  }
}

class VideoCreateResult {
  const VideoCreateResult({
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

/// Routes `qflutter/video` host events to every live controller so multiple
/// windows (each with its own [VideoController]) can coexist on one engine.
class _VideoEventBus {
  static final MethodChannel _channel = const MethodChannel(kVideoChannel);
  static final Set<VideoController> _controllers = <VideoController>{};
  static bool _installed = false;

  static void register(VideoController controller) {
    _controllers.add(controller);
    if (_installed) return;
    _installed = true;
    _channel.setMethodCallHandler((MethodCall call) async {
      if (call.method != 'onVideoState') return null;
      final Map<Object?, Object?> map = _asMap(call.arguments);
      for (final VideoController controller in _controllers.toList()) {
        controller._handleVideoState(map);
      }
      return null;
    });
  }

  static void unregister(VideoController controller) {
    _controllers.remove(controller);
  }
}

/// Dart facade over the `qflutter/video` MethodChannel.
///
/// Owns one host session: [create] registers the external texture,
/// [open]/[play]/[pause]/[stop]/[seekToMs]/[setVolume]/[setMuted]/[setLoop]/
/// [setRate] drive the host player, and [dispose] sends `destroyVideo`.
class VideoController extends ChangeNotifier {
  VideoController({this.viewId}) {
    _VideoEventBus.register(this);
  }

  final int? viewId;
  final MethodChannel _channel = const MethodChannel(kVideoChannel);

  VideoState _state = VideoState.initial();
  int? _videoId;
  int? _textureId;
  bool _disposed = false;

  VideoState get state => _state;
  int? get videoId => _videoId;
  int? get textureId => _textureId;

  void _notify() {
    if (!_disposed) notifyListeners();
  }

  void _handleVideoState(Map<Object?, Object?> map) {
    final int id = _asInt(map['videoId'], -1);
    if (_videoId == null || id != _videoId) return;
    _state = VideoState.fromMap(map);
    _notify();
  }

  int _requireVideoId() {
    final int? id = _videoId;
    if (id == null) {
      throw PlatformException(
        code: 'NO_SESSION',
        message: 'Video session is not created yet.',
      );
    }
    return id;
  }

  Map<Object?, Object?> _mapFrom(Object? value) => _asMap(value);

  Future<VideoCreateResult> create({
    String mode = 'texture',
    int width = kVideoDefaultWidth,
    int height = kVideoDefaultHeight,
    bool loop = false,
    double volume = 0.8,
    bool muted = false,
    double rate = 1.0,
  }) async {
    final Map<Object?, Object?> res = _mapFrom(
      await _channel.invokeMethod<Object?>('createVideo', <String, Object?>{
        'mode': mode,
        'width': width,
        'height': height,
        'loop': loop,
        'volume': volume,
        'muted': muted,
        'rate': rate,
      }),
    );
    final int videoId = _asInt(res['videoId']);
    final int textureId = _asInt(res['textureId']);
    if (videoId <= 0 || textureId <= 0) {
      throw PlatformException(
        code: 'CREATE_FAILED',
        message: 'Video host returned an invalid session.',
      );
    }
    _videoId = videoId;
    _textureId = textureId;
    _state = _state.copyWith(
      videoId: videoId,
      volume: volume,
      loop: loop,
      muted: muted,
      rate: rate,
    );
    _notify();
    return VideoCreateResult(
      videoId: videoId,
      textureId: textureId,
      mode: _asString(res['mode'], mode),
      width: _asInt(res['width'], width),
      height: _asInt(res['height'], height),
    );
  }

  Future<String> open(String path) async {
    final int id = _requireVideoId();
    final Map<Object?, Object?> res = _mapFrom(
      await _channel.invokeMethod<Object?>('open', <String, Object?>{
        'videoId': id,
        'path': path,
      }),
    );
    final String resolved = _asString(res['path'], path);
    final String title = _asString(res['title'], _state.title);
    if (_state.path.isEmpty) {
      _state = _state.copyWith(path: resolved, title: title);
      _notify();
    }
    return resolved;
  }

  Future<void> play() async {
    final int id = _requireVideoId();
    await _channel.invokeMethod<Object?>('play', <String, Object?>{
      'videoId': id,
    });
  }

  Future<void> pause() async {
    final int id = _requireVideoId();
    await _channel.invokeMethod<Object?>('pause', <String, Object?>{
      'videoId': id,
    });
  }

  Future<void> stop() async {
    final int id = _requireVideoId();
    await _channel.invokeMethod<Object?>('stop', <String, Object?>{
      'videoId': id,
    });
  }

  Future<int> seekToMs(int positionMs) async {
    final int id = _requireVideoId();
    final Map<Object?, Object?> res = _mapFrom(
      await _channel.invokeMethod<Object?>('seek', <String, Object?>{
        'videoId': id,
        'positionMs': positionMs,
      }),
    );
    final int applied = _asInt(res['positionMs'], positionMs);
    _state = _state.copyWith(positionMs: applied);
    _notify();
    return applied;
  }

  Future<double> setVolume(double volume) async {
    final int id = _requireVideoId();
    final Map<Object?, Object?> res = _mapFrom(
      await _channel.invokeMethod<Object?>('setVolume', <String, Object?>{
        'videoId': id,
        'volume': volume,
      }),
    );
    final double applied = _asDouble(res['volume'], volume).clamp(0.0, 1.0);
    _state = _state.copyWith(volume: applied);
    _notify();
    return applied;
  }

  Future<bool> setMuted(bool muted) async {
    final int id = _requireVideoId();
    final Map<Object?, Object?> res = _mapFrom(
      await _channel.invokeMethod<Object?>('setMuted', <String, Object?>{
        'videoId': id,
        'muted': muted,
      }),
    );
    final bool applied = _asBool(res['muted'], muted);
    _state = _state.copyWith(muted: applied);
    _notify();
    return applied;
  }

  Future<bool> setLoop(bool enabled) async {
    final int id = _requireVideoId();
    final Map<Object?, Object?> res = _mapFrom(
      await _channel.invokeMethod<Object?>('setLoop', <String, Object?>{
        'videoId': id,
        'enabled': enabled,
      }),
    );
    final bool applied = _asBool(res['loop'], enabled);
    _state = _state.copyWith(loop: applied);
    _notify();
    return applied;
  }

  Future<double> setRate(double rate) async {
    final int id = _requireVideoId();
    final Map<Object?, Object?> res = _mapFrom(
      await _channel.invokeMethod<Object?>('setRate', <String, Object?>{
        'videoId': id,
        'rate': rate,
      }),
    );
    final double applied = _asDouble(res['rate'], rate).clamp(0.25, 4.0);
    _state = _state.copyWith(rate: applied);
    _notify();
    return applied;
  }

  Future<String> pickFile() async {
    final Map<Object?, Object?> res = _mapFrom(
      await _channel.invokeMethod<Object?>('pickFile'),
    );
    return _asString(res['path']);
  }

  Future<VideoState> refreshInfo() async {
    final int id = _requireVideoId();
    final Map<Object?, Object?> res = _mapFrom(
      await _channel.invokeMethod<Object?>('getInfo', <String, Object?>{
        'videoId': id,
      }),
    );
    final VideoState next = VideoState.fromMap(res);
    if (next.videoId == id) {
      _state = next;
      _notify();
    }
    return _state;
  }

  @override
  void dispose() {
    if (_disposed) return;
    _disposed = true;
    _VideoEventBus.unregister(this);
    final int? id = _videoId;
    if (id != null) {
      _channel
          .invokeMethod<Object?>('destroyVideo', <String, Object?>{
            'videoId': id,
          })
          .then<void>((_) {}, onError: (Object _) {});
    }
    super.dispose();
  }
}

const Color _kVideoBg = Color(0xFF050617);
const Color _kVideoSurface = Color(0xFF0F1128);
const Color _kVideoSurfaceHigh = Color(0xFF171A3A);
const Color _kVideoLine = Color(0xFF262A52);
const Color _kVideoCyan = Color(0xFF22D3EE);
const Color _kVideoViolet = Color(0xFFA855F7);
const Color _kVideoPink = Color(0xFFF472B6);
const Color _kVideoDanger = Color(0xFFFB7185);
const Color _kVideoText = Color(0xFFF8FAFC);
const Color _kVideoMuted = Color(0xFF94A3B8);

/// Minimal texture-mode video player page for the M1 milestone.
///
/// Displays the host texture through `Texture(textureId: ...)` with a dark
/// player chrome (progress, play/pause, restart, loop, mute, rate, volume)
/// and a stream telemetry card. Opens local files via the native dialog.
class VideoPlayerPage extends StatefulWidget {
  const VideoPlayerPage({super.key, required this.viewId, this.controller});

  final int viewId;
  final VideoController? controller;

  @override
  State<VideoPlayerPage> createState() => _VideoPlayerPageState();
}

class _VideoPlayerPageState extends State<VideoPlayerPage> {
  late VideoController _controller;
  String? _actionError;
  double? _dragPositionMs;
  double? _dragVolume;

  static const List<double> _rates = <double>[0.5, 1.0, 1.5, 2.0];

  @override
  void initState() {
    super.initState();
    _controller = widget.controller ?? VideoController();
    _controller.addListener(_onControllerChanged);
    _bootstrap();
  }

  Future<void> _bootstrap() async {
    if (_controller.videoId != null) return;
    await _run(() => _controller.create());
  }

  void _onControllerChanged() {
    if (mounted) setState(() {});
  }

  @override
  void dispose() {
    _controller.removeListener(_onControllerChanged);
    // The page owns the session lifetime: closing the window/view sends
    // destroyVideo so the host releases the player and the external texture.
    _controller.dispose();
    super.dispose();
  }

  String _describeError(Object error) {
    if (error is PlatformException) {
      final String? message = error.message;
      if (message != null && message.isNotEmpty) return message;
      return error.code;
    }
    return error.toString();
  }

  Future<void> _run(Future<void> Function() action) async {
    try {
      await action();
      if (!mounted) return;
      if (_actionError != null) setState(() => _actionError = null);
    } catch (error) {
      if (!mounted) return;
      setState(() => _actionError = _describeError(error));
    }
  }

  Future<void> _pickVideo() async {
    await _run(() async {
      final String path = await _controller.pickFile();
      if (path.isEmpty) return;
      await _controller.open(path);
      await _controller.play();
    });
  }

  Future<void> _togglePlayPause() async {
    final VideoState current = _controller.state;
    await _run(() async {
      if (current.isPlaying) {
        await _controller.pause();
        return;
      }
      if (current.isEnded) {
        await _controller.seekToMs(0);
      }
      await _controller.play();
    });
  }

  Future<void> _restart() async {
    await _run(() async {
      await _controller.seekToMs(0);
      await _controller.play();
    });
  }

  Future<void> _toggleLoop() async {
    await _run(() => _controller.setLoop(!_controller.state.loop));
  }

  Future<void> _toggleMute() async {
    await _run(() => _controller.setMuted(!_controller.state.muted));
  }

  Future<void> _cycleRate() async {
    final double current = _controller.state.rate;
    double next = _rates.first;
    for (int i = 0; i < _rates.length; ++i) {
      if ((_rates[i] - current).abs() < 0.01) {
        next = _rates[(i + 1) % _rates.length];
        break;
      }
    }
    await _run(() => _controller.setRate(next));
  }

  int get _displayPositionMs {
    if (_dragPositionMs != null) return _dragPositionMs!.round();
    return _controller.state.positionMs;
  }

  @override
  Widget build(BuildContext context) {
    final VideoState state = _controller.state;
    // A fresh host error supersedes a stale local action error.
    final String? error = state.error.isNotEmpty ? state.error : _actionError;
    return MaterialApp(
      title: 'QFlutter Video Player',
      debugShowCheckedModeBanner: false,
      theme: ThemeData(
        brightness: Brightness.dark,
        useMaterial3: true,
        scaffoldBackgroundColor: _kVideoBg,
        colorScheme: const ColorScheme.dark(
          primary: _kVideoCyan,
          secondary: _kVideoPink,
          surface: _kVideoSurface,
          error: _kVideoDanger,
        ),
        fontFamily: 'Microsoft YaHei',
        fontFamilyFallback: const <String>['Segoe UI', 'Segoe UI Symbol'],
      ),
      home: Scaffold(
        backgroundColor: _kVideoBg,
        body: SafeArea(
          child: Padding(
            padding: const EdgeInsets.fromLTRB(20, 16, 20, 18),
            child: Column(
              crossAxisAlignment: CrossAxisAlignment.stretch,
              children: <Widget>[
                _buildHeader(state),
                const SizedBox(height: 14),
                Expanded(
                  child: Row(
                    crossAxisAlignment: CrossAxisAlignment.stretch,
                    children: <Widget>[
                      Expanded(
                        child: Column(
                          children: <Widget>[
                            Expanded(child: _buildStage(state, error)),
                            const SizedBox(height: 12),
                            _buildControls(state),
                          ],
                        ),
                      ),
                      const SizedBox(width: 16),
                      SizedBox(width: 300, child: _buildInfoCard(state, error)),
                    ],
                  ),
                ),
              ],
            ),
          ),
        ),
      ),
    );
  }

  Widget _buildHeader(VideoState state) {
    return Row(
      children: <Widget>[
        Container(
          width: 38,
          height: 38,
          decoration: BoxDecoration(
            borderRadius: BorderRadius.circular(12),
            gradient: const LinearGradient(
              colors: <Color>[_kVideoCyan, _kVideoViolet, _kVideoPink],
              begin: Alignment.topLeft,
              end: Alignment.bottomRight,
            ),
          ),
          child: const Icon(Icons.smart_display_rounded, size: 21, color: Color(0xFF0B1020)),
        ),
        const SizedBox(width: 12),
        const Column(
          crossAxisAlignment: CrossAxisAlignment.start,
          mainAxisSize: MainAxisSize.min,
          children: <Widget>[
            Text(
              '视频播放器',
              style: TextStyle(color: _kVideoText, fontSize: 18, fontWeight: FontWeight.w700),
            ),
            SizedBox(height: 2),
            Text(
              'VIDEO PLAYER · FLUTTER × QT MULTIMEDIA · TEXTURE PIPELINE',
              style: TextStyle(color: _kVideoMuted, fontSize: 10.5, letterSpacing: 1.1),
            ),
          ],
        ),
        const Spacer(),
        _StatePill(state: state.state),
        const SizedBox(width: 10),
        _HeaderButton(
          key: const ValueKey<String>('open-video'),
          icon: Icons.folder_open_rounded,
          label: '打开视频…',
          onPressed: _pickVideo,
        ),
      ],
    );
  }

  Widget _buildStage(VideoState state, String? error) {
    final int? textureId = _controller.textureId;
    final bool showTexture = textureId != null && state.hasFrame;
    return Container(
      decoration: BoxDecoration(
        borderRadius: BorderRadius.circular(16),
        color: const Color(0xFF02030C),
        border: Border.all(color: _kVideoLine),
        boxShadow: const <BoxShadow>[
          BoxShadow(color: Color(0x5522D3EE), blurRadius: 26, offset: Offset(0, 8)),
        ],
      ),
      clipBehavior: Clip.antiAlias,
      child: GestureDetector(
        behavior: HitTestBehavior.opaque,
        onTap: _togglePlayPause,
        child: Center(
          child: showTexture
              ? AspectRatio(
                  key: const ValueKey<String>('video-aspect'),
                  aspectRatio: state.displayAspectRatio,
                  child: ClipRRect(
                    borderRadius: BorderRadius.circular(8),
                    child: RotatedBox(
                      quarterTurns: (state.rotation ~/ 90) % 4,
                      child: Texture(
                        key: const ValueKey<String>('video-texture'),
                        textureId: textureId,
                        filterQuality: FilterQuality.low,
                      ),
                    ),
                  ),
                )
              : _buildPlaceholder(state, error),
        ),
      ),
    );
  }

  Widget _buildPlaceholder(VideoState state, String? error) {
    final String hint;
    if (error != null && error.isNotEmpty) {
      hint = '无法播放，请检查文件或重试';
    } else if (state.hasSource) {
      hint = state.state == 'loading' ? '正在加载媒体…' : '等待首帧…';
    } else {
      hint = '打开视频开始播放';
    }
    return Column(
      key: const ValueKey<String>('video-placeholder'),
      mainAxisSize: MainAxisSize.min,
      children: <Widget>[
        Container(
          width: 84,
          height: 84,
          decoration: BoxDecoration(
            shape: BoxShape.circle,
            color: _kVideoSurface,
            border: Border.all(color: _kVideoLine),
          ),
          child: const Icon(Icons.movie_outlined, size: 38, color: _kVideoMuted),
        ),
        const SizedBox(height: 14),
        Text(
          hint,
          key: const ValueKey<String>('placeholder-hint'),
          style: const TextStyle(color: _kVideoText, fontSize: 15, fontWeight: FontWeight.w600),
        ),
        const SizedBox(height: 6),
        const Text(
          'mp4 / mkv / webm / mov / avi / mp3 … · 画面经 Qt Multimedia 解码 → RGBA → Flutter 外部纹理',
          style: TextStyle(color: _kVideoMuted, fontSize: 11.5),
        ),
      ],
    );
  }

  Widget _buildControls(VideoState state) {
    final int duration = state.durationMs;
    final double progress = duration > 0
        ? (_displayPositionMs.clamp(0, duration) / duration).toDouble()
        : 0.0;
    final double volume = _dragVolume ?? state.volume;
    return Container(
      padding: const EdgeInsets.fromLTRB(16, 8, 16, 10),
      decoration: BoxDecoration(
        color: _kVideoSurface,
        borderRadius: BorderRadius.circular(16),
        border: Border.all(color: _kVideoLine),
      ),
      child: Column(
        mainAxisSize: MainAxisSize.min,
        children: <Widget>[
          Row(
            children: <Widget>[
              SizedBox(
                width: 46,
                child: Text(
                  formatAudioTime(_displayPositionMs),
                  style: const TextStyle(color: _kVideoMuted, fontSize: 11.5),
                ),
              ),
              Expanded(
                child: SliderTheme(
                  data: _sliderTheme(),
                  child: Slider(
                    key: const ValueKey<String>('progress-slider'),
                    value: progress.clamp(0.0, 1.0).toDouble(),
                    onChangeStart: duration > 0
                        ? (double value) {
                            setState(() => _dragPositionMs = value * duration);
                          }
                        : null,
                    onChanged: duration > 0
                        ? (double value) {
                            setState(() => _dragPositionMs = value * duration);
                          }
                        : null,
                    onChangeEnd: duration > 0
                        ? (double value) {
                            final int target = (value * duration).round();
                            setState(() => _dragPositionMs = null);
                            _run(() => _controller.seekToMs(target));
                          }
                        : null,
                  ),
                ),
              ),
              SizedBox(
                width: 46,
                child: Text(
                  formatAudioTime(duration),
                  textAlign: TextAlign.right,
                  style: const TextStyle(color: _kVideoMuted, fontSize: 11.5),
                ),
              ),
            ],
          ),
          Row(
            children: <Widget>[
              _PlayerButton(
                key: const ValueKey<String>('play-pause-button'),
                tooltip: state.isPlaying ? '暂停' : '播放',
                primary: true,
                icon: state.isPlaying
                    ? Icons.pause_rounded
                    : (state.isEnded ? Icons.replay_rounded : Icons.play_arrow_rounded),
                onPressed: _togglePlayPause,
              ),
              const SizedBox(width: 8),
              _PlayerButton(
                key: const ValueKey<String>('restart-button'),
                tooltip: '从头播放',
                icon: Icons.skip_previous_rounded,
                onPressed: _restart,
              ),
              const SizedBox(width: 8),
              _PlayerButton(
                key: const ValueKey<String>('loop-button'),
                tooltip: state.loop ? '关闭单曲循环' : '开启单曲循环',
                icon: state.loop ? Icons.repeat_one_rounded : Icons.repeat_rounded,
                active: state.loop,
                onPressed: _toggleLoop,
              ),
              const SizedBox(width: 8),
              _PlayerButton(
                key: const ValueKey<String>('mute-button'),
                tooltip: state.muted ? '取消静音' : '静音',
                icon: state.muted ? Icons.volume_off_rounded : Icons.volume_up_rounded,
                active: state.muted,
                onPressed: _toggleMute,
              ),
              const SizedBox(width: 8),
              _PlayerButton(
                key: const ValueKey<String>('rate-button'),
                tooltip: '播放倍速',
                label: '${state.rate.toStringAsFixed(1)}×',
                onPressed: _cycleRate,
              ),
              const Spacer(),
              Icon(
                state.muted ? Icons.volume_off_rounded : Icons.volume_down_rounded,
                size: 17,
                color: _kVideoMuted,
              ),
              SizedBox(
                width: 128,
                child: SliderTheme(
                  data: _sliderTheme(),
                  child: Slider(
                    key: const ValueKey<String>('volume-slider'),
                    value: volume.clamp(0.0, 1.0).toDouble(),
                    onChanged: (double value) {
                      setState(() => _dragVolume = value);
                    },
                    onChangeEnd: (double value) {
                      setState(() => _dragVolume = null);
                      _run(() => _controller.setVolume(value));
                    },
                  ),
                ),
              ),
              SizedBox(
                width: 38,
                child: Text(
                  '${(volume * 100).round()}%',
                  key: const ValueKey<String>('volume-label'),
                  textAlign: TextAlign.right,
                  style: const TextStyle(color: _kVideoText, fontSize: 11.5),
                ),
              ),
            ],
          ),
        ],
      ),
    );
  }

  SliderThemeData _sliderTheme() {
    return SliderThemeData(
      trackHeight: 4,
      activeTrackColor: _kVideoCyan,
      inactiveTrackColor: _kVideoLine,
      thumbColor: _kVideoText,
      overlayColor: _kVideoCyan.withValues(alpha: 0.16),
      thumbShape: const RoundSliderThumbShape(enabledThumbRadius: 6),
      overlayShape: const RoundSliderOverlayShape(overlayRadius: 14),
    );
  }

  Widget _buildInfoCard(VideoState state, String? error) {
    final String title = state.title.isEmpty ? '—' : state.title;
    final String resolution = state.videoWidth > 0 && state.videoHeight > 0
        ? '${state.videoWidth} × ${state.videoHeight}'
        : '—';
    final String frameRate = state.streamFrameRate > 0
        ? '${state.streamFrameRate.toStringAsFixed(2)} fps'
        : '—';
    final String convert =
        '${(state.convertMicrosAvg / 1000).toStringAsFixed(2)} / ${(state.convertMicrosMax / 1000).toStringAsFixed(2)} ms';
    return Container(
      padding: const EdgeInsets.fromLTRB(16, 14, 16, 12),
      decoration: BoxDecoration(
        color: _kVideoSurface,
        borderRadius: BorderRadius.circular(16),
        border: Border.all(color: _kVideoLine),
      ),
      child: SingleChildScrollView(
        child: Column(
          crossAxisAlignment: CrossAxisAlignment.start,
          children: <Widget>[
            const Text(
              '播放信息 / STREAM INFO',
              style: TextStyle(
                color: _kVideoMuted,
                fontSize: 10.5,
                letterSpacing: 1.2,
                fontWeight: FontWeight.w600,
              ),
            ),
            const SizedBox(height: 10),
            _InfoRow(
              label: '状态',
              value: state.state,
              valueKey: const ValueKey<String>('state-label'),
            ),
            _InfoRow(
              label: '标题',
              value: title,
              valueKey: const ValueKey<String>('track-title'),
            ),
            _InfoRow(label: '文件', value: state.path.isEmpty ? '—' : state.path),
            _InfoRow(
              label: '分辨率',
              value: resolution,
              valueKey: const ValueKey<String>('video-resolution'),
            ),
            _InfoRow(label: '旋转', value: '${state.rotation}°'),
            _InfoRow(label: '源帧率', value: frameRate),
            _InfoRow(label: '像素格式', value: state.pixelFormat.isEmpty ? '—' : state.pixelFormat),
            _InfoRow(label: '后端', value: state.backend.isEmpty ? '—' : state.backend),
            _InfoRow(
              label: '帧计数',
              value: '收 ${state.framesDelivered} · 发 ${state.framesPublished}\n'
                  '跳 ${state.framesSkippedDuplicate} · 丢 ${state.framesDropped} · 传 ${state.framesUploaded}',
              valueKey: const ValueKey<String>('frame-stats'),
            ),
            _InfoRow(label: '转换耗时', value: convert),
            _InfoRow(label: '外部纹理', value: state.glReady ? 'GL 就绪' : '等待 GL 上传'),
            if (error != null && error.isNotEmpty) ...<Widget>[
              const SizedBox(height: 8),
              Container(
                width: double.infinity,
                padding: const EdgeInsets.symmetric(horizontal: 10, vertical: 8),
                decoration: BoxDecoration(
                  color: _kVideoDanger.withValues(alpha: 0.14),
                  borderRadius: BorderRadius.circular(10),
                  border: Border.all(color: _kVideoDanger.withValues(alpha: 0.5)),
                ),
                child: Text(
                  error,
                  key: const ValueKey<String>('video-error'),
                  style: const TextStyle(color: _kVideoDanger, fontSize: 11.5),
                ),
              ),
            ],
          ],
        ),
      ),
    );
  }
}

class _StatePill extends StatelessWidget {
  const _StatePill({required this.state});

  final String state;

  @override
  Widget build(BuildContext context) {
    final bool playing = state == 'playing';
    final Color color = state == 'error'
        ? _kVideoDanger
        : playing
        ? _kVideoCyan
        : state == 'paused'
        ? _kVideoPink
        : _kVideoMuted;
    return Container(
      padding: const EdgeInsets.symmetric(horizontal: 10, vertical: 5),
      decoration: BoxDecoration(
        color: color.withValues(alpha: 0.14),
        borderRadius: BorderRadius.circular(20),
        border: Border.all(color: color.withValues(alpha: 0.45)),
      ),
      child: Row(
        mainAxisSize: MainAxisSize.min,
        children: <Widget>[
          Container(
            width: 7,
            height: 7,
            decoration: BoxDecoration(color: color, shape: BoxShape.circle),
          ),
          const SizedBox(width: 6),
          Text(
            state.toUpperCase(),
            style: TextStyle(
              color: color,
              fontSize: 10,
              fontWeight: FontWeight.w700,
              letterSpacing: 0.8,
            ),
          ),
        ],
      ),
    );
  }
}

class _HeaderButton extends StatelessWidget {
  const _HeaderButton({
    super.key,
    required this.icon,
    required this.label,
    required this.onPressed,
  });

  final IconData icon;
  final String label;
  final VoidCallback onPressed;

  @override
  Widget build(BuildContext context) {
    return Material(
      color: _kVideoSurfaceHigh,
      borderRadius: BorderRadius.circular(12),
      child: InkWell(
        borderRadius: BorderRadius.circular(12),
        onTap: onPressed,
        child: Container(
          padding: const EdgeInsets.symmetric(horizontal: 14, vertical: 9),
          decoration: BoxDecoration(
            borderRadius: BorderRadius.circular(12),
            border: Border.all(color: _kVideoCyan.withValues(alpha: 0.4)),
          ),
          child: Row(
            mainAxisSize: MainAxisSize.min,
            children: <Widget>[
              Icon(icon, size: 16, color: _kVideoCyan),
              const SizedBox(width: 7),
              Text(
                label,
                style: const TextStyle(
                  color: _kVideoText,
                  fontSize: 12.5,
                  fontWeight: FontWeight.w600,
                ),
              ),
            ],
          ),
        ),
      ),
    );
  }
}

class _PlayerButton extends StatelessWidget {
  const _PlayerButton({
    super.key,
    required this.tooltip,
    required this.onPressed,
    this.icon,
    this.label,
    this.active = false,
    this.primary = false,
  });

  final String tooltip;
  final VoidCallback onPressed;
  final IconData? icon;
  final String? label;
  final bool active;
  final bool primary;

  @override
  Widget build(BuildContext context) {
    final Color background = primary
        ? _kVideoCyan
        : active
        ? _kVideoCyan.withValues(alpha: 0.22)
        : _kVideoSurfaceHigh;
    final Color foreground = primary
        ? const Color(0xFF04121C)
        : active
        ? _kVideoCyan
        : _kVideoText;
    return Tooltip(
      message: tooltip,
      child: Material(
        color: background,
        shape: const CircleBorder(),
        clipBehavior: Clip.antiAlias,
        child: InkWell(
          onTap: onPressed,
          child: SizedBox(
            width: primary ? 44 : 38,
            height: primary ? 44 : 38,
            child: Center(
              child: icon != null
                  ? Icon(icon, size: primary ? 24 : 19, color: foreground)
                  : Text(
                      label ?? '',
                      style: TextStyle(
                        color: foreground,
                        fontSize: 12,
                        fontWeight: FontWeight.w700,
                      ),
                    ),
            ),
          ),
        ),
      ),
    );
  }
}

class _InfoRow extends StatelessWidget {
  const _InfoRow({required this.label, required this.value, this.valueKey});

  final String label;
  final String value;
  final Key? valueKey;

  @override
  Widget build(BuildContext context) {
    return Padding(
      padding: const EdgeInsets.only(bottom: 9),
      child: Row(
        crossAxisAlignment: CrossAxisAlignment.start,
        children: <Widget>[
          SizedBox(
            width: 62,
            child: Text(
              label,
              style: const TextStyle(color: _kVideoMuted, fontSize: 11.5),
            ),
          ),
          Expanded(
            child: Text(
              value,
              key: valueKey,
              maxLines: 3,
              overflow: TextOverflow.ellipsis,
              style: const TextStyle(color: _kVideoText, fontSize: 11.5, height: 1.35),
            ),
          ),
        ],
      ),
    );
  }
}
