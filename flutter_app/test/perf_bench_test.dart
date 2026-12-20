import 'package:flame/extensions.dart';
import 'package:flutter_app/perf/particle_bench_game.dart';
import 'package:flutter_test/flutter_test.dart';

void main() {
  ParticleField newField(int target) {
    final config = BenchConfig()..targetCount = target;
    return ParticleField(config: config)..size = Vector2(800, 600);
  }

  group('ParticleField', () {
    test('fills up to the target count on first update', () {
      final field = newField(40);
      field.update(0.016);
      expect(field.liveCount, 40);
    });

    test('replenishes expired particles to hold a steady count', () {
      final field = newField(40);
      for (var i = 0; i < 200; i++) {
        field.update(0.05); // 10s total, longer than any particle lifespan
      }
      expect(field.liveCount, 40);
    });

    test('drains when the target is lowered to zero', () {
      final field = newField(30);
      field.update(0.016);
      expect(field.liveCount, 30);
      field.config.targetCount = 0;
      field.update(10); // advance past every lifespan
      field.update(0.016); // sweep removed particles
      expect(field.liveCount, 0);
    });

    test('clear empties the field immediately', () {
      final field = newField(25);
      field.update(0.016);
      expect(field.liveCount, 25);
      field.clear();
      expect(field.liveCount, 0);
    });

    test('glow toggle changes particle composition without crashing', () {
      final field = newField(10);
      field.config.glow = true;
      field.update(0.016);
      expect(field.liveCount, 10);
      field.config.glow = false;
      field.update(0.016);
      expect(field.liveCount, 10);
    });
  });

  group('BenchConfig', () {
    test('has sensible defaults', () {
      final config = BenchConfig();
      expect(config.targetCount, 1500);
      expect(config.gravity, isTrue);
      expect(config.glow, isTrue);
      expect(config.mode, SpawnMode.fountain);
    });
  });
}