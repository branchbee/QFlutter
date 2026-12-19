import 'package:flutter/services.dart';

import 'core.dart';

/// Snapshot of a host external texture (`qflutter/texture`).
class TextureInfo {
  const TextureInfo({
    required this.textureId,
    required this.width,
    required this.height,
    required this.fps,
    required this.playing,
    this.nativeFrames = 0,
    this.framesSubmitted = 0,
    this.framesUploaded = 0,
    this.glReady = false,
    this.elapsedSeconds = 0,
  });

  factory TextureInfo.fromMap(Map<Object?, Object?> map) => TextureInfo(
        textureId: qInt(map['textureId']),
        width: qInt(map['width']),
        height: qInt(map['height']),
        fps: qInt(map['fps']),
        playing: qBool(map['playing']),
        nativeFrames: qInt(map['nativeFrames']),
        framesSubmitted: qInt(map['framesSubmitted']),
        framesUploaded: qInt(map['framesUploaded']),
        glReady: qBool(map['glReady']),
        elapsedSeconds: qNum(map['elapsedSeconds']),
      );

  final int textureId;
  final int width;
  final int height;
  final int fps;
  final bool playing;
  final int nativeFrames;
  final int framesSubmitted;
  final int framesUploaded;
  final bool glReady;
  final double elapsedSeconds;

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

/// Animated demo external textures (`qflutter/texture`).
class TextureApi {
  TextureApi();

  static const MethodChannel _channel = MethodChannel('qflutter/texture');

  /// Creates a texture and returns its info (including the new texture id).
  Future<TextureInfo> createTexture({
    num? width,
    num? height,
    num? fps,
    bool playing = true,
  }) async {
    final result = await qInvoke<Map<Object?, Object?>>(
      _channel,
      'createTexture',
      <String, Object?>{
        if (width != null) 'width': width.toDouble(),
        if (height != null) 'height': height.toDouble(),
        if (fps != null) 'fps': fps.toDouble(),
        'playing': playing,
      },
    );
    return TextureInfo.fromMap(result);
  }

  /// Destroys a texture by id.
  Future<void> destroyTexture(int textureId) =>
      qInvokeVoid(_channel, 'destroyTexture', {'textureId': textureId.toDouble()});

  /// Starts/stops frame production; returns the applied playing flag.
  Future<bool> setPlaying(int textureId, bool playing) async {
    final result = await qInvoke<Map<Object?, Object?>>(
      _channel,
      'setPlaying',
      {'textureId': textureId.toDouble(), 'playing': playing},
    );
    return qBool(result['playing'], playing);
  }

  /// Reads the current texture info.
  Future<TextureInfo> getInfo(int textureId) async {
    final result = await qInvoke<Map<Object?, Object?>>(
      _channel,
      'getInfo',
      {'textureId': textureId.toDouble()},
    );
    return TextureInfo.fromMap(result);
  }
}