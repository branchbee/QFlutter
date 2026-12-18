#include "plugins/FlutterJSONMethodCodec.h"
#include "plugins/FlutterMethodCodec.h"
#include "plugins/JSONMessageCodec.h"
#include "plugins/StandardMessageCodec.h"

#include <QByteArray>
#include <QString>
#include <QVector>

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#include <utility>

namespace {

int g_checks = 0;
int g_failures = 0;

#define CHECK(condition)                                                           \
    do {                                                                           \
        ++g_checks;                                                                \
        if (!(condition)) {                                                        \
            ++g_failures;                                                          \
            std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition); \
        }                                                                          \
    } while (false)

const uint8_t* bytesOf(const QByteArray& data) {
    return reinterpret_cast<const uint8_t*>(data.constData());
}

bool sameBits(double a, double b) {
    return std::memcmp(&a, &b, sizeof(double)) == 0;
}

bool sameBits(float a, float b) {
    return std::memcmp(&a, &b, sizeof(float)) == 0;
}

bool sameValue(const FlutterValue& a, const FlutterValue& b) {
    if (a.type != b.type) return false;
    switch (a.type) {
    case FlutterValue::Type::Null:
        return true;
    case FlutterValue::Type::Bool:
        return a.boolValue == b.boolValue;
    case FlutterValue::Type::Int32:
    case FlutterValue::Type::Int64:
        return a.intValue == b.intValue;
    case FlutterValue::Type::Float64:
        return sameBits(a.doubleValue, b.doubleValue);
    case FlutterValue::Type::String:
        return a.stringValue == b.stringValue;
    case FlutterValue::Type::Uint8List:
        return a.bytesValue == b.bytesValue;
    case FlutterValue::Type::Int32List:
        return a.int32ListValue == b.int32ListValue;
    case FlutterValue::Type::Int64List:
        return a.int64ListValue == b.int64ListValue;
    case FlutterValue::Type::Float32List:
        if (a.float32ListValue.size() != b.float32ListValue.size()) return false;
        for (int i = 0; i < a.float32ListValue.size(); ++i) {
            if (!sameBits(a.float32ListValue.at(i), b.float32ListValue.at(i))) return false;
        }
        return true;
    case FlutterValue::Type::Float64List:
        if (a.float64ListValue.size() != b.float64ListValue.size()) return false;
        for (int i = 0; i < a.float64ListValue.size(); ++i) {
            if (!sameBits(a.float64ListValue.at(i), b.float64ListValue.at(i))) return false;
        }
        return true;
    case FlutterValue::Type::List:
        if (a.listValue.size() != b.listValue.size()) return false;
        for (int i = 0; i < a.listValue.size(); ++i) {
            if (!sameValue(a.listValue.at(i), b.listValue.at(i))) return false;
        }
        return true;
    case FlutterValue::Type::Map:
        if (a.mapValue.size() != b.mapValue.size()) return false;
        for (int i = 0; i < a.mapValue.size(); ++i) {
            if (!sameValue(a.mapValue.at(i).first, b.mapValue.at(i).first)) return false;
            if (!sameValue(a.mapValue.at(i).second, b.mapValue.at(i).second)) return false;
        }
        return true;
    }
    return false;
}

using Entries = QVector<QPair<FlutterValue, FlutterValue>>;

FlutterValue mapOf(Entries entries) {
    return FlutterValue::map(std::move(entries));
}

void appendEntry(Entries& entries, FlutterValue key, FlutterValue value) {
    entries.append({std::move(key), std::move(value)});
}

