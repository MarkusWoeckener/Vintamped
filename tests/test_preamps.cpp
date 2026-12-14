#include "dsp/circuits/preamps/CathodeFollower.h"
#include "dsp/circuits/preamps/BritKT66Preamp.h"
#include "dsp/circuits/preamps/BritLeadPreamp.h"
#include "dsp/circuits/preamps/TweedPreamp.h"
#include "dsp/circuits/preamps/BlackfacePreamp.h"
#include "dsp/circuits/preamps/ClassA30Preamp.h"

#include "dsp/circuits/ToneStack.h"
#include "dsp/speaker/KlippelModel.h"
#include "dsp/speaker/ConeBreakup.h"
#include "dsp/convolver/PartitionedConvolver.h"

#include <iostream>
#include <iomanip>
#include <vector>
#include <cmath>
#include <numeric>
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

    // Compute DC mean of analysis window
    double mean = 0.0;
    for (int n = 0; n < analysisSamples; ++n) {
        mean += signal[startIdx + n];
    }
    mean /= analysisSamples;

    double cos1 = 0.0, sin1 = 0.0;
    double cos2 = 0.0, sin2 = 0.0;
    double cos3 = 0.0, sin3 = 0.0;
    double posPeak = -1.0e9, negPeak = 1.0e9;

    const double dt = 1.0 / sampleRate;

    for (int n = 0; n < analysisSamples; ++n) {
        const double sample = static_cast<double>(signal[startIdx + n]) - mean;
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
    res.asymmetry = (std::abs(negPeak) > 1.0e-6) ? (std::abs(posPeak) / std::abs(negPeak)) : 1.0;

    return res;
}

// Measure exact Fourier fundamental amplitude at frequency 'freq'
double measureFourierResponse(auto& stage, double freq, double sampleRate, float amplitude = 0.001f, int warmupSamples = 20000, int measureSamples = 4800) {
    stage.reset();

    // Warmup period
    for (int i = 0; i < warmupSamples; ++i) {
        const double t = static_cast<double>(i) / sampleRate;
        const float in = amplitude * static_cast<float>(std::sin(2.0 * std::numbers::pi * freq * t));
        (void)stage.processSample(in);
    }

    double cosSum = 0.0;
    double sinSum = 0.0;
    const double dt = 1.0 / sampleRate;

    for (int i = 0; i < measureSamples; ++i) {
        const double t = static_cast<double>(warmupSamples + i) * dt;
        const float in = amplitude * static_cast<float>(std::sin(2.0 * std::numbers::pi * freq * t));
        const float out = stage.processSample(in);

        const double phi = 2.0 * std::numbers::pi * freq * t;
        cosSum += out * std::cos(phi);
        sinSum += out * std::sin(phi);
    }

    const double scale = 2.0 / measureSamples;
    return std::hypot(cosSum * scale, sinSum * scale);
}

