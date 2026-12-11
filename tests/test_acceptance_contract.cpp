#include "dsp/circuits/RigEnums.h"
#include "dsp/circuits/RigManager.h"
#include "dsp/convolver/PartitionedConvolver.h"
#include "plugin/PluginProcessor.h"
#include "plugin/AmpModels.h"
#include "plugin/PluginEditor.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <memory>
#include <numeric>
#include <sstream>
#include <string>
#include <vector>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <mmsystem.h>
#endif

namespace {

// =============================================================================
// Real-Time Heap Allocation Tracking
// =============================================================================
static thread_local bool g_trackAllocations = false;
static thread_local size_t g_callbackAllocations = 0;

} // namespace

#if defined(__GNUC__) || defined(__clang__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmismatched-new-delete"
#endif

void* operator new(std::size_t size) {
    if (g_trackAllocations) {
        ++g_callbackAllocations;
    }
    void* p = std::malloc(size);
    if (!p) throw std::bad_alloc();
    return p;
}

void operator delete(void* p) noexcept {
    std::free(p);
}

void operator delete(void* p, std::size_t) noexcept {
    std::free(p);
}

void* operator new[](std::size_t size) {
    if (g_trackAllocations) {
        ++g_callbackAllocations;
    }
    void* p = std::malloc(size);
    if (!p) throw std::bad_alloc();
    return p;
}

void operator delete[](void* p) noexcept {
    std::free(p);
}

void operator delete[](void* p, std::size_t) noexcept {
    std::free(p);
}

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
// CHECK 1: NO REVERB WITHOUT AN ORIGINAL REVERB
// =============================================================================
// Only the AB763 has a reverb in its original circuit. On every other amp the shared
// reverb_mix parameter (e.g. automated by a host) must not change the output at all.
bool checkNoReverbWithoutOriginal() {
    std::cout << "\n=======================================================\n";
    std::cout << "CHECK 1: NO REVERB ON AMPS WITHOUT AN ORIGINAL REVERB\n";
    std::cout << "=======================================================\n";

    using namespace dsp::circuits;
    constexpr double sr = 48000.0;
    constexpr size_t block = 128, blocks = 375; // 1 s
    auto render = [&](RigPreset preset, float reverb) {
        auto rig = std::make_unique<RigManager>();
        rig->prepare(sr, block);
        rig->setRigPreset(preset);
        rig->setReverbMix(reverb);
        rig->reset();
        std::vector<float> in(block), l(block), r(block), out;
        out.reserve(2 * block * blocks);
        size_t n = 0;
        for (size_t b = 0; b < blocks; ++b) {
            for (size_t i = 0; i < block; ++i, ++n) {
                const double t = static_cast<double>(n) / sr;
                in[i] = t < 0.5 ? static_cast<float>(0.3 * std::sin(2.0 * std::numbers::pi * 196.0 * t)) : 0.0f;
            }
            // Ramp the control mid-signal like host automation.
            if (b == blocks / 4) rig->setTargetReverbMix(1.0f - reverb);
            rig->processBlockStereo(in.data(), l.data(), r.data(), block);
            out.insert(out.end(), l.begin(), l.end());
            out.insert(out.end(), r.begin(), r.end());
        }
        return out;
    };

    bool allPass = true;
    for (auto preset : { RigPreset::Tweed59, RigPreset::BritKT66_62, RigPreset::ClassA30Chime, RigPreset::BritLeadHighGain }) {
        const auto off = render(preset, 0.0f);
        const auto on = render(preset, 1.0f);
        double maxDiff = 0.0;
        for (size_t i = 0; i < off.size(); ++i) maxDiff = std::max(maxDiff, static_cast<double>(std::abs(off[i] - on[i])));
        const bool ok = maxDiff == 0.0;
        std::cout << "  Preset " << static_cast<int>(preset) << ": reverb_mix 0 vs 1, max diff = " << std::scientific << maxDiff
                  << (ok ? "  PASS" : "  FAIL") << "\n";
        allPass = allPass && ok;
    }

    // The AB763's own REVERB pot still acts.
    const auto bfDry = render(RigPreset::Blackface65, 0.0f);
    const auto bfWet = render(RigPreset::Blackface65, 1.0f);
    double bfDiff = 0.0;
    for (size_t i = 0; i < bfDry.size(); ++i) bfDiff = std::max(bfDiff, static_cast<double>(std::abs(bfDry[i] - bfWet[i])));
    std::cout << "  AB763: REVERB 0 vs 10, max diff = " << std::scientific << bfDiff << "\n";
    allPass = allPass && bfDiff > 1.0e-4;

    reportResult("NO-REVERB: reverb_mix has no effect on amps without an original reverb", allPass,
                 allPass ? "Bit-identical output on Tweed, Brit KT66, Class-A 30, Brit Lead; AB763 REVERB acts" : "Reverb mismatch");
    return allPass;
}

