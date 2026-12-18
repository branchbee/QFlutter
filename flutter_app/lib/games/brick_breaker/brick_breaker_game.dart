// Brick Breaker game logic for QFlutter.
//
// Adapted from the open-source "brick_breaker" project by Shubham Kamble
// (https://github.com/ufrshubham/brick_breaker, MIT License), extended with a
// serve state, scoring, lives, pointer/keyboard paddle control, custom
// rendering and game-state UI. See LICENSE.md in this directory.

import 'dart:math' as math;

import 'package:flame/components.dart';
import 'package:flame_forge2d/flame_forge2d.dart';
import 'package:material_ui/material_ui.dart';

import 'brick_breaker_state.dart';

/// World size in Forge2D units (roughly meters) and virtual resolution.
const double kGameWidth = 18.0;
const double kGameHeight = 32.0;

const double kWallThickness = 0.5;
const double kBallRadius = 0.38;
const double kPaddleWidth = 3.2;
const double kPaddleHeight = 0.62;
const double kPaddleY = 28.8;
const double kPaddleMinX = 2.0;
const double kPaddleMaxX = kGameWidth - 2.0;
const double kServeBallY =
    kPaddleY - kPaddleHeight * 0.5 - kBallRadius - 0.06;

const int kBrickColumns = 6;
const int kBrickRows = 9;
const double kBrickZoneLeft = 1.8;
const double kBrickZoneTop = 3.2;
const double kBrickZoneWidth = 14.4;
const double kBrickZoneHeight = 11.2;
const double kBrickSpacing = 0.5;

/// Row colours from the top row (highest score) to the bottom row.
const List<Color> kBrickRowColors = <Color>[
  Color(0xFFFF4D6D),
  Color(0xFFFF6B4A),
  Color(0xFFFF8C42),
  Color(0xFFFFB703),
  Color(0xFFB5E550),
  Color(0xFF38D996),
  Color(0xFF2EC4F1),
  Color(0xFF5B8CFF),
  Color(0xFFA66CFF),
];

const Color kAccentCyan = Color(0xFF5EE6FF);
const Color kAccentAmber = Color(0xFFFFD166);
const Color kAccentPink = Color(0xFFFF5D8F);

/// Top row bricks are worth 90 points, down to 10 for the bottom row.
int brickPointsForRow(int row) => (kBrickRows - row) * 10;

class BrickBreakerGame extends Forge2DGame<BrickBreakerWorld> {
  BrickBreakerGame({int? seed})
    : random = math.Random(seed),
      super(
        world: BrickBreakerWorld(),
        camera: CameraComponent.withFixedResolution(
          width: kGameWidth,
          height: kGameHeight,
        ),
      );

  final math.Random random;
  final BrickBreakerState state = BrickBreakerState(
    totalBricks: kBrickColumns * kBrickRows,
  );

  /// Keyboard steering axis (-1 left, 1 right). Non-zero clears the pointer
  /// target.
  int moveAxis = 0;

  /// Pointer paddle target in world x, or null when only the keyboard drives
  /// the paddle.
  double? paddleTargetX;

  @override
  Future<void> onLoad() async {
    await super.onLoad();
    camera.viewfinder.zoom = 1.0;
    camera.moveTo(Vector2(kGameWidth * 0.5, kGameHeight * 0.5));
  }

  void setMoveAxis(int axis) {
    moveAxis = axis.clamp(-1, 1);
    if (moveAxis != 0) paddleTargetX = null;
  }

  void setPaddleTarget(double worldX) {
    paddleTargetX = worldX.clamp(kPaddleMinX, kPaddleMaxX);
  }

  void serve() {
    if (state.phase.value != BrickBreakerPhase.ready) return;
    if (!world.isReady) return;
    if (!state.serve()) return;
    world.launchBall(random);
  }

  void newGame() {
    state.reset();
    moveAxis = 0;
    paddleTargetX = null;
    if (world.isReady) world.resetRound();
  }

  /// Called by the world once per shattered brick (after the physics step).
  void hitBrick(Brick brick) {
    if (state.phase.value != BrickBreakerPhase.playing) return;
    if (!state.brickDestroyed(brick.points)) return;
    if (state.phase.value == BrickBreakerPhase.won) {
      world.freezeBall();
    }
  }

  /// Called by the world when the ball reaches the bottom sensor.
  void onBallLost() {
    if (state.phase.value != BrickBreakerPhase.playing) return;
    if (!state.ballLost()) return;
    if (state.phase.value == BrickBreakerPhase.lost) {
      world.freezeBall();
    } else {
      world.resetBallForServe();
    }
  }
}

