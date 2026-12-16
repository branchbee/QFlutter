// Basic widget test for the QFlutter demo UI.

import 'package:flutter/material.dart';
import 'package:flutter_test/flutter_test.dart';

import 'package:qflutter_demo/main.dart';

void main() {
  testWidgets('QFlutter demo increments the counter', (WidgetTester tester) async {
    await tester.pumpWidget(const QFlutterDemo());

    expect(find.text('Button clicks: 0'), findsOneWidget);

    await tester.tap(find.text('Increment'));
    await tester.pump();

    expect(find.text('Button clicks: 1'), findsOneWidget);
  });
}
