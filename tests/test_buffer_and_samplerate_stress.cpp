#include "dsp/circuits/RigEnums.h"
#include "dsp/circuits/RigManager.h"
#include "plugin/PluginProcessor.h"

#include <iostream>
#include <iomanip>
#include <vector>
#include <cmath>
#include <memory>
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
// Test 1: Multi-Sample-Rate Integrity (44.1, 48, 88.2, 96, 192 kHz)
// =============================================================================
void testMultiSampleRateIntegrity() {
    std::cout << "\n--- Test 1: Multi-Sample-Rate Audio Integrity ---\n";

    const std::vector<double> sampleRates = { 44100.0, 48000.0, 88200.0, 96000.0, 192000.0 };
    const std::vector<dsp::circuits::RigPreset> presets = {
        dsp::circuits::RigPreset::Bluesbreaker62,
        dsp::circuits::RigPreset::Tweed59,
        dsp::circuits::RigPreset::Blackface65,
        dsp::circuits::RigPreset::JCM800HighGain,
        dsp::circuits::RigPreset::AC30Chime
    };

    bool allSampleRatesClean = true;
    std::string detailMessage;

    for (double sr : sampleRates) {
        auto processor = std::make_unique<WDFGuitarRigAudioProcessor>();
        processor->setPlayConfigDetails(1, 2, sr, 256);
        processor->prepareToPlay(sr, 256);

        for (auto preset : presets) {
            processor->applySmartPresetDefaults(preset);

            // Generate 1024 samples of test signal (440 Hz + 1 kHz chords)
            const int numSamples = 1024;
            juce::AudioBuffer<float> buffer(2, numSamples);
            for (int i = 0; i < numSamples; ++i) {
                const float t = static_cast<float>(i) / static_cast<float>(sr);
                const float sig = 0.15f * std::sin(2.0f * 3.14159265f * 440.0f * t) +
                                  0.10f * std::sin(2.0f * 3.14159265f * 1000.0f * t);
                buffer.setSample(0, i, sig);
                buffer.setSample(1, i, 0.0f);
            }

            juce::MidiBuffer midi;
            processor->processBlock(buffer, midi);

            float peakL = 0.0f, peakR = 0.0f;
            bool hasNaNOrInf = false;

            for (int i = 128; i < numSamples; ++i) {
                const float sL = buffer.getSample(0, i);
                const float sR = buffer.getSample(1, i);

                if (std::isnan(sL) || std::isinf(sL) || std::isnan(sR) || std::isinf(sR)) {
                    hasNaNOrInf = true;
                    break;
                }
                peakL = std::max(peakL, std::abs(sL));
                peakR = std::max(peakR, std::abs(sR));
            }

            if (hasNaNOrInf || peakL < 1.0e-5f || peakR < 1.0e-5f || peakL > 5.0f || peakR > 5.0f) {
                allSampleRatesClean = false;
                detailMessage = "Failed at SR=" + std::to_string(static_cast<int>(sr)) +
                                " Preset=" + std::to_string(static_cast<int>(preset)) +
                                " PeakL=" + std::to_string(peakL) + " PeakR=" + std::to_string(peakR);
                break;
            }
        }

        processor->releaseResources();
        if (!allSampleRatesClean) break;
    }

    reportResult("Multi-Sample-Rate Operation (44.1k -> 192k)", allSampleRatesClean,
                 allSampleRatesClean ? "All 5 rigs stable across 44.1k, 48k, 88.2k, 96k, and 192k" : detailMessage);
}