class BrickBreakerWorld extends Forge2DWorld
    with HasGameReference<BrickBreakerGame> {
  BrickBreakerWorld() : super(gravity: Vector2.zero());

  final List<Brick> _bricks = <Brick>[];
  final List<Brick> _pendingBrickHits = <Brick>[];
  bool _pendingBallLost = false;
  bool _ready = false;

  late Paddle paddle;
  Ball? _ball;

  bool get isReady => _ready && _ball != null;
  Ball get ball => _ball!;
  int get brickCount => _bricks.length;

  @override
  Future<void> onLoad() async {
    await super.onLoad();
    add(SpaceBackground());
    _buildRound();
    _ready = true;
  }

  /// Rebuilds bricks, recentres the paddle and places the ball back on it.
  void resetRound() {
    _pendingBrickHits.clear();
    _pendingBallLost = false;

    for (final brick in _bricks) {
      brick.destroyed = true;
      brick.removeFromParent();
    }
    _bricks.clear();
    _spawnBricks();

    paddle.body.setTransform(Vector2(kGameWidth * 0.5, kPaddleY), 0);
    paddle.body.linearVelocity = Vector2.zero();
    _ball!.resetToServe(kGameWidth * 0.5);
  }

  void launchBall(math.Random random) {
    _ball?.launch(random);
  }

  void freezeBall() {
    _ball?.freeze();
  }

  void resetBallForServe() {
    _ball?.resetToServe(paddle.body.position.x);
  }

  void queueBrickHit(Brick brick) {
    _pendingBrickHits.add(brick);
  }

  void queueBallLost() {
    _pendingBallLost = true;
  }

  @override
  void update(double dt) {
    super.update(dt);
    if (_pendingBrickHits.isNotEmpty) {
      final hits = List<Brick>.of(_pendingBrickHits);
      _pendingBrickHits.clear();
      for (final brick in hits) {
        brick.removeFromParent();
        _bricks.remove(brick);
        game.hitBrick(brick);
      }
    }
    if (_pendingBallLost) {
      _pendingBallLost = false;
      game.onBallLost();
    }
  }

  void _buildRound() {
    add(Walls(Vector2(kGameWidth, kGameHeight), kWallThickness));
    _spawnBricks();
    paddle = Paddle(
      size: Vector2(kPaddleWidth, kPaddleHeight),
      position: Vector2(kGameWidth * 0.5, kPaddleY),
    );
    add(paddle);
    _ball = Ball(
      radius: kBallRadius,
      position: Vector2(kGameWidth * 0.5, kServeBallY),
    );
    add(_ball!);
  }

  void _spawnBricks() {
    final brickWidth =
        (kBrickZoneWidth - (kBrickColumns - 1) * kBrickSpacing) /
        kBrickColumns;
    final brickHeight =
        (kBrickZoneHeight - (kBrickRows - 1) * kBrickSpacing) / kBrickRows;

    for (var row = 0; row < kBrickRows; row++) {
      for (var col = 0; col < kBrickColumns; col++) {
        final center = Vector2(
          kBrickZoneLeft + brickWidth * 0.5 + col * (brickWidth + kBrickSpacing),
          kBrickZoneTop + brickHeight * 0.5 + row * (brickHeight + kBrickSpacing),
        );
        final brick = Brick(
          position: center,
          size: Vector2(brickWidth, brickHeight),
          color: kBrickRowColors[row % kBrickRowColors.length],
          points: brickPointsForRow(row),
          row: row,
        );
        _bricks.add(brick);
        add(brick);
      }
    }
  }
}

/// Invisible static collision walls: top, left, right and a bottom sensor that
/// detects when the ball falls past the paddle.
class Walls extends BodyComponent<BrickBreakerGame> {
  Walls(Vector2 gameSize, double wallThickness)
    : super(
        renderBody: false,
        bodyDef: BodyDef(type: BodyType.static),
        fixtureDefs: [
          FixtureDef(
            PolygonShape()
              ..setAsBox(
                gameSize.x * 0.5,
                wallThickness * 0.5,
                Vector2(gameSize.x * 0.5, wallThickness * 0.5),
                0,
              ),
            restitution: 1,
          ),
          FixtureDef(
            PolygonShape()
              ..setAsBox(
                wallThickness * 0.5,
                gameSize.y * 0.5,
                Vector2(wallThickness * 0.5, gameSize.y * 0.5),
                0,
              ),
            restitution: 1,
          ),
          FixtureDef(
            PolygonShape()
              ..setAsBox(
                wallThickness * 0.5,
                gameSize.y * 0.5,
                Vector2(gameSize.x - wallThickness * 0.5, gameSize.y * 0.5),
                0,
              ),
            restitution: 1,
          ),
          FixtureDef(
            PolygonShape()
              ..setAsBox(
                gameSize.x * 0.5,
                wallThickness * 0.5,
                Vector2(gameSize.x * 0.5, gameSize.y - wallThickness * 0.5),
                0,
              ),
            restitution: 1,
            isSensor: true,
          ),
        ],
      ) {
    bodyDef?.userData = this;
  }
}

