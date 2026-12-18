import 'dart:async';
import 'dart:convert' show LineSplitter;
import 'dart:io';
import 'dart:math' as math;

import 'package:flutter/scheduler.dart';
import 'package:flutter/services.dart';
import 'package:material_ui/material_ui.dart';

/// Audio Spectrum Player: a dark neon visualizer driven by the native
/// `qflutter/audio` plugin (Qt Multimedia playback + FFT spectrum push).
///
/// The host decodes and plays audio with QMediaPlayer, taps the PCM stream via
/// QAudioBufferOutput, runs a 2048-point FFT and pushes 64 log-spaced band
/// values (`onSpectrum`) at ~30 Hz; playback transitions arrive as `onState`.
/// Dart renders the bars, particles, spinning vinyl and synced LRC lyrics.

const String kDemoAudioAsset = 'assets/audio/neon_horizon.mp3';
const String kDemoLyricsAsset = 'assets/audio/neon_horizon.lrc';
const String kDemoAudioTitle = 'Neon Horizon';
const String kDemoAudioArtist = 'QFlutter Synth Lab';
const String kDemoAudioAlbum = 'Embedded Sessions';
const int kSpectrumBandCount = 64;

/// Neon palette shared by the page, painters and chips.
abstract final class SpectrumPalette {
  static const Color bgTop = Color(0xFF050617);
  static const Color bgMid = Color(0xFF0A0A24);
  static const Color bgBottom = Color(0xFF180A2C);

  static const Color cyan = Color(0xFF22D3EE);
  static const Color indigo = Color(0xFF6366F1);
  static const Color violet = Color(0xFFA855F7);
  static const Color pink = Color(0xFFF472B6);
  static const Color amber = Color(0xFFFBBF24);
  static const Color danger = Color(0xFFFB7185);

  static const Color textPrimary = Color(0xFFF5F3FF);
  static const Color textSecondary = Color(0xFFA5B4FC);
  static const Color textMuted = Color(0xFF8792B8);

  static const Color cardFillTop = Color(0xE6141636);
  static const Color cardFillBottom = Color(0xE60B0C22);
  static const Color cardBorder = Color(0x1FFFFFFF);

  static const LinearGradient neonGradient = LinearGradient(
    colors: <Color>[cyan, indigo, violet, pink],
  );
}

Color bandColor(double t) {
  final double x = t.clamp(0.0, 1.0);
  const List<Color> stops = <Color>[
    SpectrumPalette.cyan,
    SpectrumPalette.indigo,
    SpectrumPalette.violet,
    SpectrumPalette.pink,
  ];
  if (x <= 0.0) return stops.first;
  if (x >= 1.0) return stops.last;
  final double scaled = x * (stops.length - 1);
  final int index = scaled.floor();
  return Color.lerp(stops[index], stops[index + 1], scaled - index)!;
}

String formatAudioTime(num milliseconds) {
  if (!milliseconds.isFinite || milliseconds <= 0) return '0:00';
  final int totalSeconds = (milliseconds / 1000).floor();
  final int minutes = totalSeconds ~/ 60;
  final int seconds = totalSeconds % 60;
  return '$minutes:${seconds.toString().padLeft(2, '0')}';
}

// ---------------------------------------------------------------------------
// LRC lyrics model
// ---------------------------------------------------------------------------

/// One synced lyric entry: a main line and an optional translation that share
/// the same timestamp.
class LrcLine {
  const LrcLine({
    required this.time,
    required this.text,
    this.translation = '',
  });

  final Duration time;
  final String text;
  final String translation;
}

/// Parsed LRC document. Supports [ti]/[ar]/[al]/[total] metadata, multiple
/// time tags per line and two lines sharing a timestamp (second = translation).
class LrcDocument {
  const LrcDocument({
    this.title = '',
    this.artist = '',
    this.album = '',
    this.total,
    required this.lines,
  });

  final String title;
  final String artist;
  final String album;
  final Duration? total;
  final List<LrcLine> lines;

  static final RegExp _timeTag = RegExp(
    r'\[(\d{1,3}):(\d{1,2})(?:[.:](\d{1,3}))?\]',
  );
  static final RegExp _metaTag = RegExp(
    r'^\[(ti|ar|al|total|by|offset):([^\]]*)\]\s*$',
    caseSensitive: false,
  );

  static LrcDocument parse(String source) {
    String title = '';
    String artist = '';
    String album = '';
    Duration? total;
    final List<_RawLyric> raw = <_RawLyric>[];
    final List<String> sourceLines = const LineSplitter().convert(source);

    for (int index = 0; index < sourceLines.length; index++) {
      final String line = sourceLines[index].trim();
      if (line.isEmpty) continue;
      final RegExpMatch? meta = _metaTag.firstMatch(line);
      if (meta != null) {
        final String key = meta.group(1)!.toLowerCase();
        final String value = meta.group(2)!.trim();
        switch (key) {
          case 'ti':
            title = value;
          case 'ar':
            artist = value;
          case 'al':
            album = value;
          case 'total':
            final int? ms = int.tryParse(value);
            if (ms != null && ms > 0) total = Duration(milliseconds: ms);
        }
        continue;
      }
      final Iterable<RegExpMatch> tags = _timeTag.allMatches(line);
      if (tags.isEmpty) continue;
      final String text = line.replaceAll(_timeTag, '').trim();
      for (final RegExpMatch tag in tags) {
        final int minutes = int.parse(tag.group(1)!);
        final int seconds = int.parse(tag.group(2)!);
        final String? fraction = tag.group(3);
        int millis = 0;
        if (fraction != null && fraction.isNotEmpty) {
          final String padded = fraction.padRight(3, '0').substring(0, 3);
          millis = int.parse(padded);
        }
        final Duration time = Duration(
          minutes: minutes,
          seconds: seconds,
          milliseconds: millis,
        );
        raw.add(_RawLyric(time: time, text: text, order: index));
      }
    }

    raw.sort((a, b) {
      final int cmp = a.time.compareTo(b.time);
      return cmp != 0 ? cmp : a.order.compareTo(b.order);
    });

    final List<LrcLine> lines = <LrcLine>[];
    int cursor = 0;
    while (cursor < raw.length) {
      final Duration time = raw[cursor].time;
      final List<String> texts = <String>[];
      int next = cursor;
      while (next < raw.length && raw[next].time == time) {
        final String text = raw[next].text;
        if (text.isNotEmpty && !texts.contains(text)) texts.add(text);
        next++;
      }
      if (texts.isNotEmpty) {
        lines.add(
          LrcLine(
            time: time,
            text: texts.first,
            translation: texts.length > 1 ? texts.sublist(1).join(' / ') : '',
          ),
        );
      }
      cursor = next;
    }

    return LrcDocument(
      title: title,
      artist: artist,
      album: album,
      total: total,
      lines: List<LrcLine>.unmodifiable(lines),
    );
  }

  /// Index of the last line whose timestamp is <= [position], or -1 before the
  /// first line.
  int activeIndexAt(Duration position) {
    if (lines.isEmpty) return -1;
    if (position < lines.first.time) return -1;
    int low = 0;
    int high = lines.length - 1;
    while (low < high) {
      final int mid = (low + high + 1) >> 1;
      if (lines[mid].time <= position) {
        low = mid;
      } else {
        high = mid - 1;
      }
    }
    return low;
  }
}

class _RawLyric {
  const _RawLyric({
    required this.time,
    required this.text,
    required this.order,
  });

  final Duration time;
  final String text;
  final int order;
}

// ---------------------------------------------------------------------------
// Native state snapshot and per-frame data
// ---------------------------------------------------------------------------

/// Parsed `onState` / `getState` event from the host.
class AudioTrackInfo {
  const AudioTrackInfo({
    this.state = 'stopped',
    this.title = '',
    this.artist = '',
    this.album = '',
    this.path = '',
    this.durationMs = 0,
    this.positionMs = 0,
    this.volume = 0.8,
    this.loop = false,
    this.sampleRate = 0,
    this.channels = 0,
    this.sampleFormat = '',
    this.hasMedia = false,
    this.error = '',
    this.level = 0.0,
    this.bass = 0.0,
    this.audioBuffers = 0,
    this.decodedFrames = 0,
    this.bands = const <double>[],
  });

  final String state;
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
  final double level;
  final double bass;
  final int audioBuffers;
  final int decodedFrames;
  final List<double> bands;

  factory AudioTrackInfo.fromMap(Map<Object?, Object?> map) {
    int asInt(Object? value, [int fallback = 0]) {
      if (value is int) return value;
      if (value is num) return value.toInt();
      return fallback;
    }

    double asDouble(Object? value, [double fallback = 0.0]) {
      if (value is num) return value.toDouble();
      return fallback;
    }

    String asString(Object? value) => value is String ? value : '';

    return AudioTrackInfo(
      state: asString(map['state']),
      title: asString(map['title']),
      artist: asString(map['artist']),
      album: asString(map['album']),
      path: asString(map['path']),
      durationMs: asInt(map['durationMs']),
      positionMs: asInt(map['positionMs']),
      volume: asDouble(map['volume'], 0.8).clamp(0.0, 1.0),
      loop: map['loop'] == true,
      sampleRate: asInt(map['sampleRate']),
      channels: asInt(map['channels']),
      sampleFormat: asString(map['sampleFormat']),
      hasMedia: map['hasMedia'] == true,
      error: asString(map['error']),
      level: asDouble(map['level']).clamp(0.0, 1.0),
      bass: asDouble(map['bass']).clamp(0.0, 1.0),
      audioBuffers: asInt(map['audioBuffers']),
      decodedFrames: asInt(map['decodedFrames']),
      bands: parseBands(map['bands']),
    );
  }
}

/// Extracts a fixed-length list of [kSpectrumBandCount] band values in [0, 1].
List<double> parseBands(Object? raw) {
  final List<double> out = List<double>.filled(kSpectrumBandCount, 0.0);
  if (raw is List) {
    final int count = math.min(raw.length, kSpectrumBandCount);
    for (int i = 0; i < count; i++) {
      final Object? value = raw[i];
      if (value is num && value.isFinite) {
        out[i] = value.toDouble().clamp(0.0, 1.0);
      }
    }
  }
  return out;
}

/// One spectrum frame pushed by the host (~30 Hz).
class AudioFrame {
  AudioFrame({
    List<double>? bands,
    this.level = 0.0,
    this.bass = 0.0,
    this.positionMs = 0.0,
    this.durationMs = 0.0,
    this.state = 'stopped',
    this.audioBuffers = 0,
  }) : bands = bands ?? List<double>.filled(kSpectrumBandCount, 0.0);

