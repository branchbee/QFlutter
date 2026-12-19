import 'dart:async';

import 'package:material_ui/material_ui.dart';
import 'package:qflutter/qflutter.dart';

import 'audio_spectrum_page.dart' show formatAudioTime;

/// MethodChannel name served by the host `VideoPlugin` (`qflutter/video`).
const String kVideoChannel = 'qflutter/video';
const int kVideoDefaultWidth = 1280;
const int kVideoDefaultHeight = 720;

/// Stateful per-window facade over [QFlutter.video].
///
/// Owns one host session: [create] registers the external texture,
/// [open]/[play]/[pause]/[stop]/[seekToMs]/[setVolume]/[setMuted]/[setLoop]/
/// [setRate] drive the host player, and [dispose] sends `destroyVideo`.
class VideoController extends ChangeNotifier {
  VideoController({this.viewId}) {
    _stateSub = QFlutter.video.onVideoState.listen(_handleVideoState);
  }

  final int? viewId;

  StreamSubscription<VideoState>? _stateSub;
  VideoState _state = const VideoState();
  int? _videoId;
  int? _textureId;
  bool _disposed = false;

  VideoState get state => _state;
  int? get videoId => _videoId;
  int? get textureId => _textureId;

  void _notify() {
    if (!_disposed) notifyListeners();
  }

  void _handleVideoState(VideoState next) {
    if (_videoId == null || next.videoId != _videoId) return;
    _state = next;
    _notify();
  }

  int _requireVideoId() {
    final int? id = _videoId;
    if (id == null) {
      throw const QFlutterException(
        'NO_SESSION',
        'Video session is not created yet.',
      );
    }
    return id;
  }

  Future<VideoCreated> create({
    String mode = 'texture',
    int width = kVideoDefaultWidth,
    int height = kVideoDefaultHeight,
    bool loop = false,
    double volume = 0.8,
    bool muted = false,
    double rate = 1.0,
  }) async {
    final VideoCreated res = await QFlutter.video.createVideo(
      mode: mode,
      width: width,
      height: height,
      loop: loop,
      volume: volume,
      muted: muted,
      rate: rate,
    );
    if (res.videoId <= 0 || res.textureId <= 0) {
      throw const QFlutterException(
        'CREATE_FAILED',
        'Video host returned an invalid session.',
      );
    }
    _videoId = res.videoId;
    _textureId = res.textureId;
    _state = _state.copyWith(
      videoId: res.videoId,
      textureId: res.textureId,
      mode: res.mode,
      textureWidth: res.width,
      textureHeight: res.height,
      volume: volume,
      loop: loop,
      muted: muted,
      rate: rate,
    );
    _notify();
    return res;
  }

  Future<String> open(String path) async {
    final int id = _requireVideoId();
    final VideoOpenResult res = await QFlutter.video.open(id, path);
    final String resolved = res.path.isEmpty ? path : res.path;
    final String title = res.title.isEmpty ? _state.title : res.title;
    if (_state.path.isEmpty) {
      _state = _state.copyWith(path: resolved, title: title);
      _notify();
    }
    return resolved;
  }

  Future<void> play() => QFlutter.video.play(_requireVideoId());

  Future<void> pause() => QFlutter.video.pause(_requireVideoId());

  Future<void> stop() => QFlutter.video.stop(_requireVideoId());

  Future<int> seekToMs(int positionMs) async {
    final int applied = await QFlutter.video.seek(
      _requireVideoId(),
      positionMs,
    );
    _state = _state.copyWith(positionMs: applied);
    _notify();
    return applied;
  }

  Future<double> setVolume(double volume) async {
    final double applied = await QFlutter.video.setVolume(
      _requireVideoId(),
      volume,
    );
    _state = _state.copyWith(volume: applied);
    _notify();
    return applied;
  }

  Future<bool> setMuted(bool muted) async {
    final bool applied = await QFlutter.video.setMuted(
      _requireVideoId(),
      muted,
    );
    _state = _state.copyWith(muted: applied);
    _notify();
    return applied;
  }

  Future<bool> setLoop(bool enabled) async {
    final bool applied = await QFlutter.video.setLoop(
      _requireVideoId(),
      enabled,
    );
    _state = _state.copyWith(loop: applied);
    _notify();
    return applied;
  }

  Future<double> setRate(double rate) async {
    final double applied = await QFlutter.video.setRate(
      _requireVideoId(),
      rate,
    );
    _state = _state.copyWith(rate: applied);
    _notify();
    return applied;
  }

  Future<String> pickFile() => QFlutter.video.pickFile();

  Future<VideoState> refreshInfo() async {
    final int id = _requireVideoId();
    final VideoState next = await QFlutter.video.getInfo(id);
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
    unawaited(_stateSub?.cancel());
    final int? id = _videoId;
    if (id != null) {
      unawaited(QFlutter.video.destroyVideo(id).catchError((Object _) {}));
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
    if (error is QFlutterException) {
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
        _StatePill(state: state.state.wire),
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
      hint = state.state == MediaState.loading ? '正在加载媒体…' : '等待首帧…';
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
              value: state.state.wire,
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
