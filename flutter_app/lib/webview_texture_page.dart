import 'dart:async';

import 'package:flutter/gestures.dart';
import 'package:flutter/services.dart';
import 'package:material_ui/material_ui.dart';
import 'package:qflutter_window/qflutter_window.dart';

/// Native telemetry reported by the host `qflutter/webtexture` plugin for one
/// WebView2-backed external texture.
class WebTextureInfo {
  const WebTextureInfo({
    required this.textureId,
    required this.width,
    required this.height,
    required this.ready,
    required this.error,
    required this.errorDetail,
    required this.browserVersion,
    required this.sandboxFallback,
    required this.pixelFormat,
    required this.poolFrames,
    required this.framesSubmitted,
    required this.framesUploaded,
    required this.glReady,
    required this.lastReadbackUs,
    required this.averageReadbackUs,
    required this.fps,
  });

  final int textureId;
  final int width;
  final int height;

  /// True once the first navigation completed and frames are being submitted.
  final bool ready;
  final String error;
  final String errorDetail;
  final String browserVersion;

  /// True when the sandboxed renderer failed to start and the host recreated
  /// the WebView2 environment once with `--no-sandbox`.
  final bool sandboxFallback;

  /// `RGBA8`, `BGRA8` or empty before capture starts.
  final String pixelFormat;
  final int poolFrames;
  final int framesSubmitted;
  final int framesUploaded;
  final bool glReady;
  final int lastReadbackUs;
  final double averageReadbackUs;
  final double fps;

  factory WebTextureInfo.fromMap(Map<Object?, Object?> map) {
    int asInt(Object? value, [int fallback = 0]) {
      if (value is int) return value;
      if (value is num) return value.toInt();
      return fallback;
    }

    double asDouble(Object? value, [double fallback = 0]) {
      if (value is num) return value.toDouble();
      return fallback;
    }

    String asString(Object? value) => value is String ? value : '';

    return WebTextureInfo(
      textureId: asInt(map['textureId'], -1),
      width: asInt(map['width']),
      height: asInt(map['height']),
      ready: map['ready'] == true,
      error: asString(map['error']),
      errorDetail: asString(map['errorDetail']),
      browserVersion: asString(map['browserVersion']),
      sandboxFallback: map['sandboxFallback'] == true,
      pixelFormat: asString(map['pixelFormat']),
      poolFrames: asInt(map['poolFrames']),
      framesSubmitted: asInt(map['framesSubmitted']),
      framesUploaded: asInt(map['framesUploaded']),
      glReady: map['glReady'] == true,
      lastReadbackUs: asInt(map['lastReadbackUs']),
      averageReadbackUs: asDouble(map['averageReadbackUs']),
      fps: asDouble(map['fps']),
    );
  }
}

/// Homepage loaded by default when the WebView texture is created.
const String kWebViewHomeUrl = 'https://cn.bing.com/';

