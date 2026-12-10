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
#include <array>
#include <algorithm>
#include <numeric>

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

struct RigTestEntry {
    dsp::circuits::RigPreset preset;
    const char* name;
};

const std::array<RigTestEntry, 5> kFactoryRigs = {{
    { dsp::circuits::RigPreset::BritKT66_62, "Bluesbreaker '62" },
    { dsp::circuits::RigPreset::Tweed59,        "Tweed '59 Bassman" },
    { dsp::circuits::RigPreset::Blackface65,    "Blackface '65 Deluxe" },
    { dsp::circuits::RigPreset::BritLeadHighGain, "JCM800 High Gain" },
    { dsp::circuits::RigPreset::ClassA30Chime,      "AC30 '63 Class-A" }
}};

// =============================================================================
// Benchmark 1: Per-Rig Real-Time Throughput & CPU Load (1x Standard Mode)
// =============================================================================
void benchmarkFactoryRigs1x() {
    std::cout << "\n================================================================================\n";
    std::cout << "BENCHMARK 1: Factory Rigs Real-Time Throughput (1x Standard Mode @ 48kHz)\n";
    std::cout << "================================================================================\n";

    constexpr double sampleRate = 48000.0;
    constexpr int blockSize = 128;
    constexpr int totalSamples = 480000; // 10.0 seconds of audio
    constexpr int numBlocks = totalSamples / blockSize;
    constexpr double audioDurationMs = 10000.0;

    std::cout << std::left << std::setw(24) << "Rig Preset"
              << std::right << std::setw(15) << "Compute (ms)"
              << std::setw(15) << "Throughput"
              << std::setw(16) << "Realtime Factor"
              << std::setw(14) << "CPU Load"
              << std::setw(12) << "Status" << "\n";
    std::cout << std::string(96, '-') << "\n";

    bool allPassed = true;

    for (const auto& rig : kFactoryRigs) {
        auto processor = std::make_unique<VintampedAudioProcessor>();
        processor->setPlayConfigDetails(1, 2, sampleRate, blockSize);
        processor->prepareToPlay(sampleRate, blockSize);
        processor->applySmartPresetDefaults(rig.preset);

        // Disable oversampling for 1x test
        if (auto* osParam = processor->getAPVTS().getParameter("oversampling_enabled")) {
            osParam->setValueNotifyingHost(0.0f);
        }

        juce::AudioBuffer<float> buffer(2, blockSize);
        juce::MidiBuffer midi;

        // Warmup (200 blocks)
        for (int b = 0; b < 200; ++b) {
            for (int i = 0; i < blockSize; ++i) {
                buffer.setSample(0, i, 0.2f * std::sin(2.0f * 3.14159265f * 440.0f * i / 48000.0f));
                buffer.setSample(1, i, 0.0f);
            }
            processor->processBlock(buffer, midi);
        }

        // Measure
        auto start = std::chrono::high_resolution_clock::now();
        for (int b = 0; b < numBlocks; ++b) {
            for (int i = 0; i < blockSize; ++i) {
                buffer.setSample(0, i, 0.2f * std::sin(2.0f * 3.14159265f * 440.0f * i / 48000.0f));
                buffer.setSample(1, i, 0.0f);
            }
            processor->processBlock(buffer, midi);
        }
        auto end = std::chrono::high_resolution_clock::now();
        processor->releaseResources();

        const double computeTimeMs = std::chrono::duration<double, std::milli>(end - start).count();
        const double realtimeFactor = audioDurationMs / computeTimeMs;
        const double cpuLoadPct = (computeTimeMs / audioDurationMs) * 100.0;
        const double megaSamplesSec = (static_cast<double>(totalSamples) / (computeTimeMs * 1e-3)) / 1e6;

        const bool pass = (cpuLoadPct < 15.0); // Realtime factor > 6.67x
        if (!pass) allPassed = false;

        std::cout << std::left << std::setw(24) << rig.name
                  << std::right << std::fixed << std::setprecision(2)
                  << std::setw(15) << computeTimeMs
                  << std::setw(11) << megaSamplesSec << " MS/s"
                  << std::setw(15) << realtimeFactor << "x"
                  << std::setw(13) << cpuLoadPct << "%"
                  << std::setw(12) << (pass ? "PASS" : "FAIL") << "\n";
    }

    reportResult("1x Standard Mode CPU Load Across All 5 Rigs", allPassed,
                 "All factory presets operate well within real-time budget (< 15% single-core load)");
}

