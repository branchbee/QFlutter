#include "plugins/SpectrumAnalyzer.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <vector>

namespace {

int g_checks = 0;
int g_failures = 0;

#define CHECK(condition)                                                             \
    do {                                                                             \
        ++g_checks;                                                                  \
        if (!(condition)) {                                                          \
            ++g_failures;                                                            \
            std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition); \
        }                                                                            \
    } while (false)

constexpr double kPi = 3.14159265358979323846;

std::vector<float> makeSineMono(double freq, double amplitude, int frames, int rate = 44100,
                                double phase0 = 0.0) {
    std::vector<float> out(static_cast<size_t>(frames));
    for (int i = 0; i < frames; ++i) {
        out[static_cast<size_t>(i)] =
            static_cast<float>(amplitude * std::sin(2.0 * kPi * freq * i / rate + phase0));
    }
    return out;
}

void feed(SpectrumAnalyzer& analyzer, const std::vector<float>& mono, int chunk = 4096) {
    int pos = 0;
    while (pos < static_cast<int>(mono.size())) {
        const int n = std::min(chunk, static_cast<int>(mono.size()) - pos);
        analyzer.pushMono(mono.data() + pos, n);
        pos += n;
    }
}

void testBandLayout() {
    CHECK(SpectrumAnalyzer::kBandCount == 64);
    CHECK(SpectrumAnalyzer::bandIndexForFrequency(10.0) == -1);
    CHECK(SpectrumAnalyzer::bandIndexForFrequency(20000.0) == -1);
    CHECK(SpectrumAnalyzer::bandIndexForFrequency(SpectrumAnalyzer::kMinFrequency) == 0);
    CHECK(SpectrumAnalyzer::bandIndexForFrequency(SpectrumAnalyzer::kMaxFrequency) ==
          SpectrumAnalyzer::kBandCount - 1);

    int prev = -1;
    for (double hz = 40.0; hz <= 15000.0; hz *= 1.02) {
        const int band = SpectrumAnalyzer::bandIndexForFrequency(hz);
        CHECK(band >= 0 && band < SpectrumAnalyzer::kBandCount);
        CHECK(band >= prev);
        prev = band;
    }

    CHECK(SpectrumAnalyzer::bandIndexForFrequency(440.0) == 27);
    CHECK(SpectrumAnalyzer::bandCenterFrequency(-1) == 0.0f);
    CHECK(SpectrumAnalyzer::bandCenterFrequency(SpectrumAnalyzer::kBandCount) == 0.0f);

    float last = 0.0f;
    for (int i = 0; i < SpectrumAnalyzer::kBandCount; ++i) {
        const float center = SpectrumAnalyzer::bandCenterFrequency(i);
        CHECK(center > last);
        last = center;
    }
    CHECK(SpectrumAnalyzer::bandCenterFrequency(0) > 30.0f);
    CHECK(SpectrumAnalyzer::bandCenterFrequency(63) < 16000.0f);
    CHECK(SpectrumAnalyzer::bandIndexForFrequency(440.0, 44100) == 27);
}

void testSilence() {
    SpectrumAnalyzer analyzer(44100);
    std::vector<float> zeros(4096, 0.0f);
    analyzer.pushMono(zeros.data(), static_cast<int>(zeros.size()));
    analyzer.update();
    for (float v : analyzer.bands()) CHECK(v == 0.0f);
    CHECK(analyzer.level() == 0.0f);
    CHECK(analyzer.bass() == 0.0f);
    CHECK(analyzer.samplesPushed() == zeros.size());
}

void testToneShowsUpInExpectedBand() {
    SpectrumAnalyzer analyzer(44100);
    const auto sine = makeSineMono(440.0, 0.5, 8192);
    feed(analyzer, sine);
    analyzer.update();

    const int band440 = SpectrumAnalyzer::bandIndexForFrequency(440.0);
    const int band5k = SpectrumAnalyzer::bandIndexForFrequency(5000.0);
    const auto& target = analyzer.targetBands();
    CHECK(target[static_cast<size_t>(band440)] > 0.7f);
    CHECK(target[static_cast<size_t>(band440)] <= 1.0f);
    CHECK(target[static_cast<size_t>(band5k)] < 0.15f);
    CHECK(target[static_cast<size_t>(SpectrumAnalyzer::bandIndexForFrequency(90.0))] < 0.15f);

    // RMS of a 0.5 amplitude sine is ~0.354; level scales by 2.2 -> ~0.78.
    CHECK(analyzer.level() > 0.6f && analyzer.level() < 0.92f);
    // The tone is far above the bass region.
    CHECK(analyzer.bass() < 0.15f);

    // Smoothed display rises toward the target on repeated updates.
    const float first = analyzer.bands()[static_cast<size_t>(band440)];
    analyzer.update();
    analyzer.update();
    const float later = analyzer.bands()[static_cast<size_t>(band440)];
    CHECK(later >= first);
    CHECK(later > 0.8f);
}

