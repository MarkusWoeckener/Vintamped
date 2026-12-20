#include "dsp/circuits/RigManager.h"

#include <iostream>
#include <iomanip>
#include <vector>
#include <cmath>
#include <utility>
#include <complex>
#include <numeric>
#include <numbers>
#include <string>
#include <sstream>
#include <memory>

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

// Compute Fourier coefficients (fundamental k1, 2nd harmonic k2, 3rd harmonic k3)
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
double measureFourierResponse(dsp::circuits::RigManager& rig, double freq, double sampleRate, float amplitude = 0.02f, int warmupSamples = 9600, int measureSamples = 4800) {
    rig.reset();

    for (int i = 0; i < warmupSamples; ++i) {
        const double t = static_cast<double>(i) / sampleRate;
        const float in = amplitude * static_cast<float>(std::sin(2.0 * std::numbers::pi * freq * t));
        (void)rig.processSample(in);
    }

    double cosSum = 0.0;
    double sinSum = 0.0;
    const double dt = 1.0 / sampleRate;

    for (int i = 0; i < measureSamples; ++i) {
        const double t = static_cast<double>(warmupSamples + i) * dt;
        const float in = amplitude * static_cast<float>(std::sin(2.0 * std::numbers::pi * freq * t));
        const float out = rig.processSample(in);

        const double phi = 2.0 * std::numbers::pi * freq * t;
        cosSum += out * std::cos(phi);
        sinSum += out * std::sin(phi);
    }

    const double scale = 2.0 / measureSamples;
    return std::hypot(cosSum * scale, sinSum * scale);
}

// ============================================================================
// Test 1: Rig 1 ('62 Bluesbreaker) End-to-End Frequency Response, Sag & Harmonics
// ============================================================================
void testRig1BritKT66_62() {
    std::cout << "\n--- Test 1: Rig 1 ('62 Bluesbreaker) ---\n";

    constexpr double sampleRate = 48000.0;
    dsp::circuits::RigManager rig;
    rig.prepare(sampleRate);
    rig.setRigPreset(dsp::circuits::RigPreset::BritKT66_62);

    // 1. Frequency response checks
    const double resp100 = measureFourierResponse(rig, 100.0, sampleRate, 0.02f);
    const double resp440 = measureFourierResponse(rig, 440.0, sampleRate, 0.02f);
    const double resp2000 = measureFourierResponse(rig, 2000.0, sampleRate, 0.02f);

    std::ostringstream freqMsg;
    freqMsg << "End-to-End Response: 100Hz = " << std::fixed << std::setprecision(4) << resp100
            << ", 440Hz = " << resp440 << ", 2kHz = " << resp2000;
    const bool freqPassed = (resp440 > 0.001 && resp100 > 0.0005 && resp2000 > 0.0005);
    reportResult("Rig 1: '62 Bluesbreaker End-to-End Frequency Response", freqPassed, freqMsg.str());

    // 2. GZ34 Sag test under heavy drive
    rig.reset();
    constexpr int kSagSamples = 19200; // 400 ms
    for (int i = 0; i < kSagSamples; ++i) {
        const double t = static_cast<double>(i) / sampleRate;
        const float in = 0.25f * static_cast<float>(std::sin(2.0 * std::numbers::pi * 110.0 * t));
        (void)rig.processSample(in);
    }

    const float supplyVoltage = rig.getKT66Poweramp().getSupplyVoltage();
    const float sagVoltage = rig.getKT66Poweramp().getSagVoltage();

    std::ostringstream sagMsg;
    sagMsg << "B+ Supply = " << std::fixed << std::setprecision(1) << supplyVoltage
           << " V (Nominal: 400.0V, Sag: " << sagVoltage << " V)";
    const bool sagPassed = (supplyVoltage < 395.0f && sagVoltage > 2.0f);
    reportResult("Rig 1: GZ34 Tube Rectifier Dynamic Sag under Drive", sagPassed, sagMsg.str());

    // 3. Harmonic Saturation & THD
    // 0.2 (70 mV at the pickup) instead of 0.08: the KT66 stage now has its real
    // ~30 W headroom (#57); 0.08 only saturated it behind the former 380 V OT
    // limiter (~10 W). Gate unchanged.
    rig.reset();
    std::vector<float> buffer(9600);
    for (size_t i = 0; i < buffer.size(); ++i) {
        const double t = static_cast<double>(i) / sampleRate;
        const float in = 0.2f * static_cast<float>(std::sin(2.0 * std::numbers::pi * 440.0 * t));
        buffer[i] = rig.processSample(in);
    }

    const auto harm = analyzeHarmonics(buffer, 440.0, sampleRate, 10);
    std::ostringstream harmMsg;
    harmMsg << "THD = " << std::fixed << std::setprecision(2) << (harm.thd * 100.0) << "%"
            << ", k2 = " << (harm.k2Ratio * 100.0) << "%"
            << ", k3 = " << (harm.k3Ratio * 100.0) << "%";
    const bool harmPassed = (harm.thd > 0.02 && (harm.k2Ratio > 0.01 || harm.k3Ratio > 0.01));
    reportResult("Rig 1: Harmonic Saturation & KT66 / 12AX7 Richness", harmPassed, harmMsg.str());
}

