/// Lightweight system resource monitor for the QFlutter embedder.
///
/// The upstream suite probes GPU VRAM / load / temperature via `nvidia-smi`
/// and OS-specific APIs. Those are unavailable inside the custom embedder, so
/// this port samples only the Dart process resident set size via [ProcessInfo]
/// and aggregates peak / mean RSS. GPU fields stay at their "unavailable"
/// sentinels and are omitted from the HUD and JSON export.
library;

import "dart:async";
import "dart:io";

import "resource_types.dart";

class SystemMonitor {
  Timer? _timer;
  final List<double> _rssSamples = [];
  ResourceSnapshot? _latest;

  static const _interval = Duration(milliseconds: 500);

  ResourceSnapshot? get latest => _latest;

  void start() {
    _timer?.cancel();
    _sample();
    _timer = Timer.periodic(_interval, (_) => _sample());
  }

  void stop() {
    _timer?.cancel();
    _timer = null;
  }

  void reset() {
    _rssSamples.clear();
    _latest = null;
  }

  void _sample() {
    final rssMb = ProcessInfo.currentRss / (1024 * 1024);
    _rssSamples.add(rssMb);
    _latest = ResourceSnapshot(
      timestamp: DateTime.now(),
      dartRssMb: rssMb,
    );
  }

  ResourceSummary? get summary {
    if (_rssSamples.isEmpty) return null;
    final peak = _rssSamples.reduce((a, b) => a > b ? a : b);
    final mean = _rssSamples.reduce((a, b) => a + b) / _rssSamples.length;
    return ResourceSummary(
      peakDartRssMb: peak,
      avgDartRssMb: mean,
      sampleCount: _rssSamples.length,
    );
  }
}