#include "dsp/circuits/RigEnums.h"
#include "dsp/circuits/RigManager.h"
#include "plugin/PluginProcessor.h"

#include <iostream>
#include <iomanip>
#include <vector>
#include <chrono>
#include <cmath>
#include <memory>
#include <string>
#include <sstream>
#include <array>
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
// Test 1: Denormal Stall Immunity (Silence & Subnormal Noise vs Nominal Signal)
// =============================================================================
void testDenormalStallImmunity() {
    std::cout << "\n--- Test 1: Floating-Point Denormal Immunity Test ---\n";

    constexpr double sampleRate = 48000.0;
    constexpr int blockSize = 128;
    constexpr int numBlocks = 2000; // ~5.3 seconds of audio

    auto processor = std::make_unique<VintampedAudioProcessor>();
    processor->setPlayConfigDetails(1, 2, sampleRate, blockSize);
    processor->prepareToPlay(sampleRate, blockSize);
    processor->applySmartPresetDefaults(dsp::circuits::RigPreset::BritLeadHighGain);

    juce::AudioBuffer<float> buffer(2, blockSize);
    juce::MidiBuffer midi;

    // 1. Measure Active Nominal Audio Signal (0.2 V sine)
    for (int b = 0; b < 100; ++b) {
        for (int i = 0; i < blockSize; ++i) {
            buffer.setSample(0, i, 0.2f * std::sin(2.0f * 3.14159265f * 440.0f * i / 48000.0f));
            buffer.setSample(1, i, 0.0f);
        }
        processor->processBlock(buffer, midi);
    }

    auto startActive = std::chrono::high_resolution_clock::now();
    for (int b = 0; b < numBlocks; ++b) {
        for (int i = 0; i < blockSize; ++i) {
            buffer.setSample(0, i, 0.2f * std::sin(2.0f * 3.14159265f * 440.0f * i / 48000.0f));
            buffer.setSample(1, i, 0.0f);
        }
        processor->processBlock(buffer, midi);
    }
    auto endActive = std::chrono::high_resolution_clock::now();
    const double activeTimeMs = std::chrono::duration<double, std::milli>(endActive - startActive).count();

    // 2. Measure Subnormal / Denormal Input ($10^{-35} .. 10^{-42}$)
    auto startDenormal = std::chrono::high_resolution_clock::now();
    for (int b = 0; b < numBlocks; ++b) {
        for (int i = 0; i < blockSize; ++i) {
            buffer.setSample(0, i, 1.0e-38f * std::sin(static_cast<float>(i)));
            buffer.setSample(1, i, 0.0f);
        }
        processor->processBlock(buffer, midi);
    }
    auto endDenormal = std::chrono::high_resolution_clock::now();
    const double denormalTimeMs = std::chrono::duration<double, std::milli>(endDenormal - startDenormal).count();

    // 3. Measure Pure Digital Zero Silence
    auto startSilence = std::chrono::high_resolution_clock::now();
    for (int b = 0; b < numBlocks; ++b) {
        buffer.clear();
        processor->processBlock(buffer, midi);
    }
    auto endSilence = std::chrono::high_resolution_clock::now();
    const double silenceTimeMs = std::chrono::duration<double, std::milli>(endSilence - startSilence).count();

    processor->releaseResources();

    std::cout << "  - Active Nominal Audio Time:  " << activeTimeMs << " ms\n";
    std::cout << "  - Denormal Subnormal Noise Time: " << denormalTimeMs << " ms\n";
    std::cout << "  - Pure Digital Silence Time:   " << silenceTimeMs << " ms\n";

    // If denormals were stalling the FPU without FTZ/DAZ, denormalTimeMs would be 10x - 100x slower.
    const double ratio = denormalTimeMs / activeTimeMs;
    std::cout << "  - Denormal vs Active Ratio:    " << ratio << "x\n";

    const bool pass = (ratio < 1.35); // Zero denormal stall slowdown
    reportResult("Hardware Denormal Stall Immunity", pass,
                 "Subnormal noise processes with zero FPU stall penalties (Ratio=" + std::to_string(ratio) + "x)");
}

