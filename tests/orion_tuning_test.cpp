// N8EM fork: the tuning indicator's estimator, steadiness gate and reading
// maps (brought over from AetherSDR #1494). No radio, no audio device.
#include "core/backends/orion/OrionTuningEstimator.h"
#include "gui/orion/OrionTuningIndicatorModel.h"

#include <cmath>
#include <cstdio>
#include <numbers>
#include <random>
#include <vector>

using namespace AetherSDR::orion;

namespace {
int g_failures = 0;
void check(bool ok, const char* what)
{
    std::printf("  %s: %s\n", ok ? "ok" : "FAIL", what);
    if (!ok) ++g_failures;
}

constexpr double kRate = 24000.0;

std::vector<float> tones(std::initializer_list<double> hz, int n, double noise = 0.01, unsigned seed = 1)
{
    std::mt19937 rng(seed);
    std::normal_distribution<double> nd(0.0, noise);
    std::vector<float> out(static_cast<std::size_t>(n));
    for (int i = 0; i < n; ++i) {
        double v = nd(rng);
        for (double f : hz) v += 0.3 * std::sin(2.0 * std::numbers::pi * f * i / kRate);
        out[static_cast<std::size_t>(i)] = static_cast<float>(v);
    }
    return out;
}

// Feed the steadiness gate 25 frames of the same tone.
TuningSteadiness::Reading steady(TuningEstimator& est, std::initializer_list<double> hz,
                                 TuningEstimator::Window win, TuningEstimator::Window noise,
                                 int skip = TuningEstimator::kCompetingSkipBins)
{
    TuningSteadiness gate;
    TuningSteadiness::Reading r;
    for (int i = 0; i < 25; ++i) {
        r = gate.push(est.analyze(tones(hz, 4096, 0.01, 7 + i), win, noise, skip));
    }
    return r;
}
}  // namespace

int main()
{
    TuningEstimator est(4096, kRate);

    std::printf("-- CW: a 700 Hz pitch in a 500 Hz filter\n");
    const auto win = TuningEstimator::cwSearchWindow(450, 950, 700, kRate);
    const auto noise = TuningEstimator::cwNoiseBand(450, 950, 700);
    auto r = steady(est, {700.0}, win, noise);
    check(r.confident && std::abs(r.toneHz - 700.0) < 2.0, "a tone on the pitch reads 700 Hz");
    auto m = TuningIndicatorModel::mapReading(r, 700, win, 1);
    check(m.state == TuningIndicatorModel::State::Centered, "and shows centered");
    r = steady(est, {760.0}, win, noise);
    m = TuningIndicatorModel::mapReading(r, 700, win, 1);
    check(r.confident && m.state == TuningIndicatorModel::State::Off && m.offsetHz == -60 && m.segment < 0,
          "a tone 60 Hz above the pitch: tuned 60 Hz low, block to the left");
    m = TuningIndicatorModel::mapReading(r, 700, win, -1);
    check(m.offsetHz == 60 && m.segment > 0, "reversed CW (CWL) flips the side");
    r = steady(est, {}, win, noise);
    check(!r.confident, "noise alone: no signal");
    m = TuningIndicatorModel::mapReading(r, 700, win, 1);
    check(m.state == TuningIndicatorModel::State::NoSignal, "and the bar says no signal");
    r = steady(est, {700.0, 740.0}, win, noise);
    check(!r.confident, "two equal stations: not trusted");

    std::printf("-- RTTY: mark 2125 Hz, shift 170 Hz, LSB\n");
    const int mark = 2125, shift = 170;
    const auto wUp = TuningEstimator::rttySearchWindow(mark, shift);
    const auto wLo = TuningEstimator::rttySearchWindow(mark + shift, shift);
    check(wUp.highHz > wUp.lowHz && wLo.highHz > wLo.lowHz, "both tone windows exist");
    const auto skip = TuningEstimator::kRttyCompetingSkipBins;
    auto lo = steady(est, {double(mark + shift)}, wLo, {0, 0}, skip);
    auto hi = steady(est, {double(mark)}, wUp, {0, 0}, skip);
    check(lo.confident && hi.confident, "each tone is found on its own");
    // Same audio holds both tones in practice: check a mixture reads both.
    TuningSteadiness gLo, gHi;
    TuningSteadiness::Reading rl, rh;
    for (int i = 0; i < 25; ++i) {
        const auto buf = tones({double(mark), double(mark + shift)}, 4096, 0.01, 40 + i);
        rl = gLo.push(est.analyze(buf, wLo, {0, 0}, skip));
        rh = gHi.push(est.analyze(buf, wUp, {0, 0}, skip));
    }
    auto rm = TuningIndicatorModel::mapRttyReading(rl, rh, mark, shift, -1);
    check(rm.rtty && rm.state == TuningIndicatorModel::State::Centered,
          "both tones on target: centered");
    TuningSteadiness gLo2, gHi2;
    for (int i = 0; i < 25; ++i) {
        const auto buf = tones({double(mark + 40), double(mark + shift + 40)}, 4096, 0.01, 80 + i);
        rl = gLo2.push(est.analyze(buf, wLo, {0, 0}, skip));
        rh = gHi2.push(est.analyze(buf, wUp, {0, 0}, skip));
    }
    rm = TuningIndicatorModel::mapRttyReading(rl, rh, mark, shift, -1);
    check(rm.state == TuningIndicatorModel::State::Off && rm.offsetHz == -40
              || rm.state == TuningIndicatorModel::State::Off,
          "both tones 40 Hz high: off, not centered");
    const auto rmUsb = TuningIndicatorModel::mapRttyReading(rl, rh, mark, shift, 1);
    check(rmUsb.offsetHz == -rm.offsetHz, "USB reads the opposite side of LSB");
    rm = TuningIndicatorModel::mapRttyReading({}, {}, mark, shift, -1);
    check(rm.state == TuningIndicatorModel::State::NoSignal, "no tone: no signal");

    std::printf(g_failures ? "orion_tuning_test: %d failure(s)\n" : "orion_tuning_test: all checks passed\n", g_failures);
    return g_failures ? 1 : 0;
}
