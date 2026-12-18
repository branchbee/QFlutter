import 'dart:async';

import 'package:flutter/services.dart';
import 'package:material_ui/material_ui.dart';
import 'package:qflutter_window/qflutter_window.dart';

/// Native telemetry reported by the host `qflutter/texture` plugin for one
/// external texture.
class TextureInfo {
  const TextureInfo({
    required this.textureId,
    required this.width,
    required this.height,
    required this.fps,
    required this.playing,
    required this.nativeFrames,
    required this.framesSubmitted,
    required this.framesUploaded,
    required this.glReady,
    required this.elapsedSeconds,
  });

  final int textureId;
  final int width;
  final int height;
  final int fps;
  final bool playing;

  /// Frames painted natively by QPainter.
  final int nativeFrames;

  /// Frames handed to `TextureManager::updateTexture()` (marked available).
  final int framesSubmitted;

  /// Frames actually uploaded into the GL texture on the raster thread.
  final int framesUploaded;

  /// Whether the raster thread has created the GL texture.
  final bool glReady;
  final double elapsedSeconds;

  factory TextureInfo.fromMap(Map<Object?, Object?> map) {
    int asInt(Object? value, [int fallback = 0]) {
      if (value is int) return value;
      if (value is num) return value.toInt();
      return fallback;
    }

    double asDouble(Object? value, [double fallback = 0]) {
      if (value is num) return value.toDouble();
      return fallback;
    }

    return TextureInfo(
      textureId: asInt(map['textureId'], -1),
      width: asInt(map['width']),
      height: asInt(map['height']),
      fps: asInt(map['fps']),
      playing: map['playing'] == true,
      nativeFrames: asInt(map['nativeFrames']),
      framesSubmitted: asInt(map['framesSubmitted']),
      framesUploaded: asInt(map['framesUploaded']),
      glReady: map['glReady'] == true,
      elapsedSeconds: asDouble(map['elapsedSeconds']),
    );
  }

  TextureInfo copyWith({bool? playing}) {
    return TextureInfo(
      textureId: textureId,
      width: width,
      height: height,
      fps: fps,
      playing: playing ?? this.playing,
      nativeFrames: nativeFrames,
      framesSubmitted: framesSubmitted,
      framesUploaded: framesUploaded,
      glReady: glReady,
      elapsedSeconds: elapsedSeconds,
    );
  }
}

/// Diagnostic page for QFlutter's external-texture pipeline.
///
/// The host renders an animated frame natively with QPainter into a
/// QImage(RGBA8888), hands it to `TextureManager` (GL upload on the raster
/// thread) and Flutter displays it with a plain [Texture] widget — no Flutter
/// image decoding or platform view is involved. The telemetry panel polls
/// `qflutter/texture.getInfo` so you can watch native frames and raster-thread
/// GL uploads advance while the texture is visible.
class TextureTestPage extends StatefulWidget {
  const TextureTestPage({super.key, required this.viewId});

  final int viewId;

  @override
  State<TextureTestPage> createState() => _TextureTestPageState();
}

class _TextureTestPageState extends State<TextureTestPage> {
  static const MethodChannel _channel = MethodChannel('qflutter/texture');
  static const List<int> _sizes = <int>[192, 256, 320];
  static const List<int> _fpsChoices = <int>[15, 30, 60];

  int _width = 256;
  int _height = 256;
  int _fps = 30;

  int? _textureId;
  TextureInfo? _info;
  String? _error;
  bool _busy = false;
  int _generation = 0;
  Timer? _pollTimer;

  @override
  void initState() {
    super.initState();
    unawaited(_createTexture());
  }

  @override
  void dispose() {
    _generation++;
    _stopPolling();
    final int? id = _textureId;
    if (id != null) {
      unawaited(_safeInvoke('destroyTexture', <String, Object?>{
        'textureId': id,
      }));
    }
    super.dispose();
  }

  Future<void> _safeInvoke(String method, [Map<String, Object?>? args]) async {
    try {
      await _channel.invokeMethod<Object?>(method, args);
    } catch (_) {
      // The host window/engine may already be gone while disposing.
    }
  }

  void _stopPolling() {
    _pollTimer?.cancel();
    _pollTimer = null;
  }

