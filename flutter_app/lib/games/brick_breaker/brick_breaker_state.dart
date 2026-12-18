import 'package:flutter/foundation.dart';

/// High level phase of a Brick Breaker round.
enum BrickBreakerPhase {
  /// The ball rests on the paddle and waits to be served.
  ready,

  /// The ball is in play.
  playing,

  /// Every brick was cleared.
  won,

  /// All lives were lost.
  lost,
}

/// Pure game rules for Brick Breaker: score, lives, remaining bricks, phase
/// and the ball speed curve. Kept free of physics/rendering so the rules can
/// be unit tested without a Flame game loop.
class BrickBreakerState {
  BrickBreakerState({this.totalBricks = 54}) {
    reset();
  }

  static const int initialLives = 3;
  static const double initialBallSpeed = 20.0;
  static const double maxBallSpeed = 27.0;
  static const double speedPerBrick = 0.14;

  final int totalBricks;

  final ValueNotifier<int> score = ValueNotifier<int>(0);
  final ValueNotifier<int> lives = ValueNotifier<int>(0);
  final ValueNotifier<int> bricksLeft = ValueNotifier<int>(0);
  final ValueNotifier<BrickBreakerPhase> phase =
      ValueNotifier<BrickBreakerPhase>(BrickBreakerPhase.ready);

  int get destroyedBricks => totalBricks - bricksLeft.value;

  /// Ball speed in world units per second, ramping up as bricks are broken.
  double get ballSpeed {
    final speed = initialBallSpeed + destroyedBricks * speedPerBrick;
    return speed.clamp(initialBallSpeed, maxBallSpeed);
  }

  bool get isActive =>
      phase.value == BrickBreakerPhase.ready ||
      phase.value == BrickBreakerPhase.playing;

  void reset() {
    score.value = 0;
    lives.value = initialLives;
    bricksLeft.value = totalBricks;
    phase.value = BrickBreakerPhase.ready;
  }

  /// Moves from [BrickBreakerPhase.ready] to [BrickBreakerPhase.playing].
  bool serve() {
    if (phase.value != BrickBreakerPhase.ready) return false;
    phase.value = BrickBreakerPhase.playing;
    return true;
  }

  /// Records a destroyed brick worth [points]. Returns false if the round is
  /// not currently being played.
  bool brickDestroyed(int points) {
    if (phase.value != BrickBreakerPhase.playing) return false;
    if (bricksLeft.value <= 0) return false;
    score.value += points;
    bricksLeft.value -= 1;
    if (bricksLeft.value == 0) {
      phase.value = BrickBreakerPhase.won;
    }
    return true;
  }

  /// Records the ball falling past the bottom. Losing the last life ends the
  /// round; otherwise the next round waits for a serve.
  bool ballLost() {
    if (phase.value != BrickBreakerPhase.playing) return false;
    lives.value = lives.value > 0 ? lives.value - 1 : 0;
    phase.value =
        lives.value <= 0 ? BrickBreakerPhase.lost : BrickBreakerPhase.ready;
    return true;
  }
}