  final List<double> bands;
  final double level;
  final double bass;
  final double positionMs;
  final double durationMs;
  final String state;
  final int audioBuffers;
}

/// Turns the 30 Hz native bands into smooth per-frame values: fast attack,
/// exponential decay so bars fall gracefully between pushes.
class BandSmoother {
  BandSmoother({
    this.count = kSpectrumBandCount,
    this.attackRate = 20.0,
    this.decayRate = 4.6,
  }) : target = List<double>.filled(count, 0.0),
       display = List<double>.filled(count, 0.0);

  final int count;
  final double attackRate;
  final double decayRate;
  final List<double> target;
  final List<double> display;

  void setTarget(List<double> values) {
    for (int i = 0; i < count; i++) {
      final double v = i < values.length && values[i].isFinite
          ? values[i].clamp(0.0, 1.0)
          : 0.0;
      target[i] = v;
    }
  }

  void tick(double dt) {
    if (dt <= 0) return;
    final double attack = 1.0 - math.exp(-attackRate * dt);
    final double decay = math.exp(-decayRate * dt);
    for (int i = 0; i < count; i++) {
      final double t = target[i];
      final double d = display[i];
      if (t >= d) {
        display[i] = d + (t - d) * attack;
      } else {
        double next = d * decay;
        if (next - t < 0.004) next = t;
        display[i] = next;
      }
    }
  }

  void reset() {
    target.fillRange(0, count, 0.0);
    display.fillRange(0, count, 0.0);
  }
}

// ---------------------------------------------------------------------------
// Page
// ---------------------------------------------------------------------------

class AudioSpectrumPage extends StatefulWidget {
  AudioSpectrumPage({
    super.key,
    required this.viewId,
    AssetBundle? bundle,
  }) : bundle = bundle ?? rootBundle;

  final int viewId;

  /// Asset source for the bundled demo track and its LRC lyrics; tests inject
  /// a filesystem-backed bundle so asset loads resolve deterministically.
  final AssetBundle bundle;

  @override
  State<AudioSpectrumPage> createState() => _AudioSpectrumPageState();
}

