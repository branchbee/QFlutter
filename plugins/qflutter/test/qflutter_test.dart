import 'dart:typed_data';

import 'package:flutter/gestures.dart' show kPrimaryButton;
import 'package:flutter/services.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:material_ui/material_ui.dart';
import 'package:qflutter/qflutter.dart';

void main() {
  final binding = TestWidgetsFlutterBinding.ensureInitialized();
  final messenger = binding.defaultBinaryMessenger;

  void mock(MethodChannel channel, Future<Object?> Function(MethodCall call) handler) {
    messenger.setMockMethodCallHandler(channel, handler);
  }

  tearDown(() {
    messenger.setMockMethodCallHandler(const MethodChannel('qflutter/window'), null);
    messenger.setMockMethodCallHandler(const MethodChannel('qflutter/video'), null);
    messenger.setMockMethodCallHandler(const MethodChannel('qflutter/clipboard'), null);
  });

  group('window', () {
    const channel = MethodChannel('qflutter/window');

    test('getSize parses positional [w,h] into Size', () async {
      mock(channel, (call) async {
        expect(call.method, 'getSize');
        return <double>[800, 600];
      });
      expect(await QFlutter.window.getSize(), const Size(800, 600));
    });

    test('setSize sends doubles and returns applied size', () async {
      mock(channel, (call) async {
        expect(call.method, 'setSize');
        final args = call.arguments as Map;
        expect(args['width'], 1024.0);
        expect(args['height'], 768.0);
        expect(args['viewId'], 3.0);
        return <double>[1024, 768];
      });
      expect(await QFlutter.window.setSize(1024, 768, viewId: 3), const Size(1024, 768));
    });

    test('openWindow returns int view id', () async {
      mock(channel, (call) async {
        expect(call.method, 'createWindow');
        return 5.0;
      });
      expect(await QFlutter.window.openWindow(), 5);
    });

    test('PlatformException maps to QFlutterException', () async {
      mock(channel, (call) async {
        throw PlatformException(code: 'NO_SUCH_WINDOW', message: 'gone');
      });
      await expectLater(
        QFlutter.window.getSize(viewId: 99),
        throwsA(isA<QFlutterException>()
            .having((e) => e.code, 'code', 'NO_SUCH_WINDOW')),
      );
    });

    test('rejects non-positive size before calling host', () async {
      await expectLater(
        QFlutter.window.setSize(0, 100),
        throwsA(isA<QFlutterException>()
            .having((e) => e.code, 'code', 'INVALID_ARGS')),
      );
    });

    test('getWindowState parses the shell state map', () async {
      mock(channel, (call) async {
        expect(call.method, 'getWindowState');
        return <String, Object?>{
          'viewId': 2,
          'maximized': true,
          'minimized': false,
          'fullScreen': false,
          'active': true,
          'visible': true,
          'frameless': true,
          'alwaysOnTop': false,
          'opacity': 0.9,
          'x': 100,
          'y': 200,
          'width': 1200,
          'height': 800,
        };
      });
      final state = await QFlutter.window.getWindowState(viewId: 2);
      expect(state.viewId, 2);
      expect(state.maximized, isTrue);
      expect(state.frameless, isTrue);
      expect(state.opacity, 0.9);
      expect(state.bounds, const Rect.fromLTWH(100, 200, 1200, 800));
    });

    test('setBounds sends x/y/width/height as doubles', () async {
      mock(channel, (call) async {
        expect(call.method, 'setBounds');
        final args = call.arguments as Map;
        expect(args['x'], 10.0);
        expect(args['y'], 20.0);
        expect(args['width'], 640.0);
        expect(args['height'], 480.0);
        return null;
      });
      await QFlutter.window.setBounds(const Rect.fromLTWH(10, 20, 640, 480));
    });

    test('getScreens parses each display', () async {
      mock(channel, (call) async {
        expect(call.method, 'getScreens');
        return <Object?>[
          <String, Object?>{
            'name': 'PRIMARY',
            'x': 0,
            'y': 0,
            'width': 1920,
            'height': 1080,
            'devicePixelRatio': 1.5,
            'isPrimary': true,
          },
          <String, Object?>{
            'name': 'SECOND',
            'x': 1920,
            'y': 0,
            'width': 2560,
            'height': 1440,
            'devicePixelRatio': 1.0,
            'isPrimary': false,
          },
        ];
      });
      final screens = await QFlutter.window.getScreens();
      expect(screens.length, 2);
      expect(screens[0].isPrimary, isTrue);
      expect(screens[0].devicePixelRatio, 1.5);
      expect(screens[1].geometry, const Rect.fromLTWH(1920, 0, 2560, 1440));
    });

    test('startSystemResize sends the edge wire name', () async {
      mock(channel, (call) async {
        expect(call.method, 'startSystemResize');
        final args = call.arguments as Map;
        expect(args['edge'], 'bottomRight');
        expect(args['viewId'], 4.0);
        return null;
      });
      await QFlutter.window.startSystemResize(WindowEdge.bottomRight, viewId: 4);
    });

    test('openWindow forwards frameless/alwaysOnTop/opacity', () async {
      mock(channel, (call) async {
        expect(call.method, 'createWindow');
        final args = call.arguments as Map;
        expect(args['frameless'], true);
        expect(args['alwaysOnTop'], true);
        expect(args['opacity'], 0.8);
        return 9.0;
      });
      expect(
        await QFlutter.window.openWindow(frameless: true, alwaysOnTop: true, opacity: 0.8),
        9,
      );
    });

    test('rejects out-of-range opacity before calling host', () async {
      await expectLater(
        QFlutter.window.setOpacity(1.5),
        throwsA(isA<QFlutterException>()
            .having((e) => e.code, 'code', 'INVALID_ARGS')),
      );
    });

    test('onWindowState push is decoded into a typed stream event', () async {
      final api = QFlutter.window;
      final future = api.onWindowState.first;
      const codec = StandardMethodCodec();
      final data = codec.encodeMethodCall(const MethodCall('onWindowState', <String, Object?>{
        'viewId': 0,
        'maximized': true,
        'minimized': false,
        'fullScreen': false,
        'active': true,
        'visible': true,
        'frameless': false,
        'alwaysOnTop': false,
        'opacity': 1.0,
        'x': 0,
        'y': 0,
        'width': 1100,
        'height': 720,
      }));
      await messenger.handlePlatformMessage('qflutter/window', data, (_) {});
      final state = await future;
      expect(state.viewId, 0);
      expect(state.maximized, isTrue);
      expect(state.size, const Size(1100, 720));
    });

    test('setTitle sends the title string', () async {
      mock(channel, (call) async {
        expect(call.method, 'setTitle');
        expect((call.arguments as Map)['title'], 'Hello');
        expect((call.arguments as Map)['viewId'], 2.0);
        return null;
      });
      await QFlutter.window.setTitle('Hello', viewId: 2);
    });

    test('getTitle returns the host string', () async {
      mock(channel, (call) async {
        expect(call.method, 'getTitle');
        return 'My Window';
      });
      expect(await QFlutter.window.getTitle(), 'My Window');
    });

    test('setMaxSize sends doubles and 0 clears', () async {
      mock(channel, (call) async {
        expect(call.method, 'setMaxSize');
        final args = call.arguments as Map;
        expect(args['width'], 1600.0);
        expect(args['height'], 0.0);
        return null;
      });
      await QFlutter.window.setMaxSize(1600, 0);
    });

    test('setMaxSize rejects negative before calling host', () async {
      await expectLater(
        QFlutter.window.setMaxSize(-1, 100),
        throwsA(isA<QFlutterException>()
            .having((e) => e.code, 'code', 'INVALID_ARGS')),
      );
    });

    test('setResizable forwards the enabled flag', () async {
      mock(channel, (call) async {
        expect(call.method, 'setResizable');
        expect((call.arguments as Map)['enabled'], false);
        return null;
      });
      await QFlutter.window.setResizable(false);
    });

    test('setIcon forwards the path and clears with empty string', () async {
      final seen = <Object?>[];
      mock(channel, (call) async {
        expect(call.method, 'setIcon');
        seen.add((call.arguments as Map)['path']);
        return null;
      });
      await QFlutter.window.setIcon('C:/app/icon.png');
      await QFlutter.window.setIcon(null);
      expect(seen, ['C:/app/icon.png', '']);
    });

    test('requestAttention sends count/continuous', () async {
      mock(channel, (call) async {
        expect(call.method, 'requestAttention');
        final args = call.arguments as Map;
        expect(args['count'], 5.0);
        expect(args['continuous'], false);
        return null;
      });
      await QFlutter.window.requestAttention(count: 5);
    });

    test('requestAttention rejects out-of-range count before calling host', () async {
      await expectLater(
        QFlutter.window.requestAttention(count: 0),
        throwsA(isA<QFlutterException>()
            .having((e) => e.code, 'code', 'INVALID_ARGS')),
      );
    });
  });

  group('audio inbound events', () {
    test('onState push is decoded into a typed stream event', () async {
      final api = QFlutter.audio;
      final future = api.onState.first;
      const codec = StandardMethodCodec();
      final data = codec.encodeMethodCall(const MethodCall('onState', <String, Object?>{
        'state': 'playing',
        'title': 'song',
        'positionMs': 1234,
        'durationMs': 5000,
        'volume': 0.8,
        'loop': true,
      }));
      await messenger.handlePlatformMessage('qflutter/audio', data, (_) {});
      final state = await future;
      expect(state.state, MediaState.playing);
      expect(state.title, 'song');
      expect(state.positionMs, 1234);
      expect(state.loop, true);
      expect(api.lastState?.state, MediaState.playing);
    });

    test('onSpectrum push decodes bands', () async {
      final api = QFlutter.audio;
      final future = api.onSpectrum.first;
      const codec = StandardMethodCodec();
      final data = codec.encodeMethodCall(MethodCall('onSpectrum', <String, Object?>{
        'bands': Float64List.fromList(<double>[0.1, 0.2, 0.3]),
        'level': 0.5,
        'bass': 0.4,
        'positionMs': 10,
        'durationMs': 100,
        'state': 'playing',
      }));
      await messenger.handlePlatformMessage('qflutter/audio', data, (_) {});
      final spectrum = await future;
      expect(spectrum.bands, <double>[0.1, 0.2, 0.3]);
      expect(spectrum.level, 0.5);
    });
  });

  group('video', () {
    const channel = MethodChannel('qflutter/video');

    test('createVideo parses ids and dimensions', () async {
      mock(channel, (call) async {
        expect(call.method, 'createVideo');
        final args = call.arguments as Map;
        expect(args['mode'], 'texture');
        expect(args['width'], 1280.0);
        return <String, Object?>{
          'videoId': 7,
          'textureId': 42,
          'mode': 'texture',
          'width': 1280,
          'height': 720,
        };
      });
      final created = await QFlutter.video.createVideo(width: 1280, height: 720);
      expect(created.videoId, 7);
      expect(created.textureId, 42);
      expect(created.width, 1280);
    });

    test('onVideoState push updates per-session last state', () async {
      final api = QFlutter.video;
      final future = api.onVideoState.first;
      const codec = StandardMethodCodec();
      final data = codec.encodeMethodCall(const MethodCall('onVideoState', <String, Object?>{
        'state': 'paused',
        'videoId': 7,
        'positionMs': 999,
        'muted': true,
      }));
      await messenger.handlePlatformMessage('qflutter/video', data, (_) {});
      final state = await future;
      expect(state.videoId, 7);
      expect(state.state, MediaState.paused);
      expect(api.lastState(7)?.positionMs, 999);
      expect(state.isPlaying, isFalse);
      expect(state.isPaused, isTrue);
      expect(state.displayAspectRatio, closeTo(16 / 9, 1e-9));
      final VideoState rotated = state.copyWith(
        videoWidth: 1920,
        videoHeight: 1080,
        rotation: 90,
        volume: 3.0,
        rate: 9.0,
      );
      expect(rotated.displayAspectRatio, closeTo(1080 / 1920, 1e-9));
      expect(rotated.volume, 1.0);
      expect(rotated.rate, 4.0);
      expect(rotated.muted, isTrue);
    });
  });

  group('clipboard', () {
    const channel = MethodChannel('qflutter/clipboard');

    test('setText sends the string and getText returns it', () async {
      String stored = '';
      mock(channel, (call) async {
        final args = (call.arguments as Map?)?.cast<Object?, Object?>();
        switch (call.method) {
          case 'setText':
            stored = args!['text'] as String;
            return <String, Object?>{'ok': true, 'chars': stored.length};
          case 'getText':
            return <String, Object?>{'ok': true, 'text': stored};
          case 'hasText':
            return <String, Object?>{'ok': true, 'hasText': stored.isNotEmpty};
          case 'clear':
            stored = '';
            return null;
          case 'getFormats':
            return <String, Object?>{
              'ok': true,
              'formats': stored.isEmpty ? <String>[] : <String>['text/plain'],
            };
          default:
            throw PlatformException(code: 'NO_SUCH_METHOD');
        }
      });

      final ClipboardApi api = QFlutter.clipboard;
      expect(await api.hasText(), isFalse);
      expect(await api.getText(), '');
      expect(await api.getFormats(), isEmpty);

      await api.setText('你好 clipboard');
      expect(await api.hasText(), isTrue);
      expect(await api.getText(), '你好 clipboard');
      expect(await api.getFormats(), <String>['text/plain']);

      await api.setText('');
      expect(await api.hasText(), isFalse);
      await api.setText('again');
      await api.clear();
      expect(await api.getText(), '');
      expect(await api.hasText(), isFalse);
    });

    test('maps host errors to QFlutterException', () async {
      mock(channel, (call) async {
        throw PlatformException(code: 'CLIPBOARD_TOO_LARGE', message: 'too big');
      });
      await expectLater(
        QFlutter.clipboard.setText('x'),
        throwsA(isA<QFlutterException>()
            .having((e) => e.code, 'code', 'CLIPBOARD_TOO_LARGE')
            .having((e) => e.message, 'message', 'too big')),
      );
    });
  });

  group('window shell widgets', () {
    late List<MethodCall> calls;

    void mockWindow() {
      calls = <MethodCall>[];
      mock(const MethodChannel('qflutter/window'), (call) async {
        calls.add(call);
        switch (call.method) {
          case 'getWindowState':
            return <String, Object?>{
              'viewId': 7,
              'maximized': false,
              'minimized': false,
              'fullScreen': false,
              'active': true,
              'visible': true,
              'frameless': true,
              'alwaysOnTop': false,
              'opacity': 1.0,
              'x': 0.0,
              'y': 0.0,
              'width': 400.0,
              'height': 300.0,
            };
          case 'toggleMaximize':
            return <String, Object?>{
              'viewId': 7,
              'maximized': true,
              'minimized': false,
              'fullScreen': false,
              'active': true,
              'visible': true,
              'frameless': true,
              'alwaysOnTop': false,
              'opacity': 1.0,
              'x': 0.0,
              'y': 0.0,
              'width': 800.0,
              'height': 600.0,
            };
          default:
            return null;
        }
      });
    }

    List<String> methods() => calls.map((c) => c.method).toList();

    Future<void> send(
      WidgetTester tester,
      int pointer,
      Offset position,
      Duration timeStamp, {
      required bool down,
    }) async {
      final int viewId = tester.view.viewId;
      if (down) {
        tester.binding.handlePointerEvent(PointerDownEvent(
          viewId: viewId,
          pointer: pointer,
          position: position,
          buttons: kPrimaryButton,
          timeStamp: timeStamp,
        ));
      } else {
        tester.binding.handlePointerEvent(PointerUpEvent(
          viewId: viewId,
          pointer: pointer,
          position: position,
          buttons: 0,
          timeStamp: timeStamp,
        ));
      }
      await tester.pump();
    }

    Future<void> pumpArea(WidgetTester tester) async {
      await tester.pumpWidget(
        Directionality(
          textDirection: TextDirection.ltr,
          child: Align(
            alignment: Alignment.topLeft,
            child: DragToMoveArea(
              viewId: 7,
              child: const SizedBox(width: 200, height: 40),
            ),
          ),
        ),
      );
    }

    testWidgets('every press starts a system move even if a release was lost',
        (tester) async {
      mockWindow();
      await pumpArea(tester);

      // First press, with no release ever delivered (the OS move loop took it).
      await send(tester, 1, const Offset(50, 20), Duration.zero, down: true);
      expect(methods(), contains('startSystemMove'));

      calls.clear();

      // Pressing again after returning from the background must still move.
      await send(tester, 2, const Offset(50, 20),
          const Duration(milliseconds: 800), down: true);
      expect(methods(), contains('startSystemMove'));

      await send(tester, 2, const Offset(50, 20),
          const Duration(milliseconds: 820), down: false);
    });

    testWidgets('double press toggles maximize instead of moving again',
        (tester) async {
      mockWindow();
      await pumpArea(tester);

      await send(tester, 1, const Offset(50, 20), Duration.zero, down: true);
      await send(tester, 1, const Offset(50, 20),
          const Duration(milliseconds: 40), down: false);
      calls.clear();

      await send(tester, 2, const Offset(52, 21),
          const Duration(milliseconds: 120), down: true);
      expect(methods(), contains('toggleMaximize'));
      expect(methods(), isNot(contains('startSystemMove')));

      await send(tester, 2, const Offset(52, 21),
          const Duration(milliseconds: 160), down: false);
    });

    testWidgets('slow second press drags instead of maximizing', (tester) async {
      mockWindow();
      await pumpArea(tester);

      await send(tester, 1, const Offset(50, 20), Duration.zero, down: true);
      await send(tester, 1, const Offset(50, 20),
          const Duration(milliseconds: 40), down: false);
      calls.clear();

      await send(tester, 2, const Offset(50, 20),
          const Duration(milliseconds: 600), down: true);
      expect(methods(), contains('startSystemMove'));
      expect(methods(), isNot(contains('toggleMaximize')));

      await send(tester, 2, const Offset(50, 20),
          const Duration(milliseconds: 640), down: false);
    });

    testWidgets('resize border handles start a system resize on press',
        (tester) async {
      mockWindow();
      await tester.pumpWidget(
        Directionality(
          textDirection: TextDirection.ltr,
          child: Align(
            alignment: Alignment.topLeft,
            child: WindowResizeBorder(
              viewId: 7,
              child: const SizedBox(width: 200, height: 200),
            ),
          ),
        ),
      );

      // Bottom-right corner handle.
      await send(tester, 1, const Offset(198, 198), Duration.zero, down: true);
      await send(tester, 1, const Offset(198, 198),
          const Duration(milliseconds: 20), down: false);
      final MethodCall corner =
          calls.firstWhere((c) => c.method == 'startSystemResize');
      expect((corner.arguments as Map)['edge'], 'bottomRight');

      calls.clear();

      // Left edge handle.
      await send(tester, 2, const Offset(2, 100),
          const Duration(milliseconds: 100), down: true);
      await send(tester, 2, const Offset(2, 100),
          const Duration(milliseconds: 120), down: false);
      final MethodCall left =
          calls.firstWhere((c) => c.method == 'startSystemResize');
      expect((left.arguments as Map)['edge'], 'left');
    });
  });
}