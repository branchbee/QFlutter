import 'package:flame/game.dart';
import 'package:flutter/services.dart';
import 'package:material_ui/material_ui.dart';
import 'package:qflutter_window/qflutter_window.dart';

import 'brick_breaker_game.dart';
import 'brick_breaker_state.dart';

/// Hosts the Flame Brick Breaker game inside one QFlutter view.
///
/// The page owns all Flutter UI around the game canvas: score/lives HUD,
/// serve / pause / win / lose cards and keyboard focus. The game itself is a
/// [BrickBreakerGame] rendered by [GameWidget].
class BrickBreakerPage extends StatefulWidget {
  const BrickBreakerPage({super.key, required this.viewId});

  final int viewId;

  @override
  State<BrickBreakerPage> createState() => _BrickBreakerPageState();
}

class _BrickBreakerPageState extends State<BrickBreakerPage> {
  late final BrickBreakerGame _game = BrickBreakerGame();
  final FocusNode _focusNode = FocusNode(debugLabel: 'BrickBreakerGame');
  final Set<LogicalKeyboardKey> _heldKeys = <LogicalKeyboardKey>{};
  bool _paused = false;

  BrickBreakerState get _state => _game.state;

  @override
  void dispose() {
    _focusNode.dispose();
    super.dispose();
  }

  bool get _isInteractive => _state.isActive;

  void _onPointerPosition(Offset local, Size size) {
    if (_paused || !_isInteractive) return;
    if (size.width <= 0 || size.height <= 0) return;
    _game.setPaddleTarget(local.dx / size.width * kGameWidth);
  }

  void _onPointerDown(Offset local, Size size) {
    if (!_focusNode.hasFocus) _focusNode.requestFocus();
    if (_paused) return;
    _onPointerPosition(local, size);
    if (_state.phase.value == BrickBreakerPhase.ready) {
      _game.serve();
    }
  }

  void _applyHeldAxis() {
    if (_paused || !_isInteractive) return;
    var axis = 0;
    if (_heldKeys.contains(LogicalKeyboardKey.keyD) ||
        _heldKeys.contains(LogicalKeyboardKey.arrowRight)) {
      axis += 1;
    }
    if (_heldKeys.contains(LogicalKeyboardKey.keyA) ||
        _heldKeys.contains(LogicalKeyboardKey.arrowLeft)) {
      axis -= 1;
    }
    _game.setMoveAxis(axis);
  }

  KeyEventResult _onKeyEvent(FocusNode node, KeyEvent event) {
    final key = event.logicalKey;
    final isLeft =
        key == LogicalKeyboardKey.keyA || key == LogicalKeyboardKey.arrowLeft;
    final isRight =
        key == LogicalKeyboardKey.keyD || key == LogicalKeyboardKey.arrowRight;

    if (event is KeyDownEvent) {
      if (isLeft || isRight) {
        if (!_paused && _isInteractive) {
          _heldKeys.add(key);
          _applyHeldAxis();
          return KeyEventResult.handled;
        }
        return KeyEventResult.ignored;
      }
      if (key == LogicalKeyboardKey.space) {
        if (_paused) {
          _togglePause();
        } else {
          final phase = _state.phase.value;
          if (phase == BrickBreakerPhase.ready) {
            _game.serve();
          } else if (phase == BrickBreakerPhase.won ||
              phase == BrickBreakerPhase.lost) {
            _restart();
          }
        }
        return KeyEventResult.handled;
      }
      if (key == LogicalKeyboardKey.keyP) {
        _togglePause();
        return KeyEventResult.handled;
      }
      if (key == LogicalKeyboardKey.keyR) {
        _restart();
        return KeyEventResult.handled;
      }
    } else if (event is KeyUpEvent) {
      if (isLeft || isRight) {
        _heldKeys.remove(key);
        _applyHeldAxis();
        return KeyEventResult.handled;
      }
    }
    return KeyEventResult.ignored;
  }

