import "dart:io";

import "package:flutter/services.dart";
import "package:material_ui/material_ui.dart";
import "package:qflutter/qflutter.dart";

import "benchmark_defs.dart";
import "models.dart";
import "runner_page.dart";
import "theme.dart";

/// GPU rendering stress-test suite ported from sero583/flutter-benchmark (MIT).
///
/// Hosts the nine upstream stress scenes inside a frameless QFlutter window
/// with a self-drawn title bar. Each scene runs with the upstream [FpsTracker]
/// frame-time analysis (warmup → measured phase → result), and results can be
/// exported as JSON. The upstream Impeller/Skia A/B backend switching and
/// nvidia-smi GPU probing are dropped: the embedder fixes its backend at build
/// time and exposes no GPU counters, so only Dart RSS is sampled.
class BenchmarkPage extends StatefulWidget {
  const BenchmarkPage({super.key, required this.viewId});

  final int viewId;

  @override
  State<BenchmarkPage> createState() => _BenchmarkPageState();
}

class _BenchmarkPageState extends State<BenchmarkPage> {
  static const String _renderer = "QFlutter Embedder";

  final List<BenchmarkResult> _results = [];
  bool _runningAll = false;
  int _runAllIndex = 0;
  final GlobalKey<NavigatorState> _navigatorKey = GlobalKey<NavigatorState>();
  final GlobalKey<ScaffoldMessengerState> _messengerKey =
      GlobalKey<ScaffoldMessengerState>();

  Future<void> _closeWindow() async {
    try {
      await QFlutter.window.closeWindow(widget.viewId);
    } on QFlutterException {
      // Main view cannot be closed; ignore.
    }
  }

  Future<BenchmarkResult?> _runScene(BenchmarkDef def) async {
    return _navigatorKey.currentState!.push<BenchmarkResult>(
      MaterialPageRoute(
        builder: (_) => BenchmarkRunnerPage(
          benchmark: def,
          renderer: _renderer,
          onComplete: (_) {},
        ),
      ),
    );
  }

  Future<void> _runSingle(BenchmarkDef def) async {
    if (_runningAll) return;
    final result = await _runScene(def);
    if (!mounted || result == null) return;
    setState(() {
      _results.removeWhere((r) => r.testName == def.name);
      _results.add(result);
    });
  }

  Future<void> _runAll() async {
    if (_runningAll) return;
    setState(() {
      _runningAll = true;
      _runAllIndex = 0;
      _results.clear();
    });
    for (var i = 0; i < benchmarks.length; i++) {
      if (!mounted) break;
      setState(() => _runAllIndex = i);
      final result = await _runScene(benchmarks[i]);
      if (!mounted) break;
      if (result != null) setState(() => _results.add(result));
    }
    if (mounted) setState(() => _runningAll = false);
  }

  Future<void> _export() async {
    if (_results.isEmpty) return;
    final data = ExportData(
      systemInfo: SystemInfo.detect(_renderer),
      results: _results,
    );
    final json = data.toJsonString();
    await Clipboard.setData(ClipboardData(text: json));
    String? path;
    try {
      final ts = DateTime.now().toIso8601String().replaceAll(":", "-");
      final file = File("${Directory.systemTemp.path}/qflutter_benchmark_$ts.json");
      await file.writeAsString(json);
      path = file.path;
    } on FileSystemException {
      // Clipboard copy still succeeded; file export is best-effort.
    }
    if (!mounted) return;
    _messengerKey.currentState?.showSnackBar(
      SnackBar(
        content: Text(
          path == null
              ? "已复制 ${_results.length} 条结果到剪贴板"
              : "已复制并导出 ${_results.length} 条结果 → $path",
        ),
      ),
    );
  }

