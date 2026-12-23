#include "QFlutterApplication.h"
#include "QtWindow.h"
#include "log/log.h"
#include "plugins/LocaleResolver.h"

#include <QCommandLineParser>
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <QScreen>
#include <QTimer>

#include <cmath>

using namespace QFlutterLog;

namespace {

constexpr int kMainWindowWidth = 1100;
constexpr int kMainWindowHeight = 720;

QString firstExistingDir(const QStringList& candidates) {
    for (const QString& candidate : candidates) {
        if (QFileInfo(candidate).isDir()) return QDir(candidate).absolutePath();
    }
    return {};
}

QString firstExistingFile(const QStringList& candidates) {
    for (const QString& candidate : candidates) {
        if (QFileInfo(candidate).isFile()) return QFileInfo(candidate).absoluteFilePath();
    }
    return {};
}

// Accepts the flutter_assets directory itself, an app root containing
// build/flutter_assets, or an AOT bundle directory containing flutter_assets.
QString normalizeAssetsDirectory(const QString& raw) {
    if (raw.isEmpty()) return {};
    const QDir dir(raw);
    for (const QString& rel :
         {QStringLiteral("flutter_assets"), QStringLiteral("build/flutter_assets")}) {
        const QString nested = dir.filePath(rel);
        if (QFileInfo(nested).isDir()) return QDir(nested).absolutePath();
    }
    if (QFileInfo(raw).isDir()) return QDir(raw).absolutePath();
    return raw;
}

bool containsKernelBlob(const QString& assetsDir) {
    return !assetsDir.isEmpty() &&
           QFileInfo(QDir(assetsDir).filePath(QStringLiteral("kernel_blob.bin"))).isFile();
}

QString findAppSoInDir(const QString& dir) {
    if (dir.isEmpty() || !QFileInfo(dir).isDir()) return {};
    const QDir base(dir);
    for (const QString& rel : {QStringLiteral("app.so"), QStringLiteral("windows/app.so"),
                               QStringLiteral("data/app.so")}) {
        const QFileInfo candidate(base.filePath(rel));
        if (candidate.isFile()) return candidate.absoluteFilePath();
    }
    return {};
}

// Standard layouts put flutter_assets beside app.so or one level below it
// (AOT bundle: <bundle>/windows/app.so + <bundle>/flutter_assets).
QString findAppSoNearAssets(const QString& assetsDir) {
    if (assetsDir.isEmpty()) return {};
    const QDir base(assetsDir);
    for (const QString& rel : {QStringLiteral("../app.so"), QStringLiteral("../windows/app.so"),
                               QStringLiteral("../data/app.so"), QStringLiteral("app.so")}) {
        const QFileInfo candidate(QDir::cleanPath(base.filePath(rel)));
        if (candidate.isFile()) return candidate.absoluteFilePath();
    }
    return {};
}

QString findAssetsNearAppSo(const QString& appSo) {
    if (appSo.isEmpty()) return {};
    const QDir base = QFileInfo(appSo).absoluteDir();
    for (const QString& rel :
         {QStringLiteral("flutter_assets"), QStringLiteral("../flutter_assets")}) {
        const QString candidate = QDir::cleanPath(base.filePath(rel));
        if (QFileInfo(candidate).isDir()) return candidate;
    }
    return {};
}

}  // namespace