class _AudioSpectrumPageState extends State<AudioSpectrumPage>
    with SingleTickerProviderStateMixin {
  static const MethodChannel _channel = MethodChannel('qflutter/audio');

  final ValueNotifier<AudioFrame> _frame = ValueNotifier<AudioFrame>(
    AudioFrame(),
  );
  final ValueNotifier<double> _time = ValueNotifier<double>(0.0);
  final ValueNotifier<double> _discAngle = ValueNotifier<double>(0.0);
  final BandSmoother _smoother = BandSmoother();
  final ScrollController _lyricScroll = ScrollController();

  late final Ticker _ticker;
  Duration _lastTick = Duration.zero;

  String _playbackState = 'stopped';
  String _title = kDemoAudioTitle;
  String _artist = kDemoAudioArtist;
  String _album = kDemoAudioAlbum;
  String _path = '';
  String _error = '';
  String _sampleFormat = '';
  int _sampleRate = 0;
  int _channels = 0;
  int _audioBuffers = 0;
  int _decodedFrames = 0;
  double _volume = 0.8;
  bool _loop = true;
  bool _busy = false;

  LrcDocument? _lyrics;
  List<LrcLine> _lines = const <LrcLine>[];
  String _lyricsStatus = '';
  int _activeLine = -1;
  double? _dragPositionMs;

  @override
  void initState() {
    super.initState();
    _channel.setMethodCallHandler(_handleNativeCall);
    _ticker = createTicker(_onTick)..start();
    unawaited(_bootstrap());
  }

  @override
  void dispose() {
    _ticker.dispose();
    _channel.setMethodCallHandler(null);
    _frame.dispose();
    _time.dispose();
    _discAngle.dispose();
    _lyricScroll.dispose();
    unawaited(_fireAndForget('release'));
    super.dispose();
  }

  void _onTick(Duration elapsed) {
    final double dt =
        (elapsed - _lastTick).inMicroseconds / Duration.microsecondsPerSecond;
    _lastTick = elapsed;
    if (dt <= 0) return;
    final double clamped = dt.clamp(0.0, 0.1);
    _smoother.tick(clamped);
    if (_playbackState == 'playing') {
      _discAngle.value += clamped * 1.25;
    }
    _time.value += clamped;
  }

  Future<void> _bootstrap() async {
    try {
      final String source = await widget.bundle.loadString(kDemoLyricsAsset);
      _applyLyrics(LrcDocument.parse(source), origin: '内置 LRC');
    } catch (error) {
      // Lyrics are optional; playback still works without them.
      debugPrint('QFAudio: failed to load demo lyrics: $error');
    }
    await _loadDemo(autoPlay: true);
  }

  Future<void> _loadDemo({required bool autoPlay}) async {
    if (!mounted || _busy) return;
    setState(() {
      _busy = true;
      _error = '';
    });
    try {
      final ByteData data = await widget.bundle.load(kDemoAudioAsset);
      final Directory dir = Directory(
        '${Directory.systemTemp.path}${Platform.pathSeparator}qflutter_audio_demo',
      );
      if (!dir.existsSync()) dir.createSync(recursive: true);
      final File file = File(
        '${dir.path}${Platform.pathSeparator}neon_horizon.mp3',
      );
      final List<int> bytes = data.buffer.asUint8List(
        data.offsetInBytes,
        data.lengthInBytes,
      );
      if (!file.existsSync() || file.lengthSync() != bytes.length) {
        file.writeAsBytesSync(bytes, flush: true);
      }
      if (!mounted) return;
      setState(() {
        _title = kDemoAudioTitle;
        _artist = kDemoAudioArtist;
        _album = kDemoAudioAlbum;
      });
      await _openPath(file.path, autoPlay: autoPlay);
    } catch (error) {
      if (!mounted) return;
      setState(() {
        _error = '无法准备演示音频: $error';
      });
    } finally {
      if (mounted) {
        setState(() {
          _busy = false;
        });
      }
    }
  }

  Future<void> _openPath(String path, {required bool autoPlay}) async {
    _error = '';
    _sampleRate = 0;
    _channels = 0;
    _sampleFormat = '';
    _audioBuffers = 0;
    _decodedFrames = 0;
    _dragPositionMs = null;
    _smoother.reset();
    // Capture the desired settings before open(): the host pushes its initial
    // onState (with its own defaults) while open() is in flight.
    final bool wantLoop = _loop;
    final double wantVolume = _volume;
    final Object? result = await _invoke('open', <String, Object?>{
      'path': path,
    });
    if (result == null && _error.isNotEmpty) return;
    await _invoke('setLoop', <String, Object?>{'enabled': wantLoop});
    await _invoke('setVolume', <String, Object?>{'volume': wantVolume});
    if (mounted) {
      setState(() {
        _loop = wantLoop;
        _volume = wantVolume;
      });
    }
    if (autoPlay) {
      await _invoke('play');
    }
  }

  Future<Object?> _invoke(String method, [Map<String, Object?>? args]) async {
    try {
      return await _channel.invokeMethod<Object?>(method, args);
    } on MissingPluginException {
      if (mounted) {
        setState(() {
          _error = '宿主未加载 qflutter/audio 插件';
          _playbackState = 'error';
        });
      }
      return null;
    } on PlatformException catch (error) {
      if (mounted) {
        setState(() {
          _error = error.message ?? error.code;
          _playbackState = 'error';
        });
      }
      return null;
    }
  }

  Future<void> _fireAndForget(String method) async {
    try {
      await _channel.invokeMethod<Object?>(method);
    } catch (_) {
      // The window or engine may already be gone while disposing.
    }
  }

  Future<void> _handleNativeCall(MethodCall call) async {
    if (!mounted) return;
    final Object? arguments = call.arguments;
    if (arguments is! Map) return;
    final Map<Object?, Object?> map = arguments.cast<Object?, Object?>();
    if (call.method == 'onState') {
      _applyTrackState(map);
    } else if (call.method == 'onSpectrum') {
      _applySpectrum(map);
    }
  }

  String _stateFromMap(Map<Object?, Object?> map) {
    final Object? state = map['state'];
    return state is String && state.isNotEmpty ? state : _playbackState;
  }

  void _applyTrackState(Map<Object?, Object?> map) {
    final AudioTrackInfo info = AudioTrackInfo.fromMap(map);
    setState(() {
      if (info.state.isNotEmpty) _playbackState = info.state;
      if (info.title.isNotEmpty) _title = info.title;
      if (info.artist.isNotEmpty) _artist = info.artist;
      if (info.album.isNotEmpty) _album = info.album;
      _path = info.path;
      _error = info.error;
      _volume = info.volume;
      _loop = info.loop;
      _sampleRate = info.sampleRate;
      _channels = info.channels;
      _sampleFormat = info.sampleFormat;
      _audioBuffers = info.audioBuffers;
      _decodedFrames = info.decodedFrames;
      if (info.bands.isNotEmpty) _smoother.setTarget(info.bands);
    });
    if (info.bands.isNotEmpty) {
      _frame.value = AudioFrame(
        bands: info.bands,
        level: info.level,
        bass: info.bass,
        positionMs: info.positionMs.toDouble(),
        durationMs: info.durationMs.toDouble(),
        state: info.state.isEmpty ? _playbackState : info.state,
        audioBuffers: info.audioBuffers,
      );
    } else {
      final AudioFrame previous = _frame.value;
      _frame.value = AudioFrame(
        bands: previous.bands,
        level: previous.level,
        bass: previous.bass,
        positionMs: info.positionMs.toDouble(),
        durationMs: info.durationMs.toDouble(),
        state: info.state.isEmpty ? _playbackState : info.state,
        audioBuffers: info.audioBuffers,
      );
    }
    _updateActiveLine(info.positionMs.toDouble());
  }

  void _applySpectrum(Map<Object?, Object?> map) {
    double asDouble(Object? value, [double fallback = 0.0]) {
      if (value is num && value.isFinite) return value.toDouble();
      return fallback;
    }

    final List<double> bands = parseBands(map['bands']);
    final String state = _stateFromMap(map);
    final double positionMs = asDouble(map['positionMs']);
    final double durationMs = asDouble(map['durationMs']);
    final int sampleRate = (map['sampleRate'] as num?)?.toInt() ?? 0;
    final int channels = (map['channels'] as num?)?.toInt() ?? 0;
    final Object? rawFormat = map['sampleFormat'];
    final String sampleFormat = rawFormat is String ? rawFormat : '';
    final int audioBuffers = (map['audioBuffers'] as num?)?.toInt() ?? 0;
    _smoother.setTarget(bands);
    _frame.value = AudioFrame(
      bands: bands,
      level: asDouble(map['level']).clamp(0.0, 1.0),
      bass: asDouble(map['bass']).clamp(0.0, 1.0),
      positionMs: positionMs,
      durationMs: durationMs,
      state: state,
      audioBuffers: audioBuffers,
    );
    _audioBuffers = audioBuffers;
    final bool telemetryChanged =
        sampleRate != _sampleRate ||
        channels != _channels ||
        sampleFormat != _sampleFormat ||
        state != _playbackState;
    if (telemetryChanged) {
      setState(() {
        _playbackState = state;
        if (sampleRate > 0) _sampleRate = sampleRate;
        if (channels > 0) _channels = channels;
        if (sampleFormat.isNotEmpty) _sampleFormat = sampleFormat;
      });
    }
    _updateActiveLine(positionMs);
  }

  void _applyLyrics(LrcDocument doc, {required String origin}) {
    if (!mounted) return;
    setState(() {
      _lyrics = doc;
      _lines = doc.lines;
      _lyricsStatus = origin;
      _activeLine = -2;
    });
    _updateActiveLine(_frame.value.positionMs);
  }

  Future<void> _loadSidecarLyrics(String audioPath) async {
    final String base = audioPath.replaceAll(RegExp(r'\.[^./\\]+$'), '');
    final File lrc = File('$base.lrc');
    if (lrc.existsSync()) {
      try {
        final String source = lrc.readAsStringSync();
        final LrcDocument doc = LrcDocument.parse(source);
        if (doc.lines.isNotEmpty) {
          _applyLyrics(doc, origin: '同名 LRC');
          return;
        }
      } catch (_) {
        // Fall through to the no-lyrics state.
      }
    }
    if (!mounted) return;
    setState(() {
      _lyrics = null;
      _lines = const <LrcLine>[];
      _lyricsStatus = '暂无歌词';
      _activeLine = -1;
    });
  }

  void _updateActiveLine(double positionMs) {
    final LrcDocument? doc = _lyrics;
    if (doc == null || doc.lines.isEmpty) return;
    final int index = doc.activeIndexAt(
      Duration(milliseconds: positionMs.round()),
    );
    if (index == _activeLine) return;
    _activeLine = index;
    if (mounted) setState(() {});
    _scheduleLyricScroll();
  }

  void _scheduleLyricScroll() {
    WidgetsBinding.instance.addPostFrameCallback((_) {
      if (!mounted || !_lyricScroll.hasClients || _activeLine < 0) return;
      const double itemExtent = 76.0;
      final ScrollPosition position = _lyricScroll.position;
      final double viewport = position.viewportDimension;
      final double desired =
          _activeLine * itemExtent - viewport * 0.34 + itemExtent * 0.5;
      final double target = desired.clamp(0.0, position.maxScrollExtent);
      _lyricScroll.animateTo(
        target,
        duration: const Duration(milliseconds: 420),
        curve: Curves.easeOutCubic,
      );
    });
  }

  Future<void> _togglePlayPause() async {
    if (_busy) return;
    if (_playbackState == 'playing') {
      await _invoke('pause');
    } else {
      if (_playbackState == 'ended' || _playbackState == 'stopped') {
        await _invoke('seek', <String, Object?>{'positionMs': 0});
      }
      await _invoke('play');
    }
  }

  Future<void> _restart() async {
    if (_busy) return;
    await _invoke('seek', <String, Object?>{'positionMs': 0});
    await _invoke('play');
  }

  Future<void> _toggleLoop() async {
    final bool next = !_loop;
    setState(() {
      _loop = next;
    });
    await _invoke('setLoop', <String, Object?>{'enabled': next});
  }

  Future<void> _commitVolume(double value) async {
    final double clamped = value.clamp(0.0, 1.0);
    setState(() {
      _volume = clamped;
    });
    await _invoke('setVolume', <String, Object?>{'volume': clamped});
  }

  Future<void> _seekTo(double positionMs) async {
    final double duration = _frame.value.durationMs;
    final double target = duration > 0
        ? positionMs.clamp(0.0, duration)
        : math.max(0.0, positionMs);
    setState(() {
      _dragPositionMs = null;
    });
    await _invoke('seek', <String, Object?>{'positionMs': target.round()});
  }

  Future<void> _pickFile() async {
    if (_busy) return;
    final Object? result = await _invoke('pickFile');
    if (!mounted) return;
    final Object? rawPath = result is Map ? result['path'] : null;
    if (rawPath is! String || rawPath.isEmpty) return;
    final String name = rawPath
        .split(RegExp(r'[\\/]'))
        .last
        .replaceAll(RegExp(r'\.[^.]+$'), '');
    setState(() {
      _busy = true;
      _error = '';
      _title = name;
      _artist = '';
      _album = '';
    });
    await _loadSidecarLyrics(rawPath);
    await _openPath(rawPath, autoPlay: true);
    if (mounted) {
      setState(() {
        _busy = false;
      });
    }
  }

  // --------------------------------------------------------------------- UI

  bool get _isDemoTrack =>
      _path.isNotEmpty && _path.endsWith('neon_horizon.mp3');

  Color get _stateColor {
    switch (_playbackState) {
      case 'playing':
        return SpectrumPalette.cyan;
      case 'paused':
      case 'ready':
        return SpectrumPalette.amber;
      case 'error':
        return SpectrumPalette.danger;
      default:
        return SpectrumPalette.textMuted;
    }
  }

  String get _stateText {
    switch (_playbackState) {
      case 'playing':
        return '正在播放';
      case 'paused':
        return '已暂停';
      case 'loading':
        return '正在加载…';
      case 'ready':
        return '就绪';
      case 'ended':
        return '播放结束';
      case 'error':
        return '播放失败';
      default:
        return '已停止';
    }
  }

  String get _artistLine {
    if (_artist.isEmpty) return '未知艺术家';
    if (_album.isEmpty) return _artist;
    return '$_artist · $_album';
  }

  String get _telemetryLabel {
    if (_sampleRate > 0) {
      final String khz = (_sampleRate / 1000).toStringAsFixed(1);
      final String ch = _channels > 0 ? ' · ${_channels}ch' : '';
      final String fmt = _sampleFormat.isEmpty ? '' : ' · $_sampleFormat';
      return '$khz kHz$ch$fmt · 64 bands @ 30 Hz';
    }
    return 'Qt Multimedia · 等待 PCM';
  }

  @override
  Widget build(BuildContext context) {
    return MaterialApp(
      title: 'QFlutter Audio Spectrum',
      debugShowCheckedModeBanner: false,
      theme: ThemeData(
        brightness: Brightness.dark,
        useMaterial3: true,
        scaffoldBackgroundColor: SpectrumPalette.bgTop,
        colorScheme: const ColorScheme.dark(
          primary: SpectrumPalette.cyan,
          secondary: SpectrumPalette.pink,
          surface: SpectrumPalette.bgMid,
        ),
        fontFamily: 'Microsoft YaHei',
        fontFamilyFallback: const <String>['Segoe UI', 'Segoe UI Symbol'],
      ),
      home: _buildPage(context),
    );
  }

  Widget _buildPage(BuildContext context) {
    return Scaffold(
      backgroundColor: SpectrumPalette.bgTop,
      body: Stack(
        children: <Widget>[
          const Positioned.fill(
            child: RepaintBoundary(
              child: CustomPaint(painter: _BackdropPainter()),
            ),
          ),
          SafeArea(
            child: Column(
              children: <Widget>[
                _buildTopBar(),
                Expanded(
                  child: Padding(
                    padding: const EdgeInsets.fromLTRB(18, 0, 18, 16),
                    child: Row(
                      crossAxisAlignment: CrossAxisAlignment.stretch,
                      children: <Widget>[
                        SizedBox(width: 356, child: _buildNowPlayingCard()),
                        const SizedBox(width: 16),
                        Expanded(
                          child: Column(
                            children: <Widget>[
                              Expanded(flex: 11, child: _buildVisualizerCard()),
                              const SizedBox(height: 14),
                              Expanded(flex: 8, child: _buildLyricsCard()),
                            ],
                          ),
                        ),
                      ],
                    ),
                  ),
                ),
              ],
            ),
          ),
        ],
      ),
    );
  }

  Widget _buildTopBar() {
    return Padding(
      padding: const EdgeInsets.fromLTRB(22, 14, 22, 12),
      child: Row(
        children: <Widget>[
          Container(
            width: 40,
            height: 40,
            decoration: BoxDecoration(
              gradient: SpectrumPalette.neonGradient,
              shape: BoxShape.circle,
              boxShadow: const <BoxShadow>[
                BoxShadow(
                  color: Color(0x5538BDF8),
                  blurRadius: 18,
                  spreadRadius: 1,
                ),
              ],
            ),
            child: const Icon(
              Icons.graphic_eq_rounded,
              color: Colors.white,
              size: 22,
            ),
          ),
          const SizedBox(width: 12),
          Column(
            crossAxisAlignment: CrossAxisAlignment.start,
            mainAxisSize: MainAxisSize.min,
            children: const <Widget>[
              Text(
                '音频频谱播放器',
                style: TextStyle(
                  fontSize: 19,
                  fontWeight: FontWeight.w700,
                  color: SpectrumPalette.textPrimary,
                  letterSpacing: 0.4,
                ),
              ),
              SizedBox(height: 2),
              Text(
                'AUDIO SPECTRUM PLAYER · FLUTTER × QT MULTIMEDIA',
                style: TextStyle(
                  fontSize: 10.5,
                  fontWeight: FontWeight.w600,
                  color: SpectrumPalette.textMuted,
                  letterSpacing: 1.6,
                ),
              ),
            ],
          ),
          const Spacer(),
          Tooltip(
            message:
                'PCM buffers: $_audioBuffers · decoded frames: $_decodedFrames',
            child: _InfoChip(
              icon: Icons.equalizer_rounded,
              label: _telemetryLabel,
            ),
          ),
          const SizedBox(width: 10),
          _ActionButton(
            key: const ValueKey<String>('open-audio'),
            icon: Icons.folder_open_rounded,
            label: '打开音频…',
            onTap: _pickFile,
          ),
        ],
      ),
    );
  }

  BoxDecoration _cardDecoration({double radius = 20}) {
    return BoxDecoration(
      borderRadius: BorderRadius.circular(radius),
      gradient: const LinearGradient(
        begin: Alignment.topLeft,
        end: Alignment.bottomRight,
        colors: <Color>[
          SpectrumPalette.cardFillTop,
          SpectrumPalette.cardFillBottom,
        ],
      ),
      border: Border.all(color: SpectrumPalette.cardBorder),
      boxShadow: const <BoxShadow>[
        BoxShadow(
          color: Color(0x40000000),
          blurRadius: 24,
          offset: Offset(0, 10),
        ),
      ],
    );
  }

  Widget _buildNowPlayingCard() {
    return Container(
      padding: const EdgeInsets.fromLTRB(20, 18, 20, 16),
      decoration: _cardDecoration(),
      child: Column(
        children: <Widget>[
          Row(
            children: <Widget>[
              const _Pill(
                label: 'NOW PLAYING',
                icon: Icons.auto_awesome_rounded,
                color: SpectrumPalette.cyan,
              ),
              const Spacer(),
              _StatusDot(color: _stateColor, label: _stateText),
            ],
          ),
          const SizedBox(height: 14),
          _AlbumDisc(angle: _discAngle, frame: _frame, size: 208),
          const SizedBox(height: 14),
          Text(
            _title,
            key: const ValueKey<String>('track-title'),
            maxLines: 1,
            overflow: TextOverflow.ellipsis,
            textAlign: TextAlign.center,
            style: const TextStyle(
              fontSize: 21,
              fontWeight: FontWeight.w700,
              color: SpectrumPalette.textPrimary,
              letterSpacing: 0.3,
            ),
          ),
          const SizedBox(height: 4),
          Text(
            _artistLine,
            key: const ValueKey<String>('track-artist'),
            maxLines: 1,
            overflow: TextOverflow.ellipsis,
            style: const TextStyle(
              fontSize: 12.5,
              color: SpectrumPalette.textSecondary,
              letterSpacing: 0.6,
            ),
          ),
          if (_error.isNotEmpty)
            Padding(
              padding: const EdgeInsets.only(top: 6),
              child: Text(
                _error,
                maxLines: 2,
                overflow: TextOverflow.ellipsis,
                style: const TextStyle(
                  fontSize: 11,
                  color: SpectrumPalette.danger,
                ),
              ),
            ),
          const SizedBox(height: 12),
          _buildProgressSection(),
          const SizedBox(height: 8),
          _buildTransport(),
          const SizedBox(height: 6),
          _buildVolumeRow(),
          const SizedBox(height: 8),
          Expanded(child: _buildPlaylist()),
        ],
      ),
    );
  }

  Widget _buildProgressSection() {
    return ValueListenableBuilder<AudioFrame>(
      valueListenable: _frame,
      builder: (BuildContext context, AudioFrame frame, Widget? _) {
        final double duration = frame.durationMs > 0 ? frame.durationMs : 0.0;
        final double rawPosition = (_dragPositionMs ?? frame.positionMs)
            .clamp(0.0, duration > 0 ? duration : 1.0)
            .toDouble();
        final double fraction = duration > 0
            ? (rawPosition / duration).clamp(0.0, 1.0)
            : 0.0;
        return Column(
          children: <Widget>[
            _GlowSlider(
              key: const ValueKey<String>('progress-slider'),
              value: fraction,
              gradient: SpectrumPalette.neonGradient,
              onChanged: (double value) {
                if (duration <= 0) return;
                setState(() {
                  _dragPositionMs = value * duration;
                });
              },
              onChangeEnd: (double value) {
                if (duration <= 0) return;
                unawaited(_seekTo(value * duration));
              },
            ),
            const SizedBox(height: 4),
            Row(
              children: <Widget>[
                Text(
                  formatAudioTime(rawPosition),
                  style: const TextStyle(
                    fontSize: 11.5,
                    color: SpectrumPalette.textSecondary,
                    fontFeatures: <FontFeature>[FontFeature.tabularFigures()],
                  ),
                ),
                const Spacer(),
                Text(
                  formatAudioTime(duration),
                  style: const TextStyle(
                    fontSize: 11.5,
                    color: SpectrumPalette.textMuted,
                    fontFeatures: <FontFeature>[FontFeature.tabularFigures()],
                  ),
                ),
              ],
            ),
          ],
        );
      },
    );
  }

  Widget _buildTransport() {
    final bool playing = _playbackState == 'playing';
    return Row(
      mainAxisAlignment: MainAxisAlignment.center,
      children: <Widget>[
        _RoundIconButton(
          key: const ValueKey<String>('loop-button'),
          icon: _loop ? Icons.repeat_one_rounded : Icons.repeat_rounded,
          tooltip: _loop ? '单曲循环：开' : '单曲循环：关',
          active: _loop,
          onTap: _toggleLoop,
        ),
        const SizedBox(width: 22),
        _PlayButton(
          key: const ValueKey<String>('play-pause-button'),
          playing: playing,
          busy: _busy,
          onTap: _togglePlayPause,
        ),
        const SizedBox(width: 22),
        _RoundIconButton(
          key: const ValueKey<String>('restart-button'),
          icon: Icons.replay_rounded,
          tooltip: '从头播放',
          onTap: _restart,
        ),
      ],
    );
  }

  Widget _buildVolumeRow() {
    final IconData icon;
    if (_volume <= 0.001) {
      icon = Icons.volume_off_rounded;
    } else if (_volume < 0.5) {
      icon = Icons.volume_down_rounded;
    } else {
      icon = Icons.volume_up_rounded;
    }
    return Row(
      children: <Widget>[
        Icon(icon, size: 18, color: SpectrumPalette.textSecondary),
        const SizedBox(width: 8),
        Expanded(
          child: _GlowSlider(
            key: const ValueKey<String>('volume-slider'),
            value: _volume,
            height: 16,
            gradient: const LinearGradient(
              colors: <Color>[SpectrumPalette.cyan, SpectrumPalette.violet],
            ),
            onChanged: (double value) {
              setState(() {
                _volume = value;
              });
            },
            onChangeEnd: _commitVolume,
          ),
        ),
        const SizedBox(width: 8),
        SizedBox(
          width: 36,
          child: Text(
            '${(_volume * 100).round()}%',
            textAlign: TextAlign.right,
            style: const TextStyle(
              fontSize: 11,
              color: SpectrumPalette.textMuted,
              fontFeatures: <FontFeature>[FontFeature.tabularFigures()],
            ),
          ),
        ),
      ],
    );
  }

  Widget _buildPlaylist() {
    return Column(
      crossAxisAlignment: CrossAxisAlignment.start,
      children: <Widget>[
        Row(
          children: const <Widget>[
            Icon(
              Icons.queue_music_rounded,
              size: 15,
              color: SpectrumPalette.textMuted,
            ),
            SizedBox(width: 6),
            Text(
              '播放列表',
              style: TextStyle(
                fontSize: 11.5,
                fontWeight: FontWeight.w600,
                color: SpectrumPalette.textMuted,
                letterSpacing: 1.2,
              ),
            ),
            Spacer(),
            Text(
              'PLAYLIST',
              style: TextStyle(
                fontSize: 9.5,
                color: SpectrumPalette.textMuted,
                letterSpacing: 1.6,
              ),
            ),
          ],
        ),
        const SizedBox(height: 6),
        Expanded(
          child: ListView(
            padding: EdgeInsets.zero,
            physics: const ClampingScrollPhysics(),
            children: <Widget>[
              _PlaylistTile(
                key: const ValueKey<String>('playlist-demo'),
                icon: Icons.music_note_rounded,
                title: kDemoAudioTitle,
                subtitle: 'Synthwave · 内置于资源 · 34s',
                selected: _isDemoTrack,
                playing: _isDemoTrack && _playbackState == 'playing',
                onTap: () => _loadDemo(autoPlay: true),
              ),
              if (_path.isNotEmpty && !_isDemoTrack)
                _PlaylistTile(
                  key: const ValueKey<String>('playlist-local'),
                  icon: Icons.audiotrack_rounded,
                  title: _title,
                  subtitle: '本地文件',
                  selected: true,
                  playing: _playbackState == 'playing',
                  onTap: () => _openPath(_path, autoPlay: true),
                ),
              _PlaylistTile(
                key: const ValueKey<String>('playlist-open'),
                icon: Icons.folder_open_rounded,
                title: '打开本地音频…',
                subtitle: 'MP3 · WAV · FLAC · OGG · M4A',
                selected: false,
                playing: false,
                onTap: _pickFile,
              ),
            ],
          ),
        ),
      ],
    );
  }

  Widget _buildVisualizerCard() {
    return Container(
      padding: const EdgeInsets.fromLTRB(18, 14, 18, 10),
      decoration: _cardDecoration(),
      child: Column(
        children: <Widget>[
          Row(
            children: <Widget>[
              const Icon(
                Icons.graphic_eq_rounded,
                size: 18,
                color: SpectrumPalette.cyan,
              ),
              const SizedBox(width: 8),
              const Text(
                '实时频谱',
                style: TextStyle(
                  fontSize: 14,
                  fontWeight: FontWeight.w700,
                  color: SpectrumPalette.textPrimary,
                ),
              ),
              const SizedBox(width: 8),
              const Text(
                'LIVE SPECTRUM · 30 Hz FFT (2048)',
                style: TextStyle(
                  fontSize: 10,
                  fontWeight: FontWeight.w600,
                  color: SpectrumPalette.textMuted,
                  letterSpacing: 1.3,
                ),
              ),
              const Spacer(),
              ValueListenableBuilder<AudioFrame>(
                valueListenable: _frame,
                builder: (BuildContext context, AudioFrame frame, Widget? _) {
                  return Row(
                    children: <Widget>[
                      _MetricChip(
                        label: 'LEVEL',
                        value: '${(frame.level * 100).round()}%',
                        color: SpectrumPalette.cyan,
                      ),
                      const SizedBox(width: 8),
                      _MetricChip(
                        label: 'BASS',
                        value: '${(frame.bass * 100).round()}%',
                        color: SpectrumPalette.pink,
                      ),
                      const SizedBox(width: 8),
                      _MetricChip(
                        label: 'POS',
                        value: formatAudioTime(frame.positionMs),
                        color: SpectrumPalette.amber,
                      ),
                    ],
                  );
                },
              ),
            ],
          ),
          const SizedBox(height: 8),
          Expanded(
            child: ClipRRect(
              borderRadius: BorderRadius.circular(14),
              child: RepaintBoundary(
                child: CustomPaint(
                  key: const ValueKey<String>('spectrum-canvas'),
                  painter: _SpectrumPainter(
                    frame: _frame,
                    time: _time,
                    smoother: _smoother,
                  ),
                  child: const SizedBox.expand(),
                ),
              ),
            ),
          ),
        ],
      ),
    );
  }

  Widget _buildLyricsCard() {
    return Container(
      decoration: _cardDecoration(),
      child: Column(
        children: <Widget>[
          Padding(
            padding: const EdgeInsets.fromLTRB(18, 12, 16, 6),
            child: Row(
              children: <Widget>[
                const Icon(
                  Icons.lyrics_rounded,
                  size: 18,
                  color: SpectrumPalette.violet,
                ),
                const SizedBox(width: 8),
                const Text(
                  '歌词',
                  style: TextStyle(
                    fontSize: 14,
                    fontWeight: FontWeight.w700,
                    color: SpectrumPalette.textPrimary,
                  ),
                ),
                const SizedBox(width: 8),
                const Text(
                  'LYRICS · SYNCED',
                  style: TextStyle(
                    fontSize: 10,
                    fontWeight: FontWeight.w600,
                    color: SpectrumPalette.textMuted,
                    letterSpacing: 1.3,
                  ),
                ),
                const Spacer(),
                _Pill(
                  label: _lyricsStatus.isEmpty ? 'LRC' : _lyricsStatus,
                  color: SpectrumPalette.violet,
                ),
              ],
            ),
          ),
          Expanded(
            child: _lines.isEmpty
                ? _buildEmptyLyrics()
                : ShaderMask(
                    // Soft fade at the top and bottom edges of the scrolling list.
                    blendMode: BlendMode.dstIn,
                    shaderCallback: (Rect bounds) => const LinearGradient(
                      begin: Alignment.topCenter,
                      end: Alignment.bottomCenter,
                      colors: <Color>[
                        Color(0x00FFFFFF),
                        Color(0xFFFFFFFF),
                        Color(0xFFFFFFFF),
                        Color(0x00FFFFFF),
                      ],
                      stops: <double>[0.0, 0.08, 0.90, 1.0],
                    ).createShader(bounds),
                    child: ListView.builder(
                      key: const ValueKey<String>('lyrics-list'),
                      controller: _lyricScroll,
                      padding: const EdgeInsets.fromLTRB(16, 2, 16, 14),
                      itemExtent: 76,
                      itemCount: _lines.length,
                      itemBuilder: (BuildContext context, int index) {
                        return _LyricLineTile(
                          key: ValueKey<String>('lyric-line-$index'),
                          line: _lines[index],
                          active: index == _activeLine,
                        );
                      },
                    ),
                  ),
          ),
        ],
      ),
    );
  }

  Widget _buildEmptyLyrics() {
    return Center(
      child: Column(
        mainAxisSize: MainAxisSize.min,
        children: const <Widget>[
          Icon(
            Icons.music_note_outlined,
            size: 30,
            color: SpectrumPalette.textMuted,
          ),
          SizedBox(height: 8),
          Text(
            '暂无歌词',
            style: TextStyle(
              fontSize: 14,
              fontWeight: FontWeight.w600,
              color: SpectrumPalette.textSecondary,
            ),
          ),
          SizedBox(height: 4),
          Text(
            '打开本地音频时会自动读取同名 .lrc 文件',
            style: TextStyle(fontSize: 11.5, color: SpectrumPalette.textMuted),
          ),
        ],
      ),
    );
  }
}

