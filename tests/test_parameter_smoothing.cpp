#include "dsp/utils/SmoothedValue.h"
#include "dsp/circuits/RigManager.h"

#include <iostream>
#include <iomanip>
#include <sstream>
#include <vector>
#include <cmath>
#include <cassert>
#include <numbers>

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
// Test 1: SmoothedValue Mathematical Linearity & Bounds
// =============================================================================
void testSmoothedValueLinear() {
    std::cout << "\n--- Test 1: SmoothedValue Linear Transition & Skip ---\n";

    constexpr double sampleRate = 48000.0;
    constexpr double rampTimeSec = 0.020; // 20 ms = 960 samples
    const size_t expectedSteps = static_cast<size_t>(sampleRate * rampTimeSec);

    dsp::utils::SmoothedValue<float> smoother;
    smoother.reset(sampleRate, rampTimeSec);
    smoother.setCurrentAndTargetValue(0.0f);

    assert(!smoother.isSmoothing());
    assert(smoother.getCurrentValue() == 0.0f);

    // Set new target value
    smoother.setTargetValue(1.0f);
    assert(smoother.isSmoothing());
    assert(smoother.getTargetValue() == 1.0f);

    // Step sample-by-sample and verify strictly monotonic increase
    float prev = 0.0f;
    bool strictlyIncreasing = true;
    for (size_t i = 0; i < expectedSteps; ++i) {
        const float val = smoother.getNextValue();
        if (val < prev || val > 1.0f) {
            strictlyIncreasing = false;
        }
        prev = val;
    }

    const bool reachedTarget = std::abs(smoother.getCurrentValue() - 1.0f) < 1.0e-5f;
    const bool finishedSmoothing = !smoother.isSmoothing();

    reportResult("SmoothedValue Monotonic Sample-by-Sample Convergence",
                 strictlyIncreasing && reachedTarget && finishedSmoothing,
                 "960 samples to reach 1.00000");

    // Test O(1) skip() functionality
    smoother.setCurrentAndTargetValue(0.0f);
    smoother.setTargetValue(1.0f);
    smoother.skip(480); // Skip half the ramp (10 ms)
    const float halfVal = smoother.getCurrentValue();
    const bool halfPassed = std::abs(halfVal - 0.5f) < 1.0e-3f;

    smoother.skip(480); // Skip remaining half
    const float finalVal = smoother.getCurrentValue();
    const bool finalPassed = std::abs(finalVal - 1.0f) < 1.0e-5f && !smoother.isSmoothing();

    reportResult("SmoothedValue O(1) Sub-Sampled Block Skip",
                 halfPassed && finalPassed,
                 "Midpoint = " + std::to_string(halfVal) + ", Final = " + std::to_string(finalVal));
}

// =============================================================================
// Test 2: Sub-Sampled 16-Sample Interval Update Verification
// =============================================================================
void testSubsampled16SampleInterval() {
    std::cout << "\n--- Test 2: Sub-Sampled 16-Sample Interval Updates ---\n";

    constexpr double sampleRate = 48000.0;
    dsp::circuits::RigManager rig;
    rig.prepare(sampleRate, 64);
    rig.setRigPreset(dsp::circuits::RigPreset::Bluesbreaker62);

    // Initial parameters
    rig.setGain(0.2f);
    rig.setTreble(0.2f);

    // Verify sub-sampling interval constant is 16
    static_assert(dsp::circuits::RigManager::kSubsampleInterval == 16,
                  "RigManager sub-sampling interval must be exactly 16 samples");

    // Set target parameter ramp
    rig.setTargetGain(0.9f);
    rig.setTargetTreble(0.9f);

    // Process a buffer of 64 samples (4 sub-blocks of 16)
    std::vector<float> buffer(64, 0.05f);
    rig.processBlock(buffer.data(), buffer.size());

    // Parameters should have moved towards target
    const float currentGain = rig.getSmoothedGain();
    const float currentTreble = rig.getSmoothedTreble();

    const bool gainMoved = (currentGain > 0.2f && currentGain <= 0.9f);
    const bool trebleMoved = (currentTreble > 0.2f && currentTreble <= 0.9f);

    reportResult("RigManager 16-Sample Sub-Sampled Smoothing Progression",
                 gainMoved && trebleMoved,
                 "Gain: 0.20 -> " + std::to_string(currentGain) + ", Treble: 0.20 -> " + std::to_string(currentTreble));
}