class Paddle extends BodyComponent<BrickBreakerGame> {
  Paddle({required this.size, Vector2? position})
    : super(
        renderBody: false,
        bodyDef: BodyDef(
          type: BodyType.kinematic,
          position: position,
          allowSleep: false,
        ),
        fixtureDefs: [
          FixtureDef(
            // Effective width of the rectangular centre is (size.x - size.y);
            // the rounded ends are covered by the two circles below.
            PolygonShape()
              ..setAsBoxXY((size.x - size.y) * 0.5, size.y * 0.5),
            restitution: 1,
            friction: 0.25,
          ),
          FixtureDef(
            CircleShape()
              ..radius = size.y * 0.5
              ..position.setValues(-size.x * 0.5 + size.y * 0.5, 0),
            restitution: 1,
            friction: 0.25,
          ),
          FixtureDef(
            CircleShape()
              ..radius = size.y * 0.5
              ..position.setValues(size.x * 0.5 - size.y * 0.5, 0),
            restitution: 1,
            friction: 0.25,
          ),
        ],
      );

  static const double maxSpeed = 20.0;
  static const double _targetGain = 16.0;

  final Vector2 size;

  @override
  void update(double dt) {
    super.update(dt);
    final x = body.position.x;
    double vx = 0;

    final axis = game.moveAxis;
    if (axis != 0) {
      vx = axis * maxSpeed;
    } else {
      final target = game.paddleTargetX;
      if (target != null) {
        final dx = target - x;
        if (dx.abs() <= 0.04) {
          if (x != target) {
            body.setTransform(Vector2(target, body.position.y), 0);
          }
          vx = 0;
        } else {
          vx = (dx * _targetGain).clamp(-maxSpeed * 1.5, maxSpeed * 1.5);
        }
      }
    }

    if ((x <= kPaddleMinX && vx < 0) || (x >= kPaddleMaxX && vx > 0)) {
      vx = 0;
    }
    body.linearVelocity = Vector2(vx, 0);
  }

  @override
  void render(Canvas canvas) {
    final rect = RRect.fromRectAndRadius(
      Rect.fromCenter(
        center: Offset.zero,
        width: size.x,
        height: size.y,
      ),
      Radius.circular(size.y * 0.5),
    );

    // Soft glow underneath the paddle.
    canvas.drawRRect(
      rect.inflate(0.09),
      Paint()..color = kAccentCyan.withValues(alpha: 0.13),
    );
    canvas.drawRRect(
      rect,
      Paint()
        ..shader = const LinearGradient(
          begin: Alignment.topCenter,
          end: Alignment.bottomCenter,
          colors: <Color>[
            Color(0xFFB8F2FF),
            Color(0xFF4CC9F0),
            Color(0xFF2477E8),
          ],
          stops: <double>[0.0, 0.55, 1.0],
        ).createShader(rect.outerRect),
    );
    // Top highlight line.
    canvas.drawRRect(
      RRect.fromRectAndRadius(
        Rect.fromCenter(
          center: Offset(0, -size.y * 0.24),
          width: size.x * 0.72,
          height: size.y * 0.16,
        ),
        Radius.circular(size.y * 0.08),
      ),
      Paint()..color = Colors.white.withValues(alpha: 0.55),
    );
  }
}

class Brick extends BodyComponent<BrickBreakerGame> {
  Brick({
    required Vector2 position,
    required this.size,
    required this.color,
    required this.points,
    required this.row,
  }) : super(
         renderBody: false,
         bodyDef: BodyDef(type: BodyType.static, position: position),
         fixtureDefs: [
           FixtureDef(
             PolygonShape()..setAsBoxXY(size.x * 0.5, size.y * 0.5),
             restitution: 1,
           ),
         ],
       ) {
    bodyDef?.userData = this;
  }

  final Vector2 size;
  final Color color;
  final int points;
  final int row;

  /// Set when a hit was registered; prevents counting one brick twice while
  /// its removal is being processed after the physics step.
  bool destroyed = false;

