#include "dsp/circuits/reverb/SpringReverbDriver.h"
#include "dsp/circuits/reverb/SpringTankConvolver.h"
#include "dsp/circuits/reverb/SpringReverb.h"
#include "dsp/circuits/RigManager.h"
#include "dsp/circuits/RigEnums.h"

#include <iostream>
#include <iomanip>
#include <vector>
#include <cmath>
#include <numbers>
#include <chrono>
#include <numeric>
#include <cassert>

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

// =============================================================================
// Test 1: 12AT7 Driver Harmonic Saturation & Bass Compression under High Dwell
// =============================================================================
void testDriverHarmonicSaturation() {
    std::cout << "\n--- Test 1: 12AT7 Driver Stage Saturation & Compression ---\n";

    constexpr double sampleRate = 48000.0;
    dsp::circuits::reverb::SpringReverbDriver driver;
    driver.prepare(sampleRate);

    // Verify DC Operating Point (Rdc = 1.5k vs Rac = 22.8k):
    // In Fender AB763: Vb = 410V, Rdc = 1.5k, Rk = 2.2k -> Vp0 ~ 405.5V, Ia0 ~ 3.0mA, Vk0 ~ 6.61V (total twin-triode)
    const float vp0 = driver.getDriverStage().getDCPlateVoltage();
    const float ia0 = driver.getDriverStage().getDCAnodeCurrent();
    const float vk0 = driver.getDriverStage().getCathodeVoltage();
    const bool dcBiasValid = (vp0 > 395.0f && vp0 < 415.0f) && (ia0 > 0.002f && ia0 < 0.0045f) && (vk0 > 6.0f && vk0 < 7.2f);
    reportResult("12AT7 Reverb Driver DC Bias (Rdc=1.5k, Rk=2.2k, Vb=410V -> Vp0 ~ 405.5V, Ia0 ~ 3.0mA, Vk0 ~ 6.61V)",
                 dcBiasValid,
                 "Vp0 = " + std::to_string(vp0) + " V, Ia0 = " + std::to_string(ia0 * 1000.0f) + " mA, Vk0 = " + std::to_string(vk0) + " V");

    // TriodeStage setter consistency check (setSupplyVoltage 250V -> 350V after prepare)
    dsp::wdf::TriodeStage stageOrig, stageChanged;
    stageOrig.prepare(sampleRate);
    stageChanged.prepare(sampleRate);
    stageChanged.setSupplyVoltage(350.0f);
    float maxVpDiff = 0.0f;
    for (int i = 0; i < 4800; ++i) {
        (void)stageOrig.processSample(0.0f);
        (void)stageChanged.processSample(0.0f);
        maxVpDiff = std::max(maxVpDiff, std::abs(stageOrig.getPlateVoltage() - stageChanged.getPlateVoltage()));
    }
    reportResult("TriodeStage setSupplyVoltage Dynamic Consistency",
                 maxVpDiff > 10.0f,
                 "Max Vp Difference (250V vs 350V) = " + std::to_string(maxVpDiff) + " V");

    // 1. Moderate dwell (0.25): Clean, dynamic transfer
    driver.setDwell(0.25f);
    constexpr int kWarmup = 4800;
    constexpr int kAnalysis = 4800;
    float peakClean = 0.0f;
    for (int i = 0; i < kWarmup + kAnalysis; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(sampleRate);
        const float in = 8.0f * std::sin(2.0f * std::numbers::pi_v<float> * 440.0f * t);
        const float out = driver.processSample(in);
        if (i >= kWarmup) {
            peakClean = std::max(peakClean, std::abs(out));
        }
    }

    // 2. High dwell (1.00): High transient drive producing tube & transformer core compression
    driver.reset();
    driver.setDwell(1.0f);
    float peakDriven = 0.0f;
    float sumSq = 0.0f;
    for (int i = 0; i < kWarmup + kAnalysis; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(sampleRate);
        const float in = 25.0f * std::sin(2.0f * std::numbers::pi_v<float> * 440.0f * t);
        const float out = driver.processSample(in);
        if (i >= kWarmup) {
            peakDriven = std::max(peakDriven, std::abs(out));
            sumSq += out * out;
        }
    }
    const float rmsDriven = std::sqrt(sumSq / static_cast<float>(kAnalysis));

    // Transformer core saturation limits the peak swing smoothly
    const bool compressionActive = (peakDriven < 2.0f) && (rmsDriven > 0.3f) && (peakDriven > peakClean);
    reportResult("12AT7 & 125A20B Dynamic Compression & Soft Limiting",
                 compressionActive,
                 "Clean Peak = " + std::to_string(peakClean) + ", Driven Peak = " + std::to_string(peakDriven) + ", RMS = " + std::to_string(rmsDriven));

    // Transformer high-frequency roll-off verification (> 6.5 kHz cut)
    driver.reset();
    driver.setDwell(0.5f);
    float peak1k = 0.0f;
    float peak10k = 0.0f;

    for (int i = 0; i < kWarmup + 2000; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(sampleRate);
        const float out1k = driver.processSample(2.0f * std::sin(2.0f * std::numbers::pi_v<float> * 1000.0f * t));
        if (i >= kWarmup) peak1k = std::max(peak1k, std::abs(out1k));
    }
    driver.reset();
    for (int i = 0; i < kWarmup + 2000; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(sampleRate);
        const float out10k = driver.processSample(2.0f * std::sin(2.0f * std::numbers::pi_v<float> * 10000.0f * t));
        if (i >= kWarmup) peak10k = std::max(peak10k, std::abs(out10k));
    }

    const float attenDb = 20.0f * std::log10(std::max(peak10k / std::max(peak1k, 1.0e-5f), 1.0e-6f));
    reportResult("125A20B Leakage Inductance HF Cut (>6.5 kHz)",
                 (attenDb < -6.0f),
                 "10kHz vs 1kHz Attenuation = " + std::to_string(attenDb) + " dB");
}