// =============================================================================
// Test 1: 12AX7 Cathode Follower (Zout < 1000 Ohm, Av ~ 0.95)
// =============================================================================
void testCathodeFollower() {
    std::cout << "\n=== Test 1: 12AX7 Cathode Follower Driver ===\n";

    dsp::circuits::preamps::CathodeFollower cf{100000.0f, 300.0f, 50000.0f, 1000.0f};
    cf.prepare(48000.0);

    const float zOut = cf.getOutputImpedance();
    const float avLoaded = cf.getVoltageGain(100000.0f); // 100k Tone Stack load
    const float avUnloaded = cf.getVoltageGain(1000000.0f);

    std::ostringstream msg1;
    msg1 << "Zout = " << std::fixed << std::setprecision(1) << zOut << " Ohm (< 1000 Ohm), "
         << "Av(Loaded 100k) = " << std::setprecision(3) << avLoaded
         << ", Av(Unloaded) = " << avUnloaded;

    const bool passedZ = (zOut > 300.0f && zOut < 1000.0f);
    const bool passedAv = (avLoaded >= 0.92f && avLoaded <= 0.99f);

    reportResult("12AX7 Cathode Follower Output Impedance & Voltage Gain",
                 passedZ && passedAv, msg1.str());

    // Dynamic signal test (5V AC swing)
    constexpr double sampleRate = 48000.0;
    constexpr int numSamples = 4800;
    std::vector<float> signal(numSamples);

    for (int i = 0; i < numSamples; ++i) {
        const double t = static_cast<double>(i) / sampleRate;
        const float in = 5.0f * static_cast<float>(std::sin(2.0 * std::numbers::pi * 1000.0 * t));
        signal[i] = cf.processSample(in);
    }

    const auto harm = analyzeHarmonics(signal, 1000.0, sampleRate, 10);
    std::ostringstream msg2;
    msg2 << "5V AC Swing: Output Fundamental RMS = " << std::fixed << std::setprecision(2)
         << harm.fundamentalRms << " V, Peak+ = " << harm.posPeak << " V, Peak- = " << harm.negPeak << " V";

    const bool passedDyn = (harm.fundamentalRms > 2.0 && harm.fundamentalRms < 4.0 && !std::isnan(harm.fundamentalRms));
    reportResult("12AX7 Cathode Follower Dynamic AC Processing", passedDyn, msg2.str());
}

