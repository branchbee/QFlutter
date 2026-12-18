#include "plugins/VideoFrameConverter.h"
#include "plugins/VideoPacing.h"

#include <QColor>
#include <QGuiApplication>
#include <QImage>
#include <QVideoFrame>

#include <cmath>
#include <cstdio>
#include <limits>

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

QImage makeColorImage(int width, int height, QImage::Format format = QImage::Format_ARGB32) {
    QImage image(width, height, format);
    image.fill(Qt::black);
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            const int r = (x * 37 + y * 11 + 10) & 0xFF;
            const int g = (x * 19 + y * 53 + 20) & 0xFF;
            const int b = (x * 7 + y * 29 + 30) & 0xFF;
            const int a = (x + y) % 2 == 0 ? 255 : 40 + ((x * 3 + y * 5) % 200);
            image.setPixelColor(x, y, QColor(r, g, b, a));
        }
    }
    return image;
}

void expectRgbaAt(const QByteArray& rgba, int width, int x, int y, const QColor& expected) {
    const qsizetype offset = (static_cast<qsizetype>(y) * width + x) * 4;
    const uchar* p = reinterpret_cast<const uchar*>(rgba.constData()) + offset;
    CHECK(p[0] == static_cast<uchar>(expected.red()));
    CHECK(p[1] == static_cast<uchar>(expected.green()));
    CHECK(p[2] == static_cast<uchar>(expected.blue()));
    CHECK(p[3] == static_cast<uchar>(expected.alpha()));
}

void testFramePacer() {
    VideoPacing::FramePacer pacer;
    CHECK(!pacer.hasLastStartTime());
    CHECK(pacer.lastStartTimeUs() == 0);

    CHECK(pacer.accept(0));               // first timestamp 0 must pass
    CHECK(pacer.hasLastStartTime());
    CHECK(pacer.lastStartTimeUs() == 0);
    CHECK(!pacer.accept(0));              // duplicate
    CHECK(!pacer.accept(0));              // still duplicate
    CHECK(pacer.accept(33333));           // next frame
    CHECK(pacer.lastStartTimeUs() == 33333);
    CHECK(!pacer.accept(33333));
    CHECK(pacer.accept(66666));
    CHECK(pacer.lastStartTimeUs() == 66666);

    // Negative timestamps mean "unknown": always accepted and never recorded.
    CHECK(pacer.accept(-1));
    CHECK(pacer.accept(-1));
    CHECK(pacer.lastStartTimeUs() == 66666);
    CHECK(!pacer.accept(66666));

    pacer.reset();
    CHECK(!pacer.hasLastStartTime());
    CHECK(pacer.lastStartTimeUs() == 0);
    CHECK(pacer.accept(66666));           // accepted again after reset
    CHECK(!pacer.accept(66666));
    CHECK(pacer.accept(0));               // backwards seek to 0 after reset
    CHECK(!pacer.accept(0));
}

