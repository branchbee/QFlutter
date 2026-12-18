#include "plugins/VideoPacing.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace VideoPacing {

bool FramePacer::accept(qint64 startTimeUs) {
    if (startTimeUs < 0) return true;  // unknown timestamp: never deduplicate
    if (m_hasLast && startTimeUs == m_lastStartTimeUs) return false;
    m_hasLast = true;
    m_lastStartTimeUs = startTimeUs;
    return true;
}

void FramePacer::reset() {
    m_hasLast = false;
    m_lastStartTimeUs = 0;
}

double clampVolume(double volume, double fallback) {
    if (!std::isfinite(volume)) {
        if (!std::isfinite(fallback)) return kDefaultVolume;
        return std::clamp(fallback, 0.0, 1.0);
    }
    return std::clamp(volume, 0.0, 1.0);
}

double clampRate(double rate) {
    if (!std::isfinite(rate)) return 1.0;
    return std::clamp(rate, kMinRate, kMaxRate);
}

qint64 clampSeekMs(qint64 positionMs, qint64 durationMs) {
    if (positionMs < 0) positionMs = 0;
    if (durationMs > 0) positionMs = std::min(positionMs, durationMs);
    return positionMs;
}

}  // namespace VideoPacing