// ============================================================================
// Test 2: Rig 2 ('59 Tweed Bassman) Sound Profile & Dynamic Compression
// ============================================================================
void testRig2Tweed59() {
    std::cout << "\n--- Test 2: Rig 2 ('59 Tweed Bassman) ---\n";

    constexpr double sampleRate = 48000.0;
    dsp::circuits::RigManager rig;
    rig.prepare(sampleRate);
    rig.setRigPreset(dsp::circuits::RigPreset::Tweed59);

    // 1. Tweed Sound Profile & Routing
    const bool routingPassed = (rig.getPreampType() == dsp::circuits::PreampType::Tweed5F6A &&
                                rig.getPowerampType() == dsp::circuits::PowerampType::_6L6_45W &&
                                rig.getPedalType() == dsp::circuits::PedalType::None);
    reportResult("Rig 2: 5F6-A Preamp + 6L6 Poweramp Factory Configuration", routingPassed);

    // 2. Dynamic Tweed Compression: Measure output RMS with clean/crunch vs cranked poweramp saturation
    rig.reset();
    constexpr int kTestLen = 9600;
    double sumSqMid = 0.0;
    for (int i = 0; i < kTestLen; ++i) {
        const double t = static_cast<double>(i) / sampleRate;
        const float in = 0.10f * static_cast<float>(std::sin(2.0 * std::numbers::pi * 220.0 * t));
        const float out = rig.processSample(in);
        if (i >= 4800) sumSqMid += out * out;
    }
    const double rmsMid = std::sqrt(sumSqMid / 4800.0);

    rig.reset();
    double sumSqHigh = 0.0;
    for (int i = 0; i < kTestLen; ++i) {
        const double t = static_cast<double>(i) / sampleRate;
        const float in = 0.50f * static_cast<float>(std::sin(2.0 * std::numbers::pi * 220.0 * t)); // 5x (+14 dB) input
        const float out = rig.processSample(in);
        if (i >= 4800) sumSqHigh += out * out;
    }
    const double rmsHigh = std::sqrt(sumSqHigh / 4800.0);

    const double compressionRatio = (rmsMid > 1.0e-9) ? (rmsHigh / rmsMid) : 0.0;

    std::ostringstream compMsg;
    compMsg << "Input Ratio = 5.0x (+14.0 dB), Output Ratio = " << std::fixed << std::setprecision(2)
            << compressionRatio << "x (Tweed compression reduction: "
            << (5.0 / std::max(1.0, compressionRatio)) << "x)";
    // 5x input into saturated 6L6/Tweed compresses to well under 3.5x output voltage
    const bool compPassed = (compressionRatio >= 0.95 && compressionRatio < 3.5);
    reportResult("Rig 2: Dynamic Tweed Compression & 6L6 Saturation", compPassed, compMsg.str());
}

// ============================================================================
// Test 3: Rig 3 ('65 Blackface Deluxe) Bright-Cap Sparkle & Clean Headroom
// ============================================================================
void testRig3Blackface65() {
    std::cout << "\n--- Test 3: Rig 3 ('65 Blackface Deluxe) ---\n";

    constexpr double sampleRate = 48000.0;
    dsp::circuits::RigManager rig;
    rig.prepare(sampleRate);
    rig.setRigPreset(dsp::circuits::RigPreset::Blackface65);

    // 1. Clean Headroom & AB763 / 6V6 Fidelity
    rig.reset();
    constexpr int kTestLen = 9600;
    std::vector<float> cleanBuffer(kTestLen);
    for (int i = 0; i < kTestLen; ++i) {
        const double t = static_cast<double>(i) / sampleRate;
        const float in = 0.25f * static_cast<float>(std::sin(2.0 * std::numbers::pi * 440.0 * t));
        cleanBuffer[i] = rig.processSample(in);
    }

    const auto harmClean = analyzeHarmonics(cleanBuffer, 440.0, sampleRate, 10);

    std::ostringstream cleanMsg;
    cleanMsg << "Moderate Input (250mV): Fundamental RMS = " << std::fixed << std::setprecision(5) << harmClean.fundamentalRms
             << ", THD = " << std::setprecision(2) << (harmClean.thd * 100.0) << "% (Clean Headroom)";
    const bool cleanPassed = (harmClean.fundamentalRms > 0.001 && harmClean.thd < 0.65);
    reportResult("Rig 3: Clean Headroom & AB763 / 6V6 Fidelity", cleanPassed, cleanMsg.str());

    // 2. Bright-Cap Sparkle Test on AB763 Preamp Circuit
    auto& bf = rig.getBlackfacePreamp();
    bf.prepare(sampleRate);
    bf.setVolume(0.25f);

    bf.setBrightSwitch(false);
    bf.reset();
    for (int i = 0; i < 4800; ++i) {
        const double t = static_cast<double>(i) / sampleRate;
        const float in = 0.001f * static_cast<float>(std::sin(2.0 * std::numbers::pi * 5000.0 * t));
        (void)bf.processSample(in);
    }
    double cosSumOff = 0.0, sinSumOff = 0.0;
    for (int i = 0; i < 4800; ++i) {
        const double t = static_cast<double>(4800 + i) / sampleRate;
        const float in = 0.001f * static_cast<float>(std::sin(2.0 * std::numbers::pi * 5000.0 * t));
        const float out = bf.processSample(in);
        const double phi = 2.0 * std::numbers::pi * 5000.0 * t;
        cosSumOff += out * std::cos(phi);
        sinSumOff += out * std::sin(phi);
    }
    const double respNormal = std::hypot(cosSumOff * 2.0 / 4800.0, sinSumOff * 2.0 / 4800.0);

    bf.setBrightSwitch(true);
    bf.reset();
    for (int i = 0; i < 4800; ++i) {
        const double t = static_cast<double>(i) / sampleRate;
        const float in = 0.001f * static_cast<float>(std::sin(2.0 * std::numbers::pi * 5000.0 * t));
        (void)bf.processSample(in);
    }
    double cosSumOn = 0.0, sinSumOn = 0.0;
    for (int i = 0; i < 4800; ++i) {
        const double t = static_cast<double>(4800 + i) / sampleRate;
        const float in = 0.001f * static_cast<float>(std::sin(2.0 * std::numbers::pi * 5000.0 * t));
        const float out = bf.processSample(in);
        const double phi = 2.0 * std::numbers::pi * 5000.0 * t;
        cosSumOn += out * std::cos(phi);
        sinSumOn += out * std::sin(phi);
    }
    const double respBright = std::hypot(cosSumOn * 2.0 / 4800.0, sinSumOn * 2.0 / 4800.0);

    const double sparkleBoostDb = 20.0 * std::log10(respBright / std::max(1.0e-9, respNormal));

    std::ostringstream brightMsg;
    brightMsg << "5 kHz Response: Normal = " << std::fixed << std::setprecision(5) << respNormal
              << ", Bright = " << respBright
              << " (" << std::setprecision(2) << sparkleBoostDb << " dB sparkle boost)";
    const bool brightPassed = (sparkleBoostDb >= 4.0);
    reportResult("Rig 3: 47pF Bright-Cap Sparkle Boost at 5 kHz", brightPassed, brightMsg.str());
}