// ---------------------------------------------------------------------------
// Small UI pieces
// ---------------------------------------------------------------------------

class _InfoChip extends StatelessWidget {
  const _InfoChip({required this.icon, required this.label});

  final IconData icon;
  final String label;

  @override
  Widget build(BuildContext context) {
    return Container(
      padding: const EdgeInsets.symmetric(horizontal: 11, vertical: 7),
      decoration: BoxDecoration(
        color: Colors.white.withValues(alpha: 0.05),
        borderRadius: BorderRadius.circular(999),
        border: Border.all(color: Colors.white.withValues(alpha: 0.09)),
      ),
      child: Row(
        mainAxisSize: MainAxisSize.min,
        children: <Widget>[
          Icon(icon, size: 14, color: SpectrumPalette.cyan),
          const SizedBox(width: 6),
          Text(
            label,
            style: const TextStyle(
              fontSize: 11.5,
              color: SpectrumPalette.textSecondary,
              letterSpacing: 0.2,
            ),
          ),
        ],
      ),
    );
  }
}

class _ActionButton extends StatefulWidget {
  const _ActionButton({
    super.key,
    required this.icon,
    required this.label,
    required this.onTap,
  });

  final IconData icon;
  final String label;
  final VoidCallback onTap;

  @override
  State<_ActionButton> createState() => _ActionButtonState();
}

