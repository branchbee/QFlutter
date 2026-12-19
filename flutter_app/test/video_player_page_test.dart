import 'package:flutter/services.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:material_ui/material_ui.dart';
import 'package:qflutter/qflutter.dart';

import 'package:flutter_app/video_player_page.dart';

const MethodChannel _channel = MethodChannel(kVideoChannel);
const StandardMethodCodec _codec = StandardMethodCodec();

List<MethodCall> _calls = <MethodCall>[];
Map<String, Object? Function(MethodCall call)> _overrides =
    <String, Object? Function(MethodCall call)>{};

Map<String, Object?> _stateMap({
  String state = 'playing',
  int videoId = 7,
  String title = 'demo',
  String path = '/tmp/demo.mp4',
  int durationMs = 10000,
  int positionMs = 0,
  double volume = 0.8,
  bool loop = false,
  bool muted = false,
  double rate = 1.0,
  bool hasVideo = true,
  bool hasFrame = true,
  int videoWidth = 1280,
  int videoHeight = 720,
  int rotation = 0,
  double streamFrameRate = 30,
  String pixelFormat = 'YUV420P',
  String backend = 'ffmpeg',
  int framesDelivered = 40,
  int framesPublished = 30,
  int framesSkippedDuplicate = 10,
  int framesDropped = 2,
  int framesUploaded = 28,
  bool glReady = true,
  int convertMicrosAvg = 3200,
  int convertMicrosMax = 5400,
  String error = '',
}) {
  return <String, Object?>{
    'state': state,
    'videoId': videoId,
    'title': title,
    'artist': 'QFlutter',
    'album': '',
    'path': path,
    'durationMs': durationMs,
    'positionMs': positionMs,
    'volume': volume,
    'loop': loop,
    'muted': muted,
    'rate': rate,
    'hasVideo': hasVideo,
    'hasFrame': hasFrame,
    'videoWidth': videoWidth,
    'videoHeight': videoHeight,
    'rotation': rotation,
    'streamFrameRate': streamFrameRate,
    'pixelFormat': pixelFormat,
    'backend': backend,
    'framesDelivered': framesDelivered,
    'framesPublished': framesPublished,
    'framesSkippedDuplicate': framesSkippedDuplicate,
    'framesDropped': framesDropped,
    'framesUploaded': framesUploaded,
    'glReady': glReady,
    'convertMicrosAvg': convertMicrosAvg,
    'convertMicrosMax': convertMicrosMax,
    'error': error,
  };
}

void _installMockChannel() {
  TestDefaultBinaryMessengerBinding.instance.defaultBinaryMessenger
      .setMockMethodCallHandler(_channel, (MethodCall call) async {
        _calls.add(call);
        final Object? Function(MethodCall)? override = _overrides[call.method];
        if (override != null) return override(call);
        final Map<Object?, Object?> args = call.arguments is Map
            ? (call.arguments as Map).cast<Object?, Object?>()
            : <Object?, Object?>{};
        switch (call.method) {
          case 'createVideo':
            return <String, Object?>{
              'videoId': 7,
              'textureId': 3,
              'mode': 'texture',
              'width': 1280,
              'height': 720,
            };
          case 'open':
            return <String, Object?>{
              'ok': true,
              'path': args['path'],
              'title': 'demo',
            };
          case 'seek':
            return <String, Object?>{
              'ok': true,
              'positionMs': args['positionMs'],
            };
          case 'setVolume':
            return <String, Object?>{'ok': true, 'volume': args['volume']};
          case 'setMuted':
            return <String, Object?>{'ok': true, 'muted': args['muted']};
          case 'setLoop':
            return <String, Object?>{'ok': true, 'loop': args['enabled']};
          case 'setRate':
            return <String, Object?>{'ok': true, 'rate': args['rate']};
          case 'pickFile':
            return <String, Object?>{'path': ''};
          case 'destroyVideo':
            return null;
          default:
            return <String, Object?>{'ok': true};
        }
      });
}

void _resetMock() {
  _calls = <MethodCall>[];
  _overrides = <String, Object? Function(MethodCall call)>{};
  _installMockChannel();
}

Future<void> _sendNative(String method, Map<String, Object?> args) async {
  await TestDefaultBinaryMessengerBinding.instance.defaultBinaryMessenger
      .handlePlatformMessage(
        kVideoChannel,
        _codec.encodeMethodCall(MethodCall(method, args)),
        (ByteData? data) {},
      );
}