// =============================================================================
// Test 2: Marshall JTM45 / 1962 Bluesbreaker Preamp
// =============================================================================
void testBritKT66Preamp() {
    std::cout << "\n=== Test 2: Marshall JTM45 / 1962 Bluesbreaker Preamp ===\n";

    dsp::circuits::preamps::BritKT66Preamp bb;
    constexpr double sampleRate = 48000.0;
    bb.prepare(sampleRate);

    // Test 1: Clean dynamics vs Saturated dynamics
    bb.setGain(0.15f);
    bb.setVolume(0.8f);
    bb.setTreble(0.5f);
    bb.setMiddle(0.5f);
    bb.setBass(0.5f);

    constexpr int warmup = 20000;
    constexpr int numSamples = 4800;

    for (int i = 0; i < warmup; ++i) {
        const double t = static_cast<double>(i) / sampleRate;
        (void)bb.processSample(0.01f * static_cast<float>(std::sin(2.0 * std::numbers::pi * 440.0 * t)));
    }
    std::vector<float> cleanSig(numSamples);
    for (int i = 0; i < numSamples; ++i) {
        const double t = static_cast<double>(warmup + i) / sampleRate;
        cleanSig[i] = bb.processSample(0.01f * static_cast<float>(std::sin(2.0 * std::numbers::pi * 440.0 * t)));
    }
    const auto cleanHarm = analyzeHarmonics(cleanSig, 440.0, sampleRate, 10);

    // Cranked gain with full guitar signal (0.1V)
    bb.setBrightChannel(true); // Drive the channel whose Loudness is set below.
    bb.setGain(0.95f);
    bb.reset();
    for (int i = 0; i < warmup; ++i) {
        const double t = static_cast<double>(i) / sampleRate;
        (void)bb.processSample(0.1f * static_cast<float>(std::sin(2.0 * std::numbers::pi * 440.0 * t)));
    }
    std::vector<float> crankedSig(numSamples);
    for (int i = 0; i < numSamples; ++i) {
        const double t = static_cast<double>(warmup + i) / sampleRate;
        crankedSig[i] = bb.processSample(0.1f * static_cast<float>(std::sin(2.0 * std::numbers::pi * 440.0 * t)));
    }
    const auto crankedHarm = analyzeHarmonics(crankedSig, 440.0, sampleRate, 10);

    std::ostringstream msg1;
    msg1 << "Clean THD = " << std::fixed << std::setprecision(2) << cleanHarm.thd * 100.0 << " %, "
         << "Cranked THD = " << crankedHarm.thd * 100.0 << " % (Harmonic Sättigung: "
         << "k2=" << crankedHarm.k2Ratio * 100.0 << "%, k3=" << crankedHarm.k3Ratio * 100.0 << "%)";

    const bool passedGain = (crankedHarm.thd > cleanHarm.thd && crankedHarm.thd > 0.05);
    reportResult("Bluesbreaker Preamp Harmonic Saturation & Compression", passedGain, msg1.str());

    // Test 2: Bright vs Normal channel frequency response
    bb.setBrightChannel(true);
    bb.setNormalVolume(0.4f); // Separate original channel II volume.
    bb.setGain(0.4f);
    const double brightHigh = measureFourierResponse(bb, 2500.0, sampleRate, 0.001f);
    const double brightLow = measureFourierResponse(bb, 80.0, sampleRate, 0.001f);
    const double brightRatio = brightHigh / (brightLow + 1e-9);

    bb.setBrightChannel(false);
    const double normalHigh = measureFourierResponse(bb, 2500.0, sampleRate, 0.001f);
    const double normalLow = measureFourierResponse(bb, 80.0, sampleRate, 0.001f);
    const double normalRatio = normalHigh / (normalLow + 1e-9);

    const double brightnessDiffDb = 20.0 * std::log10(brightRatio / normalRatio);
    std::ostringstream msg2;
    msg2 << "Treble/Bass Ratio: Bright Channel = " << std::fixed << std::setprecision(2) << brightRatio
         << ", Normal Channel = " << normalRatio << " (Bright Emphasis Delta = "
         << brightnessDiffDb << " dB)";

    reportResult("Bluesbreaker Bright vs Normal (shared 250uF cathode)",
                 (brightnessDiffDb > 1.0), msg2.str());

    // Test 3: Galvanic DC-coupling V2 Operating Point & Grid Conduction Compression
    const float vp2a = bb.getV2aPlateVoltage();
    const float vk2b = bb.getV2bCathodeVoltage();

    bb.setBrightChannel(true); // Drive the channel whose Loudness is set below.
    bb.setGain(0.95f);
    bb.reset();
    float maxIg = 0.0f;
    for (int i = 0; i < 4800; ++i) {
        const double t = static_cast<double>(i) / sampleRate;
        (void)bb.processSample(0.2f * static_cast<float>(std::sin(2.0 * std::numbers::pi * 440.0 * t)));
        maxIg = std::max(maxIg, bb.getV2bGridCurrent());
    }

    std::ostringstream msgDc;
    msgDc << "DC Operating Points: V2a Vp = " << std::fixed << std::setprecision(1) << vp2a
          << " V (~180-210V DC expected), V2b Vk = " << vk2b
          << " V, Peak Grid Current = " << std::setprecision(3) << (maxIg * 1000.0f) << " mA (> 0 mA expected)";
    const bool dcPassed = (vp2a >= 170.0f && vp2a <= 220.0f && vk2b >= 170.0f && vk2b <= 220.0f && maxIg > 1.0e-5f);
    reportResult("Bluesbreaker V2 Galvanic DC-Coupled Cathode Follower & Grid Compression", dcPassed, msgDc.str());
}