  void _startPolling() {
    _stopPolling();
    _pollTimer = Timer.periodic(
      const Duration(milliseconds: 400),
      (_) => unawaited(_pollOnce()),
    );
  }

  Future<void> _createTexture() async {
    final int gen = ++_generation;
    _stopPolling();
    final int? oldId = _textureId;
    if (mounted) {
      setState(() {
        _textureId = null;
        _info = null;
        _error = null;
        _busy = true;
      });
    }
    if (oldId != null) {
      await _safeInvoke('destroyTexture', <String, Object?>{
        'textureId': oldId,
      });
      if (!mounted || gen != _generation) return;
    }
    try {
      final Object? raw = await _channel.invokeMethod<Object?>(
        'createTexture',
        <String, Object?>{
          'width': _width,
          'height': _height,
          'fps': _fps,
          'playing': true,
        },
      );
      if (!mounted || gen != _generation) {
        // A newer create/destroy superseded us; release the orphaned texture.
        if (raw is Map) {
          final Object? staleId = raw['textureId'];
          if (staleId is num) {
            unawaited(_safeInvoke('destroyTexture', <String, Object?>{
              'textureId': staleId.toInt(),
            }));
          }
        }
        return;
      }
      final TextureInfo info = TextureInfo.fromMap(
        (raw as Map).cast<Object?, Object?>(),
      );
      setState(() {
        _info = info;
        _textureId = info.textureId;
        _busy = false;
        _error = null;
      });
      _startPolling();
    } catch (error) {
      if (!mounted || gen != _generation) return;
      setState(() {
        _busy = false;
        _error = '创建失败 / Create failed: $error';
      });
    }
  }

  Future<void> _pollOnce() async {
    final int? id = _textureId;
    if (id == null) return;
    try {
      final Object? raw = await _channel.invokeMethod<Object?>(
        'getInfo',
        <String, Object?>{'textureId': id},
      );
      if (!mounted || _textureId != id || raw is! Map) return;
      final TextureInfo info = TextureInfo.fromMap(raw.cast<Object?, Object?>());
      setState(() => _info = info);
    } catch (_) {
      // Texture is being recreated or the host is shutting down.
    }
  }

  Future<void> _togglePlay() async {
    final TextureInfo? info = _info;
    if (info == null || _busy) return;
    final bool target = !info.playing;
    try {
      await _channel.invokeMethod<Object?>(
        'setPlaying',
        <String, Object?>{'textureId': info.textureId, 'playing': target},
      );
      if (!mounted) return;
      setState(() => _info = _info?.copyWith(playing: target));
      unawaited(_pollOnce());
    } catch (error) {
      if (!mounted) return;
      ScaffoldMessenger.of(context).showSnackBar(
        SnackBar(content: Text('操作失败 / Operation failed: $error')),
      );
    }
  }

  Future<void> _applySettings({int? size, int? fps}) async {
    if (_busy) return;
    setState(() {
      if (size != null) {
        _width = size;
        _height = size;
      }
      if (fps != null) _fps = fps;
    });
    await _createTexture();
  }

  Future<void> _closeWindow() async {
    try {
      await QFlutterWindow.closeWindow(widget.viewId);
    } on QFlutterWindowException catch (error) {
      if (!mounted) return;
      ScaffoldMessenger.of(
        context,
      ).showSnackBar(SnackBar(content: Text(error.toString())));
    }
  }

  @override
  Widget build(BuildContext context) {
    final ColorScheme scheme = ColorScheme.fromSeed(seedColor: Colors.indigo);
    return MaterialApp(
      title: 'QFlutter Texture Test',
      debugShowCheckedModeBanner: false,
      theme: ThemeData(
        colorScheme: scheme,
        appBarTheme: AppBarTheme(
          backgroundColor: scheme.primary,
          foregroundColor: scheme.onPrimary,
        ),
        scaffoldBackgroundColor: Color.alphaBlend(
          scheme.primary.withValues(alpha: 0.05),
          scheme.surface,
        ),
      ),
      home: Builder(builder: _buildPage),
    );
  }