// =============================================================================
// CHECK 2: AUTOMATION
// =============================================================================
bool checkAutomation() {
    std::cout << "\n=======================================================\n";
    std::cout << "CHECK 2: AUTOMATION (Sample-Timed Partition Invariance)\n";
    std::cout << "=======================================================\n";

    using namespace dsp::circuits;

    constexpr size_t count = 16384;
    std::vector<float> input(count);
    for (size_t i = 0; i < count; ++i) {
        input[i] = 0.18f * std::sin(2.0 * std::numbers::pi * 220.0 * static_cast<double>(i) / 48000.0);
    }

    auto renderPartition = [&](const std::vector<size_t>& blockSizes) {
        // Heap allocation: RigManager is too large for the default 1 MB Windows stack.
        auto rigPtr = std::make_unique<RigManager>();
        auto& rig = *rigPtr;
        rig.prepare(48000.0, 1024);
        rig.setRigPreset(RigPreset::Blackface65);
        rig.setReverbMixInstant(0.2f);

        std::vector<float> left(count), right(count);

        // Identical initial 256-sample history
        rig.processBlockStereo(input.data(), left.data(), right.data(), 256);

        // Trigger parameter automation at exactly sample 256
        rig.setTargetGain(0.9f);

        size_t pos = 256;
        size_t bIdx = 0;
        while (pos < count) {
            const size_t bSize = blockSizes[bIdx % blockSizes.size()];
            const size_t n = std::min(bSize, count - pos);
            rig.processBlockStereo(input.data() + pos, left.data() + pos, right.data() + pos, n);
            pos += n;
            ++bIdx;
        }

        std::vector<float> combined = left;
        combined.insert(combined.end(), right.begin(), right.end());
        return combined;
    };

    auto calcMaxDiff = [](const std::vector<float>& a, const std::vector<float>& b) {
        double maxD = 0.0;
        for (size_t i = 0; i < a.size(); ++i) {
            if (!std::isfinite(a[i]) || !std::isfinite(b[i])) return 1.0e9;
            maxD = std::max(maxD, static_cast<double>(std::abs(a[i] - b[i])));
        }
        return maxD;
    };

    const auto ref128 = renderPartition({ 128 });
    const auto part127 = renderPartition({ 127 });
    const auto part64 = renderPartition({ 64 });
    const auto partVarying = renderPartition({ 1, 31, 127, 64, 255, 7 });

    const double diff127 = calcMaxDiff(ref128, part127);
    const double diff64 = calcMaxDiff(ref128, part64);
    const double diffVarying = calcMaxDiff(ref128, partVarying);

    std::cout << "  Automated Gain (128 vs 127):     max_diff = " << std::scientific << diff127 << "\n";
    std::cout << "  Automated Gain (128 vs 64):      max_diff = " << std::scientific << diff64 << "\n";
    std::cout << "  Automated Gain (128 vs varying): max_diff = " << std::scientific << diffVarying << "\n";

    const bool passAuto = (diff127 <= 1e-6 && diff64 <= 1e-6 && diffVarying <= 1e-6);
    reportResult("AUTOMATION: Partition-Invariant Parameter Smoothing", passAuto,
                 passAuto ? "max_abs_diff <= 1e-6 across 127, 64 and varying [1,31,127,64,255,7]" : "Partition divergence detected");
    return passAuto;
}

