#include "dsp/convolver/EmbeddedCabinetIRs.h"
#include "dsp/convolver/WavLoader.h"
#include "dsp/circuits/RigManager.h"

#include <iostream>
#include <iomanip>
#include <vector>
#include <fstream>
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
// Test 1: Embedded Reference Cabinet IR Verification
// =============================================================================
void testEmbeddedCabinetIRs() {
    std::cout << "\n--- Test 1: Embedded Reference Cabinet IRs ---\n";

    const std::array<dsp::circuits::CabType, 5> cabs = {
        dsp::circuits::CabType::Greenback4x12,
        dsp::circuits::CabType::Tweed4x10,
        dsp::circuits::CabType::Deluxe1x12,
        dsp::circuits::CabType::Vintage30_4x12,
        dsp::circuits::CabType::BlueAlnico2x12
    };

    bool allCabsValid = true;
    for (auto cab : cabs) {
        auto irView = dsp::convolver::EmbeddedCabinetIRs::getStereoIR(cab, 48000.0);
        if (irView.leftIR.empty() || irView.rightIR.empty() || irView.leftIR.size() != irView.rightIR.size()) {
            allCabsValid = false;
            continue;
        }

        // Verify energy and non-zero peak
        float maxL = 0.0f, maxR = 0.0f;
        for (size_t i = 0; i < irView.leftIR.size(); ++i) {
            maxL = std::max(maxL, std::abs(irView.leftIR[i]));
            maxR = std::max(maxR, std::abs(irView.rightIR[i]));
        }

        if (maxL < 0.1f || maxR < 0.1f) {
            allCabsValid = false;
        }
    }

    reportResult("Embedded Factory IRs Integrity Across 5 Cabs", allCabsValid,
                 "All 5 factory stereo IR pairs loaded in memory with valid energy");
}

// =============================================================================
// Test 2: Mono-In to Stereo-Out Convolution Routing
// =============================================================================
void testMonoInStereoOutConvolution() {
    std::cout << "\n--- Test 2: Mono-In -> Stereo-Out Spatial Convolution ---\n";

    constexpr double sampleRate = 48000.0;
    constexpr size_t numSamples = 2048;

    dsp::circuits::RigManager rig;
    rig.prepare(sampleRate, 64);
    rig.setRigPreset(dsp::circuits::RigPreset::AC30Chime);
    rig.setCabBypass(false);

    std::vector<float> inputMono(numSamples);
    for (size_t i = 0; i < numSamples; ++i) {
        const double t = static_cast<double>(i) / sampleRate;
        inputMono[i] = 0.10f * static_cast<float>(std::sin(2.0 * std::numbers::pi * 440.0 * t));
    }

    std::vector<float> outL(numSamples, 0.0f);
    std::vector<float> outR(numSamples, 0.0f);

    rig.processBlockStereo(inputMono.data(), outL.data(), outR.data(), numSamples);

    // Factory cabinets are single manufacturer-curve proxies: one mono response on
    // both channels (no invented second microphone or stereo delay).
    double energyL = 0.0, energyR = 0.0;
    double diffEnergy = 0.0;

    for (size_t i = 512; i < numSamples; ++i) {
        assert(!std::isnan(outL[i]) && !std::isinf(outL[i]));
        assert(!std::isnan(outR[i]) && !std::isinf(outR[i]));

        energyL += outL[i] * outL[i];
        energyR += outR[i] * outR[i];
        diffEnergy += std::abs(outL[i] - outR[i]);
    }

    const bool energyValid = (energyL > 1.0e-5 && energyR > 1.0e-5);
    const bool factoryMono = (diffEnergy == 0.0);

    reportResult("Mono-In to Stereo-Out, factory cabinet mono", energyValid && factoryMono,
                 "Left/right energy > 0, L-R delta = " + std::to_string(diffEnergy));

    // A user-loaded stereo IR still reaches both convolvers separately.
    std::vector<float> irL(256, 0.0f), irR(256, 0.0f);
    irL[0] = 1.0f;
    irR[12] = 0.9f;
    rig.loadStereoCabinetIR(irL.data(), irR.data(), irL.size());
    rig.processBlockStereo(inputMono.data(), outL.data(), outR.data(), numSamples);
    double customDiff = 0.0, customEnergyR = 0.0;
    for (size_t i = 512; i < numSamples; ++i) {
        customDiff += std::abs(outL[i] - outR[i]);
        customEnergyR += outR[i] * outR[i];
    }
    reportResult("Custom stereo IR keeps separate channels", customDiff > 1.0e-4 && customEnergyR > 1.0e-5,
                 "L-R delta = " + std::to_string(customDiff));
}