// ============================================================================
// Test 4: Rig 4 ('81 High-Gain JCM800) Cold-Clipper Bite & EL34 Poweramp Punch
// ============================================================================
void testRig4BritLeadHighGain() {
    std::cout << "\n--- Test 4: Rig 4 ('81 High-Gain JCM800) ---\n";

    constexpr double sampleRate = 48000.0;
    dsp::circuits::RigManager rig;
    rig.prepare(sampleRate);
    rig.setRigPreset(dsp::circuits::RigPreset::BritLeadHighGain);

    // 1. Cold Clipper Asymmetry & Bite
    rig.reset();
    for (int i = 0; i < 9600; ++i) {
        const double t = static_cast<double>(i) / sampleRate;
        const float in = 0.10f * static_cast<float>(std::sin(2.0 * std::numbers::pi * 440.0 * t));
        (void)rig.processSample(in);
    }
    std::vector<float> leadBuffer(9600);
    for (size_t i = 0; i < leadBuffer.size(); ++i) {
        const double t = static_cast<double>(i) / sampleRate;
        const float in = 0.10f * static_cast<float>(std::sin(2.0 * std::numbers::pi * 440.0 * t));
        leadBuffer[i] = rig.processSample(in);
    }
    const auto harmLead = analyzeHarmonics(leadBuffer, 440.0, sampleRate, 10);

    std::ostringstream biteMsg;
    biteMsg << "High-Gain Sättigung: THD = " << std::fixed << std::setprecision(2) << (harmLead.thd * 100.0) << "%"
            << ", k2 (Cold Clipper) = " << (harmLead.k2Ratio * 100.0) << "%"
            << ", Asymmetry = " << harmLead.asymmetry;
    const bool bitePassed = (harmLead.thd > 0.08);
    reportResult("Rig 4: Cold-Clipper Bite & Asymmetrical Harmonic Saturation", bitePassed, biteMsg.str());

    // 2. EL34 Poweramp Stiff Supply & Punch
    const float supplyVoltage = rig.getEL34Poweramp().getSupplyVoltage();
    std::ostringstream punchMsg;
    punchMsg << "EL34 Stiff Diode Rectifier B+ = " << std::fixed << std::setprecision(1) << supplyVoltage
             << " V (Punchy transient headroom)";
    const bool punchPassed = (supplyVoltage >= 430.0f);
    reportResult("Rig 4: EL34 Stiff Poweramp Punch & Dynamic Delivery", punchPassed, punchMsg.str());
}

// ============================================================================
// Test 5: Rig 5 ('63 Class-A AC30) Zero-NFB Chime & Cut Control
// ============================================================================
// AC30 original controls (OS/065 + OS/010): Top Boost (Brilliant volume), Bass, Treble, Cut.
// No master volume; the Cut sits on the Middle slot (the plugin labels it CUT).
void testClassA30OriginalControls() {
    std::cout << "\n--- AC30 original controls ---\n";
    using dsp::circuits::RigManager;
    using dsp::circuits::RigPreset;
    auto rig = std::make_unique<RigManager>();
    rig->prepare(48000.0, 128);
    rig->setRigPreset(RigPreset::ClassA30Chime);
    rig->setMaster(0.2f);
    const float masterApplied = rig->getEL84Poweramp().getMaster();
    reportResult("AC30: no master volume (master knob has no effect)", masterApplied == 1.0f,
                 "EL84 input attenuator = " + std::to_string(masterApplied) + " with master knob at 0.2");

    rig->setTargetMiddle(0.9f);
    rig->setTargetPresence(0.1f);
    for (int i = 0; i < 4800; ++i) (void)rig->processSample(0.0f);
    const float cut = rig->getEL84Poweramp().getCut();
    reportResult("AC30: Cut follows the CUT (middle) slot, presence slot ignored", std::abs(cut - 0.9f) < 1.0e-3f,
                 "cut = " + std::to_string(cut) + " (middle 0.9, presence 0.1)");
}

