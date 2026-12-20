import 'package:flame/game.dart';
import 'package:material_ui/material_ui.dart';
import 'package:qflutter/qflutter.dart';

import 'frame_metrics.dart';
import 'particle_bench_game.dart';

/// Particle-animation stress bench for QFlutter.
///
/// Ported from the open-source Flame particles example pattern: thousands of
/// continuously simulated particles drive the custom embedder's vsync and
/// OpenGL rasterization, while a pure-Dart [FrameMetrics] overlay reports FPS,
/// frame time and jank. Rendered in a frameless window with a self-drawn title
/// bar so it also exercises the window-shell capabilities.
class ParticleBenchPage extends StatefulWidget {
  const ParticleBenchPage({super.key, required this.viewId});

  final int viewId;

  @override
  State<ParticleBenchPage> createState() => _ParticleBenchPageState();
}

class _ParticleBenchPageState extends State<ParticleBenchPage> {
  final ParticleBenchGame _game = ParticleBenchGame();
  final FrameMetrics _metrics = FrameMetrics();
  bool _paused = false;

  BenchConfig get _config => _game.config;

  @override
  void initState() {
    super.initState();
    _metrics.liveParticles = () => _game.liveParticles;
    _metrics.start();
  }

  @override
  void dispose() {
    _metrics.dispose();
    super.dispose();
  }

  void _togglePause() {
    setState(() => _paused = !_paused);
    if (_paused) {
      _game.pauseEngine();
    } else {
      _game.resumeEngine();
    }
  }

  Future<void> _closeWindow() async {
    try {
      await QFlutter.window.closeWindow(widget.viewId);
    } on QFlutterException {
      // Main view cannot be closed; ignore.
    }
  }

  @override
  Widget build(BuildContext context) {
    return MaterialApp(
      title: 'QFlutter Particle Bench',
      debugShowCheckedModeBanner: false,
      theme: ThemeData(
        useMaterial3: true,
        brightness: Brightness.dark,
        colorScheme: ColorScheme.fromSeed(
          seedColor: const Color(0xFF00E5FF),
          brightness: Brightness.dark,
        ),
        scaffoldBackgroundColor: const Color(0xFF05070F),
      ),
      home: WindowResizeBorder(
        viewId: widget.viewId,
        child: Scaffold(
          backgroundColor: const Color(0xFF05070F),
          body: Column(
            children: <Widget>[
              WindowTitleBar(
                viewId: widget.viewId,
                height: 40,
                backgroundColor: const Color(0xFF0B1020),
                iconColor: Colors.white70,
                onClose: _closeWindow,
                title: const Text(
                  'QFlutter 性能压测台 · Particle Bench',
                  style: TextStyle(
                    color: Colors.white,
                    fontSize: 13,
                    fontWeight: FontWeight.w600,
                  ),
                ),
              ),
              Expanded(
                child: Stack(
                  fit: StackFit.expand,
                  children: <Widget>[
                    GameWidget<ParticleBenchGame>(game: _game),
                    Positioned(top: 12, left: 12, child: _buildHud()),
                    Positioned(
                      left: 12,
                      right: 12,
                      bottom: 12,
                      child: _buildControls(),
                    ),
                  ],
                ),
              ),
            ],
          ),
        ),
      ),
    );
  }

  Widget _buildHud() {
    return AnimatedBuilder(
      animation: _metrics,
      builder: (context, _) {
        final fps = _metrics.fps;
        final fpsColor = fps >= 55
            ? const Color(0xFF39E079)
            : fps >= 30
                ? const Color(0xFFFFC24B)
                : const Color(0xFFFF5C7A);
        return Container(
          padding: const EdgeInsets.symmetric(horizontal: 14, vertical: 12),
          decoration: BoxDecoration(
            color: const Color(0xCC0B1020),
            borderRadius: BorderRadius.circular(14),
            border: Border.all(color: Colors.white.withValues(alpha: 0.12)),
          ),
          child: Column(
            crossAxisAlignment: CrossAxisAlignment.start,
            mainAxisSize: MainAxisSize.min,
            children: <Widget>[
              Row(
                mainAxisSize: MainAxisSize.min,
                crossAxisAlignment: CrossAxisAlignment.baseline,
                textBaseline: TextBaseline.alphabetic,
                children: <Widget>[
                  Text(
                    fps.toStringAsFixed(0),
                    style: TextStyle(
                      color: fpsColor,
                      fontSize: 34,
                      fontWeight: FontWeight.w800,
                      height: 1,
                      fontFeatures: const <FontFeature>[FontFeature.tabularFigures()],
                    ),
                  ),
                  const SizedBox(width: 6),
                  const Text('FPS', style: TextStyle(color: Colors.white54, fontSize: 13)),
                ],
              ),
              const SizedBox(height: 8),
              _metricRow('帧耗时 avg / worst',
                  '${_metrics.avgMs.toStringAsFixed(2)} / ${_metrics.worstMs.toStringAsFixed(2)} ms'),
              _metricRow('上一帧', '${_metrics.lastMs.toStringAsFixed(2)} ms'),
              _metricRow('卡顿 jank',
                  '${_metrics.jank} (${_metrics.jankPercent.toStringAsFixed(1)}%) · 严重 ${_metrics.severeJank}'),
              _metricRow('粒子数', '${_metrics.particles} / ${_config.targetCount}'),
              _metricRow('累计帧', '${_metrics.totalFrames}'),
            ],
          ),
        );
      },
    );
  }

