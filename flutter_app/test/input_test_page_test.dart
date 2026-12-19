import 'package:flutter/services.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:material_ui/material_ui.dart';

import 'package:flutter_app/input_test_page.dart';

void main() {
  const MethodChannel channel = MethodChannel('qflutter/clipboard');
  final List<MethodCall> calls = <MethodCall>[];
  String stored = '';
  bool failGet = false;

  setUp(() {
    calls.clear();
    stored = '';
    failGet = false;
    TestDefaultBinaryMessengerBinding.instance.defaultBinaryMessenger
        .setMockMethodCallHandler(channel, (MethodCall call) async {
      calls.add(call);
      switch (call.method) {
        case 'setText':
          stored = (call.arguments as Map)['text'] as String;
          return <String, Object?>{'ok': true, 'chars': stored.length};
        case 'getText':
          if (failGet) {
            throw PlatformException(
              code: 'CLIPBOARD_UNAVAILABLE',
              message: 'clipboard unavailable',
            );
          }
          return <String, Object?>{'ok': true, 'text': stored};
        case 'hasText':
          return <String, Object?>{'ok': true, 'hasText': stored.isNotEmpty};
        case 'clear':
          stored = '';
          return <String, Object?>{'ok': true};
        default:
          throw PlatformException(code: 'NO_SUCH_METHOD');
      }
    });
  });

  tearDown(() {
    TestDefaultBinaryMessengerBinding.instance.defaultBinaryMessenger
        .setMockMethodCallHandler(channel, null);
  });

  testWidgets('copy writes the single-line field and paste fills multi-line', (
    WidgetTester tester,
  ) async {
    tester.view.physicalSize = const Size(1000, 1400);
    tester.view.devicePixelRatio = 1.0;
    addTearDown(tester.view.reset);

    await tester.pumpWidget(const InputTestPage(viewId: 9));
    await tester.pump();

    final Finder single = find.byType(TextField).at(0);
    final Finder multi = find.byType(TextField).at(1);
    await tester.enterText(single, '剪贴板 hello');
    await tester.pump();

    await tester.ensureVisible(find.byKey(const ValueKey<String>('clipboard-copy')));
    await tester.tap(find.byKey(const ValueKey<String>('clipboard-copy')));
    await tester.pump();

    expect(calls.last.method, 'setText');
    expect(stored, '剪贴板 hello');
    expect(find.textContaining('clipboard.setText("剪贴板 hello")'), findsOneWidget);

    stored = '来自剪贴板的粘贴';
    await tester.ensureVisible(find.byKey(const ValueKey<String>('clipboard-paste')));
    await tester.tap(find.byKey(const ValueKey<String>('clipboard-paste')));
    await tester.pump();

    expect(calls.last.method, 'getText');
    expect(tester.widget<TextField>(multi).controller!.text, '来自剪贴板的粘贴');
    expect(find.textContaining('clipboard.getText → "来自剪贴板的粘贴"'), findsOneWidget);
  });

  testWidgets('paste reports an empty clipboard without changing the field', (
    WidgetTester tester,
  ) async {
    tester.view.physicalSize = const Size(1000, 1400);
    tester.view.devicePixelRatio = 1.0;
    addTearDown(tester.view.reset);

    await tester.pumpWidget(const InputTestPage(viewId: 9));
    await tester.pump();

    await tester.ensureVisible(find.byKey(const ValueKey<String>('clipboard-paste')));
    await tester.tap(find.byKey(const ValueKey<String>('clipboard-paste')));
    await tester.pump();
    expect(find.textContaining('clipboard.getText → 空'), findsOneWidget);
  });

  testWidgets('clipboard host errors are surfaced in the event line', (
    WidgetTester tester,
  ) async {
    failGet = true;
    tester.view.physicalSize = const Size(1000, 1400);
    tester.view.devicePixelRatio = 1.0;
    addTearDown(tester.view.reset);

    await tester.pumpWidget(const InputTestPage(viewId: 9));
    await tester.pump();

    await tester.ensureVisible(find.byKey(const ValueKey<String>('clipboard-paste')));
    await tester.tap(find.byKey(const ValueKey<String>('clipboard-paste')));
    await tester.pump();
    expect(find.textContaining('CLIPBOARD_UNAVAILABLE'), findsOneWidget);
  });
}