  Widget _buildPage(BuildContext context) {
    final ThemeData theme = Theme.of(context);
    return Scaffold(
      appBar: AppBar(title: Text('外部纹理测试 · View ${widget.viewId}')),
      body: SingleChildScrollView(
        padding: const EdgeInsets.all(20),
        child: Center(
          child: ConstrainedBox(
            constraints: const BoxConstraints(maxWidth: 900),
            child: LayoutBuilder(
              builder: (context, constraints) {
                final Widget preview = _buildPreview(theme);
                final Widget panel = _buildPanel(context);
                if (constraints.maxWidth < 620) {
                  return Column(
                    crossAxisAlignment: CrossAxisAlignment.start,
                    children: [
                      _buildHeader(theme),
                      const SizedBox(height: 16),
                      Center(child: preview),
                      const SizedBox(height: 16),
                      panel,
                    ],
                  );
                }
                return Column(
                  crossAxisAlignment: CrossAxisAlignment.start,
                  children: [
                    _buildHeader(theme),
                    const SizedBox(height: 16),
                    Row(
                      crossAxisAlignment: CrossAxisAlignment.start,
                      children: [
                        preview,
                        const SizedBox(width: 20),
                        Expanded(child: panel),
                      ],
                    ),
                  ],
                );
              },
            ),
          ),
        ),
      ),
    );
  }

  Widget _buildHeader(ThemeData theme) {
    return Column(
      crossAxisAlignment: CrossAxisAlignment.start,
      children: [
        Text('Qt 原生纹理 → Flutter Texture', style: theme.textTheme.headlineSmall),
        const SizedBox(height: 4),
        Text(
          'QPainter 渲染 QImage(RGBA8888) → TextureManager → OpenGL 外部纹理 → Flutter Texture 控件',
          style: theme.textTheme.bodySmall,
        ),
      ],
    );
  }

  Widget _buildPreview(ThemeData theme) {
    final ColorScheme scheme = theme.colorScheme;
    Widget content;
    if (_error != null) {
      content = Container(
        key: const ValueKey<String>('textureError'),
        color: scheme.errorContainer,
        padding: const EdgeInsets.all(16),
        child: Column(
          mainAxisAlignment: MainAxisAlignment.center,
          children: [
            Icon(Icons.error_outline, color: scheme.onErrorContainer, size: 36),
            const SizedBox(height: 8),
            Text(
              _error!,
              textAlign: TextAlign.center,
              style: TextStyle(color: scheme.onErrorContainer),
            ),
          ],
        ),
      );
    } else if (_textureId != null) {
      content = Texture(
        key: ValueKey<String>('nativeTexture:$_textureId'),
        textureId: _textureId!,
      );
    } else {
      content = Center(
        child: Column(
          mainAxisSize: MainAxisSize.min,
          children: const [
            SizedBox(
              width: 28,
              height: 28,
              child: CircularProgressIndicator(strokeWidth: 3),
            ),
            SizedBox(height: 12),
            Text('正在创建纹理… / Creating texture…'),
          ],
        ),
      );
    }

    return Container(
      width: 256,
      height: 256,
      decoration: BoxDecoration(
        color: scheme.surfaceContainerHighest,
        borderRadius: BorderRadius.circular(14),
        border: Border.all(color: scheme.outlineVariant),
        boxShadow: [
          BoxShadow(
            color: Colors.black.withValues(alpha: 0.12),
            blurRadius: 12,
            offset: const Offset(0, 4),
          ),
        ],
      ),
      clipBehavior: Clip.antiAlias,
      child: content,
    );
  }

