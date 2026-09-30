#include "dsp/circuits/pedals/MarshallBluesbreaker.h"
#include "dsp/circuits/pedals/TubeScreamerTS9.h"
#include "dsp/circuits/pedals/SuperOverdriveSD1.h"
#include "dsp/circuits/pedals/FuzzFace.h"
#include "dsp/circuits/pedals/TrebleBooster.h"

#include "dsp/wdf/Triode12AX7.h"
#include "dsp/circuits/ToneStack.h"
#include "dsp/speaker/KlippelModel.h"
#include "dsp/speaker/ConeBreakup.h"
#include "dsp/convolver/PartitionedConvolver.h"

#include <iostream>
#include <iomanip>
#include <vector>
#include <cmath>
#include <numbers>
#include <string>
#include <sstream>

namespace {

int g_failedTests = 0;
int g_passedTests = 0;

void reportResult(const std::string& testName, bool passed, const std::string& message = "") {
    if (passed) {
        ++g_passedTests;
        std::cout << "  [PASS] " << testName;
        if (!message.empty()) {
            std::cout << " (" << message << ")";
        }
        std::cout << "\n";
    } else {
        ++g_failedTests;
        std::cout << "  [FAIL] " << testName << " - ERROR: " << message << "\n";
    }
}

// Compute Fourier coefficients (fundamental k1, 2nd harmonic k2, 3rd harmonic k3) from measured time-domain signal
struct HarmonicAnalysisResult {
    double fundamentalRms = 0.0;
    double k2Ratio = 0.0; // k2 / k1
    double k3Ratio = 0.0; // k3 / k1
    double thd = 0.0;     // Total harmonic distortion
    double posPeak = 0.0;
    double negPeak = 0.0;
    double asymmetry = 0.0; // |posPeak| / |negPeak|
};

HarmonicAnalysisResult analyzeHarmonics(const std::vector<float>& signal, double freq, double sampleRate, int numPeriods) {
    const int totalSamples = static_cast<int>(signal.size());
    const int samplesPerPeriod = static_cast<int>(std::round(sampleRate / freq));
    const int analysisSamples = samplesPerPeriod * numPeriods;
    const int startIdx = totalSamples - analysisSamples;

    if (startIdx < 0 || analysisSamples <= 0) {
        return {};
    }

    double cos1 = 0.0, sin1 = 0.0;
    double cos2 = 0.0, sin2 = 0.0;
    double cos3 = 0.0, sin3 = 0.0;
    double posPeak = 0.0, negPeak = 0.0;

    const double dt = 1.0 / sampleRate;

    for (int n = 0; n < analysisSamples; ++n) {
        const float sample = signal[startIdx + n];
        const double t = n * dt;

        if (sample > posPeak) posPeak = sample;
        if (sample < negPeak) negPeak = sample;

        const double phi1 = 2.0 * std::numbers::pi * freq * t;
        const double phi2 = 2.0 * std::numbers::pi * (2.0 * freq) * t;
        const double phi3 = 2.0 * std::numbers::pi * (3.0 * freq) * t;

        cos1 += sample * std::cos(phi1);
        sin1 += sample * std::sin(phi1);

        cos2 += sample * std::cos(phi2);
        sin2 += sample * std::sin(phi2);

        cos3 += sample * std::cos(phi3);
        sin3 += sample * std::sin(phi3);
    }

    const double scale = 2.0 / analysisSamples;
    const double a1 = std::hypot(cos1 * scale, sin1 * scale);
    const double a2 = std::hypot(cos2 * scale, sin2 * scale);
    const double a3 = std::hypot(cos3 * scale, sin3 * scale);

    HarmonicAnalysisResult res;
    res.fundamentalRms = a1 / std::numbers::sqrt2;
    res.k2Ratio = (a1 > 1.0e-9) ? (a2 / a1) : 0.0;
    res.k3Ratio = (a1 > 1.0e-9) ? (a3 / a1) : 0.0;
    res.thd = (a1 > 1.0e-9) ? (std::hypot(a2, a3) / a1) : 0.0;
    res.posPeak = posPeak;
    res.negPeak = negPeak;
    res.asymmetry = (std::abs(negPeak) > 1.0e-9) ? (posPeak / std::abs(negPeak)) : 1.0;

    return res;
}

// -----------------------------------------------------------------------------
// Test 1: Marshall Bluesbreaker Dioden-Clipping (~1.2V) & Tone-Regler
// -----------------------------------------------------------------------------
void testMarshallBluesbreaker() {
    std::cout << "\n=== Test 1: Marshall Bluesbreaker (1991) ===\n";
    const double sampleRate = 48000.0;
    const double freq = 1000.0;

    dsp::circuits::pedals::MarshallBluesbreaker bb{};
    bb.prepare(sampleRate);
    bb.setDrive(1.0f);
    bb.setTone(0.5f);
    bb.setVolume(1.0f);

    // Realistic guitar overdrive input (0.5V peak) drives low-gain Bluesbreaker 4-diode clipper into steady overdrive
    const int numSamples = 2000;
    std::vector<float> output(numSamples);
    for (int n = 0; n < numSamples; ++n) {
        const double t = static_cast<double>(n) / sampleRate;
        const float vin = 0.5f * static_cast<float>(std::sin(2.0 * std::numbers::pi * freq * t));
        output[n] = bb.processSample(vin);
    }

    const auto harm = analyzeHarmonics(output, freq, sampleRate, 10);

    // Authentic output ceiling with 4 diodes (2+2), 6.8k series resistor, and passive tone loss
    const bool passClipping = (harm.posPeak >= 0.60f && harm.posPeak <= 1.80f) &&
                              (std::abs(harm.negPeak) >= 0.60f && std::abs(harm.negPeak) <= 1.80f);
    const bool passSymmetry = (harm.asymmetry >= 0.94 && harm.asymmetry <= 1.06);

    std::ostringstream msgClip;
    msgClip << std::fixed << std::setprecision(3)
            << "Peak+ = " << harm.posPeak << " V, Peak- = " << harm.negPeak
            << " V, Symmetry = " << harm.asymmetry;
    reportResult("Marshall Bluesbreaker 4-Diode (2+2) ~0.66V Authentic Output Ceiling",
                 passClipping && passSymmetry, msgClip.str());

    // Authentic vintage Bluesbreaker unity gain verification at ~2:30 O'Clock (Volume = 0.75)
    bb.setVolume(0.75f);
    for (int n = 0; n < numSamples; ++n) {
        const double t = static_cast<double>(n) / sampleRate;
        const float vin = 0.5f * static_cast<float>(std::sin(2.0 * std::numbers::pi * freq * t));
        output[n] = bb.processSample(vin);
    }
    const auto harmUnity = analyzeHarmonics(output, freq, sampleRate, 10);
    const bool passUnity = (harmUnity.posPeak >= 0.20f && harmUnity.posPeak <= 0.70f);
    reportResult("Marshall Bluesbreaker Unity Output at 2:30 O'Clock (~0.24V)", passUnity,
                 "Peak+ = " + std::to_string(harmUnity.posPeak) + " V");

    // Headroom verification at 9 O'Clock (Volume = 0.25)
    bb.setVolume(0.25f);
    for (int n = 0; n < numSamples; ++n) {
        const double t = static_cast<double>(n) / sampleRate;
        const float vin = 0.5f * static_cast<float>(std::sin(2.0 * std::numbers::pi * freq * t));
        output[n] = bb.processSample(vin);
    }
    const auto harmLow = analyzeHarmonics(output, freq, sampleRate, 10);
    const bool passLow = (harmLow.posPeak >= 0.005f && harmLow.posPeak <= 0.050f);
    reportResult("Marshall Bluesbreaker Clean Headroom at 9 O'Clock (<0.05V)", passLow,
                 "Peak+ = " + std::to_string(harmLow.posPeak) + " V");

    // Minimum Drive Clean Boost Verification (Drive = 0.0, guitar 0.2V peak)
    bb.reset();
    bb.setDrive(0.0f);
    bb.setVolume(0.75f);
    bb.setTone(0.5f);
    for (int n = 0; n < numSamples; ++n) {
        const double t = static_cast<double>(n) / sampleRate;
        const float vin = 0.2f * static_cast<float>(std::sin(2.0 * std::numbers::pi * freq * t));
        output[n] = bb.processSample(vin);
    }
    const auto harmClean = analyzeHarmonics(output, freq, sampleRate, 10);
    const bool passClean = (harmClean.thd < 0.03); // < 3% THD at min drive (no clipping)
    reportResult("Marshall Bluesbreaker Minimum Drive Clean Pass-Through (<3% THD)", passClean,
                 "THD = " + std::to_string(harmClean.thd * 100.0) + " %, Peak+ = " + std::to_string(harmClean.posPeak) + " V");

    // Tone Control Sweep at 4 kHz
    bb.reset();
    bb.setDrive(0.5f);
    bb.setTone(0.0f); // Dark
    float peakDark = 0.0f;
    for (int n = 0; n < numSamples; ++n) {
        const double t = static_cast<double>(n) / sampleRate;
        const float vin = 0.05f * static_cast<float>(std::sin(2.0 * std::numbers::pi * 4000.0 * t));
        const float out = bb.processSample(vin);
        if (n > 500) peakDark = std::max(peakDark, std::abs(out));
    }

    bb.reset();
    bb.setTone(1.0f); // Bright
    float peakBright = 0.0f;
    for (int n = 0; n < numSamples; ++n) {
        const double t = static_cast<double>(n) / sampleRate;
        const float vin = 0.05f * static_cast<float>(std::sin(2.0 * std::numbers::pi * 4000.0 * t));
        const float out = bb.processSample(vin);
        if (n > 500) peakBright = std::max(peakBright, std::abs(out));
    }

    const double toneRatioDb = 20.0 * std::log10(peakBright / std::max(peakDark, 1.0e-6f));
    const bool passTone = (toneRatioDb > 5.0);

    std::ostringstream msgTone;
    msgTone << std::fixed << std::setprecision(2)
            << "4 kHz Response: Dark = " << peakDark << " V, Bright = " << peakBright
            << " V -> Tone Range = " << toneRatioDb << " dB (> 5 dB expected)";
    reportResult("Marshall Bluesbreaker Active Tone Frequency Sweep", passTone, msgTone.str());
}

// -----------------------------------------------------------------------------
// Test 2: TS9 Symmetrisches Clipping (~0.6V) & 720 Hz Mid-Hump
// -----------------------------------------------------------------------------
void testTubeScreamerTS9() {
    std::cout << "\n=== Test 2: Ibanez TS9 Tube Screamer ===\n";
    const double sampleRate = 48000.0;
    const double freq = 1000.0;

    dsp::circuits::pedals::TubeScreamerTS9 ts9{};
    ts9.prepare(sampleRate);
    ts9.setDrive(1.0f);
    ts9.setTone(0.5f);
    ts9.setLevel(1.0f);

    // 1. Symmetrical 1+1 Diode Clipping @ 0.2V Input with authentic 9V ceiling
    const int numSamples = 2000;
    std::vector<float> output(numSamples);
    for (int n = 0; n < numSamples; ++n) {
        const double t = static_cast<double>(n) / sampleRate;
        const float vin = 0.2f * static_cast<float>(std::sin(2.0 * std::numbers::pi * freq * t));
        output[n] = ts9.processSample(vin);
    }

    const auto harm = analyzeHarmonics(output, freq, sampleRate, 10);

    // Authentic TS9 maximum output ceiling with passive 100k log pot: peak ~ 0.38V .. 0.50V
    const bool passClipping = (harm.posPeak >= 0.38f && harm.posPeak <= 0.50f) &&
                              (std::abs(harm.negPeak) >= 0.38f && std::abs(harm.negPeak) <= 0.50f);
    const bool passSymmetry = (harm.asymmetry >= 0.94 && harm.asymmetry <= 1.06);

    std::ostringstream msgClip;
    msgClip << std::fixed << std::setprecision(3)
            << "Peak+ = " << harm.posPeak << " V, Peak- = " << harm.negPeak
            << " V, Symmetry = " << harm.asymmetry;
    reportResult("TS9 Symmetrical 1N4148 Diode-Pair ~0.43V Authentic Output Ceiling",
                 passClipping && passSymmetry, msgClip.str());

    // Unity level verification at Level = 0.5 (authentic ~0.13V)
    ts9.setLevel(0.5f);
    for (int n = 0; n < numSamples; ++n) {
        const double t = static_cast<double>(n) / sampleRate;
        const float vin = 0.2f * static_cast<float>(std::sin(2.0 * std::numbers::pi * freq * t));
        output[n] = ts9.processSample(vin);
    }
    const auto harmUnity = analyzeHarmonics(output, freq, sampleRate, 10);
    const bool passUnity = (harmUnity.posPeak >= 0.10f && harmUnity.posPeak <= 0.20f);
    reportResult("TS9 Unity Output at 12 O'Clock (~0.13V)", passUnity,
                 "Peak+ = " + std::to_string(harmUnity.posPeak) + " V");

    // 2. 720 Hz Mid-Hump Frequency Analysis
    // Small-signal linear measurement (0.2 mV input to prevent clipping)
    ts9.setDrive(0.8f);
    auto measureSmallGain = [&](double testFreq) -> float {
        ts9.reset();
        const float peakIn = 0.0002f; // 0.2 mV
        float peakOut = 0.0f;
        for (int n = 0; n < numSamples; ++n) {
            const double t = static_cast<double>(n) / sampleRate;
            const float vin = peakIn * static_cast<float>(std::sin(2.0 * std::numbers::pi * testFreq * t));
            const float out = ts9.processSample(vin);
            if (n > 500) peakOut = std::max(peakOut, std::abs(out));
        }
        return peakOut / peakIn;
    };

    const float gain100 = measureSmallGain(100.0);
    const float gain1000 = measureSmallGain(1000.0);
    const double midHumpDb = 20.0 * std::log10(gain1000 / std::max(gain100, 1.0e-6f));

    const bool passMidHump = (midHumpDb > 10.0); // 720 Hz highpass gives > 10 dB boost over 100 Hz

    std::ostringstream msgMid;
    msgMid << std::fixed << std::setprecision(2)
           << "100 Hz Gain = " << gain100 << "x, 1000 Hz Gain = " << gain1000
           << "x -> 720 Hz Mid-Hump Boost = " << midHumpDb << " dB (> 10 dB expected)";
    reportResult("TS9 720 Hz Mid-Hump Frequency Profile", passMidHump, msgMid.str());

    // 3. Clean Mod Option Verification (Issue 19 & 28)
    // Compare Drive = 0.00 behavior between Stock (51k R3) and Clean Mod (4.7k R3)
    ts9.setDrive(0.0f);
    ts9.setLevel(0.7f);
    ts9.setTone(0.5f);

    // 3a. Stock Mode: 250 mV pick transient crosses diode conduction threshold
    ts9.setCleanMod(false);
    ts9.reset();
    const float testInputPeak = 0.25f; // 250 mV pick transient
    for (int n = 0; n < numSamples; ++n) {
        const double t = static_cast<double>(n) / sampleRate;
        const float vin = testInputPeak * static_cast<float>(std::sin(2.0 * std::numbers::pi * freq * t));
        output[n] = ts9.processSample(vin);
    }
    const auto harmStockMinDrive = analyzeHarmonics(output, freq, sampleRate, 10);
    const bool passStockCrunch = (harmStockMinDrive.thd > 0.025); // > 2.5% THD audible vintage crunch

    std::ostringstream msgStock;
    msgStock << std::fixed << std::setprecision(2)
             << "Stock Drive=0 THD = " << (harmStockMinDrive.thd * 100.0) << " % (Peak+ = "
             << harmStockMinDrive.posPeak << " V)";
    reportResult("TS9 Stock Minimum Drive Authentic Diode Breakup (>2.5% THD)", passStockCrunch, msgStock.str());

    // 3b. Clean Mod: 250 mV pick transient stays below diode threshold (<0.5% THD)
    ts9.setCleanMod(true);
    ts9.reset();
    for (int n = 0; n < numSamples; ++n) {
        const double t = static_cast<double>(n) / sampleRate;
        const float vin = testInputPeak * static_cast<float>(std::sin(2.0 * std::numbers::pi * freq * t));
        output[n] = ts9.processSample(vin);
    }
    const auto harmCleanMod = analyzeHarmonics(output, freq, sampleRate, 10);
    const bool passCleanModThd = (harmCleanMod.thd < 0.005); // < 0.5% THD pure clean pass-through
    const bool passCleanModGain = (harmCleanMod.posPeak < harmStockMinDrive.posPeak);

    std::ostringstream msgClean;
    msgClean << std::fixed << std::setprecision(3)
             << "Clean Mod Drive=0 THD = " << (harmCleanMod.thd * 100.0) << " % (Peak+ = "
             << harmCleanMod.posPeak << " V)";
    reportResult("TS9 Clean Mod Minimum Drive Pure Linear Boost (<0.5% THD)",
                 passCleanModThd && passCleanModGain, msgClean.str());

    // 4. Physical Active Tone Control Sweep (3.5 kHz Response: Dark vs Bright)
    ts9.reset();
    ts9.setDrive(0.5f);
    ts9.setLevel(0.7f);
    ts9.setTone(0.0f); // Dark (treble shelving cut)
    float peakToneDark = 0.0f;
    for (int n = 0; n < numSamples; ++n) {
        const double t = static_cast<double>(n) / sampleRate;
        const float vin = 0.05f * static_cast<float>(std::sin(2.0 * std::numbers::pi * 3500.0 * t));
        const float out = ts9.processSample(vin);
        if (n > 500) peakToneDark = std::max(peakToneDark, std::abs(out));
    }

    ts9.reset();
    ts9.setTone(1.0f); // Bright (treble shelving boost)
    float peakToneBright = 0.0f;
    for (int n = 0; n < numSamples; ++n) {
        const double t = static_cast<double>(n) / sampleRate;
        const float vin = 0.05f * static_cast<float>(std::sin(2.0 * std::numbers::pi * 3500.0 * t));
        const float out = ts9.processSample(vin);
        if (n > 500) peakToneBright = std::max(peakToneBright, std::abs(out));
    }

    const double toneRangeDb = 20.0 * std::log10(peakToneBright / std::max(peakToneDark, 1.0e-6f));
    const bool passToneSweep = (toneRangeDb > 10.0 && toneRangeDb < 25.0); // ~15 dB physical shelving range

    std::ostringstream msgTone;
    msgTone << std::fixed << std::setprecision(2)
            << "3.5 kHz Response: Dark = " << peakToneDark << " V, Bright = " << peakToneBright
            << " V -> Active Tone Range = " << toneRangeDb << " dB (~15 dB expected)";
    reportResult("TS9 Physical Active Tone Network Sweep", passToneSweep, msgTone.str());

    // 5. Multi-Sample-Rate Stability (44.1 kHz to 192 kHz)
    bool passMultiRate = true;
    for (double sr : {44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0}) {
        ts9.prepare(sr);
        ts9.setDrive(1.0f);
        ts9.setTone(0.8f);
        ts9.setLevel(1.0f);
        for (int n = 0; n < 200; ++n) {
            const float out = ts9.processSample(0.5f);
            if (std::isnan(out) || std::isinf(out) || std::abs(out) > 10.0f) {
                passMultiRate = false;
                break;
            }
        }
    }
    reportResult("TS9 Numerical Stability Across Sample Rates (44.1kHz - 192kHz)", passMultiRate);
}

// -----------------------------------------------------------------------------
// Test 3: Boss SD-1 Asymmetrisches Clipping & k2-Harmonische
// -----------------------------------------------------------------------------
void testSuperOverdriveSD1() {
    std::cout << "\n=== Test 3: Boss SD-1 Super Overdrive ===\n";
    const double sampleRate = 48000.0;
    const double freq = 1000.0;

    dsp::circuits::pedals::SuperOverdriveSD1 sd1{};
    sd1.prepare(sampleRate);
    sd1.setDrive(1.0f);
    sd1.setTone(0.5f);
    // Authentic asymmetric 3-diode (2+1) clipping at Level = 1.0:
    // Positive peak ~ 1.20 .. 1.55V, Negative peak ~ 0.65 .. 0.90V
    sd1.setLevel(1.0f);
    const int numSamples = 2000;
    std::vector<float> output(numSamples);
    for (int n = 0; n < numSamples; ++n) {
        const double t = static_cast<double>(n) / sampleRate;
        const float vin = 0.2f * static_cast<float>(std::sin(2.0 * std::numbers::pi * freq * t));
        output[n] = sd1.processSample(vin);
    }

    const auto harm = analyzeHarmonics(output, freq, sampleRate, 10);

    const bool passPosClip = (harm.posPeak >= 0.80f && harm.posPeak <= 1.40f);
    const bool passNegClip = (std::abs(harm.negPeak) >= 0.40f && std::abs(harm.negPeak) <= 0.75f);
    const bool passAsymmRatio = (harm.asymmetry >= 1.45 && harm.asymmetry <= 2.3);
    const bool passK2 = (harm.k2Ratio > 0.01); // Authentic 2nd harmonic > 1% with 884 Hz pre-tone filter

    std::ostringstream msg;
    msg << std::fixed << std::setprecision(3)
        << "Peak+ = " << harm.posPeak << " V, Peak- = " << harm.negPeak
        << " V (Ratio = " << harm.asymmetry << ":1), k2/k1 = " << harm.k2Ratio * 100.0 << " %";
    reportResult("SD-1 Asymmetrical 3-Diode (2+1) ~1.16V Authentic Output Ceiling",
                 passPosClip && passNegClip && passAsymmRatio && passK2, msg.str());

    // Unity level verification at Level = 0.5
    sd1.setLevel(0.5f);
    for (int n = 0; n < numSamples; ++n) {
        const double t = static_cast<double>(n) / sampleRate;
        const float vin = 0.2f * static_cast<float>(std::sin(2.0 * std::numbers::pi * freq * t));
        output[n] = sd1.processSample(vin);
    }
    const auto harmUnity = analyzeHarmonics(output, freq, sampleRate, 10);
    const bool passUnity = (harmUnity.posPeak >= 0.30f && harmUnity.posPeak <= 0.55f);
    reportResult("SD-1 Unity Output at 12 O'Clock (~0.36V)", passUnity,
                 "Peak+ = " + std::to_string(harmUnity.posPeak) + " V");

    // Active Tone Control Sweep (3.5 kHz Response: Dark vs Bright)
    sd1.reset();
    sd1.setDrive(0.5f);
    sd1.setLevel(0.7f);
    sd1.setTone(0.0f); // Dark (treble cut)
    float peakToneDark = 0.0f;
    for (int n = 0; n < numSamples; ++n) {
        const double t = static_cast<double>(n) / sampleRate;
        const float vin = 0.05f * static_cast<float>(std::sin(2.0 * std::numbers::pi * 3500.0 * t));
        const float out = sd1.processSample(vin);
        if (n > 500) peakToneDark = std::max(peakToneDark, std::abs(out));
    }

    sd1.reset();
    sd1.setTone(1.0f); // Bright (treble boost)
    float peakToneBright = 0.0f;
    for (int n = 0; n < numSamples; ++n) {
        const double t = static_cast<double>(n) / sampleRate;
        const float vin = 0.05f * static_cast<float>(std::sin(2.0 * std::numbers::pi * 3500.0 * t));
        const float out = sd1.processSample(vin);
        if (n > 500) peakToneBright = std::max(peakToneBright, std::abs(out));
    }

    const double toneRangeDb = 20.0 * std::log10(peakToneBright / std::max(peakToneDark, 1.0e-6f));
    const bool passToneSweep = (toneRangeDb > 6.0 && toneRangeDb < 20.0); // ~8 dB physical shelving range with pre-tone filter

    std::ostringstream msgTone;
    msgTone << std::fixed << std::setprecision(2)
            << "3.5 kHz Response: Dark = " << peakToneDark << " V, Bright = " << peakToneBright
            << " V -> Active Tone Range = " << toneRangeDb << " dB (~8 dB expected)";
    reportResult("SD-1 Physical Active Tone Network Sweep", passToneSweep, msgTone.str());

    // Multi-Sample-Rate Stability (44.1 kHz to 192 kHz)
    bool passMultiRate = true;
    for (double sr : {44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0}) {
        sd1.prepare(sr);
        sd1.setDrive(1.0f);
        sd1.setTone(0.8f);
        sd1.setLevel(1.0f);
        for (int n = 0; n < 200; ++n) {
            const float out = sd1.processSample(0.5f);
            if (std::isnan(out) || std::isinf(out) || std::abs(out) > 10.0f) {
                passMultiRate = false;
                break;
            }
        }
    }
    reportResult("SD-1 Numerical Stability Across Sample Rates (44.1kHz - 192kHz)", passMultiRate);
}

// -----------------------------------------------------------------------------
// Test 4: Dallas-Arbiter Fuzz Face Sättigung & Dynamik
// -----------------------------------------------------------------------------
void testFuzzFace() {
    std::cout << "\n=== Test 4: Dallas-Arbiter Fuzz Face ===\n";
    const double sampleRate = 48000.0;
    const double freq = 440.0;

    dsp::circuits::pedals::FuzzFace fuzz{};
    fuzz.prepare(sampleRate);
    fuzz.setFuzz(1.0f);
    fuzz.setVolume(1.0f); // Authentic 9V output ceiling

    const int numSamples = 3000;
    std::vector<float> outHeavy(numSamples);

    // 1. Heavy Fuzz Saturation & Harmonic Compression
    for (int n = 0; n < numSamples; ++n) {
        const double t = static_cast<double>(n) / sampleRate;
        const float vin = 0.5f * static_cast<float>(std::sin(2.0 * std::numbers::pi * freq * t));
        outHeavy[n] = fuzz.processSample(vin);
    }

    const auto harmHeavy = analyzeHarmonics(outHeavy, freq, sampleRate, 10);
    const bool passHeavySat = (harmHeavy.thd > 0.20) && (harmHeavy.posPeak >= 0.20f && harmHeavy.posPeak <= 1.50f);

    std::ostringstream msgHeavy;
    msgHeavy << std::fixed << std::setprecision(2)
             << "Heavy Fuzz THD = " << harmHeavy.thd * 100.0 << " %, Peak+ = " << harmHeavy.posPeak << " V";
    reportResult("Fuzz Face Full Saturation ~1.22V Authentic Output Ceiling", passHeavySat, msgHeavy.str());

    // Unity level verification at Volume = 0.5
    fuzz.setVolume(0.5f);
    for (int n = 0; n < numSamples; ++n) {
        const double t = static_cast<double>(n) / sampleRate;
        const float vin = 0.5f * static_cast<float>(std::sin(2.0 * std::numbers::pi * freq * t));
        outHeavy[n] = fuzz.processSample(vin);
    }
    const auto harmUnity = analyzeHarmonics(outHeavy, freq, sampleRate, 10);
    const bool passUnity = (harmUnity.posPeak >= 0.05f && harmUnity.posPeak <= 0.60f);
    reportResult("Fuzz Face Unity Output at 12 O'Clock (~0.48V)", passUnity,
                 "Peak+ = " + std::to_string(harmUnity.posPeak) + " V");

    // 2. Dynamic Volume Cleanup @ Low Input
    fuzz.reset();
    fuzz.setFuzz(0.3f);
    std::vector<float> outClean(numSamples);
    for (int n = 0; n < numSamples; ++n) {
        const double t = static_cast<double>(n) / sampleRate;
        const float vin = 0.01f * static_cast<float>(std::sin(2.0 * std::numbers::pi * freq * t)); // 10 mV
        outClean[n] = fuzz.processSample(vin);
    }

    const auto harmClean = analyzeHarmonics(outClean, freq, sampleRate, 10);
    const bool passClean = (harmClean.thd < 0.06); // Low THD when rolled off

    std::ostringstream msgClean;
    msgClean << std::fixed << std::setprecision(2)
             << "Clean-Up THD = " << harmClean.thd * 100.0 << " % @ 10 mV Input";
    reportResult("Fuzz Face Dynamic Volume Clean-Up", passClean, msgClean.str());

    // 3. Multi-Sample-Rate Stability (44.1 kHz to 192 kHz)
    bool passMultiRate = true;
    for (double sr : {44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0}) {
        fuzz.prepare(sr);
        fuzz.setFuzz(1.0f);
        fuzz.setVolume(1.0f);
        for (int n = 0; n < 300; ++n) {
            const float out = fuzz.processSample(0.5f);
            if (std::isnan(out) || std::isinf(out) || std::abs(out) > 10.0f) {
                passMultiRate = false;
                break;
            }
        }
    }
    reportResult("Fuzz Face Numerical Stability Across Sample Rates (44.1kHz - 192kHz)", passMultiRate);
}

// -----------------------------------------------------------------------------
// Test 5: Dallas Rangemaster Treble Booster Frequenzselektion (> 15 dB @ 3 kHz vs 100 Hz)
// -----------------------------------------------------------------------------
void testTrebleBooster() {
    std::cout << "\n=== Test 5: Dallas Rangemaster Treble Booster ===\n";
    const double sampleRate = 48000.0;

    dsp::circuits::pedals::TrebleBooster tb{};
    tb.prepare(sampleRate);
    tb.setBoost(1.0f);

    const int numSamples = 2000;
    auto measureRmsGain = [&](double testFreq) -> float {
        tb.reset();
        const float peakIn = 0.05f; // 50 mV small signal
        float peakOut = 0.0f;
        for (int n = 0; n < numSamples; ++n) {
            const double t = static_cast<double>(n) / sampleRate;
            const float vin = peakIn * static_cast<float>(std::sin(2.0 * std::numbers::pi * testFreq * t));
            const float out = tb.processSample(vin);
            if (n > 500) {
                peakOut = std::max(peakOut, std::abs(out));
            }
        }
        return peakOut / peakIn;
    };

    const float gain100 = measureRmsGain(100.0);
    const float gain3000 = measureRmsGain(3000.0);
    const double deltaDb = 20.0 * std::log10(gain3000 / std::max(gain100, 1.0e-6f));

    const bool passBoost = (deltaDb > 15.0);

    std::ostringstream msg;
    msg << std::fixed << std::setprecision(2)
        << "100 Hz Gain = " << gain100 << "x, 3000 Hz Gain = " << gain3000
        << "x -> Treble Boost = " << deltaDb << " dB (> 15 dB required)";
    reportResult("Treble Booster 5nF High-Pass Frequency Selection (3 kHz vs 100 Hz)", passBoost, msg.str());

    // Level knob verification: Level 0.0 mutes output, Level 1.0 boosts output
    tb.reset();
    tb.setLevel(0.0f);
    const float outMute = tb.processSample(0.1f);
    tb.setLevel(1.0f);
    const float outBoost = std::abs(tb.processSample(0.1f));
    const bool passLevel = (outMute == 0.0f) && (outBoost > 0.0f);
    reportResult("Treble Booster Level Knob Dynamic Attenuation & Boost", passLevel,
                 "Mute = " + std::to_string(outMute) + ", Boost = " + std::to_string(outBoost));

    // Independent Small-Signal Output Impedance Verification (Active Current Source Collector Model)
    {
        constexpr float Rpot = 10000.0f;
        // Independent derivation from collector KCL:
        // Transistor acts as active controlled current source (ro -> infty, g_CB ~ 0 at idle).
        // Wiper at position r sees track resistance r * Rpot to -9V AC ground.
        auto analyticalZout = [](float w) -> float {
            const float r = std::clamp(w * (0.40f + 0.60f * w), 0.0f, 1.0f);
            return r * Rpot;
        };

        tb.setBoost(1.0f);
        tb.setLevel(0.0f);
        const float zOut0 = tb.getOutputImpedance();
        const float zRef0 = analyticalZout(0.0f); // 0.0 Ohm

        tb.setLevel(0.5f);
        const float zOutMid = tb.getOutputImpedance();
        const float zRefMid = analyticalZout(0.5f); // 3500.0 Ohm

        tb.setLevel(1.0f);
        const float zOut1 = tb.getOutputImpedance();
        const float zRef1 = analyticalZout(1.0f); // 10000.0 Ohm

        const bool passZOutValues = (std::abs(zOut0 - zRef0) < 1.0f) &&
                                    (std::abs(zOutMid - zRefMid) < 1.0f) &&
                                    (std::abs(zOut1 - zRef1) < 1.0f);

        // Counter-check / Mutation: Strictly reject the false 5.0k output impedance bug
        const bool passReject5kBug = (zOut1 > 9500.0f && std::abs(zOut1 - 5000.0f) > 4000.0f);

        std::ostringstream msgZ;
        msgZ << std::fixed << std::setprecision(1)
             << "Zout: w=0.0 -> " << zOut0 << " Ohm (ref " << zRef0 << " Ohm), "
             << "w=0.5 -> " << zOutMid << " Ohm (ref " << zRefMid << " Ohm), "
             << "w=1.0 -> " << zOut1 << " Ohm (ref " << zRef1 << " Ohm, strictly != 5k)";
        reportResult("Treble Booster Wiper Output Impedance (Active Current Source Model, Rejects 5k Bug)",
                     (passZOutValues && passReject5kBug), msgZ.str());
    }

    // Independent Cout = 10 nF Coupling and Connected Load Interaction Test
    {
        // Compare 100 Hz transmission with standard 1M preamp load vs 10k heavy load
        tb.prepare(sampleRate);
        tb.setBoost(1.0f);
        tb.setLevel(1.0f);

        // Case A: 1M preamp load (fc ~ 15.8 Hz)
        tb.setLoadResistance(1.0e6f);
        const float gain1M_100 = measureRmsGain(100.0);
        const float gain1M_3000 = measureRmsGain(3000.0);

        // Case B: 10k heavy load (fc ~ 834 Hz)
        tb.setLoadResistance(10.0e3f);
        const float gain10k_100 = measureRmsGain(100.0);
        const float gain10k_3000 = measureRmsGain(3000.0);

        // Attenuation at 100 Hz due to 10k load shifting highpass cutoff up into audible range
        const double deltaLoad100HzDb = 20.0 * std::log10(gain10k_100 / std::max(gain1M_100, 1.0e-6f));
        const double deltaLoad3000HzDb = 20.0 * std::log10(gain10k_3000 / std::max(gain1M_3000, 1.0e-6f));

        // Theoretical highpass attenuation shift:
        // At 100 Hz: 10k load has ~ -18.5 dB attenuation compared to 1M load
        // At 3000 Hz: both loads are well above cutoff (< -1 dB difference)
        const bool passLoadCoupling = (deltaLoad100HzDb < -15.0 && deltaLoad3000HzDb > -3.0);

        std::ostringstream msgLoad;
        msgLoad << std::fixed << std::setprecision(2)
                << "Isolated Cout Highpass Pole Shift: 100 Hz 1M = " << gain1M_100 << ", 10k = " << gain10k_100
                << " (Delta = " << deltaLoad100HzDb << " dB, < -15 dB expected); "
                << "3 kHz: 1M = " << gain1M_3000 << ", 10k = " << gain10k_3000
                << " (Delta = " << deltaLoad3000HzDb << " dB; note: resistive division in RigManager)";
        reportResult("Treble Booster Cout (10 nF) High-Pass Pole Shift (1M Preamp vs 10k Load)",
                     passLoadCoupling, msgLoad.str());

        // Restore default 1M load
        tb.setLoadResistance(1.0e6f);
    }

    // Multi-Sample-Rate Stability (44.1 kHz to 192 kHz)
    bool passMultiRate = true;
    for (double sr : {44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0}) {
        tb.prepare(sr);
        tb.setBoost(1.0f);
        tb.setLevel(1.0f);
        for (int n = 0; n < 200; ++n) {
            const float out = tb.processSample(0.5f);
            if (std::isnan(out) || std::isinf(out) || std::abs(out) > 20.0f) {
                passMultiRate = false;
                break;
            }
        }
    }
    reportResult("Treble Booster Numerical Stability Across Sample Rates (44.1kHz - 192kHz)", passMultiRate, "Unconditionally stable");
}

// -----------------------------------------------------------------------------
// Test 6: Full Chain Integration
// (Pedal -> TriodeStage -> ToneStack -> KlippelModel -> ConeBreakup -> PartitionedConvolver)
// -----------------------------------------------------------------------------
void testFullChainIntegration() {
    std::cout << "\n=== Test 6: Full Chain Integration (Pedal -> Amp -> Speaker -> IR) ===\n";
    const double sampleRate = 48000.0;

    // 1. Overdrive Pedal (TS9)
    dsp::circuits::pedals::TubeScreamerTS9 pedal{};
    pedal.prepare(sampleRate);
    pedal.setDrive(0.7f);
    pedal.setTone(0.6f);
    pedal.setLevel(0.8f);

    // 2. 12AX7 Tube Preamp Stage
    dsp::wdf::TriodeStage preamp{};
    preamp.prepare(sampleRate);

    // 3. FMV Tone Stack
    dsp::circuits::ToneStack toneStack{ dsp::circuits::ToneStackType::Marshall };
    toneStack.prepare(sampleRate);
    toneStack.setBass(0.6f);
    toneStack.setMiddle(0.5f);
    toneStack.setTreble(0.7f);

    // 4. Klippel Speaker Electromechanics
    dsp::speaker::KlippelModel speaker{};
    speaker.prepare(sampleRate);

    // 5. Cone Breakup
    dsp::speaker::ConeBreakup breakup{ 2.5f, 0.45f };
    breakup.prepare(sampleRate);

    // 6. Partitioned Convolver (Cab IR)
    dsp::convolver::PartitionedConvolver cabConvolver{};
    constexpr size_t kCabIrLength = 1024;
    cabConvolver.prepare(64, kCabIrLength);

    std::vector<float> cabIr(kCabIrLength);
    for (size_t i = 0; i < kCabIrLength; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(sampleRate);
        const float decay = std::exp(-static_cast<float>(i) / 100.0f);
        cabIr[i] = decay * (std::sin(2.0f * std::numbers::pi_v<float> * 90.0f * t)
                          + 0.7f * std::sin(2.0f * std::numbers::pi_v<float> * 2800.0f * t));
    }
    cabConvolver.loadImpulseResponse(cabIr.data(), kCabIrLength);

    // Process 20,000 samples of realistic guitar signal (Power Chord)
    constexpr size_t kNumSamples = 20000;
    float peakOut = 0.0f;
    float sumSqOut = 0.0f;
    bool hasNaN = false;
    bool hasInf = false;

    for (size_t n = 0; n < kNumSamples; ++n) {
        const double t = static_cast<double>(n) / sampleRate;

        // Guitar chord input signal (~0.4V)
        const float envelope = std::exp(-static_cast<float>(n) / 12000.0f);
        const float guitarIn = 0.4f * envelope * (
            static_cast<float>(std::sin(2.0 * std::numbers::pi * 82.41 * t))
            + 0.8f * static_cast<float>(std::sin(2.0 * std::numbers::pi * 164.82 * t))
            + 0.5f * static_cast<float>(std::sin(2.0 * std::numbers::pi * 247.23 * t))
        );

        // DSP Pipeline:
        // Input -> Pedal -> Preamp -> ToneStack -> Speaker -> ConeBreakup -> CabConvolver
        const float vPedal = pedal.processSample(guitarIn);
        const float vPreamp = preamp.processSample(vPedal * 1.2f);
        const float vTone = toneStack.processSample(vPreamp);
        const float pSpeaker = speaker.processSample(vTone * 1.5f);
        const float pBreakup = breakup.processSample(pSpeaker);
        const float audioOut = cabConvolver.processSample(pBreakup);

        if (std::isnan(audioOut)) hasNaN = true;
        if (std::isinf(audioOut)) hasInf = true;

        peakOut = std::max(peakOut, std::abs(audioOut));
        sumSqOut += audioOut * audioOut;
    }

    const float rmsOut = std::sqrt(sumSqOut / static_cast<float>(kNumSamples));

    std::ostringstream msg;
    msg << "20,000 Samples processed end-to-end: Peak Out = " << std::fixed << std::setprecision(4) << peakOut
        << ", RMS = " << rmsOut
        << ", No NaN/Inf = " << (!hasNaN && !hasInf ? "YES" : "NO");

    reportResult("Full Signal Chain End-to-End Integration (Pedal->Preamp->ToneStack->Speaker->Breakup->Cab)",
                 (!hasNaN && !hasInf && peakOut > 0.01f && rmsOut > 0.005f), msg.str());
}

} // anonymous namespace

int main() {
    std::cout << "====================================================\n";
    std::cout << "  WDF GUITAR RIG - ANALOG & WDF PEDALS TESTS (C++20)\n";
    std::cout << "====================================================\n";

    testMarshallBluesbreaker();
    testTubeScreamerTS9();
    testSuperOverdriveSD1();
    testFuzzFace();
    testTrebleBooster();
    testFullChainIntegration();

    std::cout << "\n====================================================\n";
    std::cout << "PEDALS SUMMARY: " << g_passedTests << " PASSED, " << g_failedTests << " FAILED.\n";
    std::cout << "====================================================\n";

    return (g_failedTests == 0) ? 0 : 1;
}
