#include "QtWindow.h"
#include "FlutterContext.h"

#include <QGuiApplication>
#include <QTimer>
#include <QDebug>
#include <QCommandLineParser>
#include <QDir>
#include <QFileInfo>

namespace {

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

int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    QCoreApplication::setApplicationName("QFlutter");
    QCoreApplication::setApplicationVersion("0.1.0");

    QCommandLineParser parser;
    parser.addHelpOption();
    parser.addOption({"assets", "Flutter assets directory (flutter_assets)", "path"});
    parser.addOption({"icu", "Path to icudtl.dat", "path"});
    parser.process(app);

    const QDir appDir(QCoreApplication::applicationDirPath());
    const QDir cwd = QDir::current();

    QString assets = parser.value("assets");
    if (assets.isEmpty()) {
        assets = firstExistingDir({
            appDir.filePath("flutter_assets"),
            appDir.filePath("../flutter_app/build/flutter_assets"),
            appDir.filePath("../../flutter_app/build/flutter_assets"),
            cwd.filePath("flutter_app/build/flutter_assets"),
            QDir(QFLUTTER_SOURCE_DIR).filePath("flutter_app/build/flutter_assets"),
        });
    } else {
        // Accept either the flutter_assets directory itself or the Flutter app root.
        const QString nested = QDir(assets).filePath("build/flutter_assets");
        if (!QFileInfo(assets).isDir() && QFileInfo(nested).isDir()) assets = nested;
    }

    QString icu = parser.value("icu");
    if (icu.isEmpty()) {
        icu = firstExistingFile({
            appDir.filePath("icudtl.dat"),
            appDir.filePath("data/icudtl.dat"),
            appDir.filePath("../../flutter_embedder_sdk/lib/icudtl.dat"),
            cwd.filePath("flutter_embedder_sdk/lib/icudtl.dat"),
            QDir(QFLUTTER_SOURCE_DIR).filePath("flutter_embedder_sdk/lib/icudtl.dat"),
        });
    }

    if (assets.isEmpty() || !QFileInfo(assets).isDir() || icu.isEmpty() ||
        !QFileInfo(icu).isFile()) {
        qCritical().noquote() << "Usage: QFlutter --assets <flutter_assets> --icu <icudtl.dat>";
        qCritical().noquote() << "  assets (dir):" << assets;
        qCritical().noquote() << "  icu (file):" << icu;
        qCritical().noquote()
            << "Build the Dart bundle first: cd flutter_app && flutter pub get && flutter build bundle";
        return 2;
    }
    qInfo().noquote() << "assets:" << assets;
    qInfo().noquote() << "icu:" << icu;

    QtWindow window;
    window.show();

    auto* context = new FlutterContext(&window, &app);
    bool failed = false;
    auto startEngine = [&] {
        if (failed || context->isRunning() || !window.isExposed()) return;
        if (!context->start(assets, icu)) {
            failed = true;
            qCritical() << "Unable to start Flutter Engine.";
            QCoreApplication::exit(1);
        }
    };
    QObject::connect(&window, &QWindow::visibleChanged, &app, startEngine);
    QObject::connect(&window, &QtWindow::metricsChanged, &app, startEngine);
    QObject::connect(&window, &QtWindow::windowClosing, &app, [context] { context->stop(); });
    window.setVisible(true);

    // Some window systems expose the window after the first event-loop turn.
    QTimer::singleShot(0, &app, startEngine);

    const int rc = app.exec();
    context->stop();
    return rc;
}