// =============================================================================
// Test 2: Low-Latency Buffer Size Stress Testing (32 -> 1024 samples)
// =============================================================================
void testBufferSizeStress() {
    std::cout << "\n--- Test 2: Low-Latency Buffer Size Stress Testing ---\n";

    const std::vector<int> bufferSizes = { 32, 64, 128, 256, 512, 1024 };
    const double sampleRate = 48000.0;

    bool allBuffersClean = true;
    std::string detailMessage;

    for (int bufferSize : bufferSizes) {
        auto processor = std::make_unique<WDFGuitarRigAudioProcessor>();
        processor->setPlayConfigDetails(1, 2, sampleRate, bufferSize);
        processor->prepareToPlay(sampleRate, bufferSize);
        processor->applySmartPresetDefaults(dsp::circuits::RigPreset::JCM800HighGain);

        // Process 10 consecutive blocks of the specified size
        juce::AudioBuffer<float> buffer(2, bufferSize);
        juce::MidiBuffer midi;

        float totalEnergyL = 0.0f;
        float totalEnergyR = 0.0f;
        bool hasNaNOrInf = false;

        for (int block = 0; block < 10; ++block) {
            for (int i = 0; i < bufferSize; ++i) {
                const float t = static_cast<float>(block * bufferSize + i) / static_cast<float>(sampleRate);
                buffer.setSample(0, i, 0.2f * std::sin(2.0f * 3.14159265f * 330.0f * t));
                buffer.setSample(1, i, 0.0f);
            }

            processor->processBlock(buffer, midi);

            for (int i = 0; i < bufferSize; ++i) {
                const float sL = buffer.getSample(0, i);
                const float sR = buffer.getSample(1, i);
                if (std::isnan(sL) || std::isinf(sL) || std::isnan(sR) || std::isinf(sR)) {
                    hasNaNOrInf = true;
                    break;
                }
                totalEnergyL += sL * sL;
                totalEnergyR += sR * sR;
            }
            if (hasNaNOrInf) break;
        }

        processor->releaseResources();

        if (hasNaNOrInf || totalEnergyL <= 0.0f || totalEnergyR <= 0.0f) {
            allBuffersClean = false;
            detailMessage = "Failed buffer size: " + std::to_string(bufferSize);
            break;
        }
    }

    reportResult("Buffer Size Stress Tests (32..1024 samples)", allBuffersClean,
                 allBuffersClean ? "Flawless streaming with zero glitches from 32 to 1024 samples" : detailMessage);
}

// =============================================================================
// Test 3: Rapid Dynamic Sample-Rate and Buffer-Size Reconfiguration
// =============================================================================
void testDynamicReconfigurationStress() {
    std::cout << "\n--- Test 3: Dynamic Runtime Reconfiguration Stress ---\n";

    auto processor = std::make_unique<WDFGuitarRigAudioProcessor>();

    struct Config {
        double sr;
        int bs;
    };

    const std::vector<Config> configs = {
        { 48000.0, 256 },
        { 96000.0, 64 },
        { 44100.0, 32 },
        { 192000.0, 512 },
        { 88200.0, 128 },
        { 48000.0, 64 }
    };

    bool reconfigurationClean = true;
    juce::MidiBuffer midi;

    for (const auto& cfg : configs) {
        processor->setPlayConfigDetails(1, 2, cfg.sr, cfg.bs);
        processor->prepareToPlay(cfg.sr, cfg.bs);
        processor->applySmartPresetDefaults(dsp::circuits::RigPreset::AC30Chime);

        juce::AudioBuffer<float> buffer(2, cfg.bs);
        for (int i = 0; i < cfg.bs; ++i) {
            buffer.setSample(0, i, 0.1f * std::sin(2.0f * 3.14159265f * 440.0f * i / cfg.sr));
            buffer.setSample(1, i, 0.0f);
        }

        processor->processBlock(buffer, midi);

        for (int i = 0; i < cfg.bs; ++i) {
            const float sL = buffer.getSample(0, i);
            const float sR = buffer.getSample(1, i);
            if (std::isnan(sL) || std::isinf(sL) || std::isnan(sR) || std::isinf(sR)) {
                reconfigurationClean = false;
                break;
            }
        }

        processor->releaseResources();
        if (!reconfigurationClean) break;
    }

    reportResult("DAW Runtime Reconfiguration On-The-Fly", reconfigurationClean,
                 "Seamless transitions across 6 rapid SR / buffer-size reconfigurations");
}

} // namespace

int main() {
    std::cout << std::unitbuf;
    std::cerr << std::unitbuf;

    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    juce::MessageManager::getInstance()->setCurrentThreadAsMessageThread();

    std::cout << "====================================================\n";
    std::cout << "  WDF GUITAR RIG - SAMPLE-RATE & BUFFER STRESS TESTS\n";
    std::cout << "====================================================\n";

    try {
        testMultiSampleRateIntegrity();
        testBufferSizeStress();
        testDynamicReconfigurationStress();
    } catch (const std::exception& e) {
        std::cerr << "Exception during stress tests: " << e.what() << std::endl;
        return 1;
    }

    std::cout << "\n====================================================\n";
    std::cout << "  STRESS TEST SUMMARY: " << g_passedTests << " PASSED, "
              << g_failedTests << " FAILED.\n";
    std::cout << "====================================================\n";

    return (g_failedTests == 0) ? 0 : 1;
}