class _ActionButtonState extends State<_ActionButton> {
  bool _hovered = false;

  @override
  Widget build(BuildContext context) {
    return MouseRegion(
      cursor: SystemMouseCursors.click,
      onEnter: (_) => setState(() => _hovered = true),
      onExit: (_) => setState(() => _hovered = false),
      child: GestureDetector(
        onTap: widget.onTap,
        child: AnimatedContainer(
          duration: const Duration(milliseconds: 160),
          padding: const EdgeInsets.symmetric(horizontal: 14, vertical: 9),
          decoration: BoxDecoration(
            borderRadius: BorderRadius.circular(12),
            gradient: _hovered
                ? SpectrumPalette.neonGradient
                : const LinearGradient(
                    colors: <Color>[Color(0xFF25306B), Color(0xFF3A2A83)],
                  ),
            boxShadow: <BoxShadow>[
              BoxShadow(
                color: SpectrumPalette.violet.withValues(
                  alpha: _hovered ? 0.45 : 0.22,
                ),
                blurRadius: _hovered ? 18 : 10,
                spreadRadius: 0,
              ),
            ],
          ),
          child: Row(
            mainAxisSize: MainAxisSize.min,
            children: <Widget>[
              Icon(widget.icon, size: 16, color: Colors.white),
              const SizedBox(width: 7),
              Text(
                widget.label,
                style: const TextStyle(
                  fontSize: 12.5,
                  fontWeight: FontWeight.w600,
                  color: Colors.white,
                  letterSpacing: 0.3,
                ),
              ),
            ],
          ),
        ),
      ),
    );
  }
}

class _Pill extends StatelessWidget {
  const _Pill({required this.label, required this.color, this.icon});

  final String label;
  final Color color;
  final IconData? icon;

  @override
  Widget build(BuildContext context) {
    return Container(
      padding: const EdgeInsets.symmetric(horizontal: 9, vertical: 4),
      decoration: BoxDecoration(
        color: color.withValues(alpha: 0.13),
        borderRadius: BorderRadius.circular(999),
        border: Border.all(color: color.withValues(alpha: 0.35)),
      ),
      child: Row(
        mainAxisSize: MainAxisSize.min,
        children: <Widget>[
          if (icon != null) ...<Widget>[
            Icon(icon, size: 11, color: color),
            const SizedBox(width: 5),
          ],
          Text(
            label,
            style: TextStyle(
              fontSize: 9.5,
              fontWeight: FontWeight.w700,
              color: color,
              letterSpacing: 1.2,
            ),
          ),
        ],
      ),
    );
  }
}

class _StatusDot extends StatelessWidget {
  const _StatusDot({required this.color, required this.label});

  final Color color;
  final String label;

  @override
  Widget build(BuildContext context) {
    return Row(
      mainAxisSize: MainAxisSize.min,
      children: <Widget>[
        AnimatedContainer(
          duration: const Duration(milliseconds: 300),
          width: 8,
          height: 8,
          decoration: BoxDecoration(
            color: color,
            shape: BoxShape.circle,
            boxShadow: <BoxShadow>[
              BoxShadow(color: color.withValues(alpha: 0.7), blurRadius: 8),
            ],
          ),
        ),
        const SizedBox(width: 6),
        Text(
          label,
          key: const ValueKey<String>('playback-state-label'),
          style: TextStyle(fontSize: 11.5, color: color),
        ),
      ],
    );
  }
}

class _MetricChip extends StatelessWidget {
  const _MetricChip({
    required this.label,
    required this.value,
    required this.color,
  });

  final String label;
  final String value;
  final Color color;

  @override
  Widget build(BuildContext context) {
    return Container(
      padding: const EdgeInsets.symmetric(horizontal: 9, vertical: 4),
      decoration: BoxDecoration(
        color: Colors.white.withValues(alpha: 0.04),
        borderRadius: BorderRadius.circular(8),
        border: Border.all(color: Colors.white.withValues(alpha: 0.07)),
      ),
      child: Row(
        mainAxisSize: MainAxisSize.min,
        children: <Widget>[
          Container(
            width: 5,
            height: 5,
            decoration: BoxDecoration(color: color, shape: BoxShape.circle),
          ),
          const SizedBox(width: 5),
          Text(
            label,
            style: const TextStyle(
              fontSize: 9,
              fontWeight: FontWeight.w600,
              color: SpectrumPalette.textMuted,
              letterSpacing: 1.0,
            ),
          ),
          const SizedBox(width: 5),
          SizedBox(
            width: 38,
            child: Text(
              value,
              textAlign: TextAlign.right,
              style: const TextStyle(
                fontSize: 10.5,
                fontWeight: FontWeight.w700,
                color: SpectrumPalette.textPrimary,
                fontFeatures: <FontFeature>[FontFeature.tabularFigures()],
              ),
            ),
          ),
        ],
      ),
    );
  }
}

// ---------------------------------------------------------------------------
// Transport controls
// ---------------------------------------------------------------------------

class _RoundIconButton extends StatefulWidget {
  const _RoundIconButton({
    super.key,
    required this.icon,
    required this.tooltip,
    required this.onTap,
    this.active = false,
  });

  final IconData icon;
  final String tooltip;
  final VoidCallback onTap;
  final bool active;

  @override
  State<_RoundIconButton> createState() => _RoundIconButtonState();
}

class _RoundIconButtonState extends State<_RoundIconButton> {
  bool _hovered = false;

  @override
  Widget build(BuildContext context) {
    final bool highlight = widget.active || _hovered;
    return Tooltip(
      message: widget.tooltip,
      child: MouseRegion(
        cursor: SystemMouseCursors.click,
        onEnter: (_) => setState(() => _hovered = true),
        onExit: (_) => setState(() => _hovered = false),
        child: GestureDetector(
          onTap: widget.onTap,
          child: AnimatedContainer(
            duration: const Duration(milliseconds: 160),
            width: 42,
            height: 42,
            decoration: BoxDecoration(
              shape: BoxShape.circle,
              color: highlight
                  ? SpectrumPalette.violet.withValues(alpha: 0.22)
                  : Colors.white.withValues(alpha: 0.05),
              border: Border.all(
                color: highlight
                    ? SpectrumPalette.violet.withValues(alpha: 0.75)
                    : Colors.white.withValues(alpha: 0.1),
              ),
            ),
            child: Icon(
              widget.icon,
              size: 19,
              color: highlight
                  ? SpectrumPalette.textPrimary
                  : SpectrumPalette.textSecondary,
            ),
          ),
        ),
      ),
    );
  }
}