void testClamps() {
    const double nan = std::numeric_limits<double>::quiet_NaN();
    const double inf = std::numeric_limits<double>::infinity();

    CHECK(VideoPacing::clampVolume(0.5) == 0.5);
    CHECK(VideoPacing::clampVolume(-0.5) == 0.0);
    CHECK(VideoPacing::clampVolume(1.5) == 1.0);
    CHECK(VideoPacing::clampVolume(0.0) == 0.0);
    CHECK(VideoPacing::clampVolume(1.0) == 1.0);
    CHECK(VideoPacing::clampVolume(nan) == VideoPacing::kDefaultVolume);
    CHECK(VideoPacing::clampVolume(inf) == VideoPacing::kDefaultVolume);
    CHECK(VideoPacing::clampVolume(nan, 0.3) == 0.3);
    CHECK(VideoPacing::clampVolume(nan, 5.0) == 1.0);
    CHECK(VideoPacing::clampVolume(nan, nan) == VideoPacing::kDefaultVolume);

    CHECK(VideoPacing::clampRate(1.0) == 1.0);
    CHECK(VideoPacing::clampRate(0.5) == 0.5);
    CHECK(VideoPacing::clampRate(4.0) == 4.0);
    CHECK(VideoPacing::clampRate(0.25) == 0.25);
    CHECK(VideoPacing::clampRate(0.1) == 0.25);
    CHECK(VideoPacing::clampRate(10.0) == 4.0);
    CHECK(VideoPacing::clampRate(nan) == 1.0);
    CHECK(VideoPacing::clampRate(-inf) == 1.0);
    CHECK(VideoPacing::clampRate(2.0) == 2.0);

    CHECK(VideoPacing::clampSeekMs(5000, 10000) == 5000);
    CHECK(VideoPacing::clampSeekMs(-1, 10000) == 0);
    CHECK(VideoPacing::clampSeekMs(-500, 10000) == 0);
    CHECK(VideoPacing::clampSeekMs(0, 10000) == 0);
    CHECK(VideoPacing::clampSeekMs(10000, 10000) == 10000);
    CHECK(VideoPacing::clampSeekMs(20000, 10000) == 10000);
    // Unknown duration: only the lower bound is enforced.
    CHECK(VideoPacing::clampSeekMs(5000, 0) == 5000);
    CHECK(VideoPacing::clampSeekMs(-5, 0) == 0);
    CHECK(VideoPacing::clampSeekMs(5000, -1) == 5000);
    CHECK(VideoPacing::clampSeekMs(0, 0) == 0);
}

void testPackRgba() {
    int width = -1;
    int height = -1;
    CHECK(VideoFrameConverter::packRgba(QImage(), &width, &height).isEmpty());
    CHECK(width == 0 && height == 0);

    // ARGB32 (straight alpha) must map channels R,G,B,A correctly.
    const QImage argb = makeColorImage(4, 3, QImage::Format_ARGB32);
    const QByteArray packedArgb = VideoFrameConverter::packRgba(argb, &width, &height);
    CHECK(packedArgb.size() == 4 * 3 * 4);
    CHECK(width == 4 && height == 3);
    for (int y = 0; y < 3; ++y) {
        for (int x = 0; x < 4; ++x) {
            expectRgbaAt(packedArgb, 4, x, y, argb.pixelColor(x, y));
        }
    }

    // Already RGBA8888: exact bytes pass through.
    const QImage rgba = makeColorImage(5, 2, QImage::Format_RGBA8888);
    const QByteArray packed = VideoFrameConverter::packRgba(rgba, &width, &height);
    CHECK(packed.size() == 5 * 2 * 4);
    CHECK(width == 5 && height == 2);
    for (int y = 0; y < 2; ++y) {
        for (int x = 0; x < 5; ++x) {
            expectRgbaAt(packed, 5, x, y, rgba.pixelColor(x, y));
        }
    }

    // RGB888 rows are padded to 4 bytes; the packed output must drop padding.
    const QImage rgb888 = makeColorImage(5, 3, QImage::Format_RGB888);
    CHECK(rgb888.bytesPerLine() != 5 * 4);  // sanity: source has padding
    const QByteArray packed888 = VideoFrameConverter::packRgba(rgb888, &width, &height);
    CHECK(packed888.size() == 5 * 3 * 4);
    CHECK(width == 5 && height == 3);
    for (int y = 0; y < 3; ++y) {
        for (int x = 0; x < 5; ++x) {
            const QColor c = rgb888.pixelColor(x, y);
            const QColor opaque(c.red(), c.green(), c.blue(), 255);
            expectRgbaAt(packed888, 5, x, y, opaque);
        }
    }

    // Indexed / grayscale sources still convert.
    QImage gray(3, 2, QImage::Format_Grayscale8);
    gray.fill(128);
    const QByteArray packedGray = VideoFrameConverter::packRgba(gray, &width, &height);
    CHECK(packedGray.size() == 3 * 2 * 4);
    CHECK(static_cast<uchar>(packedGray[0]) == 128);
    CHECK(static_cast<uchar>(packedGray[1]) == 128);
    CHECK(static_cast<uchar>(packedGray[2]) == 128);
    CHECK(static_cast<uchar>(packedGray[3]) == 255);
}

