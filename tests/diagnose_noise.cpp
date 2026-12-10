#include "dsp/circuits/RigManager.h"
#include <iostream>
#include <vector>
#include <cmath>
#include <numbers>
#include <iomanip>
#include <cassert>

int main() {
    constexpr double sampleRate = 48000.0;
    dsp::circuits::RigManager rig;
    rig.prepare(sampleRate, 64);

    auto testPreset = [&](const std::string& name, dsp::circuits::RigPreset preset, double rippleHz = 0.0) {
        rig.reset();
        rig.setRigPreset(preset);

        constexpr int blockSize = 64;
        constexpr int N = 16384;
        std::vector<float> block(blockSize);
        std::vector<float> recorded(N);

        // Warm up 1 second
        for (int b = 0; b < 48000 / blockSize; ++b) {
            for (int i = 0; i < blockSize; ++i) {
                double t = (b * blockSize + i) / sampleRate;
                block[i] = 0.25f * std::sin(2.0 * std::numbers::pi * 82.41 * t);
            }
            rig.processBlock(block.data(), blockSize);
        }

        int recIdx = 0;
        int b = 48000 / blockSize;
        while (recIdx < N) {
            for (int i = 0; i < blockSize; ++i) {
                double t = (b * blockSize + i) / sampleRate;
                block[i] = 0.25f * std::sin(2.0 * std::numbers::pi * 82.41 * t);
            }
            rig.processBlock(block.data(), blockSize);
            for (int i = 0; i < blockSize && recIdx < N; ++i) {
                recorded[recIdx++] = block[i];
            }
            b++;
        }

        std::vector<double> spectrum(N / 2);
        for (int k = 0; k < N / 2; ++k) {
            double re = 0.0, im = 0.0;
            for (int n = 0; n < N; ++n) {
                double w = 0.5 * (1.0 - std::cos(2.0 * std::numbers::pi * n / N)); // Hann
                double phi = 2.0 * std::numbers::pi * k * n / N;
                re += recorded[n] * w * std::cos(phi);
                im += recorded[n] * w * std::sin(phi);
            }
            spectrum[k] = 2.0 * std::sqrt(re * re + im * im) / (N * 0.5);
        }

        std::cout << "=== Preset: " << name << " ===\n";
        int parasiticCount = 0;
        double maxParasiticDb = -120.0;
        double maxParasiticFreq = 0.0;

        for (int k = 1; k < N / 2 - 1; ++k) {
            double f = k * sampleRate / N;
            if (f < 2000.0 || f > 7000.0) continue;

            if (spectrum[k] > spectrum[k - 1] && spectrum[k] > spectrum[k + 1]) {
                double db = 20.0 * std::log10(spectrum[k] + 1e-9);
                if (db > -75.0) {
                    double h = f / 82.41;
                    double nearestH = std::round(h);
                    double diff = std::abs(h - nearestH) * 82.41;
                    bool isHarmonic = (diff < 3.0);
                    // Supply-ripple intermodulation (#56, Markus 2026-12-09): the
                    // full-wave rectified HT ripple (2x mains) modulates the output
                    // stage, so the original amp shows sidebands n*f0 +/- ripple and
                    // +/- 2*ripple. Circuit behaviour, not a numerical artefact. Only
                    // presets whose supply is simulated from the mains pass rippleHz.
                    bool isRippleSideband = false;
                    if (rippleHz > 0.0) {
                        for (double k : {-2.0, -1.0, 1.0, 2.0}) {
                            const double g = (f - k * rippleHz) / 82.41;
                            if (std::abs(g - std::round(g)) * 82.41 < 3.0) isRippleSideband = true;
                        }
                    }
                    if (!isHarmonic && !isRippleSideband) {
                        parasiticCount++;
                        if (db > maxParasiticDb) {
                            maxParasiticDb = db;
                            maxParasiticFreq = f;
                        }
                        std::cout << "  [PARASITIC] f = " << f << " Hz | " << db << " dB\n";
                    }
                }
            }
        }

        if (parasiticCount == 0) {
            std::cout << "  Status: [PASS] Zero parasitic spikes detected (> -75 dB).\n";
        } else {
            std::cout << "  Status: [FAIL] Found " << parasiticCount << " parasitic spikes! Max: "
                      << maxParasiticDb << " dB @ " << maxParasiticFreq << " Hz\n";
        }
        assert(parasiticCount == 0);
    };

    testPreset("Rig 5: AC30 Chime", dsp::circuits::RigPreset::ClassA30Chime);
    testPreset("Rig 4: JCM800 High Gain", dsp::circuits::RigPreset::BritLeadHighGain);
    testPreset("Rig 3: Blackface 65", dsp::circuits::RigPreset::Blackface65);
    testPreset("Rig 1: Bluesbreaker 62", dsp::circuits::RigPreset::BritKT66_62);
    // 5F6-A supply runs from 60 Hz mains (TweedPowerSupply mainsHz): 120 Hz ripple.
    testPreset("Rig 2: Bassman 59", dsp::circuits::RigPreset::Tweed59, 120.0);

    std::cout << "\nALL 5 PRESETS PASSED CLEAN SPECTRUM CHECK!\n";
    return 0;
}
