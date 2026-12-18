#pragma once

#include <QByteArray>

#include <cstddef>
#include <cstdint>

/// Pure helpers for external texture frames: size validation and RGBA8888
/// repacking into the tightly packed layout expected by glTexImage2D.
namespace TextureFrame {

/// Largest accepted edge of an external texture (protects against absurd
/// allocations from malformed channel calls or buggy producers).
inline constexpr int kMaxDimension = 4096;

/// True when |width| x |height| is a valid texture size (1..kMaxDimension).
bool isValidSize(int width, int height);

/// Copies an RGBA8888 frame (4 bytes per pixel, row-major, top-left origin)
/// from |pixels| with stride |rowBytes| into a tightly packed buffer
/// (width * 4 bytes per row). Returns false for invalid sizes, a null buffer
/// or a stride smaller than width * 4; |out| is only modified on success.
bool packRgba(int width, int height, const uint8_t* pixels, size_t rowBytes,
              QByteArray* out);

}  // namespace TextureFrame
