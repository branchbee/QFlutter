#include "plugins/WindowPlugin.h"

#include "FlutterViewManager.h"
#include "QtWindow.h"
#include "QtWindowManager.h"
#include "log/log.h"

#include <QtMath>

#include <cmath>

using namespace QFlutterLog;

namespace {

constexpr int kDefaultWindowWidth = 900;
constexpr int kDefaultWindowHeight = 600;

FlutterViewId viewIdArg(const FlutterMethodCall& call) {
    const double id =
        call.number(QStringLiteral("viewId"), static_cast<double>(kImplicitViewId));
    if (!std::isfinite(id)) return kImplicitViewId;
    return static_cast<FlutterViewId>(std::llround(id));
}

}  // namespace

QString WindowPlugin::channel() const {
    return QStringLiteral("qflutter/window");
}

bool WindowPlugin::initialize(const PluginContext& context) {
    if (!context.views || !context.windows) {
        logE(kPlatform) << "window plugin requires view and window managers";
        return false;
    }
    m_views = context.views;
    m_windows = context.windows;
    return true;
}

void WindowPlugin::shutdown() {
    m_views = nullptr;
    m_windows = nullptr;
}

QByteArray WindowPlugin::handleMethodCall(const FlutterMethodCall& call) {
    const QString& method = call.method();
    logD(kPlatform) << "method call" << channel() << method << "viewId" << viewIdArg(call);

    if (method == QLatin1String("getSize")) return handleGetSize(call);
    if (method == QLatin1String("setSize")) return handleSetSize(call);
    if (method == QLatin1String("setMinSize")) return handleSetMinSize(call);
    if (method == QLatin1String("center")) return handleCenter(call);
    if (method == QLatin1String("createWindow")) return handleCreateWindow(call);
    if (method == QLatin1String("closeWindow")) return handleCloseWindow(call);

    logW(kPlatform) << "unknown method" << method << "on" << channel();
    return FlutterMethodCodec::encodeError(
        QStringLiteral("NO_SUCH_METHOD"),
        QStringLiteral("No implementation for method '%1'.").arg(method));
}

QByteArray WindowPlugin::handleGetSize(const FlutterMethodCall& call) {
    const FlutterViewId viewId = viewIdArg(call);
    QtWindow* win = m_views ? m_views->windowForView(viewId) : nullptr;
    if (!win) {
        logW(kPlatform) << "getSize: no window for view" << viewId;
        return FlutterMethodCodec::encodeError(
            QStringLiteral("NO_SUCH_WINDOW"),
            QStringLiteral("The requested window does not exist."));
    }
    return FlutterMethodCodec::encodeSuccessSize(win->width(), win->height());
}

QByteArray WindowPlugin::handleSetSize(const FlutterMethodCall& call) {
    const FlutterViewId viewId = viewIdArg(call);
    QtWindow* win = m_views ? m_views->windowForView(viewId) : nullptr;
    if (!win) {
        logW(kPlatform) << "setSize: no window for view" << viewId;
        return FlutterMethodCodec::encodeError(
            QStringLiteral("NO_SUCH_WINDOW"),
            QStringLiteral("The requested window does not exist."));
    }
    const double width = call.number(QStringLiteral("width"), NAN);
    const double height = call.number(QStringLiteral("height"), NAN);
    if (!std::isfinite(width) || !std::isfinite(height) || width <= 0.0 ||
        height <= 0.0 || width > kMaxWindowDimension || height > kMaxWindowDimension) {
        logW(kPlatform) << "setSize: invalid size" << width << "x" << height;
        return FlutterMethodCodec::encodeError(
            QStringLiteral("INVALID_ARGS"),
            QStringLiteral("Window size must be positive and finite."));
    }
    logD(kPlatform) << "resizing view" << viewId << "to" << width << "x" << height;
    if (m_windows) {
        m_windows->resizeWindow(win, static_cast<int>(qRound(width)),
                                static_cast<int>(qRound(height)));
    }
    return FlutterMethodCodec::encodeSuccessSize(win->width(), win->height());
}