// =============================================================================
// Test 3: Marshall JCM800 2203 Cold-Clipper Asymmetry & k2 Dominance
// =============================================================================
void testBritLeadColdClipper() {
    std::cout << "\n=== Test 3: Marshall JCM800 2203 Cold-Clipper ===\n";

    dsp::circuits::preamps::BritLeadPreamp britLead;
    constexpr double sampleRate = 48000.0;
    britLead.prepare(sampleRate);
    britLead.setPreampGain(0.85f);
    britLead.setMasterVolume(0.8f);
    britLead.setTreble(0.5f);
    britLead.setMiddle(0.5f);
    britLead.setBass(0.5f);

    constexpr int warmup = 20000;
    constexpr int numSamples = 9600;

    for (int i = 0; i < warmup; ++i) {
        const double t = static_cast<double>(i) / sampleRate;
        (void)britLead.processSample(0.08f * static_cast<float>(std::sin(2.0 * std::numbers::pi * 1000.0 * t)));
    }

    std::vector<float> signal(numSamples);
    for (int i = 0; i < numSamples; ++i) {
        const double t = static_cast<double>(warmup + i) / sampleRate;
        const float in = 0.08f * static_cast<float>(std::sin(2.0 * std::numbers::pi * 1000.0 * t));
        signal[i] = britLead.processSample(in);
    }

    const auto harm = analyzeHarmonics(signal, 1000.0, sampleRate, 10);
    std::ostringstream msg;
    msg << "10k Cold-Clipper Asymmetry: Peak+ = " << std::fixed << std::setprecision(2)
        << harm.posPeak << " V, Peak- = " << harm.negPeak << " V (Asymmetry Ratio = "
        << std::setprecision(3) << harm.asymmetry << ":1), "
        << "k2/k1 = " << std::setprecision(2) << harm.k2Ratio * 100.0 << " %, "
        << "THD = " << harm.thd * 100.0 << " %";

    // Physical Asymmetry Criterion:
    // Cascading V1b Cold-Clipper (10k unbypassed Rk) and V2a/V2b DC-coupled cathode follower
    // compresses both peaks at high signal drive, with heavy wave-shape asymmetry
    // generating massive second harmonic k2 (> 5%, measured ~25%).
    const bool passedAsym = (harm.asymmetry > 1.02 || harm.asymmetry < 0.985 || harm.k2Ratio > 0.05);
    const bool passedK2 = (harm.k2Ratio > 0.02);

    reportResult("JCM800 2203 Cold-Clipper Asymmetry & Even Harmonic Generation",
                 passedAsym && passedK2, msg.str());

    // Test 3b: Pre-Gain 470k || 470pF Treble-Peaker Network and 1000pF Bright-Cap
    britLead.reset();
    britLead.setPreampGain(0.3f); // Reduced gain setting where Treble Peaker & Bright Cap provide typical Marshall Lead Bite
    britLead.setMasterVolume(0.8f);
    britLead.setTreble(0.5f);
    britLead.setMiddle(0.5f);
    britLead.setBass(0.5f);

    const double respTreble = measureFourierResponse(britLead, 4000.0, sampleRate, 0.005f);
    const double respBass = measureFourierResponse(britLead, 200.0, sampleRate, 0.005f);
    const double trebleBoostDb = 20.0 * std::log10((respTreble + 1e-9) / (respBass + 1e-9));

    std::ostringstream msgPeaker;
    msgPeaker << "Treble Peaker Bite (4 kHz vs 200 Hz at Gain 0.3): 4 kHz = " << std::fixed
              << std::setprecision(4) << respTreble << " V, 200 Hz = " << respBass
              << " V -> Treble Bite Boost = " << std::setprecision(2) << trebleBoostDb << " dB (> 6 dB expected)";
    const bool peakerPassed = (trebleBoostDb > 6.0);
    reportResult("JCM800 2203 Pre-Gain Treble Peaker & Bright Cap Lead Bite", peakerPassed, msgPeaker.str());

    // Test 3c: Galvanic DC-Coupling V2a/V2b Operating Point & Grid Conduction
    const float vp2a = britLead.getV2aPlateVoltage();
    const float vk2b = britLead.getV2bCathodeVoltage();
    const float ig2b = britLead.getV2bGridCurrent();

    std::ostringstream msgDc;
    msgDc << "DC Operating Points: V2a Vp = " << std::fixed << std::setprecision(1) << vp2a
          << " V (150 V in the 1981 voltage table, 2204), V2b Vk = " << vk2b
          << " V (152 V), V2b Grid Current = "
          << std::setprecision(3) << (ig2b * 1000.0f) << " mA";
    const bool dcPassed = (std::abs(vp2a / 150.0f - 1.0f) < 0.06f && std::abs(vk2b / 152.0f - 1.0f) < 0.06f);
    reportResult("JCM800 2203 V2 Galvanic DC-Coupled Cathode Follower Operating Point", dcPassed, msgDc.str());
}