class _PlayButton extends StatefulWidget {
  const _PlayButton({
    super.key,
    required this.playing,
    required this.onTap,
    this.busy = false,
  });

  final bool playing;
  final bool busy;
  final VoidCallback onTap;

  @override
  State<_PlayButton> createState() => _PlayButtonState();
}

class _PlayButtonState extends State<_PlayButton> {
  bool _hovered = false;

  @override
  Widget build(BuildContext context) {
    return Tooltip(
      message: widget.playing ? '暂停' : '播放',
      child: MouseRegion(
        cursor: SystemMouseCursors.click,
        onEnter: (_) => setState(() => _hovered = true),
        onExit: (_) => setState(() => _hovered = false),
        child: GestureDetector(
          onTap: widget.onTap,
          child: AnimatedContainer(
            duration: const Duration(milliseconds: 180),
            width: 64,
            height: 64,
            decoration: BoxDecoration(
              shape: BoxShape.circle,
              gradient: const LinearGradient(
                begin: Alignment.topLeft,
                end: Alignment.bottomRight,
                colors: <Color>[
                  SpectrumPalette.cyan,
                  SpectrumPalette.indigo,
                  SpectrumPalette.violet,
                  SpectrumPalette.pink,
                ],
              ),
              boxShadow: <BoxShadow>[
                BoxShadow(
                  color: SpectrumPalette.violet.withValues(
                    alpha: _hovered ? 0.65 : 0.42,
                  ),
                  blurRadius: _hovered ? 28 : 20,
                  spreadRadius: 1,
                ),
              ],
            ),
            child: Icon(
              widget.playing ? Icons.pause_rounded : Icons.play_arrow_rounded,
              size: 34,
              color: Colors.white,
            ),
          ),
        ),
      ),
    );
  }
}

// ---------------------------------------------------------------------------
// Album disc (vinyl + synthwave label)
// ---------------------------------------------------------------------------

class _AlbumDisc extends StatelessWidget {
  const _AlbumDisc({
    required this.angle,
    required this.frame,
    required this.size,
  });

  final ValueNotifier<double> angle;
  final ValueNotifier<AudioFrame> frame;
  final double size;

  @override
  Widget build(BuildContext context) {
    return SizedBox(
      width: size,
      height: size,
      child: RepaintBoundary(
        child: AnimatedBuilder(
          animation: Listenable.merge(<Listenable>[angle, frame]),
          builder: (BuildContext context, Widget? _) {
            return CustomPaint(
              painter: _DiscPainter(
                angle: angle.value,
                bass: frame.value.bass,
                level: frame.value.level,
                playing: frame.value.state == 'playing',
              ),
              child: const SizedBox.expand(),
            );
          },
        ),
      ),
    );
  }
}

class _DiscPainter extends CustomPainter {
  const _DiscPainter({
    required this.angle,
    required this.bass,
    required this.level,
    required this.playing,
  });

  final double angle;
  final double bass;
  final double level;
  final bool playing;

  @override
  void paint(Canvas canvas, Size size) {
    final Offset center = Offset(size.width / 2, size.height / 2);
    final double radius = math.min(size.width, size.height) / 2 - 12;
    if (radius <= 0) return;

    // Neon aura reacting to bass.
    canvas.drawCircle(
      center,
      radius + 5,
      Paint()
        ..color = SpectrumPalette.violet.withValues(
          alpha: 0.20 + bass * 0.40,
        )
        ..maskFilter = const MaskFilter.blur(BlurStyle.normal, 16),
    );

    canvas.save();
    canvas.translate(center.dx, center.dy);
    final double pulse = 1.0 + bass * 0.035;
    canvas.scale(pulse);

    // Vinyl body.
    canvas.drawCircle(
      Offset.zero,
      radius,
      Paint()
        ..shader = const RadialGradient(
          colors: <Color>[
            Color(0xFF241F38),
            Color(0xFF100D1C),
            Color(0xFF1B1729),
          ],
          stops: <double>[0.0, 0.6, 1.0],
        ).createShader(Rect.fromCircle(center: Offset.zero, radius: radius)),
    );

    // Static light glints (do not rotate with the disc).
    final Paint glint = Paint()
      ..style = PaintingStyle.stroke
      ..strokeCap = StrokeCap.round
      ..strokeWidth = 2.4;
    glint.color = Colors.white.withValues(alpha: 0.10);
    canvas.drawArc(
      Rect.fromCircle(center: Offset.zero, radius: radius * 0.88),
      -1.15,
      0.42,
      false,
      glint,
    );
    canvas.drawArc(
      Rect.fromCircle(center: Offset.zero, radius: radius * 0.88),
      2.0,
      0.30,
      false,
      glint,
    );

    canvas.rotate(angle);

    // Grooves.
    final Paint groove = Paint()
      ..style = PaintingStyle.stroke
      ..strokeWidth = 1.1
      ..color = Colors.white.withValues(alpha: 0.055);
    for (int i = 0; i < 6; i++) {
      final double r = radius * (0.76 + i * 0.037);
      canvas.drawCircle(Offset.zero, r, groove);
    }
    final Paint grooveLight = Paint()
      ..style = PaintingStyle.stroke
      ..strokeWidth = 0.9
      ..color = Colors.white.withValues(alpha: 0.10);
    canvas.drawCircle(Offset.zero, radius * 0.955, grooveLight);

    // Label artwork: synthwave sun over a perspective grid, clipped to circle.
    final double labelRadius = radius * 0.635;
    canvas.save();
    canvas.clipPath(
      Path()
        ..addOval(
          Rect.fromCircle(center: Offset.zero, radius: labelRadius),
        ),
    );

    final Rect labelRect = Rect.fromCircle(
      center: Offset.zero,
      radius: labelRadius,
    );
    canvas.drawRect(
      labelRect,
      Paint()
        ..shader = const LinearGradient(
          begin: Alignment.topCenter,
          end: Alignment.bottomCenter,
          colors: <Color>[
            Color(0xFF160D3B),
            Color(0xFF4B1D7A),
            Color(0xFFC0269B),
            Color(0xFFF77062),
          ],
          stops: <double>[0.0, 0.45, 0.78, 1.0],
        ).createShader(labelRect),
    );

    // Stars in the sky band.
    final Paint star = Paint()..color = Colors.white.withValues(alpha: 0.7);
    const List<Offset> stars = <Offset>[
      Offset(-0.55, -0.62),
      Offset(-0.30, -0.74),
      Offset(0.18, -0.66),
      Offset(0.48, -0.55),
      Offset(0.62, -0.32),
      Offset(-0.66, -0.30),
    ];
    for (final Offset s in stars) {
      canvas.drawCircle(
        Offset(s.dx * labelRadius, s.dy * labelRadius),
        labelRadius * 0.022,
        star,
      );
    }

    // Sun.
    final Offset sunCenter = Offset(0, -labelRadius * 0.16);
    final double sunRadius = labelRadius * 0.38;
    final Rect sunRect = Rect.fromCircle(center: sunCenter, radius: sunRadius);
    canvas.save();
    canvas.clipPath(Path()..addOval(sunRect));
    canvas.drawRect(
      sunRect,
      Paint()
        ..shader = const LinearGradient(
          begin: Alignment.topCenter,
          end: Alignment.bottomCenter,
          colors: <Color>[
            Color(0xFFFFE66D),
            Color(0xFFFFA45B),
            Color(0xFFFF4E8B),
          ],
        ).createShader(sunRect),
    );
    // Horizontal cut-out stripes across the lower half of the sun.
    final Paint stripe = Paint()..color = const Color(0xFF56208A);
    for (int i = 0; i < 5; i++) {
      final double y = sunCenter.dy + sunRadius * (0.05 + i * 0.19);
      final double h = sunRadius * (0.035 + i * 0.022);
      canvas.drawRect(
        Rect.fromLTWH(
          sunCenter.dx - sunRadius,
          y,
          sunRadius * 2,
          h,
        ),
        stripe,
      );
    }
    canvas.restore();

    // Horizon and mountains.
    final double horizonY = labelRadius * 0.24;
    final Path mountains = Path()
      ..moveTo(-labelRadius, horizonY)
      ..lineTo(-labelRadius * 0.62, horizonY - labelRadius * 0.16)
      ..lineTo(-labelRadius * 0.36, horizonY - labelRadius * 0.02)
      ..lineTo(-labelRadius * 0.08, horizonY - labelRadius * 0.22)
      ..lineTo(labelRadius * 0.18, horizonY - labelRadius * 0.05)
      ..lineTo(labelRadius * 0.48, horizonY - labelRadius * 0.19)
      ..lineTo(labelRadius, horizonY - labelRadius * 0.03)
      ..lineTo(labelRadius, labelRadius)
      ..lineTo(-labelRadius, labelRadius)
      ..close();
    canvas.drawPath(mountains, Paint()..color = const Color(0xFF150A2C));

    // Glowing horizon line.
    canvas.drawLine(
      Offset(-labelRadius, horizonY + labelRadius * 0.02),
      Offset(labelRadius, horizonY + labelRadius * 0.02),
      Paint()
        ..color = SpectrumPalette.pink.withValues(alpha: 0.9)
        ..strokeWidth = labelRadius * 0.025
        ..maskFilter = MaskFilter.blur(BlurStyle.normal, labelRadius * 0.04),
    );

    // Perspective grid on the floor.
    final Paint gridPaint = Paint()
      ..color = SpectrumPalette.cyan.withValues(alpha: 0.55)
      ..strokeWidth = labelRadius * 0.018;
    final double floorTop = horizonY + labelRadius * 0.05;
    for (int i = -5; i <= 5; i++) {
      canvas.drawLine(
        Offset(0, floorTop),
        Offset(i * labelRadius * 0.34, labelRadius * 1.05),
        gridPaint,
      );
    }
    for (int i = 0; i < 5; i++) {
      final double t = i / 4.0;
      final double y = floorTop + (labelRadius - floorTop) * (t * t * 0.9 + 0.05);
      canvas.drawLine(
        Offset(-labelRadius, y),
        Offset(labelRadius, y),
        gridPaint,
      );
    }
    canvas.restore();

    // Label rim and spindle hole.
    canvas.drawCircle(
      Offset.zero,
      labelRadius,
      Paint()
        ..style = PaintingStyle.stroke
        ..strokeWidth = 1.4
        ..color = Colors.white.withValues(alpha: 0.22),
    );
    canvas.drawCircle(
      Offset.zero,
      radius * 0.055,
      Paint()..color = const Color(0xFF05040C),
    );
    canvas.drawCircle(
      Offset.zero,
      radius * 0.075,
      Paint()
        ..style = PaintingStyle.stroke
        ..strokeWidth = 1.2
        ..color = Colors.white.withValues(alpha: 0.25),
    );
    canvas.restore();

    // Thin outer rim.
    canvas.drawCircle(
      center,
      radius,
      Paint()
        ..style = PaintingStyle.stroke
        ..strokeWidth = 1.2
        ..color = Colors.white.withValues(alpha: 0.12),
    );
  }

