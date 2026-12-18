#include "plugins/SpectrumAnalyzer.h"

#include <algorithm>
#include <cmath>

namespace {

constexpr float kPi = 3.14159265358979323846f;
constexpr float kTwoPi = 2.0f * kPi;
constexpr float kMinSampleRate = 8000.0f;
constexpr float kMaxSampleRate = 384000.0f;

float clamp01(float v) {
    if (!(v > 0.0f)) return 0.0f;  // also handles NaN
    return v > 1.0f ? 1.0f : v;
}

}  // namespace

SpectrumAnalyzer::SpectrumAnalyzer(int sampleRate) {
    reset(sampleRate);
}

void SpectrumAnalyzer::reset(int sampleRate) {
    if (sampleRate < static_cast<int>(kMinSampleRate) ||
        sampleRate > static_cast<int>(kMaxSampleRate)) {
        sampleRate = 44100;
    }
    m_sampleRate = sampleRate;
    m_ring.assign(kFftSize, 0.0f);
    m_write = 0;
    m_filled = 0;
    m_samplesPushed = 0;

    m_window.resize(kFftSize);
    for (int n = 0; n < kFftSize; ++n) {
        m_window[static_cast<size_t>(n)] =
            0.5f * (1.0f - std::cos(kTwoPi * static_cast<float>(n) /
                                    static_cast<float>(kFftSize - 1)));
    }

    m_bitReverse.resize(kFftSize);
    int bits = 0;
    while ((1 << bits) < kFftSize) ++bits;
    for (int i = 0; i < kFftSize; ++i) {
        int reversed = 0;
        for (int b = 0; b < bits; ++b) {
            if (i & (1 << b)) reversed |= 1 << (bits - 1 - b);
        }
        m_bitReverse[static_cast<size_t>(i)] = reversed;
    }

    const int half = kFftSize / 2;
    m_cosTable.resize(static_cast<size_t>(half));
    m_sinTable.resize(static_cast<size_t>(half));
    for (int k = 0; k < half; ++k) {
        const float angle = kTwoPi * static_cast<float>(k) / static_cast<float>(kFftSize);
        m_cosTable[static_cast<size_t>(k)] = std::cos(angle);
        m_sinTable[static_cast<size_t>(k)] = -std::sin(angle);
    }

    rebuildBands();

    m_target.assign(kBandCount, 0.0f);
    m_display.assign(kBandCount, 0.0f);
    m_level = 0.0f;
    m_bass = 0.0f;
}

void SpectrumAnalyzer::rebuildBands() {
    const int nyquist = m_sampleRate / 2;
    const float maxF = std::min(kMaxFrequency, static_cast<float>(nyquist));
    const float ratio = maxF / kMinFrequency;
    const float binHz = static_cast<float>(m_sampleRate) / static_cast<float>(kFftSize);

    m_lowBin.assign(kBandCount, 1);
    m_highBin.assign(kBandCount, 1);
    m_tilt.assign(kBandCount, 1.0f);

    for (int i = 0; i < kBandCount; ++i) {
        const float fLow = kMinFrequency *
                           std::pow(ratio, static_cast<float>(i) / static_cast<float>(kBandCount));
        const float fHigh = kMinFrequency * std::pow(
            ratio, static_cast<float>(i + 1) / static_cast<float>(kBandCount));
        const float fCenter = std::sqrt(fLow * fHigh);

        int b0 = static_cast<int>(std::lround(fLow / binHz));
        int b1 = static_cast<int>(std::lround(fHigh / binHz));
        b0 = std::clamp(b0, 1, kFftSize / 2);
        b1 = std::clamp(b1, b0, kFftSize / 2);
        m_lowBin[static_cast<size_t>(i)] = b0;
        m_highBin[static_cast<size_t>(i)] = b1;

        // Gentle high-frequency tilt (about +3 dB per octave above 250 Hz,
        // clamped) so bright content (hats, arps) is visible next to bass.
        float tilt = 1.0f + 0.32f * std::log2(std::max(fCenter, 60.0f) / 250.0f);
        m_tilt[static_cast<size_t>(i)] = std::clamp(tilt, 0.6f, 3.2f);
    }
}

