import 'package:material_ui/material_ui.dart';
import 'package:qflutter/qflutter.dart';

/// Secondary-window test page for the host keyboard / text input (IME) plugin:
/// single-line, multi-line and password fields plus a live view of the
/// TextEditingValue (text / selection / composing range) and submit events.
class InputTestPage extends StatefulWidget {
  const InputTestPage({super.key, required this.viewId});

  final int viewId;

  @override
  State<InputTestPage> createState() => _InputTestPageState();
}

class _InputTestPageState extends State<InputTestPage> {
  final TextEditingController _single = TextEditingController();
  final TextEditingController _multi =
      TextEditingController(text: '第一行\n第二行');
  final TextEditingController _password = TextEditingController();

  String _lastEvent = '等待输入 / Waiting for input…';
  int _submitCount = 0;

  @override
  void initState() {
    super.initState();
    _single.addListener(_onValueChanged);
    _multi.addListener(_onValueChanged);
    _password.addListener(_onValueChanged);
  }

  @override
  void dispose() {
    _single.removeListener(_onValueChanged);
    _multi.removeListener(_onValueChanged);
    _password.removeListener(_onValueChanged);
    _single.dispose();
    _multi.dispose();
    _password.dispose();
    super.dispose();
  }

  void _onValueChanged() {
    if (mounted) setState(() {});
  }

  void _record(String event) {
    if (!mounted) return;
    setState(() {
      _submitCount++;
      _lastEvent = '$event  (#$_submitCount)';
    });
  }

  String _escape(String text) =>
      text.replaceAll('\n', '\\n').replaceAll('\t', '\\t');

  String _valueLine(TextEditingController controller, {bool mask = false}) {
    final value = controller.value;
    final text = mask ? '•' * value.text.length : _escape(value.text);
    final selection = value.selection;
    final composing = value.composing;
    return 'text="$text"  selection=${selection.baseOffset}..${selection.extentOffset}  '
        'composing=${composing.start}..${composing.end}';
  }

  Future<void> _closeWindow() async {
    try {
      await QFlutter.window.closeWindow(widget.viewId);
    } on QFlutterException catch (error) {
      _record('closeWindow 失败: $error');
    }
  }

  Future<void> _copyToClipboard() async {
    try {
      await QFlutter.clipboard.setText(_single.text);
      _record('clipboard.setText("${_escape(_single.text)}")');
    } on QFlutterException catch (error) {
      _record('clipboard.setText 失败: $error');
    }
  }

  Future<void> _pasteFromClipboard() async {
    try {
      final String text = await QFlutter.clipboard.getText();
      if (!mounted) return;
      if (text.isEmpty) {
        _record('clipboard.getText → 空');
        return;
      }
      _multi.value = TextEditingValue(
        text: text,
        selection: TextSelection.collapsed(offset: text.length),
      );
      _record('clipboard.getText → "${_escape(text)}"');
    } on QFlutterException catch (error) {
      _record('clipboard.getText 失败: $error');
    }
  }

  Widget _field({
    required String label,
    required String hint,
    required TextEditingController controller,
    required Widget status,
    bool obscure = false,
    int maxLines = 1,
    int? minLines,
    TextInputType? keyboardType,
    TextInputAction? textInputAction,
    ValueChanged<String>? onSubmitted,
    bool autofocus = false,
  }) {
    final scheme = Theme.of(context).colorScheme;
    return Column(
      crossAxisAlignment: CrossAxisAlignment.start,
      children: [
        TextField(
          controller: controller,
          obscureText: obscure,
          maxLines: maxLines,
          minLines: minLines,
          keyboardType: keyboardType,
          textInputAction: textInputAction,
          onSubmitted: onSubmitted,
          autofocus: autofocus,
          decoration: InputDecoration(
            labelText: label,
            hintText: hint,
            border: const OutlineInputBorder(),
            filled: true,
            fillColor: scheme.surfaceContainerHighest.withValues(alpha: 0.35),
          ),
        ),
        const SizedBox(height: 4),
        status,
        const SizedBox(height: 14),
      ],
    );
  }

  Widget _stateLine(TextEditingController controller, {bool mask = false}) {
    return SelectableText(
      _valueLine(controller, mask: mask),
      style: const TextStyle(
        fontFamily: 'monospace',
        fontSize: 12,
        color: Colors.black54,
      ),
    );
  }

