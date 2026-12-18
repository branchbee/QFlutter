import 'dart:io';

import 'package:flutter/services.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:material_ui/material_ui.dart';

import 'package:flutter_app/audio_spectrum_page.dart';

/// Reads the bundled demo assets straight from the package directory so
/// widget tests do not depend on the engine's asynchronous `flutter/assets`
/// replies under FakeAsync.
class _FileAssetBundle extends CachingAssetBundle {
  @override
  Future<ByteData> load(String key) async {
    final Uint8List bytes = File(key).readAsBytesSync();
    return ByteData.sublistView(bytes);
  }

  @override
  Future<String> loadString(String key, {bool cache = true}) async {
    return File(key).readAsStringSync();
  }
}

void main() {
  TestWidgetsFlutterBinding.ensureInitialized();

  // ------------------------------------------------------------------ models
  group('LrcDocument', () {
    test('parses metadata, timestamps, translations and multi tags', () {
      const String source = '''
[ti:Neon Horizon]
[ar:QFlutter Synth Lab]
[al:Embedded Sessions]
[total:34000]
[00:02.00]第一行
[00:02.00]First line
[00:06.50]第二行
[00:10.5]第三行
[00:12.00][00:14.00]副歌
''';
      final LrcDocument doc = LrcDocument.parse(source);
      expect(doc.title, 'Neon Horizon');
      expect(doc.artist, 'QFlutter Synth Lab');
      expect(doc.album, 'Embedded Sessions');
      expect(doc.total, const Duration(milliseconds: 34000));
      expect(doc.lines.length, 5);
      expect(doc.lines[0].time, const Duration(seconds: 2));
      expect(doc.lines[0].text, '第一行');
      expect(doc.lines[0].translation, 'First line');
      expect(doc.lines[1].time, const Duration(milliseconds: 6500));
      expect(doc.lines[1].text, '第二行');
      expect(doc.lines[1].translation, '');
      expect(doc.lines[2].time, const Duration(milliseconds: 10500));
      expect(doc.lines[3].time, const Duration(seconds: 12));
      expect(doc.lines[3].text, '副歌');
      expect(doc.lines[4].time, const Duration(seconds: 14));
      expect(doc.lines[4].text, '副歌');
    });

    test('activeIndexAt finds the last line at or before a position', () {
      final LrcDocument doc = LrcDocument.parse('''
[00:02.00]A
[00:06.00]B
[00:10.00]C
''');
      expect(doc.activeIndexAt(const Duration(seconds: 1)), -1);
      expect(doc.activeIndexAt(const Duration(seconds: 2)), 0);
      expect(doc.activeIndexAt(const Duration(milliseconds: 5999)), 0);
      expect(doc.activeIndexAt(const Duration(seconds: 6)), 1);
      expect(doc.activeIndexAt(const Duration(seconds: 20)), 2);
      expect(doc.lines.length, 3);
    });

    test('ignores malformed lines and empty documents stay empty', () {
      final LrcDocument doc = LrcDocument.parse('''
no tags here
[00:xx.00]broken
[00:03.00]ok
''');
      expect(doc.lines.length, 1);
      expect(doc.lines.single.text, 'ok');
      expect(LrcDocument.parse('').lines, isEmpty);
      expect(LrcDocument.parse('').activeIndexAt(Duration.zero), -1);
    });
  });

  group('BandSmoother', () {
    test('rises quickly toward the target and decays monotonically', () {
      final BandSmoother smoother = BandSmoother();
      smoother.setTarget(<double>[0.8]);
      smoother.tick(1 / 60);
      final double first = smoother.display[0];
      expect(first, greaterThan(0.0));
      expect(first, lessThan(0.8));
      for (int i = 0; i < 10; i++) {
        smoother.tick(1 / 60);
      }
      expect(smoother.display[0], greaterThan(0.6));

      smoother.setTarget(<double>[0.0]);
      double prev = smoother.display[0];
      for (int i = 0; i < 60; i++) {
        smoother.tick(1 / 60);
        expect(smoother.display[0], lessThanOrEqualTo(prev + 1e-9));
        prev = smoother.display[0];
      }
      expect(prev, lessThan(0.02));
    });

    test('clamps out-of-range values and ignores non-finite input', () {
      final BandSmoother smoother = BandSmoother();
      smoother.setTarget(<double>[2.0, -1.0, double.nan]);
      expect(smoother.target[0], 1.0);
      expect(smoother.target[1], 0.0);
      expect(smoother.target[2], 0.0);
    });
  });

  // ------------------------------------------------------------------- page
  group('AudioSpectrumPage', () {
    const MethodChannel channel = MethodChannel('qflutter/audio');
    const StandardMethodCodec codec = StandardMethodCodec();

    late List<MethodCall> calls;
    late bool failOpen;
    late String pickPath;

    Map<String, Object?> stateMap({
      String state = 'playing',
      String title = 'Neon Horizon',
      String artist = 'QFlutter Synth Lab',
      String album = 'Embedded Sessions',
      int durationMs = 34000,
      int positionMs = 0,
      String error = '',
      bool loop = true,
      double volume = 0.8,
    }) {
      return <String, Object?>{
        'state': state,
        'title': title,
        'artist': artist,
        'album': album,
        'path': r'C:\tmp\neon_horizon.mp3',
        'durationMs': durationMs,
        'positionMs': positionMs,
        'volume': volume,
        'loop': loop,
        'sampleRate': 44100,
        'channels': 2,
        'sampleFormat': 'float32',
        'hasMedia': true,
        'error': error,
        'level': 0.42,
        'bass': 0.61,
        'audioBuffers': 12,
        'decodedFrames': 49152,
      };
    }

    Future<void> sendNative(String method, Map<String, Object?> args) async {
      await TestDefaultBinaryMessengerBinding.instance.defaultBinaryMessenger
          .handlePlatformMessage(
            'qflutter/audio',
            codec.encodeMethodCall(MethodCall(method, args)),
            (ByteData? data) {},
          );
    }

    setUp(() {
      calls = <MethodCall>[];
      failOpen = false;
      pickPath = '';
      TestDefaultBinaryMessengerBinding.instance.defaultBinaryMessenger
          .setMockMethodCallHandler(channel, (MethodCall call) async {
            calls.add(call);
            switch (call.method) {
              case 'open':
                if (failOpen) {
                  throw PlatformException(
                    code: 'OPEN_FAILED',
                    message: 'simulated open failure',
                  );
                }
                final Map<Object?, Object?> args =
                    (call.arguments as Map?)?.cast<Object?, Object?>() ??
                    <Object?, Object?>{};
                return <String, Object?>{
                  'ok': true,
                  'path': args['path'],
                  'title': 'Neon Horizon',
                };
              case 'play':
              case 'pause':
              case 'stop':
              case 'setLoop':
              case 'setVolume':
              case 'release':
                return <String, Object?>{'ok': true};
              case 'seek':
                return <String, Object?>{'ok': true, 'positionMs': 0};
              case 'pickFile':
                return <String, Object?>{'path': pickPath};
              default:
                throw PlatformException(code: 'NO_SUCH_METHOD');
            }
          });
    });

    tearDown(() {
      TestDefaultBinaryMessengerBinding.instance.defaultBinaryMessenger
          .setMockMethodCallHandler(channel, null);
    });

    Future<void> pumpPage(WidgetTester tester) async {
      tester.view.physicalSize = const Size(1400, 960);
      tester.view.devicePixelRatio = 1.0;
      addTearDown(tester.view.reset);
      // UniqueKey forces a fresh State per test; without it the reused
      // element tree would keep the previous test's page alive.
      await tester.pumpWidget(
        AudioSpectrumPage(
          key: UniqueKey(),
          viewId: 9,
          bundle: _FileAssetBundle(),
        ),
      );
      for (int i = 0; i < 6; i++) {
        await tester.pump(const Duration(milliseconds: 40));
      }
    }

    List<String> methods() => calls.map((MethodCall c) => c.method).toList();

    MethodCall lastCall(String method) =>
        calls.lastWhere((MethodCall c) => c.method == method);

    testWidgets('loads the demo track, lyrics and auto-plays on startup', (
      WidgetTester tester,
    ) async {
      await pumpPage(tester);

      expect(find.text('Neon Horizon'), findsWidgets);
      expect(find.text('QFlutter Synth Lab · Embedded Sessions'), findsOne);
      expect(find.text('音频频谱播放器'), findsOne);
      expect(find.byKey(const ValueKey<String>('spectrum-canvas')), findsOne);

      final List<String> sequence = methods();
      expect(sequence, containsAllInOrder(<String>['open', 'setLoop', 'setVolume', 'play']));
      final MethodCall openCall = lastCall('open');
      final String path =
          ((openCall.arguments as Map)['path'] as String);
      expect(path, endsWith('neon_horizon.mp3'));
      final File tempFile = File(path);
      expect(tempFile.existsSync(), isTrue);
      expect(tempFile.lengthSync(), greaterThan(100000));
      expect(
        (lastCall('setLoop').arguments as Map)['enabled'],
        isTrue,
      );
      expect(
        ((lastCall('setVolume').arguments as Map)['volume'] as num).toDouble(),
        0.8,
      );

      // Built-in LRC lyrics are shown with the first line active at 0 ms.
      expect(find.text('夜色落进电路  霓虹开始呼吸'), findsOne);
      expect(find.byKey(const ValueKey<String>('lyrics-list')), findsOne);
    });

    testWidgets('play/pause button follows native state events', (
      WidgetTester tester,
    ) async {
      await pumpPage(tester);
      expect(find.byKey(const ValueKey<String>('play-pause-button')), findsOne);
      expect(find.byIcon(Icons.play_arrow_rounded), findsOne);

      await sendNative('onState', stateMap(state: 'playing'));
      await tester.pump(const Duration(milliseconds: 30));
      expect(find.text('正在播放'), findsOne);
      expect(find.byIcon(Icons.pause_rounded), findsOne);

      calls.clear();
      await tester.tap(find.byKey(const ValueKey<String>('play-pause-button')));
      await tester.pump(const Duration(milliseconds: 30));
      expect(methods(), contains('pause'));

      await sendNative('onState', stateMap(state: 'paused', positionMs: 4000));
      await tester.pump(const Duration(milliseconds: 30));
      expect(find.text('已暂停'), findsOne);
      expect(find.byIcon(Icons.play_arrow_rounded), findsOne);

      calls.clear();
      await tester.tap(find.byKey(const ValueKey<String>('play-pause-button')));
      await tester.pump(const Duration(milliseconds: 30));
      // Paused -> resume without seeking.
      expect(methods(), <String>['play']);

      await sendNative('onState', stateMap(state: 'ended', positionMs: 34000));
      await tester.pump(const Duration(milliseconds: 30));
      expect(find.text('播放结束'), findsOne);
      calls.clear();
      await tester.tap(find.byKey(const ValueKey<String>('play-pause-button')));
      await tester.pump(const Duration(milliseconds: 30));
      expect(methods(), <String>['seek', 'play']);
      expect((lastCall('seek').arguments as Map)['positionMs'], 0);
    });

    testWidgets('spectrum events drive progress time and lyric highlight', (
      WidgetTester tester,
    ) async {
      await pumpPage(tester);
      await sendNative('onState', stateMap(state: 'playing'));
      await tester.pump(const Duration(milliseconds: 30));

      final List<double> bands = List<double>.filled(64, 0.0);
      bands[10] = 0.9;
      bands[27] = 0.6;
      bands[55] = 0.4;
      await sendNative('onSpectrum', <String, Object?>{
        'bands': bands,
        'level': 0.55,
        'bass': 0.7,
        'positionMs': 10500,
        'durationMs': 34000,
        'state': 'playing',
        'audioBuffers': 42,
      });
      for (int i = 0; i < 5; i++) {
        await tester.pump(const Duration(milliseconds: 40));
      }

      expect(find.text('0:10'), findsWidgets);
      expect(find.text('0:34'), findsWidgets);
      expect(find.text('正在播放'), findsOne);

      // The line at 00:10 (index 3) is active and gets the gradient
      // ShaderMask internally; inactive tiles have no ShaderMask of their own.
      expect(find.text('沿着脉冲的轨迹  我们逆风前行'), findsOne);
      expect(
        find.descendant(
          of: find.byKey(const ValueKey<String>('lyric-line-3')),
          matching: find.byType(ShaderMask),
        ),
        findsOne,
      );
      expect(
        find.descendant(
          of: find.byKey(const ValueKey<String>('lyric-line-1')),
          matching: find.byType(ShaderMask),
        ),
        findsNothing,
      );

      // A later position moves the highlight forward.
      await sendNative('onSpectrum', <String, Object?>{
        'bands': bands,
        'level': 0.2,
        'bass': 0.1,
        'positionMs': 27000,
        'durationMs': 34000,
        'state': 'playing',
      });
      for (int i = 0; i < 5; i++) {
        await tester.pump(const Duration(milliseconds: 40));
      }
      expect(find.text('让光沿着频谱流淌  一直到天明'), findsOne);
      expect(
        find.descendant(
          of: find.byKey(const ValueKey<String>('lyric-line-7')),
          matching: find.byType(ShaderMask),
        ),
        findsOne,
      );
      expect(
        find.descendant(
          of: find.byKey(const ValueKey<String>('lyric-line-3')),
          matching: find.byType(ShaderMask),
        ),
        findsNothing,
      );
    });

    testWidgets('loop toggle and volume slider call the host', (
      WidgetTester tester,
    ) async {
      await pumpPage(tester);
      expect(find.byIcon(Icons.repeat_one_rounded), findsOne);

      calls.clear();
      await tester.tap(find.byKey(const ValueKey<String>('loop-button')));
      await tester.pump(const Duration(milliseconds: 30));
      expect(find.byIcon(Icons.repeat_rounded), findsOne);
      expect(
        (lastCall('setLoop').arguments as Map)['enabled'],
        isFalse,
      );

      calls.clear();
      final Finder volumeSlider = find.byKey(
        const ValueKey<String>('volume-slider'),
      );
      await tester.drag(volumeSlider, const Offset(-80, 0));
      await tester.pump(const Duration(milliseconds: 30));
      final MethodCall volumeCall = lastCall('setVolume');
      final double volume =
          ((volumeCall.arguments as Map)['volume'] as num).toDouble();
      expect(volume, lessThan(0.8));
      expect(volume, greaterThanOrEqualTo(0.0));
      expect(find.text('${(volume * 100).round()}%'), findsOne);
    });

    testWidgets('restart button seeks to zero then plays', (
      WidgetTester tester,
    ) async {
      await pumpPage(tester);
      calls.clear();
      await tester.tap(find.byKey(const ValueKey<String>('restart-button')));
      await tester.pump(const Duration(milliseconds: 30));
      expect(methods(), <String>['seek', 'play']);
      expect((lastCall('seek').arguments as Map)['positionMs'], 0);
    });

    testWidgets('picking a local file opens it and loads its sidecar LRC', (
      WidgetTester tester,
    ) async {
      final Directory dir = Directory.systemTemp.createTempSync('qfaudio_test_');
      addTearDown(() {
        if (dir.existsSync()) dir.deleteSync(recursive: true);
      });
      final File audio = File('${dir.path}${Platform.pathSeparator}local_song.mp3')
        ..writeAsBytesSync(<int>[1, 2, 3, 4]);
      File('${dir.path}${Platform.pathSeparator}local_song.lrc').writeAsStringSync('''
[ti:Local Song]
[00:01.00]本地歌词第一句
[00:01.00]Local first line
''');
      pickPath = audio.path;

      await pumpPage(tester);
      calls.clear();
      await tester.tap(find.byKey(const ValueKey<String>('open-audio')));
      for (int i = 0; i < 6; i++) {
        await tester.pump(const Duration(milliseconds: 40));
      }

      expect(methods(), containsAllInOrder(<String>['pickFile', 'open', 'play']));
      expect((lastCall('open').arguments as Map)['path'], audio.path);
      expect(find.text('local_song'), findsWidgets);
      expect(find.text('本地歌词第一句'), findsOne);
      expect(find.text('Local first line'), findsOne);
      expect(find.text('同名 LRC'), findsOne);
    });

    testWidgets('shows an error when the host rejects open()', (
      WidgetTester tester,
    ) async {
      failOpen = true;
      await pumpPage(tester);
      expect(find.text('simulated open failure'), findsOne);
      expect(find.text('播放失败'), findsOne);
      expect(find.byIcon(Icons.play_arrow_rounded), findsOne);
    });
  });
}