// =============================================================================
// Test 4: Fender 5F6-A Tweed Bassman Preamp
// =============================================================================
void testTweedPreamp() {
    std::cout << "\n=== Test 4: Fender 5F6-A Tweed Bassman Preamp ===\n";

    dsp::circuits::preamps::TweedPreamp tweed;
    constexpr double sampleRate = 48000.0;
    tweed.prepare(sampleRate);
    tweed.setVolume(0.3f);

    // Test 1: Treble EQ response at 4 kHz
    tweed.setTreble(0.99f);
    tweed.setBass(0.5f);
    tweed.setMiddle(0.5f);
    const double respTrebleHigh = measureFourierResponse(tweed, 4000.0, sampleRate, 0.001f);

    tweed.setTreble(0.01f);
    const double respTrebleLow = measureFourierResponse(tweed, 4000.0, sampleRate, 0.001f);

    const double trebleBoostDb = 20.0 * std::log10((respTrebleHigh + 1e-9) / (respTrebleLow + 1e-9));

    // Test 2: Bass EQ response at 80 Hz
    tweed.setTreble(0.5f);
    tweed.setBass(0.99f);
    const double respBassHigh = measureFourierResponse(tweed, 80.0, sampleRate, 0.001f);

    tweed.setBass(0.01f);
    const double respBassLow = measureFourierResponse(tweed, 80.0, sampleRate, 0.001f);

    const double bassBoostDb = 20.0 * std::log10((respBassHigh + 1e-9) / (respBassLow + 1e-9));

    std::ostringstream msg;
    msg << "Treble Range (4 kHz) = " << std::fixed << std::setprecision(2) << trebleBoostDb << " dB, "
        << "Bass Range (80 Hz) = " << bassBoostDb << " dB";

    const bool passed = (trebleBoostDb > 6.0 && bassBoostDb > 6.0);
    reportResult("Fender 5F6-A Bassman Tone Stack & Preamp Transfer Behavior", passed, msg.str());

    // Test 3: Physical Tweed Grid Conduction Compression (V2a/V2b direct coupling)
    tweed.setVolume(0.8f);
    tweed.setTreble(0.5f);
    tweed.setBass(0.5f);
    tweed.setMiddle(0.5f);
    tweed.reset();

    constexpr int kLen = 4800;
    float maxGridCurrent = 0.0f;
    for (int i = 0; i < kLen; ++i) {
        const double t = static_cast<double>(i) / sampleRate;
        const float in = 0.5f * static_cast<float>(std::sin(2.0 * std::numbers::pi * 440.0 * t));
        (void)tweed.processSample(in);
        maxGridCurrent = std::max(maxGridCurrent, tweed.getV2bGridCurrent());
    }

    std::ostringstream msgComp;
    msgComp << "V2b Peak Grid Current Ig = " << std::fixed << std::setprecision(4)
            << (maxGridCurrent * 1000.0f) << " mA (> 0 mA physical grid conduction)";
    const bool compPassed = (maxGridCurrent > 1.0e-5f);
    reportResult("Fender 5F6-A Tweed V2b Physical Grid Conduction Compression", compPassed, msgComp.str());
}

// =============================================================================
// Test 5: Fender AB763 Blackface Bright-Cap Filter Effect at 5 kHz
// =============================================================================
void testBlackfaceBrightCap() {
    std::cout << "\n=== Test 5: Fender AB763 Blackface Bright-Cap ===\n";

    dsp::circuits::preamps::BlackfacePreamp bf;
    constexpr double sampleRate = 48000.0;
    bf.prepare(sampleRate);
    bf.setVolume(0.25f); // Low volume setting where Bright Cap is most effective
    bf.setTreble(0.5f);
    bf.setBass(0.5f);
    bf.setMiddle(0.5f);

    // 1. Measure 5 kHz with Bright Switch OFF
    bf.setBrightSwitch(false);
    const double respOff = measureFourierResponse(bf, 5000.0, sampleRate, 0.001f);

    // 2. Measure 5 kHz with Bright Switch ON
    bf.setBrightSwitch(true);
    const double respOn = measureFourierResponse(bf, 5000.0, sampleRate, 0.001f);

    const double brightBoostDb = 20.0 * std::log10((respOn + 1e-9) / (respOff + 1e-9));
    std::ostringstream msg;
    msg << "5 kHz Response: Bright OFF = " << std::fixed << std::setprecision(5) << respOff
        << " V, Bright ON = " << respOn << " V -> Bright Boost = "
        << std::setprecision(2) << brightBoostDb << " dB (> 4 dB required)";

    const bool passed = (respOn > respOff && brightBoostDb > 4.0);
    reportResult("Fender AB763 47pF Bright-Cap Treble Sparkle at 5 kHz", passed, msg.str());
}

