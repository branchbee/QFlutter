#pragma once

#include "plugins/FlutterPlugin.h"

class FlutterViewManager;

/// Host side of the "flutter/mousecursor" MethodChannel (StandardMethodCodec).
///
/// The framework sends activateSystemCursor {device, kind} whenever the active
/// cursor of a pointer device changes (hovering a button requests "click",
/// leaving it restores "basic"). This host reports FlutterPointerEvent.device
/// as the view id, so the device resolves directly to a QtWindow whose cursor
/// is set with QWindow::setCursor.
class MouseCursorPlugin final : public FlutterPlugin {
public:
    MouseCursorPlugin() = default;
    ~MouseCursorPlugin() override = default;

    QString channel() const override;
    bool initialize(const PluginContext& context) override;
    QByteArray handleMethodCall(const FlutterMethodCall& call) override;
    void shutdown() override;

private:
    QByteArray handleActivateSystemCursor(const FlutterMethodCall& call);

    FlutterViewManager* m_views = nullptr;
};