void testRig5ClassA30Chime() {
    std::cout << "\n--- Test 5: Rig 5 ('63 Class-A AC30) ---\n";

    constexpr double sampleRate = 48000.0;
    dsp::circuits::RigManager rig;
    rig.prepare(sampleRate);
    rig.setRigPreset(dsp::circuits::RigPreset::ClassA30Chime);

    // 1. Zero-NFB Open Dynamics & Cathode Bias Shift
    rig.reset();
    for (int i = 0; i < 9600; ++i) {
        const double t = static_cast<double>(i) / sampleRate;
        const float in = 0.10f * static_cast<float>(std::sin(2.0 * std::numbers::pi * 330.0 * t));
        (void)rig.processSample(in);
    }
    const float vkCathode = rig.getEL84Poweramp().getCathodeVoltage();

    std::ostringstream vkMsg;
    vkMsg << "EL84 Cathode Bias = " << std::fixed << std::setprecision(2) << vkCathode
          << " V (Dynamic Class-A bias compression, Zero-NFB)";
    const bool vkPassed = (vkCathode > 7.0f);
    reportResult("Rig 5: Zero-NFB Open Dynamics & Dynamic Cathode Bias Shift", vkPassed, vkMsg.str());

    // 1.5. AC30 cathode R24 50R || C11 250uF under full drive (output stage clipping).
    // Reference (JMI OS/065 issue 4): "12.5V at 30 watts, quiescent 10V", a rated-power
    // value, checked at 1 kHz where the speaker load is close to its nominal impedance
    // (at 82 Hz the cathode mean follows the speaker's bass resonance).
    // The 2f ripple at 82 Hz must be what the cathode impedance makes of the measured total
    // valve current swing (no hidden bias stabiliser), and far below the 50R value.
    rig.reset();
    double vkRated = 0.0;
    int vkRatedCount = 0;
    for (int i = 0; i < 19200; ++i) {
        const double t = static_cast<double>(i) / sampleRate;
        (void)rig.processSample(0.5f * static_cast<float>(std::sin(2.0 * std::numbers::pi * 1000.0 * t)));
        if (i >= 19200 - 2400) { vkRated += rig.getEL84Poweramp().getCathodeVoltage(); ++vkRatedCount; }
    }
    vkRated /= std::max(1, vkRatedCount);
    rig.reset();
    float vkMin = 1e9f, vkMax = -1e9f;
    double ikMin = 1e9, ikMax = -1e9, vkSum = 0.0;
    int vkCount = 0;
    for (int i = 0; i < 19200; ++i) {
        const double t = static_cast<double>(i) / sampleRate;
        const float in = 0.5f * static_cast<float>(std::sin(2.0 * std::numbers::pi * 82.41 * t));
        (void)rig.processSample(in);
        if (i >= 19200 - 2330) {
            const auto& pa = rig.getEL84Poweramp();
            const float vk = pa.getCathodeVoltage();
            const double ik = pa.getPlateCurrent() + pa.getScreenCurrent();
            vkMin = std::min(vkMin, vk);
            vkMax = std::max(vkMax, vk);
            ikMin = std::min(ikMin, ik);
            ikMax = std::max(ikMax, ik);
            vkSum += vk;
            ++vkCount;
        }
    }
    const float ripple = vkMax - vkMin;
    const double vkMean = vkSum / std::max(1, vkCount);
    // The lowest component of the current swing is f (imbalance) or 2f (push-pull), so
    // |50R || 250uF| at f bounds what the cathode network can make of it.
    const double w1 = 2.0 * std::numbers::pi * 82.41;
    const double zk = 50.0 / std::sqrt(1.0 + std::pow(w1 * 50.0 * 250.0e-6, 2.0));
    const double rippleBound = zk * (ikMax - ikMin);
    std::ostringstream ripMsg;
    ripMsg << "1 kHz full drive: cathode mean " << std::fixed << std::setprecision(2) << vkRated
           << " V (printed 12.5 V at 30 W); 82 Hz: mean " << vkMean << " V, ripple " << std::setprecision(3) << ripple
           << " V p-p, |Zk(f)| * dIk = " << rippleBound << " V, 50R * dIk = " << 50.0 * (ikMax - ikMin) << " V";
    const bool ripPassed = std::abs(vkRated - 12.5) < 1.0 && ripple <= rippleBound && ripple < 0.1 * 50.0 * (ikMax - ikMin);
    reportResult("Rig 5: AC30 250uF Cathode Audio-Rate Ripple Suppression", ripPassed, ripMsg.str());

    // 2. Cut Control: High-Frequency Shunt Lowpass (Cab Bypass & small-signal 1mV)
    rig.setCabBypass(true);
    rig.getClassA30Preamp().setCut(0.0f);
    rig.getEL84Poweramp().setCut(0.0f);
    const double respBright = measureFourierResponse(rig, 4500.0, sampleRate, 0.001f);

    rig.getClassA30Preamp().setCut(1.0f);
    rig.getEL84Poweramp().setCut(1.0f);
    const double respCut = measureFourierResponse(rig, 4500.0, sampleRate, 0.001f);

    const double cutAttenuationDb = 20.0 * std::log10(respBright / std::max(1.0e-9, respCut));

    std::ostringstream cutMsg;
    cutMsg << "4.5 kHz Response: Cut=0 (Bright) = " << std::fixed << std::setprecision(5) << respBright
           << ", Cut=1 (Max Cut) = " << respCut
           << " (Cut Attenuation: " << std::setprecision(2) << cutAttenuationDb << " dB)";
    const bool cutPassed = (cutAttenuationDb >= 3.0);
    reportResult("Rig 5: AC30 Passive Cut Control High-Frequency Damping", cutPassed, cutMsg.str());
}

