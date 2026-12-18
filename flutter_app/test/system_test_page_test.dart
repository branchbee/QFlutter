import 'package:flutter/services.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:material_ui/material_ui.dart';

import 'package:flutter_app/system_test_page.dart';

void main() {
  Future<void> sendLifecycleState(AppLifecycleState state) async {
    final ByteData? message = const StringCodec().encodeMessage(
      state.toString(),
    );
    await TestDefaultBinaryMessengerBinding.instance.defaultBinaryMessenger
        .handlePlatformMessage('flutter/lifecycle', message, (_) {});
  }

  testWidgets('SystemTestPage shows lifecycle states pushed on the channel', (
    WidgetTester tester,
  ) async {
    // Start from a clean, known lifecycle state.
    await sendLifecycleState(AppLifecycleState.resumed);
    await tester.pumpWidget(const SystemTestPage(viewId: 3));

    expect(
      find.byKey(const ValueKey<String>('value:生命周期 / Lifecycle')),
      findsOneWidget,
    );
    expect(find.text('resumed'), findsOneWidget);

    // Minimized / hidden.
    await sendLifecycleState(AppLifecycleState.hidden);
    await tester.pump();
    expect(find.text('hidden'), findsOneWidget);

    // Visible but unfocused -> inactive.
    await sendLifecycleState(AppLifecycleState.inactive);
    await tester.pump();
    expect(find.text('inactive'), findsOneWidget);

    // Focused again -> resumed.
    await sendLifecycleState(AppLifecycleState.resumed);
    await tester.pump();
    expect(find.text('resumed'), findsOneWidget);

    // History records the transitions in order. Dart synthesizes intermediate
    // states when jumping (resumed -> hidden passes through inactive).
    expect(
      find.textContaining('resumed → inactive → hidden → inactive → resumed'),
      findsOneWidget,
    );
  });

  testWidgets('SystemTestPage reflects system settings changes', (
    WidgetTester tester,
  ) async {
    final dispatcher = tester.binding.platformDispatcher;
    addTearDown(dispatcher.clearAllTestValues);

    dispatcher
      ..platformBrightnessTestValue = Brightness.dark
      ..textScaleFactorTestValue = 1.25
      ..alwaysUse24HourFormatTestValue = true;

    await tester.pumpWidget(const SystemTestPage(viewId: 5));

    expect(find.text('dark'), findsOneWidget);
    expect(find.text('1.25'), findsOneWidget);
    expect(find.text('true'), findsOneWidget);

    // Changing brightness and text scale notifies WidgetsBindingObserver and
    // updates the page without any user interaction.
    dispatcher
      ..platformBrightnessTestValue = Brightness.light
      ..textScaleFactorTestValue = 1.5;
    await tester.pump();
    expect(find.text('light'), findsOneWidget);
    expect(find.text('1.50'), findsOneWidget);

    // 24-hour clock changes are picked up on refresh.
    dispatcher.alwaysUse24HourFormatTestValue = false;
    await tester.tap(find.text('刷新 Refresh'));
    await tester.pump();
    expect(find.text('false'), findsOneWidget);
  });
}