// =============================================================================
// CHECK 3: BEDIENUNG
// =============================================================================
bool checkBedienung() {
    std::cout << "\n=======================================================\n";
    std::cout << "CHECK 3: BEDIENUNG (REVERB Control & Host State Roundtrip)\n";
    std::cout << "=======================================================\n";

    auto processorPtr = std::make_unique<VintampedAudioProcessor>(); // heap: too large for the default stack
    auto& processor = *processorPtr;

    // 1. Verify Host Parameter IDs are preserved
    auto* pMix = processor.getAPVTS().getParameter("reverb_mix");
    auto* pDwell = processor.getAPVTS().getParameter("reverb_dwell");
    auto* pType = processor.getAPVTS().getParameter("reverb_type");

    const bool paramsExist = (pMix != nullptr && pDwell != nullptr && pType != nullptr);
    std::cout << "  APVTS Parameter IDs: "
              << "reverb_mix: " << (pMix ? "OK" : "MISSING") << ", "
              << "reverb_dwell: " << (pDwell ? "OK" : "MISSING") << ", "
              << "reverb_type: " << (pType ? "OK" : "MISSING") << "\n";

    // 2. Set distinct non-default parameter values on instance A
    processor.getAPVTS().getParameter("gain")->setValueNotifyingHost(processor.getAPVTS().getParameter("gain")->convertTo0to1(0.72f));
    processor.getAPVTS().getParameter("reverb_mix")->setValueNotifyingHost(processor.getAPVTS().getParameter("reverb_mix")->convertTo0to1(0.38f));
    processor.getAPVTS().getParameter("bass")->setValueNotifyingHost(processor.getAPVTS().getParameter("bass")->convertTo0to1(0.65f));
    processor.getAPVTS().getParameter("treble")->setValueNotifyingHost(processor.getAPVTS().getParameter("treble")->convertTo0to1(0.44f));
    processor.getAPVTS().getParameter("reverb_dwell")->setValueNotifyingHost(processor.getAPVTS().getParameter("reverb_dwell")->convertTo0to1(0.81f));
    processor.getAPVTS().getParameter("reverb_type")->setValueNotifyingHost(processor.getAPVTS().getParameter("reverb_type")->convertTo0to1(1.0f));

    // Serialize state
    auto stateXml = processor.getAPVTS().copyState().createXml();
    const bool stateXmlValid = (stateXml != nullptr);

    // Load state into fresh instance B and verify loaded values
    auto processorFreshPtr = std::make_unique<VintampedAudioProcessor>(); // heap: too large for the default stack
    auto& processorFresh = *processorFreshPtr;
    if (stateXmlValid) {
        processorFresh.getAPVTS().replaceState(juce::ValueTree::fromXml(*stateXml));
    }

    const float loadedGain = processorFresh.getAPVTS().getRawParameterValue("gain")->load();
    const float loadedMix = processorFresh.getAPVTS().getRawParameterValue("reverb_mix")->load();
    const float loadedBass = processorFresh.getAPVTS().getRawParameterValue("bass")->load();
    const float loadedTreble = processorFresh.getAPVTS().getRawParameterValue("treble")->load();
    const float loadedDwell = processorFresh.getAPVTS().getRawParameterValue("reverb_dwell")->load();
    const float loadedType = processorFresh.getAPVTS().getRawParameterValue("reverb_type")->load();

    const bool valuesMatch = (std::abs(loadedGain - 0.72f) < 1e-2f) &&
                             (std::abs(loadedMix - 0.38f) < 1e-2f) &&
                             (std::abs(loadedBass - 0.65f) < 1e-2f) &&
                             (std::abs(loadedTreble - 0.44f) < 1e-2f) &&
                             (std::abs(loadedDwell - 0.81f) < 1e-2f) &&
                             (std::abs(loadedType - 1.0f) < 1e-2f);

    std::cout << "  State Deserialization Value Verification: " << (valuesMatch ? "PASS" : "FAIL") << "\n"
              << "    gain: expected=0.72, loaded=" << loadedGain << "\n"
              << "    reverb_mix: expected=0.38, loaded=" << loadedMix << "\n"
              << "    reverb_dwell: expected=0.81, loaded=" << loadedDwell << "\n"
              << "    reverb_type: expected=1.00, loaded=" << loadedType << "\n";

    // 3. Verify the REVERB control: shown with the AB763, hidden on amps without a reverb
    bool bfReverbShown = false;
    bool otherReverbHidden = false;

    {
        auto* editor = processor.createEditor();
        if (editor != nullptr) {
            editor->setSize(1000, 750);
            auto* wdfEditor = dynamic_cast<VintampedAudioProcessorEditor*>(editor);
            auto selectAmp = [&](dsp::circuits::RigPreset preset) {
                auto* p = processor.getAPVTS().getParameter("rig_preset");
                p->setValueNotifyingHost(p->convertTo0to1(static_cast<float>(static_cast<int>(preset))));
                processor.applySmartPresetDefaults(preset);
                editor->resized();
            };
            if (wdfEditor != nullptr) {
                selectAmp(dsp::circuits::RigPreset::Blackface65);
                const auto& knob = wdfEditor->getReverbMixKnob();
                bfReverbShown = knob.slider.isVisible() && knob.label.getText() == "REVERB";

                selectAmp(dsp::circuits::RigPreset::Tweed59);
                otherReverbHidden = !knob.slider.isVisible() && !knob.label.isVisible();

                std::cout << "  REVERB control:\n"
                          << "    AB763 shows REVERB: " << (bfReverbShown ? "PASS" : "FAIL") << " (label '" << knob.label.getText() << "')\n"
                          << "    Tweed hides it: " << (otherReverbHidden ? "PASS" : "FAIL") << "\n";
            }
            delete editor;
        }
    }

    const bool passBedienung = paramsExist && stateXmlValid && valuesMatch && bfReverbShown && otherReverbHidden;
    reportResult("BEDIENUNG: REVERB control & State Roundtrip", passBedienung,
                 passBedienung ? "Host IDs preserved, state roundtrip exact, REVERB only on the AB763" : "UI or State mismatch");
    return passBedienung;
}

