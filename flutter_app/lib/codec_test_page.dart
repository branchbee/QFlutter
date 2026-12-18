import 'dart:typed_data';

import 'package:flutter/services.dart';
import 'package:material_ui/material_ui.dart';
import 'package:qflutter_window/qflutter_window.dart';

/// Echo channel using StandardMessageCodec (served by CodecTestPlugin).
const String kStandardCodecChannel = 'qflutter/codec/standard';

/// Echo channel using JSONMessageCodec (served by CodecTestPlugin).
const String kJsonCodecChannel = 'qflutter/codec/json';

/// Sends a suite of representative values over a BasicMessageChannel and checks
/// that the host codec decodes them and echoes back an equal value of the same
/// Dart type (int stays int, double stays double, typed lists stay typed, ...).
class CodecTestPage extends StatefulWidget {
  const CodecTestPage({super.key, required this.viewId});

  final int viewId;

  @override
  State<CodecTestPage> createState() => _CodecTestPageState();
}

class _CodecCase {
  const _CodecCase(this.name, this.value);
  final String name;
  final Object? value;
}

class _CodecResult {
  const _CodecResult({
    required this.total,
    required this.failures,
    required this.elapsed,
  });

  final int total;
  final List<String> failures;
  final Duration elapsed;

  bool get passed => failures.isEmpty;
  int get passedCount => total - failures.length;
}

class _CodecTestPageState extends State<CodecTestPage> {
  static const BasicMessageChannel<Object?> _standardChannel =
      BasicMessageChannel<Object?>(
        kStandardCodecChannel,
        StandardMessageCodec(),
      );
  static const BasicMessageChannel<Object?> _jsonChannel =
      BasicMessageChannel<Object?>(kJsonCodecChannel, JSONMessageCodec());

  bool _running = true;
  _CodecResult? _standardResult;
  _CodecResult? _jsonResult;

  @override
  void initState() {
    super.initState();
    _execute();
  }

  Future<void> _execute() async {
    final standard = await _runCodec(_standardChannel, _standardCases());
    final json = await _runCodec(_jsonChannel, _jsonCases());
    if (!mounted) return;
    setState(() {
      _standardResult = standard;
      _jsonResult = json;
      _running = false;
    });
  }

  Future<void> _rerun() async {
    setState(() {
      _running = true;
      _standardResult = null;
      _jsonResult = null;
    });
    await _execute();
  }

  Future<_CodecResult> _runCodec(
    BasicMessageChannel<Object?> channel,
    List<_CodecCase> cases,
  ) async {
    final stopwatch = Stopwatch()..start();
    final failures = <String>[];
    for (final testCase in cases) {
      try {
        final reply = await channel.send(testCase.value);
        if (!deepEquals(testCase.value, reply)) {
          failures.add(
            '${testCase.name}: expected ${_describe(testCase.value)}, '
            'got ${_describe(reply)}',
          );
        }
      } catch (error) {
        failures.add('${testCase.name}: $error');
      }
    }
    stopwatch.stop();
    return _CodecResult(
      total: cases.length,
      failures: failures,
      elapsed: stopwatch.elapsed,
    );
  }

  Future<void> _closeWindow() async {
    try {
      await QFlutterWindow.closeWindow(widget.viewId);
    } on QFlutterWindowException {
      // Ignore: the window may already be closing.
    }
  }