  @override
  bool shouldRepaint(covariant _DiscPainter oldDelegate) {
    return oldDelegate.angle != angle ||
        oldDelegate.bass != bass ||
        oldDelegate.level != level ||
        oldDelegate.playing != playing;
  }
}

// ---------------------------------------------------------------------------
// Glow slider (progress + volume)
// ---------------------------------------------------------------------------

class _GlowSlider extends StatefulWidget {
  const _GlowSlider({
    super.key,
    required this.value,
    this.onChanged,
    this.onChangeEnd,
    this.height = 18,
    this.gradient,
  });

  final double value;
  final ValueChanged<double>? onChanged;
  final ValueChanged<double>? onChangeEnd;
  final double height;
  final Gradient? gradient;

  @override
  State<_GlowSlider> createState() => _GlowSliderState();
}

class _GlowSliderState extends State<_GlowSlider> {
  double? _dragValue;

  double get _shown => (_dragValue ?? widget.value).clamp(0.0, 1.0);

  void _report(Offset local, double width, {required bool ended}) {
    if (width <= 0) return;
    final double v = (local.dx / width).clamp(0.0, 1.0);
    setState(() {
      _dragValue = ended ? null : v;
    });
    widget.onChanged?.call(v);
    if (ended) widget.onChangeEnd?.call(v);
  }

  void _finish() {
    final double? pending = _dragValue;
    if (pending == null) return;
    setState(() {
      _dragValue = null;
    });
    widget.onChangeEnd?.call(pending);
  }

  @override
  Widget build(BuildContext context) {
    return LayoutBuilder(
      builder: (BuildContext context, BoxConstraints constraints) {
        final double width = constraints.maxWidth;
        return MouseRegion(
          cursor: SystemMouseCursors.click,
          child: GestureDetector(
            behavior: HitTestBehavior.opaque,
            onTapDown: (TapDownDetails details) {
              _report(details.localPosition, width, ended: true);
            },
            onHorizontalDragStart: (DragStartDetails details) {
              _report(details.localPosition, width, ended: false);
            },
            onHorizontalDragUpdate: (DragUpdateDetails details) {
              _report(details.localPosition, width, ended: false);
            },
            onHorizontalDragEnd: (_) => _finish(),
            onHorizontalDragCancel: _finish,
            child: SizedBox(
              height: widget.height,
              width: width,
              child: CustomPaint(
                painter: _GlowSliderPainter(
                  value: _shown,
                  gradient: widget.gradient,
                ),
              ),
            ),
          ),
        );
      },
    );
  }
}

class _GlowSliderPainter extends CustomPainter {
  const _GlowSliderPainter({
    required this.value,
    required this.gradient,
  });

  final double value;
  final Gradient? gradient;

  static const Color _thumbRing = SpectrumPalette.cyan;

  @override
  void paint(Canvas canvas, Size size) {
    final double cy = size.height / 2;
    final double trackHeight = 4.0;
    final Rect trackRect = Rect.fromLTWH(0, cy - trackHeight / 2, size.width, trackHeight);
    canvas.drawRRect(
      RRect.fromRectAndRadius(trackRect, const Radius.circular(2)),
      Paint()..color = Colors.white.withValues(alpha: 0.10),
    );
    final double activeWidth = size.width * value;
    if (activeWidth > 0.5) {
      final Rect activeRect = Rect.fromLTWH(0, cy - trackHeight / 2, activeWidth, trackHeight);
      final Paint fill = Paint()
        ..shader = gradient?.createShader(Rect.fromLTWH(0, 0, size.width, size.height));
      if (gradient == null) fill.color = _thumbRing;
      canvas.drawRRect(
        RRect.fromRectAndRadius(activeRect, const Radius.circular(2)),
        fill,
      );
    }
    final Offset thumb = Offset(activeWidth.clamp(4.0, size.width - 4.0), cy);
    canvas.drawCircle(
      thumb,
      9,
      Paint()..color = _thumbRing.withValues(alpha: 0.28),
    );
    canvas.drawCircle(thumb, 5, Paint()..color = Colors.white);
    canvas.drawCircle(
      thumb,
      5,
      Paint()
        ..style = PaintingStyle.stroke
        ..strokeWidth = 1.2
        ..color = _thumbRing.withValues(alpha: 0.9),
    );
  }

  @override
  bool shouldRepaint(covariant _GlowSliderPainter oldDelegate) {
    return oldDelegate.value != value || oldDelegate.gradient != gradient;
  }
}

// ---------------------------------------------------------------------------
// Playlist tile & lyrics tile
// ---------------------------------------------------------------------------

class _PlaylistTile extends StatefulWidget {
  const _PlaylistTile({
    super.key,
    required this.icon,
    required this.title,
    required this.subtitle,
    required this.selected,
    required this.playing,
    required this.onTap,
  });

  final IconData icon;
  final String title;
  final String subtitle;
  final bool selected;
  final bool playing;
  final VoidCallback onTap;

  @override
  State<_PlaylistTile> createState() => _PlaylistTileState();
}

class _PlaylistTileState extends State<_PlaylistTile> {
  bool _hovered = false;

  @override
  Widget build(BuildContext context) {
    final Color accent = widget.selected
        ? SpectrumPalette.cyan
        : SpectrumPalette.textMuted;
    return MouseRegion(
      cursor: SystemMouseCursors.click,
      onEnter: (_) => setState(() => _hovered = true),
      onExit: (_) => setState(() => _hovered = false),
      child: GestureDetector(
        onTap: widget.onTap,
        child: AnimatedContainer(
          duration: const Duration(milliseconds: 160),
          margin: const EdgeInsets.only(bottom: 7),
          padding: const EdgeInsets.symmetric(horizontal: 10, vertical: 8),
          decoration: BoxDecoration(
            borderRadius: BorderRadius.circular(12),
            color: widget.selected
                ? SpectrumPalette.cyan.withValues(alpha: 0.10)
                : (_hovered
                      ? Colors.white.withValues(alpha: 0.06)
                      : Colors.white.withValues(alpha: 0.03)),
            border: Border.all(
              color: widget.selected
                  ? SpectrumPalette.cyan.withValues(alpha: 0.45)
                  : Colors.white.withValues(alpha: 0.06),
            ),
          ),
          child: Row(
            children: <Widget>[
              Container(
                width: 30,
                height: 30,
                decoration: BoxDecoration(
                  borderRadius: BorderRadius.circular(9),
                  color: accent.withValues(alpha: 0.16),
                ),
                child: Icon(widget.icon, size: 16, color: accent),
              ),
              const SizedBox(width: 9),
              Expanded(
                child: Column(
                  crossAxisAlignment: CrossAxisAlignment.start,
                  mainAxisSize: MainAxisSize.min,
                  children: <Widget>[
                    Text(
                      widget.title,
                      maxLines: 1,
                      overflow: TextOverflow.ellipsis,
                      style: TextStyle(
                        fontSize: 12.5,
                        fontWeight: FontWeight.w600,
                        color: widget.selected
                            ? SpectrumPalette.textPrimary
                            : SpectrumPalette.textSecondary,
                      ),
                    ),
                    const SizedBox(height: 1),
                    Text(
                      widget.subtitle,
                      maxLines: 1,
                      overflow: TextOverflow.ellipsis,
                      style: const TextStyle(
                        fontSize: 10,
                        color: SpectrumPalette.textMuted,
                      ),
                    ),
                  ],
                ),
              ),
              if (widget.playing)
                const Padding(
                  padding: EdgeInsets.only(left: 6),
                  child: Icon(
                    Icons.graphic_eq_rounded,
                    size: 16,
                    color: SpectrumPalette.cyan,
                  ),
                ),
            ],
          ),
        ),
      ),
    );
  }
}

class _LyricLineTile extends StatelessWidget {
  const _LyricLineTile({
    super.key,
    required this.line,
    required this.active,
  });

  final LrcLine line;
  final bool active;

  @override
  Widget build(BuildContext context) {
    return SizedBox(
      height: 76,
      child: Row(
        crossAxisAlignment: CrossAxisAlignment.center,
        children: <Widget>[
          AnimatedContainer(
            duration: const Duration(milliseconds: 240),
            curve: Curves.easeOut,
            width: 3,
            height: active ? 34 : 10,
            decoration: BoxDecoration(
              borderRadius: BorderRadius.circular(2),
              gradient: active ? SpectrumPalette.neonGradient : null,
              color: active
                  ? null
                  : Colors.white.withValues(alpha: 0.10),
            ),
          ),
          const SizedBox(width: 12),
          Expanded(
            child: Column(
              mainAxisAlignment: MainAxisAlignment.center,
              crossAxisAlignment: CrossAxisAlignment.start,
              children: <Widget>[
                if (active)
                  ShaderMask(
                    blendMode: BlendMode.srcIn,
                    shaderCallback: (Rect bounds) =>
                        SpectrumPalette.neonGradient.createShader(bounds),
                    child: Text(
                      line.text,
                      maxLines: 1,
                      overflow: TextOverflow.ellipsis,
                      style: const TextStyle(
                        fontSize: 19,
                        fontWeight: FontWeight.w700,
                        color: Colors.white,
                        letterSpacing: 0.3,
                      ),
                    ),
                  )
                else
                  Text(
                    line.text,
                    maxLines: 1,
                    overflow: TextOverflow.ellipsis,
                    style: TextStyle(
                      fontSize: 16,
                      fontWeight: FontWeight.w500,
                      color: Colors.white.withValues(alpha: 0.42),
                    ),
                  ),
                if (line.translation.isNotEmpty) ...<Widget>[
                  const SizedBox(height: 3),
                  Text(
                    line.translation,
                    maxLines: 1,
                    overflow: TextOverflow.ellipsis,
                    style: TextStyle(
                      fontSize: active ? 12.5 : 11.5,
                      color: active
                          ? SpectrumPalette.textSecondary
                          : Colors.white.withValues(alpha: 0.26),
                    ),
                  ),
                ],
              ],
            ),
          ),
        ],
      ),
    );
  }
}

// ---------------------------------------------------------------------------
// Backdrop (gradient + stars, static)
// ---------------------------------------------------------------------------

class _BackdropPainter extends CustomPainter {
  const _BackdropPainter();

