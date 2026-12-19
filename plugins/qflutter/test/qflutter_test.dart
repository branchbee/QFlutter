import 'dart:typed_data';

import 'package:flutter/services.dart';
import 'package:flutter_test/flutter_test.dart';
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
}