#include "plugins/ClipboardPlugin.h"
#include "plugins/FlutterMethodCodec.h"
#include "plugins/StandardMessageCodec.h"

#include <QByteArray>
#include <QClipboard>
#include <QGuiApplication>
#include <QString>
#include <QVector>

#include <cstdio>
#include <cstring>
#include <utility>

namespace {

int g_checks = 0;
int g_failures = 0;

#define CHECK(condition)                                                             \
    do {                                                                             \
        ++g_checks;                                                                  \
        if (!(condition)) {                                                          \
            ++g_failures;                                                            \
            std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition); \
        }                                                                            \
    } while (false)

using Entries = QVector<QPair<FlutterValue, FlutterValue>>;

FlutterValue mapOf(Entries entries) {
    return FlutterValue::map(std::move(entries));
}

FlutterValue argsText(const QString& text) {
    return mapOf({{FlutterValue::string(QStringLiteral("text")), FlutterValue::string(text)}});
}

/// Encodes a StandardMethodCodec invocation the same way Dart's channel does.
QByteArray encodeCall(const QString& method, const FlutterValue& args) {
    StandardMessageCodec::Writer writer;
    writer.writeValue(FlutterValue::string(method));
    writer.writeValue(args);
    return writer.takeData();
}

struct Reply {
    uint8_t marker = 0xFF;
    FlutterValue value;
};

Reply invoke(ClipboardPlugin& plugin, const QString& method,
             const FlutterValue& args = FlutterValue::nullValue()) {
    const QByteArray payload = encodeCall(method, args);
    const QByteArray reply =
        plugin.handleMessage(reinterpret_cast<const uint8_t*>(payload.constData()),
                             static_cast<size_t>(payload.size()));
    Reply out;
    StandardMessageCodec::Reader reader(reinterpret_cast<const uint8_t*>(reply.constData()),
                                        static_cast<size_t>(reply.size()));
    if (!reader.readByte(out.marker)) return out;
    if (!reader.readValue(out.value)) out.marker = 0xFE;
    return out;
}

const FlutterValue* entry(const FlutterValue& map, const char* key) {
    if (map.type != FlutterValue::Type::Map) return nullptr;
    for (const auto& pair : map.mapValue) {
        if (pair.first.type == FlutterValue::Type::String &&
            pair.first.stringValue == QLatin1String(key)) {
            return &pair.second;
        }
    }
    return nullptr;
}

QString replyText(const Reply& reply) {
    const FlutterValue* text = entry(reply.value, "text");
    return text && text->type == FlutterValue::Type::String ? text->stringValue : QString();
}

bool replyBool(const Reply& reply, const char* key) {
    const FlutterValue* value = entry(reply.value, key);
    return value && value->type == FlutterValue::Type::Bool && value->boolValue;
}

void testChannelName() {
    ClipboardPlugin plugin;
    CHECK(plugin.channel() == QStringLiteral("qflutter/clipboard"));
    PluginContext empty;
    CHECK(plugin.initialize(empty));
}

void testEmptyClipboard() {
    ClipboardPlugin plugin;
    QClipboard* clipboard = QGuiApplication::clipboard();
    CHECK(clipboard != nullptr);
    if (!clipboard) return;
    clipboard->clear();

    Reply get = invoke(plugin, QStringLiteral("getText"));
    CHECK(get.marker == 0);
    CHECK(replyText(get).isEmpty());

    Reply has = invoke(plugin, QStringLiteral("hasText"));
    CHECK(has.marker == 0);
    CHECK(replyBool(has, "ok"));
    CHECK(!replyBool(has, "hasText"));

    Reply formats = invoke(plugin, QStringLiteral("getFormats"));
    CHECK(formats.marker == 0);
    const FlutterValue* list = entry(formats.value, "formats");
    CHECK(list && list->type == FlutterValue::Type::List);
    if (list && list->type == FlutterValue::Type::List) CHECK(list->listValue.isEmpty());
}