void testStandardMessageCodec() {
    // Top-level null message convention.
    const QByteArray nullMessage = StandardMessageCodec::encodeMessage(FlutterValue::nullValue());
    CHECK(nullMessage.isNull());
    FlutterValue value;
    CHECK(StandardMessageCodec::decodeMessage(nullptr, 0, value));
    CHECK(value.isNull());
    CHECK(!StandardMessageCodec::decodeMessage(nullptr, 1, value));

    // A lone 0x00 tag decodes to null, matching Dart's writeValue(null).
    const uint8_t nullTag[] = {0};
    FlutterValue tagValue;
    CHECK(StandardMessageCodec::decodeMessage(nullTag, 1, tagValue));
    CHECK(tagValue.isNull());

    // Stream writer/reader: marker byte then aligned values.
    StandardMessageCodec::Writer writer;
    writer.writeByte(0xAB);
    writer.writeValue(FlutterValue::nullValue());
    writer.writeValue(FlutterValue::float64(1.25));
    writer.writeValue(FlutterValue::string(QStringLiteral("hello")));
    CHECK(writer.ok());
    const QByteArray stream = writer.takeData();
    StandardMessageCodec::Reader reader(bytesOf(stream), static_cast<size_t>(stream.size()));
    uint8_t marker = 0;
    FlutterValue first;
    FlutterValue second;
    FlutterValue third;
    CHECK(reader.readByte(marker));
    CHECK(marker == 0xAB);
    CHECK(reader.readValue(first));
    CHECK(first.isNull());
    CHECK(reader.readValue(second));
    CHECK(second.type == FlutterValue::Type::Float64);
    CHECK(second.doubleValue == 1.25);
    CHECK(reader.readValue(third));
    CHECK(third.type == FlutterValue::Type::String);
    CHECK(third.stringValue == QStringLiteral("hello"));
    CHECK(reader.atEnd());
    CHECK(reader.ok());
    CHECK(reader.remaining() == 0);

    // A failed reader is sticky and rejects null data with a non-zero length.
    StandardMessageCodec::Reader bad(nullptr, 4);
    CHECK(!bad.ok());
    CHECK(!bad.readValue(value));
    StandardMessageCodec::Reader truncated(bytesOf(stream), static_cast<size_t>(stream.size() - 1));
    uint8_t byte = 0;
    CHECK(truncated.readByte(byte));
    CHECK(truncated.readValue(value));
    CHECK(truncated.readValue(value));
    CHECK(!truncated.readValue(value));
    CHECK(!truncated.ok());

    // Full value set round-trip, including map order, arbitrary map keys and
    // int-vs-double / signed-zero preservation.
    Entries rootEntries;
    appendEntry(rootEntries, FlutterValue::string(QStringLiteral("null")),
                FlutterValue::nullValue());
    appendEntry(rootEntries, FlutterValue::string(QStringLiteral("boolT")),
                FlutterValue::boolean(true));
    appendEntry(rootEntries, FlutterValue::string(QStringLiteral("boolF")),
                FlutterValue::boolean(false));
    appendEntry(rootEntries, FlutterValue::string(QStringLiteral("i32")),
                FlutterValue::int32(-12345));
    appendEntry(rootEntries, FlutterValue::string(QStringLiteral("i64")),
                FlutterValue::int64(-9007199254740993LL));
    appendEntry(rootEntries, FlutterValue::string(QStringLiteral("zero")),
                FlutterValue::float64(0.0));
    appendEntry(rootEntries, FlutterValue::string(QStringLiteral("negZero")),
                FlutterValue::float64(-0.0));
    appendEntry(rootEntries, FlutterValue::string(QStringLiteral("tiny")),
                FlutterValue::float64(1.0e-300));
    appendEntry(rootEntries, FlutterValue::string(QStringLiteral("nan")),
                FlutterValue::float64(std::numeric_limits<double>::quiet_NaN()));
    appendEntry(rootEntries, FlutterValue::string(QStringLiteral("utf8")),
                FlutterValue::string(QStringLiteral("中文 café 🙃")));
    appendEntry(rootEntries, FlutterValue::string(QStringLiteral("long")),
                FlutterValue::string(QString(300, QLatin1Char('x'))));
    appendEntry(rootEntries, FlutterValue::string(QStringLiteral("bytes")),
                FlutterValue::uint8List(QByteArray::fromHex("0001feff")));

    QVector<qint32> int32List;
    int32List << -1 << 0 << 2147483647;
    appendEntry(rootEntries, FlutterValue::string(QStringLiteral("int32List")),
                FlutterValue::int32List(int32List));
    QVector<qint64> int64List;
    int64List << std::numeric_limits<qint64>::min() << 9007199254740993LL;
    appendEntry(rootEntries, FlutterValue::string(QStringLiteral("int64List")),
                FlutterValue::int64List(int64List));
    QVector<float> float32List;
    float32List << 1.5f << -2.25f;
    appendEntry(rootEntries, FlutterValue::string(QStringLiteral("float32List")),
                FlutterValue::float32List(float32List));
    QVector<double> float64List;
    float64List << 0.0 << -0.0 << 3.141592653589793;
    appendEntry(rootEntries, FlutterValue::string(QStringLiteral("float64List")),
                FlutterValue::float64List(float64List));

    Entries nonStringMap;
    appendEntry(nonStringMap, FlutterValue::int32(7), FlutterValue::string(QStringLiteral("seven")));
    appendEntry(nonStringMap, FlutterValue::boolean(true), FlutterValue::list({FlutterValue::nullValue()}));
    appendEntry(rootEntries, FlutterValue::string(QStringLiteral("nonStringMap")),
                mapOf(std::move(nonStringMap)));

    QVector<FlutterValue> nestedList;
    nestedList << FlutterValue::int32(1) << FlutterValue::string(QStringLiteral("two"))
               << mapOf(Entries{{FlutterValue::string(QStringLiteral("k")),
                                 FlutterValue::float64(3.5)}});
    appendEntry(rootEntries, FlutterValue::string(QStringLiteral("nested")),
                FlutterValue::list(nestedList));

    const FlutterValue root = mapOf(std::move(rootEntries));
    const QByteArray encoded = StandardMessageCodec::encodeMessage(root);
    CHECK(!encoded.isEmpty());
    FlutterValue decoded;
    CHECK(StandardMessageCodec::decodeMessage(bytesOf(encoded),
                                              static_cast<size_t>(encoded.size()), decoded));
    CHECK(sameValue(decoded, root));

    // Trailing bytes and malformed inputs are rejected.
    QByteArray trailing = encoded;
    trailing.append('\0');
    CHECK(!StandardMessageCodec::decodeMessage(bytesOf(trailing),
                                               static_cast<size_t>(trailing.size()), decoded));
    QByteArray chopped = encoded.left(encoded.size() - 1);
    CHECK(!StandardMessageCodec::decodeMessage(bytesOf(chopped),
                                               static_cast<size_t>(chopped.size()), decoded));
    const uint8_t badUtf8[] = {7, 1, 0xff};
    CHECK(!StandardMessageCodec::decodeMessage(badUtf8, sizeof(badUtf8), decoded));
    const uint8_t unknownTag[] = {99};
    CHECK(!StandardMessageCodec::decodeMessage(unknownTag, sizeof(unknownTag), decoded));
    const uint8_t truncatedList[] = {12, 2, 0};
    CHECK(!StandardMessageCodec::decodeMessage(truncatedList, sizeof(truncatedList), decoded));
}

