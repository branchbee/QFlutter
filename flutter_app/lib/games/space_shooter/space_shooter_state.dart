import 'package:flutter/foundation.dart';

/// Logical playfield size (portrait). The page scales it with AspectRatio.
const double kGameWidth = 480;
const double kGameHeight = 720;

enum SpaceShooterPhase { ready, playing, lost }

/// Pure-Dart rules for the space shooter: score, lives, wave and phase. Kept
/// free of Flame so it can be unit tested without a game loop.
class SpaceShooterState {
  static const int initialLives = 3;

  final ValueNotifier<int> score = ValueNotifier<int>(0);
  final ValueNotifier<int> lives = ValueNotifier<int>(initialLives);
  final ValueNotifier<int> wave = ValueNotifier<int>(1);
  final ValueNotifier<SpaceShooterPhase> phase =
      ValueNotifier<SpaceShooterPhase>(SpaceShooterPhase.ready);

  bool get isActive => phase.value == SpaceShooterPhase.playing;

  void start() {
    if (phase.value == SpaceShooterPhase.ready) {
      phase.value = SpaceShooterPhase.playing;
    }
  }

  void reset() {
    score.value = 0;
    lives.value = initialLives;
    wave.value = 1;
    phase.value = SpaceShooterPhase.ready;
  }

  void addScore(int amount) {
    if (isActive) score.value += amount;
  }

  /// Decrements a life; returns true when this hit ended the game.
  bool loseLife() {
    if (!isActive) return false;
    lives.value -= 1;
    if (lives.value <= 0) {
      lives.value = 0;
      phase.value = SpaceShooterPhase.lost;
      return true;
    }
    return false;
  }

  void nextWave() {
    if (isActive) wave.value += 1;
  }

  void dispose() {
    score.dispose();
    lives.dispose();
    wave.dispose();
    phase.dispose();
  }
}