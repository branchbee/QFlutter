import 'package:flutter/services.dart';

import 'core.dart';

/// Mouse event kinds accepted by [WebTextureApi.sendMouse].
enum WebMouseKind {
  move('move'),
  leave('leave'),
  leftDown('leftDown'),
  leftUp('leftUp'),
  rightDown('rightDown'),
  rightUp('rightUp'),
  middleDown('middleDown'),
  middleUp('middleUp'),
  wheel('wheel');

  const WebMouseKind(this.wire);
  final String wire;
}

/// Snapshot of a WebView2-backed texture (`qflutter/webtexture`).
class WebTextureInfo {
  const WebTextureInfo({
    required this.textureId,
    required this.width,
    required this.height,
    this.ready = false,
    this.error = '',
    this.errorDetail = '',
    this.browserVersion = '',
    this.sandboxFallback = false,
    this.pixelFormat = '',
    this.poolFrames = 0,
    this.framesSubmitted = 0,
    this.framesUploaded = 0,
    this.glReady = false,
    this.lastReadbackUs = 0,
    this.averageReadbackUs = 0,
    this.fps = 0,
  });

  factory WebTextureInfo.fromMap(Map<Object?, Object?> map) => WebTextureInfo(
        textureId: qInt(map['textureId']),
        width: qInt(map['width']),
        height: qInt(map['height']),
        ready: qBool(map['ready']),
        error: qStr(map['error']),
        errorDetail: qStr(map['errorDetail']),
        browserVersion: qStr(map['browserVersion']),
        sandboxFallback: qBool(map['sandboxFallback']),
        pixelFormat: qStr(map['pixelFormat']),
        poolFrames: qInt(map['poolFrames']),
        framesSubmitted: qInt(map['framesSubmitted']),
        framesUploaded: qInt(map['framesUploaded']),
        glReady: qBool(map['glReady']),
        lastReadbackUs: qInt(map['lastReadbackUs']),
        averageReadbackUs: qNum(map['averageReadbackUs']),
        fps: qNum(map['fps']),
      );

  final int textureId;
  final int width;
  final int height;
  final bool ready;
  final String error;
  final String errorDetail;
  final String browserVersion;
  final bool sandboxFallback;
  final String pixelFormat;
  final int poolFrames;
  final int framesSubmitted;
  final int framesUploaded;
  final bool glReady;
  final int lastReadbackUs;
  final double averageReadbackUs;
  final double fps;

  WebTextureInfo copyWith({bool? ready}) {
    return WebTextureInfo(
      textureId: textureId,
      width: width,
      height: height,
      ready: ready ?? this.ready,
      error: error,
      errorDetail: errorDetail,
      browserVersion: browserVersion,
      sandboxFallback: sandboxFallback,
      pixelFormat: pixelFormat,
      poolFrames: poolFrames,
      framesSubmitted: framesSubmitted,
      framesUploaded: framesUploaded,
      glReady: glReady,
      lastReadbackUs: lastReadbackUs,
      averageReadbackUs: averageReadbackUs,
      fps: fps,
    );
  }
}

/// WebView2 offscreen textures rendered into Flutter (`qflutter/webtexture`).
class WebTextureApi {
  WebTextureApi();

  static const MethodChannel _channel = MethodChannel('qflutter/webtexture');

  /// Creates a web texture from inline [html] or a [url]; returns its info.
  Future<WebTextureInfo> createWebTexture({
    num? width,
    num? height,
    String? html,
    String? url,
  }) async {
    final result = await qInvoke<Map<Object?, Object?>>(
      _channel,
      'createWebTexture',
      <String, Object?>{
        if (width != null) 'width': width.toDouble(),
        if (height != null) 'height': height.toDouble(),
        if (html != null) 'html': html,
        if (url != null) 'url': url,
      },
    );
    return WebTextureInfo.fromMap(result);
  }

  /// Destroys a web texture by id.
  Future<void> destroyWebTexture(int textureId) =>
      qInvokeVoid(_channel, 'destroyWebTexture', {'textureId': textureId.toDouble()});

  /// Navigates the web texture to [url].
  Future<void> loadUrl(int textureId, String url) => qInvokeVoid(
        _channel,
        'loadUrl',
        {'textureId': textureId.toDouble(), 'url': url},
      );

  /// Loads inline [html] into the web texture.
  Future<void> loadHtml(int textureId, String html) => qInvokeVoid(
        _channel,
        'loadHtml',
        {'textureId': textureId.toDouble(), 'html': html},
      );

  /// Forwards a mouse event into the web texture.
  Future<void> sendMouse(
    int textureId,
    WebMouseKind kind,
    num x,
    num y, {
    num wheel = 0,
  }) =>
      qInvokeVoid(_channel, 'sendMouse', <String, Object?>{
        'textureId': textureId.toDouble(),
        'kind': kind.wire,
        'x': x.toDouble(),
        'y': y.toDouble(),
        'wheel': wheel.toDouble(),
      });

  /// Reads the current web texture info (readiness, browser version, stats).
  Future<WebTextureInfo> getInfo(int textureId) async {
    final result = await qInvoke<Map<Object?, Object?>>(
      _channel,
      'getInfo',
      {'textureId': textureId.toDouble()},
    );
    return WebTextureInfo.fromMap(result);
  }
}