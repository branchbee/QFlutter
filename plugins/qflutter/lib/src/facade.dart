import 'audio.dart';
import 'clipboard.dart';
import 'codec.dart';
import 'lifecycle.dart';
import 'mouse_cursor.dart';
import 'settings.dart';
import 'text_input.dart';
import 'texture.dart';
import 'video.dart';
import 'web_texture.dart';
import 'window.dart';

/// Unified entry point for every QFlutter host plugin.
///
/// ```dart
/// import 'package:qflutter/qflutter.dart';
///
/// final size = await QFlutter.window.getSize();
/// await QFlutter.audio.open(path);
/// QFlutter.audio.onState.listen((state) { ... });
/// final video = await QFlutter.video.createVideo(width: 1280, height: 720);
/// ```
///
/// Each sub-API is created lazily on first access. All host errors surface as
/// [QFlutterException]. The native C++ plugins are unchanged; this package only
/// wraps their platform channels.
abstract final class QFlutter {
  /// Dart plugin registrant hook (native plugins are built into the host).
  static void registerWith() {}

  static WindowApi? _window;
  static AudioApi? _audio;
  static VideoApi? _video;
  static ClipboardApi? _clipboard;
  static TextureApi? _texture;
  static WebTextureApi? _webTexture;
  static MouseCursorApi? _mouseCursor;
  static LifecycleApi? _lifecycle;
  static SettingsApi? _settings;
  static TextInputApi? _textInput;
  static CodecApi? _codec;

  /// Window management (`qflutter/window`).
  static WindowApi get window => _window ??= WindowApi();

  /// Audio playback + spectrum (`qflutter/audio`).
  static AudioApi get audio => _audio ??= AudioApi();

  /// Video playback into a texture (`qflutter/video`).
  static VideoApi get video => _video ??= VideoApi();

  /// System clipboard (`qflutter/clipboard`).
  static ClipboardApi get clipboard => _clipboard ??= ClipboardApi();

  /// Animated demo external textures (`qflutter/texture`).
  static TextureApi get texture => _texture ??= TextureApi();

  /// WebView2 offscreen textures (`qflutter/webtexture`).
  static WebTextureApi get webTexture => _webTexture ??= WebTextureApi();

  /// System mouse cursor activation (`flutter/mousecursor`).
  static MouseCursorApi get mouseCursor => _mouseCursor ??= MouseCursorApi();

  /// App lifecycle states (`flutter/lifecycle`).
  static LifecycleApi get lifecycle => _lifecycle ??= LifecycleApi();

  /// System settings (`flutter/settings`).
  static SettingsApi get settings => _settings ??= SettingsApi();

  /// Text input commands (`flutter/textinput`).
  static TextInputApi get textInput => _textInput ??= TextInputApi();

  /// Codec round-trip test channels (`qflutter/codec/*`).
  static CodecApi get codec => _codec ??= CodecApi();
}