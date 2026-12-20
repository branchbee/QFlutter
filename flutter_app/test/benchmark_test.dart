import 'package:flutter_app/benchmark/benchmark_defs.dart';
import 'package:flutter_app/benchmark/fps_tracker.dart';
import 'package:flutter_app/benchmark/models.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:material_ui/material_ui.dart';

void main() {
  group('FpsTracker', () {
    test('steady sub-budget frames report stable fps and no jank', () {
      final t = FpsTracker();
      const step = 16000; // microseconds = 16 ms ≈ 62.5 Hz, under 60 Hz budget
      for (var i = 0; i <= 120; i++) {
        t.onFrame(Duration(microseconds: i * step));
      }
      expect(t.frameCount, 121);
      expect(t.avgFps, closeTo(62.5, 0.5));
      expect(t.jankCount, 0);
      expect(t.smoothnessScore, greaterThan(90));
    });

    test('a slow frame is counted as jank', () {
      final t = FpsTracker();
      t.onFrame(Duration.zero);
      t.onFrame(const Duration(microseconds: 16667));
      t.onFrame(const Duration(microseconds: 16667 + 50000)); // 50 ms frame
      expect(t.jankCount, 1);
      expect(t.maxFrameTimeMs, greaterThan(40));
    });

    test('reset clears all recorded data', () {
      final t = FpsTracker();
      t.onFrame(Duration.zero);
      t.onFrame(const Duration(microseconds: 16667));
      t.reset();
      expect(t.frameCount, 0);
      expect(t.avgFps, 0);
      expect(t.fpsHistory, isEmpty);
    });
  });

  group('models JSON round-trip', () {
    test('BenchmarkResult survives toJson/fromJson', () {
      final t = FpsTracker();
      for (var i = 0; i <= 200; i++) {
        t.onFrame(Duration(microseconds: i * 16667));
      }
      final r = BenchmarkResult.fromTracker('Particle Storm', 'QFlutter', t);
      final restored = BenchmarkResult.fromJson(r.toJson());
      expect(restored.testName, r.testName);
      expect(restored.totalFrames, r.totalFrames);
      expect(restored.avgFps, closeTo(r.avgFps, 0.01));
      expect(restored.jankCount, r.jankCount);
    });

    test('ExportData round-trips results and system info', () {
      final t = FpsTracker();
      for (var i = 0; i <= 100; i++) {
        t.onFrame(Duration(microseconds: i * 16667));
      }
      final data = ExportData(
        systemInfo: SystemInfo.detect('QFlutter'),
        results: [BenchmarkResult.fromTracker('Scene', 'QFlutter', t)],
      );
      final restored = ExportData.fromJsonString(data.toJsonString());
      expect(restored.results.length, 1);
      expect(restored.results.first.testName, 'Scene');
      expect(restored.systemInfo.renderer, 'QFlutter');
    });
  });

  group('benchmark suite', () {
    test('exposes nine scenes with widget builders', () {
      expect(benchmarks.length, 9);
      for (final def in benchmarks) {
        expect(def.name, isNotEmpty);
        expect(def.builder(), isA<Widget>());
      }
    });
  });
}