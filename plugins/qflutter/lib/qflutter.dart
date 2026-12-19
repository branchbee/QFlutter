/// Unified Dart API for all QFlutter host plugins.
///
/// Import this single library and use the [QFlutter] facade to reach every
/// plugin: window, audio, video, clipboard, texture, web texture, mouse cursor,
/// lifecycle, settings, text input and codec test channels.
library;

export 'src/audio.dart'
    show AudioApi, AudioState, AudioSpectrum, AudioOpenResult, MediaState;
export 'src/clipboard.dart' show ClipboardApi;
export 'src/codec.dart' show CodecApi;
export 'src/core.dart' show QFlutterException;
export 'src/facade.dart' show QFlutter;
export 'src/lifecycle.dart' show LifecycleApi;
export 'src/mouse_cursor.dart' show MouseCursorApi, CursorKind;
export 'src/settings.dart' show SettingsApi, SettingsData;
export 'src/text_input.dart' show TextInputApi;
export 'src/texture.dart' show TextureApi, TextureInfo;
export 'src/video.dart' show VideoApi, VideoState, VideoCreated, VideoOpenResult;
export 'src/web_texture.dart' show WebTextureApi, WebTextureInfo, WebMouseKind;
export 'src/window.dart' show WindowApi, WindowState, ScreenInfo, WindowEdge;
export 'src/widgets.dart'
    show DragToMoveArea, WindowControlButtons, WindowTitleBar, WindowResizeBorder;