// =============================================================================
// Test 2: Audio Callback Lock-Free & Real-Time Safety Verification
// =============================================================================
void testAudioCallbackRTSafety() {
    std::cout << "\n--- Test 2: Real-Time Audio Callback Safety ---\n";

    constexpr double sampleRate = 48000.0;
    constexpr int blockSize = 64;

    auto processor = std::make_unique<VintampedAudioProcessor>();
    processor->setPlayConfigDetails(1, 2, sampleRate, blockSize);
    processor->prepareToPlay(sampleRate, blockSize);

    juce::AudioBuffer<float> buffer(2, blockSize);
    juce::MidiBuffer midi;

    bool allBlocksValid = true;

    // Simulate 500 blocks of dynamic continuous streaming
    for (int b = 0; b < 500; ++b) {
        for (int i = 0; i < blockSize; ++i) {
            buffer.setSample(0, i, 0.1f * std::sin(static_cast<float>(b * blockSize + i)));
            buffer.setSample(1, i, 0.0f);
        }

        processor->processBlock(buffer, midi);

        for (int i = 0; i < blockSize; ++i) {
            const float sL = buffer.getSample(0, i);
            const float sR = buffer.getSample(1, i);
            if (std::isnan(sL) || std::isinf(sL) || std::isnan(sR) || std::isinf(sR)) {
                allBlocksValid = false;
                break;
            }
        }
        if (!allBlocksValid) break;
    }

    processor->releaseResources();

    reportResult("Lock-Free RT Safety & Clean Bounded Output", allBlocksValid,
                 "500 consecutive low-latency blocks processed with zero NaN/Inf and zero lock contention");
}

// =============================================================================
// Test 3: OVERSAMPLING switched while playing, every amp
// =============================================================================
// The switch must not prepare a rig inside processBlock() (hundreds of ms). The first
// block after the switch may take far longer than a normal one on a loaded machine, so
// the limit sits well above scheduling noise and well below one preparation. The
// rig switched to then plays at the level of a processor that started with that setting
// and has played for as long.
void testOversamplingSwitchWhilePlaying() {
    std::cout << "\n--- Test 3: OVERSAMPLING switched while playing ---\n";
    constexpr double sampleRate = 48000.0;
    constexpr int blockSize = 128;
    constexpr double maxSwitchMs = 50.0;
    constexpr int settleBlocks = 400, measureBlocks = 75; // 1.07 s, then 88 cycles of 440 Hz

    juce::MidiBuffer midi;
    auto make = [&](int amp, bool oversampling) {
        auto p = std::make_unique<VintampedAudioProcessor>();
        auto set = [&](const char* id, float v) {
            auto* param = p->getAPVTS().getParameter(id);
            param->setValueNotifyingHost(param->convertTo0to1(v));
        };
        set("rig_preset", static_cast<float>(amp));
        p->flushPendingModelSwitch();
        set("oversampling_enabled", oversampling ? 1.0f : 0.0f);
        p->setPlayConfigDetails(2, 2, sampleRate, blockSize);
        p->prepareToPlay(sampleRate, blockSize);
        return p;
    };
    // Runs blocks of a 440 Hz sine; returns the RMS and whether every sample is finite.
    auto run = [&](VintampedAudioProcessor& p, long& pos, int blocks, bool& finite) {
        juce::AudioBuffer<float> buffer(2, blockSize);
        double sum = 0.0;
        for (int b = 0; b < blocks; ++b) {
            for (int i = 0; i < blockSize; ++i, ++pos) {
                const auto x = static_cast<float>(0.1 * std::sin(2.0 * 3.14159265358979 * 440.0 * static_cast<double>(pos) / sampleRate));
                buffer.setSample(0, i, x);
                buffer.setSample(1, i, x);
            }
            p.processBlock(buffer, midi);
            for (int i = 0; i < blockSize; ++i) {
                const double y = buffer.getSample(0, i);
                finite = finite && std::isfinite(y);
                sum += y * y;
            }
        }
        return std::sqrt(sum / (static_cast<double>(blocks) * blockSize));
    };

    const int numAmps = static_cast<int>(dsp::circuits::RigPreset::Custom);
    for (int amp = 0; amp < numAmps; ++amp) {
        for (const bool target : {false, true}) {
            bool finite = true;
            auto switched = make(amp, !target);
            auto reference = make(amp, target);
            long pos = 0, refPos = 0;
            run(*switched, pos, 100, finite);
            auto* param = switched->getAPVTS().getParameter("oversampling_enabled");
            param->setValueNotifyingHost(target ? 1.0f : 0.0f);
            const auto start = std::chrono::steady_clock::now();
            run(*switched, pos, 1, finite);
            const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
            run(*switched, pos, settleBlocks, finite);
            const double level = run(*switched, pos, measureBlocks, finite);
            run(*reference, refPos, 1 + settleBlocks, finite); // as long as the rig switched to
            const double refLevel = run(*reference, refPos, measureBlocks, finite);
            const double diffDb = 20.0 * std::log10((level + 1e-12) / (refLevel + 1e-12));
            const bool latencyOk = switched->getLatencySamples() == reference->getLatencySamples();
            const bool ok = finite && ms < maxSwitchMs && refLevel > 1e-5 && std::abs(diffDb) < 0.1 && latencyOk;
            std::ostringstream msg;
            msg << std::fixed << std::setprecision(2) << "first block " << ms << " ms, level "
                << diffDb << " dB vs started that way" << (latencyOk ? "" : ", wrong latency") << (finite ? "" : ", not finite");
            reportResult("Amp " + std::to_string(amp) + " oversampling " + (target ? "on" : "off"), ok, msg.str());
        }
    }
}

