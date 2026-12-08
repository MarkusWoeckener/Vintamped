#include "dsp/circuits/RigEnums.h"
#include "dsp/circuits/RigManager.h"
#include "plugin/PluginProcessor.h"
#include "../.scratch/CandidateBlackfaceSignalPath.h"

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
    { dsp::circuits::RigPreset::Bluesbreaker62, "Bluesbreaker '62" },
    { dsp::circuits::RigPreset::Tweed59,        "Tweed '59 Bassman" },
    { dsp::circuits::RigPreset::Blackface65,    "Blackface '65 Deluxe" },
    { dsp::circuits::RigPreset::JCM800HighGain, "JCM800 High Gain" },
    { dsp::circuits::RigPreset::AC30Chime,      "AC30 '63 Class-A" }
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
        auto processor = std::make_unique<WDFGuitarRigAudioProcessor>();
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
        auto processor = std::make_unique<WDFGuitarRigAudioProcessor>();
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

    auto processor = std::make_unique<WDFGuitarRigAudioProcessor>();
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
    setChoice("rig_preset", static_cast<float>(dsp::circuits::RigPreset::JCM800HighGain));
    buffer.clear();
    processor->processBlock(buffer, midi);
    setChoice("jcm800_model", 1.0f); // 2203
    setChoice("pedal_type", static_cast<float>(dsp::circuits::PedalType::FuzzFace));
    setChoice("cab_type", static_cast<float>(dsp::circuits::CabType::Vintage30_4x12));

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

    if (apvts.getRawParameterValue("pedal_type")->load() != static_cast<float>(dsp::circuits::PedalType::FuzzFace) ||
        apvts.getRawParameterValue("jcm800_model")->load() != 1.0f ||
        apvts.getRawParameterValue("cab_type")->load() != static_cast<float>(dsp::circuits::CabType::Vintage30_4x12)) {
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

// =============================================================================
// Benchmark 4: Blackface '65 Full Signal Path Comparison (Baseline vs efa1a51)
// =============================================================================
void benchmarkBlackfaceComparison() {
    std::cout << "\n================================================================================\n";
    std::cout << "BENCHMARK 4: Blackface '65 Full Signal Path - Baseline vs efa1a51 Candidate\n";
    std::cout << "             (@ 48kHz Host, 128 Host Samples, 4x Oversampling / 192kHz Core)\n";
    std::cout << "================================================================================\n";

    constexpr double sampleRate = 48000.0;
    constexpr int blockSize = 128;
    constexpr int totalSamples = 480000; // 10.0 seconds of audio
    constexpr int numBlocks = totalSamples / blockSize; // 3750 blocks
    constexpr double audioDurationMs = 10000.0;
    constexpr double blockBudgetUs = (static_cast<double>(blockSize) / sampleRate) * 1e6; // 2666.67 us

    // 1. Setup Baseline PluginProcessor
    auto baselineProcessor = std::make_unique<WDFGuitarRigAudioProcessor>();
    baselineProcessor->setPlayConfigDetails(1, 2, sampleRate, blockSize);
    baselineProcessor->prepareToPlay(sampleRate, blockSize);
    baselineProcessor->applySmartPresetDefaults(dsp::circuits::RigPreset::Blackface65);
    if (auto* osParam = baselineProcessor->getAPVTS().getParameter("oversampling_enabled")) {
        osParam->setValueNotifyingHost(1.0f);
    }

    // 2. Setup Candidate Blackface Signal Path
    dsp::circuits::candidate::CandidateBlackfaceSignalPath candidatePath;
    candidatePath.prepare(sampleRate, blockSize);
    candidatePath.setGain(0.50f);
    candidatePath.setBass(0.50f);
    candidatePath.setMiddle(0.50f);
    candidatePath.setTreble(0.50f);
    candidatePath.setReverbMix(0.25f);

    juce::AudioBuffer<float> bufferBase(2, blockSize);
    juce::AudioBuffer<float> bufferCand(2, blockSize);
    juce::MidiBuffer midi;

    // Warmup (100 blocks)
    for (int b = 0; b < 100; ++b) {
        for (int i = 0; i < blockSize; ++i) {
            const float s = 0.2f * std::sin(2.0f * 3.14159265f * 440.0f * (b * blockSize + i) / 48000.0f);
            bufferBase.setSample(0, i, s); bufferBase.setSample(1, i, 0.0f);
            bufferCand.setSample(0, i, s); bufferCand.setSample(1, i, 0.0f);
        }
        baselineProcessor->processBlock(bufferBase, midi);
        candidatePath.processBlockStereo(bufferCand.getReadPointer(0),
                                         bufferCand.getWritePointer(0),
                                         bufferCand.getWritePointer(1),
                                         blockSize);
    }

    // Measurement arrays
    std::vector<double> baseBlockTimesUs(numBlocks);
    std::vector<double> candBlockTimesUs(numBlocks);
    int baseOverruns = 0;
    int candOverruns = 0;

    double maxDiffL = 0.0;
    double sumSqDiffL = 0.0;
    double sumSqRefL = 0.0;
    double maxDiffR = 0.0;
    double sumSqDiffR = 0.0;
    double sumSqRefR = 0.0;
    int totalComparedSamples = 0;

    // Measure Baseline
    auto startBase = std::chrono::high_resolution_clock::now();
    for (int b = 0; b < numBlocks; ++b) {
        for (int i = 0; i < blockSize; ++i) {
            const float s = 0.2f * std::sin(2.0f * 3.14159265f * 440.0f * (b * blockSize + i) / 48000.0f);
            bufferBase.setSample(0, i, s);
            bufferBase.setSample(1, i, 0.0f);
        }
        auto b0 = std::chrono::high_resolution_clock::now();
        baselineProcessor->processBlock(bufferBase, midi);
        auto b1 = std::chrono::high_resolution_clock::now();
        const double tUs = std::chrono::duration<double, std::micro>(b1 - b0).count();
        baseBlockTimesUs[b] = tUs;
        if (tUs > blockBudgetUs) ++baseOverruns;
    }
    auto endBase = std::chrono::high_resolution_clock::now();

    // Measure Candidate
    auto startCand = std::chrono::high_resolution_clock::now();
    for (int b = 0; b < numBlocks; ++b) {
        for (int i = 0; i < blockSize; ++i) {
            const float s = 0.2f * std::sin(2.0f * 3.14159265f * 440.0f * (b * blockSize + i) / 48000.0f);
            bufferCand.setSample(0, i, s);
            bufferCand.setSample(1, i, 0.0f);
        }
        auto b0 = std::chrono::high_resolution_clock::now();
        candidatePath.processBlockStereo(bufferCand.getReadPointer(0),
                                         bufferCand.getWritePointer(0),
                                         bufferCand.getWritePointer(1),
                                         blockSize);
        auto b1 = std::chrono::high_resolution_clock::now();
        const double tUs = std::chrono::duration<double, std::micro>(b1 - b0).count();
        candBlockTimesUs[b] = tUs;
        if (tUs > blockBudgetUs) ++candOverruns;
    }
    auto endCand = std::chrono::high_resolution_clock::now();

    // Waveform comparison on last 20 blocks
    for (int b = 0; b < 20; ++b) {
        for (int i = 0; i < blockSize; ++i) {
            const float s = 0.2f * std::sin(2.0f * 3.14159265f * 440.0f * i / 48000.0f);
            bufferBase.setSample(0, i, s); bufferBase.setSample(1, i, 0.0f);
            bufferCand.setSample(0, i, s); bufferCand.setSample(1, i, 0.0f);
        }
        baselineProcessor->processBlock(bufferBase, midi);
        candidatePath.processBlockStereo(bufferCand.getReadPointer(0),
                                         bufferCand.getWritePointer(0),
                                         bufferCand.getWritePointer(1),
                                         blockSize);
        for (int i = 0; i < blockSize; ++i) {
            const double yB_L = bufferBase.getSample(0, i);
            const double yC_L = bufferCand.getSample(0, i);
            const double dL = std::abs(yC_L - yB_L);
            maxDiffL = std::max(maxDiffL, dL);
            sumSqDiffL += dL * dL;
            sumSqRefL += yB_L * yB_L;

            const double yB_R = bufferBase.getSample(1, i);
            const double yC_R = bufferCand.getSample(1, i);
            const double dR = std::abs(yC_R - yB_R);
            maxDiffR = std::max(maxDiffR, dR);
            sumSqDiffR += dR * dR;
            sumSqRefR += yB_R * yB_R;
            ++totalComparedSamples;
        }
    }

    const double rmsDiffL = std::sqrt(sumSqDiffL / totalComparedSamples);
    const double rmsRefL = std::sqrt(sumSqRefL / totalComparedSamples);
    const double relRmsL = (rmsRefL > 1e-12) ? (rmsDiffL / rmsRefL) * 100.0 : 0.0;

    // Statistics
    const double totalBaseMs = std::chrono::duration<double, std::milli>(endBase - startBase).count();
    const double totalCandMs = std::chrono::duration<double, std::milli>(endCand - startCand).count();

    std::sort(baseBlockTimesUs.begin(), baseBlockTimesUs.end());
    std::sort(candBlockTimesUs.begin(), candBlockTimesUs.end());

    const double medianBaseUs = baseBlockTimesUs[numBlocks / 2];
    const double medianCandUs = candBlockTimesUs[numBlocks / 2];
    const double maxBaseUs = baseBlockTimesUs.back();
    const double maxCandUs = candBlockTimesUs.back();

    const double rtfBase = audioDurationMs / totalBaseMs;
    const double rtfCand = audioDurationMs / totalCandMs;
    const double cpuBase = (totalBaseMs / audioDurationMs) * 100.0;
    const double cpuCand = (totalCandMs / audioDurationMs) * 100.0;
    const double maxFactorBase = maxBaseUs / blockBudgetUs;
    const double maxFactorCand = maxCandUs / blockBudgetUs;

    std::cout << std::left << std::setw(24) << "Configuration"
              << std::right << std::setw(15) << "Compute (ms)"
              << std::setw(16) << "Median Block"
              << std::setw(16) << "Max Block"
              << std::setw(12) << "Overruns"
              << std::setw(14) << "Max Factor"
              << std::setw(12) << "RTF"
              << std::setw(12) << "CPU %" << "\n";
    std::cout << std::string(120, '-') << "\n";

    std::cout << std::left << std::setw(24) << "Baseline Blackface65"
              << std::right << std::fixed << std::setprecision(2)
              << std::setw(15) << totalBaseMs
              << std::setw(13) << medianBaseUs << " us"
              << std::setw(13) << maxBaseUs << " us"
              << std::setw(12) << baseOverruns
              << std::setw(13) << maxFactorBase << "x"
              << std::setw(11) << rtfBase << "x"
              << std::setw(11) << cpuBase << "%\n";

    std::cout << std::left << std::setw(24) << "Candidate (efa1a51)"
              << std::right << std::fixed << std::setprecision(2)
              << std::setw(15) << totalCandMs
              << std::setw(13) << medianCandUs << " us"
              << std::setw(13) << maxCandUs << " us"
              << std::setw(12) << candOverruns
              << std::setw(13) << maxFactorCand << "x"
              << std::setw(11) << rtfCand << "x"
              << std::setw(11) << cpuCand << "%\n";

    std::cout << "\nCandidate Kernel Iteration Statistics:\n";
    std::cout << "  - Normal Signal Avg Outer Iterations / Sample: " << std::fixed << std::setprecision(2) << candidatePath.getAvgCoupledIterations() << "\n";
    std::cout << "  - Normal Signal Max Outer Iterations / Sample: " << candidatePath.getMaxCoupledIterations() << " (Limit: 60)\n";

    std::cout << "\nWaveform Comparison vs Baseline (Left Channel):\n";
    std::cout << "  - Max Abs Difference:      " << std::scientific << std::setprecision(4) << maxDiffL << " V\n";
    std::cout << "  - RMS Difference:          " << rmsDiffL << " V\n";
    std::cout << "  - Relative RMS Difference: " << std::fixed << std::setprecision(3) << relRmsL << " %\n";

    // Dynamic Overdrive / Recovery Test (20 blocks overdrive + 50 blocks recovery)
    std::cout << "\nDynamic Overdrive & Recovery Stress Test:\n";
    candidatePath.reset();
    candidatePath.resetStats();
    bool allDynamicFinite = true;
    double maxDynBlockUs = 0.0;
    int dynOverruns = 0;

    for (int b = 0; b < 20; ++b) {
        const float driveAmp = (b % 2 == 0) ? 1.5f : -1.5f; // Heavy overdrive
        for (int i = 0; i < blockSize; ++i) {
            bufferCand.setSample(0, i, driveAmp * std::sin(2.0f * 3.14159265f * 220.0f * i / 48000.0f));
            bufferCand.setSample(1, i, 0.0f);
        }
        auto t0 = std::chrono::high_resolution_clock::now();
        candidatePath.processBlockStereo(bufferCand.getReadPointer(0),
                                         bufferCand.getWritePointer(0),
                                         bufferCand.getWritePointer(1),
                                         blockSize);
        auto t1 = std::chrono::high_resolution_clock::now();
        const double dUs = std::chrono::duration<double, std::micro>(t1 - t0).count();
        maxDynBlockUs = std::max(maxDynBlockUs, dUs);
        if (dUs > blockBudgetUs) ++dynOverruns;
        for (int i = 0; i < blockSize; ++i) {
            if (!std::isfinite(bufferCand.getSample(0, i)) || !std::isfinite(bufferCand.getSample(1, i))) {
                allDynamicFinite = false;
            }
        }
    }
    for (int b = 0; b < 50; ++b) {
        for (int i = 0; i < blockSize; ++i) {
            bufferCand.setSample(0, i, 0.0f);
            bufferCand.setSample(1, i, 0.0f);
        }
        auto t0 = std::chrono::high_resolution_clock::now();
        candidatePath.processBlockStereo(bufferCand.getReadPointer(0),
                                         bufferCand.getWritePointer(0),
                                         bufferCand.getWritePointer(1),
                                         blockSize);
        auto t1 = std::chrono::high_resolution_clock::now();
        const double dUs = std::chrono::duration<double, std::micro>(t1 - t0).count();
        maxDynBlockUs = std::max(maxDynBlockUs, dUs);
        if (dUs > blockBudgetUs) ++dynOverruns;
        for (int i = 0; i < blockSize; ++i) {
            if (!std::isfinite(bufferCand.getSample(0, i)) || !std::isfinite(bufferCand.getSample(1, i))) {
                allDynamicFinite = false;
            }
        }
    }

    std::cout << "  - All samples finite (no NaN/Inf): " << (allDynamicFinite ? "YES" : "NO") << "\n";
    std::cout << "  - Max Overdrive Block Time:       " << std::fixed << std::setprecision(2) << maxDynBlockUs << " us (Budget: 2666.7 us)\n";
    std::cout << "  - Overdrive Overruns:             " << dynOverruns << " / 70 blocks\n";
    std::cout << "  - Overdrive Avg Outer Iterations: " << std::fixed << std::setprecision(2) << candidatePath.getAvgCoupledIterations() << "\n";
    std::cout << "  - Overdrive Max Outer Iterations: " << candidatePath.getMaxCoupledIterations() << " (Limit: 60)\n";

    // Reset Reproducibility Check
    candidatePath.reset();
    for (int i = 0; i < blockSize; ++i) {
        bufferCand.setSample(0, i, 0.2f * std::sin(2.0f * 3.14159265f * 440.0f * i / 48000.0f));
        bufferCand.setSample(1, i, 0.0f);
    }
    candidatePath.processBlockStereo(bufferCand.getReadPointer(0),
                                     bufferCand.getWritePointer(0),
                                     bufferCand.getWritePointer(1),
                                     blockSize);
    std::vector<float> postResetRun1(blockSize);
    for (int i = 0; i < blockSize; ++i) postResetRun1[i] = bufferCand.getSample(0, i);

    candidatePath.reset();
    for (int i = 0; i < blockSize; ++i) {
        bufferCand.setSample(0, i, 0.2f * std::sin(2.0f * 3.14159265f * 440.0f * i / 48000.0f));
        bufferCand.setSample(1, i, 0.0f);
    }
    candidatePath.processBlockStereo(bufferCand.getReadPointer(0),
                                     bufferCand.getWritePointer(0),
                                     bufferCand.getWritePointer(1),
                                     blockSize);
    double resetDiff = 0.0;
    for (int i = 0; i < blockSize; ++i) {
        resetDiff = std::max(resetDiff, static_cast<double>(std::abs(bufferCand.getSample(0, i) - postResetRun1[i])));
    }
    std::cout << "  - Reset Reproducibility Max Diff: " << std::scientific << resetDiff << " V\n";

    const bool passReset = (resetDiff == 0.0);
    const bool passFinite = allDynamicFinite;
    reportResult("Candidate Full Path Reset Reproducibility", passReset, "Deterministic state recovery");
    reportResult("Candidate Full Path Dynamic Stability", passFinite, "Zero NaN/Inf across overdrive burst");
}

// =============================================================================
// Benchmark 5: Codex #2261 Continuous Overdrive & Recovery Test
// =============================================================================
void benchmarkCodexSequence() {
    std::cout << "\n================================================================================\n";
    std::cout << "BENCHMARK 5: Continuous Overdrive & Recovery Sequence (Codex #2261 Check)\n";
    std::cout << "             (100 Blk Normal 0.2V -> 20 Blk Overdrive 1.5V -> 100 Blk Recovery 0.2V)\n";
    std::cout << "================================================================================\n";

    constexpr double sampleRate = 48000.0;
    constexpr int blockSize = 128;
    constexpr double blockBudgetUs = (static_cast<double>(blockSize) / sampleRate) * 1e6; // 2666.67 us

    for (float mix : { 0.25f, 0.0f }) {
        dsp::circuits::candidate::CandidateBlackfaceSignalPath candidate;
        candidate.prepare(sampleRate, blockSize);
        candidate.setGain(0.50f);
        candidate.setBass(0.50f);
        candidate.setMiddle(0.50f);
        candidate.setTreble(0.50f);
        candidate.setReverbMix(mix);

        juce::AudioBuffer<float> buffer(2, blockSize);
        int totalFailed = 0;
        bool allFinite = true;

        std::cout << "\n--- Reverb-Mix: " << mix << " ---\n";
        std::cout << std::left << std::setw(16) << "Phase"
                  << std::right << std::setw(16) << "Blocks"
                  << std::setw(18) << "Compute (ms)"
                  << std::setw(18) << "Avg Block (us)"
                  << std::setw(18) << "Max Block (us)"
                  << std::setw(22) << "Failed Samples"
                  << std::setw(20) << "Max KCL Error (A)" << "\n";
        std::cout << std::string(128, '-') << "\n";

        struct PhaseDef {
            const char* name;
            int numBlocks;
            float amplitude;
            int startBlock;
        };

        PhaseDef phases[] = {
            { "Normalpegel", 100, 0.2f, 0 },
            { "Uebersteuerung", 20, 1.5f, 100 },
            { "Rueckkehr 0.2", 100, 0.2f, 120 }
        };

        for (const auto& ph : phases) {
            candidate.resetStats();
            double maxBlockTimeUs = 0.0;
            auto tStart = std::chrono::high_resolution_clock::now();

            for (int b = 0; b < ph.numBlocks; ++b) {
                const int globalBlock = ph.startBlock + b;
                for (int i = 0; i < blockSize; ++i) {
                    const double t = static_cast<double>(globalBlock * blockSize + i) / sampleRate;
                    const float s = ph.amplitude * static_cast<float>(std::sin(2.0 * std::numbers::pi * 440.0 * t));
                    buffer.setSample(0, i, s);
                    buffer.setSample(1, i, 0.0f);
                }
                auto b0 = std::chrono::high_resolution_clock::now();
                candidate.processBlockStereo(buffer.getReadPointer(0),
                                             buffer.getWritePointer(0),
                                             buffer.getWritePointer(1),
                                             blockSize);
                auto b1 = std::chrono::high_resolution_clock::now();
                const double dUs = std::chrono::duration<double, std::micro>(b1 - b0).count();
                maxBlockTimeUs = std::max(maxBlockTimeUs, dUs);

                for (int i = 0; i < blockSize; ++i) {
                    const float yL = buffer.getSample(0, i);
                    const float yR = buffer.getSample(1, i);
                    uint32_t uL, uR;
                    std::memcpy(&uL, &yL, sizeof(float));
                    std::memcpy(&uR, &yR, sizeof(float));
                    const uint32_t expL = (uL >> 23) & 0xFF;
                    const uint32_t expR = (uR >> 23) & 0xFF;
                    if (expL == 0xFF || expR == 0xFF) allFinite = false;
                }
            }
            auto tEnd = std::chrono::high_resolution_clock::now();
            const double totalMs = std::chrono::duration<double, std::milli>(tEnd - tStart).count();
            const double avgBlockUs = (totalMs / static_cast<double>(ph.numBlocks)) * 1000.0;
            const uint64_t failedSamples = candidate.getFailedSteps();
            totalFailed += static_cast<int>(failedSamples);

            const int totalPhaseSamples = ph.numBlocks * blockSize * 4;
            std::string failStr = std::to_string(failedSamples) + " / " + std::to_string(totalPhaseSamples);

            std::cout << std::left << std::setw(16) << ph.name
                      << std::right << std::fixed << std::setprecision(2)
                      << std::setw(16) << ph.numBlocks
                      << std::setw(18) << totalMs
                      << std::setw(18) << avgBlockUs
                      << std::setw(18) << maxBlockTimeUs
                      << std::setw(22) << failStr
                      << std::scientific << std::setprecision(3)
                      << std::setw(20) << candidate.getMaxElectricalKcl() << "\n";
        }

        const bool pass = (totalFailed == 0) && allFinite;
        reportResult(std::string("Codex #2261 Sequence (ReverbMix ") + std::to_string(mix) + ")", pass,
                     "0 failed samples across entire 220-block continuous transition");
    }
}

void benchmarkStageBreakdown() {
    std::cout << "\n================================================================================\n";
    std::cout << "BENCHMARK 6: Candidate Blackface '65 Stage Breakdown (128-sample Host Block)\n";
    std::cout << "================================================================================\n";

    constexpr double sampleRate = 48000.0;
    constexpr int blockSize = 128;
    constexpr double budgetUs = (static_cast<double>(blockSize) / sampleRate) * 1e6; // 2666.67 us

    dsp::circuits::candidate::CandidateBlackfaceSignalPath candidate;
    candidate.prepare(sampleRate, blockSize);
    candidate.setGain(0.5f);
    candidate.setBass(0.5f);
    candidate.setMiddle(0.5f);
    candidate.setTreble(0.5f);
    candidate.setReverbMix(0.25f);

    const auto prof = candidate.runStageProfile(1000);
    const double sumStagesUs = prof.upsampleUsPerBlock + prof.preampFrontUsPerBlock +
                               prof.springTankUsPerBlock + prof.coupledCoreUsPerBlock +
                               prof.downsampleUsPerBlock + prof.speakerBreakupUsPerBlock +
                               prof.cabConvolverUsPerBlock + prof.subsonicLimiterUsPerBlock;

    std::cout << std::left << std::setw(38) << "DSP Stage"
              << std::right << std::setw(16) << "Time / Block (us)"
              << std::setw(14) << "Share (%)"
              << std::setw(16) << "vs Budget (2667us)" << "\n";
    std::cout << std::string(84, '-') << "\n";

    auto printStage = [&](const char* name, double us) {
        const double share = (sumStagesUs > 0.0) ? (us / sumStagesUs) * 100.0 : 0.0;
        const double pctBudget = (us / budgetUs) * 100.0;
        std::cout << std::left << std::setw(38) << name
                  << std::right << std::fixed << std::setprecision(2)
                  << std::setw(13) << us << " us"
                  << std::setw(13) << share << " %"
                  << std::setw(15) << pctBudget << " %\n";
    };

    printStage("1. Oversampler 4x Upsample", prof.upsampleUsPerBlock);
    printStage("2. Preamp Frontend (V1a+Tone)", prof.preampFrontUsPerBlock);
    printStage("3. Spring Tank Convolver (48k)", prof.springTankUsPerBlock);
    printStage("4. Coupled Core (V1b+PI+6V6)", prof.coupledCoreUsPerBlock);
    printStage("5. Oversampler 4x Downsample", prof.downsampleUsPerBlock);
    printStage("6. Speaker & Cone Breakup", prof.speakerBreakupUsPerBlock);
    printStage("7. Stereo Cab Convolver (L/R)", prof.cabConvolverUsPerBlock);
    printStage("8. Subsonic & Safety Limiter", prof.subsonicLimiterUsPerBlock);
    std::cout << std::string(84, '-') << "\n";
    printStage("SUM OF ISOLATED STAGES", sumStagesUs);
    printStage("FULL PIPELINE (processBlockStereo)", prof.totalMeasuredBlockUs);

    reportResult("Signal Path Stage Breakdown Profile", true,
                 "Profiled 1000 blocks with microsecond breakdown per stage");
}

} // namespace

int main(int argc, char* argv[]) {
    std::cout << std::unitbuf;
    std::cerr << std::unitbuf;

    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    juce::MessageManager::getInstance()->setCurrentThreadAsMessageThread();

    std::cout << "================================================================================\n";
    std::cout << "  WDF GUITAR RIG - CPU LOAD & THROUGHPUT BENCHMARK SUITE (PHASE 4)\n";
    std::cout << "================================================================================\n";

    const bool blackfaceOnly = (argc > 1 && (std::string(argv[1]) == "--blackface" || std::string(argv[1]) == "-b"));
    const bool profileOnly = (argc > 1 && (std::string(argv[1]) == "--profile" || std::string(argv[1]) == "-p"));

    try {
        if (profileOnly) {
            benchmarkStageBreakdown();
            return 0;
        }
        if (!blackfaceOnly) {
            benchmarkFactoryRigs1x();
            benchmarkFactoryRigs4xOversampling();
            benchmarkWorstCaseModularChain();
        }
        benchmarkBlackfaceComparison();
        benchmarkCodexSequence();
        benchmarkStageBreakdown();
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