// ============================================================================
// Test 6: Custom Hybrid Modular Rig (SD-1 -> AC30 Preamp -> KT66 Poweramp -> Cab)
// ============================================================================
void testCustomModularRig() {
    std::cout << "\n--- Test 6: Custom Hybrid Modular Rig ---\n";

    constexpr double sampleRate = 48000.0;
    dsp::circuits::RigManager rig;
    rig.prepare(sampleRate);

    // Configure Hybrid Rig: Boss SD-1 -> Vox AC30 Top Boost Preamp -> Marshall KT66 Poweramp
    rig.setCustomRig(dsp::circuits::PedalType::YellowAsymOD,
                     dsp::circuits::PreampType::ClassA30ToneUnit,
                     dsp::circuits::PowerampType::KT66_30W);

    const bool rigCheck = (rig.getRigPreset() == dsp::circuits::RigPreset::Custom &&
                           rig.getPedalType() == dsp::circuits::PedalType::YellowAsymOD &&
                           rig.getPreampType() == dsp::circuits::PreampType::ClassA30ToneUnit &&
                           rig.getPowerampType() == dsp::circuits::PowerampType::KT66_30W);
    reportResult("Rig 6: Modular Routing (SD-1 -> AC30 Preamp -> KT66 Poweramp)", rigCheck);

    // Configure specific parameters
    rig.getYellowAsymODPedal().setDrive(0.5f);
    rig.getYellowAsymODPedal().setTone(0.6f);
    rig.getYellowAsymODPedal().setLevel(0.7f);

    rig.getClassA30Preamp().setGain(0.6f);
    rig.getClassA30Preamp().setTreble(0.65f);
    rig.getClassA30Preamp().setBass(0.55f);

    rig.getKT66Poweramp().setMaster(0.80f);
    rig.getKT66Poweramp().setPresence(0.50f);

    // Stream complex audio through full hybrid chain
    constexpr int kNumSamples = 10000;
    float peakOut = 0.0f;
    double sumSq = 0.0;
    bool hasNaN = false;
    bool hasInf = false;
    float maxBackEMF = 0.0f;

    for (int i = 0; i < kNumSamples; ++i) {
        const double t = static_cast<double>(i) / sampleRate;
        const float in = 0.08f * (
            static_cast<float>(std::sin(2.0 * std::numbers::pi * 110.0 * t)) +
            0.6f * static_cast<float>(std::sin(2.0 * std::numbers::pi * 220.0 * t))
        );

        const float out = rig.processSample(in);

        if (std::isnan(out)) hasNaN = true;
        if (std::isinf(out)) hasInf = true;

        peakOut = std::max(peakOut, std::abs(out));
        sumSq += out * out;

        maxBackEMF = std::max(maxBackEMF, std::abs(rig.getBackEMF()));
    }

    const float rmsOut = static_cast<float>(std::sqrt(sumSq / kNumSamples));

    std::ostringstream modularMsg;
    modularMsg << "End-to-End Hybrid Output: Peak = " << std::fixed << std::setprecision(4) << peakOut
               << ", RMS = " << rmsOut
               << ", Max Back-EMF = " << maxBackEMF << " V"
               << ", Clean Signal = " << (!hasNaN && !hasInf ? "YES" : "NO");

    const bool modularPassed = (!hasNaN && !hasInf && peakOut > 0.005f && rmsOut > 0.002f && maxBackEMF > 0.001f);
    reportResult("Rig 6: Full Modular Pipeline Processing & Bidirectional Back-EMF", modularPassed, modularMsg.str());
}

// ============================================================================
// Test 7: Real-Time Dynamic Preset Switching without Glitches / NaN / Inf
// ============================================================================
void testDynamicPresetSwitching() {
    std::cout << "\n--- Test 7: Dynamic Real-Time Preset Switching ---\n";

    constexpr double sampleRate = 48000.0;
    constexpr size_t blockSize = 64;
    dsp::circuits::RigManager rig;
    rig.prepare(sampleRate, blockSize);

    const std::vector<dsp::circuits::RigPreset> presets = {
        dsp::circuits::RigPreset::BritKT66_62,
        dsp::circuits::RigPreset::Tweed59,
        dsp::circuits::RigPreset::Blackface65,
        dsp::circuits::RigPreset::BritLeadHighGain,
        dsp::circuits::RigPreset::ClassA30Chime,
        dsp::circuits::RigPreset::Custom
    };

    constexpr int kTotalSamples = 60000; // ~1.25 seconds of continuous audio
    constexpr int kSwitchInterval = 800; // switch preset every 800 samples (~16.6 ms)

    bool hasNaN = false;
    bool hasInf = false;
    bool hasExplosion = false;
    float peakValue = 0.0f;
    size_t switchCount = 0;

    std::vector<float> block(blockSize);

    for (int sampleIdx = 0; sampleIdx < kTotalSamples; sampleIdx += static_cast<int>(blockSize)) {
        // Trigger dynamic preset switch
        if ((sampleIdx % kSwitchInterval) < static_cast<int>(blockSize)) {
            const auto nextPreset = presets[switchCount % presets.size()];
            if (nextPreset == dsp::circuits::RigPreset::Custom) {
                rig.setCustomRig(dsp::circuits::PedalType::TrebleBooster,
                                 dsp::circuits::PreampType::BlackfaceAB763,
                                 dsp::circuits::PowerampType::EL34_100W);
            } else {
                rig.setRigPreset(nextPreset);
            }
            ++switchCount;
        }

        // Fill audio block with realistic guitar chords
        for (size_t i = 0; i < blockSize; ++i) {
            const double t = static_cast<double>(sampleIdx + i) / sampleRate;
            block[i] = 0.06f * (
                static_cast<float>(std::sin(2.0 * std::numbers::pi * 164.81 * t)) +
                0.7f * static_cast<float>(std::sin(2.0 * std::numbers::pi * 246.94 * t)) +
                0.5f * static_cast<float>(std::sin(2.0 * std::numbers::pi * 329.63 * t))
            );
        }

        // Process in-place block
        rig.processBlock(block.data(), blockSize);

        // Verify sample values
        for (size_t i = 0; i < blockSize; ++i) {
            const float val = block[i];
            if (std::isnan(val)) hasNaN = true;
            if (std::isinf(val)) hasInf = true;
            if (std::abs(val) > 500.0f) hasExplosion = true; // No runaway explosive feedback
            peakValue = std::max(peakValue, std::abs(val));
        }
    }

    std::ostringstream switchMsg;
    switchMsg << "60,000 Samples, " << switchCount << " dynamic switches: Peak = "
              << std::fixed << std::setprecision(4) << peakValue
              << ", No NaN/Inf = " << (!hasNaN && !hasInf ? "YES" : "NO")
              << ", Bounded/Stable = " << (!hasExplosion ? "YES" : "NO");

    const bool switchPassed = (!hasNaN && !hasInf && !hasExplosion && peakValue > 0.001f);
    reportResult("Rig 7: Continuous Streaming with Dynamic Preset Switching", switchPassed, switchMsg.str());
}