// =============================================================================
// Test 2: Convolver Deterministic 0 Samples Latency & Spring Dispersion
// =============================================================================
void testConvolverZeroLatencyAndDispersion() {
    std::cout << "\n--- Test 2: Accutronics Convolver Zero-Latency & Dispersion ---\n";

    constexpr double sampleRate = 48000.0;
    dsp::circuits::reverb::SpringTankConvolver tank;
    tank.prepare(sampleRate, 64);

    // 1. Verify 0 Samples Latency:
    // Feed unit impulse [1.0, 0.0, ...]
    // The head partition (FIR 64 samples) must respond synchronously without any sample delay
    tank.reset();
    const auto& ir = tank.getIrBuffer();

    // PartitionedConvolver peak-normalizes the IR internally, so we must
    // compare against the normalized first sample, not the raw one.
    float irPeak = 0.0f;
    for (const auto& s : ir) irPeak = std::max(irPeak, std::abs(s));
    const float normFactor = (irPeak > 1.0e-9f) ? (1.0f / irPeak) : 1.0f;
    const float firstIrSampleNorm = ir[0] * normFactor;

    const float out0 = tank.processSample(1.0f);
    const float out1 = tank.processSample(0.0f);
    (void)out1; // Advances convolver state; value not checked here

    // Head partition produces exact instantaneous output
    reportResult("Convolver Deterministic 0 Samples Latency",
                 std::abs(out0 - firstIrSampleNorm) < 1.0e-4f,
                 "Sample 0 Output = " + std::to_string(out0) + " (expected " + std::to_string(firstIrSampleNorm) + ")");

    // 2. Multi-Spring Echo Spacing:
    // 4AB3C1B tank has primary reflection arrival ~29 ms (~1400 samples @ 48kHz)
    tank.reset();
    std::vector<float> impulseOut(4800, 0.0f);
    for (size_t n = 0; n < impulseOut.size(); ++n) {
        impulseOut[n] = tank.processSample((n == 0) ? 1.0f : 0.0f);
    }

    // Find first significant reflection burst after initial delay
    size_t peakIdx = 0;
    float peakAmp = 0.0f;
    for (size_t n = 100; n < 3000; ++n) {
        if (std::abs(impulseOut[n]) > peakAmp) {
            peakAmp = std::abs(impulseOut[n]);
            peakIdx = n;
        }
    }

    const float delayMs = static_cast<float>(peakIdx) / static_cast<float>(sampleRate) * 1000.0f;
    reportResult("Accutronics 4AB3C1B Spring Chirp Arrival (~29 ms)",
                 (delayMs >= 25.0f && delayMs <= 35.0f && peakAmp > 0.05f),
                 "Measured Arrival = " + std::to_string(delayMs) + " ms, Peak Amp = " + std::to_string(peakAmp));

    // 3. Tank Model Switching (2-Spring vs 3-Spring):
    tank.setTankType(dsp::circuits::ReverbType::Accutronics_9AB3C1B);
    reportResult("Tank Model Switch to 9AB3C1B",
                 tank.getTankType() == dsp::circuits::ReverbType::Accutronics_9AB3C1B);
}