// =============================================================================
// CHECK 4: CALLBACK
// =============================================================================
bool checkCallback(dsp::circuits::RigPreset testedPreset = dsp::circuits::RigPreset::BritKT66_62,
                   dsp::circuits::PedalType forcedPedal = dsp::circuits::PedalType::None,
                   bool forcePedalActive = false) {
    std::cout << "\n=======================================================\n";
    std::cout << "CHECK 4: CALLBACK (Real-Time Audio Callback Deadline & Allocation Measurement)\n";
    std::cout << "  Tested Preset: " << static_cast<int>(testedPreset);
    if (forcedPedal != dsp::circuits::PedalType::None) {
        std::cout << " | Forced Pedal: " << static_cast<int>(forcedPedal)
                  << " (Active: " << (forcePedalActive ? "YES" : "NO") << ")";
    }
    std::cout << "\n=======================================================\n";

#ifdef _WIN32
    timeBeginPeriod(1);
    HANDLE curProc = GetCurrentProcess();
    HANDLE curThread = GetCurrentThread();
    const DWORD origProcClass = GetPriorityClass(curProc);
    const int origThreadPrio = GetThreadPriority(curThread);
    if (!SetPriorityClass(curProc, REALTIME_PRIORITY_CLASS)) {
        SetPriorityClass(curProc, HIGH_PRIORITY_CLASS);
    }
    SetThreadPriority(curThread, THREAD_PRIORITY_TIME_CRITICAL);

    const DWORD activeProcClass = GetPriorityClass(curProc);
    const int activeThreadPrio = GetThreadPriority(curThread);
    std::cout << "  [System Config]: Windows Priority Class = 0x" << std::hex << activeProcClass << std::dec
              << ", Thread Priority = " << activeThreadPrio << " (THREAD_PRIORITY_TIME_CRITICAL)\n";
#endif

    struct TestCase {
        double sr;
        int blockSize;
        std::string name;
    };

    const TestCase cases[] = {
        { 48000.0, 64,  "48kHz / 64 samples"  },
        { 48000.0, 127, "48kHz / 127 samples" },
        { 48000.0, 128, "48kHz / 128 samples" },
        { 44100.0, 128, "44.1kHz / 128 samples" },
        { 96000.0, 128, "96kHz / 128 samples" }
    };

    bool allCallbackPass = true;

    for (const auto& tc : cases) {
        auto processorPtr = std::make_unique<VintampedAudioProcessor>(); // heap: too large for the default stack
        auto& processor = *processorPtr;
        processor.setPlayConfigDetails(1, 2, tc.sr, tc.blockSize);
        processor.prepareToPlay(tc.sr, tc.blockSize);

        // Explicitly set APVTS rig_preset parameter so processor selects the tested preset
        processor.getAPVTS().getParameter("rig_preset")->setValueNotifyingHost(
            processor.getAPVTS().getParameter("rig_preset")->convertTo0to1(static_cast<float>(testedPreset)));
        processor.applySmartPresetDefaults(testedPreset);

        if (forcedPedal != dsp::circuits::PedalType::None) {
            auto* pPedal = processor.getAPVTS().getParameter("pedal_type");
            pPedal->setValueNotifyingHost(pPedal->convertTo0to1(static_cast<float>(forcedPedal)));
            if (forcePedalActive) {
                auto* pBypass = processor.getAPVTS().getParameter("pedal_bypass");
                pBypass->setValueNotifyingHost(0.0f); // 0 = active / not bypassed
            }
        }

        // Verify active selection
        const auto cfg = dsp::circuits::getPresetConfig(testedPreset);
        const float activeRig = processor.getAPVTS().getRawParameterValue("rig_preset")->load();
        // Preamp and power amp follow from the amp (issue #39); the JCM800 default model is the 2204.
        const float activePreamp = static_cast<float>(plugin_amp::preampFor(plugin_amp::ampFromIndex(static_cast<int>(activeRig))));
        const float activePoweramp = static_cast<float>(plugin_amp::powerampFor(plugin_amp::ampFromIndex(static_cast<int>(activeRig)),
            static_cast<int>(processor.getAPVTS().getRawParameterValue("jcm800_model")->load())));
        const float activePedal = processor.getAPVTS().getRawParameterValue("pedal_type")->load();
        const float activeBypass = processor.getAPVTS().getRawParameterValue("pedal_bypass")->load();

        const float expectedPedal = (forcedPedal != dsp::circuits::PedalType::None) ? static_cast<float>(forcedPedal) : static_cast<float>(cfg.pedal);
        const float expectedBypass = (forcedPedal != dsp::circuits::PedalType::None && forcePedalActive) ? 0.0f : 0.0f;

        std::printf("  [%s] Verified selection: rig=%.0f preamp=%.0f poweramp=%.0f pedal=%.0f bypass=%.0f (expected: %d/%d/%d/%d/%.0f)\n",
                    tc.name.c_str(), activeRig, activePreamp, activePoweramp, activePedal, activeBypass,
                    static_cast<int>(testedPreset), static_cast<int>(cfg.preamp), static_cast<int>(cfg.poweramp),
                    static_cast<int>(expectedPedal), expectedBypass);

        if (activeRig != static_cast<float>(testedPreset) ||
            activePreamp != static_cast<float>(cfg.preamp) ||
            activePoweramp != static_cast<float>(cfg.poweramp) ||
            activePedal != expectedPedal ||
            (forcedPedal != dsp::circuits::PedalType::None && forcePedalActive && activeBypass > 0.5f)) {
            allCallbackPass = false;
        }

        auto* pGain = processor.getAPVTS().getRawParameterValue("gain");
        auto* pMix = processor.getAPVTS().getRawParameterValue("reverb_mix");
        auto* pPedalTone = processor.getAPVTS().getRawParameterValue("pedal_tone");
        auto* pPedalDrive = processor.getAPVTS().getRawParameterValue("pedal_drive");
        auto* pPedalLevel = processor.getAPVTS().getRawParameterValue("pedal_level");
        auto* pOs = processor.getAPVTS().getRawParameterValue("oversampling_enabled");

        const bool osActive = (pOs != nullptr && pOs->load() > 0.5f);
        std::cout << "  [" << tc.name << "] 4x Oversampling Active = " << (osActive ? "TRUE" : "FALSE")
                  << " (Amp Internal Rate = " << (tc.sr * (osActive ? 4.0 : 1.0)) << " Hz)\n";

        const double deadlineUs = (static_cast<double>(tc.blockSize) / tc.sr) * 1.0e6;
        const size_t warmupBlocks = static_cast<size_t>(std::round(tc.sr / tc.blockSize)); // 1.0 sec
        const size_t measureBlocks = warmupBlocks * 10; // 10.0 sec
        const size_t totalSamples = (warmupBlocks + measureBlocks) * tc.blockSize;

        // Precompute fixed input buffer & print deterministic hash
        std::vector<float> inputSignal(totalSamples);
        uint32_t signalChecksum = 2166136261u; // FNV-1a hash
        for (size_t i = 0; i < totalSamples; ++i) {
            const double t = static_cast<double>(i) / tc.sr;
            const float s = 0.15f * std::sin(2.0 * std::numbers::pi * 330.0 * t) +
                            0.05f * std::sin(2.0 * std::numbers::pi * 660.0 * t);
            inputSignal[i] = s;
            uint32_t byteVal = 0;
            std::memcpy(&byteVal, &s, sizeof(s));
            signalChecksum = (signalChecksum ^ byteVal) * 16777619u;
        }

        std::cout << "  [" << tc.name << "] Input Signal Hash: 0x" << std::hex << signalChecksum << std::dec
                  << " (Total Samples: " << totalSamples << ")\n";

        if (tc.sr == 48000.0 && tc.blockSize == 64) {
            std::ofstream sigFile(".scratch/test_input_signal.raw", std::ios::binary);
            if (sigFile.is_open()) {
                sigFile.write(reinterpret_cast<const char*>(inputSignal.data()), inputSignal.size() * sizeof(float));
                std::cout << "  [Artifact Saved]: .scratch/test_input_signal.raw ("
                          << (inputSignal.size() * sizeof(float)) << " bytes)\n";
            }
        }

        juce::AudioBuffer<float> buffer(2, tc.blockSize);
        juce::MidiBuffer midi;

        // Warm-up run with cycle-time calibration
#ifdef _WIN32
        ULONG64 warmupCyclesTotal = 0;
        double warmupWallUsTotal = 0.0;
        for (size_t b = 0; b < warmupBlocks; ++b) {
            for (int i = 0; i < tc.blockSize; ++i) {
                buffer.setSample(0, i, inputSignal[b * tc.blockSize + i]);
                buffer.setSample(1, i, 0.0f);
            }
            ULONG64 c0 = 0, c1 = 0;
            QueryThreadCycleTime(curThread, &c0);
            const auto tw0 = std::chrono::high_resolution_clock::now();
            processor.processBlock(buffer, midi);
            const auto tw1 = std::chrono::high_resolution_clock::now();
            QueryThreadCycleTime(curThread, &c1);
            warmupCyclesTotal += (c1 - c0);
            warmupWallUsTotal += std::chrono::duration<double, std::micro>(tw1 - tw0).count();
        }
        const double cpuFreqMHz = (warmupWallUsTotal > 0.0 && warmupCyclesTotal > 0)
                                      ? (static_cast<double>(warmupCyclesTotal) / warmupWallUsTotal)
                                      : 3000.0;
#else
        for (size_t b = 0; b < warmupBlocks; ++b) {
            for (int i = 0; i < tc.blockSize; ++i) {
                buffer.setSample(0, i, inputSignal[b * tc.blockSize + i]);
                buffer.setSample(1, i, 0.0f);
            }
            processor.processBlock(buffer, midi);
        }
        const double cpuFreqMHz = 1000.0;
#endif

        // Measurement run with real-time heap allocation tracking
        std::vector<double> blockTimesUs;
        blockTimesUs.reserve(measureBlocks);

        size_t deadlineOverruns = 0;
        size_t algorithmicOverruns = 0;
        size_t schedulingPreemptions = 0;
        bool allFinite = true;

        g_callbackAllocations = 0;
        g_trackAllocations = true;

        for (size_t b = 0; b < measureBlocks; ++b) {
            const size_t baseIdx = (warmupBlocks + b) * tc.blockSize;
            for (int i = 0; i < tc.blockSize; ++i) {
                buffer.setSample(0, i, inputSignal[baseIdx + i]);
                buffer.setSample(1, i, 0.0f);
            }

            // Real-time safe lock-free parameter automation progression
            if (pGain != nullptr && (b % 32) == 0) {
                const float normB = static_cast<float>(b) / static_cast<float>(measureBlocks);
                const float gVal = 0.4f + 0.4f * std::sin(std::numbers::pi * normB);
                pGain->store(gVal, std::memory_order_relaxed);
            }
            if (pMix != nullptr && (b % 64) == 0) {
                const float normB = static_cast<float>(b) / static_cast<float>(measureBlocks);
                const float mVal = 0.15f + 0.20f * std::cos(std::numbers::pi * normB);
                pMix->store(mVal, std::memory_order_relaxed);
            }
            if (pPedalTone != nullptr && (b % 48) == 0) {
                const float normB = static_cast<float>(b) / static_cast<float>(measureBlocks);
                const float tVal = 0.5f + 0.45f * std::sin(2.0 * std::numbers::pi * normB);
                pPedalTone->store(tVal, std::memory_order_relaxed);
            }
            if (pPedalDrive != nullptr && (b % 48) == 0) {
                const float normB = static_cast<float>(b) / static_cast<float>(measureBlocks);
                const float dVal = 0.5f + 0.45f * std::sin(2.0 * std::numbers::pi * normB);
                pPedalDrive->store(dVal, std::memory_order_relaxed);
            }
            if (pPedalLevel != nullptr && (b % 96) == 0) {
                const float normB = static_cast<float>(b) / static_cast<float>(measureBlocks);
                const float lVal = 0.5f + 0.40f * std::cos(2.0 * std::numbers::pi * normB);
                pPedalLevel->store(lVal, std::memory_order_relaxed);
            }

#ifdef _WIN32
            ULONG64 cStart = 0, cEnd = 0;
            QueryThreadCycleTime(curThread, &cStart);
            FILETIME ftCreate, ftExit, ftKernelStart, ftUserStart;
            GetThreadTimes(curThread, &ftCreate, &ftExit, &ftKernelStart, &ftUserStart);
#endif
            const auto tStart = std::chrono::high_resolution_clock::now();
            processor.processBlock(buffer, midi);
            const auto tEnd = std::chrono::high_resolution_clock::now();
            const double elapsedUs = std::chrono::duration<double, std::micro>(tEnd - tStart).count();
            blockTimesUs.push_back(elapsedUs);

#ifdef _WIN32
            QueryThreadCycleTime(curThread, &cEnd);
            FILETIME ftKernelEnd, ftUserEnd;
            GetThreadTimes(curThread, &ftCreate, &ftExit, &ftKernelEnd, &ftUserEnd);
            ULARGE_INTEGER uStart, uEnd, kStart, kEnd;
            uStart.LowPart = ftUserStart.dwLowDateTime; uStart.HighPart = ftUserStart.dwHighDateTime;
            uEnd.LowPart = ftUserEnd.dwLowDateTime; uEnd.HighPart = ftUserEnd.dwHighDateTime;
            kStart.LowPart = ftKernelStart.dwLowDateTime; kStart.HighPart = ftKernelStart.dwHighDateTime;
            kEnd.LowPart = ftKernelEnd.dwLowDateTime; kEnd.HighPart = ftKernelEnd.dwHighDateTime;
            const double cpuElapsedUs = ((uEnd.QuadPart - uStart.QuadPart) + (kEnd.QuadPart - kStart.QuadPart)) * 0.1;
            const double cycleCpuUs = static_cast<double>(cEnd - cStart) / cpuFreqMHz;
#else
            const double cpuElapsedUs = elapsedUs;
            const double cycleCpuUs = elapsedUs;
#endif

            if (elapsedUs > deadlineUs) {
                if (deadlineOverruns < 10) {
                    const float curTone = (pPedalTone != nullptr) ? pPedalTone->load() : -1.0f;
                    const float curGain = (pGain != nullptr) ? pGain->load() : -1.0f;
                    const float curDrive = (pPedalDrive != nullptr) ? pPedalDrive->load() : -1.0f;
                    const float curLevel = (pPedalLevel != nullptr) ? pPedalLevel->load() : -1.0f;
                    std::cout << "    [SPIKE b=" << b << "]: wall=" << elapsedUs
                              << " us, cycleCpu=" << cycleCpuUs
                              << " us, threadCpu=" << cpuElapsedUs
                              << " us (deadline=" << deadlineUs << " us) | tone=" << curTone
                              << " gain=" << curGain << " drive=" << curDrive << " level=" << curLevel << "\n";
                }
                if (cycleCpuUs > deadlineUs) {
                    ++algorithmicOverruns;
                } else {
                    ++schedulingPreemptions;
                }
                ++deadlineOverruns;
            }

            for (int i = 0; i < tc.blockSize; ++i) {
                const float sL = buffer.getSample(0, i);
                const float sR = buffer.getSample(1, i);
                if (!std::isfinite(sL) || !std::isfinite(sR)) {
                    allFinite = false;
                }
            }
        }

        g_trackAllocations = false;
        const size_t allocCount = g_callbackAllocations;

        processor.releaseResources();

        std::sort(blockTimesUs.begin(), blockTimesUs.end());
        const double meanUs = std::accumulate(blockTimesUs.begin(), blockTimesUs.end(), 0.0) / static_cast<double>(blockTimesUs.size());
        const double p99Us = blockTimesUs[static_cast<size_t>(blockTimesUs.size() * 0.99)];
        const double maxUs = blockTimesUs.back();

        std::cout << "  -> Results [" << tc.name << "]: "
                  << "Blocks = " << measureBlocks << ", "
                  << "Mean = " << std::fixed << std::setprecision(1) << meanUs << " us, "
                  << "P99 = " << p99Us << " us, "
                  << "Max = " << maxUs << " us, "
                  << "Deadline = " << deadlineUs << " us, "
                  << "Overruns = " << deadlineOverruns;
        if (deadlineOverruns > 0) {
            std::cout << " (CycleCpu=" << algorithmicOverruns << ", SchedSuspect=" << schedulingPreemptions << ")";
        }
        std::cout << ", Allocations = " << allocCount << "\n";

        // Strict real-time deadline requirement: zero overruns, finite output, zero allocations
        const bool deadlineAcceptable = (deadlineOverruns == 0);
        if (!deadlineAcceptable || !allFinite || allocCount > 0) {
            allCallbackPass = false;
        }
    }

#ifdef _WIN32
    SetThreadPriority(curThread, origThreadPrio);
    SetPriorityClass(curProc, origProcClass);
    timeEndPeriod(1);
#endif

    std::string testDesc = "CALLBACK: Actual PluginProcessor Real-Time Deadlines & Zero Allocations";
    if (forcedPedal == dsp::circuits::PedalType::TrebleBooster && forcePedalActive) {
        testDesc += " (Rangemaster Active)";
    } else if (forcedPedal == dsp::circuits::PedalType::BritBluesOD && forcePedalActive) {
        testDesc += " (Bluesbreaker BB-1 Active)";
    } else if (forcedPedal == dsp::circuits::PedalType::RoundFuzzGe && forcePedalActive) {
        testDesc += " (Fuzz Face Active)";
    } else if (forcedPedal == dsp::circuits::PedalType::YellowAsymOD && forcePedalActive) {
        testDesc += " (Boss SD-1 Active)";
    } else if (forcedPedal == dsp::circuits::PedalType::GreenOD9 && forcePedalActive) {
        testDesc += " (Ibanez TS9 Active)";
    } else if (testedPreset == dsp::circuits::RigPreset::Tweed59) {
        testDesc += " (Tweed59)";
    } else if (testedPreset == dsp::circuits::RigPreset::BritKT66_62) {
        testDesc += " (BritKT66_62)";
    }
    reportResult(testDesc, allCallbackPass,
                 allCallbackPass ? "0 deadline overruns and 0 heap allocations across all 5 test configurations" : "Overrun or allocation detected");
    return allCallbackPass;
}

