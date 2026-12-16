// This is a basic Flutter widget test.
//
// To perform an interaction with a widget in your test, use the WidgetTester
// utility in the flutter_test package.

import 'package:flutter_test/flutter_test.dart';
import 'package:material_ui/material_ui.dart';

import 'package:flutter_app/main.dart';

void main() {
  testWidgets('Counter increments smoke test', (WidgetTester tester) async {
    await tester.pumpWidget(const FlutterDemoWindow(viewId: 0));

    expect(find.text('0'), findsOneWidget);
    expect(find.text('1'), findsNothing);

    await tester.tap(find.byIcon(Icons.add));
    await tester.pump();

    expect(find.text('0'), findsNothing);
    expect(find.text('1'), findsOneWidget);
  });

  testWidgets('Secondary window shows a distinct banner and title', (
    WidgetTester tester,
  ) async {
    await tester.pumpWidget(const FlutterDemoWindow(viewId: 7));

    expect(find.text('QFlutter 副窗口'), findsOneWidget);
    expect(find.textContaining('SECONDARY WINDOW'), findsOneWidget);
    expect(find.text('Close Window'), findsOneWidget);
  });
}
