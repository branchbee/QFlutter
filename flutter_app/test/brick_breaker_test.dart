import 'package:flame/game.dart';
import 'package:flutter/services.dart';
import 'package:material_ui/material_ui.dart';
import 'package:flutter_app/games/brick_breaker/brick_breaker_game.dart';
import 'package:flutter_app/games/brick_breaker/brick_breaker_page.dart';
import 'package:flutter_app/games/brick_breaker/brick_breaker_state.dart';
import 'package:flutter_test/flutter_test.dart';

BrickBreakerGame _gameOf(WidgetTester tester) {
  final widget = tester.widget<GameWidget<BrickBreakerGame>>(
    find.byType(GameWidget<BrickBreakerGame>),
  );
  return widget.game!;
}

Future<void> _pumpFrames(
  WidgetTester tester, {
  int frames = 30,
  Duration step = const Duration(milliseconds: 16),
}) async {
  for (var i = 0; i < frames; i++) {
    await tester.pump(step);
  }
}

void main() {
  group('BrickBreakerState rules', () {
    test('starts ready with full lives and score zero', () {
      final state = BrickBreakerState(totalBricks: 54);
      expect(state.phase.value, BrickBreakerPhase.ready);
      expect(state.score.value, 0);
      expect(state.lives.value, 3);
      expect(state.bricksLeft.value, 54);
      expect(state.ballSpeed, BrickBreakerState.initialBallSpeed);
      expect(state.isActive, isTrue);
    });

    test('serve only transitions out of ready', () {
      final state = BrickBreakerState(totalBricks: 4);
      expect(state.brickDestroyed(10), isFalse);
      expect(state.ballLost(), isFalse);
      expect(state.serve(), isTrue);
      expect(state.phase.value, BrickBreakerPhase.playing);
      expect(state.serve(), isFalse);
      expect(state.phase.value, BrickBreakerPhase.playing);
    });

    test('bricks add score, count down and speed the ball up', () {
      final state = BrickBreakerState(totalBricks: 4);
      state.serve();
      expect(state.brickDestroyed(90), isTrue);
      expect(state.score.value, 90);
      expect(state.bricksLeft.value, 3);
      expect(state.destroyedBricks, 1);
      expect(
        state.ballSpeed,
        closeTo(
          BrickBreakerState.initialBallSpeed +
              BrickBreakerState.speedPerBrick,
          1e-9,
        ),
      );
    });

    test('clearing the last brick wins and ignores later events', () {
      final state = BrickBreakerState(totalBricks: 2);
      state.serve();
      expect(state.brickDestroyed(20), isTrue);
      expect(state.phase.value, BrickBreakerPhase.playing);
      expect(state.brickDestroyed(10), isTrue);
      expect(state.bricksLeft.value, 0);
      expect(state.phase.value, BrickBreakerPhase.won);
      expect(state.isActive, isFalse);
      expect(state.brickDestroyed(10), isFalse);
      expect(state.ballLost(), isFalse);
      expect(state.score.value, 30);
    });

    test('losing the ball spends a life and waits for the next serve', () {
      final state = BrickBreakerState(totalBricks: 3);
      state.serve();
      expect(state.ballLost(), isTrue);
      expect(state.lives.value, 2);
      expect(state.phase.value, BrickBreakerPhase.ready);
      expect(state.isActive, isTrue);
      expect(state.serve(), isTrue);
      expect(state.lives.value, 2);
    });

    test('losing every life ends the game', () {
      final state = BrickBreakerState(totalBricks: 3);
      for (var i = 0; i < BrickBreakerState.initialLives; i++) {
        state.serve();
        expect(state.ballLost(), isTrue);
      }
      expect(state.lives.value, 0);
      expect(state.phase.value, BrickBreakerPhase.lost);
      expect(state.isActive, isFalse);
      expect(state.serve(), isFalse);
      expect(state.ballLost(), isFalse);
      expect(state.lives.value, 0);
    });

    test('ball speed is capped and reset restores everything', () {
      final state = BrickBreakerState(totalBricks: 54);
      state.serve();
      for (var i = 0; i < 54; i++) {
        state.brickDestroyed(0);
      }
      expect(state.ballSpeed, BrickBreakerState.maxBallSpeed);
      expect(state.phase.value, BrickBreakerPhase.won);

      state.reset();
      expect(state.phase.value, BrickBreakerPhase.ready);
      expect(state.score.value, 0);
      expect(state.lives.value, BrickBreakerState.initialLives);
      expect(state.bricksLeft.value, 54);
      expect(state.ballSpeed, BrickBreakerState.initialBallSpeed);
    });
  });

  group('BrickBreaker GameWidget', () {
    testWidgets('page shows HUD and serve hint, serve starts the round', (
      tester,
    ) async {
      await tester.pumpWidget(const BrickBreakerPage(viewId: 7));
      await _pumpFrames(tester);

      expect(find.text('0000'), findsOneWidget);
      expect(find.text('54'), findsOneWidget);
      expect(find.text('点击或按空格发球'), findsOneWidget);
      expect(find.byIcon(Icons.favorite_rounded), findsNWidgets(3));

      final game = _gameOf(tester);
      expect(game.state.phase.value, BrickBreakerPhase.ready);
      expect(game.world.isReady, isTrue);
      expect(game.world.brickCount, 54);
      expect(game.world.children.whereType<Brick>(), hasLength(54));

      await tester.tap(find.text('发球 / Serve'));
      await _pumpFrames(tester, frames: 5);

      expect(game.state.phase.value, BrickBreakerPhase.playing);
      expect(find.text('点击或按空格发球'), findsNothing);
    });

    testWidgets('served ball breaks bricks through the physics loop', (
      tester,
    ) async {
      final game = BrickBreakerGame(seed: 3);
      await tester.pumpWidget(
        MaterialApp(home: Scaffold(body: GameWidget<BrickBreakerGame>(game: game))),
      );
      await _pumpFrames(tester, frames: 10);
      expect(game.world.isReady, isTrue);

      game.serve();
      expect(game.state.phase.value, BrickBreakerPhase.playing);
      await _pumpFrames(tester, frames: 80);

      // Within ~1.3s the ball crosses the playfield and hits the brick wall.
      expect(game.state.bricksLeft.value, lessThan(54));
      expect(game.state.score.value, greaterThan(0));
      expect(game.world.brickCount, game.state.bricksLeft.value);
    });

    testWidgets('keyboard steers the paddle and space can serve', (
      tester,
    ) async {
      await tester.pumpWidget(const BrickBreakerPage(viewId: 8));
      await _pumpFrames(tester);

      final game = _gameOf(tester);
      final startX = game.world.paddle.body.position.x;

      await tester.sendKeyDownEvent(LogicalKeyboardKey.keyA);
      expect(game.moveAxis, -1);
      await _pumpFrames(tester, frames: 15);
      expect(game.world.paddle.body.position.x, lessThan(startX));
      await tester.sendKeyUpEvent(LogicalKeyboardKey.keyA);
      await _pumpFrames(tester, frames: 2);
      expect(game.moveAxis, 0);

      await tester.sendKeyDownEvent(LogicalKeyboardKey.keyD);
      expect(game.moveAxis, 1);
      await tester.sendKeyUpEvent(LogicalKeyboardKey.keyD);

      await tester.sendKeyEvent(LogicalKeyboardKey.space);
      await _pumpFrames(tester, frames: 3);
      expect(game.state.phase.value, BrickBreakerPhase.playing);
    });

    testWidgets('lost overlay appears after three misses and restarts', (
      tester,
    ) async {
      await tester.pumpWidget(const BrickBreakerPage(viewId: 9));
      await _pumpFrames(tester);
      final game = _gameOf(tester);

      for (var i = 0; i < BrickBreakerState.initialLives; i++) {
        if (game.state.phase.value == BrickBreakerPhase.ready) {
          game.serve();
        }
        game.onBallLost();
        await _pumpFrames(tester, frames: 4);
      }

      expect(game.state.phase.value, BrickBreakerPhase.lost);
      expect(find.text('游戏结束 GAME OVER'), findsOneWidget);
      expect(find.text('再来一局 / Play Again (R)'), findsOneWidget);

      await tester.tap(find.text('再来一局 / Play Again (R)'));
      await _pumpFrames(tester, frames: 6);
      expect(game.state.phase.value, BrickBreakerPhase.ready);
      expect(game.state.lives.value, 3);
      expect(find.text('游戏结束 GAME OVER'), findsNothing);
      expect(find.text('点击或按空格发球'), findsOneWidget);
      expect(game.world.brickCount, 54);
    });

    testWidgets('pause overlay freezes the loop and resume hides it', (
      tester,
    ) async {
      await tester.pumpWidget(const BrickBreakerPage(viewId: 10));
      await _pumpFrames(tester);
      final game = _gameOf(tester);

      await tester.tap(find.byTooltip('暂停 / Pause (P)'));
      await _pumpFrames(tester, frames: 4);
      expect(find.text('已暂停 PAUSED'), findsOneWidget);

      await tester.tap(find.text('继续 / Resume'));
      await _pumpFrames(tester, frames: 4);
      expect(find.text('已暂停 PAUSED'), findsNothing);

      // P toggles pause through the keyboard focus too.
      await tester.sendKeyEvent(LogicalKeyboardKey.keyP);
      await _pumpFrames(tester, frames: 4);
      expect(find.text('已暂停 PAUSED'), findsOneWidget);
      await tester.sendKeyEvent(LogicalKeyboardKey.keyP);
      await _pumpFrames(tester, frames: 4);
      expect(find.text('已暂停 PAUSED'), findsNothing);
      expect(game.world.isReady, isTrue);
    });

    testWidgets('restart resets a finished round', (tester) async {
      await tester.pumpWidget(const BrickBreakerPage(viewId: 11));
      await _pumpFrames(tester);
      final game = _gameOf(tester);

      game.serve();
      game.hitBrick(
        game.world.children.whereType<Brick>().first,
      );
      await _pumpFrames(tester, frames: 4);
      expect(game.state.score.value, greaterThan(0));
      expect(game.state.bricksLeft.value, 53);

      await tester.sendKeyEvent(LogicalKeyboardKey.keyR);
      await _pumpFrames(tester, frames: 6);
      expect(game.state.score.value, 0);
      expect(game.state.bricksLeft.value, 54);
      expect(game.state.phase.value, BrickBreakerPhase.ready);
      expect(game.world.brickCount, 54);
    });
  });
}
