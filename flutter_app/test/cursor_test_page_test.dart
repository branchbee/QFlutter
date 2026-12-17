import 'package:flutter/services.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:material_ui/material_ui.dart';

import 'package:flutter_app/cursor_test_page.dart';

void main() {
  final calls = <Map<String, dynamic>>[];

  setUp(() {
    calls.clear();
    TestDefaultBinaryMessengerBinding.instance.defaultBinaryMessenger
        .setMockMethodCallHandler(SystemChannels.mouseCursor, (call) async {
      expect(call.method, 'activateSystemCursor');
      calls.add(Map<String, dynamic>.from(call.arguments as Map));
      return null;
    });
  });

  tearDown(() {
    TestDefaultBinaryMessengerBinding.instance.defaultBinaryMessenger
        .setMockMethodCallHandler(SystemChannels.mouseCursor, null);
  });

  testWidgets('CursorTestPage cycles SystemMouseCursors kinds over time', (
    WidgetTester tester,
  ) async {
    await tester.pumpWidget(
      const MaterialApp(home: CursorTestPage(viewId: 3)),
    );

    // First kind is activated immediately, then one per second.
    expect(calls.last, {'device': 3, 'kind': 'basic'});
    expect(find.text('当前 kind / current: basic'), findsOneWidget);

    await tester.pump(const Duration(seconds: 1));
    expect(calls.last, {'device': 3, 'kind': 'click'});
    expect(find.text('当前 kind / current: click'), findsOneWidget);

    await tester.pump(const Duration(seconds: 1));
    expect(calls.last, {'device': 3, 'kind': 'forbidden'});
  });

  testWidgets('picking a kind pauses the cycle and sends that kind', (
    WidgetTester tester,
  ) async {
    await tester.pumpWidget(
      const MaterialApp(home: CursorTestPage(viewId: 7)),
    );
    expect(calls.last, {'device': 7, 'kind': 'basic'});

    final chip = find.widgetWithText(ChoiceChip, 'text');
    await tester.ensureVisible(chip);
    await tester.tap(chip);
    await tester.pump();

    expect(calls.last, {'device': 7, 'kind': 'text'});
    expect(find.text('当前 kind / current: text'), findsOneWidget);
    expect(find.text('继续 Resume'), findsOneWidget);

    final countAfterPick = calls.length;
    await tester.pump(const Duration(seconds: 2));
    expect(calls.length, countAfterPick);

    // Resuming continues the cycle from the selected kind.
    await tester.tap(find.text('继续 Resume'));
    await tester.pump();
    expect(calls.length, countAfterPick + 1);
    await tester.pump(const Duration(seconds: 1));
    expect(calls.last, {'device': 7, 'kind': 'verticalText'});
  });

  testWidgets('disposing the page restores the basic cursor', (
    WidgetTester tester,
  ) async {
    await tester.pumpWidget(
      const MaterialApp(home: CursorTestPage(viewId: 0)),
    );
    await tester.pump(const Duration(seconds: 1));
    expect(calls.last['kind'], 'click');

    await tester.pumpWidget(const MaterialApp(home: SizedBox()));
    expect(calls.last, {'device': 0, 'kind': 'basic'});
  });

  testWidgets('platform errors are shown in the status text', (
    WidgetTester tester,
  ) async {
    TestDefaultBinaryMessengerBinding.instance.defaultBinaryMessenger
        .setMockMethodCallHandler(SystemChannels.mouseCursor, (call) async {
      throw PlatformException(code: 'INVALID_ARGS', message: 'bad cursor');
    });

    await tester.pumpWidget(
      const MaterialApp(home: CursorTestPage(viewId: 1)),
    );
    await tester.pump();

    expect(
      find.text('错误 / error: INVALID_ARGS bad cursor'),
      findsOneWidget,
    );
  });
}
