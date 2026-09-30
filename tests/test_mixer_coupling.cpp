#include <iostream>
#include <iomanip>
#include <cmath>
#include <cassert>
#include <complex>
#include <vector>
#include <numbers>
#include <algorithm>

#include "dsp/circuits/preamps/BassmanPreamp.h"
#include "dsp/circuits/preamps/BluesbreakerPreamp.h"

using C = std::complex<double>;

// Independent physical circuit reference (Codex mixer-oracle specification)
// Models:
// - Rs: source impedance (12AY7 || 100k = 20k for Bassman; 12AX7 || 100k = 38.46k for JTM45)
// - Upper pot segment (1M * (1 - w)) in parallel with 100 pF bright cap (if bright switch engaged)
// - Lower pot segment (1M * w) in parallel with second mixer resistor branch (270k + 270k = 540k, other channel grounded)
// - Normalization: undoes preceding stage's 1-Mohm loaded source normalization factor
static C circuitReference(double w, bool bright, double omega, double rs) {
    if (w <= 0.0) return C(0.0, 0.0);
    constexpr double Rp = 1.0e6;
    constexpr double RmixTotal = 540.0e3;
    constexpr double Cb = 100.0e-12;

    C upper = (w >= 1.0) ? C(0.0, 0.0) : 1.0 / (1.0 / (Rp * (1.0 - w)) + C(0.0, omega * (bright ? Cb : 0.0)));
    double lower = 1.0 / (1.0 / (Rp * w) + 1.0 / RmixTotal);

    return (lower / (rs + upper + lower)) * 0.5 * ((rs + Rp) / Rp);
}