// =============================================================================
// Test 3: Rapid Automation & Zipper Noise Elimination
// =============================================================================
void testZipperNoiseElimination() {
    std::cout << "\n--- Test 3: Rapid Modulation & Zipper Noise Elimination ---\n";

    constexpr double sampleRate = 48000.0;
    constexpr size_t totalSamples = 4800; // 100 ms

    // Test signal: 440 Hz test tone
    std::vector<float> input(totalSamples);
    for (size_t i = 0; i < totalSamples; ++i) {
        const double t = static_cast<double>(i) / sampleRate;
        input[i] = 0.15f * static_cast<float>(std::sin(2.0 * std::numbers::pi * 440.0 * t));
    }

    // 1. Process with Smoothed Automation
    dsp::circuits::RigManager rigSmoothed;
    rigSmoothed.prepare(sampleRate, 64);
    rigSmoothed.setRigPreset(dsp::circuits::RigPreset::JCM800HighGain);
    rigSmoothed.setCabBypass(true);

    std::vector<float> outputSmoothed = input;
    constexpr size_t blockSize = 32;

    for (size_t i = 0; i < totalSamples; i += blockSize) {
        const size_t currentBlock = std::min(blockSize, totalSamples - i);
        // Rapid violent automation every block (e.g. MIDI CC sweep)
        const float targetGain = (i % 64 == 0) ? 0.95f : 0.10f;
        const float targetTreble = (i % 64 == 0) ? 0.90f : 0.15f;
        rigSmoothed.setTargetGain(targetGain);
        rigSmoothed.setTargetTreble(targetTreble);

        rigSmoothed.processBlock(outputSmoothed.data() + i, currentBlock);
    }

    // Verify output smoothness: Compute sample-to-sample derivative
    float maxDerivative = 0.0f;
    bool hasNaNOrInf = false;

    for (size_t i = 1; i < totalSamples; ++i) {
        const float sample = outputSmoothed[i];
        if (std::isnan(sample) || std::isinf(sample)) {
            hasNaNOrInf = true;
        }
        const float deriv = std::abs(outputSmoothed[i] - outputSmoothed[i - 1]);
        if (deriv > maxDerivative) {
            maxDerivative = deriv;
        }
    }

    // Bounded max derivative confirms no zipper noise clicks / discontinuous steps
    const bool smoothnessPassed = (!hasNaNOrInf && maxDerivative < 0.50f);

    std::ostringstream msg;
    msg << "Max First Difference = " << std::fixed << std::setprecision(4) << maxDerivative
        << " (No Discontinuous Clicks, No NaN/Inf)";
    reportResult("Continuous Modulation Zipper-Free Stability", smoothnessPassed, msg.str());
}