QByteArray WindowPlugin::handleSetMinSize(const FlutterMethodCall& call) {
    const FlutterViewId viewId = viewIdArg(call);
    QtWindow* win = m_views ? m_views->windowForView(viewId) : nullptr;
    if (!win) {
        logW(kPlatform) << "setMinSize: no window for view" << viewId;
        return FlutterMethodCodec::encodeError(
            QStringLiteral("NO_SUCH_WINDOW"),
            QStringLiteral("The requested window does not exist."));
    }
    const double width = call.number(QStringLiteral("width"), NAN);
    const double height = call.number(QStringLiteral("height"), NAN);
    if (!std::isfinite(width) || !std::isfinite(height) || width < 0.0 ||
        height < 0.0 || width > kMaxWindowDimension || height > kMaxWindowDimension) {
        logW(kPlatform) << "setMinSize: invalid size" << width << "x" << height;
        return FlutterMethodCodec::encodeError(
            QStringLiteral("INVALID_ARGS"),
            QStringLiteral("Minimum size must be non-negative and finite."));
    }
    logD(kPlatform) << "setting minimum size of view" << viewId << "to" << width << "x"
                    << height;
    if (m_windows) {
        m_windows->setMinimumSize(win, static_cast<int>(qRound(width)),
                                  static_cast<int>(qRound(height)));
    }
    return FlutterMethodCodec::encodeSuccessVoid();
}

QByteArray WindowPlugin::handleCenter(const FlutterMethodCall& call) {
    const FlutterViewId viewId = viewIdArg(call);
    QtWindow* win = m_views ? m_views->windowForView(viewId) : nullptr;
    if (!win) {
        logW(kPlatform) << "center: no window for view" << viewId;
        return FlutterMethodCodec::encodeError(
            QStringLiteral("NO_SUCH_WINDOW"),
            QStringLiteral("The requested window does not exist."));
    }
    logD(kPlatform) << "centering view" << viewId;
    if (!m_windows || !m_windows->centerWindow(win)) {
        logW(kPlatform) << "center: no screen available";
        return FlutterMethodCodec::encodeError(
            QStringLiteral("NO_SCREEN"),
            QStringLiteral("No screen is available."));
    }
    return FlutterMethodCodec::encodeSuccessVoid();
}

QByteArray WindowPlugin::handleCreateWindow(const FlutterMethodCall& call) {
    const double width =
        call.number(QStringLiteral("width"), static_cast<double>(kDefaultWindowWidth));
    const double height =
        call.number(QStringLiteral("height"), static_cast<double>(kDefaultWindowHeight));
    const QString title =
        call.string(QStringLiteral("title"), QStringLiteral("QFlutter Window"));
    if (!std::isfinite(width) || !std::isfinite(height)) {
        logW(kPlatform) << "createWindow: invalid size" << width << "x" << height;
        return FlutterMethodCodec::encodeError(
            QStringLiteral("INVALID_ARGS"),
            QStringLiteral("Window size must be positive and finite."));
    }
    if (!m_views) {
        return FlutterMethodCodec::encodeError(
            QStringLiteral("NO_ENGINE"),
            QStringLiteral("Flutter engine is not running."));
    }
    QString errorCode;
    QString errorMessage;
    const FlutterViewId viewId =
        m_views->createView(static_cast<int>(qRound(width)),
                            static_cast<int>(qRound(height)), title,
                            &errorCode, &errorMessage);
    if (viewId < 0) {
        logW(kPlatform) << "createWindow failed:" << errorCode << errorMessage;
        return FlutterMethodCodec::encodeError(errorCode, errorMessage);
    }
    return FlutterMethodCodec::encodeSuccessNumber(static_cast<double>(viewId));
}

QByteArray WindowPlugin::handleCloseWindow(const FlutterMethodCall& call) {
    if (!call.hasNumber(QStringLiteral("viewId"))) {
        logW(kPlatform) << "closeWindow: missing numeric viewId";
        return FlutterMethodCodec::encodeError(
            QStringLiteral("INVALID_ARGS"),
            QStringLiteral("closeWindow requires a numeric viewId."));
    }
    const FlutterViewId viewId = viewIdArg(call);
    if (viewId == kImplicitViewId) {
        logW(kPlatform) << "closeWindow: refusing to close implicit view";
        return FlutterMethodCodec::encodeError(
            QStringLiteral("CANNOT_CLOSE_IMPLICIT"),
            QStringLiteral("The implicit view cannot be closed."));
    }
    if (!m_views || !m_views->windowForView(viewId)) {
        logW(kPlatform) << "closeWindow: no window for view" << viewId;
        return FlutterMethodCodec::encodeError(
            QStringLiteral("NO_SUCH_WINDOW"),
            QStringLiteral("The requested window does not exist."));
    }
    m_views->requestRemoveView(viewId);
    return FlutterMethodCodec::encodeSuccessVoid();
}
