import 'dart:math';
import 'dart:ui';

import 'package:flame/components.dart';
import 'package:flame/extensions.dart';
import 'package:flame/game.dart';

import 'space_shooter_state.dart';

const Color kAccentCyan = Color(0xFF00E5FF);
const Color kAccentPink = Color(0xFFFF4D8D);
const Color kAccentAmber = Color(0xFFFFC24B);
const Color kAccentGreen = Color(0xFF39E079);

/// Player ship: moves horizontally, clamped to the playfield.
class _PlayerShip extends PositionComponent {
  _PlayerShip() {
    size = Vector2(38, 32);
    anchor = Anchor.center;
    position = Vector2(kGameWidth / 2, kGameHeight - 60);
  }

  int moveAxis = 0;
  double? targetX;
  double invincible = 0;
  static const double speed = 340;

  void hit() => invincible = 1.6;

  @override
  void update(double dt) {
    if (invincible > 0) invincible -= dt;
    var x = position.x;
    if (moveAxis != 0) {
      x += moveAxis * speed * dt;
      targetX = null;
    } else if (targetX != null) {
      final delta = targetX! - x;
      final step = speed * dt;
      x += delta.abs() <= step ? delta : step * delta.sign;
    }
    position.x = x.clamp(size.x / 2, kGameWidth - size.x / 2);
  }

  @override
  void render(Canvas canvas) {
    if (invincible > 0 && (invincible * 12).floor().isOdd) return;
    final w = size.x;
    final h = size.y;
    final body = Path()
      ..moveTo(w / 2, 0)
      ..lineTo(w, h)
      ..lineTo(w / 2, h * 0.72)
      ..lineTo(0, h)
      ..close();
    canvas.drawPath(body, Paint()..color = kAccentCyan);
    canvas.drawRect(
      Rect.fromLTWH(w / 2 - 3, h * 0.55, 6, h * 0.4),
      Paint()..color = kAccentAmber,
    );
  }
}

class _Bullet extends PositionComponent {
  _Bullet(Vector2 origin) {
    size = Vector2(4, 14);
    anchor = Anchor.center;
    position = origin;
  }

  static const double speed = 600;

  @override
  void update(double dt) {
    position.y -= speed * dt;
    if (position.y < -20) removeFromParent();
  }

  @override
  void render(Canvas canvas) {
    canvas.drawRRect(
      RRect.fromRectAndRadius(
        Rect.fromLTWH(0, 0, size.x, size.y),
        const Radius.circular(2),
      ),
      Paint()..color = kAccentGreen,
    );
  }
}

class _EnemyBullet extends PositionComponent {
  _EnemyBullet(Vector2 origin) {
    size = Vector2(5, 12);
    anchor = Anchor.center;
    position = origin;
  }

  static const double speed = 300;

  @override
  void update(double dt) {
    position.y += speed * dt;
    if (position.y > kGameHeight + 20) removeFromParent();
  }

  @override
  void render(Canvas canvas) {
    canvas.drawCircle(Offset(size.x / 2, size.y / 2), 4, Paint()..color = kAccentPink);
  }
}

class _Enemy extends PositionComponent {
  _Enemy({required this.hp, required this.speed, required double x}) {
    size = Vector2(34, 28);
    anchor = Anchor.center;
    position = Vector2(x, -30);
    fireTimer = 1.0 + _rng.nextDouble() * 2.5;
    driftPhase = _rng.nextDouble() * 2 * pi;
  }

  static final Random _rng = Random();
  int hp;
  final double speed;
  double fireTimer = 0;
  double driftPhase = 0;

  @override
  void update(double dt) {
    driftPhase += dt * 2;
    position.y += speed * dt;
    position.x += sin(driftPhase) * 24 * dt;
    position.x = position.x.clamp(size.x / 2, kGameWidth - size.x / 2);
    fireTimer -= dt;
    if (position.y > kGameHeight + 30) removeFromParent();
  }

  @override
  void render(Canvas canvas) {
    final color = hp > 1 ? kAccentAmber : kAccentPink;
    final paint = Paint()..color = color;
    final w = size.x;
    final h = size.y;
    canvas.drawRect(Rect.fromLTWH(w * 0.2, 0, w * 0.6, h * 0.5), paint);
    canvas.drawRect(Rect.fromLTWH(0, h * 0.35, w, h * 0.4), paint);
    canvas.drawRect(Rect.fromLTWH(w * 0.1, h * 0.7, w * 0.2, h * 0.3), paint);
    canvas.drawRect(Rect.fromLTWH(w * 0.7, h * 0.7, w * 0.2, h * 0.3), paint);
    canvas.drawRect(
      Rect.fromLTWH(w * 0.32, h * 0.18, w * 0.12, h * 0.18),
      Paint()..color = const Color(0xFF05070F),
    );
    canvas.drawRect(
      Rect.fromLTWH(w * 0.56, h * 0.18, w * 0.12, h * 0.18),
      Paint()..color = const Color(0xFF05070F),
    );
  }
}

class _Explosion extends PositionComponent {
  _Explosion(Vector2 origin, {this.color = kAccentAmber}) {
    size = Vector2(40, 40);
    anchor = Anchor.center;
    position = origin;
  }

  final Color color;
  double _ttl = 0.32;
  static const double _life = 0.32;

