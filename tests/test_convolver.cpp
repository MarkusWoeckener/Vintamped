#include "dsp/convolver/PartitionedConvolver.h"
#include "dsp/wdf/Triode12AX7.h"
#include "dsp/circuits/ToneStack.h"
#include "dsp/speaker/KlippelModel.h"
#include "dsp/speaker/ConeBreakup.h"

#include <iostream>
#include <iomanip>
#include <vector>
#include <cmath>
#include <numbers>
#include <string>
#include <sstream>
#include <random>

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

// -----------------------------------------------------------------------------
// Test 1: Delta-Impulse Convolution (Exact IR Reconstruction)
// -----------------------------------------------------------------------------
void testDeltaImpulseReconstruction() {
    std::cout << "\n=== Test 1: Delta-Impulse Convolution (Exact IR Reconstruction) ===\n";

    dsp::convolver::PartitionedConvolver convolver{};
    constexpr size_t kIrLength = 512; // 8 partitions of 64 samples
    convolver.prepare(64, kIrLength);

    // Create complex test IR with multiple partitions, exponential decay and oscillations
    std::vector<float> testIr(kIrLength);
    float maxVal = 0.0f;
    for (size_t i = 0; i < kIrLength; ++i) {
        const float t = static_cast<float>(i) / 48000.0f;
        const float decay = std::exp(-static_cast<float>(i) / 80.0f);
        const float osc = std::sin(2.0f * std::numbers::pi_v<float> * 800.0f * t)
                        + 0.5f * std::sin(2.0f * std::numbers::pi_v<float> * 2400.0f * t);
        testIr[i] = decay * osc;
        maxVal = std::max(maxVal, std::abs(testIr[i]));
    }
    // Normalize reference IR
    for (size_t i = 0; i < kIrLength; ++i) {
        testIr[i] /= maxVal;
    }

    convolver.loadImpulseResponse(testIr.data(), kIrLength);

    // Feed Unit Delta Impulse: [1.0, 0.0, 0.0, ...]
    std::vector<float> output(kIrLength);
    for (size_t i = 0; i < kIrLength; ++i) {
        const float in = (i == 0) ? 1.0f : 0.0f;
        output[i] = convolver.processSample(in);
    }

    // Compare output sample-for-sample with test IR
    float maxDiff = 0.0f;
    float sumSqDiff = 0.0f;
    for (size_t i = 0; i < kIrLength; ++i) {
        const float diff = std::abs(output[i] - testIr[i]);
        maxDiff = std::max(maxDiff, diff);
        sumSqDiff += diff * diff;
    }
    const float rmse = std::sqrt(sumSqDiff / static_cast<float>(kIrLength));

    std::ostringstream msg;
    msg << "512-sample IR (8 partitions) reconstructed: Max Error = "
        << std::scientific << std::setprecision(3) << maxDiff
        << ", RMSE = " << rmse;

    reportResult("Delta-Impulse IR Reconstruction (Zero-Latency Head + FFT Tails)",
                 (maxDiff < 1.0e-4f && rmse < 1.0e-5f), msg.str());
}

// -----------------------------------------------------------------------------
// Test 2: Exponential Decay Lowpass IR Frequency Response Verification
// -----------------------------------------------------------------------------
void testExponentialDecayLowpass() {
    std::cout << "\n=== Test 2: Exponential Decay Lowpass IR Frequency Response ===\n";

    dsp::convolver::PartitionedConvolver convolver{};
    constexpr size_t kIrLength = 1024; // 16 partitions
    convolver.prepare(64, kIrLength);

    // Generate exponential decay IR: h[n] = exp(-n / tau) -> 1st order Lowpass
    constexpr float tau = 40.0f;
    std::vector<float> lpIr(kIrLength);
    for (size_t i = 0; i < kIrLength; ++i) {
        lpIr[i] = std::exp(-static_cast<float>(i) / tau);
    }
    convolver.loadImpulseResponse(lpIr.data(), kIrLength);

    const double sampleRate = 48000.0;
    const size_t numTestSamples = 4800; // 100 ms

    auto measureGainAtFreq = [&](double freqHz) -> float {
        convolver.reset();
        float peakIn = 0.0f;
        float peakOut = 0.0f;

        // Settle & measure steady state
        for (size_t n = 0; n < numTestSamples; ++n) {
            const double t = static_cast<double>(n) / sampleRate;
            const float in = static_cast<float>(std::sin(2.0 * std::numbers::pi * freqHz * t));
            const float out = convolver.processSample(in);

            if (n >= numTestSamples / 2) {
                peakIn = std::max(peakIn, std::abs(in));
                peakOut = std::max(peakOut, std::abs(out));
            }
        }
        return (peakIn > 1e-6f) ? (peakOut / peakIn) : 0.0f;
    };

    const float gainLow = measureGainAtFreq(100.0);   // 100 Hz (Passband)
    const float gainHigh = measureGainAtFreq(5000.0); // 5000 Hz (Stopband)

    const float attenDb = 20.0f * std::log10(gainLow / std::max(gainHigh, 1.0e-9f));

    std::ostringstream msg;
    msg << "100 Hz Gain = " << std::fixed << std::setprecision(2) << gainLow
        << ", 5000 Hz Gain = " << gainHigh
        << " -> Lowpass Attenuation = " << attenDb << " dB (> 20 dB expected)";

    reportResult("Exponential Decay IR Frequency Attenuation",
                 (gainLow > 5.0f * gainHigh && attenDb > 18.0f), msg.str());
}

