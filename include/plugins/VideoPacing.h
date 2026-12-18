#pragma once

#include <QtGlobal>

/// Pure frame-pacing / clamping helpers for the video plugin.
///
/// Kept free of QMediaPlayer / QVideoSink dependencies so the logic can be
/// unit tested without a running Qt Multimedia backend.
namespace VideoPacing {

/// Decides which frames delivered by QVideoSink are new video frames rather
/// than repeats. QVideoSink emits on the display refresh cadence, so a 24/30
/// fps source arrives as duplicated frames with identical presentation
/// timestamps; only the first occurrence is converted and published.
class FramePacer {
public:
    /// Returns true when a frame with presentation timestamp |startTimeUs|
    /// should be converted/published. Duplicates of the last accepted
    /// timestamp return false. Negative timestamps mean "unknown" and are
    /// always accepted without updating the recorded timestamp.
    bool accept(qint64 startTimeUs);

    /// Forgets the last timestamp (call on open / seek / loop restart / stop).
    void reset();

    bool hasLastStartTime() const { return m_hasLast; }
    qint64 lastStartTimeUs() const { return m_lastStartTimeUs; }

private:
    bool m_hasLast = false;
    qint64 m_lastStartTimeUs = 0;
};

constexpr double kMinRate = 0.25;
constexpr double kMaxRate = 4.0;
constexpr double kDefaultVolume = 0.8;

/// Clamps a volume claim to 0..1; non-finite input falls back to |fallback|.
double clampVolume(double volume, double fallback = kDefaultVolume);

/// Clamps a playback rate to kMinRate..kMaxRate; non-finite input -> 1.0.
double clampRate(double rate);

/// Clamps a seek target to 0..durationMs. A non-positive duration means the
/// duration is not known yet, in which case only the lower bound is applied.
qint64 clampSeekMs(qint64 positionMs, qint64 durationMs);

}  // namespace VideoPacing