void testConvertImageChannelsAndSizes() {
    // Copy of pack semantics through convertImage() for odd widths (5x3, 7x1).
    for (const int w : {1, 3, 5, 7, 17}) {
        const QImage source = makeColorImage(w, 3, QImage::Format_ARGB32);
        const VideoConvertResult result = VideoFrameConverter::convertImage(source);
        CHECK(result.ok());
        CHECK(result.error.isEmpty());
        CHECK(result.width == w);
        CHECK(result.height == 3);
        CHECK(result.rotation == 0);
        CHECK(!result.rotated);
        CHECK(result.micros >= 0);
        CHECK(result.rgba.size() == w * 3 * 4);
        if (result.rgba.size() == w * 3 * 4) {
            for (int x = 0; x < w; ++x) {
                expectRgbaAt(result.rgba, w, x, 1, source.pixelColor(x, 1));
            }
        }
    }

    // A 1x1 solid red image: exact bytes.
    QImage red(1, 1, QImage::Format_ARGB32);
    red.fill(QColor(255, 0, 0, 255));
    const VideoConvertResult redResult = VideoFrameConverter::convertImage(red);
    CHECK(redResult.ok());
    CHECK(redResult.rgba.size() == 4);
    CHECK(static_cast<uchar>(redResult.rgba[0]) == 255);
    CHECK(static_cast<uchar>(redResult.rgba[1]) == 0);
    CHECK(static_cast<uchar>(redResult.rgba[2]) == 0);
    CHECK(static_cast<uchar>(redResult.rgba[3]) == 255);
}

void testScaling() {
    const QImage wide = makeColorImage(800, 400, QImage::Format_RGBA8888);
    VideoConvertOptions options;
    options.maxWidth = 200;
    const VideoConvertResult scaled = VideoFrameConverter::convertImage(wide, options);
    CHECK(scaled.ok());
    CHECK(scaled.width == 200);
    CHECK(scaled.height == 100);
    CHECK(scaled.rgba.size() == 200 * 100 * 4);

    // Smaller sources are never upscaled.
    const QImage small = makeColorImage(100, 50, QImage::Format_RGBA8888);
    const VideoConvertResult notScaled = VideoFrameConverter::convertImage(small, options);
    CHECK(notScaled.ok());
    CHECK(notScaled.width == 100);
    CHECK(notScaled.height == 50);

    // maxWidth = 0 keeps native size; exact-width source stays unchanged.
    VideoConvertOptions noScale;
    const VideoConvertResult native = VideoFrameConverter::convertImage(small, noScale);
    CHECK(native.width == 100 && native.height == 50);
    options.maxWidth = 100;
    const VideoConvertResult equal = VideoFrameConverter::convertImage(small, options);
    CHECK(equal.width == 100 && equal.height == 50);

    // Scaled output keeps the aspect ratio for odd sizes.
    const QImage tall = makeColorImage(333, 999, QImage::Format_RGBA8888);
    options.maxWidth = 111;
    const VideoConvertResult tallScaled = VideoFrameConverter::convertImage(tall, options);
    CHECK(tallScaled.ok());
    CHECK(tallScaled.width == 111);
    CHECK(tallScaled.height == 333);
}