// =============================================================================
// Test 3: Zero-CPU Bypass when reverb_mix == 0.0f
// =============================================================================
void testZeroCpuBypass() {
    std::cout << "\n--- Test 3: Zero-CPU Bypass when reverb_mix == 0.0f ---\n";

    constexpr double sampleRate = 48000.0;
    dsp::circuits::reverb::SpringReverb reverb;
    reverb.prepare(sampleRate, 64);

    // When mix == 0.0, output should be pure dry peaked signal
    reverb.setMix(0.0f);
    reverb.reset();

    constexpr size_t kSamples = 96000; // 2 seconds of audio
    std::vector<float> input(kSamples);
    for (size_t i = 0; i < kSamples; ++i) {
        input[i] = std::sin(2.0f * std::numbers::pi_v<float> * 440.0f * (static_cast<float>(i) / 48000.0f));
    }

    // Measure computation time with mix = 0.0 (Bypassed in generic mode)
    const auto t0 = std::chrono::high_resolution_clock::now();
    float dummyBypass = 0.0f;
    for (size_t i = 0; i < kSamples; ++i) {
        dummyBypass += reverb.processSample(input[i], false);
    }
    const auto t1 = std::chrono::high_resolution_clock::now();
    const double elapsedBypassMs = std::chrono::duration<double, std::milli>(t1 - t0).count();

    // Measure computation time with mix = 0.35 (Active Convolver + Driver, best of 3 runs to avoid OS preemption jitter)
    double elapsedActiveMs = 1e9;
    for (int run = 0; run < 3; ++run) {
        reverb.setMix(0.35f);
        reverb.reset();
        const auto t2 = std::chrono::high_resolution_clock::now();
        float dummyActive = 0.0f;
        for (size_t i = 0; i < kSamples; ++i) {
            dummyActive += reverb.processSample(input[i], false);
        }
        const auto t3 = std::chrono::high_resolution_clock::now();
        const double runMs = std::chrono::duration<double, std::milli>(t3 - t2).count();
        elapsedActiveMs = std::min(elapsedActiveMs, runMs);
        (void)dummyActive;
    }

    // Real-Time CPU load calculation (2000 ms audio duration)
    const double cpuLoadActive = (elapsedActiveMs / 2000.0) * 100.0;
    const double cpuLoadBypass = (elapsedBypassMs / 2000.0) * 100.0;

    reportResult("Zero-CPU Bypass Speedup vs Active",
                 (elapsedBypassMs < elapsedActiveMs * 0.30),
                 "Bypass = " + std::to_string(elapsedBypassMs) + " ms (" + std::to_string(cpuLoadBypass) + "% CPU), Active = " + std::to_string(elapsedActiveMs) + " ms (" + std::to_string(cpuLoadActive) + "% CPU)");

    reportResult("Active Spring Reverb CPU Load < 5% Budget",
                 (cpuLoadActive < 5.0),
                 "Measured CPU Load = " + std::to_string(cpuLoadActive) + "%");

    (void)dummyBypass;
}

// =============================================================================
// Test 4: Fender AB763 3.3M || 10pF Silver Presence Sparkle
// =============================================================================
void testDrySummingFilterFrequencyResponse() {
    std::cout << "\n--- Test 4: AB763 Dry Summing Filter Sparkle Boost ---\n";

    constexpr double sampleRate = 48000.0;
    dsp::circuits::reverb::SpringReverb reverb;
    reverb.prepare(sampleRate, 64);
    reverb.setMix(0.0f); // Pure dry path through AB763 3.3M || 10pF filter

    // Compare 1 kHz (midband reference) vs 10 kHz (silver presence sparkle)
    constexpr int kWarmup = 2400;
    constexpr int kMeasure = 4800;

    float peak1k = 0.0f;
    reverb.reset();
    for (int i = 0; i < kWarmup + kMeasure; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(sampleRate);
        const float out = reverb.processSample(0.05f * std::sin(2.0f * std::numbers::pi_v<float> * 1000.0f * t));
        if (i >= kWarmup) peak1k = std::max(peak1k, std::abs(out));
    }

    float peak10k = 0.0f;
    reverb.reset();
    for (int i = 0; i < kWarmup + kMeasure; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(sampleRate);
        const float out = reverb.processSample(0.05f * std::sin(2.0f * std::numbers::pi_v<float> * 10000.0f * t));
        if (i >= kWarmup) peak10k = std::max(peak10k, std::abs(out));
    }

    const float presenceBoostDb = 20.0f * std::log10(peak10k / peak1k);
    reportResult("AB763 3.3M || 10pF Presence Sparkle (+2.0 dB to +9.0 dB @ 10kHz)",
                 (presenceBoostDb >= 2.0f && presenceBoostDb <= 9.0f),
                 "10kHz Boost = " + std::to_string(presenceBoostDb) + " dB");
}

