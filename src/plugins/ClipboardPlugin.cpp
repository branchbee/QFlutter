#include "plugins/ClipboardPlugin.h"

#include "log/log.h"
#include "plugins/FlutterMethodCodec.h"
#include "plugins/StandardMessageCodec.h"

#include <QClipboard>
#include <QGuiApplication>
#include <QMimeData>
#include <QStringList>

#include <initializer_list>
#include <utility>

using namespace QFlutterLog;

namespace {

constexpr const char* kChannel = "qflutter/clipboard";

FlutterValue makeMap(std::initializer_list<std::pair<const char*, FlutterValue>> items) {
    QVector<QPair<FlutterValue, FlutterValue>> entries;
    entries.reserve(static_cast<int>(items.size()));
    for (const auto& item : items) {
        entries.append({FlutterValue::string(QString::fromLatin1(item.first)), item.second});
    }
    return FlutterValue::map(std::move(entries));
}

QByteArray okTrue() {
    return FlutterMethodCodec::encodeSuccess(makeMap({{"ok", FlutterValue::boolean(true)}}));
}

QByteArray errorUnavailable() {
    return FlutterMethodCodec::encodeError(
        QStringLiteral("CLIPBOARD_UNAVAILABLE"),
        QStringLiteral("The system clipboard is not available in this host."));
}

}  // namespace

QString ClipboardPlugin::channel() const {
    return QString::fromLatin1(kChannel);
}

bool ClipboardPlugin::initialize(const PluginContext& context) {
    (void)context;
    logD(kPlatform) << "clipboard plugin initialized (QClipboard)";
    return true;
}

QByteArray ClipboardPlugin::handleMethodCall(const FlutterMethodCall& call) {
    const QString& method = call.method();
    if (method == QLatin1String("getText")) return handleGetText(call);
    if (method == QLatin1String("setText")) return handleSetText(call);
    if (method == QLatin1String("hasText")) return handleHasText(call);
    if (method == QLatin1String("clear")) return handleClear(call);
    if (method == QLatin1String("getFormats")) return handleGetFormats(call);

    logW(kPlatform) << "unknown method" << method << "on" << channel();
    return FlutterMethodCodec::encodeError(
        QStringLiteral("NO_SUCH_METHOD"),
        QStringLiteral("No implementation for method '%1'.").arg(method));
}

QByteArray ClipboardPlugin::handleGetText(const FlutterMethodCall& call) {
    (void)call;
    const QClipboard* clipboard = QGuiApplication::clipboard();
    if (!clipboard) return errorUnavailable();
    return FlutterMethodCodec::encodeSuccess(makeMap({
        {"ok", FlutterValue::boolean(true)},
        {"text", FlutterValue::string(clipboard->text(QClipboard::Clipboard))},
    }));
}

QByteArray ClipboardPlugin::handleSetText(const FlutterMethodCall& call) {
    const FlutterValue* value = call.argument(QStringLiteral("text"));
    if (!value || value->type != FlutterValue::Type::String) {
        return FlutterMethodCodec::encodeError(
            QStringLiteral("INVALID_ARGS"),
            QStringLiteral("Clipboard text must be a string."));
    }
    if (value->stringValue.size() > kMaxTextLength) {
        return FlutterMethodCodec::encodeError(
            QStringLiteral("CLIPBOARD_TOO_LARGE"),
            QStringLiteral("Clipboard text exceeds the %1 character limit.").arg(kMaxTextLength));
    }
    QClipboard* clipboard = QGuiApplication::clipboard();
    if (!clipboard) return errorUnavailable();
    clipboard->setText(value->stringValue, QClipboard::Clipboard);
    return FlutterMethodCodec::encodeSuccess(makeMap({
        {"ok", FlutterValue::boolean(true)},
        {"chars", FlutterValue::integer(value->stringValue.size())},
    }));
}

QByteArray ClipboardPlugin::handleHasText(const FlutterMethodCall& call) {
    (void)call;
    const QClipboard* clipboard = QGuiApplication::clipboard();
    if (!clipboard) return errorUnavailable();
    return FlutterMethodCodec::encodeSuccess(makeMap({
        {"ok", FlutterValue::boolean(true)},
        {"hasText", FlutterValue::boolean(!clipboard->text(QClipboard::Clipboard).isEmpty())},
    }));
}

QByteArray ClipboardPlugin::handleClear(const FlutterMethodCall& call) {
    (void)call;
    QClipboard* clipboard = QGuiApplication::clipboard();
    if (!clipboard) return errorUnavailable();
    clipboard->clear(QClipboard::Clipboard);
    return okTrue();
}

QByteArray ClipboardPlugin::handleGetFormats(const FlutterMethodCall& call) {
    (void)call;
    const QClipboard* clipboard = QGuiApplication::clipboard();
    if (!clipboard) return errorUnavailable();
    QVector<FlutterValue> formats;
    const QMimeData* data = clipboard->mimeData(QClipboard::Clipboard);
    if (data) {
        const QStringList names = data->formats();
        formats.reserve(names.size());
        for (const QString& name : names) formats.append(FlutterValue::string(name));
    }
    return FlutterMethodCodec::encodeSuccess(makeMap({
        {"ok", FlutterValue::boolean(true)},
        {"formats", FlutterValue::list(std::move(formats))},
    }));
}
