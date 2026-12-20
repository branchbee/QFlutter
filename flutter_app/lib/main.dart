import 'package:material_ui/material_ui.dart';
import 'package:qflutter/qflutter.dart';

import 'audio_spectrum_page.dart';
import 'benchmark/benchmark_page.dart';
import 'codec_test_page.dart';
import 'cursor_test_page.dart';
import 'feishu_chat_list_page.dart';
import 'games/brick_breaker/brick_breaker_page.dart';
import 'games/space_shooter/space_shooter_page.dart';
import 'input_test_page.dart';
import 'perf/particle_bench_page.dart';
import 'system_test_page.dart';
import 'texture_test_page.dart';
import 'video_player_page.dart';
import 'webview_texture_page.dart';

/// Views that render the keyboard / IME input test page instead of the demo.
final ValueNotifier<Set<int>> inputTestViews =
    ValueNotifier<Set<int>>(<int>{});

/// Views that render the mouse-cursor test page instead of the demo.
final ValueNotifier<Set<int>> cursorTestViews =
    ValueNotifier<Set<int>>(<int>{});

/// Views that render the codec (StandardMessageCodec / JSONMessageCodec) test
/// page instead of the demo.
final ValueNotifier<Set<int>> codecTestViews =
    ValueNotifier<Set<int>>(<int>{});

/// Views that render the lifecycle / settings test page instead of the demo.
final ValueNotifier<Set<int>> systemTestViews =
    ValueNotifier<Set<int>>(<int>{});

/// Views that render the Brick Breaker mini game instead of the demo.
final ValueNotifier<Set<int>> gameViews = ValueNotifier<Set<int>>(<int>{});

/// Views that render the Space Shooter mini game instead of the demo.
final ValueNotifier<Set<int>> shooterViews = ValueNotifier<Set<int>>(<int>{});

/// Views that render the external-texture (Texture widget) test page instead
/// of the demo.
final ValueNotifier<Set<int>> textureTestViews =
    ValueNotifier<Set<int>>(<int>{});

/// Views that render the WebView2 external-texture test page instead of the
/// demo.
final ValueNotifier<Set<int>> webViewTextureViews =
    ValueNotifier<Set<int>>(<int>{});

/// Views that render the Feishu-style chat list page instead of the demo.
final ValueNotifier<Set<int>> feishuChatViews =
    ValueNotifier<Set<int>>(<int>{});

/// Views that render the audio spectrum player instead of the demo.
final ValueNotifier<Set<int>> audioSpectrumViews =
    ValueNotifier<Set<int>>(<int>{});

/// Views that render the video player instead of the demo.
final ValueNotifier<Set<int>> videoViews = ValueNotifier<Set<int>>(<int>{});

/// Views that render the particle performance bench instead of the demo.
final ValueNotifier<Set<int>> perfBenchViews = ValueNotifier<Set<int>>(<int>{});

/// Views that render the flutter-benchmark rendering stress suite.
final ValueNotifier<Set<int>> benchmarkViews = ValueNotifier<Set<int>>(<int>{});

/// Build with `--dart-define=QFLUTTER_CURSOR_TEST=true` to show the cursor test
/// page in every view (handy for verifying the plugin without navigating the
/// demo). Defaults to false so the normal demo is shown.
const bool kCursorTestMain = bool.fromEnvironment('QFLUTTER_CURSOR_TEST');

void main() {
  WidgetsFlutterBinding.ensureInitialized();
  runWidget(const MultiViewApp());
}

/// Root widget shared by all Flutter views of the engine.
///
/// Listens for view additions/removals (delivered as metrics changes) and
/// builds one [View] (and therefore one independent widget tree/window UI) per
/// Flutter view exposed by `FlutterEngineAddView`.
class MultiViewApp extends StatefulWidget {
  const MultiViewApp({super.key});

  @override
  State<MultiViewApp> createState() => _MultiViewAppState();
}