// =============================================================================
// CHECK 5: DEPLOY
// =============================================================================
bool checkDeploy() {
    std::cout << "\n=======================================================\n";
    std::cout << "CHECK 5: DEPLOY (Binary Destination Synchronization)\n";
    std::cout << "=======================================================\n";

    auto compareFileBytes = [](const std::string& pathA, const std::string& pathB) -> bool {
        std::ifstream fA(pathA, std::ios::binary);
        std::ifstream fB(pathB, std::ios::binary);
        if (!fA.is_open() || !fB.is_open()) return false;

        std::vector<char> bufA(65536), bufB(65536);
        while (fA && fB) {
            fA.read(bufA.data(), bufA.size());
            fB.read(bufB.data(), bufB.size());
            if (fA.gcount() != fB.gcount()) return false;
            if (std::memcmp(bufA.data(), bufB.data(), fA.gcount()) != 0) return false;
        }
        return fA.eof() && fB.eof();
    };

    const std::string builtVst3 = "build/Vintamped_artefacts/Release/VST3/Vintamped.vst3/Contents/x86_64-win/Vintamped.vst3";
    const std::string builtExe  = "build/Vintamped_artefacts/Release/Standalone/Vintamped.exe";

#ifndef VINTAMPED_DEPLOY_CHECK_VST3
#define VINTAMPED_DEPLOY_CHECK_VST3 ""
#endif
#ifndef VINTAMPED_DEPLOY_CHECK_EXE
#define VINTAMPED_DEPLOY_CHECK_EXE ""
#endif
    // Destinations come from the CMake deploy settings (VINTAMPED_DEPLOY_*).
    std::vector<std::string> destVst3;
    {
        std::string list = VINTAMPED_DEPLOY_CHECK_VST3;
        size_t start = 0;
        while (start < list.size()) {
            const size_t bar = list.find('|', start);
            const size_t end = (bar == std::string::npos) ? list.size() : bar;
            if (end > start) destVst3.push_back(list.substr(start, end - start));
            start = end + 1;
        }
    }
    const std::string destExe = VINTAMPED_DEPLOY_CHECK_EXE;

    if (destVst3.empty() && destExe.empty()) {
        std::cout << "  No deploy destinations configured (VINTAMPED_DEPLOY_*); check skipped.\n";
        return true;
    }

    bool allDeployPass = true;

    auto checkTarget = [&](const std::string& label, const std::string& built, const std::string& dest) {
        const bool match = compareFileBytes(built, dest);
        std::cout << "  " << label << ": " << (match ? "PASS (Bit-exact match)" : "FAIL (File missing or different)") << "\n"
                  << "    Built: " << built << "\n"
                  << "    Dest:  " << dest << "\n";
        if (!match) allDeployPass = false;
    };

    for (size_t i = 0; i < destVst3.size(); ++i)
        checkTarget("VST3 destination " + std::to_string(i + 1), builtVst3, destVst3[i]);
    if (!destExe.empty())
        checkTarget("Standalone destination", builtExe, destExe);

    reportResult("DEPLOY: Configured Destination Bit-Exact Synchronization", allDeployPass,
                 allDeployPass ? "All configured VST3 and Standalone destinations match the built Release binaries bit-for-bit" : "Deployment mismatch");
    return allDeployPass;
}