/// Demo page rendered inside the offscreen WebView2 instance: animated canvas,
/// a clickable counter and a scrollable list, with no external resources.
const String kWebViewDemoHtml = r'''<!DOCTYPE html>
<html lang="zh">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>QFlutter WebView Texture</title>
<style>
  * { box-sizing: border-box; }
  html, body { margin: 0; height: 100%; overflow: hidden; font-family: "Segoe UI", "Microsoft YaHei", sans-serif; }
  body { display: flex; flex-direction: column; background: #0b1020; color: #e8ecff; }
  header { padding: 12px 18px; background: linear-gradient(90deg, #4f46e5, #db2777); display: flex; align-items: center; gap: 12px; }
  header h1 { font-size: 16px; margin: 0; flex: 1; letter-spacing: 0.3px; }
  button { border: 0; border-radius: 8px; padding: 7px 14px; font-size: 13px; font-weight: 600; cursor: pointer; background: #fff; color: #312e81; }
  button:active { transform: translateY(1px); }
  main { flex: 1; display: flex; min-height: 0; }
  #stage { flex: 1; position: relative; min-width: 0; }
  canvas { width: 100%; height: 100%; display: block; }
  #side { width: 190px; padding: 12px; background: #111a33; display: flex; flex-direction: column; gap: 8px; min-height: 0; }
  #count { font-size: 34px; font-weight: 700; color: #fbbf24; line-height: 1; }
  #list { flex: 1; overflow-y: auto; border-top: 1px solid #2b3a66; padding-top: 8px; font-size: 12px; line-height: 1.7; }
  #list div:nth-child(odd) { color: #93c5fd; }
  .hint { font-size: 11px; color: #94a3b8; }
</style>
</head>
<body>
<header>
  <h1>WebView2 → DirectComposition → Windows.Graphics.Capture → Flutter Texture</h1>
  <button id="btn">Click me</button>
</header>
<main>
  <div id="stage"><canvas id="cv"></canvas></div>
  <aside id="side">
    <div class="hint">Clicks forwarded to the page</div>
    <div id="count">0</div>
    <button id="reset">Reset</button>
    <div id="list"></div>
  </aside>
</main>
<script>
(function () {
  var canvas = document.getElementById('cv');
  var ctx = canvas.getContext('2d');
  var countEl = document.getElementById('count');
  var list = document.getElementById('list');
  var clicks = 0;
  var t0 = performance.now();
  for (var i = 1; i <= 40; i++) {
    var row = document.createElement('div');
    row.textContent = 'Row ' + i + ' — scroll with the mouse wheel';
    list.appendChild(row);
  }
  document.getElementById('btn').addEventListener('click', function () {
    clicks++;
    countEl.textContent = String(clicks);
    document.title = 'clicks: ' + clicks;
  });
  document.getElementById('reset').addEventListener('click', function () {
    clicks = 0;
    countEl.textContent = '0';
    document.title = 'clicks: 0';
  });
  function resize() {
    var r = canvas.getBoundingClientRect();
    var dpr = window.devicePixelRatio || 1;
    canvas.width = Math.max(1, Math.round(r.width * dpr));
    canvas.height = Math.max(1, Math.round(r.height * dpr));
  }
  window.addEventListener('resize', resize);
  resize();
  function frame(now) {
    var t = (now - t0) / 1000;
    var w = canvas.width, h = canvas.height;
    var g = ctx.createLinearGradient(0, 0, w, h);
    g.addColorStop(0, '#1e1b4b');
    g.addColorStop(1, '#0f172a');
    ctx.fillStyle = g;
    ctx.fillRect(0, 0, w, h);
    for (var k = 0; k < 5; k++) {
      var cx = w * (0.5 + 0.36 * Math.cos(t * (0.5 + k * 0.17) + k * 1.3));
      var cy = h * (0.5 + 0.34 * Math.sin(t * (0.7 + k * 0.11) + k * 2.1));
      var rad = Math.min(w, h) * (0.10 + 0.035 * Math.sin(t * 2 + k));
      var hue = (k * 62 + t * 40) % 360;
      ctx.fillStyle = 'hsla(' + hue + ', 85%, 62%, 0.78)';
      ctx.beginPath();
      ctx.arc(cx, cy, rad, 0, Math.PI * 2);
      ctx.fill();
    }
    ctx.fillStyle = 'rgba(255,255,255,0.92)';
    ctx.font = '600 ' + Math.max(14, Math.round(h * 0.055)) + 'px "Segoe UI", sans-serif';
    ctx.fillText('t = ' + t.toFixed(2) + ' s', 18, h - 18);
    requestAnimationFrame(frame);
  }
  requestAnimationFrame(frame);
})();
</script>
</body>
</html>
''';

/// Diagnostic page for QFlutter's WebView2-backed external texture pipeline.
///
/// The host renders an offscreen WebView2 instance through DirectComposition,
/// captures it on the GPU with Windows.Graphics.Capture, reads the frame back
/// to RGBA8888 and publishes it through `TextureManager`. Flutter only draws a
/// plain [Texture] widget; mouse input on the preview is forwarded to the
/// WebView2 composition controller.
class WebViewTexturePage extends StatefulWidget {
  const WebViewTexturePage({super.key, required this.viewId});

  final int viewId;

  @override
  State<WebViewTexturePage> createState() => _WebViewTexturePageState();
}