class _MultiViewAppState extends State<MultiViewApp>
    with WidgetsBindingObserver {
  @override
  void initState() {
    super.initState();
    WidgetsBinding.instance.addObserver(this);
  }

  @override
  void dispose() {
    WidgetsBinding.instance.removeObserver(this);
    super.dispose();
  }

  @override
  void didChangeMetrics() {
    // View metrics changes (including views being added or removed) are
    // reported through onMetricsChanged. Rebuild the ViewCollection so newly
    // added views get their own View, and removed views are disposed.
    if (mounted) setState(() {});
  }

  @override
  Widget build(BuildContext context) {
    final views = WidgetsBinding.instance.platformDispatcher.views.toList()
      ..sort((a, b) => a.viewId.compareTo(b.viewId));
    return ListenableBuilder(
      listenable: Listenable.merge(<Listenable>[
        inputTestViews,
        cursorTestViews,
        codecTestViews,
        systemTestViews,
        gameViews,
        shooterViews,
        textureTestViews,
        webViewTextureViews,
        feishuChatViews,
        audioSpectrumViews,
        videoViews,
        perfBenchViews,
        benchmarkViews,
      ]),
      builder: (context, _) {
        return ViewCollection(
          views: <Widget>[
            for (final view in views)
              View(
                key: ValueKey<int>(view.viewId),
                view: view,
                child: _pageForView(view.viewId),
              ),
          ],
        );
      },
    );
  }

  Widget _pageForView(int viewId) {
    if (benchmarkViews.value.contains(viewId)) {
      return BenchmarkPage(viewId: viewId);
    }
    if (perfBenchViews.value.contains(viewId)) {
      return ParticleBenchPage(viewId: viewId);
    }
    if (gameViews.value.contains(viewId)) {
      return BrickBreakerPage(viewId: viewId);
    }
    if (shooterViews.value.contains(viewId)) {
      return SpaceShooterPage(viewId: viewId);
    }
    if (textureTestViews.value.contains(viewId)) {
      return TextureTestPage(viewId: viewId);
    }
    if (webViewTextureViews.value.contains(viewId)) {
      return WebViewTexturePage(viewId: viewId);
    }
    if (feishuChatViews.value.contains(viewId)) {
      return FeishuChatPage(viewId: viewId);
    }
    if (audioSpectrumViews.value.contains(viewId)) {
      return AudioSpectrumPage(viewId: viewId);
    }
    if (videoViews.value.contains(viewId)) {
      return VideoPlayerPage(viewId: viewId);
    }
    if (kCursorTestMain || cursorTestViews.value.contains(viewId)) {
      return CursorTestPage(viewId: viewId);
    }
    if (systemTestViews.value.contains(viewId)) {
      return SystemTestPage(viewId: viewId);
    }
    if (codecTestViews.value.contains(viewId)) {
      return CodecTestPage(viewId: viewId);
    }
    if (inputTestViews.value.contains(viewId)) {
      return InputTestPage(viewId: viewId);
    }
    return FlutterDemoWindow(viewId: viewId);
  }
}

/// One app instance rendered into a single Flutter view.
///
/// The main (implicit) view keeps the purple theme and plain centered layout.
/// Secondary views get an orange theme, a solid-color app bar, a colored
/// "secondary window" banner and a bordered card so they are easy to tell
/// apart from the main window at a glance.
class FlutterDemoWindow extends StatelessWidget {
  const FlutterDemoWindow({super.key, required this.viewId});

  final int viewId;

  bool get _isImplicitView =>
      WidgetsBinding.instance.platformDispatcher.implicitView?.viewId == viewId;

  @override
  Widget build(BuildContext context) {
    final isMain = _isImplicitView;
    final scheme = ColorScheme.fromSeed(
      seedColor: isMain ? Colors.deepPurple : Colors.deepOrange,
    );
    return MaterialApp(
      title: isMain ? 'QFlutter Demo' : 'QFlutter Secondary Window',
      debugShowCheckedModeBanner: false,
      theme: ThemeData(
        colorScheme: scheme,
        appBarTheme: AppBarTheme(
          backgroundColor: isMain ? scheme.inversePrimary : scheme.primary,
          foregroundColor: isMain ? scheme.onSurface : scheme.onPrimary,
        ),
        scaffoldBackgroundColor: isMain
            ? scheme.surface
            : Color.alphaBlend(
                scheme.primary.withValues(alpha: 0.10),
                scheme.surface,
              ),
      ),
      home: MyHomePage(
        title: isMain ? 'QFlutter 主窗口' : 'QFlutter 副窗口',
        viewId: viewId,
        isSecondary: !isMain,
      ),
    );
  }
}

class MyHomePage extends StatefulWidget {
  const MyHomePage({
    super.key,
    required this.title,
    required this.viewId,
    required this.isSecondary,
  });

  final String title;
  final int viewId;
  final bool isSecondary;

  @override
  State<MyHomePage> createState() => _MyHomePageState();
}

