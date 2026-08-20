#include "dsp/circuits/RigManager.h"
#include <iostream>
#include <vector>
#include <cmath>
#include <numbers>
#include <iomanip>
#include <cassert>

namespace {

constexpr double kSampleRate = 48000.0;

// Helper: Generate sine wave
std::vector<float> generateSine(double freq, double durationSec, float amplitude = 1.0f) {
    const size_t numSamples = static_cast<size_t>(durationSec * kSampleRate);
    std::vector<float> signal(numSamples);
    const double omega = 2.0 * std::numbers::pi * freq / kSampleRate;
    for (size_t i = 0; i < numSamples; ++i) {
        signal[i] = amplitude * static_cast<float>(std::sin(omega * static_cast<double>(i)));
    }
    return signal;
}

// Helper: Measure Peak and RMS in dBFS
struct SignalStats {
    float peakLinear = 0.0f;
    float peakDb = -120.0f;
    float rmsLinear = 0.0f;
    float rmsDb = -120.0f;
};

SignalStats analyzeSignal(const std::vector<float>& buffer, size_t startIdx = 0) {
    if (startIdx >= buffer.size()) return {};
    const size_t count = buffer.size() - startIdx;
    float maxPeak = 0.0f;
    double sumSq = 0.0;

    for (size_t i = startIdx; i < buffer.size(); ++i) {
        const float val = std::abs(buffer[i]);
        if (val > maxPeak) maxPeak = val;
        sumSq += static_cast<double>(buffer[i]) * static_cast<double>(buffer[i]);
    }

    const float rms = static_cast<float>(std::sqrt(sumSq / static_cast<double>(count)));
    SignalStats stats;
    stats.peakLinear = maxPeak;
    stats.peakDb = (maxPeak > 1.0e-7f) ? (20.0f * std::log10(maxPeak)) : -140.0f;
    stats.rmsLinear = rms;
    stats.rmsDb = (rms > 1.0e-7f) ? (20.0f * std::log10(rms)) : -140.0f;
    return stats;
}

// Helper: Single-frequency DFT magnitude (Goertzel)
float measureFrequencyMagnitude(const std::vector<float>& buffer, double targetFreq, size_t startIdx, size_t length) {
    if (startIdx + length > buffer.size()) return 0.0f;
    const double omega = 2.0 * std::numbers::pi * targetFreq / kSampleRate;
    double cosSum = 0.0;
    double sinSum = 0.0;

    for (size_t i = 0; i < length; ++i) {
        const double sample = static_cast<double>(buffer[startIdx + i]);
        cosSum += sample * std::cos(omega * static_cast<double>(i));
        sinSum += sample * std::sin(omega * static_cast<double>(i));
    }

    const double mag = (2.0 / static_cast<double>(length)) * std::sqrt(cosSum * cosSum + sinSum * sinSum);
    return static_cast<float>(mag);
}

// Helper: Calculate THD at fundamental frequency
float calculateTHD(const std::vector<float>& buffer, double fundamentalFreq, size_t startIdx, size_t length) {
    const float f1 = measureFrequencyMagnitude(buffer, fundamentalFreq, startIdx, length);
    if (f1 < 1.0e-5f) return 0.0f;

    double harmonicSumSq = 0.0;
    for (int h = 2; h <= 8; ++h) {
        const double freq = fundamentalFreq * static_cast<double>(h);
        if (freq >= kSampleRate * 0.45) break;
        const float fh = measureFrequencyMagnitude(buffer, freq, startIdx, length);
        harmonicSumSq += static_cast<double>(fh * fh);
    }

    const double thd = std::sqrt(harmonicSumSq) / static_cast<double>(f1);
    return static_cast<float>(thd * 100.0); // in percent
}

} // namespace