void testTextRoundTrip() {
    ClipboardPlugin plugin;
    const QString text = QString::fromUtf8("你好，QFlutter 剪贴板！\nline 2\temoji: 🎬✨");
    Reply set = invoke(plugin, QStringLiteral("setText"), argsText(text));
    CHECK(set.marker == 0);
    CHECK(replyBool(set, "ok"));
    const FlutterValue* chars = entry(set.value, "chars");
    CHECK(chars && chars->type == FlutterValue::Type::Int32);
    if (chars) CHECK(chars->intValue == text.size());

    Reply get = invoke(plugin, QStringLiteral("getText"));
    CHECK(get.marker == 0);
    CHECK(replyText(get) == text);

    Reply has = invoke(plugin, QStringLiteral("hasText"));
    CHECK(has.marker == 0);
    CHECK(replyBool(has, "hasText"));

    Reply formats = invoke(plugin, QStringLiteral("getFormats"));
    CHECK(formats.marker == 0);
    const FlutterValue* list = entry(formats.value, "formats");
    bool sawPlainText = false;
    if (list && list->type == FlutterValue::Type::List) {
        for (const FlutterValue& item : list->listValue) {
            if (item.type == FlutterValue::Type::String &&
                item.stringValue == QStringLiteral("text/plain")) {
                sawPlainText = true;
            }
        }
    }
    CHECK(sawPlainText);

    // Overwriting replaces the previous payload completely.
    Reply overwrite = invoke(plugin, QStringLiteral("setText"), argsText(QStringLiteral("second")));
    CHECK(overwrite.marker == 0);
    CHECK(replyText(invoke(plugin, QStringLiteral("getText"))) == QStringLiteral("second"));

    // empty strings are legal and clear hasText via the emptiness check.
    Reply empty = invoke(plugin, QStringLiteral("setText"), argsText(QString()));
    CHECK(empty.marker == 0);
    CHECK(replyText(invoke(plugin, QStringLiteral("getText"))).isEmpty());
    CHECK(!replyBool(invoke(plugin, QStringLiteral("hasText")), "hasText"));

    Reply clear = invoke(plugin, QStringLiteral("clear"));
    CHECK(clear.marker == 0);
    CHECK(replyBool(clear, "ok"));
    CHECK(replyText(invoke(plugin, QStringLiteral("getText"))).isEmpty());
    CHECK(!replyBool(invoke(plugin, QStringLiteral("hasText")), "hasText"));
}

void testInvalidArguments() {
    ClipboardPlugin plugin;

    // Missing text argument.
    Reply missing = invoke(plugin, QStringLiteral("setText"), mapOf({}));
    CHECK(missing.marker == 1);
    CHECK(missing.value.type == FlutterValue::Type::String &&
          missing.value.stringValue == QStringLiteral("INVALID_ARGS"));

    // Wrong argument type.
    Reply wrongType = invoke(
        plugin, QStringLiteral("setText"),
        mapOf({{FlutterValue::string(QStringLiteral("text")), FlutterValue::integer(42)}}));
    CHECK(wrongType.marker == 1);
    CHECK(wrongType.value.type == FlutterValue::Type::String &&
          wrongType.value.stringValue == QStringLiteral("INVALID_ARGS"));

    // Oversized text is rejected before touching the clipboard.
    const QString tooLong(ClipboardPlugin::kMaxTextLength + 1, QLatin1Char('a'));
    Reply tooLarge = invoke(plugin, QStringLiteral("setText"), argsText(tooLong));
    CHECK(tooLarge.marker == 1);
    CHECK(tooLarge.value.type == FlutterValue::Type::String &&
          tooLarge.value.stringValue == QStringLiteral("CLIPBOARD_TOO_LARGE"));

    // Unknown method.
    Reply unknown = invoke(plugin, QStringLiteral("doesNotExist"));
    CHECK(unknown.marker == 1);
    CHECK(unknown.value.type == FlutterValue::Type::String &&
          unknown.value.stringValue == QStringLiteral("NO_SUCH_METHOD"));

    // Errors do not corrupt the clipboard state.
    QGuiApplication::clipboard()->clear();
    CHECK(!replyBool(invoke(plugin, QStringLiteral("hasText")), "hasText"));
}

}  // namespace

int main(int argc, char** argv) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    QGuiApplication::clipboard()->clear();

    testChannelName();
    testEmptyClipboard();
    testTextRoundTrip();
    testInvalidArguments();

    QGuiApplication::clipboard()->clear();
    std::printf("%d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
