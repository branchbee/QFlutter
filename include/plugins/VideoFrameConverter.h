#pragma once

#include <QByteArray>
#include <QImage>
#include <QString>
#include <QVideoFrame>
#include <QtGlobal>

/// Options for turning a decoded frame into a tightly packed RGBA8888 buffer.
struct VideoConvertOptions {
    /// When > 0 and the source is wider, downscale to this width (aspect kept).
    /// 0 keeps the native frame size.
    int maxWidth = 0;
    /// Rotate pixels clockwise according to the frame's rotation metadata.
    /// Off by default: the session only reports `rotation` and Dart applies
    /// the rotation inside the layout (RotatedBox), which costs nothing.
    bool applyRotation = false;
    /// Rotation metadata used by convertImage() when |applyRotation| is set
    /// (convert() always reads the rotation from the QVideoFrame itself).
    int rotationDegrees = 0;
};

struct VideoConvertResult {
    QByteArray rgba;      ///< tightly packed RGBA8888, width * height * 4 bytes
    int width = 0;        ///< output width in pixels
    int height = 0;       ///< output height in pixels
    int rotation = 0;     ///< frame rotation metadata: 0 / 90 / 180 / 270
    bool rotated = false; ///< true when applyRotation changed the pixel layout
    qint64 micros = 0;    ///< wall-clock conversion time (>= 0)
    QString error;        ///< non-empty when ok() is false

    bool ok() const { return width > 0 && height > 0 && !rgba.isEmpty() && error.isEmpty(); }
};

/// Stateless frame -> RGBA8888 conversion used by VideoSession before handing
/// pixels to TextureManager::submitRgbaFrame(). Pure QImage/QVideoFrame logic
/// so it can be exercised by qflutter_video_tests without a video backend.
class VideoFrameConverter {
public:
    /// Converts a decoded video frame. The frame's rotation metadata is
    /// reported in the result; pixels are only rotated when
    /// |options.applyRotation| is set.
    static VideoConvertResult convert(const QVideoFrame& frame,
                                      const VideoConvertOptions& options = {});

    /// Converts an arbitrary QImage (any format, including padded scanlines)
    /// into packed RGBA8888.
    static VideoConvertResult convertImage(const QImage& image,
                                           const VideoConvertOptions& options = {});

    /// Packs |image| into a tight RGBA8888 buffer (w * h * 4 bytes) regardless
    /// of its source format. Returns an empty buffer for a null/empty image.
    static QByteArray packRgba(const QImage& image, int* widthOut = nullptr,
                               int* heightOut = nullptr);
};