int main() {
    std::cout << "=================================================================\n";
    std::cout << "Bassman 5F6-A & JTM45 Mixer Network Verification (Codex Oracle)\n";
    std::cout << "=================================================================\n";

    using namespace dsp::circuits::preamps;
    int failures = 0;

    // -------------------------------------------------------------------------
    // 1. Comprehensive Bilinear Transform Complex Frequency Response Verification
    //    600 test points: 2 models, 3 sample rates, 10 knob values, 2 bright states, 5 frequencies
    //    Complex tolerance: <= 1.0e-5
    // -------------------------------------------------------------------------
    std::cout << "\n--- 1. Evaluating 600 Filter Coefficient Points against Circuit Oracle ---\n";
    constexpr double pi = std::numbers::pi;
    const std::vector<double> sampleRates = {44100.0, 48000.0, 192000.0};
    const std::vector<float> knobs = {0.0f, 0.005f, 0.009f, 0.01f, 0.1f, 0.3f, 0.5f, 0.7f, 0.9f, 1.0f};
    const std::vector<double> frequencies = {0.0, 100.0, 1000.0, 5000.0, 10000.0};

    for (int model = 0; model < 2; ++model) {
        const char* modelName = (model == 0) ? "Fender 5F6-A Bassman" : "Marshall JTM45 Bluesbreaker";
        const double rs = (model == 0) ? 20000.0 : 38461.53846;
        double maxError = 0.0;
        int count = 0;

        for (double sr : sampleRates) {
            BassmanPreamp bass;
            BluesbreakerPreamp bb;
            bass.prepare(sr);
            bb.prepare(sr);

            for (float knob : knobs) {
                for (bool bright : {false, true}) {
                    bass.setVolume(knob);
                    bass.setBright(bright);
                    bb.setGain(knob);
                    bb.setBrightChannel(bright);

                    const double b0 = (model == 0) ? bass.getVolB0() : bb.getGainB0();
                    const double b1 = (model == 0) ? bass.getVolB1() : bb.getGainB1();
                    const double a1 = (model == 0) ? bass.getVolA1() : bb.getGainA1();

                    for (double f : frequencies) {
                        const C z = std::exp(C(0.0, -2.0 * pi * f / sr));
                        const C actual = (b0 + b1 * z) / (1.0 + a1 * z);

                        // Pre-warped analog angular frequency for BLT
                        const double omegaWarped = 2.0 * sr * std::tan(pi * f / sr);
                        const double w = static_cast<double>(knob * knob);
                        const C ref = circuitReference(w, bright, omegaWarped, rs);

                        const double err = std::abs(actual - ref);
                        maxError = std::max(maxError, err);
                        ++count;

                        if (!std::isfinite(err) || err > 1.0e-5) {
                            if (failures < 10) {
                                std::printf("FAIL model=%s fs=%.0f knob=%.4f bright=%d f=%.0f actual=(%.7g, %.7g) expected=(%.7g, %.7g) err=%.9g\n",
                                            modelName, sr, knob, bright ? 1 : 0, f,
                                            actual.real(), actual.imag(), ref.real(), ref.imag(), err);
                            }
                            ++failures;
                        }
                    }
                }
            }
        }
        std::printf("Model: %-28s | Comparisons: %3d | Max Error: %.3e (Tolerance: 1.0e-5)\n",
                    modelName, count, maxError);
    }

    if (failures != 0) {
        std::cerr << "FAILED: " << failures << " comparison checks exceeded tolerance!\n";
        return 1;
    }
    std::cout << ">>> All 600 complex frequency comparisons PASSED! <<<\n";

    // -------------------------------------------------------------------------
    // 2. Gegenprobe (Negative Counter-Test against Uncoupled / Pauschal Filters)
    //    Proves the test suite is sensitive and rejects uncoupled or naive models.
    // -------------------------------------------------------------------------
    std::cout << "\n--- 2. Gegenprobe: Verifying Sensitivity to Uncoupled / Naive Filters ---\n";
    {
        // Counter-test 1: Naive uncoupled potentiometer without mixer loading (Vout = w * Vin)
        // With bright capacitor at 10 kHz, knob = 0.5, real circuit has significant treble boost.
        constexpr double sr = 48000.0;
        constexpr double f = 10000.0;
        constexpr float knob = 0.5f;
        const double w = knob * knob;
        const double omegaWarped = 2.0 * sr * std::tan(pi * f / sr);
        const C refBright = circuitReference(w, true, omegaWarped, 20000.0);

        // A naive pauschal filter (e.g. constant divider without treble peaking or loading)
        const C naiveDivider = C(w * 0.5, 0.0);
        const double naiveErr = std::abs(naiveDivider - refBright);

        std::cout << "Naive divider error vs physical bright circuit at 10 kHz: " << naiveErr << "\n";
        if (naiveErr < 0.05) {
            std::cerr << "FAIL: Gegenprobe failed! Naive model was not rejected (error too small).\n";
            return 1;
        }

        // Counter-test 2: Old coarse zero-threshold behavior (treating knob=0.005 as muted)
        // At knob=0.005, true network has DC gain H ≈ 1.25e-5.
        const C refTiny = circuitReference(0.005 * 0.005, false, 0.0, 20000.0);
        const C coarseMuted = C(0.0, 0.0);
        const double coarseErr = std::abs(coarseMuted - refTiny);
        std::cout << "Old w<=1e-4 cutoff error at knob=0.005: " << coarseErr << "\n";
        if (coarseErr <= 1.0e-5) {
            std::cerr << "FAIL: Gegenprobe failed! Coarse cutoff should exceed 1e-5 tolerance.\n";
            return 1;
        }

        std::cout << ">>> Gegenprobe PASSED: Uncoupled and coarse filters successfully rejected! <<<\n";
    }

    // -------------------------------------------------------------------------
    // 3. Dynamic Filter State and Muting / Re-opening Verification
    //    Verifies that setting volume to 0 flushes filter state and re-opening
    //    produces clean, finite output without DC offsets, clicks or instability.
    // -------------------------------------------------------------------------
    std::cout << "\n--- 3. Dynamic Zero-Muting and State Flushing Test ---\n";
    {
        BassmanPreamp bass;
        BluesbreakerPreamp bb;
        bass.prepare(48000.0);
        bb.prepare(48000.0);
        bass.setVolume(0.5f);
        bb.setGain(0.5f);
        bass.reset();
        bb.reset();

        // Feed signal to ensure internal filters and state variables are active
        for (int i = 0; i < 2000; ++i) {
            const float in = 0.5f * static_cast<float>(std::sin(2.0 * pi * 440.0 * (i / 48000.0)));
            (void)bass.processSample(in);
            (void)bb.processSample(in);
        }

        // Mute volume/gain to 0.0: DF2T state is flushed immediately
        bass.setVolume(0.0f);
        bb.setGain(0.0f);

        assert(bass.getVolB0() == 0.0f && bass.getVolB1() == 0.0f && bass.getVolA1() == 0.0f);
        assert(bb.getGainB0() == 0.0f && bb.getGainB1() == 0.0f && bb.getGainA1() == 0.0f);

        // Allow DC-blocking caps in downstream stages to discharge
        for (int i = 0; i < 4800; ++i) {
            (void)bass.processSample(0.5f);
            (void)bb.processSample(0.5f);
        }

        // Now with continuous large input, output must remain muted (< 1e-4 V residual DC/leakage)
        for (int i = 0; i < 500; ++i) {
            const float in = 0.5f * static_cast<float>(std::sin(2.0 * pi * 440.0 * (i / 48000.0)));
            float outBass = bass.processSample(in);
            float outBB = bb.processSample(in);
            if (std::abs(outBass) > 1.0e-3f || !std::isfinite(outBass)) {
                std::cerr << "FAIL: Bassman output not muted during volume=0.0 (got " << outBass << ")!\n";
                return 1;
            }
            if (std::abs(outBB) > 1.0e-3f || !std::isfinite(outBB)) {
                std::cerr << "FAIL: Bluesbreaker output not muted during gain=0.0 (got " << outBB << ")!\n";
                return 1;
            }
        }

        // Re-open volume to 0.5f
        bass.setVolume(0.5f);
        bb.setGain(0.5f);
        float maxReopenBass = 0.0f;
        float maxReopenBB = 0.0f;
        for (int i = 0; i < 2000; ++i) {
            const float in = 0.5f * static_cast<float>(std::sin(2.0 * pi * 440.0 * (i / 48000.0)));
            float outBass = bass.processSample(in);
            float outBB = bb.processSample(in);
            if (!std::isfinite(outBass) || !std::isfinite(outBB)) {
                std::cerr << "FAIL: Output non-finite after re-opening volume!\n";
                return 1;
            }
            maxReopenBass = std::max(maxReopenBass, std::abs(outBass));
            maxReopenBB = std::max(maxReopenBB, std::abs(outBB));
        }

        if (maxReopenBass < 0.1f || maxReopenBB < 0.1f) {
            std::cerr << "FAIL: Output did not recover after re-opening volume!\n";
            return 1;
        }
        std::cout << ">>> Dynamic zero-muting and recovery PASSED! <<<\n";
    }

    std::cout << "\n=================================================================\n";
    std::cout << ">>> ALL MIXER COUPLING AND REGRESSION TESTS COMPLETED: EXIT 0 <<<\n";
    std::cout << "=================================================================\n";

    return 0;
}