Future<VideoController> _pumpPage(
  WidgetTester tester, {
  VideoController? controller,
}) async {
  tester.view.physicalSize = const Size(1200, 800);
  tester.view.devicePixelRatio = 1.0;
  addTearDown(tester.view.resetPhysicalSize);
  addTearDown(tester.view.resetDevicePixelRatio);
  final VideoController c = controller ?? VideoController();
  await tester.pumpWidget(
    VideoPlayerPage(key: UniqueKey(), viewId: 9, controller: c),
  );
  await tester.pump();
  await tester.pump();
  return c;
}

List<String> _methodNames() => _calls.map((MethodCall call) => call.method).toList();

MethodCall _lastCall(String method) =>
    _calls.lastWhere((MethodCall call) => call.method == method);

void main() {
  TestWidgetsFlutterBinding.ensureInitialized();

  setUp(_resetMock);

  group('VideoState', () {
    test('parses host maps with defaults and rotation-aware aspect ratio', () {
      final VideoState state = VideoState.fromMap(_stateMap(
        videoWidth: 1280,
        videoHeight: 720,
        rotation: 90,
        positionMs: 4200,
        durationMs: 34000,
        loop: true,
        muted: true,
        rate: 1.5,
      ));
      expect(state.state, MediaState.playing);
      expect(state.videoId, 7);
      expect(state.title, 'demo');
      expect(state.videoWidth, 1280);
      expect(state.videoHeight, 720);
      expect(state.rotation, 90);
      expect(state.positionMs, 4200);
      expect(state.durationMs, 34000);
      expect(state.loop, true);
      expect(state.muted, true);
      expect(state.rate, 1.5);
      expect(state.framesDelivered, 40);
      expect(state.framesUploaded, 28);
      expect(state.glReady, true);
      expect(state.isPlaying, true);
      expect(state.hasSource, true);
      // 90 degree rotation swaps the layout aspect ratio (portrait).
      expect(state.displayAspectRatio, closeTo(720 / 1280, 1e-9));

      final VideoState plain = VideoState.fromMap(_stateMap(rotation: 0));
      expect(plain.displayAspectRatio, closeTo(1280 / 720, 1e-9));
      expect(plain.isPlaying, true);
      expect(plain.displayAspectRatio, isNot(closeTo(0.5, 0.01)));

      final VideoState fallback = VideoState.fromMap(const <Object?, Object?>{});
      expect(fallback.state, MediaState.stopped);
      expect(fallback.videoId, 0);
      expect(fallback.volume, 0.8);
      expect(fallback.rate, 1.0);
      expect(fallback.hasFrame, false);
      expect(fallback.displayAspectRatio, closeTo(16 / 9, 1e-9));
      expect(fallback.isPlaying, false);
    });
  });

  group('VideoPlayerPage', () {
    testWidgets('creates a texture session and renders the Texture once a frame arrives', (
      WidgetTester tester,
    ) async {
      await _pumpPage(tester);

      expect(_methodNames(), contains('createVideo'));
      final MethodCall create = _lastCall('createVideo');
      final Map<Object?, Object?> args = (create.arguments as Map).cast<Object?, Object?>();
      expect(args['mode'], 'texture');
      expect(args['width'], 1280);
      expect(args['height'], 720);
      expect(args['loop'], false);
      expect(args['volume'], 0.8);
      expect(args['muted'], false);
      expect(args['rate'], 1.0);

      // Before any frame the placeholder is shown, no Texture yet.
      expect(find.byKey(const ValueKey<String>('video-placeholder')), findsOneWidget);
      expect(find.byKey(const ValueKey<String>('video-texture')), findsNothing);

      await _sendNative('onVideoState', _stateMap(state: 'playing', hasFrame: true));
      await tester.pump();

      expect(find.byKey(const ValueKey<String>('video-placeholder')), findsNothing);
      final Texture texture = tester.widget<Texture>(
        find.byKey(const ValueKey<String>('video-texture')),
      );
      expect(texture.textureId, 3);
      final AspectRatio aspect = tester.widget<AspectRatio>(
        find.byKey(const ValueKey<String>('video-aspect')),
      );
      expect(aspect.aspectRatio, closeTo(1280 / 720, 1e-6));
      expect(find.byKey(const ValueKey<String>('track-title')), findsOneWidget);
      expect(
        (tester.widget<Text>(find.byKey(const ValueKey<String>('track-title')))).data,
        'demo',
      );
      expect(
        (tester.widget<Text>(find.byKey(const ValueKey<String>('state-label')))).data,
        'playing',
      );
    });

    testWidgets('play/pause and restart buttons follow host state and send calls', (
      WidgetTester tester,
    ) async {
      await _pumpPage(tester);
      await _sendNative('onVideoState', _stateMap(state: 'paused', hasFrame: true));
      await tester.pump();

      expect(find.byIcon(Icons.play_arrow_rounded), findsOneWidget);
      await tester.tap(find.byKey(const ValueKey<String>('play-pause-button')));
      await tester.pump();
      expect(_lastCall('play').method, 'play');
      expect((_lastCall('play').arguments as Map)['videoId'], 7);

      await _sendNative('onVideoState', _stateMap(state: 'playing', hasFrame: true));
      await tester.pump();
      expect(find.byIcon(Icons.pause_rounded), findsOneWidget);
      await tester.tap(find.byKey(const ValueKey<String>('play-pause-button')));
      await tester.pump();
      expect(_lastCall('pause').method, 'pause');

      await _sendNative('onVideoState', _stateMap(state: 'ended', hasFrame: true));
      await tester.pump();
      expect(find.byIcon(Icons.replay_rounded), findsOneWidget);

      // Restart always seeks to 0 before playing.
      await tester.tap(find.byKey(const ValueKey<String>('restart-button')));
      await tester.pump();
      expect(_lastCall('seek').method, 'seek');
      expect((_lastCall('seek').arguments as Map)['positionMs'], 0);
      expect(_methodNames().last, 'play');

      // Tapping play from the ended state seeks to 0 first, then plays.
      _calls = <MethodCall>[];
      await tester.tap(find.byKey(const ValueKey<String>('play-pause-button')));
      await tester.pump();
      expect(_methodNames(), containsAllInOrder(<String>['seek', 'play']));
      expect((_lastCall('seek').arguments as Map)['positionMs'], 0);
    });

    testWidgets('progress seek, loop, mute, rate and volume update the host', (
      WidgetTester tester,
    ) async {
      await _pumpPage(tester);
      await _sendNative(
        'onVideoState',
        _stateMap(state: 'playing', positionMs: 1000, durationMs: 10000, hasFrame: true),
      );
      await tester.pump();

      // Tap roughly in the middle of the progress slider.
      final Rect progressRect = tester.getRect(
        find.byKey(const ValueKey<String>('progress-slider')),
      );
      await tester.tapAt(Offset(progressRect.center.dx, progressRect.center.dy));
      await tester.pump();
      expect(_calls.where((MethodCall c) => c.method == 'seek'), isNotEmpty);
      final Map<Object?, Object?> seekArgs =
          (_lastCall('seek').arguments as Map).cast<Object?, Object?>();
      expect(seekArgs['videoId'], 7);
      final int target = (seekArgs['positionMs'] as num).toInt();
      expect(target, greaterThan(3000));
      expect(target, lessThan(7000));

      await tester.tap(find.byKey(const ValueKey<String>('loop-button')));
      await tester.pump();
      expect((_lastCall('setLoop').arguments as Map)['enabled'], true);

      await tester.tap(find.byKey(const ValueKey<String>('mute-button')));
      await tester.pump();
      expect((_lastCall('setMuted').arguments as Map)['muted'], true);

      await tester.tap(find.byKey(const ValueKey<String>('rate-button')));
      await tester.pump();
      expect((_lastCall('setRate').arguments as Map)['rate'], 1.5);

      // Tap near the right end of the volume slider -> high volume commit.
      final Rect volumeRect = tester.getRect(
        find.byKey(const ValueKey<String>('volume-slider')),
      );
      await tester.tapAt(Offset(volumeRect.right - 2, volumeRect.center.dy));
      await tester.pump();
      expect(_calls.where((MethodCall c) => c.method == 'setVolume'), isNotEmpty);
      final double committed =
          ((_lastCall('setVolume').arguments as Map)['volume'] as num).toDouble();
      expect(committed, greaterThan(0.95));
      expect(
        (tester.widget<Text>(find.byKey(const ValueKey<String>('volume-label')))).data,
        '${(committed * 100).round()}%',
      );
    });

    testWidgets('rotated video swaps the aspect ratio and rotates the texture', (
      WidgetTester tester,
    ) async {
      await _pumpPage(tester);
      await _sendNative(
        'onVideoState',
        _stateMap(state: 'playing', hasFrame: true, videoWidth: 1280, videoHeight: 720, rotation: 90),
      );
      await tester.pump();

      final AspectRatio aspect = tester.widget<AspectRatio>(
        find.byKey(const ValueKey<String>('video-aspect')),
      );
      expect(aspect.aspectRatio, closeTo(720 / 1280, 1e-6));
      final RotatedBox box = tester.widget<RotatedBox>(
        find.ancestor(
          of: find.byKey(const ValueKey<String>('video-texture')),
          matching: find.byType(RotatedBox),
        ),
      );
      expect(box.quarterTurns, 1);

      await _sendNative(
        'onVideoState',
        _stateMap(state: 'playing', hasFrame: true, videoWidth: 1280, videoHeight: 720, rotation: 180),
      );
      await tester.pump();
      final AspectRatio normalAspect = tester.widget<AspectRatio>(
        find.byKey(const ValueKey<String>('video-aspect')),
      );
      expect(normalAspect.aspectRatio, closeTo(1280 / 720, 1e-6));
      final RotatedBox normalBox = tester.widget<RotatedBox>(
        find.ancestor(
          of: find.byKey(const ValueKey<String>('video-texture')),
          matching: find.byType(RotatedBox),
        ),
      );
      expect(normalBox.quarterTurns, 2);
    });

    testWidgets('pickFile opens the chosen file and starts playback', (
      WidgetTester tester,
    ) async {
      _overrides['pickFile'] = (MethodCall call) =>
          <String, Object?>{'path': r'D:\videos\clip.mp4'};
      await _pumpPage(tester);

      await tester.tap(find.byKey(const ValueKey<String>('open-video')));
      await tester.pump();
      await tester.pump();
      await tester.pump();

      final List<String> names = _methodNames();
      final int openIndex = names.indexOf('open');
      final int playIndex = names.indexOf('play');
      expect(openIndex, greaterThanOrEqualTo(0));
      expect(playIndex, greaterThan(openIndex));
      final Map<Object?, Object?> openArgs =
          (_lastCall('open').arguments as Map).cast<Object?, Object?>();
      expect(openArgs['videoId'], 7);
      expect(openArgs['path'], r'D:\videos\clip.mp4');
    });

    testWidgets('shows an error when the host rejects open and when a error event arrives', (
      WidgetTester tester,
    ) async {
      _overrides['pickFile'] = (MethodCall call) =>
          <String, Object?>{'path': r'D:\videos\missing.mp4'};
      _overrides['open'] = (MethodCall call) => throw PlatformException(
            code: 'VIDEO_NOT_FOUND',
            message: 'File not found: D:\\videos\\missing.mp4',
          );
      await _pumpPage(tester);

      await tester.tap(find.byKey(const ValueKey<String>('open-video')));
      await tester.pump();
      await tester.pump();
      await tester.pump();
      expect(find.byKey(const ValueKey<String>('video-error')), findsOneWidget);
      expect(
        (tester.widget<Text>(find.byKey(const ValueKey<String>('video-error')))).data,
        contains('File not found'),
      );

      await _sendNative(
        'onVideoState',
        _stateMap(state: 'error', hasFrame: false, error: 'Unsupported codec'),
      );
      await tester.pump();
      expect(
        (tester.widget<Text>(find.byKey(const ValueKey<String>('video-error')))).data,
        'Unsupported codec',
      );
      expect(find.byKey(const ValueKey<String>('video-placeholder')), findsOneWidget);
    });

    testWidgets('shows telemetry from the host in the info card', (
      WidgetTester tester,
    ) async {
      await _pumpPage(tester);
      await _sendNative(
        'onVideoState',
        _stateMap(
          state: 'playing',
          hasFrame: true,
          videoWidth: 1920,
          videoHeight: 1080,
          streamFrameRate: 29.97,
          pixelFormat: 'NV12',
          backend: 'ffmpeg',
          framesDelivered: 100,
          framesPublished: 80,
          framesSkippedDuplicate: 20,
          framesDropped: 5,
          framesUploaded: 75,
        ),
      );
      await tester.pump();

      expect(
        (tester.widget<Text>(find.byKey(const ValueKey<String>('video-resolution')))).data,
        '1920 × 1080',
      );
      final String stats =
          (tester.widget<Text>(find.byKey(const ValueKey<String>('frame-stats')))).data!;
      expect(stats, contains('收 100'));
      expect(stats, contains('发 80'));
      expect(stats, contains('跳 20'));
      expect(stats, contains('丢 5'));
      expect(stats, contains('传 75'));
      expect(find.textContaining('NV12'), findsOneWidget);
      expect(find.textContaining('ffmpeg'), findsOneWidget);
      expect(find.textContaining('GL 就绪'), findsOneWidget);
    });

    testWidgets('disposes the controller and sends destroyVideo', (
      WidgetTester tester,
    ) async {
      final VideoController controller = await _pumpPage(tester);
      expect(controller.videoId, 7);
      expect(controller.textureId, 3);
      await _sendNative('onVideoState', _stateMap(state: 'playing', hasFrame: true));
      await tester.pump();

      await tester.pumpWidget(const SizedBox.shrink());
      await tester.pump();
      expect(_calls.where((MethodCall c) => c.method == 'destroyVideo'), isNotEmpty);
      final Map<Object?, Object?> args =
          (_lastCall('destroyVideo').arguments as Map).cast<Object?, Object?>();
      expect(args['videoId'], 7);
    });
  });
}
