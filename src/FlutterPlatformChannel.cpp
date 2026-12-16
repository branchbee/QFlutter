#include "FlutterPlatformChannel.h"
#include "FlutterEngineManager.h"
#include "FlutterViewManager.h"
#include "QtWindowManager.h"
#include "QtWindow.h"
#include "log/log.h"

#include <QtMath>

#include <cmath>
#include <cstdint>
#include <cstring>

using namespace QFlutterLog;

namespace {

constexpr int kDefaultWindowWidth = 900;
constexpr int kDefaultWindowHeight = 600;

// --- Minimal StandardMethodCodec support -----------------------------------
// Flutter's MethodChannel uses StandardMethodCodec: a method call is a
// StandardMessageCodec string followed by the arguments value; a reply is an
// envelope byte (0 success / 1 error / 2 not implemented) followed by encoded
// values. Only the subset needed by the "qflutter/window" channel is handled.
// Desktop targets are little-endian, matching Dart's host-endian encoding.

constexpr uint8_t kValueNull = 0;
constexpr uint8_t kValueTrue = 1;
constexpr uint8_t kValueFalse = 2;
constexpr uint8_t kValueInt32 = 3;
constexpr uint8_t kValueInt64 = 4;
constexpr uint8_t kValueFloat64 = 6;
constexpr uint8_t kValueString = 7;
constexpr uint8_t kValueList = 12;
constexpr uint8_t kValueMap = 13;

class StdReader {
public:
    StdReader(const uint8_t* data, size_t length)
        : data_(data), length_(length ? length : 0) {}

    bool ok() const { return ok_; }
    bool atEnd() const { return ok_ && pos_ == length_; }

    uint8_t u8() {
        if (!require(1)) return 0;
        return data_[pos_++];
    }

    double f64() {
        // Dart's WriteBuffer/ReadBuffer align float64 values to 8 bytes.
        alignTo(8);
        const uint64_t bits = readLittle(8);
        double value = 0.0;
        std::memcpy(&value, &bits, sizeof(value));
        return value;
    }

    uint32_t sizeField() {
        const uint8_t first = u8();
        if (!ok_) return 0;
        if (first < 254) return first;
        if (first == 254) return static_cast<uint32_t>(readLittle(2));
        return static_cast<uint32_t>(readLittle(4));
    }

    QString string() {
        const uint32_t len = sizeField();
        if (!ok_ || len > length_ - pos_) {
            ok_ = false;
            return {};
        }
        const QString value = QString::fromUtf8(
            reinterpret_cast<const char*>(data_ + pos_), static_cast<int>(len));
        pos_ += len;
        return value;
    }

    // Reads the arguments value as a string -> (number|string) map. Null is
    // allowed and yields an empty map. Other container/value types are rejected.
    bool readArgs(ChannelArgs& out) {
        const uint8_t type = u8();
        if (!ok_ || type == kValueNull) return ok_;
        if (type != kValueMap) {
            ok_ = false;
            return false;
        }
        const uint32_t count = sizeField();
        for (uint32_t i = 0; i < count && ok_; ++i) {
            if (u8() != kValueString) {
                ok_ = false;
                break;
            }
            const QString key = string();
            ChannelArg value;
            const uint8_t valueType = u8();
            switch (valueType) {
            case kValueNull:
                value.type = ChannelArg::Type::Null;
                break;
            case kValueTrue:
                value.type = ChannelArg::Type::Number;
                value.number = 1.0;
                break;
            case kValueFalse:
                value.type = ChannelArg::Type::Number;
                value.number = 0.0;
                break;
            case kValueInt32:
                value.type = ChannelArg::Type::Number;
                value.number = static_cast<double>(static_cast<int32_t>(readLittle(4)));
                break;
            case kValueInt64:
                value.type = ChannelArg::Type::Number;
                value.number = static_cast<double>(static_cast<int64_t>(readLittle(8)));
                break;
            case kValueFloat64:
                value.type = ChannelArg::Type::Number;
                value.number = f64();
                break;
            case kValueString:
                value.type = ChannelArg::Type::String;
                value.string = string();
                break;
            default:
                ok_ = false;
                break;
            }
            if (ok_) out[key] = value;
        }
        return ok_;
    }

private:
    bool require(size_t n) {
        if (!ok_ || n > length_ - pos_) {
            ok_ = false;
            return false;
        }
        return true;
    }