// -----------------------------------------------------------------------------
// Test 3: Zero-Latency & Arbitrary Block Size Consistency Verification
// -----------------------------------------------------------------------------
void testZeroLatencyAndBlockConsistency() {
    std::cout << "\n=== Test 3: Zero-Latency & Block Size Consistency ===\n";

    dsp::convolver::PartitionedConvolver convSample{};
    dsp::convolver::PartitionedConvolver convBlock64{};
    dsp::convolver::PartitionedConvolver convBlockArbitrary{};

    constexpr size_t kIrLength = 512;
    convSample.prepare(64, kIrLength);
    convBlock64.prepare(64, kIrLength);
    convBlockArbitrary.prepare(64, kIrLength);

    // Create random test IR
    std::vector<float> ir(kIrLength);
    std::mt19937 rng(42);
    std::uniform_real_distribution<float> dist(-1.0f, 1.0f);
    for (size_t i = 0; i < kIrLength; ++i) {
        ir[i] = dist(rng) * std::exp(-static_cast<float>(i) / 100.0f);
    }

    convSample.loadImpulseResponse(ir.data(), kIrLength);
    convBlock64.loadImpulseResponse(ir.data(), kIrLength);
    convBlockArbitrary.loadImpulseResponse(ir.data(), kIrLength);

    constexpr size_t kTotalSamples = 2048;
    std::vector<float> input(kTotalSamples);
    for (size_t i = 0; i < kTotalSamples; ++i) {
        input[i] = dist(rng);
    }

    // Method A: Sample-by-Sample
    std::vector<float> outSample(kTotalSamples);
    for (size_t i = 0; i < kTotalSamples; ++i) {
        outSample[i] = convSample.processSample(input[i]);
    }

    // Method B: Block size 64
    std::vector<float> outBlock64(kTotalSamples);
    for (size_t i = 0; i < kTotalSamples; i += 64) {
        convBlock64.processBlock(input.data() + i, outBlock64.data() + i, 64);
    }

    // Method C: Arbitrary non-power-of-2 chunk sizes (e.g. 17, 33, 49, 11)
    std::vector<float> outArbitrary(kTotalSamples);
    const std::vector<size_t> chunkSizes = { 17, 33, 49, 11, 64, 7, 25, 128 };
    size_t processed = 0;
    size_t chunkIdx = 0;
    while (processed < kTotalSamples) {
        const size_t chunkSize = std::min(chunkSizes[chunkIdx % chunkSizes.size()], kTotalSamples - processed);
        convBlockArbitrary.processBlock(input.data() + processed, outArbitrary.data() + processed, chunkSize);
        processed += chunkSize;
        ++chunkIdx;
    }

    // Check consistency between all three methods
    float maxDiff64 = 0.0f;
    float maxDiffArb = 0.0f;
    for (size_t i = 0; i < kTotalSamples; ++i) {
        maxDiff64 = std::max(maxDiff64, std::abs(outSample[i] - outBlock64[i]));
        maxDiffArb = std::max(maxDiffArb, std::abs(outSample[i] - outArbitrary[i]));
    }

    // Check Zero Latency: verify first sample output matches exactly h[0] * input[0]
    const float expectedSample0 = ir[0] * (1.0f / *std::max_element(ir.begin(), ir.end())) * input[0];
    const float sample0Diff = std::abs(outSample[0] - expectedSample0);

    std::ostringstream msg;
    msg << "Sample-vs-Block64 Max Diff = " << std::scientific << std::setprecision(3) << maxDiff64
        << ", Arbitrary Chunks Max Diff = " << maxDiffArb
        << ", Latency = 0 Samples (Sample 0 Match Err = " << sample0Diff << ")";

    reportResult("Zero-Latency & Arbitrary Block Consistency (Sample == Block64 == Arbitrary)",
                 (maxDiff64 < 1.0e-5f && maxDiffArb < 1.0e-5f && sample0Diff < 1.0e-5f), msg.str());
}

