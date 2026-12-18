import 'dart:typed_data';

import 'package:flutter/services.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:material_ui/material_ui.dart';

import 'package:flutter_app/codec_test_page.dart';

const StandardMessageCodec _standardCodec = StandardMessageCodec();
const JSONMessageCodec _jsonCodec = JSONMessageCodec();

void main() {
  TestWidgetsFlutterBinding.ensureInitialized();
  final messenger =
      TestDefaultBinaryMessengerBinding.instance.defaultBinaryMessenger;

  setUp(() {
    // Simulate the host echo plugin using the matching Dart codecs.
    messenger.setMockMessageHandler(kStandardCodecChannel, (ByteData? data) async {
      return _standardCodec.encodeMessage(_standardCodec.decodeMessage(data));
    });
    messenger.setMockMessageHandler(kJsonCodecChannel, (ByteData? data) async {
      return _jsonCodec.encodeMessage(_jsonCodec.decodeMessage(data));
    });
  });

  tearDown(() {
    messenger.setMockMessageHandler(kStandardCodecChannel, null);
    messenger.setMockMessageHandler(kJsonCodecChannel, null);
  });

  String statusText(WidgetTester tester, String channel) {
    return tester.widget<Text>(find.byKey(ValueKey('status-$channel'))).data!;
  }

  testWidgets('renders standalone and passes both codec suites', (
    WidgetTester tester,
  ) async {
    // No outer MaterialApp: the page adds its own, like in the real View.
    await tester.pumpWidget(const CodecTestPage(viewId: 5));
    await tester.pumpAndSettle();

    expect(find.text('编解码测试 / Codec Test · View 5'), findsOneWidget);
    expect(statusText(tester, kStandardCodecChannel), contains('all passed'));
    expect(statusText(tester, kJsonCodecChannel), contains('all passed'));
    expect(find.textContaining('failed'), findsNothing);
  });

  testWidgets('reports a failing channel and recovers on rerun', (
    WidgetTester tester,
  ) async {
    messenger.setMockMessageHandler(kJsonCodecChannel, (ByteData? data) async {
      // Wrong echo: always reply with a string that never equals the input.
      return _jsonCodec.encodeMessage('wrong reply');
    });

    await tester.pumpWidget(const CodecTestPage(viewId: 6));
    await tester.pumpAndSettle();

    expect(statusText(tester, kStandardCodecChannel), contains('all passed'));
    final failedStatus = statusText(tester, kJsonCodecChannel);
    expect(failedStatus, contains('failed'));
    expect(find.textContaining('expected'), findsWidgets);

    // Restore the echo handler and rerun from the button.
    messenger.setMockMessageHandler(kJsonCodecChannel, (ByteData? data) async {
      return _jsonCodec.encodeMessage(_jsonCodec.decodeMessage(data));
    });
    final rerun = find.text('重新测试 / Run again');
    await tester.ensureVisible(rerun);
    await tester.pumpAndSettle();
    await tester.tap(rerun);
    await tester.pumpAndSettle();

    expect(statusText(tester, kJsonCodecChannel), contains('all passed'));
  });

  test('deepEquals distinguishes int/double and typed lists', () {
    expect(deepEquals(1, 1), isTrue);
    expect(deepEquals(1, 1.0), isFalse);
    expect(deepEquals(0.0, -0.0), isFalse);
    expect(deepEquals(-0.0, -0.0), isTrue);
    expect(deepEquals(double.nan, double.nan), isTrue);
    expect(deepEquals(<Object?>[1, 2.5], <Object?>[1, 2.5]), isTrue);
    expect(
      deepEquals(Uint8List.fromList(<int>[1, 2]), <int>[1, 2]),
      isFalse,
    );
    expect(
      deepEquals(
        Int32List.fromList(<int>[1, 2]),
        Int64List.fromList(<int>[1, 2]),
      ),
      isFalse,
    );
    expect(
      deepEquals(
        <Object?, Object?>{1: 'a', 'b': 2},
        <Object?, Object?>{'b': 2, 1: 'a'},
      ),
      isTrue,
    );
  });
}