QFlutterApplication::QFlutterApplication(QGuiApplication& qtApp, QObject* parent)
    : QObject(parent),
      m_qtApp(qtApp),
      m_vsync(&m_engineManager, this),
      m_taskRunner(&m_engineManager, this),
      m_viewManager(&m_engineManager, &m_windowManager, this),
      m_platformChannel(&m_engineManager, &m_pluginLoader) {
    QCoreApplication::setApplicationName(QStringLiteral("QFlutter"));
    QCoreApplication::setApplicationVersion(QStringLiteral("0.1.0"));

    // Load host plugins (each serves one MethodChannel) before the engine can
    // dispatch Dart calls to them.
    m_textures.setHost(&m_engineManager, &m_renderer);
    PluginContext pluginContext;
    pluginContext.engine = &m_engineManager;
    pluginContext.views = &m_viewManager;
    pluginContext.windows = &m_windowManager;
    pluginContext.textures = &m_textures;
    m_pluginLoader.setContext(pluginContext);
    m_pluginLoader.loadBuiltins();

    m_renderer.setViewManager(&m_viewManager);
    m_viewManager.setRenderer(&m_renderer);
    m_viewManager.setVsyncScheduler(&m_vsync);
    m_baton.renderer = &m_renderer;
    m_baton.vsync = &m_vsync;
    m_baton.taskRunner = &m_taskRunner;
    m_baton.platformChannel = &m_platformChannel;
    m_baton.textures = &m_textures;
}

QFlutterApplication::~QFlutterApplication() {
    shutdown();
}