class _MyHomePageState extends State<MyHomePage> {
  int _counter = 0;
  Size? _windowSize;

  int get _viewId => widget.viewId;

  bool get _isImplicitView =>
      WidgetsBinding.instance.platformDispatcher.implicitView?.viewId ==
      widget.viewId;

  @override
  void initState() {
    super.initState();
    _refreshWindowSize();
  }

  Future<void> _refreshWindowSize() async {
    try {
      final size = await QFlutter.window.getSize(viewId: _viewId);
      if (!mounted) return;
      setState(() => _windowSize = size);
    } on QFlutterException {
      // The window plugin is optional when running on another host.
    }
  }

  Future<void> _resizeWindow(double width, double height) async {
    try {
      final applied = await QFlutter.window.setSize(
        width,
        height,
        viewId: _viewId,
      );
      if (!mounted) return;
      setState(() => _windowSize = applied);
    } on QFlutterException catch (error) {
      _showError(error);
    }
  }

  Future<void> _openWindow() async {
    try {
      await QFlutter.window.openWindow(
        width: 800,
        height: 600,
        title: 'QFlutter Window',
      );
    } on QFlutterException catch (error) {
      _showError(error);
    }
  }

  Future<void> _openInputTestWindow() async {
    try {
      final viewId = await QFlutter.window.openWindow(
        width: 760,
        height: 680,
        title: 'QFlutter IME Test',
      );
      inputTestViews.value = <int>{...inputTestViews.value, viewId};
    } on QFlutterException catch (error) {
      _showError(error);
    }
  }

  Future<void> _openCursorTestWindow() async {
    try {
      final viewId = await QFlutter.window.openWindow(
        width: 760,
        height: 680,
        title: 'QFlutter Cursor Test',
      );
      cursorTestViews.value = <int>{...cursorTestViews.value, viewId};
    } on QFlutterException catch (error) {
      _showError(error);
    }
  }

  Future<void> _openCodecTestWindow() async {
    try {
      final viewId = await QFlutter.window.openWindow(
        width: 860,
        height: 760,
        title: 'QFlutter Codec Test',
      );
      codecTestViews.value = <int>{...codecTestViews.value, viewId};
    } on QFlutterException catch (error) {
      _showError(error);
    }
  }

  Future<void> _openSystemTestWindow() async {
    try {
      final viewId = await QFlutter.window.openWindow(
        width: 760,
        height: 600,
        title: 'QFlutter System Test',
      );
      systemTestViews.value = <int>{...systemTestViews.value, viewId};
    } on QFlutterException catch (error) {
      _showError(error);
    }
  }

  Future<void> _openBrickBreakerWindow() async {
    try {
      final viewId = await QFlutter.window.openWindow(
        width: 560,
        height: 720,
        title: 'QFlutter Brick Breaker',
      );
      gameViews.value = <int>{...gameViews.value, viewId};
    } on QFlutterException catch (error) {
      _showError(error);
    }
  }

  Future<void> _openSpaceShooterWindow() async {
    try {
      final viewId = await QFlutter.window.openWindow(
        width: 560,
        height: 800,
        title: 'QFlutter Space Shooter',
        frameless: true,
      );
      shooterViews.value = <int>{...shooterViews.value, viewId};
    } on QFlutterException catch (error) {
      _showError(error);
    }
  }

  Future<void> _openParticleBenchWindow() async {
    try {
      final viewId = await QFlutter.window.openWindow(
        width: 1100,
        height: 760,
        title: 'QFlutter Particle Bench',
        frameless: true,
      );
      perfBenchViews.value = <int>{...perfBenchViews.value, viewId};
    } on QFlutterException catch (error) {
      _showError(error);
    }
  }

  Future<void> _openBenchmarkWindow() async {
    try {
      final viewId = await QFlutter.window.openWindow(
        width: 1100,
        height: 760,
        title: 'QFlutter Benchmark',
        frameless: true,
      );
      benchmarkViews.value = <int>{...benchmarkViews.value, viewId};
    } on QFlutterException catch (error) {
      _showError(error);
    }
  }

  Future<void> _openTextureTestWindow() async {
    try {
      final viewId = await QFlutter.window.openWindow(
        width: 800,
        height: 700,
        title: 'QFlutter Texture Test',
      );
      textureTestViews.value = <int>{...textureTestViews.value, viewId};
    } on QFlutterException catch (error) {
      _showError(error);
    }
  }

