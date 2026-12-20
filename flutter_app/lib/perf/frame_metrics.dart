import 'dart:async';
import 'dart:collection';

import 'package:flutter/foundation.dart';
import 'package:flutter/scheduler.dart';

/// Rolling frame-performance metrics collected from Flutter's frame timings
/// (`SchedulerBinding.addTimingsCallback`). Pure Dart: no host changes needed.
///
/// The HUD rebuilds only once per second (on [_tick]) so measuring performance
/// does not itself add per-frame overhead.
class FrameMetrics extends ChangeNotifier {
  FrameMetrics({this.budgetMs = 1000 / 60});

  /// Frame budget in milliseconds (default 60 Hz ≈ 16.67 ms). A frame whose
  /// total span exceeds this is counted as jank; twice this is severe jank.
  final double budgetMs;

  /// Optional live particle count provider, sampled once per tick.
  int Function()? liveParticles;

  static const int _window = 240;
  final Queue<double> _spans = Queue<double>();

  Timer? _timer;
  int _framesSinceTick = 0;
  int _totalFrames = 0;
  int _jank = 0;
  int _severeJank = 0;

  double _fps = 0;
  double _avgMs = 0;
  double _worstMs = 0;
  double _lastMs = 0;

  double get fps => _fps;
  double get avgMs => _avgMs;
  double get worstMs => _worstMs;
  double get lastMs => _lastMs;
  int get totalFrames => _totalFrames;
  int get jank => _jank;
  int get severeJank => _severeJank;
  int get particles => liveParticles?.call() ?? 0;

  double get jankPercent =>
      _totalFrames == 0 ? 0 : _jank / _totalFrames * 100;

  void start() {
    SchedulerBinding.instance.addTimingsCallback(_onTimings);
    _timer ??= Timer.periodic(const Duration(seconds: 1), (_) => _tick());
  }

  void _onTimings(List<FrameTiming> timings) {
    for (final timing in timings) {
      final ms = timing.totalSpan.inMicroseconds / 1000.0;
      _framesSinceTick++;
      _totalFrames++;
      _lastMs = ms;
      _spans.addLast(ms);
      if (_spans.length > _window) _spans.removeFirst();
      if (ms > budgetMs) _jank++;
      if (ms > budgetMs * 2) _severeJank++;
    }
  }

  void _tick() {
    _fps = _framesSinceTick.toDouble();
    _framesSinceTick = 0;
    if (_spans.isNotEmpty) {
      var sum = 0.0;
      var worst = 0.0;
      for (final value in _spans) {
        sum += value;
        if (value > worst) worst = value;
      }
      _avgMs = sum / _spans.length;
      _worstMs = worst;
    }
    notifyListeners();
  }

  /// Clears the cumulative jank counters and rolling window (keeps running).
  void resetStats() {
    _spans.clear();
    _totalFrames = 0;
    _jank = 0;
    _severeJank = 0;
    _avgMs = 0;
    _worstMs = 0;
    notifyListeners();
  }

  @override
  void dispose() {
    _timer?.cancel();
    _timer = null;
    SchedulerBinding.instance.removeTimingsCallback(_onTimings);
    super.dispose();
  }
}