// =============================================================================
// Test 5: '65 Blackface Preset Integration & RigManager Signal Flow
// =============================================================================
void testRigManagerIntegration() {
    std::cout << "\n--- Test 5: '65 Blackface Deluxe RigManager Integration ---\n";

    dsp::circuits::RigManager rig;
    rig.prepare(48000.0, 64);

    // 1. Blackface Preset default: Reverb is active (mix = 0.25, dwell = 0.50)
    rig.setRigPreset(dsp::circuits::RigPreset::Blackface65);
    const float bfMix = rig.getReverbMix();
    const float bfDwell = rig.getReverbDwell();
    const auto bfType = rig.getReverbType();

    reportResult("Blackface '65 Default Reverb Active (mix = 0.25)",
                 (std::abs(bfMix - 0.25f) < 0.01f && std::abs(bfDwell - 0.50f) < 0.01f && bfType == dsp::circuits::ReverbType::Accutronics_4AB3C1B),
                 "Mix = " + std::to_string(bfMix) + ", Dwell = " + std::to_string(bfDwell));

    // 2. Other presets default to Reverb bypassed (mix = 0.0)
    rig.setRigPreset(dsp::circuits::RigPreset::Bluesbreaker62);
    const float bbMix = rig.getReverbMix();
    reportResult("Bluesbreaker '62 Default Reverb Bypassed (mix = 0.0)",
                 (bbMix == 0.0f),
                 "Mix = " + std::to_string(bbMix));

    rig.setRigPreset(dsp::circuits::RigPreset::Tweed59);
    const float tweedMix = rig.getReverbMix();
    reportResult("Tweed '59 Default Reverb Bypassed (mix = 0.0)",
                 (tweedMix == 0.0f),
                 "Mix = " + std::to_string(tweedMix));

    // 3. Process audio through Blackface with active reverb
    rig.setRigPreset(dsp::circuits::RigPreset::Blackface65);
    std::vector<float> buffer(4800, 0.0f);
    // Transient pluck
    buffer[0] = 0.8f;
    rig.processBlock(buffer.data(), buffer.size());

    // Verify tail energy exists from spring reverb
    float tailEnergy = 0.0f;
    for (size_t i = 1500; i < 4800; ++i) {
        tailEnergy += buffer[i] * buffer[i];
    }

    reportResult("Spring Reverb Tail Energy on Pick Transient",
                 (tailEnergy > 1.0e-5f),
                 "Tail Energy (samples 1500-4800) = " + std::to_string(tailEnergy));
}

