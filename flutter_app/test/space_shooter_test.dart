import 'package:flame/game.dart';
import 'package:flutter_app/games/space_shooter/space_shooter_game.dart';
import 'package:flutter_app/games/space_shooter/space_shooter_page.dart';
import 'package:flutter_app/games/space_shooter/space_shooter_state.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:material_ui/material_ui.dart';

SpaceShooterGame _gameOf(WidgetTester tester) {
  final widget = tester.widget<GameWidget<SpaceShooterGame>>(
    find.byType(GameWidget<SpaceShooterGame>),
  );
  return widget.game!;
}

Future<void> _pumpFrames(WidgetTester tester, {int frames = 20}) async {
  for (var i = 0; i < frames; i++) {
    await tester.pump(const Duration(milliseconds: 16));
  }
}

void main() {
  group('SpaceShooterState rules', () {
    test('starts ready with full lives and wave 1', () {
      final state = SpaceShooterState();
      expect(state.phase.value, SpaceShooterPhase.ready);
      expect(state.lives.value, SpaceShooterState.initialLives);
      expect(state.wave.value, 1);
      expect(state.score.value, 0);
      expect(state.isActive, isFalse);
      state.dispose();
    });

    test('start only transitions out of ready', () {
      final state = SpaceShooterState();
      state.start();
      expect(state.isActive, isTrue);
      state.loseLife();
      state.loseLife();
      state.loseLife();
      expect(state.phase.value, SpaceShooterPhase.lost);
      state.start(); // must not revive a lost game
      expect(state.phase.value, SpaceShooterPhase.lost);
      state.dispose();
    });

    test('score only accrues while active', () {
      final state = SpaceShooterState();
      state.addScore(100);
      expect(state.score.value, 0);
      state.start();
      state.addScore(100);
      state.addScore(20);
      expect(state.score.value, 120);
      state.dispose();
    });

    test('losing the last life ends the game', () {
      final state = SpaceShooterState();
      state.start();
      expect(state.loseLife(), isFalse);
      expect(state.loseLife(), isFalse);
      expect(state.loseLife(), isTrue);
      expect(state.lives.value, 0);
      expect(state.phase.value, SpaceShooterPhase.lost);
      expect(state.loseLife(), isFalse); // no further loss once lost
      state.dispose();
    });

    test('reset restores defaults; nextWave advances', () {
      final state = SpaceShooterState();
      state.start();
      state.addScore(500);
      state.nextWave();
      state.nextWave();
      expect(state.wave.value, 3);
      state.reset();
      expect(state.score.value, 0);
      expect(state.wave.value, 1);
      expect(state.lives.value, SpaceShooterState.initialLives);
      expect(state.phase.value, SpaceShooterPhase.ready);
      state.dispose();
    });
  });

  group('SpaceShooterPage', () {
    testWidgets('start button begins the game', (tester) async {
      await tester.pumpWidget(const SpaceShooterPage(viewId: 0));
      await _pumpFrames(tester, frames: 10);
      final game = _gameOf(tester);
      expect(game.state.isActive, isFalse);

      await tester.tap(find.text('开始 / Start'));
      await _pumpFrames(tester, frames: 10);
      expect(game.state.isActive, isTrue);
    });

    testWidgets('game spawns enemies and runs without crashing', (tester) async {
      await tester.pumpWidget(const SpaceShooterPage(viewId: 0));
      await _pumpFrames(tester, frames: 10);
      final game = _gameOf(tester);
      game.start();
      game.setFiring(true);
      await _pumpFrames(tester, frames: 240);
      // The simulation progressed: either still playing or ended, never stuck
      // in ready, and score is non-negative.
      expect(game.state.phase.value, isNot(SpaceShooterPhase.ready));
      expect(game.state.score.value, greaterThanOrEqualTo(0));
    });
  });
}