int main() {
    std::cout << "=================================================================\n";
    std::cout << " WDFGuitarRig TDD VST Signal Flow & Circuit Audit Test Suite\n";
    std::cout << "=================================================================\n\n";

    bool allTestsPassed = true;

    // -------------------------------------------------------------------------
    // TEST 1: Stille-Test & DC-Einschaltpuls-Eliminierung (< -100 dBFS bei 0.0 Input ab t=0)
    // -------------------------------------------------------------------------
    std::cout << "[TEST 1] Stille-Test & DC-Einschaltpuls-Eliminierung (0.0 Input ab t=0)...\n";
    {
        dsp::circuits::RigManager rig;
        rig.prepare(kSampleRate, 64);

        const dsp::circuits::RigPreset presets[] = {
            dsp::circuits::RigPreset::Bluesbreaker62,
            dsp::circuits::RigPreset::Tweed59,
            dsp::circuits::RigPreset::Blackface65,
            dsp::circuits::RigPreset::JCM800HighGain,
            dsp::circuits::RigPreset::AC30Chime
        };
        const char* presetNames[] = {
            "'62 Bluesbreaker",
            "'59 Tweed Bassman",
            "'65 Blackface",
            "'81 JCM800",
            "'63 AC30"
        };

        const size_t silenceLen = static_cast<size_t>(0.10 * kSampleRate); // 100 ms of zero input
        std::vector<float> silenceInput(silenceLen, 0.0f);

        for (size_t p = 0; p < 5; ++p) {
            rig.reset();
            rig.setRigPreset(presets[p]);

            std::vector<float> silenceOutput(silenceLen, 0.0f);
            for (size_t i = 0; i < silenceLen; ++i) {
                silenceOutput[i] = rig.processSample(silenceInput[i]);
            }

            // Analyze entire output starting from sample 0 (to catch any startup DC click)
            const auto stats = analyzeSignal(silenceOutput, 0);

            std::cout << "  Preset " << presetNames[p] << ": "
                      << "Peak = " << std::fixed << std::setprecision(2) << stats.peakDb << " dBFS "
                      << "(Lin: " << std::scientific << std::setprecision(3) << stats.peakLinear << ")\n";

            if (stats.peakDb >= -100.0f || stats.peakLinear >= 1.0e-5f) {
                std::cout << "  FAILED: Startup DC pulse or noise exceeds -100 dBFS!\n";
                allTestsPassed = false;
            } else {
                std::cout << "  PASSED (Zero-signal idle is silent < -100 dBFS, no startup DC pop)\n";
            }
        }
    }
    std::cout << "\n";

    // -------------------------------------------------------------------------
    // TEST 2: Headroom & Pegelsicherheit (< -1.0 dBFS Peak at 1.0 FS Full-Scale input)
    // -------------------------------------------------------------------------
    std::cout << "[TEST 2] Headroom & Pegelsicherheit (Alle 5 Factory Presets @ 1.0 FS Input)...\n";
    {
        dsp::circuits::RigManager rig;
        rig.prepare(kSampleRate, 64);

        const dsp::circuits::RigPreset presets[] = {
            dsp::circuits::RigPreset::Bluesbreaker62,
            dsp::circuits::RigPreset::Tweed59,
            dsp::circuits::RigPreset::Blackface65,
            dsp::circuits::RigPreset::JCM800HighGain,
            dsp::circuits::RigPreset::AC30Chime
        };
        const char* presetNames[] = {
            "'62 Bluesbreaker (KT66)",
            "'59 Tweed Bassman (6L6)",
            "'65 Blackface Deluxe (6V6)",
            "'81 JCM800 High Gain (EL34)",
            "'63 AC30 Top Boost (EL84)"
        };

        const auto inputSignal = generateSine(220.0, 0.25, 1.0f); // 220 Hz, 1.0 FS peak, 250 ms

        for (size_t p = 0; p < 5; ++p) {
            rig.reset();
            rig.setRigPreset(presets[p]);

            std::vector<float> outputSignal(inputSignal.size());
            for (size_t i = 0; i < inputSignal.size(); ++i) {
                outputSignal[i] = rig.processSample(inputSignal[i]);
            }

            const auto stats = analyzeSignal(outputSignal, 2400); // skip initial transient

            std::cout << "  Preset " << presetNames[p] << ": "
                      << "Peak = " << std::fixed << std::setprecision(2) << stats.peakDb << " dBFS "
                      << "(Lin: " << std::fixed << std::setprecision(4) << stats.peakLinear << "), "
                      << "RMS = " << std::setprecision(2) << stats.rmsDb << " dBFS\n";

            // Verification: strictly below -1.0 dBFS (and soft limiter guarantees < -0.1 dBFS, no NaN/inf, no Reaper automute)
            if (std::isnan(stats.peakLinear) || std::isinf(stats.peakLinear) || stats.peakDb >= -1.0f) {
                std::cout << "  FAILED: Peak exceeds -1.0 dBFS or is NaN/Inf!\n";
                allTestsPassed = false;
            } else if (stats.peakLinear < 0.001f) {
                std::cout << "  FAILED: Output is completely silent!\n";
                allTestsPassed = false;
            } else {
                std::cout << "  PASSED (Safe headroom < -1.0 dBFS, healthy nominal level)\n";
            }
        }
    }
    std::cout << "\n";

    // -------------------------------------------------------------------------
    // TEST 3: Gain-Regler Dynamik (THD < 5% Clean bis > 25% Crunch/Lead)
    // -------------------------------------------------------------------------
    std::cout << "[TEST 3] Gain-Regler Dynamik (Clean vs High-Gain THD)...\n";
    {
        dsp::circuits::RigManager rig;
        rig.prepare(kSampleRate, 64);

        // Low Gain Clean Test (JTM45 / Bluesbreaker with gain = 0.05)
        rig.reset();
        rig.setRigPreset(dsp::circuits::RigPreset::Bluesbreaker62);
        rig.setGain(0.05f);
        rig.setMaster(0.50f);

        const auto cleanInput = generateSine(440.0, 0.20, 0.15f); // Soft guitar input 0.15V
        std::vector<float> cleanOutput(cleanInput.size());
        for (size_t i = 0; i < cleanInput.size(); ++i) {
            cleanOutput[i] = rig.processSample(cleanInput[i]);
        }
        const float cleanTHD = calculateTHD(cleanOutput, 440.0, 4800, 2048);

        // High Gain Crunch/Lead Test (JCM800 with gain = 1.0)
        rig.reset();
        rig.setRigPreset(dsp::circuits::RigPreset::JCM800HighGain);
        rig.setGain(1.0f);
        rig.setMaster(0.85f);

        const auto leadInput = generateSine(440.0, 0.20, 0.8f);
        std::vector<float> leadOutput(leadInput.size());
        for (size_t i = 0; i < leadInput.size(); ++i) {
            leadOutput[i] = rig.processSample(leadInput[i]);
        }
        const float leadTHD = calculateTHD(leadOutput, 440.0, 4800, 2048);

        std::cout << "  Clean Setting THD: " << std::fixed << std::setprecision(2) << cleanTHD << " %\n";
        std::cout << "  Lead Crunch Setting THD: " << std::fixed << std::setprecision(2) << leadTHD << " %\n";

        if (cleanTHD < 5.0f && leadTHD > 25.0f) {
            std::cout << "  PASSED (Dynamic range from clean THD < 5% to saturated lead THD > 25%)\n";
        } else {
            std::cout << "  FAILED: Dynamic THD range not satisfied (Clean: " << cleanTHD << "%, Lead: " << leadTHD << "%)\n";
            allTestsPassed = false;
        }
    }
    std::cout << "\n";

    // -------------------------------------------------------------------------
    // TEST 4: Dioden-Klirr & Bluesbreaker-Pedal (Oberwellen k2 / k3 steigen signifikant)
    // -------------------------------------------------------------------------
    std::cout << "[TEST 4] Dioden-Klirr & Bluesbreaker-Pedal (k2 / k3 Anstieg bei 1.2V Knick)...\n";
    {
        dsp::circuits::RigManager rig;
        rig.prepare(kSampleRate, 64);
        rig.setRigPreset(dsp::circuits::RigPreset::Bluesbreaker62);
        rig.setGain(0.30f); // Clean base amp

        const auto inputSignal = generateSine(330.0, 0.20, 0.4f);

        // 1. Without Pedal
        rig.reset();
        rig.setPedalType(dsp::circuits::PedalType::None);
        std::vector<float> outNoPedal(inputSignal.size());
        for (size_t i = 0; i < inputSignal.size(); ++i) {
            outNoPedal[i] = rig.processSample(inputSignal[i]);
        }
        const float k2_noPedal = measureFrequencyMagnitude(outNoPedal, 660.0, 4800, 2048);
        const float k3_noPedal = measureFrequencyMagnitude(outNoPedal, 990.0, 4800, 2048);

        // 2. With Bluesbreaker Pedal Active (4x 1N4148 diodes conducting)
        rig.reset();
        rig.setPedalType(dsp::circuits::PedalType::Bluesbreaker);
        rig.setPedalDrive(0.85f);
        rig.setPedalTone(0.60f);
        rig.setPedalLevel(0.80f);
        std::vector<float> outWithPedal(inputSignal.size());
        for (size_t i = 0; i < inputSignal.size(); ++i) {
            outWithPedal[i] = rig.processSample(inputSignal[i]);
        }
        const float k2_withPedal = measureFrequencyMagnitude(outWithPedal, 660.0, 4800, 2048);
        const float k3_withPedal = measureFrequencyMagnitude(outWithPedal, 990.0, 4800, 2048);

        std::cout << "  No Pedal:   k2 = " << std::fixed << std::setprecision(5) << k2_noPedal
                  << ", k3 = " << std::setprecision(5) << k3_noPedal << "\n";
        std::cout << "  With Pedal: k2 = " << std::setprecision(5) << k2_withPedal
                  << ", k3 = " << std::setprecision(5) << k3_withPedal << "\n";

        if (k2_withPedal > k2_noPedal * 1.5f || k3_withPedal > k3_noPedal * 1.5f) {
            std::cout << "  PASSED (Bluesbreaker pedal generates significant k2/k3 harmonics)\n";
        } else {
            std::cout << "  FAILED: Harmonics did not rise sufficiently with Bluesbreaker pedal!\n";
            allTestsPassed = false;
        }
    }
    std::cout << "\n";

    // -------------------------------------------------------------------------
    // TEST 5: Tone Stack EQ-Hub & Frequenzselektivität (+-10 dB Regelbereich)
    // -------------------------------------------------------------------------
    std::cout << "[TEST 5] Tone Stack EQ-Hub & Frequenzselektivitaet (Bass & Treble Regelbereich)...\n";
    {
        dsp::circuits::RigManager rig;
        rig.prepare(kSampleRate, 64);
        rig.setRigPreset(dsp::circuits::RigPreset::Bluesbreaker62);
        rig.setGain(0.15f); // Clean base amp setting for linear EQ range measurement

        // Bass test @ 100 Hz
        const auto bassInput = generateSine(100.0, 0.20, 0.15f);

        rig.reset();
        rig.setBass(0.0f);
        std::vector<float> bassMinOut(bassInput.size());
        for (size_t i = 0; i < bassInput.size(); ++i) bassMinOut[i] = rig.processSample(bassInput[i]);
        const float bassMinMag = measureFrequencyMagnitude(bassMinOut, 100.0, 4800, 2048);

        rig.reset();
        rig.setBass(1.0f);
        std::vector<float> bassMaxOut(bassInput.size());
        for (size_t i = 0; i < bassInput.size(); ++i) bassMaxOut[i] = rig.processSample(bassInput[i]);
        const float bassMaxMag = measureFrequencyMagnitude(bassMaxOut, 100.0, 4800, 2048);

        const float bassRangeDb = 20.0f * std::log10((bassMaxMag + 1.0e-6f) / (bassMinMag + 1.0e-6f));

        // Treble test @ 3500 Hz
        const auto trebleInput = generateSine(3500.0, 0.20, 0.15f);

        rig.reset();
        rig.setBass(0.5f);
        rig.setTreble(0.0f);
        std::vector<float> trebleMinOut(trebleInput.size());
        for (size_t i = 0; i < trebleInput.size(); ++i) trebleMinOut[i] = rig.processSample(trebleInput[i]);
        const float trebleMinMag = measureFrequencyMagnitude(trebleMinOut, 3500.0, 4800, 2048);

        rig.reset();
        rig.setTreble(1.0f);
        std::vector<float> trebleMaxOut(trebleInput.size());
        for (size_t i = 0; i < trebleInput.size(); ++i) trebleMaxOut[i] = rig.processSample(trebleInput[i]);
        const float trebleMaxMag = measureFrequencyMagnitude(trebleMaxOut, 3500.0, 4800, 2048);

        const float trebleRangeDb = 20.0f * std::log10((trebleMaxMag + 1.0e-6f) / (trebleMinMag + 1.0e-6f));

        std::cout << "  Bass Control Range (100 Hz):   " << std::fixed << std::setprecision(2) << bassRangeDb << " dB\n";
        std::cout << "  Treble Control Range (3.5 kHz): " << std::fixed << std::setprecision(2) << trebleRangeDb << " dB\n";

        if (bassRangeDb >= 8.0f && trebleRangeDb >= 8.0f) {
            std::cout << "  PASSED (Tone stack frequency selectivity is distinct and effective)\n";
        } else {
            std::cout << "  FAILED: Tone stack control range insufficient!\n";
            allTestsPassed = false;
        }
    }
    std::cout << "\n";

    std::cout << "=================================================================\n";
    if (allTestsPassed) {
        std::cout << " ALL 5 TESTS PASSED SUCCESSFULLY!\n";
    } else {
        std::cout << " SOME TESTS FAILED!\n";
    }
    std::cout << "=================================================================\n";

    return allTestsPassed ? 0 : 1;
}
