#include "plugins/WindowPlugin.h"

#include "FlutterEngineManager.h"
#include "FlutterViewManager.h"
#include "QtWindow.h"
#include "QtWindowManager.h"
#include "log/log.h"
#include "plugins/StandardMessageCodec.h"

#include <QFileInfo>
#include <QGuiApplication>
#include <QIcon>
#include <QScreen>
#include <QTimer>
#include <QWindow>
#include <QtMath>

#include <algorithm>
#include <cmath>
#include <cstdint>

#ifdef Q_OS_WIN
#include <qt_windows.h>
#endif

using namespace QFlutterLog;

namespace {

constexpr int kDefaultWindowWidth = 900;
constexpr int kDefaultWindowHeight = 600;
constexpr const char* kChannel = "qflutter/window";
constexpr const char* kEventWindowState = "onWindowState";

FlutterViewId viewIdArg(const FlutterMethodCall& call) {
    const double id =
        call.number(QStringLiteral("viewId"), static_cast<double>(kImplicitViewId));
    if (!std::isfinite(id)) return kImplicitViewId;
    return static_cast<FlutterViewId>(std::llround(id));
}

FlutterValue makeMap(std::initializer_list<std::pair<const char*, FlutterValue>> items) {
    QVector<QPair<FlutterValue, FlutterValue>> entries;
    entries.reserve(static_cast<int>(items.size()));
    for (const auto& item : items) {
        entries.append({FlutterValue::string(QString::fromLatin1(item.first)), item.second});
    }
    return FlutterValue::map(std::move(entries));
}

QByteArray encodeMethodCall(const QString& method, const FlutterValue& args) {
    StandardMessageCodec::Writer writer;
    writer.writeValue(FlutterValue::string(method));
    writer.writeValue(args);
    return writer.takeData();
}

QByteArray noSuchWindow() {
    return FlutterMethodCodec::encodeError(
        QStringLiteral("NO_SUCH_WINDOW"),
        QStringLiteral("The requested window does not exist."));
}

Qt::Edges edgesFromString(const QString& edge) {
    if (edge == QLatin1String("left")) return Qt::LeftEdge;
    if (edge == QLatin1String("right")) return Qt::RightEdge;
    if (edge == QLatin1String("top")) return Qt::TopEdge;
    if (edge == QLatin1String("bottom")) return Qt::BottomEdge;
    if (edge == QLatin1String("topLeft")) return Qt::TopEdge | Qt::LeftEdge;
    if (edge == QLatin1String("topRight")) return Qt::TopEdge | Qt::RightEdge;
    if (edge == QLatin1String("bottomLeft")) return Qt::BottomEdge | Qt::LeftEdge;
    if (edge == QLatin1String("bottomRight")) return Qt::BottomEdge | Qt::RightEdge;
    return Qt::Edges();
}

bool windowAlwaysOnTop(const QtWindow* win) {
#ifdef Q_OS_WIN
    if (HWND hwnd = reinterpret_cast<HWND>(win->winId())) {
        return (::GetWindowLongPtrW(hwnd, GWL_EXSTYLE) & WS_EX_TOPMOST) != 0;
    }
#endif
    return (win->flags() & Qt::WindowStaysOnTopHint) != 0;
}

void setWindowAlwaysOnTop(QtWindow* win, bool enabled) {
#ifdef Q_OS_WIN
    if (HWND hwnd = reinterpret_cast<HWND>(win->winId())) {
        ::SetWindowPos(hwnd, enabled ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0, 0,
                       SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        return;
    }
#endif
    win->setFlag(Qt::WindowStaysOnTopHint, enabled);
}

// Toggles the native resize affordances (thick border + maximize/minimize
// caption buttons). On Windows this edits the HWND style directly so the frame
// and caption react immediately; elsewhere it falls back to clamping the
// maximum size (0 clears it) so the window cannot be dragged-resized.
void setWindowResizable(QtWindow* win, QtWindowManager* windows, bool enabled) {
#ifdef Q_OS_WIN
    if (HWND hwnd = reinterpret_cast<HWND>(win->winId())) {
        const LONG_PTR clear = WS_THICKFRAME | WS_MAXIMIZEBOX | WS_MINIMIZEBOX;
        LONG_PTR style = ::GetWindowLongPtrW(hwnd, GWL_STYLE);
        style = enabled ? (style | clear) : (style & ~clear);
        ::SetWindowLongPtrW(hwnd, GWL_STYLE, style);
        ::SetWindowPos(hwnd, nullptr, 0, 0, 0, 0,
                       SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE |
                           SWP_FRAMECHANGED);
        return;
    }
#endif
    if (windows) {
        if (enabled) {
            windows->setMaximumSize(win, 0, 0);
        } else {
            windows->setMaximumSize(win, win->width(), win->height());
        }
    }
}

// Flashes the window's taskbar button / title bar to draw attention without
// stealing focus. |count| flashes (0 keeps flashing until the window is set
// foreground). No portable Qt equivalent exists, so non-Windows hosts no-op.
bool requestWindowAttention(QtWindow* win, uint32_t count) {
#ifdef Q_OS_WIN
    if (HWND hwnd = reinterpret_cast<HWND>(win->winId())) {
        FLASHWINFO info{};
        info.cbSize = sizeof(info);
        info.hwnd = hwnd;
        info.dwFlags = FLASHW_ALL | FLASHW_TIMERNOFG;
        info.uCount = count;
        info.dwTimeout = 0;
        return ::FlashWindowEx(&info) != FALSE;
    }
#else
    Q_UNUSED(win);
    Q_UNUSED(count);
#endif
    return false;
}

}  // namespace

WindowPlugin::~WindowPlugin() {
    shutdown();
}

QString WindowPlugin::channel() const {
    return QStringLiteral("qflutter/window");
}

bool WindowPlugin::initialize(const PluginContext& context) {
    if (!context.views || !context.windows || !context.engine) {
        logE(kPlatform) << "window plugin requires engine, view and window managers";
        return false;
    }
    m_engine = context.engine;
    m_views = context.views;
    m_windows = context.windows;
    connect(m_windows, &QtWindowManager::windowCreated, this,
            [this](QtWindow* window) { attachWindow(window); });
    for (QtWindow* window : m_windows->windows()) attachWindow(window);
    return true;
}

void WindowPlugin::shutdown() {
    m_engineActive = false;
    if (m_windows) disconnect(m_windows, nullptr, this, nullptr);
    for (QtWindow* window : m_attached) {
        if (window) disconnect(window, nullptr, this, nullptr);
    }
    m_attached.clear();
    m_dirty.clear();
    m_engine = nullptr;
    m_views = nullptr;
    m_windows = nullptr;
}

void WindowPlugin::attachWindow(QtWindow* window) {
    if (!window || m_attached.contains(window)) return;
    m_attached.insert(window);
    connect(window, &QWindow::windowStateChanged, this, [this, window] { markDirty(window); });
    connect(window, &QWindow::activeChanged, this, [this, window] { markDirty(window); });
    connect(window, &QWindow::visibleChanged, this, [this, window] { markDirty(window); });
    connect(window, &QWindow::xChanged, this, [this, window] { markDirty(window); });
    connect(window, &QWindow::yChanged, this, [this, window] { markDirty(window); });
    connect(window, &QWindow::widthChanged, this, [this, window] { markDirty(window); });
    connect(window, &QWindow::heightChanged, this, [this, window] { markDirty(window); });
    connect(window, &QObject::destroyed, this, [this, window] {
        m_attached.remove(window);
        m_dirty.remove(window);
    });
}

void WindowPlugin::markDirty(QtWindow* window) {
    if (!window) return;
    m_dirty.insert(window);
    if (m_flushScheduled) return;
    m_flushScheduled = true;
    QTimer::singleShot(0, this, [this] { flushDirty(); });
}

void WindowPlugin::flushDirty() {
    m_flushScheduled = false;
    if (!m_engineActive) return;
    const QSet<QtWindow*> dirty = m_dirty;
    m_dirty.clear();
    for (QtWindow* window : dirty) {
        if (m_attached.contains(window)) pushWindowState(window);
    }
}

void WindowPlugin::pushWindowState(QtWindow* window) {
    if (!m_engine || !m_engine->isRunning() || !window) return;
    m_engine->sendPlatformMessage(kChannel,
                                  encodeMethodCall(QLatin1String(kEventWindowState),
                                                   windowStateValue(window)));
}

void WindowPlugin::onEngineStarted() {
    m_engineActive = true;
    for (QtWindow* window : m_attached) pushWindowState(window);
}

void WindowPlugin::onEngineStopping() {
    m_engineActive = false;
}

FlutterValue WindowPlugin::windowStateValue(QtWindow* win) const {
    const Qt::WindowStates state = win->windowState();
    return makeMap({
        {"viewId", FlutterValue::integer(win->viewId())},
        {"maximized", FlutterValue::boolean((state & Qt::WindowMaximized) != 0)},
        {"minimized", FlutterValue::boolean((state & Qt::WindowMinimized) != 0)},
        {"fullScreen", FlutterValue::boolean((state & Qt::WindowFullScreen) != 0)},
        {"active", FlutterValue::boolean(win->isActive())},
        {"visible", FlutterValue::boolean(win->isVisible())},
        {"frameless", FlutterValue::boolean((win->flags() & Qt::FramelessWindowHint) != 0)},
        {"alwaysOnTop", FlutterValue::boolean(windowAlwaysOnTop(win))},
        {"opacity", FlutterValue::float64(win->opacity())},
        {"x", FlutterValue::integer(win->x())},
        {"y", FlutterValue::integer(win->y())},
        {"width", FlutterValue::integer(win->width())},
        {"height", FlutterValue::integer(win->height())},
    });
}

QtWindow* WindowPlugin::windowForCall(const FlutterMethodCall& call) {
    return m_views ? m_views->windowForView(viewIdArg(call)) : nullptr;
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

    if (method == QLatin1String("setAlwaysOnTop")) return handleSetAlwaysOnTop(call);
    if (method == QLatin1String("setOpacity")) return handleSetOpacity(call);
    if (method == QLatin1String("setFrameless")) return handleSetFrameless(call);
    if (method == QLatin1String("setFullScreen")) return handleSetFullScreen(call);
    if (method == QLatin1String("setTitle")) return handleSetTitle(call);
    if (method == QLatin1String("getTitle")) return handleGetTitle(call);
    if (method == QLatin1String("setMaxSize")) return handleSetMaxSize(call);
    if (method == QLatin1String("setResizable")) return handleSetResizable(call);
    if (method == QLatin1String("setIcon")) return handleSetIcon(call);
    if (method == QLatin1String("requestAttention")) return handleRequestAttention(call);
    if (method == QLatin1String("minimize")) return handleMinimize(call);
    if (method == QLatin1String("maximize")) return handleMaximize(call);
    if (method == QLatin1String("restore")) return handleRestore(call);
    if (method == QLatin1String("toggleMaximize")) return handleToggleMaximize(call);
    if (method == QLatin1String("getWindowState")) return handleGetWindowState(call);
    if (method == QLatin1String("getPosition")) return handleGetPosition(call);
    if (method == QLatin1String("setPosition")) return handleSetPosition(call);
    if (method == QLatin1String("getBounds")) return handleGetBounds(call);
    if (method == QLatin1String("setBounds")) return handleSetBounds(call);
    if (method == QLatin1String("getScreens")) return handleGetScreens(call);
    if (method == QLatin1String("startSystemMove")) return handleStartSystemMove(call);
    if (method == QLatin1String("startSystemResize")) return handleStartSystemResize(call);

    logW(kPlatform) << "unknown method" << method << "on" << channel();
    return FlutterMethodCodec::encodeError(
        QStringLiteral("NO_SUCH_METHOD"),
        QStringLiteral("No implementation for method '%1'.").arg(method));
}

QByteArray WindowPlugin::handleGetSize(const FlutterMethodCall& call) {
    QtWindow* win = windowForCall(call);
    if (!win) return noSuchWindow();
    return FlutterMethodCodec::encodeSuccessSize(win->width(), win->height());
}

QByteArray WindowPlugin::handleSetSize(const FlutterMethodCall& call) {
    QtWindow* win = windowForCall(call);
    if (!win) return noSuchWindow();
    const double width = call.number(QStringLiteral("width"), NAN);
    const double height = call.number(QStringLiteral("height"), NAN);
    if (!std::isfinite(width) || !std::isfinite(height) || width <= 0.0 ||
        height <= 0.0 || width > kMaxWindowDimension || height > kMaxWindowDimension) {
        return FlutterMethodCodec::encodeError(
            QStringLiteral("INVALID_ARGS"),
            QStringLiteral("Window size must be positive and finite."));
    }
    if (m_windows) {
        m_windows->resizeWindow(win, static_cast<int>(qRound(width)),
                                static_cast<int>(qRound(height)));
    }
    return FlutterMethodCodec::encodeSuccessSize(win->width(), win->height());
}

QByteArray WindowPlugin::handleSetMinSize(const FlutterMethodCall& call) {
    QtWindow* win = windowForCall(call);
    if (!win) return noSuchWindow();
    const double width = call.number(QStringLiteral("width"), NAN);
    const double height = call.number(QStringLiteral("height"), NAN);
    if (!std::isfinite(width) || !std::isfinite(height) || width < 0.0 ||
        height < 0.0 || width > kMaxWindowDimension || height > kMaxWindowDimension) {
        return FlutterMethodCodec::encodeError(
            QStringLiteral("INVALID_ARGS"),
            QStringLiteral("Minimum size must be non-negative and finite."));
    }
    if (m_windows) {
        m_windows->setMinimumSize(win, static_cast<int>(qRound(width)),
                                  static_cast<int>(qRound(height)));
    }
    return FlutterMethodCodec::encodeSuccessVoid();
}

QByteArray WindowPlugin::handleCenter(const FlutterMethodCall& call) {
    QtWindow* win = windowForCall(call);
    if (!win) return noSuchWindow();
    if (!m_windows || !m_windows->centerWindow(win)) {
        return FlutterMethodCodec::encodeError(
            QStringLiteral("NO_SCREEN"), QStringLiteral("No screen is available."));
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
    const bool frameless = call.boolean(QStringLiteral("frameless"), false);
    const bool alwaysOnTop = call.boolean(QStringLiteral("alwaysOnTop"), false);
    const double opacity = call.number(QStringLiteral("opacity"), 1.0);
    if (!std::isfinite(width) || !std::isfinite(height)) {
        return FlutterMethodCodec::encodeError(
            QStringLiteral("INVALID_ARGS"),
            QStringLiteral("Window size must be positive and finite."));
    }
    if (!m_views) {
        return FlutterMethodCodec::encodeError(
            QStringLiteral("NO_ENGINE"), QStringLiteral("Flutter engine is not running."));
    }
    QString errorCode;
    QString errorMessage;
    const FlutterViewId viewId =
        m_views->createView(static_cast<int>(qRound(width)),
                            static_cast<int>(qRound(height)), title,
                            &errorCode, &errorMessage, frameless);
    if (viewId < 0) {
        logW(kPlatform) << "createWindow failed:" << errorCode << errorMessage;
        return FlutterMethodCodec::encodeError(errorCode, errorMessage);
    }
    if (QtWindow* win = m_views->windowForView(viewId)) {
        if (alwaysOnTop) setWindowAlwaysOnTop(win, true);
        if (std::isfinite(opacity)) win->setOpacity(qBound(0.0, opacity, 1.0));
    }
    return FlutterMethodCodec::encodeSuccessNumber(static_cast<double>(viewId));
}

QByteArray WindowPlugin::handleCloseWindow(const FlutterMethodCall& call) {
    if (!call.hasNumber(QStringLiteral("viewId"))) {
        return FlutterMethodCodec::encodeError(
            QStringLiteral("INVALID_ARGS"),
            QStringLiteral("closeWindow requires a numeric viewId."));
    }
    const FlutterViewId viewId = viewIdArg(call);
    if (viewId == kImplicitViewId) {
        return FlutterMethodCodec::encodeError(
            QStringLiteral("CANNOT_CLOSE_IMPLICIT"),
            QStringLiteral("The implicit view cannot be closed."));
    }
    if (!m_views || !m_views->windowForView(viewId)) return noSuchWindow();
    m_views->requestRemoveView(viewId);
    return FlutterMethodCodec::encodeSuccessVoid();
}

QByteArray WindowPlugin::handleSetAlwaysOnTop(const FlutterMethodCall& call) {
    QtWindow* win = windowForCall(call);
    if (!win) return noSuchWindow();
    setWindowAlwaysOnTop(win, call.boolean(QStringLiteral("enabled"), true));
    markDirty(win);
    return FlutterMethodCodec::encodeSuccessVoid();
}

QByteArray WindowPlugin::handleSetOpacity(const FlutterMethodCall& call) {
    QtWindow* win = windowForCall(call);
    if (!win) return noSuchWindow();
    const double opacity = call.number(QStringLiteral("opacity"), 1.0);
    if (!std::isfinite(opacity)) {
        return FlutterMethodCodec::encodeError(
            QStringLiteral("INVALID_ARGS"), QStringLiteral("Opacity must be finite."));
    }
    win->setOpacity(qBound(0.0, opacity, 1.0));
    markDirty(win);
    return FlutterMethodCodec::encodeSuccessVoid();
}

QByteArray WindowPlugin::handleSetFrameless(const FlutterMethodCall& call) {
    QtWindow* win = windowForCall(call);
    if (!win) return noSuchWindow();
    const bool enabled = call.boolean(QStringLiteral("enabled"), true);
    Qt::WindowFlags flags = win->flags();
    if (enabled) {
        flags |= Qt::FramelessWindowHint;
    } else {
        flags &= ~Qt::FramelessWindowHint;
    }
    win->setFlags(flags);
    markDirty(win);
    return FlutterMethodCodec::encodeSuccessVoid();
}

QByteArray WindowPlugin::handleSetFullScreen(const FlutterMethodCall& call) {
    QtWindow* win = windowForCall(call);
    if (!win) return noSuchWindow();
    const bool enabled = call.boolean(QStringLiteral("enabled"), true);
    win->setWindowState(enabled ? Qt::WindowFullScreen : Qt::WindowNoState);
    markDirty(win);
    return FlutterMethodCodec::encodeSuccessVoid();
}

QByteArray WindowPlugin::handleSetTitle(const FlutterMethodCall& call) {
    QtWindow* win = windowForCall(call);
    if (!win) return noSuchWindow();
    win->setTitle(call.string(QStringLiteral("title"), QString()));
    return FlutterMethodCodec::encodeSuccessVoid();
}

QByteArray WindowPlugin::handleGetTitle(const FlutterMethodCall& call) {
    QtWindow* win = windowForCall(call);
    if (!win) return noSuchWindow();
    return FlutterMethodCodec::encodeSuccess(FlutterValue::string(win->title()));
}

QByteArray WindowPlugin::handleSetMaxSize(const FlutterMethodCall& call) {
    QtWindow* win = windowForCall(call);
    if (!win) return noSuchWindow();
    const double width = call.number(QStringLiteral("width"), 0.0);
    const double height = call.number(QStringLiteral("height"), 0.0);
    if (!std::isfinite(width) || !std::isfinite(height) || width < 0.0 ||
        height < 0.0 || width > kMaxWindowDimension || height > kMaxWindowDimension) {
        return FlutterMethodCodec::encodeError(
            QStringLiteral("INVALID_ARGS"),
            QStringLiteral("Maximum size must be non-negative and finite (0 clears)."));
    }
    if (m_windows) {
        m_windows->setMaximumSize(win, static_cast<int>(qRound(width)),
                                  static_cast<int>(qRound(height)));
    }
    return FlutterMethodCodec::encodeSuccessVoid();
}

QByteArray WindowPlugin::handleSetResizable(const FlutterMethodCall& call) {
    QtWindow* win = windowForCall(call);
    if (!win) return noSuchWindow();
    setWindowResizable(win, m_windows, call.boolean(QStringLiteral("enabled"), true));
    return FlutterMethodCodec::encodeSuccessVoid();
}

QByteArray WindowPlugin::handleSetIcon(const FlutterMethodCall& call) {
    QtWindow* win = windowForCall(call);
    if (!win) return noSuchWindow();
    const QString path = call.string(QStringLiteral("path"), QString());
    if (path.isEmpty()) {
        win->setIcon(QIcon());  // Fall back to the default application icon.
        return FlutterMethodCodec::encodeSuccessVoid();
    }
    if (!QFileInfo(path).isFile()) {
        return FlutterMethodCodec::encodeError(
            QStringLiteral("ICON_NOT_FOUND"),
            QStringLiteral("No icon file at '%1'.").arg(path));
    }
    QIcon icon(path);
    if (icon.isNull()) {
        return FlutterMethodCodec::encodeError(
            QStringLiteral("ICON_UNAVAILABLE"),
            QStringLiteral("Could not load an icon from '%1'.").arg(path));
    }
    win->setIcon(icon);
    return FlutterMethodCodec::encodeSuccessVoid();
}

QByteArray WindowPlugin::handleRequestAttention(const FlutterMethodCall& call) {
    QtWindow* win = windowForCall(call);
    if (!win) return noSuchWindow();
    const bool continuous = call.boolean(QStringLiteral("continuous"), false);
    uint32_t count = 3;
    if (!continuous) {
        const double requested = call.number(QStringLiteral("count"), 3.0);
        if (std::isfinite(requested) && requested > 0.0) {
            count = static_cast<uint32_t>(std::min(requested, 100.0));
        }
    }
    if (!requestWindowAttention(win, continuous ? 0u : count)) {
        logD(kPlatform) << "requestAttention unsupported or failed for view" << win->viewId();
    }
    return FlutterMethodCodec::encodeSuccessVoid();
}

QByteArray WindowPlugin::handleMinimize(const FlutterMethodCall& call) {
    QtWindow* win = windowForCall(call);
    if (!win) return noSuchWindow();
    win->setWindowState(Qt::WindowMinimized);
    return FlutterMethodCodec::encodeSuccessVoid();
}

QByteArray WindowPlugin::handleMaximize(const FlutterMethodCall& call) {
    QtWindow* win = windowForCall(call);
    if (!win) return noSuchWindow();
    win->setWindowState(Qt::WindowMaximized);
    return FlutterMethodCodec::encodeSuccessVoid();
}

QByteArray WindowPlugin::handleRestore(const FlutterMethodCall& call) {
    QtWindow* win = windowForCall(call);
    if (!win) return noSuchWindow();
    win->setWindowState(Qt::WindowNoState);
    return FlutterMethodCodec::encodeSuccessVoid();
}

QByteArray WindowPlugin::handleToggleMaximize(const FlutterMethodCall& call) {
    QtWindow* win = windowForCall(call);
    if (!win) return noSuchWindow();
    const bool maximized = (win->windowState() & Qt::WindowMaximized) != 0;
    win->setWindowState(maximized ? Qt::WindowNoState : Qt::WindowMaximized);
    return FlutterMethodCodec::encodeSuccess(windowStateValue(win));
}

QByteArray WindowPlugin::handleGetWindowState(const FlutterMethodCall& call) {
    QtWindow* win = windowForCall(call);
    if (!win) return noSuchWindow();
    return FlutterMethodCodec::encodeSuccess(windowStateValue(win));
}

QByteArray WindowPlugin::handleGetPosition(const FlutterMethodCall& call) {
    QtWindow* win = windowForCall(call);
    if (!win) return noSuchWindow();
    return FlutterMethodCodec::encodeSuccess(makeMap({
        {"x", FlutterValue::integer(win->x())},
        {"y", FlutterValue::integer(win->y())},
    }));
}

QByteArray WindowPlugin::handleSetPosition(const FlutterMethodCall& call) {
    QtWindow* win = windowForCall(call);
    if (!win) return noSuchWindow();
    const double x = call.number(QStringLiteral("x"), NAN);
    const double y = call.number(QStringLiteral("y"), NAN);
    if (!std::isfinite(x) || !std::isfinite(y)) {
        return FlutterMethodCodec::encodeError(
            QStringLiteral("INVALID_ARGS"), QStringLiteral("Position must be finite."));
    }
    win->setPosition(static_cast<int>(qRound(x)), static_cast<int>(qRound(y)));
    markDirty(win);
    return FlutterMethodCodec::encodeSuccessVoid();
}

QByteArray WindowPlugin::handleGetBounds(const FlutterMethodCall& call) {
    QtWindow* win = windowForCall(call);
    if (!win) return noSuchWindow();
    return FlutterMethodCodec::encodeSuccess(makeMap({
        {"x", FlutterValue::integer(win->x())},
        {"y", FlutterValue::integer(win->y())},
        {"width", FlutterValue::integer(win->width())},
        {"height", FlutterValue::integer(win->height())},
    }));
}

QByteArray WindowPlugin::handleSetBounds(const FlutterMethodCall& call) {
    QtWindow* win = windowForCall(call);
    if (!win) return noSuchWindow();
    const double x = call.number(QStringLiteral("x"), NAN);
    const double y = call.number(QStringLiteral("y"), NAN);
    const double width = call.number(QStringLiteral("width"), NAN);
    const double height = call.number(QStringLiteral("height"), NAN);
    if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(width) ||
        !std::isfinite(height) || width <= 0.0 || height <= 0.0 ||
        width > kMaxWindowDimension || height > kMaxWindowDimension) {
        return FlutterMethodCodec::encodeError(
            QStringLiteral("INVALID_ARGS"),
            QStringLiteral("Bounds must be finite with a positive size."));
    }
    win->setPosition(static_cast<int>(qRound(x)), static_cast<int>(qRound(y)));
    if (m_windows) {
        m_windows->resizeWindow(win, static_cast<int>(qRound(width)),
                                static_cast<int>(qRound(height)));
    }
    markDirty(win);
    return FlutterMethodCodec::encodeSuccessVoid();
}

QByteArray WindowPlugin::handleGetScreens(const FlutterMethodCall& call) {
    Q_UNUSED(call);
    const QList<QScreen*> screens = QGuiApplication::screens();
    QScreen* primary = QGuiApplication::primaryScreen();
    QVector<FlutterValue> list;
    list.reserve(screens.size());
    for (QScreen* screen : screens) {
        const QRect geometry = screen->geometry();
        list.append(makeMap({
            {"name", FlutterValue::string(screen->name())},
            {"x", FlutterValue::integer(geometry.x())},
            {"y", FlutterValue::integer(geometry.y())},
            {"width", FlutterValue::integer(geometry.width())},
            {"height", FlutterValue::integer(geometry.height())},
            {"devicePixelRatio", FlutterValue::float64(screen->devicePixelRatio())},
            {"isPrimary", FlutterValue::boolean(screen == primary)},
        }));
    }
    return FlutterMethodCodec::encodeSuccess(FlutterValue::list(std::move(list)));
}

QByteArray WindowPlugin::handleStartSystemMove(const FlutterMethodCall& call) {
    QtWindow* win = windowForCall(call);
    if (!win) return noSuchWindow();
    if (!win->startSystemMove()) {
        return FlutterMethodCodec::encodeError(
            QStringLiteral("MOVE_FAILED"),
            QStringLiteral("The window could not start a system move."));
    }
    return FlutterMethodCodec::encodeSuccessVoid();
}

QByteArray WindowPlugin::handleStartSystemResize(const FlutterMethodCall& call) {
    QtWindow* win = windowForCall(call);
    if (!win) return noSuchWindow();
    const Qt::Edges edges = edgesFromString(call.string(QStringLiteral("edge"), QString()));
    if (edges == Qt::Edges()) {
        return FlutterMethodCodec::encodeError(
            QStringLiteral("INVALID_ARGS"), QStringLiteral("Unknown resize edge."));
    }
    if (!win->startSystemResize(edges)) {
        return FlutterMethodCodec::encodeError(
            QStringLiteral("RESIZE_FAILED"),
            QStringLiteral("The window could not start a system resize."));
    }
    return FlutterMethodCodec::encodeSuccessVoid();
}