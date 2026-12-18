#include "TextureFrame.h"

#include <cstring>

namespace TextureFrame {

bool isValidSize(int width, int height) {
    return width > 0 && height > 0 && width <= kMaxDimension && height <= kMaxDimension;
}

bool packRgba(int width, int height, const uint8_t* pixels, size_t rowBytes,
              QByteArray* out) {
    if (!out || !pixels || !isValidSize(width, height)) return false;
    const size_t tightRow = static_cast<size_t>(width) * 4;
    if (rowBytes < tightRow) return false;

    const size_t total = tightRow * static_cast<size_t>(height);
    if (total == 0) return false;

    QByteArray packed;
    packed.resize(static_cast<qsizetype>(total));
    char* dst = packed.data();
    if (rowBytes == tightRow) {
        std::memcpy(dst, pixels, total);
    } else {
        for (int y = 0; y < height; ++y) {
            std::memcpy(dst + static_cast<size_t>(y) * tightRow,
                        pixels + static_cast<size_t>(y) * rowBytes, tightRow);
        }
    }
    *out = std::move(packed);
    return true;
}

}  // namespace TextureFrame