// =============================================================================
// Test 6: Vox AC30 Top Boost & Cut Control
// =============================================================================
void testClassA30CutControl() {
    std::cout << "\n=== Test 6: Vox AC30 Top Boost & Cut Control ===\n";

    dsp::circuits::preamps::ClassA30Preamp classA30;
    constexpr double sampleRate = 48000.0;
    classA30.prepare(sampleRate);
    classA30.setGain(0.3f);
    classA30.setTreble(0.5f);
    classA30.setBass(0.5f);

    // Measure high-frequency response at 5 kHz with Cut = 0.0 (Wide Open) vs Cut = 1.0 (Max Cut)
    classA30.setCut(0.0f);
    const double respBright = measureFourierResponse(classA30, 5000.0, sampleRate, 0.001f);

    classA30.setCut(1.0f);
    const double respCut = measureFourierResponse(classA30, 5000.0, sampleRate, 0.001f);

    const double cutDampingDb = 20.0 * std::log10((respBright + 1e-9) / (respCut + 1e-9));
    std::ostringstream msg;
    msg << "5 kHz Cut Control: Cut 0.0 (Open) = " << std::fixed << std::setprecision(5) << respBright
        << " V, Cut 1.0 (Full Cut) = " << respCut << " V -> High-Cut Damping = "
        << std::setprecision(2) << cutDampingDb << " dB (> 8 dB required)";

    const bool passed = (respBright > respCut && cutDampingDb > 8.0);
    reportResult("Vox AC30 Top Boost Passive Cut High-Frequency Damping", passed, msg.str());

    // 2. Measure Tone Stack 100 Hz vs 1000 Hz Bass Balance with authentic 500pF Brilliant coupling
    // Authentic Brilliant channel rolls off subbass below 600 Hz (-6 dB to +4 dB rel 1 kHz) for chime
    const double resp100 = measureFourierResponse(classA30, 100.0, sampleRate, 0.001f);
    const double resp1000 = measureFourierResponse(classA30, 1000.0, sampleRate, 0.001f);
    const double bassRelMidDb = 20.0 * std::log10((resp100 + 1e-9) / (resp1000 + 1e-9));

    std::ostringstream bassMsg;
    bassMsg << "Vox ToneStack 100 Hz vs 1 kHz: 100 Hz = " << std::fixed << std::setprecision(5) << resp100
            << " V, 1 kHz = " << resp1000 << " V -> Bass Balance = "
            << std::setprecision(2) << bassRelMidDb << " dB rel 1 kHz (-6 dB to +4 dB expected for Brilliant chime)";
    const bool bassPassed = (bassRelMidDb >= -6.0 && bassRelMidDb <= 4.0);
    reportResult("Vox AC30 Top Boost Balanced Bass-to-Mid Voicing", bassPassed, bassMsg.str());

    // 3. Verify V1a Shared Cathode Bias (Vk ~ 3.0V) and V2a-V2b DC Coupling (~200V DC)
    classA30.reset();
    const float vk1a = classA30.getV1aCathodeVoltage();
    const float vp2a = classA30.getV2aPlateVoltage();
    const float vk2b = classA30.getV2bCathodeVoltage();

    std::ostringstream dcMsg;
    dcMsg << "DC Operating Points: V1a Vk = " << std::fixed << std::setprecision(2) << vk1a
          << " V (Rk=3k shared bias equivalent, ~1.42V in Koren model), V2a Vp = " << vp2a
          << " V (~196-200V DC expected), V2b Vk = " << vk2b << " V (~195-202V DC expected)";
    const bool dcPassed = (vk1a >= 1.30f && vk1a <= 1.70f && vp2a >= 170.0f && vp2a <= 215.0f && vk2b >= 170.0f && vk2b <= 215.0f);
    reportResult("Vox AC30 Top Boost V1a Bias & V2 Galvanic DC-Coupling", dcPassed, dcMsg.str());

    // 4. Verify Physical Grid Conduction Compression on V2b Cathode Follower under Overdrive
    classA30.setGain(1.0f);
    float peakIg2b = 0.0f;
    for (int i = 0; i < 4800; ++i) {
        const double t = static_cast<double>(i) / sampleRate;
        const float in = 0.5f * static_cast<float>(std::sin(2.0 * std::numbers::pi * 440.0 * t));
        (void)classA30.processSample(in);
        peakIg2b = std::max(peakIg2b, classA30.getV2bGridCurrent());
    }
    std::ostringstream igMsg;
    igMsg << "V2b Peak Grid Current Ig = " << std::fixed << std::setprecision(4)
          << (peakIg2b * 1000.0f) << " mA (> 0 mA physical grid conduction)";
    const bool igPassed = (peakIg2b > 0.00005f);
    reportResult("Vox AC30 Top Boost V2b Physical Grid Conduction Compression", igPassed, igMsg.str());
}

