#include "plugins/MouseCursorPlugin.h"

#include "FlutterViewManager.h"
#include "QtWindow.h"
#include "log/log.h"

#include <QCursor>
#include <QHash>

#include <cmath>

using namespace QFlutterLog;

namespace {

// Maps SystemMouseCursors kinds (flutter/lib/src/services/mouse_cursor.dart) to
// Qt cursor shapes. Kinds without a dedicated Qt shape fall back to the closest
// equivalent, mirroring the engine's Windows embedder.
Qt::CursorShape cursorShapeForKind(const QString& kind) {
    static const QHash<QString, Qt::CursorShape> kShapes = {
        {QStringLiteral("none"), Qt::BlankCursor},
        {QStringLiteral("basic"), Qt::ArrowCursor},
        {QStringLiteral("click"), Qt::PointingHandCursor},
        {QStringLiteral("forbidden"), Qt::ForbiddenCursor},
        {QStringLiteral("wait"), Qt::WaitCursor},
        {QStringLiteral("progress"), Qt::BusyCursor},
        {QStringLiteral("help"), Qt::WhatsThisCursor},
        {QStringLiteral("text"), Qt::IBeamCursor},
        {QStringLiteral("verticalText"), Qt::IBeamCursor},
        {QStringLiteral("cell"), Qt::CrossCursor},
        {QStringLiteral("precise"), Qt::CrossCursor},
        {QStringLiteral("move"), Qt::SizeAllCursor},
        {QStringLiteral("grab"), Qt::OpenHandCursor},
        {QStringLiteral("grabbing"), Qt::ClosedHandCursor},
        {QStringLiteral("noDrop"), Qt::ForbiddenCursor},
        {QStringLiteral("alias"), Qt::DragLinkCursor},
        {QStringLiteral("copy"), Qt::DragCopyCursor},
        {QStringLiteral("allScroll"), Qt::SizeAllCursor},
        {QStringLiteral("resizeLeftRight"), Qt::SizeHorCursor},
        {QStringLiteral("resizeUpDown"), Qt::SizeVerCursor},
        {QStringLiteral("resizeUpLeftDownRight"), Qt::SizeFDiagCursor},
        {QStringLiteral("resizeUpRightDownLeft"), Qt::SizeBDiagCursor},
        {QStringLiteral("resizeUp"), Qt::SizeVerCursor},
        {QStringLiteral("resizeDown"), Qt::SizeVerCursor},
        {QStringLiteral("resizeLeft"), Qt::SizeHorCursor},
        {QStringLiteral("resizeRight"), Qt::SizeHorCursor},
        {QStringLiteral("resizeUpLeft"), Qt::SizeFDiagCursor},
        {QStringLiteral("resizeUpRight"), Qt::SizeBDiagCursor},
        {QStringLiteral("resizeDownLeft"), Qt::SizeBDiagCursor},
        {QStringLiteral("resizeDownRight"), Qt::SizeFDiagCursor},
        {QStringLiteral("resizeColumn"), Qt::SplitHCursor},
        {QStringLiteral("resizeRow"), Qt::SplitVCursor},
        // contextMenu / disappearing / zoomIn / zoomOut have no Qt equivalent;
        // they fall back to the arrow, matching the engine's Windows embedder
        // which also maps unknown kinds to IDC_ARROW.
    };
    const auto it = kShapes.constFind(kind);
    if (it != kShapes.constEnd()) return it.value();
    logD(kPlatform) << "no Qt cursor shape for kind" << kind << "- using arrow";
    return Qt::ArrowCursor;
}

// View ids are small non-negative integers used as pointer device ids by this
// host (see FlutterViewManager::sendPointer). Reject garbage before
// converting so a bad value cannot overflow FlutterViewId or alias a window.
bool deviceIdFromCall(const FlutterMethodCall& call, FlutterViewId* viewId) {
    constexpr double kMaxDeviceId = 1.0e9;
    const double device = call.number(QStringLiteral("device"), NAN);
    if (!std::isfinite(device) || device < 0.0 || device > kMaxDeviceId ||
        device != std::floor(device)) {
        return false;
    }
    *viewId = static_cast<FlutterViewId>(device);
    return true;
}

}  // namespace

QString MouseCursorPlugin::channel() const {
    return QStringLiteral("flutter/mousecursor");
}

bool MouseCursorPlugin::initialize(const PluginContext& context) {
    if (!context.views) {
        logE(kPlatform) << "mouse cursor plugin requires the view manager";
        return false;
    }
    m_views = context.views;
    return true;
}

void MouseCursorPlugin::shutdown() {
    m_views = nullptr;
}

QByteArray MouseCursorPlugin::handleMethodCall(const FlutterMethodCall& call) {
    const QString& method = call.method();
    if (method == QLatin1String("activateSystemCursor")) {
        return handleActivateSystemCursor(call);
    }
    logW(kPlatform) << "unknown method" << method << "on" << channel();
    return FlutterMethodCodec::encodeError(
        QStringLiteral("NO_SUCH_METHOD"),
        QStringLiteral("No implementation for method '%1'.").arg(method));
}

QByteArray MouseCursorPlugin::handleActivateSystemCursor(const FlutterMethodCall& call) {
    FlutterViewId viewId = kImplicitViewId;
    const QString kind = call.string(QStringLiteral("kind"), QString());
    if (!deviceIdFromCall(call, &viewId) || kind.isEmpty()) {
        logW(kPlatform) << "activateSystemCursor: invalid device/kind"
                        << call.number(QStringLiteral("device"), NAN) << kind;
        return FlutterMethodCodec::encodeError(
            QStringLiteral("INVALID_ARGS"),
            QStringLiteral("activateSystemCursor requires a non-negative integer device "
                           "and a non-empty kind string."));
    }
    // This host sets FlutterPointerEvent.device to the view id, so the cursor
    // device maps straight onto the view's window. Each window keeps its own
    // cursor, which keeps hover state independent across views.
    QtWindow* win = m_views ? m_views->windowForView(viewId) : nullptr;
    if (!win) {
        // The view may already be tearing down; there is nothing to update.
        logD(kPlatform) << "activateSystemCursor: no window for device" << viewId;
        return FlutterMethodCodec::encodeSuccessVoid();
    }
    const Qt::CursorShape shape = cursorShapeForKind(kind);
    win->setCursor(QCursor(shape));
    logD(kPlatform) << "cursor" << kind << "on view" << viewId;
    return FlutterMethodCodec::encodeSuccessVoid();
}