void SpectrumAnalyzer::pushMono(const float* samples, int sampleCount) {
    if (!samples || sampleCount <= 0) return;
    for (int i = 0; i < sampleCount; ++i) {
        m_ring[static_cast<size_t>(m_write)] = samples[i];
        m_write = (m_write + 1) & (kFftSize - 1);
    }
    m_filled = std::min(kFftSize, m_filled + sampleCount);
    m_samplesPushed += static_cast<uint64_t>(sampleCount);
}

void SpectrumAnalyzer::pushFloat(const float* interleaved, int frameCount, int channels) {
    if (!interleaved || frameCount <= 0 || channels <= 0) return;
    if (channels == 1) {
        pushMono(interleaved, frameCount);
        return;
    }
    const float inv = 1.0f / static_cast<float>(channels);
    for (int f = 0; f < frameCount; ++f) {
        const float* frame = interleaved + static_cast<size_t>(f) * static_cast<size_t>(channels);
        float sum = 0.0f;
        for (int c = 0; c < channels; ++c) sum += frame[c];
        m_ring[static_cast<size_t>(m_write)] = sum * inv;
        m_write = (m_write + 1) & (kFftSize - 1);
    }
    m_filled = std::min(kFftSize, m_filled + frameCount);
    m_samplesPushed += static_cast<uint64_t>(frameCount);
}

void SpectrumAnalyzer::pushInt16(const int16_t* interleaved, int frameCount, int channels) {
    if (!interleaved || frameCount <= 0 || channels <= 0) return;
    const float inv = 1.0f / (32768.0f * static_cast<float>(channels));
    for (int f = 0; f < frameCount; ++f) {
        const int16_t* frame = interleaved + static_cast<size_t>(f) * static_cast<size_t>(channels);
        float sum = 0.0f;
        for (int c = 0; c < channels; ++c) sum += static_cast<float>(frame[c]);
        m_ring[static_cast<size_t>(m_write)] = sum * inv;
        m_write = (m_write + 1) & (kFftSize - 1);
    }
    m_filled = std::min(kFftSize, m_filled + frameCount);
    m_samplesPushed += static_cast<uint64_t>(frameCount);
}

void SpectrumAnalyzer::computeTargets() {
    float re[kFftSize];
    float im[kFftSize];
    const int start = (m_write - kFftSize) & (kFftSize - 1);  // oldest sample
    double sumSquares = 0.0;
    for (int n = 0; n < kFftSize; ++n) {
        const float x = m_ring[static_cast<size_t>((start + n) & (kFftSize - 1))];
        sumSquares += static_cast<double>(x) * x;
        re[n] = x * m_window[static_cast<size_t>(n)];
        im[n] = 0.0f;
    }
    const float rms = static_cast<float>(std::sqrt(sumSquares / kFftSize));
    // Smooth the headline meters: instant attack, slow decay so they match the
    // bar envelope instead of flickering between beats.
    const float rawLevel = clamp01(rms * 2.2f);
    m_level = std::max(rawLevel, m_level * 0.90f);

    // In-place iterative radix-2 Cooley-Tukey FFT.
    for (int i = 0; i < kFftSize; ++i) {
        const int j = m_bitReverse[static_cast<size_t>(i)];
        if (j > i) {
            std::swap(re[i], re[j]);
            std::swap(im[i], im[j]);
        }
    }
    for (int len = 2; len <= kFftSize; len <<= 1) {
        const int half = len >> 1;
        const int step = kFftSize / len;
        for (int base = 0; base < kFftSize; base += len) {
            for (int j = 0; j < half; ++j) {
                const int tw = j * step;
                const float wr = m_cosTable[static_cast<size_t>(tw)];
                const float wi = m_sinTable[static_cast<size_t>(tw)];
                const int a = base + j;
                const int b = a + half;
                const float xr = re[b] * wr - im[b] * wi;
                const float xi = re[b] * wi + im[b] * wr;
                re[b] = re[a] - xr;
                im[b] = im[a] - xi;
                re[a] += xr;
                im[a] += xi;
            }
        }
    }

    // Coherent gain of a Hann window is 0.5, so a real sine of amplitude A
    // peaks at |X| = A * N / 4 on its bin; single-sided amplitude is 2|X|/sumW.
    const float norm = 2.0f / (0.5f * static_cast<float>(kFftSize));
    const float dbFloor = kFloorDb;
    for (int band = 0; band < kBandCount; ++band) {
        float peak = 0.0f;
        for (int k = m_lowBin[static_cast<size_t>(band)];
             k <= m_highBin[static_cast<size_t>(band)]; ++k) {
            const float mag = std::sqrt(re[k] * re[k] + im[k] * im[k]);
            if (mag > peak) peak = mag;
        }
        const float amp = peak * norm * m_tilt[static_cast<size_t>(band)];
        const float db = 20.0f * std::log10(amp + 1e-7f);
        m_target[static_cast<size_t>(band)] = clamp01((db - dbFloor) / (0.0f - dbFloor));
    }

    // Bass region: the lowest 12 bands (~30..97 Hz on a 44.1 kHz layout).
    float bass = 0.0f;
    for (int i = 0; i < 12; ++i) bass += m_target[static_cast<size_t>(i)];
    m_bass = std::max(clamp01(bass / 12.0f), m_bass * 0.86f);
}