  Future<void> _openWebViewTextureWindow() async {
    try {
      final viewId = await QFlutter.window.openWindow(
        width: 1120,
        height: 780,
        title: 'QFlutter WebView Texture',
      );
      webViewTextureViews.value = <int>{...webViewTextureViews.value, viewId};
    } on QFlutterException catch (error) {
      _showError(error);
    }
  }

  Future<void> _openFeishuChatWindow() async {
    try {
      final viewId = await QFlutter.window.openWindow(
        width: 1200,
        height: 800,
        title: 'QFlutter Feishu Chat',
        frameless: true,
      );
      feishuChatViews.value = <int>{...feishuChatViews.value, viewId};
    } on QFlutterException catch (error) {
      _showError(error);
    }
  }

  Future<void> _openAudioSpectrumWindow() async {
    try {
      final viewId = await QFlutter.window.openWindow(
        width: 1200,
        height: 800,
        title: 'QFlutter Audio Spectrum',
      );
      audioSpectrumViews.value = <int>{...audioSpectrumViews.value, viewId};
    } on QFlutterException catch (error) {
      _showError(error);
    }
  }

  Future<void> _openVideoPlayerWindow() async {
    try {
      final viewId = await QFlutter.window.openWindow(
        width: 1200,
        height: 800,
        title: 'QFlutter Video Player',
      );
      videoViews.value = <int>{...videoViews.value, viewId};
    } on QFlutterException catch (error) {
      _showError(error);
    }
  }

  Future<void> _centerWindow() async {
    try {
      await QFlutter.window.center(viewId: _viewId);
    } on QFlutterException catch (error) {
      _showError(error);
    }
  }

  Future<void> _closeWindow() async {
    try {
      await QFlutter.window.closeWindow(_viewId);
    } on QFlutterException catch (error) {
      _showError(error);
    }
  }

  void _showError(QFlutterException error) {
    if (!mounted) return;
    ScaffoldMessenger.of(
      context,
    ).showSnackBar(SnackBar(content: Text(error.toString())));
  }

  void _incrementCounter() {
    setState(() {
      _counter++;
    });
  }

