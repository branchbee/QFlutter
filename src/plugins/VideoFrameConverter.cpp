#include "plugins/VideoFrameConverter.h"

#include <QElapsedTimer>
#include <QTransform>

#include <algorithm>
#include <cstring>

namespace {

QByteArray packPackedImage(const QImage& image) {
    const int w = image.width();
    const int h = image.height();
    if (w <= 0 || h <= 0) return {};
    const qsizetype rowBytes = static_cast<qsizetype>(w) * 4;
    QByteArray out;
    out.resize(rowBytes * h);
    char* dst = out.data();
    for (int y = 0; y < h; ++y) {
        std::memcpy(dst + static_cast<qsizetype>(y) * rowBytes, image.constScanLine(y),
                    static_cast<size_t>(rowBytes));
    }
    return out;
}

QImage prepareImage(const QImage& source, const VideoConvertOptions& options) {
    QImage img = source;
    if (img.format() != QImage::Format_RGBA8888) {
        img = img.convertToFormat(QImage::Format_RGBA8888);
    }
    if (options.maxWidth > 0 && img.width() > options.maxWidth) {
        img = img.scaledToWidth(options.maxWidth, Qt::SmoothTransformation);
    }
    return img;
}

}  // namespace

QByteArray VideoFrameConverter::packRgba(const QImage& image, int* widthOut, int* heightOut) {
    if (widthOut) *widthOut = 0;
    if (heightOut) *heightOut = 0;
    if (image.isNull() || image.width() <= 0 || image.height() <= 0) return {};
    const QImage prepared = prepareImage(image, VideoConvertOptions{});
    if (prepared.isNull()) return {};
    if (widthOut) *widthOut = prepared.width();
    if (heightOut) *heightOut = prepared.height();
    return packPackedImage(prepared);
}

VideoConvertResult VideoFrameConverter::convertImage(const QImage& image,
                                                     const VideoConvertOptions& options) {
    QElapsedTimer timer;
    timer.start();
    VideoConvertResult result;
    if (image.isNull() || image.width() <= 0 || image.height() <= 0) {
        result.error = QStringLiteral("Cannot convert an empty image.");
        result.micros = timer.nsecsElapsed() / 1000;
        return result;
    }
    QImage img = prepareImage(image, options);
    if (img.isNull()) {
        result.error = QStringLiteral("Image conversion failed.");
        result.micros = timer.nsecsElapsed() / 1000;
        return result;
    }
    result.rotation = ((options.rotationDegrees / 90) % 4 + 4) % 4 * 90;
    if (options.applyRotation && result.rotation != 0) {
        // Clockwise rotation in screen coordinates (y down).
        img = img.transformed(QTransform().rotate(static_cast<double>(result.rotation)));
        result.rotated = true;
    }
    result.rgba = packPackedImage(img);
    result.width = img.width();
    result.height = img.height();
    result.micros = timer.nsecsElapsed() / 1000;
    if (result.rgba.isEmpty()) {
        result.error = QStringLiteral("Failed to pack RGBA pixels.");
    }
    return result;
}

VideoConvertResult VideoFrameConverter::convert(const QVideoFrame& frame,
                                                const VideoConvertOptions& options) {
    QElapsedTimer timer;
    timer.start();
    VideoConvertResult result;
    result.rotation = static_cast<int>(frame.rotation());
    if (!frame.isValid() || frame.width() <= 0 || frame.height() <= 0) {
        result.error = QStringLiteral("Cannot convert an invalid video frame.");
        result.micros = timer.nsecsElapsed() / 1000;
        return result;
    }

    const QImage raw = frame.toImage();
    if (raw.isNull() || raw.width() <= 0 || raw.height() <= 0) {
        result.error = QStringLiteral("Failed to map the video frame to an image.");
        result.micros = timer.nsecsElapsed() / 1000;
        return result;
    }

    QImage img = prepareImage(raw, options);
    if (img.isNull()) {
        result.error = QStringLiteral("Image conversion failed.");
        result.micros = timer.nsecsElapsed() / 1000;
        return result;
    }
    if (options.applyRotation && result.rotation != 0) {
        const int turns = ((result.rotation / 90) % 4 + 4) % 4;
        img = img.transformed(QTransform().rotate(90.0 * turns));
        result.rotated = turns != 0;
    }
    result.rgba = packPackedImage(img);
    result.width = img.width();
    result.height = img.height();
    result.micros = timer.nsecsElapsed() / 1000;
    if (result.rgba.isEmpty()) {
        result.error = QStringLiteral("Failed to pack RGBA pixels.");
    }
    return result;
}