    void alignTo(size_t alignment) {
        if (!ok_) return;
        const size_t rem = pos_ % alignment;
        if (rem == 0) return;
        const size_t pad = alignment - rem;
        if (pad > length_ - pos_) {
            ok_ = false;
            return;
        }
        pos_ += pad;
    }

    uint64_t readLittle(size_t bytes) {
        if (!require(bytes)) return 0;
        uint64_t value = 0;
        for (size_t i = 0; i < bytes; ++i) {
            value |= static_cast<uint64_t>(data_[pos_ + i]) << (8 * i);
        }
        pos_ += bytes;
        return value;
    }

    const uint8_t* data_ = nullptr;
    size_t length_ = 0;
    size_t pos_ = 0;
    bool ok_ = true;
};

class StdWriter {
public:
    void putU8(uint8_t value) { data.append(static_cast<char>(value)); }

    void putSize(uint32_t value) {
        if (value < 254) {
            putU8(static_cast<uint8_t>(value));
        } else if (value <= 0xffff) {
            putU8(254);
            putLittle(value, 2);
        } else {
            putU8(255);
            putLittle(value, 4);
        }
    }

    void putString(const QString& value) {
        putU8(kValueString);
        const QByteArray utf8 = value.toUtf8();
        putSize(static_cast<uint32_t>(utf8.size()));
        data.append(utf8);
    }

    void putDouble(double value) {
        putU8(kValueFloat64);
        alignTo(8);
        uint64_t bits = 0;
        std::memcpy(&bits, &value, sizeof(bits));
        putLittle(bits, 8);
    }

    void putNull() { putU8(kValueNull); }

    void putDoubleList(double a, double b) {
        putU8(kValueList);
        putSize(2);
        putDouble(a);
        putDouble(b);
    }

    QByteArray data;

private:
    void alignTo(size_t alignment) {
        while (data.size() % alignment != 0) data.append('\0');
    }

    void putLittle(uint64_t value, size_t bytes) {
        for (size_t i = 0; i < bytes; ++i) {
            putU8(static_cast<uint8_t>((value >> (8 * i)) & 0xff));
        }
    }
};

QByteArray successEnvelopeVoid() {
    StdWriter writer;
    writer.putU8(0);
    writer.putNull();
    return writer.data;
}

QByteArray successEnvelopeNumber(double value) {
    StdWriter writer;
    writer.putU8(0);
    writer.putDouble(value);
    return writer.data;
}

QByteArray successEnvelopeSize(int width, int height) {
    StdWriter writer;
    writer.putU8(0);
    writer.putDoubleList(static_cast<double>(width), static_cast<double>(height));
    return writer.data;
}

QByteArray errorEnvelope(const QString& code, const QString& message) {
    StdWriter writer;
    writer.putU8(1);
    writer.putString(code);
    writer.putString(message);
    writer.putNull();
    return writer.data;
}

double numberArg(const ChannelArgs& args, const QString& key, double fallback) {
    const auto it = args.find(key);
    if (it == args.end() || it->second.type != ChannelArg::Type::Number) return fallback;
    return it->second.number;
}

bool hasNumberArg(const ChannelArgs& args, const QString& key) {
    const auto it = args.find(key);
    return it != args.end() && it->second.type == ChannelArg::Type::Number &&
           std::isfinite(it->second.number);
}

QString stringArg(const ChannelArgs& args, const QString& key, const QString& fallback) {
    const auto it = args.find(key);
    if (it == args.end() || it->second.type != ChannelArg::Type::String ||
        it->second.string.isEmpty()) {
        return fallback;
    }
    return it->second.string;
}

FlutterViewId viewIdArg(const ChannelArgs& args) {
    const double id =
        numberArg(args, QStringLiteral("viewId"), static_cast<double>(kImplicitViewId));
    if (!std::isfinite(id)) return kImplicitViewId;
    return static_cast<FlutterViewId>(std::llround(id));
}

}  // namespace

FlutterPlatformChannel::FlutterPlatformChannel(FlutterEngineManager* engine,
                                               FlutterViewManager* views,
                                               QtWindowManager* windows)
    : m_engine(engine), m_views(views), m_windows(windows) {}

void FlutterPlatformChannel::messageCallback(const FlutterPlatformMessage* message,
                                             void* userData) {
    auto* engineBaton = static_cast<FlutterEngineBaton*>(userData);
    FlutterPlatformChannel* self = engineBaton ? engineBaton->platformChannel : nullptr;
    if (self) self->handleMessage(message);
}

