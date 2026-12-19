#pragma once

#include "plugins/FlutterPlugin.h"

/// Host side of the "qflutter/clipboard" MethodChannel: system clipboard
/// backed by Qt's QClipboard (Windows / macOS / X11), so it needs no
/// platform-specific code.
///
/// Methods (Dart -> host):
///   getText()              -> {ok, text}
///   setText({text})        -> {ok, chars}       empty strings are allowed
///   hasText()              -> {ok, hasText}
///   clear()                -> {ok}              clears the clipboard contents
///   getFormats()           -> {ok, formats: [String]}
///
/// Error codes: INVALID_ARGS, CLIPBOARD_TOO_LARGE, CLIPBOARD_UNAVAILABLE,
///   NO_SUCH_METHOD.
class ClipboardPlugin final : public FlutterPlugin {
public:
    ClipboardPlugin() = default;
    ~ClipboardPlugin() override = default;

    QString channel() const override;
    bool initialize(const PluginContext& context) override;
    QByteArray handleMethodCall(const FlutterMethodCall& call) override;

    /// Upper bound for setText() in UTF-16 code units, to keep a runaway
    /// payload from being pushed through the platform clipboard.
    static constexpr int kMaxTextLength = 8 * 1024 * 1024;

private:
    QByteArray handleGetText(const FlutterMethodCall& call);
    QByteArray handleSetText(const FlutterMethodCall& call);
    QByteArray handleHasText(const FlutterMethodCall& call);
    QByteArray handleClear(const FlutterMethodCall& call);
    QByteArray handleGetFormats(const FlutterMethodCall& call);
};