  @override
  void paint(Canvas canvas, Size size) {
    final Rect rect = Offset.zero & size;
    canvas.drawRect(
      rect,
      Paint()
        ..shader = const LinearGradient(
          begin: Alignment.topCenter,
          end: Alignment.bottomCenter,
          colors: <Color>[
            SpectrumPalette.bgTop,
            SpectrumPalette.bgMid,
            SpectrumPalette.bgBottom,
          ],
          stops: <double>[0.0, 0.55, 1.0],
        ).createShader(rect),
    );

    final Paint glow = Paint()
      ..shader = RadialGradient(
        colors: <Color>[
          SpectrumPalette.violet.withValues(alpha: 0.16),
          Colors.transparent,
        ],
      ).createShader(
        Rect.fromCircle(
          center: Offset(size.width * 0.72, size.height * 0.18),
          radius: size.width * 0.45,
        ),
      );
    canvas.drawRect(rect, glow);

    final math.Random rng = math.Random(42);
    final Paint star = Paint();
    for (int i = 0; i < 70; i++) {
      final double x = rng.nextDouble() * size.width;
      final double y = rng.nextDouble() * size.height * 0.62;
      final double r = rng.nextDouble() * 1.1 + 0.3;
      star.color = Colors.white.withValues(
        alpha: 0.08 + rng.nextDouble() * 0.20,
      );
      canvas.drawCircle(Offset(x, y), r, star);
    }
  }

  @override
  bool shouldRepaint(covariant _BackdropPainter oldDelegate) => false;
}

// ---------------------------------------------------------------------------
// Spectrum visualizer (bars + reflection + particles + frequency labels)
// ---------------------------------------------------------------------------

class _Particle {
  const _Particle({
    required this.x,
    required this.y,
    required this.speed,
    required this.size,
    required this.phase,
    required this.colorT,
    required this.alpha,
  });

  final double x;
  final double y;
  final double speed;
  final double size;
  final double phase;
  final double colorT;
  final double alpha;
}

class _SpectrumPainter extends CustomPainter {
  _SpectrumPainter({
    required this.frame,
    required this.time,
    required this.smoother,
  }) : super(repaint: Listenable.merge(<Listenable>[frame, time]));

  final ValueNotifier<AudioFrame> frame;
  final ValueNotifier<double> time;
  final BandSmoother smoother;

  static final List<_Particle> _particles = _makeParticles();
  static final Map<String, TextPainter> _labelCache = <String, TextPainter>{};

  static List<_Particle> _makeParticles() {
    final math.Random rng = math.Random(7);
    return List<_Particle>.generate(72, (int i) {
      return _Particle(
        x: 0.04 + rng.nextDouble() * 0.92,
        y: rng.nextDouble(),
        speed: 0.045 + rng.nextDouble() * 0.11,
        size: 0.8 + rng.nextDouble() * 2.1,
        phase: rng.nextDouble() * math.pi * 2,
        colorT: rng.nextDouble(),
        alpha: 0.35 + rng.nextDouble() * 0.65,
      );
    });
  }

  static TextPainter _labelPainter(String text) {
    return _labelCache.putIfAbsent(text, () {
      final TextPainter painter = TextPainter(
        text: TextSpan(
          text: text,
          style: TextStyle(
            fontSize: 10,
            fontWeight: FontWeight.w500,
            color: Colors.white.withValues(alpha: 0.34),
            letterSpacing: 0.4,
          ),
        ),
        textDirection: TextDirection.ltr,
      )..layout();
      return painter;
    });
  }

  @override
  void paint(Canvas canvas, Size size) {
    if (size.width <= 0 || size.height <= 0) return;
    final AudioFrame f = frame.value;
    final double t = time.value;
    final double level = f.level.clamp(0.0, 1.0);
    final double bass = f.bass.clamp(0.0, 1.0);

    final double padX = 18.0;
    final double w = size.width;
    final double h = size.height;
    final double baseline = h * 0.58;
    final double maxBar = h * 0.46;
    final double usable = math.max(1.0, w - padX * 2);
    final double slot = usable / kSpectrumBandCount;
    final double barWidth = math.max(1.6, slot * 0.56);

    // Deep background inside the stage.
    final Rect stage = Offset.zero & size;
    canvas.drawRect(
      stage,
      Paint()
        ..shader = const LinearGradient(
          begin: Alignment.topCenter,
          end: Alignment.bottomCenter,
          colors: <Color>[
            Color(0xCC07081C),
            Color(0xCC0B0C28),
            Color(0xCC120A2E),
          ],
        ).createShader(stage),
    );

    // Bass-driven floor glow.
    canvas.drawRect(
      Rect.fromLTWH(0, baseline - maxBar * 0.4, w, h - (baseline - maxBar * 0.4)),
      Paint()
        ..shader = RadialGradient(
          radius: 0.85,
          colors: <Color>[
            SpectrumPalette.violet.withValues(alpha: 0.10 + bass * 0.22),
            SpectrumPalette.pink.withValues(alpha: 0.04 + bass * 0.08),
            Colors.transparent,
          ],
          stops: const <double>[0.0, 0.5, 1.0],
        ).createShader(
          Rect.fromCircle(
            center: Offset(w * 0.5, baseline + 10),
            radius: math.max(w, h) * 0.62,
          ),
        ),
    );

    // Horizontal guide lines.
    final Paint guide = Paint()
      ..color = Colors.white.withValues(alpha: 0.045)
      ..strokeWidth = 1.0;
    for (int i = 1; i <= 4; i++) {
      final double y = baseline - maxBar * (i / 4.0);
      canvas.drawLine(Offset(padX, y), Offset(w - padX, y), guide);
    }
    canvas.drawLine(
      Offset(padX, baseline),
      Offset(w - padX, baseline),
      Paint()
        ..color = Colors.white.withValues(alpha: 0.12)
        ..strokeWidth = 1.0,
    );

    // Floating neon particles.
    final double motion = 0.35 + level * 1.1 + bass * 0.6;
    for (final _Particle p in _particles) {
      double pos = (p.y - t * p.speed * motion) % 1.0;
      if (pos < 0) pos += 1.0;
      final double y = h * (0.94 - pos * 0.82);
      final double x =
          w * (p.x + math.sin(t * 0.55 + p.phase) * 0.022);
      final double alpha = ((0.16 + level * 0.45 + bass * 0.25) * p.alpha)
          .clamp(0.0, 1.0);
      final double radius = p.size * (0.8 + bass * 0.9) * (0.8 + level * 0.4);
      final Color color = bandColor(p.colorT);
      canvas.drawCircle(
        Offset(x, y),
        radius * 2.6,
        Paint()..color = color.withValues(alpha: alpha * 0.16),
      );
      canvas.drawCircle(
        Offset(x, y),
        radius,
        Paint()..color = color.withValues(alpha: alpha),
      );
    }

    // Mirrored bars with glow, gradients and reflections.
    final Paint glowPaint = Paint()..maskFilter = const MaskFilter.blur(BlurStyle.normal, 8);
    for (int i = 0; i < kSpectrumBandCount; i++) {
      final double v = smoother.display[i].clamp(0.0, 1.0);
      final double x = padX + i * slot + (slot - barWidth) / 2;
      final double barH = 2.0 + v * (maxBar - 2.0);
      final Color color = bandColor(i / (kSpectrumBandCount - 1));
      final Rect rect = Rect.fromLTWH(x, baseline - barH, barWidth, barH);
      final RRect rrect = RRect.fromRectAndRadius(
        rect,
        Radius.circular(barWidth / 2),
      );

      if (v > 0.02) {
        glowPaint.color = color.withValues(alpha: 0.20 + v * 0.30);
        canvas.drawRRect(rrect, glowPaint);
      }

      final Paint barPaint = Paint()
        ..shader = LinearGradient(
          begin: Alignment.topCenter,
          end: Alignment.bottomCenter,
          colors: <Color>[
            Color.lerp(Colors.white, color, 0.55)!,
            color,
            color.withValues(alpha: 0.82),
          ],
        ).createShader(rect);
      canvas.drawRRect(rrect, barPaint);

      // Bright cap.
      if (v > 0.04) {
        final Offset capCenter = Offset(x + barWidth / 2, baseline - barH + 1.2);
        canvas.drawCircle(
          capCenter,
          barWidth * 0.42,
          Paint()
            ..color = Colors.white.withValues(alpha: 0.55 + v * 0.4)
            ..maskFilter = const MaskFilter.blur(BlurStyle.normal, 2.2),
        );
      }

      // Reflection below the baseline.
      final double reflectH = barH * 0.55;
      final Rect reflectRect = Rect.fromLTWH(
        x,
        baseline + 2.0,
        barWidth,
        reflectH,
      );
      canvas.drawRRect(
        RRect.fromRectAndRadius(reflectRect, Radius.circular(barWidth / 2)),
        Paint()
          ..shader = LinearGradient(
            begin: Alignment.topCenter,
            end: Alignment.bottomCenter,
            colors: <Color>[
              color.withValues(alpha: 0.30 * (0.35 + v * 0.65)),
              color.withValues(alpha: 0.0),
            ],
          ).createShader(reflectRect),
      );
    }

    // Frequency labels along the bottom.
    const List<MapEntry<String, double>> tickLabels = <MapEntry<String, double>>[
      MapEntry<String, double>('60', 60),
      MapEntry<String, double>('150', 150),
      MapEntry<String, double>('400', 400),
      MapEntry<String, double>('1k', 1000),
      MapEntry<String, double>('2.5k', 2500),
      MapEntry<String, double>('6k', 6000),
      MapEntry<String, double>('14k', 14000),
    ];
    const double logMin = 30.0;
    const double logMax = 16000.0;
    for (final MapEntry<String, double> item in tickLabels) {
      final double frac =
          math.log(item.value / logMin) / math.log(logMax / logMin);
      final double x = (padX + frac * usable).clamp(padX, w - padX - 24);
      final TextPainter tp = _labelPainter('${item.key} Hz');
      tp.paint(canvas, Offset(x - tp.width / 2, h - 18));
    }

    // Sound level glow at the very top edge when loud.
    if (level > 0.05) {
      canvas.drawRect(
        Rect.fromLTWH(0, 0, w, 2),
        Paint()
          ..shader = LinearGradient(
            colors: <Color>[
              Colors.transparent,
              SpectrumPalette.cyan.withValues(alpha: level * 0.7),
              SpectrumPalette.pink.withValues(alpha: level * 0.7),
              Colors.transparent,
            ],
          ).createShader(Rect.fromLTWH(0, 0, w, 2)),
      );
    }
  }

  @override
  bool shouldRepaint(covariant _SpectrumPainter oldDelegate) => false;
}
