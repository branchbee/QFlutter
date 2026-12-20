import 'dart:math';
import 'dart:ui';

import 'package:flame/components.dart';
import 'package:flame/extensions.dart';
import 'package:flame/game.dart';
import 'package:flame/particles.dart';
import 'package:flutter/painting.dart' show HSVColor;

/// How particles are emitted into the field.
enum SpawnMode { fountain, rain, burst }

/// Mutable, shared bench configuration. The UI mutates it directly; the game
/// reads it every frame, so changing load does not rebuild the widget tree.
class BenchConfig {
  int targetCount = 1500;
  bool gravity = true;
  bool glow = true;
  SpawnMode mode = SpawnMode.fountain;
}

/// A bulk particle field built from Flame's open-source particle primitives
/// (`AcceleratedParticle` + `CircleParticle` + `ComposedParticle`). Particles
/// are kept in a flat list and updated/rendered in one component to push raw
/// raster throughput rather than per-component tree overhead.
class ParticleField extends PositionComponent {
  ParticleField({required this.config});

  final BenchConfig config;
  final List<Particle> _particles = <Particle>[];
  final Random _rng = Random();

  int get liveCount => _particles.length;

  void clear() => _particles.clear();

  @override
  void update(double dt) {
    _particles.removeWhere((p) => p.shouldRemove);
    final deficit = config.targetCount - _particles.length;
    for (var i = 0; i < deficit; i++) {
      _particles.add(_spawn(size));
    }
    for (final particle in _particles) {
      particle.update(dt);
    }
  }

  @override
  void render(Canvas canvas) {
    for (final particle in _particles) {
      particle.render(canvas);
    }
  }

  Particle _spawn(Vector2 size) {
    final life = 2.5 + _rng.nextDouble() * 2.5;
    final hue = _rng.nextDouble() * 360;
    final color = HSVColor.fromAHSV(1, hue, 0.75, 1).toColor();
    final radius = 1.5 + _rng.nextDouble() * 2.5;

    final core = CircleParticle(
      paint: Paint()..color = color,
      radius: radius,
      lifespan: life,
    );
    Particle child = core;
    if (config.glow) {
      child = ComposedParticle(
        lifespan: life,
        children: <Particle>[
          CircleParticle(
            paint: Paint()..color = color.withValues(alpha: 0.18),
            radius: radius * 3.2,
            lifespan: life,
          ),
          core,
        ],
      );
    }

    final w = size.x <= 0 ? 1.0 : size.x;
    final h = size.y <= 0 ? 1.0 : size.y;
    Vector2 position;
    Vector2 speed;
    switch (config.mode) {
      case SpawnMode.fountain:
        position = Vector2(w * 0.5, h * 0.98);
        speed = Vector2((_rng.nextDouble() - 0.5) * 320, -(300 + _rng.nextDouble() * 420));
        break;
      case SpawnMode.rain:
        position = Vector2(_rng.nextDouble() * w, -10);
        speed = Vector2((_rng.nextDouble() - 0.5) * 60, 160 + _rng.nextDouble() * 320);
        break;
      case SpawnMode.burst:
        final angle = _rng.nextDouble() * 2 * pi;
        final sp = 120 + _rng.nextDouble() * 420;
        position = Vector2(w * 0.5, h * 0.5);
        speed = Vector2(cos(angle) * sp, sin(angle) * sp);
        break;
    }
    final acceleration = config.gravity ? Vector2(0, 420) : Vector2.zero();

    return AcceleratedParticle(
      child: child,
      position: position,
      speed: speed,
      acceleration: acceleration,
      lifespan: life,
    );
  }
}

/// Flame game hosting the particle field for the QFlutter performance bench.
class ParticleBenchGame extends FlameGame {
  ParticleBenchGame({BenchConfig? config}) : config = config ?? BenchConfig() {
    debugMode = false;
  }

  final BenchConfig config;
  late final ParticleField _field = ParticleField(config: config);

  int get liveParticles => _field.liveCount;

  @override
  Future<void> onLoad() async {
    await add(_field);
  }

  @override
  void onGameResize(Vector2 size) {
    super.onGameResize(size);
    _field.size = size;
  }

  void resetParticles() => _field.clear();
}