  void _togglePause() {
    final phase = _state.phase.value;
    if (phase == BrickBreakerPhase.won || phase == BrickBreakerPhase.lost) {
      return;
    }
    if (_paused) {
      _game.resumeEngine();
      setState(() => _paused = false);
      _focusNode.requestFocus();
    } else {
      _heldKeys.clear();
      _game.setMoveAxis(0);
      _game.pauseEngine();
      setState(() => _paused = true);
    }
  }

  void _restart() {
    _heldKeys.clear();
    _game.setMoveAxis(0);
    if (_paused) {
      _game.resumeEngine();
      setState(() => _paused = false);
    }
    _game.newGame();
    _focusNode.requestFocus();
  }

  Future<void> _closeWindow() async {
    try {
      await QFlutterWindow.closeWindow(widget.viewId);
    } on QFlutterWindowException catch (error) {
      if (!mounted) return;
      ScaffoldMessenger.of(
        context,
      ).showSnackBar(SnackBar(content: Text(error.toString())));
    }
  }

  @override
  Widget build(BuildContext context) {
    return MaterialApp(
      title: 'QFlutter Brick Breaker',
      debugShowCheckedModeBanner: false,
      theme: ThemeData(
        useMaterial3: true,
        brightness: Brightness.dark,
        colorScheme: ColorScheme.fromSeed(
          seedColor: kAccentCyan,
          brightness: Brightness.dark,
        ),
        scaffoldBackgroundColor: const Color(0xFF040817),
      ),
      home: Scaffold(
        backgroundColor: const Color(0xFF040817),
        body: Focus(
          focusNode: _focusNode,
          autofocus: true,
          onKeyEvent: _onKeyEvent,
          child: Stack(
            fit: StackFit.expand,
            children: <Widget>[
              const DecoratedBox(
                decoration: BoxDecoration(
                  gradient: LinearGradient(
                    begin: Alignment.topCenter,
                    end: Alignment.bottomCenter,
                    colors: <Color>[Color(0xFF02050F), Color(0xFF0A1230)],
                  ),
                ),
              ),
              Center(
                child: AspectRatio(
                  aspectRatio: kGameWidth / kGameHeight,
                  child: LayoutBuilder(
                    builder: (context, constraints) {
                      final size = Size(
                        constraints.maxWidth,
                        constraints.maxHeight,
                      );
                      return MouseRegion(
                        onHover: (event) =>
                            _onPointerPosition(event.localPosition, size),
                        child: Listener(
                          behavior: HitTestBehavior.opaque,
                          onPointerDown: (event) =>
                              _onPointerDown(event.localPosition, size),
                          onPointerMove: (event) =>
                              _onPointerPosition(event.localPosition, size),
                          child: ClipRRect(
                            borderRadius: BorderRadius.circular(10),
                            child: GameWidget<BrickBreakerGame>(
                              game: _game,
                              autofocus: false,
                            ),
                          ),
                        ),
                      );
                    },
                  ),
                ),
              ),
              Positioned(
                top: 10,
                left: 12,
                right: 12,
                child: _buildHud(),
              ),
              ValueListenableBuilder<BrickBreakerPhase>(
                valueListenable: _state.phase,
                builder: (context, phase, _) {
                  final card = _buildOverlayCard(context, phase);
                  if (card == null) return const SizedBox.shrink();
                  return Stack(children: <Widget>[card]);
                },
              ),
            ],
          ),
        ),
      ),
    );
  }

