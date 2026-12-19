import 'dart:async';

import 'package:flutter/scheduler.dart';
import 'package:flutter/widgets.dart' show AppLifecycleListener;

/// App lifecycle states (`flutter/lifecycle`).
///
/// The Flutter framework already owns the raw `flutter/lifecycle` channel
/// handler, so this API does not re-handle it. Instead it surfaces the same
/// state changes through the framework's [AppLifecycleListener], which is safe
/// to observe alongside the framework.
class LifecycleApi {
  LifecycleApi() {
    _listener = AppLifecycleListener(onStateChange: _stateController.add);
  }

  final StreamController<AppLifecycleState> _stateController =
      StreamController<AppLifecycleState>.broadcast();

  late final AppLifecycleListener _listener;

  /// Lifecycle state changes (resumed / inactive / hidden / paused / detached).
  Stream<AppLifecycleState> get states => _stateController.stream;

  /// The current lifecycle state, if known.
  AppLifecycleState? get current => SchedulerBinding.instance.lifecycleState;

  /// Stops observing. The API instance should not be used afterwards.
  void dispose() {
    _listener.dispose();
    _stateController.close();
  }
}