// =============================================================================
// Test 3: Cab Bypass Stereo Pass-Through
// =============================================================================
void testCabBypassStereoPassThrough() {
    std::cout << "\n--- Test 3: Cab Bypass Stereo Match ---\n";

    constexpr double sampleRate = 48000.0;
    constexpr size_t numSamples = 1024;

    dsp::circuits::RigManager rig;
    rig.prepare(sampleRate, 64);
    rig.setRigPreset(dsp::circuits::RigPreset::JCM800HighGain);
    rig.setCabBypass(true);

    std::vector<float> inputMono(numSamples, 0.1f);
    std::vector<float> outL(numSamples, 0.0f);
    std::vector<float> outR(numSamples, 0.0f);

    rig.processBlockStereo(inputMono.data(), outL.data(), outR.data(), numSamples);

    bool channelsIdentical = true;
    for (size_t i = 256; i < numSamples; ++i) {
        if (std::abs(outL[i] - outR[i]) > 1.0e-6f) {
            channelsIdentical = false;
        }
    }

    reportResult("Cab Bypass Exact L/R Match", channelsIdentical,
                 "Raw line-level poweramp output fed identically to stereo bus");
}

// =============================================================================
// Test 4: Custom WAV IR File Loader
// =============================================================================
void testCustomWavLoader() {
    std::cout << "\n--- Test 4: Custom WAV IR File Loader ---\n";

    // Create a temporary synthetic 16-bit PCM mono WAV file
    const std::string testWavPath = "temp_test_ir.wav";
    {
        std::ofstream wavFile(testWavPath, std::ios::binary);
        assert(wavFile.is_open());

        constexpr uint32_t numSamples = 256;
        constexpr uint16_t numChannels = 1;
        constexpr uint32_t sampleRate = 48000;
        constexpr uint16_t bitsPerSample = 16;
        constexpr uint32_t byteRate = sampleRate * numChannels * (bitsPerSample / 8);
        constexpr uint16_t blockAlign = numChannels * (bitsPerSample / 8);
        constexpr uint32_t dataChunkSize = numSamples * numChannels * (bitsPerSample / 8);
        constexpr uint32_t chunkSize = 36 + dataChunkSize;

        // RIFF Header
        wavFile.write("RIFF", 4);
        wavFile.write(reinterpret_cast<const char*>(&chunkSize), 4);
        wavFile.write("WAVE", 4);

        // fmt Chunk
        wavFile.write("fmt ", 4);
        constexpr uint32_t fmtSubchunkSize = 16;
        constexpr uint16_t audioFormat = 1; // PCM
        wavFile.write(reinterpret_cast<const char*>(&fmtSubchunkSize), 4);
        wavFile.write(reinterpret_cast<const char*>(&audioFormat), 2);
        wavFile.write(reinterpret_cast<const char*>(&numChannels), 2);
        wavFile.write(reinterpret_cast<const char*>(&sampleRate), 4);
        wavFile.write(reinterpret_cast<const char*>(&byteRate), 4);
        wavFile.write(reinterpret_cast<const char*>(&blockAlign), 2);
        wavFile.write(reinterpret_cast<const char*>(&bitsPerSample), 2);

        // data Chunk
        wavFile.write("data", 4);
        wavFile.write(reinterpret_cast<const char*>(&dataChunkSize), 4);

        // Synthetic exponential impulse data
        for (uint32_t i = 0; i < numSamples; ++i) {
            const float val = std::exp(-static_cast<float>(i) * 0.05f);
            const int16_t pcmVal = static_cast<int16_t>(val * 32767.0f);
            wavFile.write(reinterpret_cast<const char*>(&pcmVal), 2);
        }
    }

    // Load with WavLoader
    auto loadedIr = dsp::convolver::WavLoader::loadWav(testWavPath);
    std::remove(testWavPath.c_str());

    const bool loadSuccess = loadedIr.has_value() && (loadedIr->samplesLeft.size() == 256);
    const bool impulseShapeValid = loadSuccess && (std::abs(loadedIr->samplesLeft[0] - 1.0f) < 0.05f);

    reportResult("Custom WAV IR File Parsing & Normalization", loadSuccess && impulseShapeValid,
                 "Parsed 16-bit PCM header, recovered 256 samples, peak normalized = 1.0");
}

} // namespace

int main() {
    std::cout << "====================================================\n";
    std::cout << "  WDF GUITAR RIG - EMBEDDED IRS & STEREO CONVOLUTION\n";
    std::cout << "====================================================\n";

    testEmbeddedCabinetIRs();
    testMonoInStereoOutConvolution();
    testCabBypassStereoPassThrough();
    testCustomWavLoader();

    std::cout << "\n====================================================\n";
    std::cout << "  EMBEDDED IRS SUMMARY: " << g_passedTests << " PASSED, "
              << g_failedTests << " FAILED.\n";
    std::cout << "====================================================\n";

    return (g_failedTests == 0) ? 0 : 1;
}