// =============================================================================
// Test 6: Authentic V3 Driver Grid Coupling (Send Port, Grid Leak, Grid Conduction)
// =============================================================================
void testV3DriverGridCoupling() {
    std::cout << "\n--- Test 6: V3 Driver Grid Direct Coupling & Non-linear Grid Conduction ---\n";

    constexpr double sampleRate = 48000.0;
    dsp::circuits::reverb::SpringReverb reverb;
    reverb.prepare(sampleRate);
    reverb.reset();

    dsp::circuits::reverb::SpringReverbDriver driver;
    driver.prepare(sampleRate);
    driver.reset();

    // 1. Kleinsignal (100 mV Peak @ 1 kHz): Direct 1:1 port voltage to grid transfer
    float maxRatioError = 0.0f;
    float maxSendVoltageSmall = 0.0f;
    for (int i = 0; i < 4800; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(sampleRate);
        const float in = 0.10f * std::sin(2.0f * std::numbers::pi_v<float> * 1000.0f * t);

        const auto out = reverb.getCoupledSystem().processSample(0.0f, in, 0.0f);
        const float vSend = out.vSend;
        (void)driver.processDriverSample(vSend);
        const float vGrid = driver.getDriverStage().getGridVoltage();

        maxSendVoltageSmall = std::max(maxSendVoltageSmall, std::abs(vSend));
        if (std::abs(vSend) > 1.0e-4f) {
            const float ratio = vGrid / vSend;
            maxRatioError = std::max(maxRatioError, std::abs(ratio - 1.0f));
        }
    }

    reportResult("V3 Driver Grid Direct Transfer (Vgrid / Vsend == 1.0, Rg = 0)",
                 (maxRatioError < 1.0e-5f && maxSendVoltageSmall > 0.01f),
                 "Max Ratio Error = " + std::to_string(maxRatioError) + ", Peak Send = " + std::to_string(maxSendVoltageSmall) + " V");

    // 2. Grosssignal (2.0 V Peak @ 250 Hz): Non-linear Grid Conduction into Send Port
    reverb.reset();
    driver.reset();
    float maxIg3 = 0.0f;
    float maxSendVoltageLarge = 0.0f;
    double maxActualKCL = 0.0;
    double maxGridError = 0.0;
    for (int i = 0; i < 4800; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(sampleRate);
        const float in = 2.0f * std::sin(2.0f * std::numbers::pi_v<float> * 250.0f * t);

        const double hs = reverb.getCoupledSystem().getIhistCsend();
        const double h20 = reverb.getCoupledSystem().getIhistC20n();
        const double hd = reverb.getCoupledSystem().getIhistCdry();

        const auto out = reverb.getCoupledSystem().processSample(0.0f, in, 0.0f, driver.getDriverStageMutable());
        const float vSend = out.vSend;
        (void)driver.finishDriverSampleFromPlateVoltage(driver.getDriverStage().getLastPlateAC());

        const auto& tStage = driver.getDriverStage();
        const float ig3 = tStage.getGridCurrent();

        const double s = reverb.getCoupledSystem().getVs();
        const double d = reverb.getCoupledSystem().getAD2P2() * (reverb.getCoupledSystem().getVp2() - reverb.getCoupledSystem().getDCPlateVoltage())
                       + reverb.getCoupledSystem().getAD2S() * s
                       + reverb.getCoupledSystem().getAD2G() * reverb.getCoupledSystem().getVg()
                       + (-h20 + hs + hd) / reverb.getCoupledSystem().getGD2();
        const double capCurrent = reverb.getCoupledSystem().getGCsend() * (d - s) - hs;
        const double actualKCL = std::abs(-capCurrent + s / 1e6 + ig3);
        const double gridError = std::abs(s - tStage.getCathodeVoltage() - tStage.getVgk());

        maxActualKCL = std::max(maxActualKCL, actualKCL);
        maxGridError = std::max(maxGridError, gridError);
        maxSendVoltageLarge = std::max(maxSendVoltageLarge, vSend);
        maxIg3 = std::max(maxIg3, ig3);
    }

    reportResult("V3 Driver Non-Linear Grid Conduction & Exact Simultaneous KCL (KCL < 1e-7 A, gridError < 1e-5 V)",
                 (maxIg3 > 1.0e-5f && maxSendVoltageLarge > 5.9f && maxActualKCL < 1e-7 && maxGridError < 1e-5),
                 "Max Peak Send = " + std::to_string(maxSendVoltageLarge) + " V, Peak Ig3 = " + std::to_string(maxIg3 * 1000.0f) + " mA, KCL error = " + std::to_string(maxActualKCL) + " A, Grid error = " + std::to_string(maxGridError) + " V");
}

} // namespace

int main() {
    std::cout << "====================================================\n";
    std::cout << "  WDF GUITAR RIG - PHYSICAL SPRING REVERB TESTS     \n";
    std::cout << "====================================================\n";

    testDriverHarmonicSaturation();
    testConvolverZeroLatencyAndDispersion();
    testZeroCpuBypass();
    testDrySummingFilterFrequencyResponse();
    testRigManagerIntegration();
    testV3DriverGridCoupling();

    std::cout << "\n====================================================\n";
    std::cout << "SPRING REVERB SUMMARY: " << g_passedTests << " PASSED, "
              << g_failedTests << " FAILED.\n";
    std::cout << "====================================================\n";

    return (g_failedTests == 0) ? 0 : 1;
}