bool QFlutterApplication::resolveConfiguration() {
    QCommandLineParser parser;
    parser.addHelpOption();
    parser.addOption({QStringLiteral("assets"),
                      QStringLiteral("Flutter assets directory (flutter_assets)"),
                      QStringLiteral("path")});
    parser.addOption({QStringLiteral("app-so"),
                      QStringLiteral("Path to the AOT snapshot (app.so); implies AOT mode"),
                      QStringLiteral("path")});
    parser.addOption({QStringLiteral("mode"),
                      QStringLiteral("Dart launch mode: auto (default), jit or aot"),
                      QStringLiteral("mode")});
    parser.addOption(
        {QStringLiteral("icu"), QStringLiteral("Path to icudtl.dat"), QStringLiteral("path")});
    parser.process(m_qtApp);

    LaunchMode requested = LaunchMode::Auto;
    if (parser.isSet(QStringLiteral("mode"))) {
        const QString mode = parser.value(QStringLiteral("mode")).trimmed().toLower();
        if (mode.isEmpty() || mode == QStringLiteral("auto")) {
            requested = LaunchMode::Auto;
        } else if (mode == QStringLiteral("jit") || mode == QStringLiteral("debug")) {
            requested = LaunchMode::Jit;
        } else if (mode == QStringLiteral("aot") || mode == QStringLiteral("release")) {
            requested = LaunchMode::Aot;
        } else {
            logE(kApp) << "unknown --mode:" << mode << "(expected auto, jit or aot)";
            return false;
        }
    }

    const QDir appDir(QCoreApplication::applicationDirPath());
    const QDir cwd = QDir::current();
    const QDir sourceDir(QStringLiteral(QFLUTTER_SOURCE_DIR));

    const QString explicitAssetsRaw = parser.value(QStringLiteral("assets"));
    const QString explicitAssets =
        explicitAssetsRaw.isEmpty() ? QString() : normalizeAssetsDirectory(explicitAssetsRaw);
    const QString explicitAppSoRaw = parser.value(QStringLiteral("app-so"));

    // JIT layout: flutter_assets with kernel_blob.bin (flutter build bundle).
    const QString jitAssets = firstExistingDir({
        appDir.filePath(QStringLiteral("flutter_assets")),
        appDir.filePath(QStringLiteral("../flutter_app/build/flutter_assets")),
        appDir.filePath(QStringLiteral("../../flutter_app/build/flutter_assets")),
        cwd.filePath(QStringLiteral("flutter_app/build/flutter_assets")),
        QDir(QStringLiteral(QFLUTTER_SOURCE_DIR))
            .filePath(QStringLiteral("flutter_app/build/flutter_assets")),
    });

    // AOT layout: app.so + flutter_assets (flutter assemble release bundle).
    const QString aotRoot = firstExistingDir({
        appDir.filePath(QStringLiteral("flutter_aot")),
        appDir.filePath(QStringLiteral("../flutter_app/build/aot_bundle")),
        appDir.filePath(QStringLiteral("../../flutter_app/build/aot_bundle")),
        cwd.filePath(QStringLiteral("flutter_app/build/aot_bundle")),
        QDir(QStringLiteral(QFLUTTER_SOURCE_DIR))
            .filePath(QStringLiteral("flutter_app/build/aot_bundle")),
    });

    QString appSo;
    if (!explicitAppSoRaw.isEmpty()) {
        if (QFileInfo(explicitAppSoRaw).isFile()) {
            appSo = QFileInfo(explicitAppSoRaw).absoluteFilePath();
        } else if (QFileInfo(explicitAppSoRaw).isDir()) {
            appSo = findAppSoInDir(explicitAppSoRaw);
        }
        if (appSo.isEmpty()) {
            logE(kApp) << "--app-so not found:" << explicitAppSoRaw;
            return false;
        }
    }
    if (appSo.isEmpty() && !explicitAssets.isEmpty()) {
        appSo = findAppSoNearAssets(explicitAssets);
    }
    if (appSo.isEmpty() && !aotRoot.isEmpty()) {
        appSo = findAppSoInDir(aotRoot);
    }
    if (appSo.isEmpty()) {
        // Snapshot placed directly beside the executable or under data/.
        appSo = findAppSoInDir(appDir.absolutePath());
    }

    bool useAot = false;
    switch (requested) {
        case LaunchMode::Aot:
            useAot = true;
            break;
        case LaunchMode::Jit:
            useAot = false;
            break;
        case LaunchMode::Auto:
            if (!explicitAppSoRaw.isEmpty()) {
                useAot = true;
            } else if (!explicitAssets.isEmpty()) {
                useAot = !containsKernelBlob(explicitAssets) && !appSo.isEmpty();
            } else {
                useAot = jitAssets.isEmpty() && !appSo.isEmpty();
            }
            break;
    }

    QString assets;
    if (useAot) {
        if (appSo.isEmpty()) {
            logE(kApp) << "AOT mode requires an app.so snapshot, but none was found";
            logE(kApp)
                << "Build it: cd flutter_app && flutter assemble --output=build/aot_bundle "
                   "-dTargetPlatform=windows-x64 -dBuildMode=release -dTargetFile=lib/main.dart "
                   "release_bundle_windows-x64_assets";
            return false;
        }
        assets = !explicitAssets.isEmpty() ? explicitAssets : findAssetsNearAppSo(appSo);
        if (assets.isEmpty() && !aotRoot.isEmpty()) {
            const QString candidate = QDir(aotRoot).filePath(QStringLiteral("flutter_assets"));
            if (QFileInfo(candidate).isDir()) assets = QDir(candidate).absolutePath();
        }
    } else {
        assets = !explicitAssets.isEmpty() ? explicitAssets : jitAssets;
    }

    m_icuPath = parser.value(QStringLiteral("icu"));
    if (m_icuPath.isEmpty()) {
        m_icuPath = firstExistingFile({
            appDir.filePath(QStringLiteral("icudtl.dat")),
            appDir.filePath(QStringLiteral("data/icudtl.dat")),
            appDir.filePath(QStringLiteral("windows-x64/debug/icudtl.dat")),
            appDir.filePath(QStringLiteral("../flutter_embedder_sdk/lib/windows-x64/debug/icudtl.dat")),
            appDir.filePath(QStringLiteral("../../flutter_embedder_sdk/lib/windows-x64/debug/icudtl.dat")),
            cwd.filePath(QStringLiteral("flutter_embedder_sdk/lib/windows-x64/debug/icudtl.dat")),
            sourceDir.filePath(QStringLiteral("flutter_embedder_sdk/lib/windows-x64/debug/icudtl.dat")),
            sourceDir.filePath(QStringLiteral("flutter_embedder_sdk/lib/windows-x64/release/icudtl.dat")),
            // Legacy flat SDK layout.
            appDir.filePath(QStringLiteral("../../flutter_embedder_sdk/lib/icudtl.dat")),
            cwd.filePath(QStringLiteral("flutter_embedder_sdk/lib/icudtl.dat")),
            sourceDir.filePath(QStringLiteral("flutter_embedder_sdk/lib/icudtl.dat")),
        });
    }

    if (assets.isEmpty() || !QFileInfo(assets).isDir() || m_icuPath.isEmpty() ||
        !QFileInfo(m_icuPath).isFile()) {
        logE(kApp) << "Usage: QFlutter [--mode auto|jit|aot] [--assets <flutter_assets>] "
                      "[--app-so <app.so>] [--icu <icudtl.dat>]";
        logE(kApp) << "  assets (dir):" << assets;
        logE(kApp) << "  app.so (file):" << (useAot ? appSo : QStringLiteral("<jit>"));
        logE(kApp) << "  icu (file):" << m_icuPath;
        logE(kApp) << "Build the Dart bundle first: cd flutter_app && flutter pub get && "
                      "flutter build bundle";
        logE(kApp) << "For AOT run: flutter assemble --output=build/aot_bundle "
                      "-dTargetPlatform=windows-x64 -dBuildMode=release "
                      "-dTargetFile=lib/main.dart release_bundle_windows-x64_assets";
        return false;
    }

    m_assetsDirectory = assets;
    m_appSoPath = useAot ? appSo : QString();

    // Fail early with an actionable message instead of letting the engine reject
    // the project arguments ("could not resolve the kernel binary").
    if (m_appSoPath.isEmpty() && !containsKernelBlob(m_assetsDirectory)) {
        logE(kApp) << "JIT mode requires kernel_blob.bin in" << m_assetsDirectory;
        logE(kApp) << "Rebuild the JIT bundle: cd flutter_app && flutter build bundle";
        return false;
    }
    return true;
}

