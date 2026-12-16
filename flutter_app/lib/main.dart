import 'package:flutter/material.dart';

void main() => runApp(const QFlutterDemo());

class QFlutterDemo extends StatelessWidget {
  const QFlutterDemo({super.key});

  @override
  Widget build(BuildContext context) {
    return MaterialApp(
      debugShowCheckedModeBanner: false,
      title: 'QFlutter',
      theme: ThemeData(
        colorScheme: ColorScheme.fromSeed(seedColor: const Color(0xFF2563EB)),
        useMaterial3: true,
      ),
      home: const HomePage(),
    );
  }
}

class HomePage extends StatefulWidget {
  const HomePage({super.key});

  @override
  State<HomePage> createState() => _HomePageState();
}

class _HomePageState extends State<HomePage> {
  int count = 0;

  @override
  Widget build(BuildContext context) {
    final media = MediaQuery.of(context);
    final viewSize = media.size;
    return Scaffold(
      appBar: AppBar(
        title: const Text('QFlutter · Qt QWindow + Flutter Engine'),
        actions: [
          Center(
            child: Padding(
              padding: const EdgeInsets.symmetric(horizontal: 16),
              child: Text(
                'view ${viewSize.width.round()}×${viewSize.height.round()} @ '
                '${media.devicePixelRatio.toStringAsFixed(2)}x',
                style: Theme.of(context).textTheme.labelLarge,
              ),
            ),
          ),
        ],
      ),
      // The card stretches with the window so the Flutter surface visibly
      // fills the whole QWindow at every size.
      body: Padding(
        padding: const EdgeInsets.all(24),
        child: Card(
          margin: EdgeInsets.zero,
          child: SizedBox.expand(
            child: Center(
              child: SingleChildScrollView(
                padding: const EdgeInsets.all(32),
                child: Column(
                  mainAxisSize: MainAxisSize.min,
                  children: [
                    const Icon(Icons.layers_rounded, size: 64),
                    const SizedBox(height: 20),
                    Text('Flutter is running inside a Qt host',
                        style: Theme.of(context).textTheme.headlineSmall,
                        textAlign: TextAlign.center),
                    const SizedBox(height: 12),
                    const Text(
                      'QWindow owns the native window. Flutter Engine renders the UI.',
                      textAlign: TextAlign.center,
                    ),
                    const SizedBox(height: 24),
                    Text('Button clicks: $count',
                        style: Theme.of(context).textTheme.titleMedium),
                    const SizedBox(height: 12),
                    FilledButton.icon(
                      onPressed: () => setState(() => count++),
                      icon: const Icon(Icons.add),
                      label: const Text('Increment'),
                    ),
                  ],
                ),
              ),
            ),
          ),
        ),
      ),
    );
  }
}