  @override
  void update(double dt) {
    _ttl -= dt;
    if (_ttl <= 0) removeFromParent();
  }

  @override
  void render(Canvas canvas) {
    final t = (1 - _ttl / _life).clamp(0.0, 1.0);
    final radius = 6 + t * 22;
    canvas.drawCircle(
      Offset(size.x / 2, size.y / 2),
      radius,
      Paint()..color = color.withValues(alpha: (1 - t) * 0.8),
    );
  }
}

/// Flame game hosting the vertical space shooter.
class SpaceShooterGame extends FlameGame {
  SpaceShooterGame() {
    debugMode = false;
  }

  final SpaceShooterState state = SpaceShooterState();
  final Random _rng = Random();
  late final _PlayerShip _player = _PlayerShip();

  double _fireTimer = 0;
  double _spawnTimer = 0;
  int _enemiesToSpawn = 0;
  double _spawnInterval = 1.0;
  bool _firing = false;

  static const double _fireCooldown = 0.22;

  @override
  Future<void> onLoad() async {
    await add(_player);
  }

  void setMoveAxis(int axis) => _player.moveAxis = axis;
  void setFiring(bool value) => _firing = value;
  void setTargetX(double x) => _player.targetX = x;

  void start() {
    state.start();
    _setupWave();
  }

  void newGame() {
    _clearEntities();
    state.reset();
    _player.position = Vector2(kGameWidth / 2, kGameHeight - 60);
    _player.moveAxis = 0;
    _player.targetX = null;
    _player.invincible = 0;
    _firing = false;
    _fireTimer = 0;
    _enemiesToSpawn = 0;
  }

  void _clearEntities() {
    for (final component in children.toList()) {
      if (component is! _PlayerShip) component.removeFromParent();
    }
  }

  void _setupWave() {
    final wave = state.wave.value;
    _enemiesToSpawn = 5 + wave * 2;
    _spawnInterval = max(0.35, 1.15 - wave * 0.08);
    _spawnTimer = 0.4;
  }

  @override
  void update(double dt) {
    super.update(dt);
    if (!state.isActive) return;
    _handleFiring(dt);
    _handleSpawning(dt);
    _handleEnemyFire(dt);
    _handleCollisions();
    _checkWave();
  }

  void _handleFiring(double dt) {
    _fireTimer -= dt;
    if (_firing && _fireTimer <= 0) {
      _fireTimer = _fireCooldown;
      add(_Bullet(Vector2(_player.position.x, _player.position.y - 20)));
    }
  }

  void _handleSpawning(double dt) {
    if (_enemiesToSpawn <= 0) return;
    _spawnTimer -= dt;
    if (_spawnTimer <= 0) {
      _spawnTimer = _spawnInterval;
      _enemiesToSpawn--;
      final wave = state.wave.value;
      final hp = wave >= 3 && _rng.nextDouble() < 0.3 ? 2 : 1;
      add(_Enemy(
        hp: hp,
        speed: 55 + wave * 12 + _rng.nextDouble() * 30,
        x: 30 + _rng.nextDouble() * (kGameWidth - 60),
      ));
    }
  }

  void _handleEnemyFire(double dt) {
    final wave = state.wave.value;
    for (final enemy in children.whereType<_Enemy>().toList()) {
      if (enemy.fireTimer <= 0 && enemy.position.y > 0) {
        enemy.fireTimer = 2.2 + _rng.nextDouble() * 2.5 - min(1.2, wave * 0.1);
        add(_EnemyBullet(Vector2(enemy.position.x, enemy.position.y + 16)));
      }
    }
  }

  void _handleCollisions() {
    final bullets = children.whereType<_Bullet>().toList();
    final enemies = children.whereType<_Enemy>().toList();
    final enemyBullets = children.whereType<_EnemyBullet>().toList();

    for (final bullet in bullets) {
      for (final enemy in enemies) {
        if (enemy.isRemoved) continue;
        if (bullet.toRect().overlaps(enemy.toRect())) {
          bullet.removeFromParent();
          enemy.hp--;
          if (enemy.hp <= 0) {
            enemy.removeFromParent();
            add(_Explosion(enemy.position.clone()));
            state.addScore(100);
          } else {
            state.addScore(20);
          }
          break;
        }
      }
    }

    if (_player.invincible <= 0) {
      for (final bullet in enemyBullets) {
        if (bullet.toRect().overlaps(_player.toRect())) {
          bullet.removeFromParent();
          _damagePlayer();
          break;
        }
      }
    }

    if (_player.invincible <= 0) {
      for (final enemy in enemies) {
        if (enemy.isRemoved) continue;
        final crossed = enemy.position.y >= kGameHeight - 24;
        if (crossed || enemy.toRect().overlaps(_player.toRect())) {
          enemy.removeFromParent();
          add(_Explosion(enemy.position.clone(), color: kAccentPink));
          _damagePlayer();
          if (!state.isActive) break;
        }
      }
    }
  }

  void _damagePlayer() {
    _player.hit();
    state.loseLife();
  }

  void _checkWave() {
    if (_enemiesToSpawn > 0) return;
    final hasEnemies = children.whereType<_Enemy>().any((e) => !e.isRemoved);
    if (!hasEnemies) {
      state.nextWave();
      _setupWave();
    }
  }
}