// =============================================================================
// Benchmark 2: Factory Rigs Under 4x Minimum-Phase Oversampling
// =============================================================================
void benchmarkFactoryRigs4xOversampling() {
    std::cout << "\n================================================================================\n";
    std::cout << "BENCHMARK 2: Factory Rigs with 4x Minimum-Phase Oversampling (@ 48kHz)\n";
    std::cout << "================================================================================\n";

    constexpr double sampleRate = 48000.0;
    constexpr int blockSize = 128;
    constexpr int totalSamples = 480000; // 10.0 seconds of audio
    constexpr int numBlocks = totalSamples / blockSize;
    constexpr double audioDurationMs = 10000.0;

    std::cout << std::left << std::setw(24) << "Rig Preset"
              << std::right << std::setw(15) << "Compute (ms)"
              << std::setw(15) << "Throughput"
              << std::setw(16) << "Realtime Factor"
              << std::setw(14) << "CPU Load"
              << std::setw(12) << "Status" << "\n";
    std::cout << std::string(96, '-') << "\n";

    bool allPassed = true;

    for (const auto& rig : kFactoryRigs) {
        auto processor = std::make_unique<VintampedAudioProcessor>();
        processor->setPlayConfigDetails(1, 2, sampleRate, blockSize);
        processor->prepareToPlay(sampleRate, blockSize);
        processor->applySmartPresetDefaults(rig.preset);

        // Enable 4x oversampling
        if (auto* osParam = processor->getAPVTS().getParameter("oversampling_enabled")) {
            osParam->setValueNotifyingHost(1.0f);
        }

        juce::AudioBuffer<float> buffer(2, blockSize);
        juce::MidiBuffer midi;

        // Warmup
        for (int b = 0; b < 200; ++b) {
            for (int i = 0; i < blockSize; ++i) {
                buffer.setSample(0, i, 0.2f * std::sin(2.0f * 3.14159265f * 440.0f * i / 48000.0f));
                buffer.setSample(1, i, 0.0f);
            }
            processor->processBlock(buffer, midi);
        }

        // Measure
        auto start = std::chrono::high_resolution_clock::now();
        for (int b = 0; b < numBlocks; ++b) {
            for (int i = 0; i < blockSize; ++i) {
                buffer.setSample(0, i, 0.2f * std::sin(2.0f * 3.14159265f * 440.0f * i / 48000.0f));
                buffer.setSample(1, i, 0.0f);
            }
            processor->processBlock(buffer, midi);
        }
        auto end = std::chrono::high_resolution_clock::now();
        processor->releaseResources();

        const double computeTimeMs = std::chrono::duration<double, std::milli>(end - start).count();
        const double realtimeFactor = audioDurationMs / computeTimeMs;
        const double cpuLoadPct = (computeTimeMs / audioDurationMs) * 100.0;
        const double megaSamplesSec = (static_cast<double>(totalSamples) / (computeTimeMs * 1e-3)) / 1e6;

        const bool pass = (cpuLoadPct < 25.0); // Realtime factor > 4.0x under 4x internal oversampling
        if (!pass) allPassed = false;

        std::cout << std::left << std::setw(24) << rig.name
                  << std::right << std::fixed << std::setprecision(2)
                  << std::setw(15) << computeTimeMs
                  << std::setw(11) << megaSamplesSec << " MS/s"
                  << std::setw(15) << realtimeFactor << "x"
                  << std::setw(13) << cpuLoadPct << "%"
                  << std::setw(12) << (pass ? "PASS" : "FAIL") << "\n";
    }

    reportResult("4x Oversampling CPU Load Across All 5 Rigs", allPassed,
                 "4x Oversampled engine guarantees real-time headroom across all presets");
}