  @override
  Widget build(BuildContext context) {
    return MaterialApp(
      title: "QFlutter Benchmark",
      navigatorKey: _navigatorKey,
      scaffoldMessengerKey: _messengerKey,
      debugShowCheckedModeBanner: false,
      theme: ThemeData(
        useMaterial3: true,
        brightness: Brightness.dark,
        colorScheme: ColorScheme.fromSeed(
          seedColor: kCyan,
          brightness: Brightness.dark,
        ),
        scaffoldBackgroundColor: kBgDark,
      ),
      home: WindowResizeBorder(
        viewId: widget.viewId,
        child: Scaffold(
          backgroundColor: kBgDark,
          body: Column(
            children: <Widget>[
              WindowTitleBar(
                viewId: widget.viewId,
                height: 40,
                backgroundColor: kCardDark,
                iconColor: Colors.white70,
                onClose: _closeWindow,
                title: const Text(
                  "QFlutter 渲染压测套件 · flutter-benchmark",
                  style: TextStyle(
                    color: Colors.white,
                    fontSize: 13,
                    fontWeight: FontWeight.w600,
                  ),
                ),
              ),
              Expanded(child: _buildBody()),
            ],
          ),
        ),
      ),
    );
  }

  Widget _buildBody() {
    return SingleChildScrollView(
      padding: const EdgeInsets.all(16),
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.start,
        children: <Widget>[
          _buildToolbar(),
          const SizedBox(height: 16),
          _buildSceneGrid(),
          if (_results.isNotEmpty) ...[
            const SizedBox(height: 24),
            _buildResults(),
          ],
        ],
      ),
    );
  }

  Widget _buildToolbar() {
    return Row(
      children: <Widget>[
        Container(
          padding: const EdgeInsets.symmetric(horizontal: 10, vertical: 6),
          decoration: BoxDecoration(
            color: kCardDark,
            borderRadius: BorderRadius.circular(999),
            border: Border.all(color: kCyan.withValues(alpha: 0.4)),
          ),
          child: Row(
            mainAxisSize: MainAxisSize.min,
            children: <Widget>[
              const Icon(Icons.memory_rounded, size: 15, color: kCyan),
              const SizedBox(width: 6),
              Text(
                _renderer,
                style: const TextStyle(color: Colors.white, fontSize: 12),
              ),
            ],
          ),
        ),
        const Spacer(),
        if (_runningAll)
          Padding(
            padding: const EdgeInsets.only(right: 12),
            child: Text(
              "运行中 ${_runAllIndex + 1}/${benchmarks.length}",
              style: const TextStyle(color: kCyan, fontSize: 13),
            ),
          ),
        FilledButton.icon(
          onPressed: _runningAll ? null : _runAll,
          icon: const Icon(Icons.play_circle_fill_rounded),
          label: const Text("全部运行 Run All"),
        ),
        const SizedBox(width: 8),
        OutlinedButton.icon(
          onPressed: _results.isEmpty ? null : _export,
          icon: const Icon(Icons.ios_share_rounded),
          label: const Text("导出 JSON"),
        ),
        const SizedBox(width: 8),
        IconButton.outlined(
          onPressed: _results.isEmpty || _runningAll
              ? null
              : () => setState(_results.clear),
          icon: const Icon(Icons.delete_outline_rounded),
          tooltip: "清空结果",
        ),
      ],
    );
  }

  Widget _buildSceneGrid() {
    return LayoutBuilder(
      builder: (context, constraints) {
        const crossAxisCount = 3;
        const spacing = 12.0;
        final width =
            (constraints.maxWidth - spacing * (crossAxisCount - 1)) /
            crossAxisCount;
        return Wrap(
          spacing: spacing,
          runSpacing: spacing,
          children: <Widget>[
            for (final def in benchmarks)
              SizedBox(width: width, child: _SceneCard(def: def, onTap: () => _runSingle(def))),
          ],
        );
      },
    );
  }

  Widget _buildResults() {
    return Column(
      crossAxisAlignment: CrossAxisAlignment.start,
      children: <Widget>[
        Row(
          children: <Widget>[
            const Icon(Icons.analytics_rounded, color: kCyan, size: 18),
            const SizedBox(width: 8),
            Text(
              "结果 Results (${_results.length})",
              style: const TextStyle(
                color: Colors.white,
                fontSize: 16,
                fontWeight: FontWeight.w700,
              ),
            ),
          ],
        ),
        const SizedBox(height: 10),
        Container(
          decoration: BoxDecoration(
            color: kCardDark,
            borderRadius: BorderRadius.circular(12),
            border: Border.all(color: Colors.white.withValues(alpha: 0.10)),
          ),
          child: SingleChildScrollView(
            scrollDirection: Axis.horizontal,
            child: DataTable(
              headingRowHeight: 40,
              dataRowMinHeight: 36,
              dataRowMaxHeight: 44,
              columns: const <DataColumn>[
                DataColumn(label: Text("场景")),
                DataColumn(label: Text("Avg FPS"), numeric: true),
                DataColumn(label: Text("Min"), numeric: true),
                DataColumn(label: Text("1% Low"), numeric: true),
                DataColumn(label: Text("p95 ms"), numeric: true),
                DataColumn(label: Text("Jank %"), numeric: true),
                DataColumn(label: Text("Score"), numeric: true),
                DataColumn(label: Text("Frames"), numeric: true),
              ],
              rows: <DataRow>[
                for (final r in _results)
                  DataRow(
                    cells: <DataCell>[
                      DataCell(Text(r.testName)),
                      DataCell(Text(
                        r.avgFps.toStringAsFixed(1),
                        style: TextStyle(color: fpsColor(r.avgFps)),
                      )),
                      DataCell(Text(r.minFps.toStringAsFixed(1))),
                      DataCell(Text(r.onePercentLow.toStringAsFixed(1))),
                      DataCell(Text(r.p95FrameTimeMs.toStringAsFixed(1))),
                      DataCell(Text(r.jankPercent.toStringAsFixed(1))),
                      DataCell(Text(
                        r.smoothnessScore.toStringAsFixed(0),
                        style: TextStyle(color: scoreColor(r.smoothnessScore)),
                      )),
                      DataCell(Text("${r.totalFrames}")),
                    ],
                  ),
              ],
            ),
          ),
        ),
      ],
    );
  }
}

