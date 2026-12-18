import 'dart:async';

import 'package:flutter/services.dart';
import 'package:material_ui/material_ui.dart';
import 'package:qflutter_window/qflutter_window.dart';

/// Test page for the host `flutter/mousecursor` plugin (MouseCursorPlugin).
///
/// It auto-cycles through every SystemMouseCursors kind on a timer, calling
/// `activateSystemCursor` directly on the channel — exactly the message the
/// framework sends when the hovered cursor changes. The native cursor therefore
/// cycles even if the page body is not laid out on screen, so the plugin can be
/// verified by watching the cursor and the host log (`cursor <kind> on view N`).
///
/// Keep the mouse over a blank area while cycling: hovering an interactive
/// widget makes the framework re-assert its own cursor (e.g. `click`).
class CursorTestPage extends StatefulWidget {
  const CursorTestPage({super.key, required this.viewId});

  final int viewId;

  @override
  State<CursorTestPage> createState() => _CursorTestPageState();
}

class _CursorTestPageState extends State<CursorTestPage> {
  /// Every SystemMouseCursors kind understood by the host plugin.
  static const List<String> _kinds = <String>[
    'basic', 'click', 'forbidden', 'wait', 'progress', 'contextMenu', 'help',
    'text', 'verticalText', 'cell', 'precise', 'move', 'grab', 'grabbing',
    'noDrop', 'alias', 'copy', 'disappearing', 'allScroll', 'resizeLeftRight',
    'resizeUpDown', 'resizeUpLeftDownRight', 'resizeUpRightDownLeft',
    'resizeUp', 'resizeDown', 'resizeLeft', 'resizeRight', 'resizeUpLeft',
    'resizeUpRight', 'resizeDownLeft', 'resizeDownRight', 'resizeColumn',
    'resizeRow', 'zoomIn', 'zoomOut', 'none',
  ];

  Timer? _timer;
  int _index = 0;
  bool _cycling = true;
  String _status = '等待激活 / waiting…';

  @override
  void initState() {
    super.initState();
    _startCycle();
  }

  @override
  void dispose() {
    _timer?.cancel();
    // Leave the window with the default cursor when the page goes away. The
    // window may already be closing, so ignore a failed restore.
    unawaited(
      SystemChannels.mouseCursor
          .invokeMethod<void>('activateSystemCursor', <String, dynamic>{
            'device': widget.viewId,
            'kind': 'basic',
          })
          .catchError((Object _) {}),
    );
    super.dispose();
  }

  void _startCycle() {
    _timer?.cancel();
    _activate(_kinds[_index]);
    _timer = Timer.periodic(const Duration(seconds: 1), (_) => _advance());
  }

  void _advance() {
    _index = (_index + 1) % _kinds.length;
    _activate(_kinds[_index]);
  }

  Future<void> _activate(String kind) async {
    try {
      await SystemChannels.mouseCursor.invokeMethod<void>(
        'activateSystemCursor',
        <String, dynamic>{'device': widget.viewId, 'kind': kind},
      );
      if (!mounted) return;
      setState(() => _status = '已激活 / activated: $kind');
    } on PlatformException catch (error) {
      if (!mounted) return;
      setState(() => _status = '错误 / error: ${error.code} ${error.message}');
    }
  }

  void _toggleCycle() {
    if (_cycling) {
      _timer?.cancel();
      setState(() => _cycling = false);
    } else {
      setState(() => _cycling = true);
      _startCycle();
    }
  }

  void _pick(String kind) {
    final index = _kinds.indexOf(kind);
    if (index < 0) return;
    _timer?.cancel();
    setState(() {
      _cycling = false;
      _index = index;
    });
    _activate(kind);
  }

  Future<void> _closeWindow() async {
    try {
      await QFlutterWindow.closeWindow(widget.viewId);
    } on QFlutterWindowException {
      // The implicit (main) view cannot be closed; ignore.
    }
  }

  @override
  Widget build(BuildContext context) {
    final scheme = ColorScheme.fromSeed(seedColor: Colors.indigo);
    // This page is rendered directly inside a View (not inside the demo's
    // MaterialApp), so it must provide its own MaterialApp ancestor for
    // Scaffold / AppBar / MaterialLocalizations just like InputTestPage.
    return MaterialApp(
      title: 'QFlutter Cursor Test',
      debugShowCheckedModeBanner: false,
      theme: ThemeData(
        colorScheme: scheme,
        appBarTheme: AppBarTheme(
          backgroundColor: scheme.primary,
          foregroundColor: scheme.onPrimary,
        ),
        scaffoldBackgroundColor: Color.alphaBlend(
          scheme.primary.withValues(alpha: 0.06),
          scheme.surface,
        ),
      ),
      home: Builder(builder: _buildPage),
    );
  }

  Widget _buildPage(BuildContext context) {
    final kind = _kinds[_index];
    return Scaffold(
      appBar: AppBar(
        title: Text('光标测试 / Cursor Test · View ${widget.viewId}'),
      ),
      body: Padding(
        padding: const EdgeInsets.all(16),
        child: Column(
          crossAxisAlignment: CrossAxisAlignment.start,
          children: [
            Text(
              '当前 kind / current: $kind',
              style: Theme.of(context).textTheme.headlineSmall,
            ),
            const SizedBox(height: 4),
            Text(_status),
            const SizedBox(height: 4),
            Text(
              '自动循环 / cycling: $_cycling · 把鼠标停在窗口空白处观察原生光标',
            ),
            const SizedBox(height: 12),
            Wrap(
              spacing: 8,
              runSpacing: 8,
              children: [
                FilledButton.tonal(
                  onPressed: _toggleCycle,
                  child: Text(_cycling ? '暂停 Pause' : '继续 Resume'),
                ),
                OutlinedButton(
                  onPressed: _closeWindow,
                  child: const Text('关闭 Close'),
                ),
              ],
            ),
            const SizedBox(height: 12),
            Expanded(
              child: SingleChildScrollView(
                child: Wrap(
                  spacing: 6,
                  runSpacing: 6,
                  children: [
                    for (final k in _kinds)
                      ChoiceChip(
                        label: Text(k),
                        selected: k == kind,
                        onSelected: (_) => _pick(k),
                      ),
                  ],
                ),
              ),
            ),
          ],
        ),
      ),
    );
  }
}