  Widget _buildPanel(BuildContext context) {
    final ThemeData theme = Theme.of(context);
    final ColorScheme scheme = theme.colorScheme;
    final TextureInfo? info = _info;
    final bool playing = info?.playing ?? false;

    final List<Widget> controls = <Widget>[
      FilledButton.icon(
        key: const ValueKey<String>('togglePlay'),
        onPressed: info == null || _busy ? null : _togglePlay,
        icon: Icon(playing ? Icons.pause_rounded : Icons.play_arrow_rounded),
        label: Text(playing ? '暂停 Pause' : '播放 Play'),
      ),
      OutlinedButton.icon(
        key: const ValueKey<String>('recreate'),
        onPressed: _busy ? null : () => _createTexture(),
        icon: const Icon(Icons.refresh_rounded),
        label: const Text('重新创建 Recreate'),
      ),
      OutlinedButton.icon(
        onPressed: _closeWindow,
        icon: const Icon(Icons.close),
        label: const Text('关闭 Close'),
      ),
    ];

    return Column(
      crossAxisAlignment: CrossAxisAlignment.start,
      children: [
        Wrap(spacing: 8, runSpacing: 8, children: controls),
        const SizedBox(height: 16),
        Text('分辨率 / Resolution', style: theme.textTheme.labelLarge),
        const SizedBox(height: 6),
        Wrap(
          spacing: 8,
          children: [
            for (final int size in _sizes)
              ChoiceChip(
                key: ValueKey<String>('size:$size'),
                label: Text('$size'),
                selected: _width == size,
                onSelected: _busy
                    ? null
                    : (_) => unawaited(_applySettings(size: size)),
              ),
          ],
        ),
        const SizedBox(height: 10),
        Text('帧率 / FPS', style: theme.textTheme.labelLarge),
        const SizedBox(height: 6),
        Wrap(
          spacing: 8,
          children: [
            for (final int fps in _fpsChoices)
              ChoiceChip(
                key: ValueKey<String>('fps:$fps'),
                label: Text('$fps fps'),
                selected: _fps == fps,
                onSelected: _busy
                    ? null
                    : (_) => unawaited(_applySettings(fps: fps)),
              ),
          ],
        ),
        const SizedBox(height: 16),
        Card(
          margin: EdgeInsets.zero,
          elevation: 0,
          shape: RoundedRectangleBorder(
            borderRadius: BorderRadius.circular(12),
            side: BorderSide(color: scheme.outlineVariant),
          ),
          child: Padding(
            padding: const EdgeInsets.symmetric(horizontal: 12, vertical: 8),
            child: Column(
              children: [
                _infoRow('Texture ID', info == null ? '-' : '${info.textureId}',
                    keyName: 'textureId'),
                _infoRow(
                  '分辨率 / Size',
                  info == null ? '-' : '${info.width} × ${info.height}',
                  keyName: 'size',
                ),
                _infoRow('帧率 / FPS', info == null ? '-' : '${info.fps}',
                    keyName: 'fps'),
                _infoRow(
                  '状态 / State',
                  info == null
                      ? '-'
                      : (info.playing ? 'playing' : 'paused'),
                  keyName: 'state',
                ),
                _infoRow(
                  '原生帧 / Native frames',
                  info == null ? '-' : '${info.nativeFrames}',
                  keyName: 'nativeFrames',
                ),
                _infoRow(
                  '已提交 / Submitted',
                  info == null ? '-' : '${info.framesSubmitted}',
                  keyName: 'framesSubmitted',
                ),
                _infoRow(
                  'GL 上传 / GL uploads',
                  info == null ? '-' : '${info.framesUploaded}',
                  keyName: 'framesUploaded',
                ),
                _infoRow(
                  'GL 纹理 / GL texture',
                  info == null ? '-' : (info.glReady ? 'ready' : 'pending'),
                  keyName: 'glReady',
                ),
              ],
            ),
          ),
        ),
        const SizedBox(height: 12),
        Text(
          '原生帧由 QPainter 在 GUI 线程绘制；GL 上传在引擎光栅线程读取帧回调时完成。暂停后两者停止增长，但纹理保持显示最后一帧。',
          style: theme.textTheme.bodySmall,
        ),
      ],
    );
  }

  Widget _infoRow(String label, String value, {required String keyName}) {
    final ThemeData theme = Theme.of(context);
    final ColorScheme scheme = theme.colorScheme;
    return Padding(
      padding: const EdgeInsets.symmetric(vertical: 3),
      child: Row(
        children: [
          Expanded(child: Text(label, style: theme.textTheme.bodyMedium)),
          Text(
            value,
            key: ValueKey<String>('value:$keyName'),
            style: theme.textTheme.titleSmall?.copyWith(
              color: scheme.primary,
              fontWeight: FontWeight.w600,
            ),
          ),
        ],
      ),
    );
  }
}
