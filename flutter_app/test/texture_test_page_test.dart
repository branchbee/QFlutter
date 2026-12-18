import 'package:flutter/services.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:material_ui/material_ui.dart';

import 'package:flutter_app/texture_test_page.dart';

void main() {
  const MethodChannel channel = MethodChannel('qflutter/texture');

  late List<MethodCall> calls;
  late Map<int, Map<String, Object?>> infos;
  late int nextId;
  late int pollTick;
  late bool failNextCreate;

  Map<String, Object?> makeInfo(
    int id, {
    required int width,
    required int height,
    required int fps,
    required bool playing,
  }) {
    return <String, Object?>{
      'textureId': id,
      'width': width,
      'height': height,
      'fps': fps,
      'playing': playing,
      'nativeFrames': 10,
      'framesSubmitted': 10,
      'framesUploaded': 9,
      'glReady': true,
      'elapsedSeconds': 0.5,
    };
  }

  setUp(() {
    calls = <MethodCall>[];
    infos = <int, Map<String, Object?>>{};
    nextId = 7;
    pollTick = 0;
    failNextCreate = false;

    TestDefaultBinaryMessengerBinding.instance.defaultBinaryMessenger
        .setMockMethodCallHandler(channel, (MethodCall call) async {
      calls.add(call);
      final Map<Object?, Object?> args =
          (call.arguments as Map?)?.cast<Object?, Object?>() ??
          <Object?, Object?>{};
      switch (call.method) {
        case 'createTexture':
          if (failNextCreate) {
            failNextCreate = false;
            throw PlatformException(
              code: 'TEXTURE_CREATE_FAILED',
              message: 'simulated failure',
            );
          }
          final int id = nextId++;
          infos[id] = makeInfo(
            id,
            width: (args['width'] as num).toInt(),
            height: (args['height'] as num).toInt(),
            fps: (args['fps'] as num).toInt(),
            playing: args['playing'] != false,
          );
          return Map<String, Object?>.of(infos[id]!);
        case 'destroyTexture':
          infos.remove((args['textureId'] as num).toInt());
          return null;
        case 'setPlaying':
          final int id = (args['textureId'] as num).toInt();
          final bool playing = args['playing'] == true;
          infos[id] = Map<String, Object?>.of(infos[id]!)..['playing'] = playing;
          return <String, Object?>{'textureId': id, 'playing': playing};
        case 'getInfo':
          final int id = (args['textureId'] as num).toInt();
          final Map<String, Object?> info = Map<String, Object?>.of(infos[id]!);
          if (info['playing'] == true) {
            pollTick++;
            info['nativeFrames'] = 10 + pollTick;
            info['framesSubmitted'] = 10 + pollTick;
            info['framesUploaded'] = 9 + pollTick;
          }
          return info;
        default:
          throw PlatformException(code: 'NO_SUCH_METHOD');
      }
    });
  });

  tearDown(() {
    TestDefaultBinaryMessengerBinding.instance.defaultBinaryMessenger
        .setMockMethodCallHandler(channel, null);
  });

  Future<void> settle(WidgetTester tester) async {
    await tester.pump();
    await tester.pump(const Duration(milliseconds: 20));
  }

  String valueOf(WidgetTester tester, String keyName) {
    return tester
            .widget<Text>(find.byKey(ValueKey<String>('value:$keyName')))
            .data ??
        '';
  }

  testWidgets('creates a native texture and polls telemetry', (tester) async {
    await tester.pumpWidget(const TextureTestPage(viewId: 2));
    await settle(tester);

    expect(calls.first.method, 'createTexture');
    final Map<Object?, Object?> args =
        (calls.first.arguments as Map).cast<Object?, Object?>();
    expect(args['width'], 256);
    expect(args['height'], 256);
    expect(args['fps'], 30);
    expect(args['playing'], true);

    expect(find.byType(Texture), findsOneWidget);
    final Texture texture = tester.widget<Texture>(find.byType(Texture));
    expect(texture.textureId, 7);
    expect(valueOf(tester, 'textureId'), '7');
    expect(valueOf(tester, 'size'), '256 × 256');
    expect(valueOf(tester, 'fps'), '30');
    expect(valueOf(tester, 'state'), 'playing');
    expect(valueOf(tester, 'nativeFrames'), '10');
    expect(valueOf(tester, 'framesUploaded'), '9');
    expect(valueOf(tester, 'glReady'), 'ready');

    // The periodic poll refreshes native frame / GL upload counters.
    await tester.pump(const Duration(milliseconds: 420));
    await settle(tester);
    expect(
      calls.where((MethodCall c) => c.method == 'getInfo').length,
      greaterThanOrEqualTo(1),
    );
    expect(valueOf(tester, 'nativeFrames'), '11');
    expect(valueOf(tester, 'framesSubmitted'), '11');
    expect(valueOf(tester, 'framesUploaded'), '10');

    // Leaving the page destroys the native texture.
    await tester.pumpWidget(const SizedBox());
    await settle(tester);
    expect(
      calls.any(
        (MethodCall c) =>
            c.method == 'destroyTexture' &&
            ((c.arguments as Map)['textureId'] as num).toInt() == 7,
      ),
      isTrue,
    );
  });

  testWidgets('pause and resume toggle through setPlaying', (tester) async {
    await tester.pumpWidget(const TextureTestPage(viewId: 2));
    await settle(tester);

    await tester.tap(find.byKey(const ValueKey<String>('togglePlay')));
    await settle(tester);

    expect(valueOf(tester, 'state'), 'paused');
    expect(find.text('播放 Play'), findsOneWidget);
    MethodCall lastSetPlaying = calls.lastWhere(
      (MethodCall c) => c.method == 'setPlaying',
    );
    expect(((lastSetPlaying.arguments as Map)['playing']) as bool, isFalse);

    // Polling while paused must not advance native frames.
    await tester.pump(const Duration(milliseconds: 420));
    await settle(tester);
    expect(valueOf(tester, 'nativeFrames'), '10');

    await tester.tap(find.byKey(const ValueKey<String>('togglePlay')));
    await settle(tester);
    expect(valueOf(tester, 'state'), 'playing');
    expect(find.text('暂停 Pause'), findsOneWidget);
    lastSetPlaying = calls.lastWhere(
      (MethodCall c) => c.method == 'setPlaying',
    );
    expect(((lastSetPlaying.arguments as Map)['playing']) as bool, isTrue);

    await tester.pumpWidget(const SizedBox());
    await settle(tester);
  });

  testWidgets('changing resolution recreates the native texture', (
    tester,
  ) async {
    await tester.pumpWidget(const TextureTestPage(viewId: 2));
    await settle(tester);
    expect(tester.widget<Texture>(find.byType(Texture)).textureId, 7);

    await tester.tap(find.byKey(const ValueKey<String>('size:192')));
    await settle(tester);
    await settle(tester);

    final List<MethodCall> creates = calls
        .where((MethodCall c) => c.method == 'createTexture')
        .toList();
    expect(creates, hasLength(2));
    final Map<Object?, Object?> secondArgs =
        (creates.last.arguments as Map).cast<Object?, Object?>();
    expect(secondArgs['width'], 192);
    expect(secondArgs['height'], 192);
    expect(secondArgs['fps'], 30);

    // The old texture is destroyed before the new one is created.
    final int destroyIndex = calls.indexWhere(
      (MethodCall c) =>
          c.method == 'destroyTexture' &&
          ((c.arguments as Map)['textureId'] as num).toInt() == 7,
    );
    final int secondCreateIndex = calls.lastIndexWhere(
      (MethodCall c) => c.method == 'createTexture',
    );
    expect(destroyIndex, isNonNegative);
    expect(destroyIndex, lessThan(secondCreateIndex));

    expect(find.byType(Texture), findsOneWidget);
    expect(tester.widget<Texture>(find.byType(Texture)).textureId, 8);
    expect(valueOf(tester, 'textureId'), '8');
    expect(valueOf(tester, 'size'), '192 × 192');

    await tester.tap(find.byKey(const ValueKey<String>('fps:60')));
    await settle(tester);
    await settle(tester);
    final List<MethodCall> createsAfterFps = calls
        .where((MethodCall c) => c.method == 'createTexture')
        .toList();
    expect(createsAfterFps, hasLength(3));
    final Map<Object?, Object?> fpsArgs =
        (createsAfterFps.last.arguments as Map).cast<Object?, Object?>();
    expect(fpsArgs['width'], 192);
    expect(fpsArgs['fps'], 60);
    expect(valueOf(tester, 'fps'), '60');

    await tester.pumpWidget(const SizedBox());
    await settle(tester);
  });

  testWidgets('shows an error when creation fails and can retry', (
    tester,
  ) async {
    failNextCreate = true;
    await tester.pumpWidget(const TextureTestPage(viewId: 2));
    await settle(tester);

    expect(find.byType(Texture), findsNothing);
    expect(find.byKey(const ValueKey<String>('textureError')), findsOneWidget);
    expect(find.textContaining('创建失败'), findsOneWidget);

    await tester.tap(find.byKey(const ValueKey<String>('recreate')));
    await settle(tester);
    await settle(tester);

    expect(find.byKey(const ValueKey<String>('textureError')), findsNothing);
    expect(find.byType(Texture), findsOneWidget);
    expect(tester.widget<Texture>(find.byType(Texture)).textureId, 7);
    expect(valueOf(tester, 'state'), 'playing');

    await tester.pumpWidget(const SizedBox());
    await settle(tester);
  });
}