// ============================================================================
// Test 8: Subsonic Rumble & 10-20 Hz Motorboating Suppression Test
// ============================================================================
void testSubsonicRumbleAttenuation() {
    std::cout << "\n--- Test 8: Subsonic Rumble & 10-20 Hz Suppression ---\n";

    constexpr double sampleRate = 48000.0;
    dsp::circuits::RigManager rig;
    rig.prepare(sampleRate);

    // 1. Frequency Response: Attenuation at 15 Hz vs 100 Hz passband
    rig.setRigPreset(dsp::circuits::RigPreset::Blackface65);
    const double resp15 = measureFourierResponse(rig, 15.0, sampleRate, 0.005f, 9600, 9600);
    const double resp100 = measureFourierResponse(rig, 100.0, sampleRate, 0.005f, 9600, 9600);
    const double attenDb = (resp100 > 1.0e-9 && resp15 > 1.0e-9) ? 20.0 * std::log10(resp100 / resp15) : 60.0;

    std::ostringstream attenMsg;
    attenMsg << "15 Hz Subsonic Response = " << std::fixed << std::setprecision(6) << resp15
             << ", 100 Hz Guitar Lows = " << resp100
             << " (Subsonic Attenuation: " << std::setprecision(1) << attenDb << " dB)";
    const bool attenPassed = (attenDb >= 25.0);
    reportResult("Rig 8: 10-20 Hz Subsonic Rumble Suppression (>25 dB cutoff)", attenPassed, attenMsg.str());

    // 2. Idle Noise & Motorboating Immunity: Verify pure silence at idle without 10-20 Hz oscillation
    rig.reset();
    rig.setRigPreset(dsp::circuits::RigPreset::Blackface65);
    constexpr int kIdleSamples = 9600;
    double maxIdleSubRms = 0.0;
    double sumSq = 0.0;
    for (int i = 0; i < kIdleSamples; ++i) {
        const float out = rig.processSample(0.0f);
        sumSq += static_cast<double>(out) * static_cast<double>(out);
    }
    maxIdleSubRms = std::sqrt(sumSq / kIdleSamples);

    std::ostringstream idleMsg;
    idleMsg << "Idle Noise Floor = " << std::scientific << std::setprecision(2) << maxIdleSubRms << " RMS (Zero Motorboating)";
    const bool idlePassed = (maxIdleSubRms < 1.0e-4);
    reportResult("Rig 8: Idle Stability & Zero Sub-Audible Motorboating", idlePassed, idleMsg.str());
}

// ============================================================================
// Test 9: Physical Pedal-to-Amp Input Impedance & Miller Coupling Test
// ============================================================================
void testPedalToAmpInputImpedanceCoupling() {
    std::cout << "\n--- Test 9: Pedal-to-Amp Input Impedance & Miller Coupling ---\n";

    constexpr double sampleRate = 48000.0;
    dsp::circuits::RigManager rig;
    rig.prepare(sampleRate);

    // 1. Buffered Pedal (TS9, Rout ~ 100 Ohm) into JCM800 (Rleak = 1M, Rstopper = 68k, Cin = 210pF)
    rig.setCustomRig(dsp::circuits::PedalType::GreenOD9,
                     dsp::circuits::PreampType::BritLead,
                     dsp::circuits::PowerampType::EL34_100W);
    rig.setPedalLevel(1.0f);
    const float rOutGreenOD9 = rig.getCurrentPedalOutputImpedance();
    const auto specBritLead = rig.getPreampInputSpec();

    const float lossGreenOD9 = specBritLead.rLeak / (rOutGreenOD9 + specBritLead.rLeak);
    const bool greenOD9LossPassed = (lossGreenOD9 > 0.999f); // < 0.01 dB insertion loss
    std::ostringstream msgGreenOD9;
    msgGreenOD9 << "TS9 Buffered (Rout = " << rOutGreenOD9 << " Ohm) -> JCM800 (Rin = " << specBritLead.rLeak / 1000.0f << "k): "
           << "Hdiv = " << std::fixed << std::setprecision(5) << lossGreenOD9 << " (> 0.999 expected)";
    reportResult("Rig 9: Buffered Pedal High-Z Amp Matching (Zero Insertion Loss)", greenOD9LossPassed, msgGreenOD9.str());

    // 2. Unbuffered Passive Pedal (Fuzz Face, 500k pot at ~50% -> Rout ~ 125k Ohm) into JCM800
    rig.setCustomRig(dsp::circuits::PedalType::RoundFuzzGe,
                     dsp::circuits::PreampType::BritLead,
                     dsp::circuits::PowerampType::EL34_100W);
    // 500k A pot (issue #60): the wiper sits at half the track (r = 0.5, Rout ~125k, the
    // worst case) at rotation ln(41)/ln(81) ~ 0.845.
    rig.setPedalLevel(0.845f);
    const float rOutFF = rig.getCurrentPedalOutputImpedance();
    const float lossFF = specBritLead.rLeak / (rOutFF + specBritLead.rLeak);

    // Authentic resistive voltage divider loss: 1M / (1M + ~125k) ~ 0.85 - 0.92 (-1.0 dB)
    const bool ffLossPassed = (lossFF >= 0.85f && lossFF <= 0.95f);
    std::ostringstream msgFF;
    msgFF << "Fuzz Face Unbuffered 500k Pot (Rout = " << rOutFF / 1000.0f << "k) -> JCM800 (Rin = 1M): "
          << "Hdiv = " << std::fixed << std::setprecision(4) << lossFF << " (~0.88 - 0.92 expected, ~ -1.0 dB loss)";
    reportResult("Rig 9: Unbuffered Vintage Pedal 1M Amp Loading (~ -1.0 dB Loss)", ffLossPassed, msgFF.str());
}