  Widget _metricRow(String label, String value) {
    return Padding(
      padding: const EdgeInsets.only(top: 3),
      child: Row(
        mainAxisSize: MainAxisSize.min,
        children: <Widget>[
          SizedBox(
            width: 132,
            child: Text(label, style: const TextStyle(color: Colors.white54, fontSize: 12)),
          ),
          Text(
            value,
            style: const TextStyle(
              color: Colors.white,
              fontSize: 12,
              fontWeight: FontWeight.w600,
              fontFeatures: <FontFeature>[FontFeature.tabularFigures()],
            ),
          ),
        ],
      ),
    );
  }

  Widget _buildControls() {
    return Container(
      padding: const EdgeInsets.fromLTRB(14, 10, 14, 12),
      decoration: BoxDecoration(
        color: const Color(0xCC0B1020),
        borderRadius: BorderRadius.circular(14),
        border: Border.all(color: Colors.white.withValues(alpha: 0.12)),
      ),
      child: Column(
        mainAxisSize: MainAxisSize.min,
        children: <Widget>[
          Row(
            children: <Widget>[
              Expanded(
                child: SegmentedButton<SpawnMode>(
                  segments: const <ButtonSegment<SpawnMode>>[
                    ButtonSegment(value: SpawnMode.fountain, label: Text('喷泉')),
                    ButtonSegment(value: SpawnMode.rain, label: Text('雨落')),
                    ButtonSegment(value: SpawnMode.burst, label: Text('爆发')),
                  ],
                  selected: <SpawnMode>{_config.mode},
                  onSelectionChanged: (s) => setState(() => _config.mode = s.first),
                ),
              ),
              const SizedBox(width: 12),
              FilterChip(
                label: const Text('重力'),
                selected: _config.gravity,
                onSelected: (v) => setState(() => _config.gravity = v),
              ),
              const SizedBox(width: 8),
              FilterChip(
                label: const Text('光晕'),
                selected: _config.glow,
                onSelected: (v) => setState(() => _config.glow = v),
              ),
              const SizedBox(width: 12),
              IconButton.filledTonal(
                onPressed: _togglePause,
                icon: Icon(_paused ? Icons.play_arrow_rounded : Icons.pause_rounded),
                tooltip: _paused ? '继续' : '暂停',
              ),
              const SizedBox(width: 6),
              IconButton.filledTonal(
                onPressed: () {
                  _game.resetParticles();
                  _metrics.resetStats();
                },
                icon: const Icon(Icons.refresh_rounded),
                tooltip: '重置粒子与统计',
              ),
            ],
          ),
          const SizedBox(height: 6),
          Row(
            children: <Widget>[
              const Text('粒子数量', style: TextStyle(color: Colors.white70, fontSize: 13)),
              Expanded(
                child: Slider(
                  min: 100,
                  max: 8000,
                  divisions: 79,
                  value: _config.targetCount.toDouble().clamp(100, 8000),
                  label: '${_config.targetCount}',
                  onChanged: (v) => setState(() => _config.targetCount = v.round()),
                ),
              ),
              SizedBox(
                width: 56,
                child: Text(
                  '${_config.targetCount}',
                  textAlign: TextAlign.right,
                  style: const TextStyle(
                    color: Colors.white,
                    fontWeight: FontWeight.w700,
                    fontFeatures: <FontFeature>[FontFeature.tabularFigures()],
                  ),
                ),
              ),
            ],
          ),
        ],
      ),
    );
  }
}