  @override
  void render(Canvas canvas) {
    final outer = RRect.fromRectAndRadius(
      Rect.fromCenter(
        center: Offset.zero,
        width: size.x - 0.07,
        height: size.y - 0.07,
      ),
      const Radius.circular(0.15),
    );

    canvas.drawRRect(outer, Paint()..color = color.withValues(alpha: 0.30));
    canvas.drawRRect(
      outer.deflate(0.035),
      Paint()..color = color,
    );

    // Glossy top edge.
    canvas.drawRRect(
      RRect.fromRectAndRadius(
        Rect.fromCenter(
          center: Offset(0, -size.y * 0.23),
          width: size.x * 0.70,
          height: size.y * 0.16,
        ),
        const Radius.circular(0.08),
      ),
      Paint()..color = Colors.white.withValues(alpha: 0.34),
    );
    // Shaded bottom edge.
    canvas.drawRRect(
      RRect.fromRectAndRadius(
        Rect.fromCenter(
          center: Offset(0, size.y * 0.27),
          width: size.x * 0.80,
          height: size.y * 0.12,
        ),
        const Radius.circular(0.06),
      ),
      Paint()..color = Colors.black.withValues(alpha: 0.16),
    );
  }
}

class Ball extends BodyComponent<BrickBreakerGame>
    with ContactCallbacks, ParentIsA<BrickBreakerWorld> {
  Ball({double radius = 0, Vector2? position})
    : _radius = radius,
      super(
        renderBody: false,
        bodyDef: BodyDef(
          type: BodyType.dynamic,
          position: position,
          fixedRotation: true,
          bullet: true,
        ),
        fixtureDefs: [
          FixtureDef(
            CircleShape()..radius = radius,
            restitution: 1,
            friction: 0.25,
          ),
        ],
      ) {
    bodyDef?.userData = this;
  }

  final double _radius;
  final List<Vector2> _trail = <Vector2>[];
  double? _paddleHitOffset;
  double _paddleHitAge = 0;

  void launch(math.Random random) {
    _paddleHitOffset = null;
    _paddleHitAge = 0;
    _trail.clear();
    final angle =
        (0.28 + random.nextDouble() * 0.33) * (random.nextBool() ? 1 : -1);
    final direction = Vector2(math.sin(angle), -math.cos(angle));
    body.linearVelocity = direction * game.state.ballSpeed;
  }

  void freeze() {
    body.linearVelocity = Vector2.zero();
    _paddleHitOffset = null;
    _trail.clear();
  }

  void resetToServe(double paddleX) {
    _paddleHitOffset = null;
    _paddleHitAge = 0;
    _trail.clear();
    body.linearVelocity = Vector2.zero();
    body.setTransform(Vector2(paddleX, kServeBallY), 0);
  }

  @override
  void update(double dt) {
    super.update(dt);
    final phase = game.state.phase.value;

    if (phase == BrickBreakerPhase.ready) {
      final paddleX = game.world.paddle.body.position.x;
      body.linearVelocity = Vector2.zero();
      body.setTransform(Vector2(paddleX, kServeBallY), 0);
      _trail.clear();
      return;
    }

    if (phase != BrickBreakerPhase.playing) {
      body.linearVelocity = Vector2.zero();
      _trail.clear();
      return;
    }

    // Steer the rebound when the ball leaves the paddle: hitting with the
    // paddle centre sends the ball nearly straight up, the edges add angle.
    if (_paddleHitOffset != null) {
      _paddleHitAge += dt;
      if (body.linearVelocity.y < 0) {
        final offset = _paddleHitOffset!.clamp(-1.0, 1.0);
        final angle = offset * 1.05;
        final direction = Vector2(math.sin(angle), -math.cos(angle));
        body.linearVelocity = direction * game.state.ballSpeed;
        _paddleHitOffset = null;
        _paddleHitAge = 0;
      } else if (_paddleHitAge > 0.25) {
        _paddleHitOffset = null;
      }
    }

    final velocity = body.linearVelocity;
    if (velocity.length2 > 0) {
      final target = game.state.ballSpeed;
      if ((velocity.length - target).abs() > 0.05) {
        body.linearVelocity = velocity.normalized() * target;
      }
    }

    _trail.add(body.position.clone());
    if (_trail.length > 8) _trail.removeAt(0);
  }

  @override
  void beginContact(Object other, Contact contact) {
    if (other is Brick) {
      if (!other.destroyed) {
        other.destroyed = true;
        parent.queueBrickHit(other);
      }
    } else if (other is Paddle) {
      final offset =
          (body.position.x - other.body.position.x) / (kPaddleWidth * 0.5);
      _paddleHitOffset = offset.clamp(-1.0, 1.0);
      _paddleHitAge = 0;
    } else if (other is Walls &&
        (contact.fixtureA.isSensor || contact.fixtureB.isSensor)) {
      parent.queueBallLost();
    }
  }

  @override
  void render(Canvas canvas) {
    // Motion trail behind the ball (local coordinates relative to its body).
    for (var i = 0; i < _trail.length; i++) {
      final alpha = (i + 1) / (_trail.length + 1);
      final offset = _trail[i] - body.position;
      canvas.drawCircle(
        offset.toOffset(),
        _radius * (0.25 + 0.55 * alpha),
        Paint()..color = kAccentCyan.withValues(alpha: 0.06 + 0.14 * alpha),
      );
    }

    // Halo and core.
    canvas.drawCircle(
      Offset.zero,
      _radius * 1.9,
      Paint()..color = const Color(0xFF7FDBFF).withValues(alpha: 0.16),
    );
    canvas.drawCircle(
      Offset.zero,
      _radius,
      Paint()..color = const Color(0xFFFFFDF5),
    );
    canvas.drawCircle(
      const Offset(-0.11, -0.11),
      _radius * 0.34,
      Paint()..color = Colors.white.withValues(alpha: 0.95),
    );
  }
}

