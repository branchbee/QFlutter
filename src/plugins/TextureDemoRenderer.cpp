#include "plugins/TextureDemoRenderer.h"

#include "TextureFrame.h"

#include <QColor>
#include <QConicalGradient>
#include <QCoreApplication>
#include <QFont>
#include <QGuiApplication>
#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QPointF>
#include <QRadialGradient>
#include <QRectF>
#include <QString>

#include <algorithm>
#include <cmath>

namespace {

constexpr double kPi = 3.14159265358979323846;

bool textRenderingAvailable() {
    // QPainter::drawText needs the font database, which only exists once a
    // QGuiApplication is alive (unit tests may run on QCoreApplication).
    return qobject_cast<QGuiApplication*>(QCoreApplication::instance()) != nullptr;
}

}  // namespace

QImage renderTextureDemoFrame(int width, int height, double timeSeconds,
                              quint64 frameIndex) {
    if (!TextureFrame::isValidSize(width, height)) return {};

    QImage image(width, height, QImage::Format_RGBA8888);
    if (image.isNull()) return {};

    const qreal w = static_cast<qreal>(width);
    const qreal h = static_cast<qreal>(height);
    const qreal s = std::min(w, h);
    const double t = timeSeconds;

    QPainter painter(&image);
    if (!painter.isActive()) return {};
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setRenderHint(QPainter::TextAntialiasing, true);

    // Opaque backdrop: deep navy to violet.
    QLinearGradient backdrop(0, 0, w, h);
    backdrop.setColorAt(0.0, QColor(0x0b, 0x10, 0x26));
    backdrop.setColorAt(0.55, QColor(0x19, 0x16, 0x3d));
    backdrop.setColorAt(1.0, QColor(0x2a, 0x12, 0x45));
    painter.fillRect(QRectF(0, 0, w, h), backdrop);

    // Slowly drifting diagonal grid for a sense of motion in the background.
    const qreal gridStep = std::max<qreal>(12.0, s / 9.0);
    const qreal gridShift = std::fmod(t * 10.0, gridStep);
    painter.setPen(QPen(QColor(255, 255, 255, 16), 1.0));
    for (qreal x = -h + gridShift; x < w + h; x += gridStep) {
        painter.drawLine(QPointF(x, 0), QPointF(x + h, h));
    }

    const QPointF center(w * 0.5, h * 0.5);
    const qreal radius = s * 0.32;

    // Soft pulsing halo behind the ring.
    const qreal haloPulse = 0.5 + 0.5 * std::sin(t * 2.0);
    QRadialGradient halo(center, radius * (1.55 + 0.10 * haloPulse));
    halo.setColorAt(0.0, QColor(99, 102, 241, 70));
    halo.setColorAt(0.6, QColor(56, 189, 248, 28));
    halo.setColorAt(1.0, QColor(56, 189, 248, 0));
    painter.setPen(Qt::NoPen);
    painter.setBrush(halo);
    painter.drawEllipse(center, radius * 1.55, radius * 1.55);

    // Rotating neon sweep confined to a ring (odd-even path).
    QConicalGradient sweep(center, -std::fmod(t * 75.0, 360.0));
    sweep.setColorAt(0.00, QColor(34, 211, 238, 0));
    sweep.setColorAt(0.16, QColor(34, 211, 238, 215));
    sweep.setColorAt(0.32, QColor(34, 211, 238, 0));
    sweep.setColorAt(0.55, QColor(244, 114, 182, 0));
    sweep.setColorAt(0.72, QColor(244, 114, 182, 205));
    sweep.setColorAt(0.88, QColor(244, 114, 182, 0));
    sweep.setColorAt(1.00, QColor(34, 211, 238, 0));
    QPainterPath ring;
    ring.setFillRule(Qt::OddEvenFill);
    ring.addEllipse(center, radius, radius);
    ring.addEllipse(center, radius * 0.74, radius * 0.74);
    painter.fillPath(ring, sweep);

    // Dim inner ring outline.
    painter.setBrush(Qt::NoBrush);
    painter.setPen(QPen(QColor(148, 163, 184, 110), std::max<qreal>(1.0, s * 0.008)));
    painter.drawEllipse(center, radius * 0.74, radius * 0.74);

    // Three orbiting beads on the ring.
    const QColor beadColors[3] = {
        QColor(34, 211, 238),   // cyan
        QColor(244, 114, 182),  // pink
        QColor(250, 204, 21),   // amber
    };
    const qreal beadRadius = std::max<qreal>(2.0, s * 0.045);
    for (int i = 0; i < 3; ++i) {
        const double angle = t * 1.6 + i * (2.0 * kPi / 3.0);
        const QPointF p = center + QPointF(std::cos(angle), std::sin(angle)) * (radius * 0.87);
        QRadialGradient glow(p, beadRadius * 3.2);
        QColor glowColor = beadColors[i];
        glowColor.setAlpha(170);
        glow.setColorAt(0.0, glowColor);
        glowColor.setAlpha(0);
        glow.setColorAt(1.0, glowColor);
        painter.setPen(Qt::NoPen);
        painter.setBrush(glow);
        painter.drawEllipse(p, beadRadius * 3.2, beadRadius * 3.2);
        painter.setBrush(beadColors[i]);
        painter.drawEllipse(p, beadRadius, beadRadius);
    }

    // Pulsing core in the middle.
    const qreal corePulse = 0.5 + 0.5 * std::sin(t * 3.0);
    QRadialGradient core(center, radius * 0.62);
    core.setColorAt(0.0, QColor(255, 255, 255, 240));
    core.setColorAt(0.35, QColor(125, 211, 252, 205));
    core.setColorAt(1.0, QColor(125, 211, 252, 0));
    painter.setPen(Qt::NoPen);
    painter.setBrush(core);
    const qreal coreRadius = radius * (0.40 + 0.05 * corePulse);
    painter.drawEllipse(center, coreRadius, coreRadius);

    // A scan line sweeping top -> bottom adds obvious per-frame change.
    const qreal scanY = std::fmod(t * 0.28, 1.0) * h;
    QLinearGradient scan(0, 0, w, 0);
    scan.setColorAt(0.0, QColor(125, 211, 252, 0));
    scan.setColorAt(0.5, QColor(125, 211, 252, 110));
    scan.setColorAt(1.0, QColor(125, 211, 252, 0));
    painter.setPen(QPen(QBrush(scan), std::max<qreal>(1.0, s * 0.012)));
    painter.drawLine(QPointF(0, scanY), QPointF(w, scanY));

    // Native QPainter text: proves Qt font rasterization reaches Flutter too.
    if (textRenderingAvailable()) {
        const qreal margin = std::max<qreal>(6.0, s * 0.07);
        QFont titleFont = painter.font();
        titleFont.setBold(true);
        titleFont.setPixelSize(std::max(10, static_cast<int>(std::lround(s * 0.072))));
        painter.setFont(titleFont);
        painter.setPen(QColor(255, 255, 255, 235));
        painter.drawText(QRectF(margin, margin, w - 2 * margin, s * 0.16),
                         Qt::AlignLeft | Qt::AlignVCenter,
                         QStringLiteral("Qt Native Texture"));

        QFont infoFont = painter.font();
        infoFont.setBold(false);
        infoFont.setPixelSize(std::max(8, static_cast<int>(std::lround(s * 0.052))));
        painter.setFont(infoFont);
        painter.setPen(QColor(165, 225, 255, 225));
        const QString info = QStringLiteral("frame %1  |  %2 s")
                                 .arg(frameIndex, 6, 10, QLatin1Char('0'))
                                 .arg(t, 0, 'f', 2);
        painter.drawText(QRectF(margin, h - margin - s * 0.12, w - 2 * margin, s * 0.12),
                         Qt::AlignLeft | Qt::AlignVCenter, info);

        // Small "RGBA8888" badge in the bottom-right corner.
        painter.setPen(QColor(255, 255, 255, 140));
        QFont badgeFont = infoFont;
        badgeFont.setPixelSize(std::max(7, static_cast<int>(std::lround(s * 0.042))));
        painter.setFont(badgeFont);
        painter.drawText(QRectF(margin, h - margin - s * 0.12, w - 2 * margin, s * 0.12),
                         Qt::AlignRight | Qt::AlignVCenter,
                         QStringLiteral("%1x%2").arg(width).arg(height));
    }

    painter.end();
    return image;
}