// =============================================================================
// CHECK 5: TONE ROUTING (Input Coupling Refresh on Tone Change)
// =============================================================================
bool checkToneCouplingRouting() {
    std::cout << "\n=======================================================\n";
    std::cout << "CHECK 5: TONE ROUTING (Input Coupling Refresh on Tone Change)\n";
    std::cout << "=======================================================\n";

    auto rig = std::make_unique<dsp::circuits::RigManager>();
    rig->prepare(48000.0, 128);
    rig->setPedalType(dsp::circuits::PedalType::BritBluesOD);
    rig->setPedalBypass(false);

    bool allTonePass = true;
    for (bool smooth : { false, true }) {
        rig->setPedalTone(0.5f);
        rig->setPedalLevel(1.0f);
        const float before = rig->reviewCouplingB0();
        if (smooth) {
            rig->setTargetPedalTone(1.0f);
            for (int n = 0; n < 48000; n += 16) rig->reviewAdvance(16);
        } else {
            rig->setPedalTone(0.0f);
        }
        const float after = rig->reviewCouplingB0();
        const float tone = rig->getSmoothedPedalTone();
        const float zout = rig->getCurrentPedalOutputImpedance();
        rig->setPedalLevel(1.0f); // Same level, forces coefficient refresh without changing settings.
        const float fresh = rig->reviewCouplingB0();
        const bool match = (std::abs(after - fresh) < 1.0e-7f);
        const float expected = smooth ? 0.238491f : 0.178659f;
        const bool matchExpected = (std::abs(after - expected) < 1.0e-4f);

        std::printf("  TONE_ROUTING mode=%s tone=%g zout=%g before=%g after=%g refreshed=%g %s\n",
                    smooth ? "automation" : "direct", tone, zout, before, after, fresh,
                    (match && matchExpected) ? "PASS" : "FAIL");
        if (!match || !matchExpected) allTonePass = false;
    }

    reportResult("ROUTING: Pedal Tone Updates Input Coupling Coefficients", allTonePass,
                 allTonePass ? "Direct and smoothed Tone adjustments update couplingB0 identically without level touch"
                             : "Coupling filter stale on Tone change");
    return allTonePass;
}

} // namespace