class _WebViewTexturePageState extends State<WebViewTexturePage> {
  static const MethodChannel _channel = MethodChannel('qflutter/webtexture');
  static const List<Size> _sizes = <Size>[
    Size(960, 540),
    Size(1280, 720),
    Size(640, 360),
  ];

  final TextEditingController _urlController = TextEditingController(
    text: kWebViewHomeUrl,
  );

  int _width = 960;
  int _height = 540;

  int? _textureId;
  WebTextureInfo? _info;
  String? _error;
  bool _busy = false;
  int _generation = 0;
  Timer? _pollTimer;
  int _pressedButtons = 0;

  @override
  void initState() {
    super.initState();
    unawaited(_createTexture());
  }

  @override
  void dispose() {
    _generation++;
    _stopPolling();
    _urlController.dispose();
    final int? id = _textureId;
    if (id != null) {
      unawaited(_safeInvoke('destroyWebTexture', <String, Object?>{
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
      await _safeInvoke('destroyWebTexture', <String, Object?>{
        'textureId': oldId,
      });
      if (!mounted || gen != _generation) return;
    }
    try {
      final Object? raw = await _channel.invokeMethod<Object?>(
        'createWebTexture',
        <String, Object?>{
          'width': _width,
          'height': _height,
          'url': kWebViewHomeUrl,
        },
      );
      if (!mounted || gen != _generation) {
        // A newer create/destroy superseded us; release the orphaned texture.
        if (raw is Map) {
          final Object? staleId = raw['textureId'];
          if (staleId is num) {
            unawaited(_safeInvoke('destroyWebTexture', <String, Object?>{
              'textureId': staleId.toInt(),
            }));
          }
        }
        return;
      }
      final Map<Object?, Object?> map = (raw as Map).cast<Object?, Object?>();
      final int id = (map['textureId'] as num).toInt();
      setState(() {
        _textureId = id;
        _busy = false;
        _error = null;
      });
      await _pollOnce();
      if (!mounted || gen != _generation) return;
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
      final WebTextureInfo info = WebTextureInfo.fromMap(
        raw.cast<Object?, Object?>(),
      );
      setState(() => _info = info);
    } catch (_) {
      // Texture is being recreated or the host is shutting down.
    }
  }

  Future<void> _loadUrl() async {
    final int? id = _textureId;
    final String url = _urlController.text.trim();
    if (id == null || url.isEmpty) return;
    try {
      await _channel.invokeMethod<Object?>(
        'loadUrl',
        <String, Object?>{'textureId': id, 'url': url},
      );
      if (!mounted) return;
      setState(() {
        _info = _info == null ? null : _withReady(_info!, false);
      });
      await _pollOnce();
    } catch (error) {
      _showSnack('加载失败 / Load failed: $error');
    }
  }

  Future<void> _loadDemoHtml() async {
    final int? id = _textureId;
    if (id == null) return;
    try {
      await _channel.invokeMethod<Object?>(
        'loadHtml',
        <String, Object?>{'textureId': id, 'html': kWebViewDemoHtml},
      );
      if (!mounted) return;
      setState(() {
        _info = _info == null ? null : _withReady(_info!, false);
      });
      await _pollOnce();
    } catch (error) {
      _showSnack('加载失败 / Load failed: $error');
    }
  }

  WebTextureInfo _withReady(WebTextureInfo info, bool ready) {
    return WebTextureInfo(
      textureId: info.textureId,
      width: info.width,
      height: info.height,
      ready: ready,
      error: info.error,
      errorDetail: info.errorDetail,
      browserVersion: info.browserVersion,
      sandboxFallback: info.sandboxFallback,
      pixelFormat: info.pixelFormat,
      poolFrames: info.poolFrames,
      framesSubmitted: info.framesSubmitted,
      framesUploaded: info.framesUploaded,
      glReady: info.glReady,
      lastReadbackUs: info.lastReadbackUs,
      averageReadbackUs: info.averageReadbackUs,
      fps: info.fps,
    );
  }

  Future<void> _applySize(Size size) async {
    if (_busy) return;
    if (size.width.round() == _width && size.height.round() == _height) return;
    setState(() {
      _width = size.width.round();
      _height = size.height.round();
    });
    await _createTexture();
  }

  void _showSnack(String message) {
    if (!mounted) return;
    ScaffoldMessenger.of(context).showSnackBar(
      SnackBar(content: Text(message)),
    );
  }

  // --- Pointer forwarding --------------------------------------------------

  Offset _toTexturePixels(Offset local, Size displaySize) {
    final WebTextureInfo? info = _info;
    final int texW = info?.width ?? _width;
    final int texH = info?.height ?? _height;
    final double scaleX = displaySize.width > 0 ? texW / displaySize.width : 1;
    final double scaleY = displaySize.height > 0 ? texH / displaySize.height : 1;
    final double x = (local.dx * scaleX).clamp(0.0, (texW - 1).toDouble());
    final double y = (local.dy * scaleY).clamp(0.0, (texH - 1).toDouble());
    return Offset(x, y);
  }

  void _sendMouse(String kind, Offset local, Size displaySize,
      {int wheel = 0}) {
    final int? id = _textureId;
    if (id == null) return;
    final Offset p = _toTexturePixels(local, displaySize);
    unawaited(_safeInvoke('sendMouse', <String, Object?>{
      'textureId': id,
      'kind': kind,
      'x': p.dx,
      'y': p.dy,
      if (wheel != 0) 'wheel': wheel,
    }));
  }

  String? _kindForPointerButton(int button, {required bool down}) {
    switch (button) {
      case kPrimaryButton:
        return down ? 'leftDown' : 'leftUp';
      case kSecondaryButton:
        return down ? 'rightDown' : 'rightUp';
      case kMiddleMouseButton:
        return down ? 'middleDown' : 'middleUp';
      default:
        return null;
    }
  }

  Future<void> _closeWindow() async {
    try {
      await QFlutterWindow.closeWindow(widget.viewId);
    } on QFlutterWindowException catch (error) {
      _showSnack(error.toString());
    }
  }

  @override
  Widget build(BuildContext context) {
    final ColorScheme scheme = ColorScheme.fromSeed(seedColor: Colors.indigo);
    return MaterialApp(
      title: 'QFlutter WebView Texture',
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
      appBar: AppBar(title: Text('WebView 纹理 · View ${widget.viewId}')),
      body: SingleChildScrollView(
        padding: const EdgeInsets.all(20),
        child: Center(
          child: ConstrainedBox(
            constraints: const BoxConstraints(maxWidth: 1180),
            child: LayoutBuilder(
              builder: (context, constraints) {
                final Widget preview = _buildPreview(theme);
                final Widget panel = _buildPanel(context);
                if (constraints.maxWidth < 900) {
                  return Column(
                    crossAxisAlignment: CrossAxisAlignment.start,
                    children: [
                      _buildHeader(theme),
                      const SizedBox(height: 16),
                      preview,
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
                        Expanded(child: preview),
                        const SizedBox(width: 20),
                        SizedBox(width: 360, child: panel),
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
        Text(
          'WebView2 离屏渲染 → Windows.Graphics.Capture → Flutter Texture',
          style: theme.textTheme.headlineSmall,
        ),
        const SizedBox(height: 4),
        Text(
          'WebView2 CompositionController + DirectComposition Visual → WGC GPU 捕获 → D3D11 回读 → TextureManager → OpenGL 外部纹理',
          style: theme.textTheme.bodySmall,
        ),
      ],
    );
  }

  Widget _buildPreview(ThemeData theme) {
    final ColorScheme scheme = theme.colorScheme;
    final WebTextureInfo? info = _info;
    final bool waiting = _textureId != null &&
        !(info?.ready ?? false) &&
        (info == null || info.error.isEmpty);

    Widget content;
    if (_error != null) {
      content = Container(
        key: const ValueKey<String>('webviewError'),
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
      content = Stack(
        fit: StackFit.expand,
        children: [
          Texture(
            key: ValueKey<String>('webviewTexture:$_textureId'),
            textureId: _textureId!,
          ),
          if (waiting)
            Container(
              key: const ValueKey<String>('webviewWaiting'),
              color: scheme.surfaceContainerHighest,
              child: const Center(
                child: Column(
                  mainAxisSize: MainAxisSize.min,
                  children: [
                    SizedBox(
                      width: 28,
                      height: 28,
                      child: CircularProgressIndicator(strokeWidth: 3),
                    ),
                    SizedBox(height: 12),
                    Text('正在启动 WebView2 并等待首帧… / Starting WebView2…'),
                  ],
                ),
              ),
            ),
        ],
      );
    } else {
      content = const Center(
        child: Column(
          mainAxisSize: MainAxisSize.min,
          children: [
            SizedBox(
              width: 28,
              height: 28,
              child: CircularProgressIndicator(strokeWidth: 3),
            ),
            SizedBox(height: 12),
            Text('正在创建 WebView 纹理… / Creating WebView texture…'),
          ],
        ),
      );
    }

    return Container(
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
      child: AspectRatio(
        aspectRatio: _width / _height,
        child: LayoutBuilder(
          builder: (context, constraints) {
            final Size displaySize = Size(
              constraints.maxWidth,
              constraints.maxHeight,
            );
            return Listener(
              key: const ValueKey<String>('webviewSurface'),
              behavior: HitTestBehavior.opaque,
              onPointerDown: (PointerDownEvent event) {
                _sendMouse('move', event.localPosition, displaySize);
                final String? kind = _kindForPointerButton(
                  event.buttons,
                  down: true,
                );
                if (kind != null) {
                  _pressedButtons = event.buttons;
                  _sendMouse(kind, event.localPosition, displaySize);
                }
              },
              onPointerUp: (PointerUpEvent event) {
                final int buttons = event.buttons != 0
                    ? event.buttons
                    : _pressedButtons;
                _pressedButtons = 0;
                final String? kind = _kindForPointerButton(
                  buttons,
                  down: false,
                );
                if (kind != null) {
                  _sendMouse(kind, event.localPosition, displaySize);
                }
              },
              onPointerCancel: (PointerCancelEvent event) {
                final int buttons = _pressedButtons;
                _pressedButtons = 0;
                final String? kind = _kindForPointerButton(
                  buttons,
                  down: false,
                );
                if (kind != null) {
                  _sendMouse(kind, event.localPosition, displaySize);
                }
              },
              onPointerMove: (PointerMoveEvent event) {
                _sendMouse('move', event.localPosition, displaySize);
              },
              onPointerHover: (PointerHoverEvent event) {
                _sendMouse('move', event.localPosition, displaySize);
              },
              onPointerSignal: (PointerSignalEvent event) {
                if (event is PointerScrollEvent) {
                  final double dy = event.scrollDelta.dy;
                  if (dy != 0) {
                    _sendMouse(
                      'wheel',
                      event.localPosition,
                      displaySize,
                      wheel: dy > 0 ? -120 : 120,
                    );
                  }
                }
              },
              child: MouseRegion(
                onExit: (PointerExitEvent event) {
                  _sendMouse('leave', event.localPosition, displaySize);
                },
                child: content,
              ),
            );
          },
        ),
      ),
    );
  }

  Widget _buildPanel(BuildContext context) {
    final ThemeData theme = Theme.of(context);
    final ColorScheme scheme = theme.colorScheme;
    final WebTextureInfo? info = _info;
    final bool hasTexture = _textureId != null;

    final List<Widget> controls = <Widget>[
      FilledButton.icon(
        key: const ValueKey<String>('loadUrl'),
        onPressed: hasTexture ? () => unawaited(_loadUrl()) : null,
        icon: const Icon(Icons.public_rounded),
        label: const Text('加载 URL / Load URL'),
      ),
      OutlinedButton.icon(
        key: const ValueKey<String>('loadDemo'),
        onPressed: hasTexture ? () => unawaited(_loadDemoHtml()) : null,
        icon: const Icon(Icons.html_rounded),
        label: const Text('加载演示页面 / Demo HTML'),
      ),
      OutlinedButton.icon(
        key: const ValueKey<String>('recreate'),
        onPressed: _busy ? null : () => unawaited(_createTexture()),
        icon: const Icon(Icons.refresh_rounded),
        label: const Text('重新创建 / Recreate'),
      ),
      OutlinedButton.icon(
        onPressed: _closeWindow,
        icon: const Icon(Icons.close),
        label: const Text('关闭 / Close'),
      ),
    ];

    return Column(
      crossAxisAlignment: CrossAxisAlignment.start,
      children: [
        TextField(
          key: const ValueKey<String>('urlField'),
          controller: _urlController,
          decoration: const InputDecoration(
            labelText: 'URL',
            border: OutlineInputBorder(),
            isDense: true,
          ),
          onSubmitted: (_) => unawaited(_loadUrl()),
        ),
        const SizedBox(height: 10),
        Wrap(spacing: 8, runSpacing: 8, children: controls),
        const SizedBox(height: 16),
        Text('尺寸 / Size (texture pixels)', style: theme.textTheme.labelLarge),
        const SizedBox(height: 6),
        Wrap(
          spacing: 8,
          children: [
            for (final Size size in _sizes)
              ChoiceChip(
                key: ValueKey<String>(
                  'size:${size.width.round()}x${size.height.round()}',
                ),
                label: Text(
                  '${size.width.round()}×${size.height.round()}',
                ),
                selected:
                    _width == size.width.round() &&
                    _height == size.height.round(),
                onSelected: _busy
                    ? null
                    : (_) => unawaited(_applySize(size)),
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
                _infoRow(
                  'Texture ID',
                  info == null && _textureId == null
                      ? '-'
                      : '${info?.textureId ?? _textureId}',
                  keyName: 'textureId',
                ),
                _infoRow(
                  '分辨率 / Size',
                  info == null ? '$_width × $_height' : '${info.width} × ${info.height}',
                  keyName: 'size',
                ),
                _infoRow(
                  '状态 / Ready',
                  info == null ? '-' : (info.ready ? 'ready' : 'waiting'),
                  keyName: 'ready',
                ),
                _infoRow(
                  '错误 / Error',
                  info == null || info.error.isEmpty ? '-' : info.error,
                  keyName: 'error',
                ),
                _infoRow(
                  'WebView2',
                  info == null || info.browserVersion.isEmpty
                      ? '-'
                      : info.browserVersion,
                  keyName: 'browserVersion',
                ),
                _infoRow(
                  '沙箱回退 / Sandbox fallback',
                  info == null
                      ? '-'
                      : (info.sandboxFallback ? 'true (--no-sandbox)' : 'false'),
                  keyName: 'sandboxFallback',
                ),
                _infoRow(
                  '像素格式 / Pixel format',
                  info == null || info.pixelFormat.isEmpty
                      ? '-'
                      : info.pixelFormat,
                  keyName: 'pixelFormat',
                ),
                _infoRow(
                  '捕获帧 / Pool frames',
                  info == null ? '-' : '${info.poolFrames}',
                  keyName: 'poolFrames',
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
                _infoRow(
                  '回读耗时 / Readback',
                  info == null
                      ? '-'
                      : '${info.averageReadbackUs.toStringAsFixed(0)} µs (last ${info.lastReadbackUs} µs)',
                  keyName: 'readback',
                ),
                _infoRow(
                  '捕获帧率 / Capture FPS',
                  info == null ? '-' : info.fps.toStringAsFixed(1),
                  keyName: 'fps',
                ),
              ],
            ),
          ),
        ),
        const SizedBox(height: 12),
        Text(
          '首页为 https://cn.bing.com/，可输入 URL 加载任意网页，或点「加载演示页面」切回内置演示页（Click me 计数）；在预览画面上移动、点击、右键、滚轮，事件都会转发给离屏 WebView2。',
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
          const SizedBox(width: 8),
          Flexible(
            child: Text(
              value,
              textAlign: TextAlign.right,
              overflow: TextOverflow.ellipsis,
              key: ValueKey<String>('value:$keyName'),
              style: theme.textTheme.titleSmall?.copyWith(
                color: scheme.primary,
                fontWeight: FontWeight.w600,
              ),
            ),
          ),
        ],
      ),
    );
  }
}