// Platform message callback for Dart MethodChannels. The Embedder invokes this
// on the thread that called FlutterEngineRun (the GUI thread here), so creating,
// resizing and closing QWindows directly is safe.
void FlutterPlatformChannel::handleMessage(const FlutterPlatformMessage* message) {
    if (!message || !message->channel) return;
    const QByteArray channel(message->channel);
    if (channel != "qflutter/window") {
        // Unhandled system channels (flutter/platform, flutter/keyboard, ...)
        // are answered with an empty reply so Dart sees a missing plugin rather
        // than a malformed envelope.
        logD(kPlatform) << "unhandled platform channel" << channel;
        sendEmptyResponse(message);
        return;
    }

    StdReader reader(message->message, message->message_size);
    if (reader.u8() != kValueString) {
        sendResponse(message, errorEnvelope(QStringLiteral("BAD_ARGS"),
                                            QStringLiteral("Malformed method call.")));
        return;
    }
    const QString method = reader.string();
    ChannelArgs args;
    if (!reader.readArgs(args) || !reader.atEnd()) {
        sendResponse(message, errorEnvelope(QStringLiteral("BAD_ARGS"),
                                            QStringLiteral("Malformed arguments.")));
        return;
    }

    logD(kPlatform) << "method call" << method << "viewId" << viewIdArg(args);
    sendResponse(message, dispatch(method, args));
}

QByteArray FlutterPlatformChannel::dispatch(const QString& method, const ChannelArgs& args) {
    if (method == QLatin1String("getSize")) return handleGetSize(args);
    if (method == QLatin1String("setSize")) return handleSetSize(args);
    if (method == QLatin1String("setMinSize")) return handleSetMinSize(args);
    if (method == QLatin1String("center")) return handleCenter(args);
    if (method == QLatin1String("createWindow")) return handleCreateWindow(args);
    if (method == QLatin1String("closeWindow")) return handleCloseWindow(args);

    logW(kPlatform) << "unknown method" << method << "on qflutter/window";
    return errorEnvelope(QStringLiteral("NO_SUCH_METHOD"),
                         QStringLiteral("No implementation for method '%1'.").arg(method));
}

QByteArray FlutterPlatformChannel::handleGetSize(const ChannelArgs& args) {
    const FlutterViewId viewId = viewIdArg(args);
    QtWindow* win = m_views ? m_views->windowForView(viewId) : nullptr;
    if (!win) {
        logW(kPlatform) << "getSize: no window for view" << viewId;
        return errorEnvelope(QStringLiteral("NO_SUCH_WINDOW"),
                             QStringLiteral("The requested window does not exist."));
    }
    return successEnvelopeSize(win->width(), win->height());
}

QByteArray FlutterPlatformChannel::handleSetSize(const ChannelArgs& args) {
    const FlutterViewId viewId = viewIdArg(args);
    QtWindow* win = m_views ? m_views->windowForView(viewId) : nullptr;
    if (!win) {
        logW(kPlatform) << "setSize: no window for view" << viewId;
        return errorEnvelope(QStringLiteral("NO_SUCH_WINDOW"),
                             QStringLiteral("The requested window does not exist."));
    }
    const double width = numberArg(args, QStringLiteral("width"), NAN);
    const double height = numberArg(args, QStringLiteral("height"), NAN);
    if (!std::isfinite(width) || !std::isfinite(height) || width <= 0.0 ||
        height <= 0.0 || width > kMaxWindowDimension || height > kMaxWindowDimension) {
        logW(kPlatform) << "setSize: invalid size" << width << "x" << height;
        return errorEnvelope(QStringLiteral("INVALID_ARGS"),
                             QStringLiteral("Window size must be positive and finite."));
    }
    logD(kPlatform) << "resizing view" << viewId << "to" << width << "x" << height;
    if (m_windows) {
        m_windows->resizeWindow(win, static_cast<int>(qRound(width)),
                                static_cast<int>(qRound(height)));
    }
    return successEnvelopeSize(win->width(), win->height());
}