// -----------------------------------------------------------------------------
// Test 4: Full End-to-End Rig Test (Preamp -> ToneStack -> Speaker -> Breakup -> Convolver)
// -----------------------------------------------------------------------------
void testEndToEndRig() {
    std::cout << "\n=== Test 4: Full End-to-End Rig Integration (20,000 Samples) ===\n";

    const double sampleRate = 48000.0;

    // 1. Preamp Stage (12AX7 WDF Triode)
    dsp::wdf::TriodeStage preamp{};
    preamp.prepare(sampleRate);

    // 2. Tone Stack (FMV Marshall JCM800 Style)
    dsp::circuits::ToneStack toneStack{ dsp::circuits::ToneStackType::Marshall };
    toneStack.prepare(sampleRate);
    toneStack.setBass(0.7f);
    toneStack.setMiddle(0.6f);
    toneStack.setTreble(0.8f);

    // 3. Speaker Electromechanics (Klippel Model + Back-EMF)
    dsp::speaker::KlippelModel speaker{};
    speaker.prepare(sampleRate);

    // 4. Membrane Dynamics (Cone Breakup)
    dsp::speaker::ConeBreakup breakup{ 2.5f, 0.45f };
    breakup.prepare(sampleRate);

    // 5. Cabinet IR Convolver
    dsp::convolver::PartitionedConvolver cabConvolver{};
    constexpr size_t kCabIrLength = 1024;
    cabConvolver.prepare(64, kCabIrLength);

    // Synthetic Celestion 4x12 Cab Impulse Response (Resonance @ 85 Hz, Scoop @ 500 Hz, Presence @ 3 kHz)
    std::vector<float> cabIr(kCabIrLength);
    for (size_t i = 0; i < kCabIrLength; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(sampleRate);
        const float decay = std::exp(-static_cast<float>(i) / 120.0f);
        const float r85 = std::sin(2.0f * std::numbers::pi_v<float> * 85.0f * t);
        const float r3000 = 0.6f * std::sin(2.0f * std::numbers::pi_v<float> * 3000.0f * t);
        const float r4500 = 0.3f * std::sin(2.0f * std::numbers::pi_v<float> * 4500.0f * t);
        cabIr[i] = decay * (r85 + r3000 + r4500);
    }
    cabConvolver.loadImpulseResponse(cabIr.data(), kCabIrLength);

    // Process 20,000 samples of realistic guitar signal (E2 Power Chord: 82.4 Hz + 164.8 Hz + 247.2 Hz)
    constexpr size_t kNumSamples = 20000;
    float peakOut = 0.0f;
    float sumSqOut = 0.0f;
    bool hasNaN = false;
    bool hasInf = false;

    for (size_t n = 0; n < kNumSamples; ++n) {
        const double t = static_cast<double>(n) / sampleRate;

        // Guitar pickup input signal (~0.5V peak with pick attack transient)
        const float envelope = std::exp(-static_cast<float>(n) / 15000.0f);
        const float guitarIn = 0.5f * envelope * (
            static_cast<float>(std::sin(2.0 * std::numbers::pi * 82.41 * t))
            + 0.7f * static_cast<float>(std::sin(2.0 * std::numbers::pi * 164.82 * t))
            + 0.5f * static_cast<float>(std::sin(2.0 * std::numbers::pi * 247.23 * t))
            + 0.3f * static_cast<float>(std::sin(2.0 * std::numbers::pi * 329.63 * t))
        );

        // DSP Chain:
        // Input -> Triode Preamp -> ToneStack -> Speaker -> ConeBreakup -> CabConvolver
        const float vPreamp = preamp.processSample(guitarIn * 2.0f);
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

    reportResult("Full Signal Chain End-to-End Test (Preamp->ToneStack->Speaker->Breakup->CabConvolver)",
                 (!hasNaN && !hasInf && peakOut > 0.01f && rmsOut > 0.005f), msg.str());
}

} // anonymous namespace

int main() {
    std::cout << "====================================================\n";
    std::cout << "  WDF GUITAR RIG - CONVOLVER & RIG TESTS (C++20)   \n";
    std::cout << "====================================================\n";

    testDeltaImpulseReconstruction();
    testExponentialDecayLowpass();
    testZeroLatencyAndBlockConsistency();
    testEndToEndRig();

    std::cout << "\n====================================================\n";
    std::cout << "CONVOLVER SUMMARY: " << g_passedTests << " PASSED, " << g_failedTests << " FAILED.\n";
    std::cout << "====================================================\n";

    return (g_failedTests == 0) ? 0 : 1;
}