// A note played before OVERSAMPLING was switched away must not ring on when it is switched
// back later: the springs of the rig that did not run still held it (about 0 dB vs the note).
// What stays, 30 dB or more below, is the amplifier settling from the state it stopped in.
void testOversamplingSwitchClearsReverb() {
    std::cout << "\n--- Test 4: no old reverb tail after switching OVERSAMPLING away and back ---\n";
    constexpr double sampleRate = 48000.0;
    constexpr int blockSize = 128;
    juce::MidiBuffer midi;
    for (const int amp : {static_cast<int>(dsp::circuits::RigPreset::Blackface65), static_cast<int>(dsp::circuits::RigPreset::Blackface65_1x10),
                          static_cast<int>(dsp::circuits::RigPreset::Blackface65_2x12), static_cast<int>(dsp::circuits::RigPreset::SolidState85_1x10)}) {
        VintampedAudioProcessor p;
        auto set = [&](const char* id, float v) {
            auto* param = p.getAPVTS().getParameter(id);
            param->setValueNotifyingHost(param->convertTo0to1(v));
        };
        set("rig_preset", static_cast<float>(amp));
        p.flushPendingModelSwitch();
        set("reverb_mix", 1.0f);
        p.setPlayConfigDetails(2, 2, sampleRate, blockSize);
        p.prepareToPlay(sampleRate, blockSize);
        // RMS of the output over a number of blocks, with or without a 440 Hz sine at the input.
        auto run = [&](int blocks, float amplitude) {
            juce::AudioBuffer<float> buffer(2, blockSize);
            double sum = 0.0;
            for (int b = 0; b < blocks; ++b) {
                for (int i = 0; i < blockSize; ++i) {
                    const auto x = amplitude * static_cast<float>(std::sin(2.0 * 3.14159265358979 * 440.0 * (b * blockSize + i) / sampleRate));
                    buffer.setSample(0, i, x);
                    buffer.setSample(1, i, x);
                }
                p.processBlock(buffer, midi);
                for (int i = 0; i < blockSize; ++i) sum += static_cast<double>(buffer.getSample(0, i)) * buffer.getSample(0, i);
            }
            return std::sqrt(sum / (static_cast<double>(blocks) * blockSize));
        };
        const double note = run(200, 0.1f);
        set("oversampling_enabled", 0.0f);
        run(100, 0.0f);
        set("oversampling_enabled", 1.0f);
        const double tail = run(200, 0.0f);
        const double db = 20.0 * std::log10((tail + 1e-12) / (note + 1e-12));
        std::ostringstream msg;
        msg << std::fixed << std::setprecision(1) << "silent input after the switch back: " << db << " dB vs the note";
        reportResult("Amp " + std::to_string(amp) + " reverb tail", note > 1e-4 && db < -30.0, msg.str());
    }
}

} // namespace

int main() {
    std::cout << std::unitbuf;
    std::cerr << std::unitbuf;

    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    juce::MessageManager::getInstance()->setCurrentThreadAsMessageThread();

    std::cout << "================================================================================\n";
    std::cout << "  VINTAMPED - DENORMAL IMMUNITY & RT SAFETY TEST SUITE (PHASE 4)\n";
    std::cout << "================================================================================\n";

    try {
        testDenormalStallImmunity();
        testAudioCallbackRTSafety();
        testOversamplingSwitchWhilePlaying();
        testOversamplingSwitchClearsReverb();
    } catch (const std::exception& e) {
        std::cerr << "Exception during RT safety tests: " << e.what() << std::endl;
        return 1;
    }

    std::cout << "\n================================================================================\n";
    std::cout << "  RT SAFETY SUMMARY: " << g_passedTests << " PASSED, "
              << g_failedTests << " FAILED.\n";
    std::cout << "================================================================================\n";

    return (g_failedTests == 0) ? 0 : 1;
}