QByteArray FlutterPlatformChannel::handleSetMinSize(const ChannelArgs& args) {
    const FlutterViewId viewId = viewIdArg(args);
    QtWindow* win = m_views ? m_views->windowForView(viewId) : nullptr;
    if (!win) {
        logW(kPlatform) << "setMinSize: no window for view" << viewId;
        return errorEnvelope(QStringLiteral("NO_SUCH_WINDOW"),
                             QStringLiteral("The requested window does not exist."));
    }
    const double width = numberArg(args, QStringLiteral("width"), NAN);
    const double height = numberArg(args, QStringLiteral("height"), NAN);
    if (!std::isfinite(width) || !std::isfinite(height) || width < 0.0 ||
        height < 0.0 || width > kMaxWindowDimension || height > kMaxWindowDimension) {
        logW(kPlatform) << "setMinSize: invalid size" << width << "x" << height;
        return errorEnvelope(QStringLiteral("INVALID_ARGS"),
                             QStringLiteral("Minimum size must be non-negative and finite."));
    }
    logD(kPlatform) << "setting minimum size of view" << viewId << "to"
                    << width << "x" << height;
    if (m_windows) {
        m_windows->setMinimumSize(win, static_cast<int>(qRound(width)),
                                  static_cast<int>(qRound(height)));
    }
    return successEnvelopeVoid();
}

QByteArray FlutterPlatformChannel::handleCenter(const ChannelArgs& args) {
    const FlutterViewId viewId = viewIdArg(args);
    QtWindow* win = m_views ? m_views->windowForView(viewId) : nullptr;
    if (!win) {
        logW(kPlatform) << "center: no window for view" << viewId;
        return errorEnvelope(QStringLiteral("NO_SUCH_WINDOW"),
                             QStringLiteral("The requested window does not exist."));
    }
    logD(kPlatform) << "centering view" << viewId;
    if (!m_windows || !m_windows->centerWindow(win)) {
        logW(kPlatform) << "center: no screen available";
        return errorEnvelope(QStringLiteral("NO_SCREEN"),
                             QStringLiteral("No screen is available."));
    }
    return successEnvelopeVoid();
}

QByteArray FlutterPlatformChannel::handleCreateWindow(const ChannelArgs& args) {
    const double width =
        numberArg(args, QStringLiteral("width"), static_cast<double>(kDefaultWindowWidth));
    const double height = numberArg(args, QStringLiteral("height"),
                                    static_cast<double>(kDefaultWindowHeight));
    const QString title =
        stringArg(args, QStringLiteral("title"), QStringLiteral("QFlutter Window"));
    if (!std::isfinite(width) || !std::isfinite(height)) {
        logW(kPlatform) << "createWindow: invalid size" << width << "x" << height;
        return errorEnvelope(QStringLiteral("INVALID_ARGS"),
                             QStringLiteral("Window size must be positive and finite."));
    }
    if (!m_views) {
        return errorEnvelope(QStringLiteral("NO_ENGINE"),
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
        return errorEnvelope(errorCode, errorMessage);
    }
    return successEnvelopeNumber(static_cast<double>(viewId));
}

QByteArray FlutterPlatformChannel::handleCloseWindow(const ChannelArgs& args) {
    if (!hasNumberArg(args, QStringLiteral("viewId"))) {
        logW(kPlatform) << "closeWindow: missing numeric viewId";
        return errorEnvelope(QStringLiteral("INVALID_ARGS"),
                             QStringLiteral("closeWindow requires a numeric viewId."));
    }
    const FlutterViewId viewId = viewIdArg(args);
    if (viewId == kImplicitViewId) {
        logW(kPlatform) << "closeWindow: refusing to close implicit view";
        return errorEnvelope(QStringLiteral("CANNOT_CLOSE_IMPLICIT"),
                             QStringLiteral("The implicit view cannot be closed."));
    }
    if (!m_views || !m_views->windowForView(viewId)) {
        logW(kPlatform) << "closeWindow: no window for view" << viewId;
        return errorEnvelope(QStringLiteral("NO_SUCH_WINDOW"),
                             QStringLiteral("The requested window does not exist."));
    }
    m_views->requestRemoveView(viewId);
    return successEnvelopeVoid();
}

void FlutterPlatformChannel::sendResponse(const FlutterPlatformMessage* message,
                                          const QByteArray& payload) {
    if (!m_engine || !message || !message->response_handle) return;
    m_engine->sendPlatformMessageResponse(
        message->response_handle,
        reinterpret_cast<const uint8_t*>(payload.constData()),
        static_cast<size_t>(payload.size()));
}

void FlutterPlatformChannel::sendEmptyResponse(const FlutterPlatformMessage* message) {
    if (!m_engine || !message || !message->response_handle) return;
    m_engine->sendPlatformMessageResponse(message->response_handle, nullptr, 0);
}