  Widget _codecSection({
    required String title,
    required String channel,
    required String codecName,
    required _CodecResult? result,
  }) {
    final scheme = Theme.of(context).colorScheme;
    final String status;
    final Color statusColor;
    if (_running || result == null) {
      status = '测试中… / running…';
      statusColor = scheme.onSurfaceVariant;
    } else if (result.passed) {
      status =
          '全部通过 / all passed (${result.passedCount}/${result.total}) · '
          '${result.elapsed.inMilliseconds} ms';
      statusColor = Colors.green.shade700;
    } else {
      status =
          '失败 / failed: ${result.failures.length} of ${result.total} · '
          '${result.elapsed.inMilliseconds} ms';
      statusColor = scheme.error;
    }

    return Card(
      shape: RoundedRectangleBorder(
        borderRadius: BorderRadius.circular(12),
        side: BorderSide(color: scheme.outlineVariant),
      ),
      child: Padding(
        padding: const EdgeInsets.all(14),
        child: Column(
          crossAxisAlignment: CrossAxisAlignment.start,
          children: [
            Row(
              children: [
                Expanded(
                  child: Text(
                    title,
                    style: Theme.of(context).textTheme.titleMedium?.copyWith(
                      fontWeight: FontWeight.w600,
                    ),
                  ),
                ),
                Chip(label: Text(codecName)),
              ],
            ),
            const SizedBox(height: 2),
            SelectableText(
              'channel: $channel',
              style: const TextStyle(
                fontFamily: 'monospace',
                fontSize: 12,
                color: Colors.black54,
              ),
            ),
            const SizedBox(height: 6),
            Text(
              status,
              key: ValueKey('status-$channel'),
              style: TextStyle(color: statusColor, fontWeight: FontWeight.w600),
            ),
            if (result != null && result.failures.isNotEmpty) ...[
              const SizedBox(height: 6),
              for (final failure in result.failures)
                Padding(
                  padding: const EdgeInsets.only(bottom: 2),
                  child: SelectableText(
                    failure,
                    style: TextStyle(color: scheme.error, fontSize: 12),
                  ),
                ),
            ],
          ],
        ),
      ),
    );
  }