  Widget _buildHud() {
    return ListenableBuilder(
      listenable: Listenable.merge(<Listenable>[
        _state.score,
        _state.lives,
        _state.bricksLeft,
        _state.phase,
      ]),
      builder: (context, _) {
        final lives = _state.lives.value;
        return Row(
          children: <Widget>[
            IgnorePointer(
              child: _hudPill(
                icon: Icons.auto_awesome_rounded,
                iconColor: kAccentAmber,
                label: '${_state.score.value}'.padLeft(4, '0'),
              ),
            ),
            const SizedBox(width: 8),
            IgnorePointer(
              child: _hudPill(
                icon: Icons.grid_view_rounded,
                iconColor: kAccentCyan,
                label: '${_state.bricksLeft.value}',
              ),
            ),
            const Spacer(),
            IgnorePointer(
              child: Row(
                mainAxisSize: MainAxisSize.min,
                children: <Widget>[
                  for (var i = 0; i < BrickBreakerState.initialLives; i++)
                    Padding(
                      padding: const EdgeInsets.only(left: 2),
                      child: Icon(
                        i < lives
                            ? Icons.favorite_rounded
                            : Icons.favorite_border_rounded,
                        size: 18,
                        color: i < lives
                            ? kAccentPink
                            : Colors.white.withValues(alpha: 0.30),
                      ),
                    ),
                ],
              ),
            ),
            const SizedBox(width: 8),
            _hudButton(
              icon: _paused
                  ? Icons.play_arrow_rounded
                  : Icons.pause_rounded,
              tooltip: _paused ? '继续 / Resume (P)' : '暂停 / Pause (P)',
              onPressed: _isInteractive ? _togglePause : null,
            ),
            const SizedBox(width: 4),
            _hudButton(
              icon: Icons.refresh_rounded,
              tooltip: '重新开始 / Restart (R)',
              onPressed: _restart,
            ),
            const SizedBox(width: 4),
            _hudButton(
              icon: Icons.close_rounded,
              tooltip: '关闭窗口 / Close',
              onPressed: _closeWindow,
            ),
          ],
        );
      },
    );
  }

  Widget _hudPill({
    required IconData icon,
    required Color iconColor,
    required String label,
  }) {
    return Container(
      padding: const EdgeInsets.symmetric(horizontal: 10, vertical: 6),
      decoration: BoxDecoration(
        color: const Color(0xB30A1230),
        borderRadius: BorderRadius.circular(999),
        border: Border.all(color: Colors.white.withValues(alpha: 0.14)),
      ),
      child: Row(
        mainAxisSize: MainAxisSize.min,
        children: <Widget>[
          Icon(icon, size: 15, color: iconColor),
          const SizedBox(width: 5),
          Text(
            label,
            style: const TextStyle(
              color: Colors.white,
              fontSize: 13,
              fontWeight: FontWeight.w700,
              fontFeatures: <FontFeature>[FontFeature.tabularFigures()],
              letterSpacing: 0.4,
            ),
          ),
        ],
      ),
    );
  }

  Widget _hudButton({
    required IconData icon,
    required String tooltip,
    required VoidCallback? onPressed,
  }) {
    return IconButton(
      onPressed: onPressed,
      tooltip: tooltip,
      icon: Icon(icon, size: 20),
      padding: EdgeInsets.zero,
      constraints: const BoxConstraints.tightFor(width: 36, height: 36),
      style: IconButton.styleFrom(
        backgroundColor: const Color(0xCC0D1738),
        foregroundColor: Colors.white,
        disabledBackgroundColor: const Color(0x660D1738),
        disabledForegroundColor: Colors.white.withValues(alpha: 0.35),
        side: BorderSide(color: Colors.white.withValues(alpha: 0.14)),
      ),
    );
  }

  Widget? _buildOverlayCard(BuildContext context, BrickBreakerPhase phase) {
    if (_paused &&
        (phase == BrickBreakerPhase.ready ||
            phase == BrickBreakerPhase.playing)) {
      return Center(
        child: _card(
          icon: Icons.pause_circle_filled_rounded,
          iconColor: kAccentCyan,
          title: '已暂停 PAUSED',
          subtitle: '按 P 或空格继续游戏',
          actions: <Widget>[
            FilledButton.icon(
              onPressed: _togglePause,
              icon: const Icon(Icons.play_arrow_rounded),
              label: const Text('继续 / Resume'),
            ),
            const SizedBox(width: 10),
            OutlinedButton.icon(
              onPressed: _restart,
              icon: const Icon(Icons.refresh_rounded),
              label: const Text('重新开始 / Restart'),
            ),
          ],
        ),
      );
    }

    switch (phase) {
      case BrickBreakerPhase.ready:
        return Align(
          alignment: const Alignment(0, 0.34),
          child: _serveHint(),
        );
      case BrickBreakerPhase.won:
        return Center(
          child: _card(
            icon: Icons.emoji_events_rounded,
            iconColor: kAccentAmber,
            title: '关卡通过！ VICTORY',
            subtitle:
                '最终得分 ${_state.score.value} · 剩余生命 ${_state.lives.value}',
            actions: <Widget>[
              FilledButton.icon(
                onPressed: _restart,
                icon: const Icon(Icons.replay_rounded),
                label: const Text('再来一局 / Play Again (R)'),
              ),
            ],
          ),
        );
      case BrickBreakerPhase.lost:
        return Center(
          child: _card(
            icon: Icons.heart_broken_rounded,
            iconColor: kAccentPink,
            title: '游戏结束 GAME OVER',
            subtitle:
                '得分 ${_state.score.value} · 还剩 ${_state.bricksLeft.value} 块砖',
            actions: <Widget>[
              FilledButton.icon(
                onPressed: _restart,
                icon: const Icon(Icons.replay_rounded),
                label: const Text('再来一局 / Play Again (R)'),
              ),
            ],
          ),
        );
      case BrickBreakerPhase.playing:
        return null;
    }
  }