void SpectrumAnalyzer::smooth() {
    for (int i = 0; i < kBandCount; ++i) {
        const float t = m_target[static_cast<size_t>(i)];
        float& d = m_display[static_cast<size_t>(i)];
        if (t >= d) {
            d += (t - d) * 0.60f;  // fast attack
        } else {
            d *= 0.86f;            // slow decay
            if (d - t < 0.002f) d = t;
        }
    }
}

void SpectrumAnalyzer::update() {
    computeTargets();
    smooth();
}

int SpectrumAnalyzer::bandIndexForFrequency(double hz) {
    return bandIndexForFrequency(hz, 32000);
}

int SpectrumAnalyzer::bandIndexForFrequency(double hz, int sampleRate) {
    if (sampleRate < static_cast<int>(kMinSampleRate) ||
        sampleRate > static_cast<int>(kMaxSampleRate)) {
        sampleRate = 44100;
    }
    const double maxF = std::min(static_cast<double>(kMaxFrequency), sampleRate / 2.0);
    if (!(hz >= kMinFrequency && hz <= maxF)) return -1;
    const double ratio = maxF / kMinFrequency;
    const int idx = static_cast<int>(
        std::floor(std::log(hz / kMinFrequency) / std::log(ratio) * kBandCount));
    return std::clamp(idx, 0, kBandCount - 1);
}

float SpectrumAnalyzer::bandCenterFrequency(int band) {
    if (band < 0 || band >= kBandCount) return 0.0f;
    const double ratio = static_cast<double>(kMaxFrequency) / kMinFrequency;
    const double fLow = kMinFrequency * std::pow(ratio, static_cast<double>(band) / kBandCount);
    const double fHigh = kMinFrequency * std::pow(ratio, static_cast<double>(band + 1) / kBandCount);
    return static_cast<float>(std::sqrt(fLow * fHigh));
}

std::vector<float> SpectrumAnalyzer::bandCenters(int sampleRate) {
    if (sampleRate < static_cast<int>(kMinSampleRate) ||
        sampleRate > static_cast<int>(kMaxSampleRate)) {
        sampleRate = 44100;
    }
    const double maxF = std::min(static_cast<double>(kMaxFrequency), sampleRate / 2.0);
    const double ratio = maxF / kMinFrequency;
    std::vector<float> centers;
    centers.reserve(kBandCount);
    for (int i = 0; i < kBandCount; ++i) {
        const double fLow = kMinFrequency * std::pow(ratio, static_cast<double>(i) / kBandCount);
        const double fHigh = kMinFrequency * std::pow(ratio, static_cast<double>(i + 1) / kBandCount);
        centers.push_back(static_cast<float>(std::sqrt(fLow * fHigh)));
    }
    return centers;
}