class _Star {
  const _Star({
    required this.position,
    required this.radius,
    required this.alpha,
    required this.speed,
    required this.phase,
  });

  final Offset position;
  final double radius;
  final double alpha;
  final double speed;
  final double phase;
}

/// Painted space backdrop with a subtle twinkling starfield and a neon frame
/// around the play area.
class SpaceBackground extends Component {
  SpaceBackground() : super(priority: -100);

  static const int _starCount = 70;
  final math.Random _random = math.Random(7);
  late final List<_Star> _stars = List<_Star>.generate(_starCount, (_) {
    final x = _random.nextDouble() * kGameWidth;
    final y = _random.nextDouble() * kGameHeight;
    final bright = _random.nextBool();
    return _Star(
      position: Offset(x, y),
      radius: bright ? 0.035 + _random.nextDouble() * 0.035 : 0.02,
      alpha: bright ? 0.55 + _random.nextDouble() * 0.30 : 0.25,
      speed: 0.8 + _random.nextDouble() * 2.2,
      phase: _random.nextDouble() * math.pi * 2,
    );
  });

  double _time = 0;

  @override
  void update(double dt) {
    super.update(dt);
    _time += dt;
  }

  @override
  void render(Canvas canvas) {
    final rect = const Rect.fromLTWH(0, 0, kGameWidth, kGameHeight);
    canvas.drawRect(
      rect,
      Paint()
        ..shader = const LinearGradient(
          begin: Alignment.topCenter,
          end: Alignment.bottomCenter,
          colors: <Color>[
            Color(0xFF070D24),
            Color(0xFF121B47),
            Color(0xFF0A1230),
          ],
          stops: <double>[0.0, 0.55, 1.0],
        ).createShader(rect),
    );

    // Soft coloured nebulas.
    canvas.drawCircle(
      const Offset(3.4, 7.0),
      5.6,
      Paint()
        ..color = const Color(0xFF3F6BFF).withValues(alpha: 0.12)
        ..maskFilter = const MaskFilter.blur(BlurStyle.normal, 2.6),
    );
    canvas.drawCircle(
      const Offset(14.6, 23.0),
      5.0,
      Paint()
        ..color = const Color(0xFF9B5CFF).withValues(alpha: 0.10)
        ..maskFilter = const MaskFilter.blur(BlurStyle.normal, 2.4),
    );

    final starPaint = Paint();
    for (final star in _stars) {
      final twinkle = 0.65 + 0.35 * math.sin(_time * star.speed + star.phase);
      starPaint.color = Colors.white.withValues(
        alpha: (star.alpha * twinkle).clamp(0.0, 1.0),
      );
      canvas.drawCircle(star.position, star.radius, starPaint);
    }

    // Neon frame along the inner edge of the collision walls.
    final framePaint = Paint()
      ..color = kAccentCyan.withValues(alpha: 0.22)
      ..style = PaintingStyle.stroke
      ..strokeWidth = 0.06;
    canvas.drawRect(
      Rect.fromLTWH(
        kWallThickness,
        kWallThickness,
        kGameWidth - kWallThickness * 2,
        kGameHeight - kWallThickness * 2,
      ),
      framePaint,
    );
  }
}