bool QFlutterApplication::initialize() {
    if (!resolveConfiguration()) return false;
    logI(kApp) << "launch mode:" << (m_appSoPath.isEmpty() ? "JIT" : "AOT");
    logI(kApp) << "assets:" << m_assetsDirectory;
    if (!m_appSoPath.isEmpty()) logI(kApp) << "app.so:" << m_appSoPath;
    logI(kApp) << "icu:" << m_icuPath;

    m_mainWindow = m_windowManager.createWindow(
        kImplicitViewId, QStringLiteral("QFlutter 0.1"), kMainWindowWidth, kMainWindowHeight);
    if (!m_mainWindow) {
        logE(kApp) << "failed to create main window";
        return false;
    }
    m_viewManager.setMainWindow(m_mainWindow);

    connect(m_mainWindow, &QWindow::visibleChanged, this, [this] { maybeStartEngine(); });
    connect(m_mainWindow, &QtWindow::metricsChanged, this, [this] { maybeStartEngine(); });
    connect(m_mainWindow, &QtWindow::windowClosing, this, [this] {
        if (m_stopping) return;
        logI(kApp) << "main window closing, stopping engine";
        shutdown();
    });

    // Track the refresh rate of the screen the main window is on (may change
    // when the window moves across monitors or display settings change).
    connect(m_mainWindow, &QWindow::screenChanged, this, [this](QScreen*) {
        updateVsyncRefreshRate();
    });
    connect(&m_qtApp, &QGuiApplication::primaryScreenChanged, this,
            [this](QScreen*) { updateVsyncRefreshRate(); });
    auto* refreshPoll = new QTimer(this);
    refreshPoll->setInterval(1000);
    connect(refreshPoll, &QTimer::timeout, this, [this] { updateVsyncRefreshRate(); });
    refreshPoll->start();
    updateVsyncRefreshRate();

    m_windowManager.showWindow(m_mainWindow);

    // Some window systems expose the window after the first event-loop turn.
    QTimer::singleShot(0, this, [this] { maybeStartEngine(); });
    return true;
}

int QFlutterApplication::exec() {
    const int rc = m_qtApp.exec();
    m_stopping = true;
    logI(kApp) << QStringLiteral("event loop finished (exit code %1), releasing engine").arg(rc);
    shutdown();
    return rc;
}

void QFlutterApplication::shutdown() {
    if (m_stopped) return;
    m_stopping = true;
    m_stopped = true;
    stopModules();
}

