import 'package:material_ui/material_ui.dart';
import 'package:qflutter_window/qflutter_window.dart';

/// Diagnostic / test page for the host `flutter/lifecycle` and
/// `flutter/settings` plugins.
///
/// The host pushes application lifecycle states (resumed / inactive / hidden)
/// and system settings (platform brightness, text scale factor, 24-hour clock)
/// into the engine. This page displays what Dart's bindings actually received
/// and records lifecycle transitions, so both plugins can be verified without
/// extra tooling: minimize or restore the window, switch focus to another
/// window, or change the Windows text scale / theme while the page is open.
class SystemTestPage extends StatefulWidget {
  const SystemTestPage({super.key, required this.viewId});

  final int viewId;

  @override
  State<SystemTestPage> createState() => _SystemTestPageState();
}

class _SystemTestPageState extends State<SystemTestPage>
    with WidgetsBindingObserver {
  static const int _maxHistory = 8;

  AppLifecycleState? _lifecycleState;
  final List<AppLifecycleState> _history = <AppLifecycleState>[];

  @override
  void initState() {
    super.initState();
    WidgetsBinding.instance.addObserver(this);
    _lifecycleState = WidgetsBinding.instance.lifecycleState;
    if (_lifecycleState != null) _history.add(_lifecycleState!);
  }

  @override
  void dispose() {
    WidgetsBinding.instance.removeObserver(this);
    super.dispose();
  }

  @override
  void didChangeAppLifecycleState(AppLifecycleState state) {
    if (!mounted) return;
    setState(() {
      _lifecycleState = state;
      _history.add(state);
      if (_history.length > _maxHistory) _history.removeAt(0);
    });
  }

  @override
  void didChangePlatformBrightness() {
    if (mounted) setState(() {});
  }

  @override
  void didChangeTextScaleFactor() {
    if (mounted) setState(() {});
  }

  void _refresh() {
    setState(() {
      _lifecycleState = WidgetsBinding.instance.lifecycleState;
    });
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
    final scheme = ColorScheme.fromSeed(seedColor: Colors.teal);
    // This page is rendered directly inside a View (not inside the demo's
    // MaterialApp), so it provides its own MaterialApp ancestor.
    return MaterialApp(
      title: 'QFlutter System Test',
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
    final dispatcher = WidgetsBinding.instance.platformDispatcher;
    final brightness = dispatcher.platformBrightness;
    final textScale = MediaQuery.textScalerOf(context).scale(10) / 10.0;
    final use24Hour = dispatcher.alwaysUse24HourFormat;
    final lifecycle = _lifecycleState?.name ?? 'unknown';
    final history = _history.isEmpty
        ? '-'
        : _history.map((state) => state.name).join(' → ');

    return Scaffold(
      appBar: AppBar(
        title: Text('生命周期/设置测试 · View ${widget.viewId}'),
      ),
      body: Padding(
        padding: const EdgeInsets.all(16),
        child: Column(
          crossAxisAlignment: CrossAxisAlignment.start,
          children: [
            Text(
              'Lifecycle & Settings',
              style: Theme.of(context).textTheme.headlineSmall,
            ),
            const SizedBox(height: 12),
            _infoRow(
              context,
              icon: Icons.autorenew,
              label: '生命周期 / Lifecycle',
              value: lifecycle,
            ),
            _infoRow(
              context,
              icon: Icons.brightness_6_outlined,
              label: '平台亮度 / Platform brightness',
              value: brightness.name,
            ),
            _infoRow(
              context,
              icon: Icons.format_size,
              label: '文字缩放 / Text scale',
              value: textScale.toStringAsFixed(2),
            ),
            _infoRow(
              context,
              icon: Icons.schedule_outlined,
              label: '24 小时制 / 24-hour clock',
              value: '$use24Hour',
            ),
            const SizedBox(height: 8),
            Text(
              '历史 / History: $history',
              style: Theme.of(context).textTheme.bodyMedium,
            ),
            const SizedBox(height: 8),
            Text(
              '最小化 / 还原窗口、切换焦点或修改 Windows 主题/文字缩放后，这里会同步更新。',
              style: Theme.of(context).textTheme.bodySmall,
            ),
            const SizedBox(height: 16),
            Wrap(
              spacing: 8,
              runSpacing: 8,
              children: [
                FilledButton.tonal(
                  onPressed: _refresh,
                  child: const Text('刷新 Refresh'),
                ),
                OutlinedButton(
                  onPressed: _closeWindow,
                  child: const Text('关闭 Close'),
                ),
              ],
            ),
            const Spacer(),
            Opacity(
              opacity: 0.6,
              child: Text(
                'View ID: ${widget.viewId} · host plugins: flutter/lifecycle, flutter/settings',
                style: Theme.of(context).textTheme.bodySmall,
              ),
            ),
          ],
        ),
      ),
    );
  }

  Widget _infoRow(
    BuildContext context, {
    required IconData icon,
    required String label,
    required String value,
  }) {
    final scheme = Theme.of(context).colorScheme;
    return Padding(
      padding: const EdgeInsets.symmetric(vertical: 4),
      child: Row(
        children: [
          Icon(icon, size: 20, color: scheme.primary),
          const SizedBox(width: 8),
          Expanded(
            child: Text(label, style: Theme.of(context).textTheme.bodyLarge),
          ),
          Text(
            value,
            key: ValueKey<String>('value:$label'),
            style: Theme.of(context).textTheme.titleMedium?.copyWith(
              color: scheme.primary,
              fontWeight: FontWeight.w600,
            ),
          ),
        ],
      ),
    );
  }
}