// =============================================================================
// Test 4: Regression Across All 5 Factory Presets with Dynamic Automation
// =============================================================================
void testAllPresetsDynamicAutomation() {
    std::cout << "\n--- Test 4: Dynamic Automation Across All 5 Rigs ---\n";

    constexpr double sampleRate = 48000.0;
    dsp::circuits::RigManager rig;
    rig.prepare(sampleRate, 64);

    const std::array<dsp::circuits::RigPreset, 5> presets = {
        dsp::circuits::RigPreset::Bluesbreaker62,
        dsp::circuits::RigPreset::Tweed59,
        dsp::circuits::RigPreset::Blackface65,
        dsp::circuits::RigPreset::JCM800HighGain,
        dsp::circuits::RigPreset::AC30Chime
    };

    bool allPassed = true;
    for (auto preset : presets) {
        rig.setRigPreset(preset);
        rig.reset();

        // Perform fast parameter modulation sweeps
        std::vector<float> block(64, 0.1f);
        for (int i = 0; i < 20; ++i) {
            const float modVal = static_cast<float>(i) / 20.0f;
            rig.setTargetGain(modVal);
            rig.setTargetBass(1.0f - modVal);
            rig.setTargetTreble(modVal);
            rig.setTargetPresence(1.0f - modVal);
            rig.processBlock(block.data(), block.size());

            for (float s : block) {
                if (std::isnan(s) || std::isinf(s)) {
                    allPassed = false;
                }
            }
        }
    }

    reportResult("Full Parameter Modulation Stability Across All 5 Rigs", allPassed,
                 "Clean sweep across all ToneStacks and TriodeStages");
}

// =============================================================================
// Test 5: Pedal Tone Smoothing Updates Input Coupling Progressively
// =============================================================================
void testPedalToneSmoothingInputCoupling() {
    std::cout << "\n--- Test 5: Pedal Tone Smoothing Updates Input Coupling ---\n";

    constexpr double sampleRate = 48000.0;
    dsp::circuits::RigManager rig;
    rig.prepare(sampleRate, 128);
    rig.setPedalType(dsp::circuits::PedalType::Bluesbreaker);
    rig.setPedalBypass(false);
    rig.setPedalTone(0.5f);
    rig.setPedalLevel(1.0f);

    const float initialB0 = rig.reviewCouplingB0();
    const bool initialPass = (std::abs(initialB0 - 0.201284f) < 1.0e-4f);

    // 1. Direct adjustment to Tone=0
    rig.setPedalTone(0.0f);
    const float direct0B0 = rig.reviewCouplingB0();
    rig.setPedalLevel(1.0f);
    const float refreshed0B0 = rig.reviewCouplingB0();
    const bool directPass = (std::abs(direct0B0 - 0.178659f) < 1.0e-4f) &&
                            (std::abs(direct0B0 - refreshed0B0) < 1.0e-7f);

    // 2. Automated smoothing to Tone=1
    rig.setPedalTone(0.5f);
    rig.setPedalLevel(1.0f);
    rig.setTargetPedalTone(1.0f);

    bool smoothMonotonic = true;
    float prevB0 = rig.reviewCouplingB0();
    for (int n = 0; n < 48000; n += 16) {
        rig.reviewAdvance(16);
        const float currB0 = rig.reviewCouplingB0();
        if (currB0 < prevB0 - 1.0e-6f) {
            smoothMonotonic = false;
        }
        prevB0 = currB0;
    }

    const float final1B0 = rig.reviewCouplingB0();
    rig.setPedalLevel(1.0f);
    const float refreshed1B0 = rig.reviewCouplingB0();
    const bool autoPass = smoothMonotonic &&
                          (std::abs(final1B0 - 0.238491f) < 1.0e-4f) &&
                          (std::abs(final1B0 - refreshed1B0) < 1.0e-7f);

    reportResult("Pedal Tone Input Coupling Direct & Smoothed Tracking",
                 (initialPass && directPass && autoPass),
                 "Tone updates couplingB0 immediately (direct) and progressively (smoothed)");
}

} // namespace

int main() {
    std::cout << "====================================================\n";
    std::cout << "  WDF GUITAR RIG - PARAMETER SMOOTHING & SUB-SAMPLING\n";
    std::cout << "====================================================\n";

    testSmoothedValueLinear();
    testSubsampled16SampleInterval();
    testZipperNoiseElimination();
    testAllPresetsDynamicAutomation();
    testPedalToneSmoothingInputCoupling();

    std::cout << "\n====================================================\n";
    std::cout << "  SMOOTHING SUMMARY: " << g_passedTests << " PASSED, "
              << g_failedTests << " FAILED.\n";
    std::cout << "====================================================\n";

    return (g_failedTests == 0) ? 0 : 1;
}