void testRotation() {
    QImage gradient(2, 1, QImage::Format_RGBA8888);
    gradient.setPixelColor(0, 0, QColor(255, 0, 0, 255));   // left: red
    gradient.setPixelColor(1, 0, QColor(0, 0, 255, 255));   // right: blue

    // Without applyRotation the rotation is reported only.
    VideoConvertOptions reportOnly;
    reportOnly.rotationDegrees = 90;
    const VideoConvertResult plain = VideoFrameConverter::convertImage(gradient, reportOnly);
    CHECK(plain.ok());
    CHECK(plain.rotation == 90);
    CHECK(!plain.rotated);
    CHECK(plain.width == 2 && plain.height == 1);
    expectRgbaAt(plain.rgba, 2, 0, 0, QColor(255, 0, 0, 255));
    expectRgbaAt(plain.rgba, 2, 1, 0, QColor(0, 0, 255, 255));

    // Clockwise 90: 2x1 red|blue becomes 1x2 with red on top, blue below.
    VideoConvertOptions rotate90;
    rotate90.applyRotation = true;
    rotate90.rotationDegrees = 90;
    const VideoConvertResult cw = VideoFrameConverter::convertImage(gradient, rotate90);
    CHECK(cw.ok());
    CHECK(cw.rotation == 90);
    CHECK(cw.rotated);
    CHECK(cw.width == 1 && cw.height == 2);
    CHECK(cw.rgba.size() == 1 * 2 * 4);
    expectRgbaAt(cw.rgba, 1, 0, 0, QColor(255, 0, 0, 255));
    expectRgbaAt(cw.rgba, 1, 0, 1, QColor(0, 0, 255, 255));

    // Clockwise 180: red and blue swap places.
    VideoConvertOptions rotate180;
    rotate180.applyRotation = true;
    rotate180.rotationDegrees = 180;
    const VideoConvertResult half = VideoFrameConverter::convertImage(gradient, rotate180);
    CHECK(half.ok());
    CHECK(half.rotation == 180);
    CHECK(half.rotated);
    CHECK(half.width == 2 && half.height == 1);
    expectRgbaAt(half.rgba, 2, 0, 0, QColor(0, 0, 255, 255));
    expectRgbaAt(half.rgba, 2, 1, 0, QColor(255, 0, 0, 255));

    // Clockwise 270: 1x2 with blue on top, red below.
    VideoConvertOptions rotate270;
    rotate270.applyRotation = true;
    rotate270.rotationDegrees = 270;
    const VideoConvertResult ccw = VideoFrameConverter::convertImage(gradient, rotate270);
    CHECK(ccw.ok());
    CHECK(ccw.rotation == 270);
    CHECK(ccw.rotated);
    CHECK(ccw.width == 1 && ccw.height == 2);
    expectRgbaAt(ccw.rgba, 1, 0, 0, QColor(0, 0, 255, 255));
    expectRgbaAt(ccw.rgba, 1, 0, 1, QColor(255, 0, 0, 255));

    // Rotation values are normalized to 0/90/180/270.
    VideoConvertOptions odd;
    odd.applyRotation = true;
    odd.rotationDegrees = 450;
    const VideoConvertResult norm = VideoFrameConverter::convertImage(gradient, odd);
    CHECK(norm.rotation == 90);
    CHECK(norm.width == 1 && norm.height == 2);

    // Rotation combined with downscaling.
    const QImage big = makeColorImage(64, 32, QImage::Format_RGBA8888);
    VideoConvertOptions combo;
    combo.applyRotation = true;
    combo.rotationDegrees = 90;
    combo.maxWidth = 32;
    const VideoConvertResult comboResult = VideoFrameConverter::convertImage(big, combo);
    CHECK(comboResult.ok());
    // Scaling happens before rotation: 64x32 -> 32x16 -> rotated 16x32.
    CHECK(comboResult.width == 16);
    CHECK(comboResult.height == 32);
    CHECK(comboResult.rotated);
}