void testBassEnergyFromLowTone() {
    SpectrumAnalyzer analyzer(44100);
    const auto sine = makeSineMono(80.0, 0.5, 8192);
    feed(analyzer, sine);
    analyzer.update();
    const int band80 = SpectrumAnalyzer::bandIndexForFrequency(80.0);
    CHECK(analyzer.targetBands()[static_cast<size_t>(band80)] > 0.5f);
    CHECK(analyzer.bass() > 0.3f);
    CHECK(analyzer.bass() <= 1.0f);
}

void testStereoDownmixAndInt16() {
    // 440 Hz in the left channel only, amplitude 0.8, stereo interleaved.
    const int frames = 8192;
    std::vector<float> stereo(static_cast<size_t>(frames) * 2);
    const auto monoLeft = makeSineMono(440.0, 0.8, frames);
    for (int i = 0; i < frames; ++i) {
        stereo[static_cast<size_t>(i) * 2] = monoLeft[static_cast<size_t>(i)];
        stereo[static_cast<size_t>(i) * 2 + 1] = 0.0f;
    }
    SpectrumAnalyzer stereoAnalyzer(44100);
    stereoAnalyzer.pushFloat(stereo.data(), frames, 2);
    stereoAnalyzer.update();

    SpectrumAnalyzer monoAnalyzer(44100);
    const auto monoHalf = makeSineMono(440.0, 0.4, frames);
    feed(monoAnalyzer, monoHalf);
    monoAnalyzer.update();

    const int band440 = SpectrumAnalyzer::bandIndexForFrequency(440.0);
    const float a = stereoAnalyzer.targetBands()[static_cast<size_t>(band440)];
    const float b = monoAnalyzer.targetBands()[static_cast<size_t>(band440)];
    CHECK(std::fabs(a - b) < 0.05f);

    // Int16 path matches the float path for the same signal.
    std::vector<int16_t> pcm(static_cast<size_t>(frames));
    for (int i = 0; i < frames; ++i) {
        pcm[static_cast<size_t>(i)] =
            static_cast<int16_t>(std::lround(monoHalf[static_cast<size_t>(i)] * 32767.0));
    }
    SpectrumAnalyzer int16Analyzer(44100);
    int16Analyzer.pushInt16(pcm.data(), frames, 1);
    int16Analyzer.update();
    const float c = int16Analyzer.targetBands()[static_cast<size_t>(band440)];
    CHECK(std::fabs(c - b) < 0.03f);
}

void testDecayAfterSilence() {
    SpectrumAnalyzer analyzer(44100);
    const auto sine = makeSineMono(1000.0, 0.6, 8192);
    feed(analyzer, sine);
    analyzer.update();
    analyzer.update();
    analyzer.update();
    const int band = SpectrumAnalyzer::bandIndexForFrequency(1000.0);
    const float peak = analyzer.bands()[static_cast<size_t>(band)];
    CHECK(peak > 0.8f);

    std::vector<float> zeros(2205, 0.0f);  // 50 ms of silence per step
    float prev = peak;
    bool monotonic = true;
    for (int step = 0; step < 30; ++step) {
        analyzer.pushMono(zeros.data(), static_cast<int>(zeros.size()));
        analyzer.update();
        const float now = analyzer.bands()[static_cast<size_t>(band)];
        if (now > prev + 1e-4f) monotonic = false;
        prev = now;
    }
    CHECK(monotonic);
    CHECK(analyzer.targetBands()[static_cast<size_t>(band)] < 0.02f);
    CHECK(prev < 0.05f);
    CHECK(analyzer.level() < 0.05f);
}

void testResetAndRates() {
    SpectrumAnalyzer analyzer(48000);
    CHECK(analyzer.sampleRate() == 48000);
    const auto centers = SpectrumAnalyzer::bandCenters(48000);
    CHECK(centers.size() == static_cast<size_t>(SpectrumAnalyzer::kBandCount));
    // Band centers never exceed Nyquist.
    CHECK(centers.back() < 24000.0f);

    // 6 kHz content at 16 kHz sample rate lands in its band.
    const auto sine = makeSineMono(6000.0, 0.7, 4096, 16000);
    analyzer.reset(16000);
    analyzer.pushMono(sine.data(), static_cast<int>(sine.size()));
    analyzer.update();
    const int band6k = SpectrumAnalyzer::bandIndexForFrequency(6000.0, 16000);
    CHECK(band6k > 0);
    CHECK(analyzer.targetBands()[static_cast<size_t>(band6k)] > 0.6f);
    CHECK(SpectrumAnalyzer::bandIndexForFrequency(9000.0, 16000) == -1);

    // Invalid sample rate falls back to 44100 and reset clears old state.
    analyzer.reset(-5);
    CHECK(analyzer.sampleRate() == 44100);
    for (float v : analyzer.bands()) CHECK(v == 0.0f);
    CHECK(analyzer.samplesPushed() == 0);
}

}  // namespace

int main() {
    testBandLayout();
    testSilence();
    testToneShowsUpInExpectedBand();
    testBassEnergyFromLowTone();
    testStereoDownmixAndInt16();
    testDecayAfterSilence();
    testResetAndRates();

    std::printf("spectrum_tests: %d checks, %d failure(s)\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