  @override
  Widget build(BuildContext context) {
    final scheme = ColorScheme.fromSeed(seedColor: Colors.teal);
    final statusStyle = const TextStyle(
      fontFamily: 'monospace',
      fontSize: 12,
      color: Colors.black54,
    );
    return MaterialApp(
      title: 'QFlutter IME Test',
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
      home: Scaffold(
        appBar: AppBar(
          title: Row(
            mainAxisSize: MainAxisSize.min,
            children: [
              const Icon(Icons.keyboard_alt_outlined, size: 20),
              const SizedBox(width: 8),
              Text('IME 输入测试 · View ${widget.viewId}'),
            ],
          ),
        ),
        body: SingleChildScrollView(
          padding: const EdgeInsets.all(20),
          child: Card(
            shape: RoundedRectangleBorder(
              borderRadius: BorderRadius.circular(16),
              side: BorderSide(color: scheme.primary, width: 2),
            ),
            child: Padding(
              padding: const EdgeInsets.all(20),
              child: Column(
                crossAxisAlignment: CrossAxisAlignment.stretch,
                children: [
                  Text(
                    '键盘 / IME 输入测试 · Keyboard & IME input test',
                    style: Theme.of(context).textTheme.titleMedium?.copyWith(
                          color: scheme.primary,
                          fontWeight: FontWeight.w600,
                        ),
                  ),
                  const SizedBox(height: 6),
                  const Text(
                    '测试点：英文输入、中文 IME 组合（预编辑下划线/候选窗）、Backspace/Delete、'
                    '方向键与 Shift 选区、Home/End、Ctrl+A/C/X/V、单行 Enter 提交与多行换行、Tab 切换焦点。',
                    style: TextStyle(fontSize: 12.5),
                  ),
                  const SizedBox(height: 16),
                  _field(
                    label: '单行文本 / Single line (Enter = done)',
                    hint: '输入英文或中文（测试 IME 组合输入）…',
                    controller: _single,
                    autofocus: true,
                    textInputAction: TextInputAction.done,
                    onSubmitted: (value) =>
                        _record('onSubmitted(单行): "$value"'),
                    status: _stateLine(_single),
                  ),
                  _field(
                    label: '多行文本 / Multiline (Enter = newline)',
                    hint: '多行输入，Enter 换行，Ctrl+V 粘贴',
                    controller: _multi,
                    maxLines: 4,
                    minLines: 3,
                    keyboardType: TextInputType.multiline,
                    textInputAction: TextInputAction.newline,
                    status: _stateLine(_multi),
                  ),
                  _field(
                    label: '密码框 / Password (obscureText)',
                    hint: '隐藏文本输入',
                    controller: _password,
                    obscure: true,
                    textInputAction: TextInputAction.done,
                    onSubmitted: (value) =>
                        _record('onSubmitted(密码): ${'•' * value.length}'),
                    status: _stateLine(_password, mask: true),
                  ),
                  Container(
                    width: double.infinity,
                    padding: const EdgeInsets.all(12),
                    decoration: BoxDecoration(
                      color: scheme.primaryContainer.withValues(alpha: 0.45),
                      borderRadius: BorderRadius.circular(10),
                    ),
                    child: Column(
                      crossAxisAlignment: CrossAxisAlignment.start,
                      children: [
                        Text(
                          '最近事件 / Last event',
                          style: Theme.of(context).textTheme.labelLarge?.copyWith(
                                color: scheme.primary,
                              ),
                        ),
                        const SizedBox(height: 4),
                        SelectableText(_lastEvent, style: statusStyle),
                      ],
                    ),
                  ),
                  const SizedBox(height: 16),
                  Wrap(
                    spacing: 8,
                    runSpacing: 8,
                    alignment: WrapAlignment.end,
                    children: [
                      OutlinedButton.icon(
                        key: const ValueKey<String>('clipboard-copy'),
                        onPressed: _copyToClipboard,
                        icon: const Icon(Icons.copy_rounded),
                        label: const Text('复制单行 / Copy'),
                      ),
                      OutlinedButton.icon(
                        key: const ValueKey<String>('clipboard-paste'),
                        onPressed: _pasteFromClipboard,
                        icon: const Icon(Icons.paste_rounded),
                        label: const Text('粘贴到多行 / Paste'),
                      ),
                      OutlinedButton.icon(
                        key: const ValueKey<String>('close-window'),
                        onPressed: _closeWindow,
                        icon: const Icon(Icons.close),
                        label: const Text('关闭窗口 / Close Window'),
                      ),
                    ],
                  ),
                ],
              ),
            ),
          ),
        ),
      ),
    );
  }
}