  @override
  Widget build(BuildContext context) {
    final isImplicit = _isImplicitView;
    final scheme = Theme.of(context).colorScheme;

    final controls = Column(
      mainAxisAlignment: MainAxisAlignment.center,
      children: [
        Chip(
          avatar: Icon(
            isImplicit ? Icons.home_outlined : Icons.open_in_new,
            size: 18,
          ),
          label: Text(
            isImplicit
                ? 'View ID: $_viewId (main / implicit)'
                : 'View ID: $_viewId (secondary)',
          ),
          backgroundColor: isImplicit ? null : scheme.primaryContainer,
          side: isImplicit ? null : BorderSide(color: scheme.primary),
        ),
        const SizedBox(height: 16),
        const Text('You have pushed the button this many times:'),
        Text(
          '$_counter',
          style: Theme.of(context).textTheme.headlineMedium?.copyWith(
            color: widget.isSecondary ? scheme.primary : null,
          ),
        ),
        const SizedBox(height: 16),
        Text(
          _windowSize == null
              ? 'Window plugin ready'
              : 'Window size: ${_windowSize!.width.round()} × ${_windowSize!.height.round()}',
          style: Theme.of(context).textTheme.bodyMedium,
        ),
        const SizedBox(height: 12),
        Wrap(
          spacing: 8,
          runSpacing: 8,
          alignment: WrapAlignment.center,
          children: [
            FilledButton.icon(
              onPressed: _openParticleBenchWindow,
              icon: const Icon(Icons.speed_rounded),
              label: const Text('性能压测台 / Particle Bench'),
            ),
            FilledButton.icon(
              onPressed: _openBenchmarkWindow,
              icon: const Icon(Icons.science_rounded),
              label: const Text('渲染压测套件 / flutter-benchmark'),
            ),
            FilledButton.icon(
              onPressed: _openBrickBreakerWindow,
              icon: const Icon(Icons.sports_esports_rounded),
              label: const Text('砖块破坏者小游戏 / Brick Breaker'),
            ),
            FilledButton.icon(
              onPressed: _openSpaceShooterWindow,
              icon: const Icon(Icons.rocket_launch_rounded),
              label: const Text('太空战机 / Space Shooter'),
            ),
            FilledButton.icon(
              onPressed: _openTextureTestWindow,
              icon: const Icon(Icons.texture),
              label: const Text('纹理测试 / Texture Test'),
            ),
            FilledButton.icon(
              onPressed: _openWebViewTextureWindow,
              icon: const Icon(Icons.web_rounded),
              label: const Text('WebView 纹理 / WebView Texture'),
            ),
            FilledButton.icon(
              onPressed: _openFeishuChatWindow,
              icon: const Icon(Icons.forum_outlined),
              label: const Text('飞书聊天列表 / Feishu Chat'),
            ),
            FilledButton.icon(
              onPressed: _openAudioSpectrumWindow,
              icon: const Icon(Icons.graphic_eq_rounded),
              label: const Text('音频频谱 / Audio Spectrum'),
            ),
            FilledButton.icon(
              onPressed: _openVideoPlayerWindow,
              icon: const Icon(Icons.smart_display_rounded),
              label: const Text('视频播放 / Video Player'),
            ),
            FilledButton.icon(
              onPressed: _openWindow,
              icon: const Icon(Icons.add_to_queue),
              label: const Text('New Window'),
            ),
            FilledButton.icon(
              onPressed: _openInputTestWindow,
              icon: const Icon(Icons.keyboard_alt_outlined),
              label: const Text('输入测试窗口 / IME Test'),
            ),
            FilledButton.icon(
              onPressed: _openCursorTestWindow,
              icon: const Icon(Icons.mouse_outlined),
              label: const Text('光标测试 / Cursor Test'),
            ),
            FilledButton.icon(
              onPressed: _openCodecTestWindow,
              icon: const Icon(Icons.swap_horiz),
              label: const Text('编解码测试 / Codec Test'),
            ),
            FilledButton.icon(
              onPressed: _openSystemTestWindow,
              icon: const Icon(Icons.tune),
              label: const Text('生命周期/设置 / Lifecycle & Settings'),
            ),
            FilledButton.tonal(
              onPressed: () => _resizeWindow(900, 600),
              child: const Text('900 × 600'),
            ),
            FilledButton.tonal(
              onPressed: () => _resizeWindow(1280, 800),
              child: const Text('1280 × 800'),
            ),
            OutlinedButton(
              onPressed: _centerWindow,
              child: const Text('居中 Center'),
            ),
            if (!isImplicit)
              OutlinedButton.icon(
                onPressed: _closeWindow,
                icon: const Icon(Icons.close),
                label: const Text('Close Window'),
              ),
          ],
        ),
      ],
    );

    final body = widget.isSecondary
        ? Column(
            children: [
              Container(
                width: double.infinity,
                color: scheme.primary,
                padding: const EdgeInsets.symmetric(
                  horizontal: 16,
                  vertical: 10,
                ),
                child: Row(
                  children: [
                    Icon(
                      Icons.layers_outlined,
                      color: scheme.onPrimary,
                      size: 18,
                    ),
                    const SizedBox(width: 8),
                    Expanded(
                      child: Text(
                        'SECONDARY WINDOW · 子窗口视图 · View ID $_viewId',
                        style: TextStyle(
                          color: scheme.onPrimary,
                          fontWeight: FontWeight.w600,
                          letterSpacing: 0.4,
                        ),
                      ),
                    ),
                  ],
                ),
              ),
              Expanded(
                child: Center(
                  child: SingleChildScrollView(
                    padding: const EdgeInsets.all(24),
                    child: Card(
                      shape: RoundedRectangleBorder(
                        borderRadius: BorderRadius.circular(16),
                        side: BorderSide(color: scheme.primary, width: 2),
                      ),
                      child: Padding(
                        padding: const EdgeInsets.all(24),
                        child: controls,
                      ),
                    ),
                  ),
                ),
              ),
            ],
          )
        : Center(
            child: SingleChildScrollView(
              padding: const EdgeInsets.all(24),
              child: controls,
            ),
          );

    return Scaffold(
      appBar: AppBar(
        title: Row(
          mainAxisSize: MainAxisSize.min,
          children: [
            Icon(
              widget.isSecondary ? Icons.open_in_new : Icons.home_outlined,
              size: 20,
            ),
            const SizedBox(width: 8),
            Text(widget.title),
          ],
        ),
      ),
      body: body,
      floatingActionButton: FloatingActionButton(
        onPressed: _incrementCounter,
        tooltip: 'Increment',
        backgroundColor: widget.isSecondary ? scheme.primary : null,
        foregroundColor: widget.isSecondary ? scheme.onPrimary : null,
        child: const Icon(Icons.add),
      ),
    );
  }
}