void testMethodCodec() {
    // Build a StandardMethodCodec method-call payload.
    Entries args;
    appendEntry(args, FlutterValue::string(QStringLiteral("width")), FlutterValue::int32(320));
    appendEntry(args, FlutterValue::string(QStringLiteral("height")), FlutterValue::float64(240.5));
    appendEntry(args, FlutterValue::string(QStringLiteral("ratio")),
                FlutterValue::int64(5000000000LL));
    appendEntry(args, FlutterValue::string(QStringLiteral("title")),
                FlutterValue::string(QStringLiteral("")));
    appendEntry(args, FlutterValue::string(QStringLiteral("enabled")),
                FlutterValue::boolean(true));
    appendEntry(args, FlutterValue::string(QStringLiteral("nothing")),
                FlutterValue::nullValue());
    appendEntry(args, FlutterValue::string(QStringLiteral("dup")), FlutterValue::int32(1));
    appendEntry(args, FlutterValue::string(QStringLiteral("dup")), FlutterValue::int32(2));
    appendEntry(args, FlutterValue::int32(7), FlutterValue::string(QStringLiteral("non-string key")));
    Entries nested;
    appendEntry(nested, FlutterValue::string(QStringLiteral("flag")), FlutterValue::boolean(false));
    appendEntry(args, FlutterValue::string(QStringLiteral("nested")), mapOf(std::move(nested)));

    StandardMessageCodec::Writer writer;
    writer.writeValue(FlutterValue::string(QStringLiteral("setSize")));
    writer.writeValue(mapOf(std::move(args)));
    CHECK(writer.ok());
    const QByteArray payload = writer.takeData();

    FlutterMethodCall call;
    CHECK(FlutterMethodCodec::decodeMethodCall(bytesOf(payload),
                                               static_cast<size_t>(payload.size()), call));
    CHECK(call.method() == QStringLiteral("setSize"));
    CHECK(call.arguments().type == FlutterValue::Type::Map);
    CHECK(call.arguments().mapValue.size() == 10);
    CHECK(call.hasArgument(QStringLiteral("width")));
    CHECK(call.hasArgument(QStringLiteral("nested")));
    CHECK(!call.hasArgument(QStringLiteral("missing")));
    CHECK(call.argument(QStringLiteral("missing")) == nullptr);

    CHECK(call.hasNumber(QStringLiteral("width")));
    CHECK(call.number(QStringLiteral("width"), -1.0) == 320.0);
    CHECK(call.number(QStringLiteral("height"), -1.0) == 240.5);
    CHECK(call.number(QStringLiteral("ratio"), -1.0) == 5000000000.0);
    CHECK(call.number(QStringLiteral("dup"), 0.0) == 2.0);
    CHECK(!call.hasNumber(QStringLiteral("title")));
    CHECK(call.number(QStringLiteral("title"), -1.0) == -1.0);
    CHECK(!call.hasNumber(QStringLiteral("enabled")));
    CHECK(call.number(QStringLiteral("enabled"), -1.0) == -1.0);
    CHECK(!call.hasNumber(QStringLiteral("nothing")));
    CHECK(!call.hasNumber(QStringLiteral("missing")));
    CHECK(!call.hasNumber(QStringLiteral("nested")));

    CHECK(call.string(QStringLiteral("title"), QStringLiteral("fallback")) ==
          QStringLiteral("fallback"));
    CHECK(call.string(QStringLiteral("width"), QStringLiteral("fallback")) ==
          QStringLiteral("fallback"));
    CHECK(call.string(QStringLiteral("missing"), QStringLiteral("fallback")) ==
          QStringLiteral("fallback"));
    CHECK(call.string(QStringLiteral("enabled"), QStringLiteral("fallback")) ==
          QStringLiteral("fallback"));

    CHECK(call.boolean(QStringLiteral("enabled"), false));
    CHECK(call.boolean(QStringLiteral("missing"), true));
    CHECK(call.boolean(QStringLiteral("nothing"), true));
    CHECK(!call.boolean(QStringLiteral("width"), false));
    CHECK(call.boolean(QStringLiteral("width"), true));

    const FlutterValue* nestedArg = call.argument(QStringLiteral("nested"));
    CHECK(nestedArg != nullptr);
    if (nestedArg) {
        CHECK(nestedArg->type == FlutterValue::Type::Map);
        CHECK(nestedArg->mapValue.size() == 1);
        CHECK(nestedArg->mapValue.at(0).first.stringValue == QStringLiteral("flag"));
        CHECK(nestedArg->mapValue.at(0).second.type == FlutterValue::Type::Bool);
        CHECK(nestedArg->mapValue.at(0).second.boolValue == false);
    }

    // Null arguments are allowed (call without arguments).
    StandardMessageCodec::Writer nullArgsWriter;
    nullArgsWriter.writeValue(FlutterValue::string(QStringLiteral("ping")));
    nullArgsWriter.writeValue(FlutterValue::nullValue());
    const QByteArray nullArgsPayload = nullArgsWriter.takeData();
    FlutterMethodCall ping;
    CHECK(FlutterMethodCodec::decodeMethodCall(bytesOf(nullArgsPayload),
                                               static_cast<size_t>(nullArgsPayload.size()), ping));
    CHECK(ping.method() == QStringLiteral("ping"));
    CHECK(ping.arguments().isNull());
    CHECK(!ping.hasArgument(QStringLiteral("any")));
    CHECK(ping.number(QStringLiteral("any"), 7.0) == 7.0);
    CHECK(ping.string(QStringLiteral("any"), QStringLiteral("d")) == QStringLiteral("d"));
    CHECK(ping.boolean(QStringLiteral("any"), true));

    // Malformed method calls.
    FlutterMethodCall bad;
    CHECK(!FlutterMethodCodec::decodeMethodCall(nullptr, 0, bad));
    StandardMessageCodec::Writer oneValue;
    oneValue.writeValue(FlutterValue::string(QStringLiteral("only-method")));
    const QByteArray oneValueData = oneValue.takeData();
    CHECK(!FlutterMethodCodec::decodeMethodCall(bytesOf(oneValueData),
                                                static_cast<size_t>(oneValueData.size()), bad));

    StandardMessageCodec::Writer intMethod;
    intMethod.writeValue(FlutterValue::int32(1));
    intMethod.writeValue(FlutterValue::nullValue());
    const QByteArray intMethodData = intMethod.takeData();
    CHECK(!FlutterMethodCodec::decodeMethodCall(bytesOf(intMethodData),
                                                static_cast<size_t>(intMethodData.size()), bad));

    StandardMessageCodec::Writer listArgs;
    listArgs.writeValue(FlutterValue::string(QStringLiteral("m")));
    listArgs.writeValue(FlutterValue::list({FlutterValue::int32(1)}));
    const QByteArray listArgsData = listArgs.takeData();
    CHECK(!FlutterMethodCodec::decodeMethodCall(bytesOf(listArgsData),
                                                static_cast<size_t>(listArgsData.size()), bad));

    QByteArray trailingCall = payload;
    trailingCall.append('\0');
    CHECK(!FlutterMethodCodec::decodeMethodCall(bytesOf(trailingCall),
                                                static_cast<size_t>(trailingCall.size()), bad));

    // Exact response envelopes (marker + StandardMessageCodec values).
    const QByteArray successVoid = FlutterMethodCodec::encodeSuccessVoid();
    CHECK(successVoid == QByteArray("\x00\x00", 2));

    const QByteArray successNumber = FlutterMethodCodec::encodeSuccessNumber(1.5);
    CHECK(successNumber.size() == 16);
    CHECK(static_cast<uint8_t>(successNumber.at(0)) == 0);
    CHECK(static_cast<uint8_t>(successNumber.at(1)) == 6);
    StandardMessageCodec::Reader numberReader(bytesOf(successNumber),
                                              static_cast<size_t>(successNumber.size()));
    uint8_t marker = 0;
    FlutterValue result;
    CHECK(numberReader.readByte(marker));
    CHECK(marker == 0);
    CHECK(numberReader.readValue(result));
    CHECK(result.type == FlutterValue::Type::Float64);
    CHECK(result.doubleValue == 1.5);
    CHECK(numberReader.atEnd());

    const QByteArray successSize = FlutterMethodCodec::encodeSuccessSize(900, 600);
    CHECK(successSize.size() == 32);
    StandardMessageCodec::Reader sizeReader(bytesOf(successSize),
                                            static_cast<size_t>(successSize.size()));
    FlutterValue sizeValue;
    CHECK(sizeReader.readByte(marker));
    CHECK(marker == 0);
    CHECK(sizeReader.readValue(sizeValue));
    CHECK(sizeValue.type == FlutterValue::Type::List);
    CHECK(sizeValue.listValue.size() == 2);
    CHECK(sizeValue.listValue.at(0).type == FlutterValue::Type::Float64);
    CHECK(sizeValue.listValue.at(0).doubleValue == 900.0);
    CHECK(sizeValue.listValue.at(1).doubleValue == 600.0);
    CHECK(sizeReader.atEnd());

    const QByteArray error = FlutterMethodCodec::encodeError(
        QStringLiteral("NO_SUCH_WINDOW"), QStringLiteral("The requested window does not exist."));
    StandardMessageCodec::Reader errorReader(bytesOf(error),
                                             static_cast<size_t>(error.size()));
    FlutterValue code;
    FlutterValue message;
    FlutterValue details;
    CHECK(errorReader.readByte(marker));
    CHECK(marker == 1);
    CHECK(errorReader.readValue(code));
    CHECK(errorReader.readValue(message));
    CHECK(errorReader.readValue(details));
    CHECK(errorReader.atEnd());
    CHECK(code.type == FlutterValue::Type::String);
    CHECK(code.stringValue == QStringLiteral("NO_SUCH_WINDOW"));
    CHECK(message.stringValue == QStringLiteral("The requested window does not exist."));
    CHECK(details.isNull());

    // Error details are encoded with correct alignment relative to the whole
    // payload (non-ASCII strings before the double).
    const QByteArray detailedError = FlutterMethodCodec::encodeError(
        QStringLiteral("错误"), QStringLiteral("详情"), FlutterValue::float64(2.5));
    StandardMessageCodec::Reader detailedReader(bytesOf(detailedError),
                                                static_cast<size_t>(detailedError.size()));
    FlutterValue detailedCode;
    FlutterValue detailedMessage;
    FlutterValue detailedDetails;
    CHECK(detailedReader.readByte(marker));
    CHECK(marker == 1);
    CHECK(detailedReader.readValue(detailedCode));
    CHECK(detailedReader.readValue(detailedMessage));
    CHECK(detailedReader.readValue(detailedDetails));
    CHECK(detailedReader.atEnd());
    CHECK(detailedCode.stringValue == QStringLiteral("错误"));
    CHECK(detailedMessage.stringValue == QStringLiteral("详情"));
    CHECK(detailedDetails.type == FlutterValue::Type::Float64);
    CHECK(detailedDetails.doubleValue == 2.5);

    const QByteArray customSuccess = FlutterMethodCodec::encodeSuccess(
        mapOf(Entries{{FlutterValue::string(QStringLiteral("ok")),
                       FlutterValue::boolean(true)}}));
    StandardMessageCodec::Reader customReader(bytesOf(customSuccess),
                                              static_cast<size_t>(customSuccess.size()));
    FlutterValue customValue;
    CHECK(customReader.readByte(marker));
    CHECK(marker == 0);
    CHECK(customReader.readValue(customValue));
    CHECK(customReader.atEnd());
    CHECK(customValue.type == FlutterValue::Type::Map);
    CHECK(customValue.mapValue.size() == 1);
}