void QFlutterApplication::stopModules() {
    // Return outstanding vsync batons to the engine before shutting it down
    // (the embedder requires all batons to be returned by shutdown).
    m_vsync.shutdown();
    m_taskRunner.clearPendingTasks();
    m_pluginLoader.notifyEngineStopping();
    // Unregister external textures and release their GL names while both the
    // engine and the renderer's shared context are still alive.
    m_textures.shutdown();
    m_engineManager.stop();
    m_viewManager.clearAll();
    m_renderer.shutdown();
    m_pluginLoader.unloadAll();
}

void QFlutterApplication::maybeStartEngine() {
    if (m_stopping || m_failed || m_engineManager.isRunning() || !m_mainWindow ||
        !m_mainWindow->isExposed()) {
        return;
    }
    logI(kApp) << "main window exposed, starting Flutter engine";
    if (!startEngine()) {
        m_failed = true;
        logE(kApp) << "unable to start Flutter engine";
        QCoreApplication::exit(1);
    }
}

void QFlutterApplication::updateVsyncRefreshRate() {
    QScreen* screen = m_mainWindow ? m_mainWindow->screen() : nullptr;
    if (!screen) screen = QGuiApplication::primaryScreen();
    qreal hertz = screen ? screen->refreshRate() : 0.0;
    if (!std::isfinite(hertz) || hertz <= 0.0) hertz = 60.0;
    if (m_lastRefreshRate > 0.0 && qFuzzyCompare(hertz, m_lastRefreshRate)) return;
    m_lastRefreshRate = hertz;
    m_vsync.setRefreshRate(hertz);
    logI(kApp) << "display refresh rate" << hertz << "Hz";
}

bool QFlutterApplication::startEngine() {
    if (!m_renderer.initialize(m_mainWindow)) return false;

    // Keep the UTF-8 buffers alive until FlutterEngineInitialize returns.
    const QByteArray assets = m_assetsDirectory.toUtf8();
    const QByteArray icu = m_icuPath.toUtf8();

    FlutterProjectArgs args{};
    args.struct_size = sizeof(FlutterProjectArgs);
    args.assets_path = assets.constData();
    args.icu_data_path = icu.constData();
    // Vsync callback receives the FlutterEngineBaton* user_data passed to
    // FlutterEngineInitialize; the scheduler paces frames at the screen's
    // refresh rate and returns batons on the platform (GUI) thread.
    updateVsyncRefreshRate();
    args.vsync_callback = &FlutterVsyncScheduler::vsyncCallback;
    // Dart MethodChannel bridge: routes calls to loaded plugins (e.g. qflutter/window).
    args.platform_message_callback = &FlutterPlatformChannel::messageCallback;
    // Localization: lets the framework resolve the app's supported locale that
    // best matches the OS UI language (PlatformDispatcher.computePlatformResolvedLocale).
    // The active locale list itself is pushed by LocalizationPlugin on engine start.
    args.compute_platform_resolved_locale_callback = &locale_resolver::computePlatformResolvedLocale;
    // Multi-view compositor: the engine renders each view into an offscreen FBO
    // and asks the renderer to present it.
    args.compositor = m_renderer.compositor();
    // Route platform-thread tasks (including platform messages/MethodChannels)
    // through the Qt event loop. Without a platform task runner the engine
    // queues these tasks on its own internal message loop that nothing pumps.
    args.custom_task_runners = m_taskRunner.customTaskRunners();

    if (!m_engineManager.start(m_renderer.rendererConfig(), args, &m_baton, m_appSoPath)) {
        m_renderer.shutdown();
        return false;
    }

    // The implicit view (id 0) is created by the engine at startup. Mark it
    // usable and push the initial metrics of the main window.
    m_viewManager.onEngineStarted();
    // Let plugins that push state to Dart (lifecycle, settings) send their
    // initial values now that the engine is running and the view is ready.
    m_pluginLoader.notifyEngineStarted();
    logI(kEngine) << "engine started (implicit view" << kImplicitViewId << "ready)";
    return true;
}
