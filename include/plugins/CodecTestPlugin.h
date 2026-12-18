#pragma once

#include "plugins/FlutterPlugin.h"

#include <QString>

/// Test plugin that serves a BasicMessageChannel-style echo channel encoded
/// with either StandardMessageCodec or JSONMessageCodec (one plugin instance
/// per channel): it decodes each incoming message and re-encodes the decoded
/// value as the reply, exercising both directions of the host codec.
///
/// Built-in instances:
///   - "qflutter/codec/standard"  -> StandardMessageCodec
///   - "qflutter/codec/json"      -> JSONMessageCodec
/// They pair with flutter_app/lib/codec_test_page.dart.
class CodecTestPlugin final : public FlutterPlugin {
public:
    enum class Codec {
        Standard,
        Json,
    };

    CodecTestPlugin(QString channel, Codec codec);
    ~CodecTestPlugin() override = default;

    QString channel() const override { return m_channel; }

    /// Decodes the message with this channel's codec, then encodes the decoded
    /// value back as the reply. Malformed payloads are logged and answered
    /// with a null reply.
    QByteArray handleMessage(const uint8_t* data, size_t length) override;

private:
    QString m_channel;
    Codec m_codec;
};