void testJSONMethodCodec() {
    const QByteArray callJson =
        QByteArrayLiteral("{\"method\":\"setSize\",\"args\":{\"width\":3,\"height\":4.5,"
                          "\"enabled\":true,\"title\":\"hi\"}}");
    FlutterMethodCall call;
    CHECK(FlutterJSONMethodCodec::decodeMethodCall(
        bytesOf(callJson), static_cast<size_t>(callJson.size()), call));
    CHECK(call.method() == QStringLiteral("setSize"));
    CHECK(call.arguments().type == FlutterValue::Type::Map);
    CHECK(call.hasNumber(QStringLiteral("width")));
    CHECK(call.number(QStringLiteral("width"), 0.0) == 3.0);
    CHECK(call.number(QStringLiteral("height"), 0.0) == 4.5);
    CHECK(call.boolean(QStringLiteral("enabled"), false));
    CHECK(call.string(QStringLiteral("title"), QStringLiteral("")) == QStringLiteral("hi"));
    CHECK(call.argument(QStringLiteral("width"))->type == FlutterValue::Type::Int32);

    const QByteArray noArgsJson = QByteArrayLiteral("{\"method\":\"ping\"}");
    FlutterMethodCall noArgs;
    CHECK(FlutterJSONMethodCodec::decodeMethodCall(
        bytesOf(noArgsJson), static_cast<size_t>(noArgsJson.size()), noArgs));
    CHECK(noArgs.method() == QStringLiteral("ping"));
    CHECK(noArgs.arguments().isNull());
    CHECK(!noArgs.hasArgument(QStringLiteral("anything")));

    // JSONMethodCodec allows any JSON value as arguments (Dart does not
    // require a map); accessors simply fall back for non-map arguments.
    const QByteArray listArgsJson = QByteArrayLiteral("{\"method\":\"x\",\"args\":[1,2]}");
    FlutterMethodCall listArgs;
    CHECK(FlutterJSONMethodCodec::decodeMethodCall(
        bytesOf(listArgsJson), static_cast<size_t>(listArgsJson.size()), listArgs));
    CHECK(listArgs.arguments().type == FlutterValue::Type::List);
    CHECK(listArgs.number(QStringLiteral("any"), 5.0) == 5.0);

    FlutterMethodCall bad;
    const QByteArray arrayCall = QByteArrayLiteral("[\"method\",{}]");
    CHECK(!FlutterJSONMethodCodec::decodeMethodCall(
        bytesOf(arrayCall), static_cast<size_t>(arrayCall.size()), bad));
    const QByteArray missingMethod = QByteArrayLiteral("{\"args\":{}}");
    CHECK(!FlutterJSONMethodCodec::decodeMethodCall(
        bytesOf(missingMethod), static_cast<size_t>(missingMethod.size()), bad));
    const QByteArray numericMethod = QByteArrayLiteral("{\"method\":5}");
    CHECK(!FlutterJSONMethodCodec::decodeMethodCall(
        bytesOf(numericMethod), static_cast<size_t>(numericMethod.size()), bad));
    const QByteArray malformed = QByteArrayLiteral("{\"method\":");
    CHECK(!FlutterJSONMethodCodec::decodeMethodCall(
        bytesOf(malformed), static_cast<size_t>(malformed.size()), bad));
    CHECK(!FlutterJSONMethodCodec::decodeMethodCall(nullptr, 0, bad));

    // Envelopes match Dart's JSONMethodCodec wire format.
    CHECK(FlutterJSONMethodCodec::encodeSuccessVoid() == QByteArrayLiteral("[0,null]"));
    CHECK(FlutterJSONMethodCodec::encodeSuccessNumber(1.5) == QByteArrayLiteral("[0,1.5]"));
    CHECK(FlutterJSONMethodCodec::encodeSuccessSize(900, 600) ==
          QByteArrayLiteral("[0,[900.0,600.0]]"));
    CHECK(FlutterJSONMethodCodec::encodeError(QStringLiteral("E"), QStringLiteral("bad")) ==
          QByteArrayLiteral("[1,\"E\",\"bad\",null]"));
    CHECK(FlutterJSONMethodCodec::encodeError(QStringLiteral("E"), QStringLiteral("bad"),
                                              FlutterValue::float64(2.5)) ==
          QByteArrayLiteral("[1,\"E\",\"bad\",2.5]"));
    CHECK(FlutterJSONMethodCodec::encodeSuccess(
              mapOf(Entries{{FlutterValue::string(QStringLiteral("a")),
                             FlutterValue::boolean(true)}})) ==
          QByteArrayLiteral("[0,{\"a\":true}]"));

    // Envelopes decode back with JSONMessageCodec using the expected types.
    const QByteArray success = FlutterJSONMethodCodec::encodeSuccessSize(640, 480);
    FlutterValue decoded;
    CHECK(JSONMessageCodec::decodeMessage(bytesOf(success),
                                          static_cast<size_t>(success.size()), decoded));
    CHECK(decoded.type == FlutterValue::Type::List);
    CHECK(decoded.listValue.size() == 2);
    CHECK(decoded.listValue.at(0).type == FlutterValue::Type::Int32);
    CHECK(decoded.listValue.at(0).intValue == 0);
    const FlutterValue& sizeList = decoded.listValue.at(1);
    CHECK(sizeList.type == FlutterValue::Type::List);
    CHECK(sizeList.listValue.size() == 2);
    CHECK(sizeList.listValue.at(0).type == FlutterValue::Type::Float64);
    CHECK(sizeList.listValue.at(0).doubleValue == 640.0);
    CHECK(sizeList.listValue.at(1).doubleValue == 480.0);

    const QByteArray error = FlutterJSONMethodCodec::encodeError(
        QStringLiteral("E"), QStringLiteral("bad"),
        mapOf(Entries{{FlutterValue::string(QStringLiteral("retry")),
                       FlutterValue::boolean(false)}}));
    FlutterValue errorDecoded;
    CHECK(JSONMessageCodec::decodeMessage(bytesOf(error),
                                          static_cast<size_t>(error.size()), errorDecoded));
    CHECK(errorDecoded.type == FlutterValue::Type::List);
    CHECK(errorDecoded.listValue.size() == 4);
    CHECK(errorDecoded.listValue.at(0).intValue == 1);
    CHECK(errorDecoded.listValue.at(1).stringValue == QStringLiteral("E"));
    CHECK(errorDecoded.listValue.at(2).stringValue == QStringLiteral("bad"));
    CHECK(errorDecoded.listValue.at(3).type == FlutterValue::Type::Map);
}

}  // namespace

int main() {
    testStandardMessageCodec();
    testMethodCodec();
    testJSONMethodCodec();
    std::printf("codec_tests: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
