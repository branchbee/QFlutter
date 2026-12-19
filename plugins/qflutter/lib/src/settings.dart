import 'dart:async';
import 'dart:ui' show Brightness, Locale;

import 'package:flutter/widgets.dart' show WidgetsBinding, WidgetsBindingObserver;

/// Snapshot of host system settings (`flutter/settings`).
class SettingsData {
  const SettingsData({
    required this.alwaysUse24HourFormat,
    required this.textScaleFactor,
    required this.platformBrightness,
  });

  final bool alwaysUse24HourFormat;
  final double textScaleFactor;
  final Brightness platformBrightness;

  bool get isDark => platformBrightness == Brightness.dark;
}

/// System settings (`flutter/settings`).
///
/// The framework owns the raw `flutter/settings` channel handler, so this API
/// reads the values the framework already applied to [PlatformDispatcher] and
/// observes changes through an additive [WidgetsBindingObserver] (it never
/// replaces the framework's handler).
class SettingsApi with WidgetsBindingObserver {
  SettingsApi() {
    WidgetsBinding.instance.addObserver(this);
  }

  final StreamController<SettingsData> _controller =
      StreamController<SettingsData>.broadcast();

  /// The current settings snapshot.
  SettingsData get current {
    final dispatcher = WidgetsBinding.instance.platformDispatcher;
    return SettingsData(
      alwaysUse24HourFormat: dispatcher.alwaysUse24HourFormat,
      textScaleFactor: dispatcher.textScaleFactor,
      platformBrightness: dispatcher.platformBrightness,
    );
  }

  /// Emits a fresh snapshot whenever a relevant setting changes.
  Stream<SettingsData> get changes => _controller.stream;

  void _emit() {
    if (!_controller.isClosed) _controller.add(current);
  }

  @override
  void didChangePlatformBrightness() => _emit();

  @override
  void didChangeTextScaleFactor() => _emit();

  @override
  void didChangeLocales(List<Locale>? locales) => _emit();

  @override
  void didChangeAccessibilityFeatures() => _emit();

  /// Stops observing. The API instance should not be used afterwards.
  void dispose() {
    WidgetsBinding.instance.removeObserver(this);
    _controller.close();
  }
}