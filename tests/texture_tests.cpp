#include "TextureFrame.h"
#include "plugins/TextureDemoRenderer.h"

#include <QByteArray>
#include <QGuiApplication>
#include <QImage>

#include <cstdint>
#include <cstdio>
#include <cstring>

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

void testSizeValidation() {
    CHECK(TextureFrame::isValidSize(1, 1));
    CHECK(TextureFrame::isValidSize(256, 256));
    CHECK(TextureFrame::isValidSize(TextureFrame::kMaxDimension, 16));
    CHECK(TextureFrame::isValidSize(16, TextureFrame::kMaxDimension));
    CHECK(!TextureFrame::isValidSize(0, 10));
    CHECK(!TextureFrame::isValidSize(10, 0));
    CHECK(!TextureFrame::isValidSize(-4, 10));
    CHECK(!TextureFrame::isValidSize(10, -4));
    CHECK(!TextureFrame::isValidSize(TextureFrame::kMaxDimension + 1, 10));
    CHECK(!TextureFrame::isValidSize(10, TextureFrame::kMaxDimension + 1));
}

void testPackTightFrame() {
    const int width = 3;
    const int height = 2;
    uint8_t pixels[width * height * 4];
    for (int i = 0; i < static_cast<int>(sizeof(pixels)); ++i) {
        pixels[i] = static_cast<uint8_t>(i * 7 + 1);
    }

    QByteArray packed;
    CHECK(TextureFrame::packRgba(width, height, pixels, width * 4, &packed));
    CHECK(packed.size() == static_cast<int>(sizeof(pixels)));
    CHECK(std::memcmp(packed.constData(), pixels, sizeof(pixels)) == 0);
}

void testPackStridedFrame() {
    const int width = 2;
    const int height = 3;
    const size_t tightRow = width * 4;
    const size_t stride = tightRow + 8;  // 8 bytes of padding per row
    uint8_t source[stride * height];
    std::memset(source, 0xEE, sizeof(source));
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            for (int c = 0; c < 4; ++c) {
                source[y * stride + x * 4 + c] =
                    static_cast<uint8_t>(y * 40 + x * 10 + c + 1);
            }
        }
    }

    QByteArray packed;
    CHECK(TextureFrame::packRgba(width, height, source, stride, &packed));
    CHECK(packed.size() == static_cast<int>(tightRow * height));
    for (int y = 0; y < height; ++y) {
        for (size_t b = 0; b < tightRow; ++b) {
            CHECK(packed.at(static_cast<int>(y * tightRow + b)) ==
                  static_cast<char>(source[y * stride + b]));
        }
    }
}

void testPackRejectsBadInput() {
    uint8_t pixels[16] = {};
    QByteArray packed("keep", 4);

    CHECK(!TextureFrame::packRgba(2, 2, nullptr, 8, &packed));
    CHECK(!TextureFrame::packRgba(2, 2, pixels, 7, &packed));   // stride too small
    CHECK(!TextureFrame::packRgba(0, 2, pixels, 8, &packed));
    CHECK(!TextureFrame::packRgba(2, 0, pixels, 8, &packed));
    CHECK(!TextureFrame::packRgba(-1, 2, pixels, 8, &packed));
    CHECK(!TextureFrame::packRgba(TextureFrame::kMaxDimension + 1, 1, pixels, 1u << 20,
                                  &packed));
    CHECK(!TextureFrame::packRgba(2, 2, pixels, 8, nullptr));
    // Failed calls must not touch the output buffer.
    CHECK(packed == QByteArray("keep", 4));
}

void testDemoFrameBasics() {
    const QImage frame = renderTextureDemoFrame(128, 96, 0.0, 0);
    CHECK(!frame.isNull());
    CHECK(frame.width() == 128);
    CHECK(frame.height() == 96);
    CHECK(frame.format() == QImage::Format_RGBA8888);

    // The demo is fully opaque (Flutter premultiplied alpha stays exact).
    bool opaque = true;
    for (int y = 0; y < frame.height() && opaque; ++y) {
        const uchar* line = frame.constScanLine(y);
        for (int x = 0; x < frame.width(); ++x) {
            if (line[x * 4 + 3] != 255) {
                opaque = false;
                break;
            }
        }
    }
    CHECK(opaque);

    // Not a flat fill: several distinct colors are present.
    const QRgb a = frame.pixel(0, 0);
    const QRgb b = frame.pixel(frame.width() / 2, frame.height() / 2);
    const QRgb c = frame.pixel(frame.width() - 1, frame.height() - 1);
    CHECK(!(a == b && b == c));
}

void testDemoFrameDeterminismAndAnimation() {
    const QImage first = renderTextureDemoFrame(160, 120, 1.25, 42);
    const QImage again = renderTextureDemoFrame(160, 120, 1.25, 42);
    CHECK(!first.isNull());
    CHECK(!again.isNull());
    CHECK(first == again);

    const QImage later = renderTextureDemoFrame(160, 120, 1.65, 43);
    CHECK(!later.isNull());
    int changedPixels = 0;
    for (int y = 0; y < first.height(); ++y) {
        const uchar* l1 = first.constScanLine(y);
        const uchar* l2 = later.constScanLine(y);
        for (int x = 0; x < first.width(); ++x) {
            if (std::memcmp(l1 + x * 4, l2 + x * 4, 4) != 0) ++changedPixels;
        }
    }
    CHECK(changedPixels > first.width() * first.height() / 10);

    // Time drives the animation even with the same frame index.
    const QImage moved = renderTextureDemoFrame(160, 120, 2.75, 42);
    CHECK(!(moved == first));
}

void testDemoFrameSizes() {
    CHECK(renderTextureDemoFrame(0, 64, 0.0, 0).isNull());
    CHECK(renderTextureDemoFrame(64, 0, 0.0, 0).isNull());
    CHECK(renderTextureDemoFrame(-8, 64, 0.0, 0).isNull());
    CHECK(renderTextureDemoFrame(TextureFrame::kMaxDimension + 1, 8, 0.0, 0).isNull());

    const QImage tiny = renderTextureDemoFrame(16, 16, 0.4, 3);
    CHECK(!tiny.isNull());
    CHECK(tiny.width() == 16 && tiny.height() == 16);
    CHECK(tiny.format() == QImage::Format_RGBA8888);

    const QImage square = renderTextureDemoFrame(192, 192, 0.4, 3);
    CHECK(!square.isNull());
    CHECK(square.width() == 192 && square.height() == 192);

    const QImage wide = renderTextureDemoFrame(320, 180, 0.4, 3);
    CHECK(!wide.isNull());
    CHECK(wide.width() == 320 && wide.height() == 180);
}

}  // namespace

int main(int argc, char** argv) {
    // QPainter::drawText needs the font database; the offscreen platform keeps
    // the test independent of a visible desktop session.
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);

    testSizeValidation();
    testPackTightFrame();
    testPackStridedFrame();
    testPackRejectsBadInput();
    testDemoFrameBasics();
    testDemoFrameDeterminismAndAnimation();
    testDemoFrameSizes();

    std::printf("%d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
