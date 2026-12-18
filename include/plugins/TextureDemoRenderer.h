#pragma once

#include <QImage>
#include <QtGlobal>

/// Native demo content for the external-texture pipeline.
///
/// Paints a self-contained animated RGBA8888 frame with QPainter so the
/// TexturePlugin can prove Qt-native rasterization reaches Flutter's
/// `Texture` widget. The output is deterministic for a given
/// (width, height, timeSeconds, frameIndex) and uses a top-left origin
/// (row 0 is the top row), matching what the engine expects for an OpenGL
/// texture uploaded with glTexImage2D.
///
/// Returns a null QImage for invalid sizes.
QImage renderTextureDemoFrame(int width, int height, double timeSeconds,
                              quint64 frameIndex);