// ============================================================================
// Test 10: Stompbox Pedal Bypass & Impedance Coupling Switching
// ============================================================================
void testPedalBypassAndImpedanceSwitching() {
    std::cout << "\n--- Test 10: Stompbox Pedal Bypass & Impedance Coupling Switching ---\n";

    constexpr double sampleRate = 48000.0;
    dsp::circuits::RigManager rig;
    rig.prepare(sampleRate);

    // 1. Configure active overdrive pedal with high drive
    rig.setCustomRig(dsp::circuits::PedalType::YellowAsymOD,
                     dsp::circuits::PreampType::BlackfaceAB763,
                     dsp::circuits::PowerampType::_6V6_22W);
    rig.setPedalDrive(0.85f);
    rig.setPedalTone(0.70f);
    rig.setPedalLevel(0.80f);
    rig.setGain(0.20f); // Clean preamp setting to isolate pedal effect
    rig.setMaster(0.50f);

    const float activeRout = rig.getCurrentPedalOutputImpedance();
    const bool activeImpedanceCheck = (std::abs(activeRout - 1000.0f) < 50.0f); // SD-1 ~ 1k output impedance
    reportResult("Rig 10: Active Pedal Output Impedance", activeImpedanceCheck,
                 "Rout = " + std::to_string(activeRout) + " Ohm");

    // Process a 500 Hz sine wave through active pedal
    double activeHarmonics = 0.0;
    for (int i = 0; i < 4800; ++i) {
        const double t = static_cast<double>(i) / sampleRate;
        const float in = 0.15f * static_cast<float>(std::sin(2.0 * std::numbers::pi * 500.0 * t));
        const float out = rig.processSample(in);
        if (i >= 2400) {
            activeHarmonics += out * out;
        }
    }

    // 2. Toggle Pedal Bypass
    rig.setPedalBypass(true);
    const bool isBypassed = rig.isPedalBypassed();
    const float bypassRout = rig.getCurrentPedalOutputImpedance();
    const bool bypassImpedanceCheck = (std::abs(bypassRout - 6500.0f) < 1.0f); // Direct guitar 6500 Ohm
    reportResult("Rig 10: Bypass Effective Impedance Reversion to Guitar Direct",
                 isBypassed && bypassImpedanceCheck,
                 "Bypassed Rout = " + std::to_string(bypassRout) + " Ohm (matches 6500 Ohm)");

    // Process identical signal with pedal bypassed
    double bypassedHarmonics = 0.0;
    for (int i = 0; i < 4800; ++i) {
        const double t = static_cast<double>(i) / sampleRate;
        const float in = 0.15f * static_cast<float>(std::sin(2.0 * std::numbers::pi * 500.0 * t));
        const float out = rig.processSample(in);
        if (i >= 2400) {
            bypassedHarmonics += out * out;
        }
    }

    // Active pedal with 0.85 drive boosts level and harmonics over clean bypass.
    // With removal of the unphysical 0.50f input attenuation in RigManager, clean bypass signal
    // preserves full physical guitar amplitude (+6 dB voltage / +12 dB power), so threshold is 1.25x.
    const bool levelAndDistortionDiff = (activeHarmonics > bypassedHarmonics * 1.25);
    reportResult("Rig 10: Clean Bypass Throughput vs Saturated Pedal", levelAndDistortionDiff,
                 "Active energy = " + std::to_string(activeHarmonics) + ", Bypassed energy = " + std::to_string(bypassedHarmonics));

    // 3. Verify Knob Settings Retention across bypass toggle
    rig.setPedalBypass(false);
    const bool settingsRetained = (std::abs(rig.getSmoothedPedalDrive() - 0.85f) < 0.01f) &&
                                  (std::abs(rig.getSmoothedPedalTone() - 0.70f) < 0.01f) &&
                                  (std::abs(rig.getSmoothedPedalLevel() - 0.80f) < 0.01f);
    reportResult("Rig 10: Parameter Retention Across Bypass Toggling", settingsRetained,
                 "Drive=" + std::to_string(rig.getSmoothedPedalDrive()) +
                 ", Tone=" + std::to_string(rig.getSmoothedPedalTone()) +
                 ", Level=" + std::to_string(rig.getSmoothedPedalLevel()));

    // 4. Click-Free Dynamic Bypass Switching Stability Test
    bool hasNaNOrInf = false;
    float maxDelta = 0.0f;
    float lastSample = 0.0f;
    for (int i = 0; i < 20000; ++i) {
        if (i % 500 == 0) {
            rig.setPedalBypass((i / 500) % 2 == 1);
        }
        const double t = static_cast<double>(i) / sampleRate;
        const float in = 0.10f * static_cast<float>(std::sin(2.0 * std::numbers::pi * 220.0 * t));
        const float out = rig.processSample(in);
        if (std::isnan(out) || std::isinf(out)) {
            hasNaNOrInf = true;
        }
        if (i > 100) {
            maxDelta = std::max(maxDelta, std::abs(out - lastSample));
        }
        lastSample = out;
    }
    const bool stabilityPassed = !hasNaNOrInf && (maxDelta < 1.0f);
    reportResult("Rig 10: Click-Free Dynamic Bypass Switching Stability", stabilityPassed,
                 "20k samples, 40 toggle events, max step delta = " + std::to_string(maxDelta));
}