  @override
  Widget build(BuildContext context) {
    final scheme = ColorScheme.fromSeed(seedColor: Colors.teal);
    return MaterialApp(
      title: 'QFlutter Codec Test',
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
    return Scaffold(
      appBar: AppBar(
        title: Text('编解码测试 / Codec Test · View ${widget.viewId}'),
      ),
      body: SingleChildScrollView(
        padding: const EdgeInsets.all(16),
        child: Column(
          crossAxisAlignment: CrossAxisAlignment.stretch,
          children: [
            const Text(
              '通过 BasicMessageChannel 发送一组代表性值，由宿主插件用对应的 '
              'MessageCodec 解码后回显，再校验返回值的类型与内容完全一致。',
              style: TextStyle(fontSize: 13),
            ),
            const SizedBox(height: 12),
            _codecSection(
              title: '标准二进制编解码 / Standard binary codec',
              channel: kStandardCodecChannel,
              codecName: 'StandardMessageCodec',
              result: _standardResult,
            ),
            const SizedBox(height: 12),
            _codecSection(
              title: 'JSON 文本编解码 / JSON text codec',
              channel: kJsonCodecChannel,
              codecName: 'JSONMessageCodec',
              result: _jsonResult,
            ),
            const SizedBox(height: 16),
            Wrap(
              spacing: 8,
              runSpacing: 8,
              children: [
                FilledButton(
                  onPressed: _running ? null : _rerun,
                  child: const Text('重新测试 / Run again'),
                ),
                OutlinedButton(
                  onPressed: _closeWindow,
                  child: const Text('关闭窗口 / Close'),
                ),
              ],
            ),
          ],
        ),
      ),
    );
  }
}

String _describe(Object? value) {
  if (value is String) {
    final escaped = value
        .replaceAll('\n', '\\n')
        .replaceAll('\r', '\\r')
        .replaceAll('\t', '\\t');
    final shown = escaped.length > 40
        ? '${escaped.substring(0, 40)}…'
        : escaped;
    return '"$shown" (String)';
  }
  if (value is List || value is Map) {
    final raw = value.toString().replaceAll('\n', ' ');
    final shown = raw.length > 90 ? '${raw.substring(0, 90)}…' : raw;
    return '$shown (${value.runtimeType})';
  }
  return '$value (${value.runtimeType})';
}

bool _doubleEquals(double a, double b) {
  if (a.isNaN || b.isNaN) return a.isNaN && b.isNaN;
  if (a == 0.0 && b == 0.0) return a.isNegative == b.isNegative;
  return a == b;
}

bool _equalList<T>(List<T> a, List<T> b, bool Function(T, T) equals) {
  if (a.length != b.length) return false;
  for (int i = 0; i < a.length; i++) {
    if (!equals(a[i], b[i])) return false;
  }
  return true;
}

/// Type-aware deep equality: unlike `==` on Dart collections it distinguishes
/// int from double, compares Float32/Float64 NaN and -0.0 correctly, requires
/// typed data lists to keep their exact type and supports non-string map keys.
bool deepEquals(Object? a, Object? b) {
  if (identical(a, b)) return true;
  if (a == null || b == null) return a == null && b == null;

  if (a is Uint8List || b is Uint8List) {
    if (a is! Uint8List || b is! Uint8List) return false;
    return _equalList(a, b, (int x, int y) => x == y);
  }
  if (a is Int32List || b is Int32List) {
    if (a is! Int32List || b is! Int32List) return false;
    return _equalList(a, b, (int x, int y) => x == y);
  }
  if (a is Int64List || b is Int64List) {
    if (a is! Int64List || b is! Int64List) return false;
    return _equalList(a, b, (int x, int y) => x == y);
  }
  if (a is Float32List || b is Float32List) {
    if (a is! Float32List || b is! Float32List) return false;
    return _equalList(a, b, _doubleEquals);
  }
  if (a is Float64List || b is Float64List) {
    if (a is! Float64List || b is! Float64List) return false;
    return _equalList(a, b, _doubleEquals);
  }
  if (a is num && b is num) {
    if (a is double || b is double) {
      if (a is! double || b is! double) return false;
      return _doubleEquals(a, b);
    }
    return a == b;
  }
  if (a is bool || b is bool) {
    return a is bool && b is bool && a == b;
  }
  if (a is String || b is String) {
    return a is String && b is String && a == b;
  }
  if (a is List || b is List) {
    if (a is! List || b is! List || a.length != b.length) return false;
    for (int i = 0; i < a.length; i++) {
      if (!deepEquals(a[i], b[i])) return false;
    }
    return true;
  }
  if (a is Map || b is Map) {
    if (a is! Map || b is! Map || a.length != b.length) return false;
    final matched = <int>{};
    for (final entry in a.entries) {
      int index = 0;
      var found = false;
      for (final other in b.entries) {
        if (!matched.contains(index) && deepEquals(entry.key, other.key)) {
          if (!deepEquals(entry.value, other.value)) return false;
          matched.add(index);
          found = true;
          break;
        }
        index++;
      }
      if (!found) return false;
    }
    return true;
  }
  return false;
}

List<_CodecCase> _standardCases() {
  return <_CodecCase>[
    const _CodecCase('null', null),
    const _CodecCase('bool true', true),
    const _CodecCase('bool false', false),
    const _CodecCase('int32 zero', 0),
    const _CodecCase('int32 max', 2147483647),
    const _CodecCase('int32 min', -2147483648),
    const _CodecCase('int64 max', 9223372036854775807),
    const _CodecCase('int64 min', -9223372036854775808),
    const _CodecCase('int64 beyond int32', 2147483648),
    const _CodecCase('int64 negative beyond int32', -2147483649),
    const _CodecCase('int64 beyond double precision', 9007199254740993),
    const _CodecCase('double positive zero', 0.0),
    const _CodecCase('double negative zero', -0.0),
    const _CodecCase('double pi', 3.141592653589793),
    const _CodecCase('double large', 1e300),
    const _CodecCase('double min subnormal', 5e-324),
    const _CodecCase('double infinity', double.infinity),
    const _CodecCase('double negative infinity', double.negativeInfinity),
    const _CodecCase('double nan', double.nan),
    const _CodecCase('string empty', ''),
    const _CodecCase('string ascii', 'hello, QFlutter!'),
    const _CodecCase('string unicode', '你好，世界 · QFlutter 🚀😀'),
    _CodecCase('string 254+ bytes', 'a' * 300),
    _CodecCase('string 65535+ bytes', '中' * 25000),
    _CodecCase(
      'Uint8List',
      Uint8List.fromList(<int>[0, 1, 127, 128, 255]),
    ),
    _CodecCase('Uint8List empty', Uint8List(0)),
    _CodecCase(
      'Int32List',
      Int32List.fromList(<int>[-2147483648, -1, 0, 1, 2147483647]),
    ),
    _CodecCase(
      'Int64List',
      Int64List.fromList(<int>[
        -9223372036854775808,
        -1,
        0,
        9007199254740993,
        9223372036854775807,
      ]),
    ),
    _CodecCase(
      'Float32List',
      Float32List.fromList(<double>[
        0.0,
        -0.0,
        0.5,
        -2.25,
        3.4028234663852886e+38,
        double.infinity,
        double.nan,
      ]),
    ),
    _CodecCase(
      'Float64List',
      Float64List.fromList(<double>[
        0.0,
        -0.0,
        0.1,
        3.141592653589793,
        1e300,
        double.negativeInfinity,
        double.nan,
      ]),
    ),
    const _CodecCase('list empty', <Object?>[]),
    const _CodecCase('list heterogeneous', <Object?>[
      null,
      true,
      false,
      0,
      2147483648,
      1.5,
      'text',
      <Object?>[
        1,
        <String, Object?>{'nested': 'yes'},
      ],
    ]),
    const _CodecCase('map empty', <Object?, Object?>{}),
    const _CodecCase('map nested', <Object?, Object?>{
      'name': 'QFlutter',
      'count': 3,
      'ratio': 0.25,
      'enabled': true,
      'tags': <Object?>['qt', 'flutter'],
      'nested': <Object?, Object?>{
        'a': null,
        'b': 2147483648,
        'c': <double>[0.1, 2.5],
      },
    }),
    const _CodecCase('map non-string keys', <Object?, Object?>{
      1: 'int-key',
      true: 'bool-key',
      'str': 'string-key',
      2: <int>[1, 2],
      null: 'null-key',
    }),
  ];
}

List<_CodecCase> _jsonCases() {
  return <_CodecCase>[
    const _CodecCase('null', null),
    const _CodecCase('bool true', true),
    const _CodecCase('bool false', false),
    const _CodecCase('int zero', 0),
    const _CodecCase('int positive', 2147483647),
    const _CodecCase('int negative', -2147483648),
    const _CodecCase('int64 max', 9223372036854775807),
    const _CodecCase('int beyond int32', 2147483648),
    const _CodecCase('int beyond double precision', 9007199254740993),
    const _CodecCase('double positive zero', 0.0),
    const _CodecCase('double negative zero', -0.0),
    const _CodecCase('double pi', 3.141592653589793),
    const _CodecCase('double large', 1e300),
    const _CodecCase('double small', 1e-300),
    const _CodecCase('string empty', ''),
    const _CodecCase('string ascii', 'hello, QFlutter!'),
    const _CodecCase(
      'string escapes',
      'line1\nline2\t"quoted" \\ slash / back\b form\f return\r',
    ),
    const _CodecCase('string unicode', '你好，世界 · QFlutter 🚀😀'),
    const _CodecCase('string control char', 'before\u0001after'),
    _CodecCase('string long', 'x' * 70000),
    const _CodecCase('list empty', <Object?>[]),
    const _CodecCase('list mixed', <Object?>[
      null,
      true,
      1,
      2.5,
      'three',
      <Object?>[4, 5],
      <String, Object?>{'k': 'v'},
    ]),
    const _CodecCase('map empty', <String, Object?>{}),
    const _CodecCase('map nested', <String, Object?>{
      'name': 'QFlutter',
      'ints': <int>[1, 2147483648, -5],
      'double': 1.0,
      'bool': false,
      'null': null,
      'nested': <String, Object?>{'中文键': '值 🚀'},
    }),
  ];
}