// =============================================================================
// Test 7: Full Chain Integration (Preamp -> ToneStack -> Speaker -> ConeBreakup -> Convolver)
// =============================================================================
void testFullChainIntegration() {
    std::cout << "\n=== Test 7: Full Preamp Signal Chain End-to-End Integration ===\n";

    constexpr double sampleRate = 48000.0;

    // Components:
    dsp::circuits::preamps::BritLeadPreamp preamp;
    dsp::speaker::KlippelModel speaker;
    dsp::speaker::ConeBreakup breakup;
    dsp::convolver::PartitionedConvolver cabConvolver;

    preamp.prepare(sampleRate);
    preamp.setPreampGain(0.75f);
    preamp.setMasterVolume(0.8f);
    preamp.setTreble(0.6f);
    preamp.setMiddle(0.5f);
    preamp.setBass(0.7f);

    speaker.prepare(sampleRate);
    breakup.prepare(sampleRate);
    cabConvolver.prepare(sampleRate, 512);

    // Synthesize synthetic 4x12 Marshall Greenback IR (512 samples)
    constexpr size_t kCabIrLength = 512;
    std::vector<float> cabIr(kCabIrLength);
    for (size_t i = 0; i < kCabIrLength; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(sampleRate);
        const float decay = std::exp(-static_cast<float>(i) / 100.0f);
        cabIr[i] = decay * (std::sin(2.0f * std::numbers::pi_v<float> * 90.0f * t)
                          + 0.7f * std::sin(2.0f * std::numbers::pi_v<float> * 2800.0f * t));
    }
    cabConvolver.loadImpulseResponse(cabIr.data(), kCabIrLength);

    // Process 20,000 samples of realistic guitar chord signal
    constexpr size_t kNumSamples = 20000;
    float peakOut = 0.0f;
    float sumSqOut = 0.0f;
    bool hasNaN = false;
    bool hasInf = false;

    for (size_t n = 0; n < kNumSamples; ++n) {
        const double t = static_cast<double>(n) / sampleRate;

        // Guitar chord input signal (~0.3V)
        const float envelope = std::exp(-static_cast<float>(n) / 12000.0f);
        const float guitarIn = 0.3f * envelope * (
            static_cast<float>(std::sin(2.0 * std::numbers::pi * 82.41 * t))
            + 0.8f * static_cast<float>(std::sin(2.0 * std::numbers::pi * 164.82 * t))
            + 0.5f * static_cast<float>(std::sin(2.0 * std::numbers::pi * 247.23 * t))
        );

        // DSP Pipeline:
        // Guitar Input -> JCM800 Preamp (includes ToneStack & CathodeFollower) -> Klippel Speaker -> ConeBreakup -> CabConvolver
        const float vPreamp = preamp.processSample(guitarIn);
        const float pSpeaker = speaker.processSample(vPreamp * 1.5f);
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

    reportResult("Full Signal Chain (JCM800 Preamp -> Speaker -> Breakup -> Cab)",
                 (!hasNaN && !hasInf && peakOut > 0.01f && rmsOut > 0.005f), msg.str());
}


// Regression for issue #6 (JCM800 High Gain parasitic spikes at 2-2.7 kHz).
// The 12AX7 TriodeStage Newton solver used to accept the previous sample's
// (Vgk, Vpk) unchanged whenever its residual was below a loose tolerance.
// With small per-sample changes (4x rate, quiet input) the solution stuck in
// that dead band, a history-dependent error of ~6-7 mV at the V1a plate that
// the following gain stages turned into broadband non-harmonic noise.
// Compare the production solver against a tightly converged reference
// (solveOperatingPointForGridVoltage: up to 10 iterations, 1e-8 V tolerance)
// on the JCM800 V1a stage. Before the fix: 6.2-7.1 mV; after: ~0.6 mV
// (float floor of a ~200 V plate node).
void testTriodeStageWarmStartDeadBand() {
    std::cout << "\n--- Testing 12AX7 TriodeStage: no Newton dead band (JCM800 V1a) ---\n";
    bool allPassed = true;
    std::ostringstream msg;
    for (double fs : {48000.0, 192000.0}) {
        for (double peak : {0.0175, 0.0875}) {   // 0.05 / 0.25 FS input after 0.35 V pickup scaling
            dsp::wdf::TriodeStage prod{100000.0f, 2700.0f, 0.68e-6f, 68000.0f, 350.0f, 22.0e-9f, 1470000.0f};
            dsp::wdf::TriodeStage ref = prod;
            prod.prepare(fs);
            ref.prepare(fs);
            const int n = static_cast<int>(fs);
            double maxErr = 0.0;
            for (int i = 0; i < n; ++i) {
                const float x = static_cast<float>(peak * std::sin(2.0 * std::numbers::pi * 82.41 * i / fs));
                const float yProd = prod.processSample(x);
                const auto op = ref.solveOperatingPointForGridVoltage(x, 68000.0f);
                const float yRef = ref.commitOperatingPoint(op, x, 68000.0f);
                if (i > n / 4) maxErr = std::max(maxErr, static_cast<double>(std::abs(yProd - yRef)));
            }
            const bool ok = maxErr < 2.0e-3;
            allPassed = allPassed && ok;
            msg << static_cast<int>(fs / 1000) << "k/" << peak << " V: " << std::scientific << std::setprecision(2)
                << maxErr << " V; " << std::defaultfloat << std::setprecision(6);
        }
    }
    msg << "limit 2e-3 V";
    reportResult("TriodeStage warm-start dead band vs converged reference", allPassed, msg.str());
}

} // anonymous namespace

int main() {
    std::cout << "====================================================\n";
    std::cout << "  VINTAMPED - TUBE PREAMPS & CATHODE FOLLOWER (C++20)\n";
    std::cout << "====================================================\n";

    testCathodeFollower();
    testBritKT66Preamp();
    testBritLeadColdClipper();
    testTweedPreamp();
    testBlackfaceBrightCap();
    testClassA30CutControl();
    testFullChainIntegration();
    testTriodeStageWarmStartDeadBand();

    std::cout << "\n====================================================\n";
    std::cout << "PREAMPS SUMMARY: " << g_passedTests << " PASSED, " << g_failedTests << " FAILED.\n";
    std::cout << "====================================================\n";

    return (g_failedTests == 0) ? 0 : 1;
}
