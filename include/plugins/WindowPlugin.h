#pragma once

#include "plugins/FlutterPlugin.h"

class FlutterViewManager;
class QtWindowManager;

/// Host side of the "qflutter/window" MethodChannel.
///
/// Methods: getSize, setSize, setMinSize, center (target a view's window via
/// the optional viewId argument) plus createWindow / closeWindow for secondary
/// windows. All sizes are logical pixels.
class WindowPlugin final : public FlutterPlugin {
public:
    WindowPlugin() = default;
    ~WindowPlugin() override = default;

    QString channel() const override;
    bool initialize(const PluginContext& context) override;
    QByteArray handleMethodCall(const FlutterMethodCall& call) override;
    void shutdown() override;

private:
    QByteArray handleGetSize(const FlutterMethodCall& call);
    QByteArray handleSetSize(const FlutterMethodCall& call);
    QByteArray handleSetMinSize(const FlutterMethodCall& call);
    QByteArray handleCenter(const FlutterMethodCall& call);
    QByteArray handleCreateWindow(const FlutterMethodCall& call);
    QByteArray handleCloseWindow(const FlutterMethodCall& call);

    FlutterViewManager* m_views = nullptr;
    QtWindowManager* m_windows = nullptr;
};