void reviewToneRouting() {
    checkToneCouplingRouting();
}

int main(int argc, char* argv[]) {
    reviewToneRouting();
    std::cout << "=========================================================\n";
    std::cout << "  WDFGUITARRIG ACCEPTANCE CONTRACT VERIFICATION SUITE\n";
    std::cout << "  (Evaluation of Contract Criteria per Issue #2 / #2305)\n";
    std::cout << "=========================================================\n";

    bool p1 = checkNoReverbWithoutOriginal();
    bool p2 = checkAutomation();
    bool p3 = checkBedienung();

    bool runAllCallbacks = false;
    for (int i = 1; i < argc; ++i) {
        if (std::string(argv[i]) == "--all") runAllCallbacks = true;
    }
    if (std::getenv("WDF_TEST_ALL_CALLBACKS") != nullptr) {
        runAllCallbacks = true;
    }

    bool p4 = checkCallback(dsp::circuits::RigPreset::Tweed59);
    p4 = checkCallback(dsp::circuits::RigPreset::BritKT66_62, dsp::circuits::PedalType::GreenOD9, true) && p4;
    p4 = checkCallback(dsp::circuits::RigPreset::BritKT66_62, dsp::circuits::PedalType::YellowAsymOD, true) && p4;
    p4 = checkCallback(dsp::circuits::RigPreset::BritLeadHighGain) && p4;

    if (runAllCallbacks) {
        p4 = checkCallback(dsp::circuits::RigPreset::BritKT66_62) && p4;
        p4 = checkCallback(dsp::circuits::RigPreset::BritKT66_62, dsp::circuits::PedalType::TrebleBooster, true) && p4;
        p4 = checkCallback(dsp::circuits::RigPreset::BritKT66_62, dsp::circuits::PedalType::BritBluesOD, true) && p4;
        p4 = checkCallback(dsp::circuits::RigPreset::BritKT66_62, dsp::circuits::PedalType::RoundFuzzGe, true) && p4;
    }

    bool p5 = checkDeploy();
    bool p6 = (g_failedTests == 0);

    std::cout << "\n=========================================================\n";
    std::cout << "SUMMARY: " << g_passedTests << " PASSED, " << g_failedTests << " FAILED.\n";
    std::cout << "=========================================================\n";

    return (p1 && p2 && p3 && p4 && p5 && p6 && g_failedTests == 0) ? 0 : 1;
}