class _SceneCard extends StatelessWidget {
  const _SceneCard({required this.def, required this.onTap});

  final BenchmarkDef def;
  final VoidCallback onTap;

  @override
  Widget build(BuildContext context) {
    return Material(
      color: kCardDark,
      borderRadius: BorderRadius.circular(12),
      child: InkWell(
        onTap: onTap,
        borderRadius: BorderRadius.circular(12),
        child: Container(
          padding: const EdgeInsets.all(14),
          decoration: BoxDecoration(
            borderRadius: BorderRadius.circular(12),
            border: Border.all(color: def.color.withValues(alpha: 0.35)),
          ),
          child: Column(
            crossAxisAlignment: CrossAxisAlignment.start,
            mainAxisSize: MainAxisSize.min,
            children: <Widget>[
              Row(
                children: <Widget>[
                  Icon(def.icon, color: def.color, size: 22),
                  const SizedBox(width: 8),
                  Expanded(
                    child: Text(
                      def.name,
                      style: const TextStyle(
                        color: Colors.white,
                        fontSize: 14,
                        fontWeight: FontWeight.w700,
                      ),
                    ),
                  ),
                  Text(
                    "${def.duration.inSeconds}s",
                    style: TextStyle(color: Colors.grey[500], fontSize: 11),
                  ),
                ],
              ),
              const SizedBox(height: 8),
              Text(
                def.description,
                style: TextStyle(color: Colors.grey[400], fontSize: 12, height: 1.3),
              ),
            ],
          ),
        ),
      ),
    );
  }
}