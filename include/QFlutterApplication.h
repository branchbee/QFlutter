#pragma once

#include <QObject>
#include <QString>

#include "FlutterEngineManager.h"
#include "FlutterPlatformChannel.h"
#include "FlutterRenderer.h"
#include "FlutterTaskRunner.h"
#include "FlutterVsyncScheduler.h"
#include "FlutterViewManager.h"
#include "QtWindowManager.h"
#include "TextureManager.h"
#include "plugins/PluginLoader.h"

class QGuiApplication;
class QtWindow;

/// Application entry point and composition root: parses global configuration
/// (Flutter assets, ICU data), owns the logical modules and drives the
/// lifecycle: create main window -> start engine when exposed -> run event loop
/// -> stop engine and release resources.
class QFlutterApplication final : public QObject {
    Q_OBJECT
public:
    explicit QFlutterApplication(QGuiApplication& qtApp, QObject* parent = nullptr);
    ~QFlutterApplication() override;

    QFlutterApplication(const QFlutterApplication&) = delete;
    QFlutterApplication& operator=(const QFlutterApplication&) = delete;

    /// Parses command line options, resolves the Flutter asset / ICU / AOT
    /// snapshot paths and creates the main window. Returns false when
    /// configuration is invalid.
    bool initialize();
    /// Runs the Qt event loop and stops the engine when it exits.
    int exec();
    /// Stops the engine and releases modules/resources. Idempotent.
    void shutdown();

    /// Dart execution mode selected from --mode / resource auto-detection.
    enum class LaunchMode { Auto, Jit, Aot };

private:
    bool resolveConfiguration();
    void maybeStartEngine();
    bool startEngine();
    void stopModules();
    /// Pushes the display refresh rate of the window's current screen into
    /// the vsync scheduler.
    void updateVsyncRefreshRate();

    QGuiApplication& m_qtApp;
    QString m_assetsDirectory;
    QString m_appSoPath;  // Non-empty only in AOT mode.
    QString m_icuPath;

    // Logical modules (declaration order = construction / destruction order).
    FlutterEngineManager m_engineManager;
    FlutterVsyncScheduler m_vsync;
    QtWindowManager m_windowManager;
    QFlutterTaskRunner m_taskRunner;
    FlutterRenderer m_renderer;
    TextureManager m_textures;
    FlutterViewManager m_viewManager;
    PluginLoader m_pluginLoader;
    FlutterPlatformChannel m_platformChannel;
    FlutterEngineBaton m_baton;

    QtWindow* m_mainWindow = nullptr;
    qreal m_lastRefreshRate = 0.0;
    bool m_failed = false;
    bool m_stopping = false;
    bool m_stopped = false;
};
