#include "dsp/circuits/poweramps/PowerampBase.h"
#include "dsp/circuits/poweramps/PowerampKT66.h"
#include "dsp/circuits/poweramps/PowerampEL34.h"
#include "dsp/circuits/poweramps/Poweramp6L6.h"
#include "dsp/circuits/poweramps/PowerampEL84.h"
#include "dsp/circuits/poweramps/Poweramp6V6.h"

#include "dsp/circuits/pedals/GreenOD9.h"
#include "dsp/circuits/preamps/BritLeadPreamp.h"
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

// Compute Fourier coefficients (fundamental k1, 2nd harmonic k2, 3rd harmonic k3)
struct HarmonicAnalysisResult {
    double fundamentalRms = 0.0;
    double k2Ratio = 0.0; // k2 / k1
    double k3Ratio = 0.0; // k3 / k1
    double thd = 0.0;     // Total harmonic distortion
    double posPeak = 0.0;
    double negPeak = 0.0;
    double asymmetry = 0.0;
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
double measureFourierResponse(auto& stage, double freq, double sampleRate, float amplitude = 0.05f, int warmupSamples = 9600, int measureSamples = 4800) {
    stage.reset();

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
// Test 1: Push-Pull Phasen-Inverter Symmetrie und gegenphasige Ansteuerung
// =============================================================================
void testPhaseInverter() {
    std::cout << "\n=== Test 1: LTP Phase Inverter Symmetry & Anti-Phase Drive ===\n";

    dsp::circuits::poweramps::PhaseInverterLTP ltp{26.0f, 0.07f, 38.0f};
    constexpr double sampleRate = 48000.0;
    ltp.prepare(sampleRate);

    constexpr int numSamples = 4800;
    std::vector<float> posDrive(numSamples);
    std::vector<float> negDrive(numSamples);

    for (int i = 0; i < numSamples; ++i) {
        const double t = static_cast<double>(i) / sampleRate;
        const float in = 0.5f * static_cast<float>(std::sin(2.0 * std::numbers::pi * 1000.0 * t));
        const auto pair = ltp.processSample(in, 0.0f);
        posDrive[i] = pair.drivePos;
        negDrive[i] = pair.driveNeg;
    }

    // Measure peaks and anti-phase sum
    float peakPos = 0.0f;
    float peakNeg = 0.0f;
    float sumResidualMax = 0.0f;
    for (int i = 2400; i < numSamples; ++i) {
        peakPos = std::max(peakPos, std::abs(posDrive[i]));
        peakNeg = std::max(peakNeg, std::abs(negDrive[i]));
        sumResidualMax = std::max(sumResidualMax, std::abs(posDrive[i] + negDrive[i]));
    }

    const float asymRatio = peakNeg / (peakPos + 1.0e-9f);

    std::ostringstream msg;
    msg << "Drive+ Peak = " << std::fixed << std::setprecision(2) << peakPos
        << " V, Drive- Peak = " << peakNeg << " V, Asymmetry Ratio = "
        << std::setprecision(3) << asymRatio << " (~1.07 expected), "
        << "Anti-Phase Phase Cancellation Residual = " << sumResidualMax << " V";

    const bool passedLevel = (peakPos > 10.0f && peakNeg > 10.0f);
    const bool passedAsym = (asymRatio >= 1.03f && asymRatio <= 1.12f);
    const bool passedAntiPhase = (sumResidualMax < peakPos * 0.15f);

    reportResult("LTP Phase Inverter Anti-Phase Splitting & Authentic Plate Asymmetry",
                 passedLevel && passedAsym && passedAntiPhase, msg.str());
}

// =============================================================================
// Test 2: GZ34 dynamischer Röhren-Sag (VB+ bricht bei 100 ms Burst ein und erholt sich)
// =============================================================================
void testTubeRectifierSag() {
    std::cout << "\n=== Test 2: GZ34 Dynamic Tube Sag (100 ms Burst & Recovery) ===\n";

    dsp::circuits::poweramps::PowerampKT66 amp;
    constexpr double sampleRate = 48000.0;
    amp.prepare(sampleRate);
    amp.setMaster(1.0f);
    amp.setSagAmount(1.0f);

    const float vB0 = amp.getSupplyVoltage();

    // 1. Heavy 100 ms Overdrive Burst (100 ms = 4800 samples at 48 kHz, 3.75V input).
    // With the flux-dependent OT core (#57) the stage no longer clips at ~10 W
    // behind a 380 V primary limiter; full NFB keeps 3 V below saturation
    // (5.8 % sag). 3.75 V drives it into overdrive (~10 % sag) as the test
    // intends; gates unchanged.
    constexpr int burstSamples = 4800;
    for (int i = 0; i < burstSamples; ++i) {
        const double t = static_cast<double>(i) / sampleRate;
        const float in = 3.75f * static_cast<float>(std::sin(2.0 * std::numbers::pi * 200.0 * t));
        (void)amp.processSample(in);
    }

    const float vSagged = amp.getSupplyVoltage();
    const float sagDrop = vB0 - vSagged;
    const float sagPercent = (sagDrop / vB0) * 100.0f;

    // 2. Recovery period (250 ms silence = 12000 samples)
    constexpr int recoverySamples = 12000;
    for (int i = 0; i < recoverySamples; ++i) {
        (void)amp.processSample(0.0f);
    }

    const float vRecovered = amp.getSupplyVoltage();

    std::ostringstream msg;
    msg << "Nominal B+ = " << std::fixed << std::setprecision(1) << vB0
        << " V -> Sagged B+ after 100ms = " << vSagged << " V (Sag Drop = "
        << sagDrop << " V, " << std::setprecision(2) << sagPercent
        << "%) -> Recovered B+ after 250ms = " << std::setprecision(1) << vRecovered << " V";

    const bool passedSag = (sagPercent >= 8.0f && sagPercent <= 16.0f);
    const bool passedRecovery = (vRecovered >= vB0 - 5.0f);

    reportResult("GZ34 Tube Rectifier Dynamic Sag & Release Envelope",
                 passedSag && passedRecovery, msg.str());
}

// =============================================================================
// Test 3: KT66 vs EL34 Spektralanalyse (Oberwellen k2, k3)
// =============================================================================
void testKT66vsEL34Harmonics() {
    std::cout << "\n=== Test 3: KT66 vs EL34 Spectral & Harmonic Analysis ===\n";

    constexpr double sampleRate = 48000.0;
    dsp::circuits::poweramps::PowerampKT66 kt66;
    dsp::circuits::poweramps::PowerampEL34 el34;

    kt66.prepare(sampleRate);
    el34.prepare(sampleRate);

    kt66.setMaster(1.0f);
    el34.setMaster(1.0f);

    constexpr int warmup = 15000;
    constexpr int numSamples = 9600;
    // High preamp drive into saturation. KT66 (#57): with the flux-dependent OT
    // core the 30 W stage reaches clipping at ~5 V instead of behind the former
    // 380 V limiter at 3 V; gate unchanged.
    constexpr float inAmp = 5.0f;
    // EL34 (2203, 100 W): with the flux-dependent OT core (#29) the stage
    // reaches clipping at ~5 V (~97 W at 1 kHz); at 3 V it is still below
    // clipping (~88 W). The former 420 V primary limiter clipped it at 38 W
    // already. Drive it into saturation as the test intends; gate unchanged.
    constexpr float inAmpEL34 = 5.0f;

    // KT66 Signal
    for (int i = 0; i < warmup; ++i) {
        const double t = static_cast<double>(i) / sampleRate;
        (void)kt66.processSample(inAmp * static_cast<float>(std::sin(2.0 * std::numbers::pi * 1000.0 * t)));
    }
    std::vector<float> kt66Sig(numSamples);
    for (int i = 0; i < numSamples; ++i) {
        const double t = static_cast<double>(warmup + i) / sampleRate;
        kt66Sig[i] = kt66.processSample(inAmp * static_cast<float>(std::sin(2.0 * std::numbers::pi * 1000.0 * t)));
    }
    const auto kt66Harm = analyzeHarmonics(kt66Sig, 1000.0, sampleRate, 10);

    // EL34 Signal
    for (int i = 0; i < warmup; ++i) {
        const double t = static_cast<double>(i) / sampleRate;
        (void)el34.processSample(inAmpEL34 * static_cast<float>(std::sin(2.0 * std::numbers::pi * 1000.0 * t)));
    }
    std::vector<float> el34Sig(numSamples);
    for (int i = 0; i < numSamples; ++i) {
        const double t = static_cast<double>(warmup + i) / sampleRate;
        el34Sig[i] = el34.processSample(inAmpEL34 * static_cast<float>(std::sin(2.0 * std::numbers::pi * 1000.0 * t)));
    }
    const auto el34Harm = analyzeHarmonics(el34Sig, 1000.0, sampleRate, 10);

    const double kt66_k3_k2 = (kt66Harm.k2Ratio > 1e-6) ? (kt66Harm.k3Ratio / kt66Harm.k2Ratio) : 1.0;
    const double el34_k3_k2 = (el34Harm.k2Ratio > 1e-6) ? (el34Harm.k3Ratio / el34Harm.k2Ratio) : 1.0;

    std::ostringstream msg;
    msg << "KT66 (Beam Tetrode): k2=" << std::fixed << std::setprecision(2) << kt66Harm.k2Ratio * 100.0
        << "%, k3=" << kt66Harm.k3Ratio * 100.0 << "% (k3/k2=" << std::setprecision(2) << kt66_k3_k2
        << ") | EL34 (Pentode): k2=" << el34Harm.k2Ratio * 100.0
        << "%, k3=" << el34Harm.k3Ratio * 100.0 << "% (k3/k2=" << el34_k3_k2
        << ", higher odd-harmonic dominance)";

    const bool passed = (el34Harm.k3Ratio > 0.10 && kt66Harm.thd > 0.05);
    reportResult("KT66 Warm Tetrode vs EL34 Aggressive Pentode Harmonic Spectra", passed, msg.str());
}

// =============================================================================
// Test 4: Vox AC30 EL84 Class-A Zero-NFB Dynamikverhalten
// =============================================================================
void testClassA30DynamicBehavior() {
    std::cout << "\n=== Test 4: Vox AC30 EL84 Class-A Zero-NFB Dynamics & Cut ===\n";

    constexpr double sampleRate = 48000.0;
    dsp::circuits::poweramps::PowerampEL84 classA30;
    classA30.prepare(sampleRate);
    classA30.setMaster(1.0f);
    classA30.setCut(0.0f);

    const float vkIdle = classA30.getCathodeVoltage();

    // Heavy sustained signal (150 ms = 7200 samples)
    constexpr int heavySamples = 7200;
    for (int i = 0; i < heavySamples; ++i) {
        const double t = static_cast<double>(i) / sampleRate;
        (void)classA30.processSample(2.0f * static_cast<float>(std::sin(2.0 * std::numbers::pi * 440.0 * t)));
    }

    const float vkDriven = classA30.getCathodeVoltage();
    const float biasShift = vkDriven - vkIdle;

    std::ostringstream msg1;
    msg1 << "Cathode Bias (50uF): Idle Vk = " << std::fixed << std::setprecision(2) << vkIdle
        << " V -> Driven Vk = " << vkDriven << " V (Bias Shift = +" << biasShift
        << " V -> Dynamic Compression)";

    const bool passedBias = (biasShift > 1.0f);
    reportResult("Vox AC30 Class-A Dynamic Cathode Bias Shift", passedBias, msg1.str());

    // Cut Control Test (5 kHz damping)
    classA30.reset();
    classA30.setCut(0.0f);
    const double respOpen = measureFourierResponse(classA30, 5000.0, sampleRate, 0.05f);

    classA30.reset();
    classA30.setCut(1.0f);
    const double respCut = measureFourierResponse(classA30, 5000.0, sampleRate, 0.05f);

    const double cutDampingDb = 20.0 * std::log10((respOpen + 1e-9) / (respCut + 1e-9));

    std::ostringstream msg2;
    msg2 << "5 kHz Cut Response: Cut 0.0 (Open) = " << std::fixed << std::setprecision(4) << respOpen
        << " V, Cut 1.0 (Full) = " << respCut << " V -> Damping = "
        << std::setprecision(2) << cutDampingDb << " dB (> 6 dB required)";

    const bool passedCut = (respOpen > respCut && cutDampingDb > 6.0);
    reportResult("Vox AC30 Passive Cut Control High-Frequency Damping", passedCut, msg2.str());
}

// =============================================================================
// Test 5: Back-EMF Rückkopplung & NFB Presence/Resonance Frequenzgangbeeinflussung
// =============================================================================
void testNFBPresenceResonanceAndBackEMF() {
    std::cout << "\n=== Test 5: Back-EMF Coupling & NFB Presence / Resonance ===\n";

    constexpr double sampleRate = 48000.0;
    dsp::circuits::poweramps::PowerampEL34 amp;
    amp.prepare(sampleRate);
    amp.setMaster(0.8f);

    // 1. Presence Test at 5 kHz
    amp.setResonance(0.0f);
    amp.setPresence(0.0f);
    const double presLowResp = measureFourierResponse(amp, 5000.0, sampleRate, 0.05f);

    amp.setPresence(1.0f);
    const double presHighResp = measureFourierResponse(amp, 5000.0, sampleRate, 0.05f);

    const double presenceBoostDb = 20.0 * std::log10((presHighResp + 1e-9) / (presLowResp + 1e-9));

    // 2. Resonance Test at 85 Hz
    amp.setPresence(0.0f);
    amp.setResonance(0.0f);
    const double resLowResp = measureFourierResponse(amp, 85.0, sampleRate, 0.05f);

    amp.setResonance(1.0f);
    const double resHighResp = measureFourierResponse(amp, 85.0, sampleRate, 0.05f);

    const double resonanceBoostDb = 20.0 * std::log10((resHighResp + 1e-9) / (resLowResp + 1e-9));

    std::ostringstream msg1;
    msg1 << "Presence Boost (5 kHz) = " << std::fixed << std::setprecision(2) << presenceBoostDb
         << " dB (> 1.2 dB), Resonance Boost (85 Hz) = " << resonanceBoostDb << " dB (> 1.5 dB)";

    const bool passedEQ = (presenceBoostDb > 1.2 && resonanceBoostDb > 1.5);
    reportResult("NFB Loop Presence & Resonance EQ Control Response", passedEQ, msg1.str());

    // 3. Back-EMF dynamic feedback interaction test
    amp.reset();
    amp.setPresence(0.5f);
    amp.setResonance(0.5f);

    constexpr int numSamples = 4800;
    float sumDiff = 0.0f;

    for (int i = 0; i < numSamples; ++i) {
        const double t = static_cast<double>(i) / sampleRate;
        const float in = 0.3f * static_cast<float>(std::sin(2.0 * std::numbers::pi * 120.0 * t));
        const float syntheticBackEMF = 0.5f * static_cast<float>(std::sin(2.0 * std::numbers::pi * 120.0 * t + 0.5));

        const float outNoEmf = amp.processSample(in, 0.0f);
        const float outWithEmf = amp.processSample(in, syntheticBackEMF);

        sumDiff += std::abs(outWithEmf - outNoEmf);
    }

    std::ostringstream msg2;
    msg2 << "Cumulative Back-EMF Feedback Difference = " << std::fixed << std::setprecision(3) << sumDiff;

    const bool passedEMF = (sumDiff > 0.1f);
    reportResult("Speaker Back-EMF Dynamic Coupling into Power Amp Feedback Loop", passedEMF, msg2.str());
}

// =============================================================================
// Test 6: Full Chain Integration (Pedal -> Preamp -> Poweramp -> Speaker -> Cab)
// =============================================================================
void testFullChainIntegration() {
    std::cout << "\n=== Test 6: Full Signal Chain End-to-End Integration ===\n";

    constexpr double sampleRate = 48000.0;

    // Signal chain components:
    dsp::circuits::pedals::GreenOD9 pedal;
    dsp::circuits::preamps::BritLeadPreamp preamp;
    dsp::circuits::poweramps::PowerampEL34 poweramp;
    dsp::speaker::KlippelModel speaker;
    dsp::speaker::ConeBreakup breakup;
    dsp::convolver::PartitionedConvolver cabConvolver;

    pedal.prepare(sampleRate);
    pedal.setDrive(0.6f);
    pedal.setTone(0.6f);
    pedal.setLevel(0.7f);

    preamp.prepare(sampleRate);
    preamp.setPreampGain(0.7f);
    preamp.setMasterVolume(0.8f);
    preamp.setTreble(0.6f);
    preamp.setMiddle(0.5f);
    preamp.setBass(0.6f);

    poweramp.prepare(sampleRate);
    poweramp.setMaster(0.85f);
    poweramp.setPresence(0.6f);
    poweramp.setResonance(0.6f);

    speaker.prepare(sampleRate);
    breakup.prepare(sampleRate);
    cabConvolver.prepare(sampleRate, 512);

    // Synthesize 512-sample Marshall 1960A 4x12 Greenback IR
    constexpr size_t kCabIrLength = 512;
    std::vector<float> cabIr(kCabIrLength);
    for (size_t i = 0; i < kCabIrLength; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(sampleRate);
        const float decay = std::exp(-static_cast<float>(i) / 90.0f);
        cabIr[i] = decay * (std::sin(2.0f * std::numbers::pi_v<float> * 85.0f * t)
                          + 0.7f * std::sin(2.0f * std::numbers::pi_v<float> * 2600.0f * t)
                          + 0.4f * std::sin(2.0f * std::numbers::pi_v<float> * 4200.0f * t));
    }
    cabConvolver.loadImpulseResponse(cabIr.data(), kCabIrLength);

    // Process 20,000 samples of realistic guitar chord with closed-loop Back-EMF
    constexpr size_t kNumSamples = 20000;
    float peakOut = 0.0f;
    float sumSqOut = 0.0f;
    bool hasNaN = false;
    bool hasInf = false;

    float currentBackEMF = 0.0f;

    for (size_t n = 0; n < kNumSamples; ++n) {
        const double t = static_cast<double>(n) / sampleRate;

        // Realistic guitar chord decay envelope
        const float envelope = std::exp(-static_cast<float>(n) / 10000.0f);
        const float guitarIn = 0.25f * envelope * (
            static_cast<float>(std::sin(2.0 * std::numbers::pi * 82.41 * t))   // Low E
            + 0.8f * static_cast<float>(std::sin(2.0 * std::numbers::pi * 123.47 * t)) // B
            + 0.7f * static_cast<float>(std::sin(2.0 * std::numbers::pi * 164.81 * t)) // E
            + 0.6f * static_cast<float>(std::sin(2.0 * std::numbers::pi * 220.00 * t)) // A
        );

        // DSP Pipeline:
        // Guitar In -> TS9 -> JCM800 Preamp -> EL34 Poweramp (with Back-EMF feedback)
        // -> Klippel Speaker -> Cone Breakup -> Cab Convolver
        const float vPedal = pedal.processSample(guitarIn);
        const float vPreamp = preamp.processSample(vPedal);
        const float vPoweramp = poweramp.processSample(vPreamp, currentBackEMF);
        const float pSpeaker = speaker.processSample(vPoweramp);
        currentBackEMF = speaker.getBackEMF();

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

    const bool passed = (!hasNaN && !hasInf && peakOut > 0.01f && rmsOut > 0.005f);
    reportResult("Full Signal Chain (TS9 -> JCM800 Preamp -> EL34 Poweramp -> Klippel -> Breakup -> Cab)",
                 passed, msg.str());
}

// =============================================================================
// Test 7: 6L6GC Push-Pull Power Amp (Beam Tetrode, 4k:2 Ohm OT, 27k NFB Presence)
// =============================================================================
void testPoweramp6L6Tweed() {
    std::cout << "\n=== Test 7: 6L6GC Push-Pull Beam Tetrode Power Amp ===\n";

    dsp::circuits::poweramps::Poweramp6L6 amp;
    constexpr double sampleRate = 48000.0;
    amp.prepare(sampleRate);
    amp.setMaster(1.0f);

    // 1. Presence control response via 27k into Presence-Tail network (5k || 0.1uF)
    amp.setPresence(1.0f);
    const double respPresHigh = measureFourierResponse(amp, 5000.0, sampleRate, 0.5f);

    amp.setPresence(0.0f);
    const double respPresLow = measureFourierResponse(amp, 5000.0, sampleRate, 0.5f);

    const double presBoostDb = 20.0 * std::log10((respPresHigh + 1e-9) / (respPresLow + 1e-9));

    std::ostringstream msgPres;
    msgPres << "5 kHz Presence Boost = " << std::fixed << std::setprecision(2) << presBoostDb
            << " dB (> 1.5 dB required)";
    // With authentic 5F6-A 27k into 4.7k Presence network (beta0 ~ 0.148) and push-pull transformer,
    // open-loop to closed-loop ratio yields ~1.67 dB presence boost at 5 kHz.
    const bool presPassed = (presBoostDb > 1.5);
    reportResult("6L6GC 27k NFB Presence-Tail Network Frequency Response", presPassed, msgPres.str());

    // 2. GZ34 Dynamic Sag under continuous drive
    amp.reset();
    amp.setPresence(0.5f);
    constexpr int kSagSamples = 9600; // 200 ms
    for (int i = 0; i < kSagSamples; ++i) {
        const double t = static_cast<double>(i) / sampleRate;
        const float in = 2.0f * static_cast<float>(std::sin(2.0 * std::numbers::pi * 110.0 * t));
        (void)amp.processSample(in);
    }
    const float supplyV = amp.getSupplyVoltage();
    const float sagV = amp.getSagVoltage();

    std::ostringstream msgSag;
    msgSag << "B+ Supply = " << std::fixed << std::setprecision(1) << supplyV
           << " V (Sag = " << sagV << " V, ~" << (sagV / 460.0f * 100.0f) << "%)";
    const bool sagPassed = (supplyV < 455.0f && sagV > 2.0f);
    reportResult("6L6GC GZ34 Tube Rectifier Dynamic Sag under Heavy Drive", sagPassed, msgSag.str());

    // Settled, coherent 1-second windows contain exactly440cycles. The old
    // rounded ten-period window and unsupported THD>5% floor mixed leakage,
    // startup and a guessed hardware target. Verify nonlinear behavior here;
    // component/KCL accuracy is checked independently in test_tweed_pi.cpp.
    double gain[2]{}, harmonicRatio[2]{}; bool stable=true;
    for(int level=0;level<2;++level) {
        const float amplitude=level==0 ? .05f : 10.f;
        amp.reset(); amp.setPresence(.5f); amp.setSagAmount(.5f);
        double re[3]{}, im[3]{};
        for(int n=0;n<96000;++n) {
            const double phase=2*std::numbers::pi*440*n/sampleRate;
            const double y=amp.processSample(amplitude*std::sin(phase));
            stable=stable&&std::isfinite(y)&&amp.getPhaseInverter().converged();
            if(n<48000) continue;
            for(int k=0;k<3;++k) {
                re[k]+=y*std::cos((k+1)*phase);
                im[k]+=y*std::sin((k+1)*phase);
            }
        }
        const double fundamental=std::hypot(re[0],im[0]);
        gain[level]=2*fundamental/(48000*amplitude);
        harmonicRatio[level]=std::sqrt(re[1]*re[1]+im[1]*im[1]+re[2]*re[2]+im[2]*im[2])/fundamental;
    }
    std::ostringstream msgHarm;
    msgHarm<<"clean/overdriven gain="<<gain[0]<<"/"<<gain[1]
           <<", H2+H3/fundamental="<<harmonicRatio[0]<<"/"<<harmonicRatio[1];
    const bool harmPassed=stable&&gain[0]>0&&gain[1]>0
        &&gain[1]<.9*gain[0]&&harmonicRatio[1]>10*harmonicRatio[0];
    reportResult("6L6GC coherent gain compression, harmonic growth and PI convergence",harmPassed,msgHarm.str());

}

// =============================================================================
// Test 8: JTM45 PI-Rail Sag Coupling & Single Grid Voltage Transfer
// =============================================================================
void testBritKT66PIRailSagAndKT66SingleGridTransfer() {
    std::cout << "\n=== Test 8: JTM45 PI Rail Sag Coupling & Exact Grid Voltage Transfer ===\n";

    dsp::circuits::poweramps::PowerampKT66 amp;
    constexpr double sampleRate = 48000.0;
    amp.prepare(sampleRate);
    amp.setMaster(1.0f);
    amp.setSagAmount(1.0f);

    // 1. Quiescent PI Rail: at idle, B+ = 400V, PI rail = 390V (0.975x)
    const float piV_idle = amp.getPhaseInverterSupplyVoltage();
    const bool idlePiPassed = (std::abs(piV_idle - 390.0f) < 0.1f);

    // 2. Drive amp heavily to induce sag (5 V: see Test 2, #57)
    constexpr int burstSamples = 4800; // 100 ms burst
    for (int i = 0; i < burstSamples; ++i) {
        const double t = static_cast<double>(i) / sampleRate;
        const float in = 5.0f * static_cast<float>(std::sin(2.0 * std::numbers::pi * 200.0 * t));
        (void)amp.processSample(in);
    }

    const float bSupply_sagged = amp.getSupplyVoltage();
    const float piV_sagged = amp.getPhaseInverterSupplyVoltage();
    const float expectedPi_sagged = bSupply_sagged * (390.0f / 400.0f);

    std::ostringstream msgSag;
    msgSag << "Idle PI Rail = " << std::fixed << std::setprecision(1) << piV_idle
           << " V -> Sagged PI Rail = " << piV_sagged << " V (Supply = " << bSupply_sagged
           << " V, Expected = " << expectedPi_sagged << " V)";

    // PI rail must actively sag with B+ supply (piV_sagged < 365.0V), matching 0.975 * vSupply
    // A constant 390V call is strictly rejected:
    const bool sagPiPassed = (piV_sagged < 365.0f) && 
                             (std::abs(piV_sagged - expectedPi_sagged) < 0.1f) &&
                             (piV_sagged != 390.0f);

    reportResult("JTM45 Phase Inverter Rail Dynamic Sag Coupling",
                 idlePiPassed && sagPiPassed, msgSag.str());

    // 3. Exact Single Grid Voltage Transfer Verification
    // Verify that computeKT66Current uses the exact solved grid voltage without double-compression.
    // At vDrive = +43.0V (Vbias = -38V), vgk = +5.0V.
    // Exact single-stage transfer: vgk = +5.0V -> Veff = 55.0V -> iCathode = 0.2841A.
    // If double-compressed by vgk/(1+0.1*vgk): vgk = +3.333V -> Veff = 53.333V -> iCathode = 0.2730A.
    const auto outSingle = dsp::circuits::poweramps::PowerampKT66::computeKT66Current(43.0f, 400.0f);
    constexpr float expectedIkSingle = 0.2841f;
    const float errSingle = std::abs(outSingle.iCathode - expectedIkSingle);

    std::ostringstream msgGrid;
    msgGrid << "KT66 Ik at vgk = +5.0V: " << std::setprecision(4) << outSingle.iCathode
            << " A (exact single-stage target = " << expectedIkSingle << " A, deviation = "
            << errSingle << " A; double-clipped would be ~0.2730 A)";

    const bool gridPassed = (errSingle < 0.0015f) && (outSingle.iCathode > 0.280f);
    reportResult("KT66 Power Stage Direct Grid Voltage Transfer (No Duplicate Clipping)",
                 gridPassed, msgGrid.str());
}

// =============================================================================
// Test 9: JCM800 2203 4x EL34 Quiescent Current Baseline & Silence Supply Invariance
// =============================================================================
// Since #43 the 2203 runs on the drawn HT supply (BritLeadPowerSupply): the anode
// node carries 100 Hz bridge ripple, so the former "B+ = 460 V, sag < 10 mV"
// check of the sag envelope no longer applies. Checked instead over 1 s of
// silence: idle current per valve = the bias set point (kIdleAnodeCurrent),
// the supply starts in its periodic steady state (the mean over the first and
// the last mains period agree, no drift), and the mean B+ equals the idle point.
void testEL34IdleSilenceSag() {
    std::cout << "\n=== Test 9: JCM800 4x EL34 Idle Silence Supply Invariance (1s at 192kHz) ===\n";

    using dsp::circuits::poweramps::PowerampEL34;
    constexpr double sampleRate = 192000.0;
    constexpr int numSamples = 192000;
    constexpr int period = 3840; // one 50 Hz mains period at 192 kHz
    PowerampEL34 amp;
    amp.prepare(sampleRate);
    amp.setPresence(0.5f);

    double firstMean = 0.0, lastMean = 0.0, maxIa = 0.0, minIa = 1.0;
    for (int i = 0; i < numSamples; ++i) {
        (void)amp.processSample(0.0f);
        const double v = amp.getSupplyVoltage();
        if (i < period) firstMean += v / period;
        if (i >= numSamples - period) lastMean += v / period;
        const double ia = amp.getLastBranch1().iAnodeSingle;
        maxIa = std::max(maxIa, ia);
        minIa = std::min(minIa, ia);
    }
    const double idleMean = PowerampEL34::idleOperatingPoint().rawAverage;

    std::ostringstream msg;
    msg << std::fixed << std::setprecision(3) << "1s silence (192kHz): B+ mean first/last period = "
        << firstMean << " / " << lastMean << " V (idle point " << idleMean << " V), Ia per valve "
        << minIa * 1e3 << " .. " << maxIa * 1e3 << " mA (set point "
        << PowerampEL34::kIdleAnodeCurrent * 1e3 << " mA), bias " << amp.getBiasVoltage() << " V";

    const bool noDrift = std::abs(lastMean - firstMean) < 0.05 && std::abs(lastMean - idleMean) < 0.05;
    const bool idleCurrent = std::abs(minIa - PowerampEL34::kIdleAnodeCurrent) < 0.5e-3
                          && std::abs(maxIa - PowerampEL34::kIdleAnodeCurrent) < 0.5e-3;
    reportResult("JCM800 4x EL34 Quiescent Current Baseline & Silence Supply Invariance",
                 noDrift && idleCurrent, msg.str());
}

} // anonymous namespace

int main() {
    std::cout << "====================================================\n";
    std::cout << "  VINTAMPED - POWER AMPS & TUBE SAG (C++20)\n";
    std::cout << "====================================================\n";

    testPhaseInverter();
    testTubeRectifierSag();
    testKT66vsEL34Harmonics();
    testClassA30DynamicBehavior();
    testNFBPresenceResonanceAndBackEMF();
    testFullChainIntegration();
    testPoweramp6L6Tweed();
    testBritKT66PIRailSagAndKT66SingleGridTransfer();
    testEL34IdleSilenceSag();

    std::cout << "\n====================================================\n";
    std::cout << "POWER AMPS SUMMARY: " << g_passedTests << " PASSED, " << g_failedTests << " FAILED.\n";
    std::cout << "====================================================\n";

    return (g_failedTests == 0) ? 0 : 1;
}