  Widget _serveHint() {
    return Container(
      padding: const EdgeInsets.fromLTRB(16, 8, 8, 8),
      decoration: BoxDecoration(
        color: const Color(0xCC0B1433),
        borderRadius: BorderRadius.circular(999),
        border: Border.all(color: kAccentCyan.withValues(alpha: 0.45)),
        boxShadow: <BoxShadow>[
          BoxShadow(
            color: kAccentCyan.withValues(alpha: 0.18),
            blurRadius: 18,
          ),
        ],
      ),
      child: Row(
        mainAxisSize: MainAxisSize.min,
        children: <Widget>[
          const Icon(Icons.touch_app_rounded, size: 17, color: kAccentCyan),
          const SizedBox(width: 6),
          const Text(
            '点击或按空格发球',
            style: TextStyle(
              color: Colors.white,
              fontSize: 13,
              fontWeight: FontWeight.w600,
            ),
          ),
          const SizedBox(width: 10),
          FilledButton(
            onPressed: _paused
                ? null
                : () {
                    _focusNode.requestFocus();
                    _game.serve();
                  },
            style: FilledButton.styleFrom(
              minimumSize: const Size(0, 34),
              padding: const EdgeInsets.symmetric(horizontal: 14),
              backgroundColor: kAccentCyan,
              foregroundColor: const Color(0xFF04101F),
            ),
            child: const Text('发球 / Serve'),
          ),
        ],
      ),
    );
  }

  Widget _card({
    required IconData icon,
    required Color iconColor,
    required String title,
    required String subtitle,
    required List<Widget> actions,
  }) {
    return Container(
      margin: const EdgeInsets.symmetric(horizontal: 22),
      padding: const EdgeInsets.fromLTRB(24, 24, 24, 20),
      decoration: BoxDecoration(
        color: const Color(0xEB0A1230),
        borderRadius: BorderRadius.circular(22),
        border: Border.all(color: Colors.white.withValues(alpha: 0.14)),
        boxShadow: const <BoxShadow>[
          BoxShadow(
            color: Color(0x80000000),
            blurRadius: 28,
            offset: Offset(0, 10),
          ),
        ],
      ),
      child: Column(
        mainAxisSize: MainAxisSize.min,
        children: <Widget>[
          Icon(icon, size: 44, color: iconColor),
          const SizedBox(height: 10),
          Text(
            title,
            textAlign: TextAlign.center,
            style: const TextStyle(
              color: Colors.white,
              fontSize: 22,
              fontWeight: FontWeight.w800,
              letterSpacing: 0.6,
            ),
          ),
          const SizedBox(height: 8),
          Text(
            subtitle,
            textAlign: TextAlign.center,
            style: TextStyle(
              color: Colors.white.withValues(alpha: 0.78),
              fontSize: 13,
              height: 1.4,
            ),
          ),
          const SizedBox(height: 18),
          Wrap(
            alignment: WrapAlignment.center,
            spacing: 8,
            runSpacing: 8,
            children: actions,
          ),
        ],
      ),
    );
  }
}