void testInvalidImages() {
    const VideoConvertResult empty = VideoFrameConverter::convertImage(QImage());
    CHECK(!empty.ok());
    CHECK(!empty.error.isEmpty());
    CHECK(empty.rgba.isEmpty());
    CHECK(empty.width == 0 && empty.height == 0);
    CHECK(empty.micros >= 0);

    const VideoConvertResult emptyFrame = VideoFrameConverter::convert(QVideoFrame());
    CHECK(!emptyFrame.ok());
    CHECK(!emptyFrame.error.isEmpty());
    CHECK(emptyFrame.micros >= 0);
}

void testVideoFrameConversion() {
    QImage source(2, 1, QImage::Format_RGBA8888);
    source.setPixelColor(0, 0, QColor(255, 0, 0, 255));
    source.setPixelColor(1, 0, QColor(0, 0, 255, 255));

    QVideoFrame frame(source);
    CHECK(frame.isValid());
    CHECK(frame.width() == 2);
    CHECK(frame.height() == 1);

    const VideoConvertResult plain = VideoFrameConverter::convert(frame);
    CHECK(plain.ok());
    CHECK(plain.width == 2 && plain.height == 1);
    CHECK(plain.rotation == 0);
    CHECK(!plain.rotated);
    CHECK(plain.rgba.size() == 2 * 1 * 4);
    expectRgbaAt(plain.rgba, 2, 0, 0, QColor(255, 0, 0, 255));
    expectRgbaAt(plain.rgba, 2, 1, 0, QColor(0, 0, 255, 255));
    CHECK(plain.micros >= 0);

    frame.setRotation(QtVideo::Rotation::Clockwise90);
    CHECK(frame.rotation() == QtVideo::Rotation::Clockwise90);

    // Default: rotation is reported, pixels stay raw (Dart rotates in layout).
    const VideoConvertResult raw = VideoFrameConverter::convert(frame);
    CHECK(raw.ok());
    CHECK(raw.rotation == 90);
    CHECK(!raw.rotated);
    CHECK(raw.width == 2 && raw.height == 1);
    expectRgbaAt(raw.rgba, 2, 0, 0, QColor(255, 0, 0, 255));
    expectRgbaAt(raw.rgba, 2, 1, 0, QColor(0, 0, 255, 255));

    // applyRotation rotates the pixels and swaps the dimensions.
    VideoConvertOptions rotate;
    rotate.applyRotation = true;
    const VideoConvertResult rotated = VideoFrameConverter::convert(frame, rotate);
    CHECK(rotated.ok());
    CHECK(rotated.rotation == 90);
    CHECK(rotated.rotated);
    CHECK(rotated.width == 1 && rotated.height == 2);
    expectRgbaAt(rotated.rgba, 1, 0, 0, QColor(255, 0, 0, 255));
    expectRgbaAt(rotated.rgba, 1, 0, 1, QColor(0, 0, 255, 255));

    frame.setRotation(QtVideo::Rotation::Clockwise180);
    const VideoConvertResult report180 = VideoFrameConverter::convert(frame);
    CHECK(report180.ok());
    CHECK(report180.rotation == 180);
    CHECK(!report180.rotated);
    CHECK(report180.width == 2 && report180.height == 1);

    // Frame + maxWidth scaling.
    QImage wide(40, 20, QImage::Format_RGBA8888);
    wide.fill(QColor(12, 34, 56, 255));
    QVideoFrame wideFrame(wide);
    VideoConvertOptions scaledOptions;
    scaledOptions.maxWidth = 10;
    const VideoConvertResult scaled = VideoFrameConverter::convert(wideFrame, scaledOptions);
    CHECK(scaled.ok());
    CHECK(scaled.width == 10 && scaled.height == 5);
    CHECK(scaled.rgba.size() == 10 * 5 * 4);
    expectRgbaAt(scaled.rgba, 10, 5, 2, QColor(12, 34, 56, 255));
}

}  // namespace

int main(int argc, char** argv) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);

    testFramePacer();
    testClamps();
    testPackRgba();
    testConvertImageChannelsAndSizes();
    testScaling();
    testRotation();
    testInvalidImages();
    testVideoFrameConversion();

    std::printf("%d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