// =============================================================================
// Benchmark 3: Worst-Case Full Modular Chain Load
// =============================================================================
void benchmarkWorstCaseModularChain() {
    std::cout << "\n================================================================================\n";
    std::cout << "BENCHMARK 3: Worst-Case Full Signal Chain (Fuzz + JCM800 2203 + 4x OS)\n";
    std::cout << "================================================================================\n";

    constexpr double sampleRate = 48000.0;
    constexpr int blockSize = 128;
    constexpr int totalSamples = 480000;
    constexpr int numBlocks = totalSamples / blockSize;
    constexpr double audioDurationMs = 10000.0;

    auto processor = std::make_unique<VintampedAudioProcessor>();
    processor->setPlayConfigDetails(1, 2, sampleRate, blockSize);
    processor->prepareToPlay(sampleRate, blockSize);

    auto& apvts = processor->getAPVTS();
    auto setChoice = [&apvts](const char* id, float val) {
        if (auto* param = apvts.getParameter(id)) {
            param->setValueNotifyingHost(param->convertTo0to1(val));
        }
    };

    // FuzzFace -> JCM800 2203 (4x EL34) -> V30 Cab + 4x OS (no free amp combinations since #39)
    juce::AudioBuffer<float> buffer(2, blockSize);
    juce::MidiBuffer midi;

    // Let the first block load the factory rig (it applies the preset's pedal/cab
    // defaults), then override pedal, cab and model so they stay active while timing.
    setChoice("rig_preset", static_cast<float>(dsp::circuits::RigPreset::BritLeadHighGain));
    buffer.clear();
    processor->processBlock(buffer, midi);
    setChoice("jcm800_model", 1.0f); // 2203
    setChoice("pedal_type", static_cast<float>(dsp::circuits::PedalType::RoundFuzzGe));
    setChoice("cab_type", static_cast<float>(dsp::circuits::CabType::Brit60W4x12));

    if (auto* osParam = apvts.getParameter("oversampling_enabled")) {
        osParam->setValueNotifyingHost(1.0f);
    }

    // Warmup
    for (int b = 0; b < 200; ++b) {
        for (int i = 0; i < blockSize; ++i) {
            buffer.setSample(0, i, 0.3f * std::sin(2.0f * 3.14159265f * 220.0f * i / 48000.0f));
            buffer.setSample(1, i, 0.0f);
        }
        processor->processBlock(buffer, midi);
    }

    if (apvts.getRawParameterValue("pedal_type")->load() != static_cast<float>(dsp::circuits::PedalType::RoundFuzzGe) ||
        apvts.getRawParameterValue("jcm800_model")->load() != 1.0f ||
        apvts.getRawParameterValue("cab_type")->load() != static_cast<float>(dsp::circuits::CabType::Brit60W4x12)) {
        reportResult("Worst-Case Full Modular Chain Load", false, "rig selection was reset before timing");
        return;
    }

    // Measure
    auto start = std::chrono::high_resolution_clock::now();
    for (int b = 0; b < numBlocks; ++b) {
        for (int i = 0; i < blockSize; ++i) {
            buffer.setSample(0, i, 0.3f * std::sin(2.0f * 3.14159265f * 220.0f * i / 48000.0f));
            buffer.setSample(1, i, 0.0f);
        }
        processor->processBlock(buffer, midi);
    }
    auto end = std::chrono::high_resolution_clock::now();
    processor->releaseResources();

    const double computeTimeMs = std::chrono::duration<double, std::milli>(end - start).count();
    const double realtimeFactor = audioDurationMs / computeTimeMs;
    const double cpuLoadPct = (computeTimeMs / audioDurationMs) * 100.0;
    const double perBlockUs = (computeTimeMs / static_cast<double>(numBlocks)) * 1000.0;

    std::cout << "Full Rig Configuration: FuzzFace -> JCM800 2203 -> V30 Cab -> 4x Oversampling\n";
    std::cout << "  - Total 10s Compute Time:    " << computeTimeMs << " ms\n";
    std::cout << "  - Per 128-Sample Block:      " << perBlockUs << " us (Budget: 2666.7 us @ 48kHz)\n";
    std::cout << "  - Real-Time Speedup Factor:  " << realtimeFactor << "x\n";
    std::cout << "  - Single-Core CPU Load:      " << cpuLoadPct << "%\n";

    const bool pass = (cpuLoadPct < 25.0);
    reportResult("Worst-Case Full Modular Chain Load", pass,
                 "Processes 128-sample block in " + std::to_string(static_cast<int>(perBlockUs)) + " us (< 2666 us budget)");
}

} // namespace

int main() {
    std::cout << std::unitbuf;
    std::cerr << std::unitbuf;

    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    juce::MessageManager::getInstance()->setCurrentThreadAsMessageThread();

    std::cout << "================================================================================\n";
    std::cout << "  VINTAMPED - CPU LOAD & THROUGHPUT BENCHMARK SUITE (PHASE 4)\n";
    std::cout << "================================================================================\n";

    try {
        benchmarkFactoryRigs1x();
        benchmarkFactoryRigs4xOversampling();
        benchmarkWorstCaseModularChain();
    } catch (const std::exception& e) {
        std::cerr << "Exception during throughput benchmarks: " << e.what() << std::endl;
        return 1;
    }

    std::cout << "\n================================================================================\n";
    std::cout << "  BENCHMARK SUMMARY: " << g_passedTests << " PASSED, "
              << g_failedTests << " FAILED.\n";
    std::cout << "================================================================================\n";

    return (g_failedTests == 0) ? 0 : 1;
}
