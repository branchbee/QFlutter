#include "QFlutterApplication.h"
#include "QtWindow.h"
#include "log/log.h"

#include <QCommandLineParser>
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <QTimer>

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

}  // namespace

QFlutterApplication::QFlutterApplication(QGuiApplication& qtApp, QObject* parent)
    : QObject(parent),
      m_qtApp(qtApp),
      m_taskRunner(&m_engineManager, this),
      m_viewManager(&m_engineManager, &m_windowManager, this),
      m_platformChannel(&m_engineManager, &m_viewManager, &m_windowManager) {
    QCoreApplication::setApplicationName(QStringLiteral("QFlutter"));
    QCoreApplication::setApplicationVersion(QStringLiteral("0.1.0"));

    m_renderer.setViewManager(&m_viewManager);
    m_baton.renderer = &m_renderer;
    m_baton.taskRunner = &m_taskRunner;
    m_baton.platformChannel = &m_platformChannel;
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
    parser.addOption(
        {QStringLiteral("icu"), QStringLiteral("Path to icudtl.dat"), QStringLiteral("path")});
    parser.process(m_qtApp);

    const QDir appDir(QCoreApplication::applicationDirPath());
    const QDir cwd = QDir::current();

    m_assetsDirectory = parser.value(QStringLiteral("assets"));
    if (m_assetsDirectory.isEmpty()) {
        m_assetsDirectory = firstExistingDir({
            appDir.filePath(QStringLiteral("flutter_assets")),
            appDir.filePath(QStringLiteral("../flutter_app/build/flutter_assets")),
            appDir.filePath(QStringLiteral("../../flutter_app/build/flutter_assets")),
            cwd.filePath(QStringLiteral("flutter_app/build/flutter_assets")),
            QDir(QStringLiteral(QFLUTTER_SOURCE_DIR))
                .filePath(QStringLiteral("flutter_app/build/flutter_assets")),
        });
    } else {
        // Accept either the flutter_assets directory itself or the Flutter app root.
        const QString nested =
            QDir(m_assetsDirectory).filePath(QStringLiteral("build/flutter_assets"));
        if (!QFileInfo(m_assetsDirectory).isDir() && QFileInfo(nested).isDir()) {
            m_assetsDirectory = nested;
        }
    }

    m_icuPath = parser.value(QStringLiteral("icu"));
    if (m_icuPath.isEmpty()) {
        m_icuPath = firstExistingFile({
            appDir.filePath(QStringLiteral("icudtl.dat")),
            appDir.filePath(QStringLiteral("data/icudtl.dat")),
            appDir.filePath(QStringLiteral("../../flutter_embedder_sdk/lib/icudtl.dat")),
            cwd.filePath(QStringLiteral("flutter_embedder_sdk/lib/icudtl.dat")),
            QDir(QStringLiteral(QFLUTTER_SOURCE_DIR))
                .filePath(QStringLiteral("flutter_embedder_sdk/lib/icudtl.dat")),
        });
    }

    if (m_assetsDirectory.isEmpty() || !QFileInfo(m_assetsDirectory).isDir() ||
        m_icuPath.isEmpty() || !QFileInfo(m_icuPath).isFile()) {
        logE(kApp) << "Usage: QFlutter --assets <flutter_assets> --icu <icudtl.dat>";
        logE(kApp) << "  assets (dir):" << m_assetsDirectory;
        logE(kApp) << "  icu (file):" << m_icuPath;
        logE(kApp)
            << "Build the Dart bundle first: cd flutter_app && flutter pub get && flutter build bundle";
        return false;
    }
    return true;
}

bool QFlutterApplication::initialize() {
    if (!resolveConfiguration()) return false;
    logI(kApp) << "assets:" << m_assetsDirectory;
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
    m_taskRunner.clearPendingTasks();
    m_engineManager.stop();
    m_viewManager.clearAll();
    m_renderer.shutdown();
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
    // FlutterEngineInitialize.
    args.vsync_callback = &QFlutterTaskRunner::vsyncCallback;
    // Dart MethodChannel bridge (implements the "qflutter/window" plugin).
    args.platform_message_callback = &FlutterPlatformChannel::messageCallback;
    // Multi-view compositor: the engine renders each view into an offscreen FBO
    // and asks the renderer to present it.
    args.compositor = m_renderer.compositor();
    // Route platform-thread tasks (including platform messages/MethodChannels)
    // through the Qt event loop. Without a platform task runner the engine
    // queues these tasks on its own internal message loop that nothing pumps.
    args.custom_task_runners = m_taskRunner.customTaskRunners();

    if (!m_engineManager.start(m_renderer.rendererConfig(), args, &m_baton)) {
        m_renderer.shutdown();
        return false;
    }

    // The implicit view (id 0) is created by the engine at startup. Mark it
    // usable and push the initial metrics of the main window.
    m_viewManager.onEngineStarted();
    logI(kEngine) << "engine started (implicit view" << kImplicitViewId << "ready)";
    return true;
}