void testSingleSpeakerCouplingAndOutputTrim() {
    using dsp::circuits::RigManager;
    using dsp::circuits::RigPreset;
    auto zero=std::make_unique<RigManager>();auto held=std::make_unique<RigManager>();
    zero->prepare(48000,128);held->prepare(48000,128);
    zero->setRigPreset(RigPreset::ClassA30Chime);held->setRigPreset(RigPreset::ClassA30Chime);
    // AC30 has no global NFB and pentode outputs: at the 8R tap the valves look like
    // 2*(ra/2)/n^2 ~ 88R, in parallel with the OT core-loss resistance (50k a-a = 100R),
    // so Zs ~ 47R and the held speaker EMF reaches the terminal through Zs/(Zs+Zvc) ~ 0.88
    // exactly once (the output stage solves the voice-coil current). A duplicate EMF path
    // gives ~1.9, a removed one ~0.
    // The voice coil (Re 5.9, Le 0.6 mH with eddy-current loss) is close to Re at 400 Hz; at
    // 2.35 kHz its impedance belongs to the divider, calculated here from the same circuit.
    const double rate=192000.0;
    auto emfGain=[&](double step){
        double sxy=0,sxx=0;
        for(int i=0;i<32768;++i){
            float in=0.01f*std::sin(float(i)*0.031f),emf=0.1f*static_cast<float>(std::sin(i*step));
            float a=zero->processAmpSample(in,0),b=held->processAmpSample(in,emf);
            if(i>8192){sxy+=double(b-a)*emf;sxx+=double(emf)*emf;}
        }
        return sxy/sxx;
    };
    const double low=emfGain(2.0*std::numbers::pi*400.0/rate);
    reportResult("AC30 source excludes duplicate held speaker voltage",low>0.83&&low<0.93,"EMF-to-terminal gain="+std::to_string(low)+" (pentode || core-loss source divider, expected 0.83..0.93)");
    {
        const double step=0.077,w=step*rate,size=0.599e-3/0.9e-3;
        const std::complex<double> jw(0.0,w);
        std::complex<double> z=5.9+jw*size*0.069e-3;
        for(const auto& [r,l]:{std::pair{6.68,1.17e-3},{26.1,0.303e-3},{133.9,0.122e-3}})z+=size*r*jw*l/(r+jw*l);
        const double want=(47.0/(47.0+z)).real(),got=emfGain(step);
        reportResult("AC30 speaker voltage divides over source and voice coil",std::abs(got-want)<0.03,"EMF-to-terminal gain="+std::to_string(got)+" (circuit "+std::to_string(want)+")");
    }
    zero.reset();held.reset();
    for(bool stereo:{false,true}){
        auto reference=std::make_unique<RigManager>();auto trimmed=std::make_unique<RigManager>();
        trimmed->setOutputLevelDb(-15.0f);
        reference->prepare(48000,128);trimmed->prepare(48000,128);
        reference->setRigPreset(RigPreset::Blackface65);trimmed->setRigPreset(RigPreset::Blackface65);
        float in[128],a[128],b[128],ar[128],br[128];double error=0,peak=0;
        const double gain=std::pow(10.0,-15.0/20.0);
        for(int start=0;start<48000;start+=128){
            int n=std::min(128,48000-start);
            for(int j=0;j<n;++j)in[j]=0.001f*std::sin(float(start+j)*0.0288f);
            if(stereo){reference->processBlockStereo(in,a,ar,n);trimmed->processBlockStereo(in,b,br,n);}
            else {std::copy(in,in+n,a);std::copy(in,in+n,b);reference->processBlock(a,n);trimmed->processBlock(b,n);}
            for(int j=0;j<n;++j){peak=std::max(peak,double(std::abs(a[j])));error=std::max(error,std::abs(double(b[j])-gain*a[j]));if(stereo)error=std::max(error,std::abs(double(br[j])-gain*ar[j]));}
        }
        reportResult(stereo?"Stereo output trim preserves physical signal":"Mono output trim preserves physical signal",
            peak>1e-5 && peak<0.69 && error<1e-6,"peak="+std::to_string(peak)+" ratio error="+std::to_string(error));
    }
}

} // anonymous namespace

int main() {
    std::cout << "====================================================\n";
    std::cout << "  VINTAMPED - RIG MANAGER & 5 PRESETS (C++20)\n";
    std::cout << "====================================================\n";

    testSingleSpeakerCouplingAndOutputTrim();
    testRig1BritKT66_62();
    testRig2Tweed59();
    testRig3Blackface65();
    testRig4BritLeadHighGain();
    testRig5ClassA30Chime();
    testClassA30OriginalControls();
    testCustomModularRig();
    testDynamicPresetSwitching();
    testSubsonicRumbleAttenuation();
    testPedalToAmpInputImpedanceCoupling();
    testPedalBypassAndImpedanceSwitching();

    std::cout << "\n====================================================\n";
    std::cout << "  TEST SUMMARY: " << g_passedTests << " PASSED, " << g_failedTests << " FAILED\n";
    std::cout << "====================================================\n";

    return (g_failedTests == 0) ? 0 : 1;
}
