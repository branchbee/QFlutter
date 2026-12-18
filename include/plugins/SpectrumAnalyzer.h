#pragma once

#include <cstdint>
#include <vector>

/// Real-time audio spectrum analyzer used by the "qflutter/audio" plugin.
///
/// The analyzer receives decoded PCM from the media backend (interleaved
/// float or int16 frames), keeps a rolling window of the most recent
/// |kFftSize| mono samples and maps a Hann-windowed radix-2 FFT onto
/// |kBandCount| log-spaced frequency bands covering kMinFrequency ..
/// kMaxFrequency (clamped to Nyquist).
///
/// update() computes the raw band target values, applies a fast-attack /
/// slow-decay envelope so the visuals stay smooth at UI tick rates, and
/// refreshes level (RMS) and bass (low-band energy). All methods run on the
/// caller's thread (the plugin uses the GUI thread); no locking is needed.
class SpectrumAnalyzer final {
public:
    static constexpr int kFftSize = 2048;
    static constexpr int kBandCount = 64;
    static constexpr float kMinFrequency = 30.0f;
    static constexpr float kMaxFrequency = 16000.0f;
    /// Amplitude mapped to 0; 0 dBFS maps to 1.
    static constexpr float kFloorDb = -58.0f;

    explicit SpectrumAnalyzer(int sampleRate = 44100);

    /// Clears buffered samples, smoothing state and band layout, then rebuilds
    /// the band edges for |sampleRate|. Invalid rates fall back to 44100.
    void reset(int sampleRate);

    int sampleRate() const { return m_sampleRate; }

    /// Appends |frameCount| frames of interleaved 32-bit float samples
    /// (|channels| channels per frame, all channels averaged into mono).
    void pushFloat(const float* interleaved, int frameCount, int channels);

    /// Appends |frameCount| frames of interleaved signed 16-bit samples.
    void pushInt16(const int16_t* interleaved, int frameCount, int channels);

    /// Appends mono float samples (one value per sample).
    void pushMono(const float* samples, int sampleCount);

    /// Computes the FFT of the newest window and advances the smoothing.
    /// Cheap enough to call once per UI frame (30-60 Hz) with 2048 samples.
    void update();

    /// Smoothed band values in [0, 1], kBandCount entries.
    const std::vector<float>& bands() const { return m_display; }
    /// Raw band targets from the last update() in [0, 1].
    const std::vector<float>& targetBands() const { return m_target; }

    /// Smoothed RMS level of the newest window in [0, 1] (scaled x2 for
    /// visual headroom, instant attack + slow decay).
    float level() const { return m_level; }
    /// Smoothed mean energy of the lowest 12 bands (~30..97 Hz, kick/bass
    /// region) in [0, 1], instant attack + slow decay.
    float bass() const { return m_bass; }
    /// Number of mono samples pushed since reset().
    uint64_t samplesPushed() const { return m_samplesPushed; }

    /// Index of the band whose frequency span contains |hz| in the default
    /// 16 kHz layout, or -1 when outside [kMinFrequency, kMaxFrequency].
    static int bandIndexForFrequency(double hz);

    /// Sample-rate aware variant: band layout spans kMinFrequency ..
    /// min(kMaxFrequency, sampleRate / 2).
    static int bandIndexForFrequency(double hz, int sampleRate);

    /// Center frequency (Hz) of |band| using the log layout. |band| must be
    /// in [0, kBandCount).
    static float bandCenterFrequency(int band);

    /// Center frequencies of all bands for |sampleRate| (clamped at Nyquist).
    static std::vector<float> bandCenters(int sampleRate);

private:
    void rebuildBands();
    void computeTargets();
    void smooth();

    int m_sampleRate = 44100;
    std::vector<float> m_ring;   // kFftSize mono samples, circular
    int m_write = 0;
    int m_filled = 0;
    uint64_t m_samplesPushed = 0;

    std::vector<float> m_window;     // Hann window
    std::vector<int> m_bitReverse;   // FFT bit-reversal permutation
    std::vector<float> m_cosTable;   // cos(2*pi*k/N), k < N/2
    std::vector<float> m_sinTable;   // sin(2*pi*k/N), k < N/2

    std::vector<int> m_lowBin;       // inclusive first bin per band
    std::vector<int> m_highBin;      // inclusive last bin per band
    std::vector<float> m_tilt;       // per-band high-frequency compensation

    std::vector<float> m_target;     // kBandCount
    std::vector<float> m_display;    // kBandCount
    float m_level = 0.0f;
    float m_bass = 0.0f;
};
