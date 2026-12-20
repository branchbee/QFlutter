import 'package:flame/game.dart';
import 'package:flutter/services.dart';
import 'package:material_ui/material_ui.dart';
import 'package:qflutter/qflutter.dart';

import 'space_shooter_game.dart';
import 'space_shooter_state.dart';

/// Hosts the Flame space shooter in one QFlutter view: keyboard + pointer
/// controls, score/lives/wave HUD and ready/pause/game-over overlays.
class SpaceShooterPage extends StatefulWidget {
  const SpaceShooterPage({super.key, required this.viewId});

  final int viewId;

  @override
  State<SpaceShooterPage> createState() => _SpaceShooterPageState();
}

class _SpaceShooterPageState extends State<SpaceShooterPage> {
  late final SpaceShooterGame _game = SpaceShooterGame();
  final FocusNode _focusNode = FocusNode(debugLabel: 'SpaceShooter');
  final Set<LogicalKeyboardKey> _heldKeys = <LogicalKeyboardKey>{};
  bool _paused = false;

  SpaceShooterState get _state => _game.state;

  @override
  void dispose() {
    _focusNode.dispose();
    _state.dispose();
    super.dispose();
  }

  void _applyHeldAxis() {
    if (_paused || !_state.isActive) return;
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

  void _startOrFire() {
    if (_paused) return;
    final phase = _state.phase.value;
    if (phase == SpaceShooterPhase.ready) {
      _game.start();
    } else if (phase == SpaceShooterPhase.lost) {
      _restart();
      _game.start();
    }
    _game.setFiring(true);
  }

  KeyEventResult _onKeyEvent(FocusNode node, KeyEvent event) {
    final key = event.logicalKey;
    final isLeft =
        key == LogicalKeyboardKey.keyA || key == LogicalKeyboardKey.arrowLeft;
    final isRight =
        key == LogicalKeyboardKey.keyD || key == LogicalKeyboardKey.arrowRight;

    if (event is KeyDownEvent) {
      if (isLeft || isRight) {
        if (!_paused && _state.isActive) {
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
          _startOrFire();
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
      if (key == LogicalKeyboardKey.space) {
        _game.setFiring(false);
        return KeyEventResult.handled;
      }
    }
    return KeyEventResult.ignored;
  }

  void _togglePause() {
    if (_state.phase.value == SpaceShooterPhase.lost) return;
    if (_paused) {
      _game.resumeEngine();
      setState(() => _paused = false);
      _focusNode.requestFocus();
    } else {
      _heldKeys.clear();
      _game.setMoveAxis(0);
      _game.setFiring(false);
      _game.pauseEngine();
      setState(() => _paused = true);
    }
  }

  void _restart() {
    _heldKeys.clear();
    _game.newGame();
    if (_paused) {
      _game.resumeEngine();
      setState(() => _paused = false);
    }
    _focusNode.requestFocus();
  }

  void _onPointer(Offset local, Size size) {
    if (_paused || !_state.isActive) return;
    if (size.width <= 0) return;
    _game.setTargetX(local.dx / size.width * kGameWidth);
  }

  void _onPointerDown(Offset local, Size size) {
    if (!_focusNode.hasFocus) _focusNode.requestFocus();
    if (_paused) return;
    if (_state.phase.value != SpaceShooterPhase.playing) _startOrFire();
    _onPointer(local, size);
    _game.setFiring(true);
  }

  Future<void> _closeWindow() async {
    try {
      await QFlutter.window.closeWindow(widget.viewId);
    } on QFlutterException catch (error) {
      if (!mounted) return;
      ScaffoldMessenger.of(context).showSnackBar(SnackBar(content: Text(error.toString())));
    }
  }

  @override
  Widget build(BuildContext context) {
    return MaterialApp(
      title: 'QFlutter Space Shooter',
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
      home: WindowResizeBorder(
        viewId: widget.viewId,
        child: Scaffold(
          backgroundColor: const Color(0xFF040817),
          body: Column(
            children: <Widget>[
              WindowTitleBar(
                viewId: widget.viewId,
                height: 40,
                backgroundColor: const Color(0xFF0B1020),
                iconColor: Colors.white70,
                onClose: _closeWindow,
                title: const Text(
                  'QFlutter 太空战机 · Space Shooter',
                  style: TextStyle(
                    color: Colors.white,
                    fontSize: 13,
                    fontWeight: FontWeight.w600,
                  ),
                ),
              ),
              Expanded(
                child: Focus(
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
                              final size = Size(constraints.maxWidth, constraints.maxHeight);
                              return Listener(
                                behavior: HitTestBehavior.opaque,
                                onPointerDown: (e) => _onPointerDown(e.localPosition, size),
                                onPointerMove: (e) => _onPointer(e.localPosition, size),
                                onPointerUp: (_) => _game.setFiring(false),
                                child: ClipRRect(
                                  borderRadius: BorderRadius.circular(10),
                                  child: GameWidget<SpaceShooterGame>(
                                    game: _game,
                                    autofocus: false,
                                  ),
                                ),
                              );
                            },
                          ),
                        ),
                      ),
                      Positioned(top: 10, left: 12, right: 12, child: _buildHud()),
                      ValueListenableBuilder<SpaceShooterPhase>(
                        valueListenable: _state.phase,
                        builder: (context, phase, _) {
                          final card = _buildOverlay(phase);
                          if (card == null) return const SizedBox.shrink();
                          return card;
                        },
                      ),
                    ],
                  ),
                ),
              ),
            ],
          ),
        ),
      ),
    );
  }

  Widget _buildHud() {
    return ListenableBuilder(
      listenable: Listenable.merge(<Listenable>[_state.score, _state.lives, _state.wave]),
      builder: (context, _) {
        final lives = _state.lives.value;
        return Row(
          children: <Widget>[
            _hudPill(
              icon: Icons.auto_awesome_rounded,
              iconColor: kAccentAmber,
              label: '${_state.score.value}'.padLeft(6, '0'),
            ),
            const SizedBox(width: 8),
            _hudPill(icon: Icons.waves_rounded, iconColor: kAccentCyan, label: 'W${_state.wave.value}'),
            const Spacer(),
            Row(
              mainAxisSize: MainAxisSize.min,
              children: <Widget>[
                for (var i = 0; i < SpaceShooterState.initialLives; i++)
                  Padding(
                    padding: const EdgeInsets.only(left: 2),
                    child: Icon(
                      i < lives ? Icons.favorite_rounded : Icons.favorite_border_rounded,
                      size: 18,
                      color: i < lives ? kAccentPink : Colors.white.withValues(alpha: 0.30),
                    ),
                  ),
              ],
            ),
            const SizedBox(width: 8),
            _hudButton(
              icon: _paused ? Icons.play_arrow_rounded : Icons.pause_rounded,
              tooltip: _paused ? '继续 (P)' : '暂停 (P)',
              onPressed: _state.isActive || _paused ? _togglePause : null,
            ),
            const SizedBox(width: 4),
            _hudButton(icon: Icons.refresh_rounded, tooltip: '重新开始 (R)', onPressed: _restart),
          ],
        );
      },
    );
  }

  Widget _hudPill({required IconData icon, required Color iconColor, required String label}) {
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

  Widget _hudButton({required IconData icon, required String tooltip, required VoidCallback? onPressed}) {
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

  Widget? _buildOverlay(SpaceShooterPhase phase) {
    if (_paused && phase != SpaceShooterPhase.lost) {
      return Center(
        child: _card(
          icon: Icons.pause_circle_filled_rounded,
          iconColor: kAccentCyan,
          title: '已暂停 PAUSED',
          subtitle: '按 P 或空格继续',
          actions: <Widget>[
            FilledButton.icon(
              onPressed: _togglePause,
              icon: const Icon(Icons.play_arrow_rounded),
              label: const Text('继续 / Resume'),
            ),
          ],
        ),
      );
    }
    switch (phase) {
      case SpaceShooterPhase.ready:
        return Align(
          alignment: const Alignment(0, 0.34),
          child: _serveHint(),
        );
      case SpaceShooterPhase.lost:
        return Center(
          child: _card(
            icon: Icons.heart_broken_rounded,
            iconColor: kAccentPink,
            title: '游戏结束 GAME OVER',
            subtitle: '得分 ${_state.score.value} · 抵达第 ${_state.wave.value} 波',
            actions: <Widget>[
              FilledButton.icon(
                onPressed: () {
                  _restart();
                  _game.start();
                },
                icon: const Icon(Icons.replay_rounded),
                label: const Text('再来一局 (R)'),
              ),
            ],
          ),
        );
      case SpaceShooterPhase.playing:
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
      ),
      child: Row(
        mainAxisSize: MainAxisSize.min,
        children: <Widget>[
          const Icon(Icons.touch_app_rounded, size: 17, color: kAccentCyan),
          const SizedBox(width: 6),
          const Text(
            '点击或按空格开始 · A/D 移动 · 空格射击',
            style: TextStyle(color: Colors.white, fontSize: 13, fontWeight: FontWeight.w600),
          ),
          const SizedBox(width: 10),
          FilledButton(
            onPressed: () {
              _focusNode.requestFocus();
              _game.start();
            },
            style: FilledButton.styleFrom(
              minimumSize: const Size(0, 34),
              padding: const EdgeInsets.symmetric(horizontal: 14),
              backgroundColor: kAccentCyan,
              foregroundColor: const Color(0xFF04101F),
            ),
            child: const Text('开始 / Start'),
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
      ),
      child: Column(
        mainAxisSize: MainAxisSize.min,
        children: <Widget>[
          Icon(icon, size: 44, color: iconColor),
          const SizedBox(height: 10),
          Text(
            title,
            textAlign: TextAlign.center,
            style: const TextStyle(color: Colors.white, fontSize: 22, fontWeight: FontWeight.w800),
          ),
          const SizedBox(height: 8),
          Text(
            subtitle,
            textAlign: TextAlign.center,
            style: TextStyle(color: Colors.white.withValues(alpha: 0.78), fontSize: 13, height: 1.4),
          ),
          const SizedBox(height: 18),
          Wrap(alignment: WrapAlignment.center, spacing: 8, runSpacing: 8, children: actions),
        ],
      ),
    );
  }
}