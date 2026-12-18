import 'package:flutter/gestures.dart';
import 'package:flutter/services.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:material_ui/material_ui.dart';

import 'package:flutter_app/webview_texture_page.dart';

void main() {
  const MethodChannel channel = MethodChannel('qflutter/webtexture');

  late List<MethodCall> calls;
  late Map<int, Map<String, Object?>> infos;
  late Map<int, int> pollCounts;
  late int nextId;
  late bool failNextCreate;

  Map<String, Object?> makeInfo(int id, int width, int height) {
    return <String, Object?>{
      'textureId': id,
      'width': width,
      'height': height,
      'ready': false,
      'error': '',
      'errorDetail': '',
      'browserVersion': '159.0.4402.55',
      'sandboxFallback': false,
      'pixelFormat': 'RGBA8',
      'poolFrames': 0,
      'framesSubmitted': 0,
      'framesUploaded': 0,
      'glReady': true,
      'lastReadbackUs': 0,
      'averageReadbackUs': 0.0,
      'fps': 0.0,
    };
  }

  setUp(() {
    calls = <MethodCall>[];
    infos = <int, Map<String, Object?>>{};
    pollCounts = <int, int>{};
    nextId = 21;
    failNextCreate = false;

    TestDefaultBinaryMessengerBinding.instance.defaultBinaryMessenger
        .setMockMethodCallHandler(channel, (MethodCall call) async {
      calls.add(call);
      final Map<Object?, Object?> args =
          (call.arguments as Map?)?.cast<Object?, Object?>() ??
          <Object?, Object?>{};
      switch (call.method) {
        case 'createWebTexture':
          if (failNextCreate) {
            failNextCreate = false;
            throw PlatformException(
              code: 'WEBVIEW2_CREATE_FAILED',
              message: 'simulated failure',
            );
          }
          final int id = nextId++;
          final int width = (args['width'] as num).toInt();
          final int height = (args['height'] as num).toInt();
          infos[id] = makeInfo(id, width, height);
          return <String, Object?>{
            'textureId': id,
            'width': width,
            'height': height,
          };
        case 'destroyWebTexture':
          final int id = (args['textureId'] as num).toInt();
          infos.remove(id);
          pollCounts.remove(id);
          return null;
        case 'loadUrl':
        case 'loadHtml':
          final int id = (args['textureId'] as num).toInt();
          if (infos[id] != null) {
            infos[id] = Map<String, Object?>.of(infos[id]!)
              ..['ready'] = false;
          }
          return <String, Object?>{'ok': true};
        case 'sendMouse':
          return null;
        case 'getInfo':
          final int id = (args['textureId'] as num).toInt();
          final int n = (pollCounts[id] ?? 0) + 1;
          pollCounts[id] = n;
          final Map<String, Object?> info = Map<String, Object?>.of(
            infos[id]!,
          );
          info['ready'] = n >= 2;
          info['poolFrames'] = n * 4;
          info['framesSubmitted'] = n * 3;
          info['framesUploaded'] = n * 2;
          info['lastReadbackUs'] = 1500;
          info['averageReadbackUs'] = 1600.0;
          info['fps'] = 58.5;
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

  Future<void> pumpPage(WidgetTester tester) async {
    tester.view.physicalSize = const Size(1400, 1000);
    tester.view.devicePixelRatio = 1.0;
    addTearDown(tester.view.reset);
    await tester.pumpWidget(const WebViewTexturePage(viewId: 3));
    await settle(tester);
  }

  String valueOf(WidgetTester tester, String keyName) {
    return tester
            .widget<Text>(find.byKey(ValueKey<String>('value:$keyName')))
            .data ??
        '';
  }

  testWidgets('creates a WebView texture, polls telemetry and destroys it', (
    tester,
  ) async {
    await pumpPage(tester);

    expect(calls.first.method, 'createWebTexture');
    final Map<Object?, Object?> args =
        (calls.first.arguments as Map).cast<Object?, Object?>();
    expect(args['width'], 960);
    expect(args['height'], 540);
    // The homepage defaults to cn.bing.com instead of the bundled demo HTML.
    expect(args['url'], 'https://cn.bing.com/');
    expect(args.containsKey('html'), isFalse);
    final TextField urlField = tester.widget<TextField>(
      find.byKey(const ValueKey<String>('urlField')),
    );
    expect(urlField.controller?.text, 'https://cn.bing.com/');

    expect(find.byType(Texture), findsOneWidget);
    final Texture texture = tester.widget<Texture>(find.byType(Texture));
    expect(texture.textureId, 21);
    expect(valueOf(tester, 'textureId'), '21');
    expect(valueOf(tester, 'size'), '960 × 540');
    expect(valueOf(tester, 'ready'), 'waiting');
    expect(valueOf(tester, 'browserVersion'), '159.0.4402.55');
    expect(valueOf(tester, 'sandboxFallback'), 'false');
    expect(valueOf(tester, 'pixelFormat'), 'RGBA8');
    expect(valueOf(tester, 'poolFrames'), '4');
    expect(valueOf(tester, 'framesSubmitted'), '3');
    expect(valueOf(tester, 'framesUploaded'), '2');
    expect(valueOf(tester, 'glReady'), 'ready');
    expect(valueOf(tester, 'fps'), '58.5');

    // The periodic poll refreshes capture / upload counters and readiness.
    await tester.pump(const Duration(milliseconds: 420));
    await settle(tester);
    expect(
      calls.where((MethodCall c) => c.method == 'getInfo').length,
      greaterThanOrEqualTo(2),
    );
    expect(valueOf(tester, 'ready'), 'ready');
    expect(valueOf(tester, 'poolFrames'), '8');
    expect(valueOf(tester, 'framesSubmitted'), '6');
    expect(valueOf(tester, 'framesUploaded'), '4');
    expect(find.byKey(const ValueKey<String>('webviewWaiting')), findsNothing);

    // Leaving the page destroys the WebView texture.
    await tester.pumpWidget(const SizedBox());
    await settle(tester);
    expect(
      calls.any(
        (MethodCall c) =>
            c.method == 'destroyWebTexture' &&
            ((c.arguments as Map)['textureId'] as num).toInt() == 21,
      ),
      isTrue,
    );
  });

  testWidgets('forwards mouse, wheel and leave events in texture pixels', (
    tester,
  ) async {
    await pumpPage(tester);

    final Rect rect = tester.getRect(
      find.byKey(const ValueKey<String>('webviewSurface')),
    );
    final Offset center = rect.center;

    final TestGesture gesture = await tester.createGesture(
      kind: PointerDeviceKind.mouse,
    );
    await gesture.addPointer(location: Offset.zero);
    await settle(tester);
    await gesture.moveTo(center);
    await gesture.down(center);
    await gesture.moveTo(center + const Offset(30, 15));
    await gesture.up();
    await settle(tester);

    final List<Map<Object?, Object?>> mouseCalls = calls
        .where((MethodCall c) => c.method == 'sendMouse')
        .map((MethodCall c) => (c.arguments as Map).cast<Object?, Object?>())
        .toList();
    final List<String> kinds = mouseCalls
        .map((Map<Object?, Object?> a) => a['kind'] as String)
        .toList();
    expect(kinds, containsAllInOrder(<String>['move', 'leftDown']));
    expect(kinds, contains('leftUp'));

    final Map<Object?, Object?> down = mouseCalls.firstWhere(
      (Map<Object?, Object?> a) => a['kind'] == 'leftDown',
    );
    expect((down['x'] as num).toDouble(), closeTo(480, 6));
    expect((down['y'] as num).toDouble(), closeTo(270, 6));

    // Wheel down maps to a negative Windows wheel delta (-120).
    await tester.sendEventToBinding(
      PointerScrollEvent(position: center, scrollDelta: const Offset(0, 120)),
    );
    await settle(tester);
    final List<Map<Object?, Object?>> wheelCalls = calls
        .where((MethodCall c) => c.method == 'sendMouse')
        .map((MethodCall c) => (c.arguments as Map).cast<Object?, Object?>())
        .where((Map<Object?, Object?> a) => a['kind'] == 'wheel')
        .toList();
    expect(wheelCalls, hasLength(1));
    final Map<Object?, Object?> wheel = wheelCalls.single;
    expect(wheel['wheel'], -120);
    expect((wheel['x'] as num).toDouble(), closeTo(480, 6));

    // Moving the mouse out of the preview sends a leave event.
    await gesture.moveTo(Offset.zero);
    await settle(tester);
    await gesture.removePointer();
    await settle(tester);
    final Iterable<String> allKinds = calls
        .where((MethodCall c) => c.method == 'sendMouse')
        .map((MethodCall c) => (c.arguments as Map)['kind'] as String);
    expect(allKinds, contains('leave'));

    await tester.pumpWidget(const SizedBox());
    await settle(tester);
  });

  testWidgets('load URL and demo HTML through the channel', (tester) async {
    await pumpPage(tester);

    await tester.enterText(
      find.byKey(const ValueKey<String>('urlField')),
      'https://flutter.dev',
    );
    await tester.tap(find.byKey(const ValueKey<String>('loadUrl')));
    await settle(tester);
    final MethodCall loadUrl = calls.lastWhere(
      (MethodCall c) => c.method == 'loadUrl',
    );
    final Map<Object?, Object?> urlArgs =
        (loadUrl.arguments as Map).cast<Object?, Object?>();
    expect(urlArgs['textureId'], 21);
    expect(urlArgs['url'], 'https://flutter.dev');

    await tester.tap(find.byKey(const ValueKey<String>('loadDemo')));
    await settle(tester);
    final MethodCall loadHtml = calls.lastWhere(
      (MethodCall c) => c.method == 'loadHtml',
    );
    final Map<Object?, Object?> htmlArgs =
        (loadHtml.arguments as Map).cast<Object?, Object?>();
    expect(htmlArgs['textureId'], 21);
    expect(htmlArgs['html'], contains('<canvas'));

    await tester.pumpWidget(const SizedBox());
    await settle(tester);
  });

  testWidgets('changing size recreates the texture', (tester) async {
    await pumpPage(tester);
    expect(tester.widget<Texture>(find.byType(Texture)).textureId, 21);

    await tester.tap(
      find.byKey(const ValueKey<String>('size:640x360')),
    );
    await settle(tester);
    await settle(tester);

    final List<MethodCall> creates = calls
        .where((MethodCall c) => c.method == 'createWebTexture')
        .toList();
    expect(creates, hasLength(2));
    final Map<Object?, Object?> secondArgs =
        (creates.last.arguments as Map).cast<Object?, Object?>();
    expect(secondArgs['width'], 640);
    expect(secondArgs['height'], 360);

    // The old texture is destroyed before the new one is created.
    final int destroyIndex = calls.indexWhere(
      (MethodCall c) =>
          c.method == 'destroyWebTexture' &&
          ((c.arguments as Map)['textureId'] as num).toInt() == 21,
    );
    final int secondCreateIndex = calls.lastIndexWhere(
      (MethodCall c) => c.method == 'createWebTexture',
    );
    expect(destroyIndex, isNonNegative);
    expect(destroyIndex, lessThan(secondCreateIndex));

    expect(find.byType(Texture), findsOneWidget);
    expect(tester.widget<Texture>(find.byType(Texture)).textureId, 22);
    expect(valueOf(tester, 'textureId'), '22');
    expect(valueOf(tester, 'size'), '640 × 360');

    await tester.pumpWidget(const SizedBox());
    await settle(tester);
  });

  testWidgets('shows an error when creation fails and can retry', (
    tester,
  ) async {
    failNextCreate = true;
    await pumpPage(tester);

    expect(find.byType(Texture), findsNothing);
    expect(find.byKey(const ValueKey<String>('webviewError')), findsOneWidget);
    expect(find.textContaining('创建失败'), findsOneWidget);

    await tester.tap(find.byKey(const ValueKey<String>('recreate')));
    await settle(tester);
    await settle(tester);

    expect(find.byKey(const ValueKey<String>('webviewError')), findsNothing);
    expect(find.byType(Texture), findsOneWidget);
    expect(tester.widget<Texture>(find.byType(Texture)).textureId, 21);

    await tester.pumpWidget(const SizedBox());
    await settle(tester);
  });
}
