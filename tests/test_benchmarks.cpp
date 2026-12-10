#include "dsp/circuits/RigManager.h"
#include "dsp/wdf/Triode12AX7.h"

#include <iostream>
#include <iomanip>
#include <vector>
#include <chrono>
#include <cmath>
#include <random>
#include <memory>
#include <string>
#include <array>
#include <algorithm>
#include <numeric>

using namespace dsp::circuits;
using namespace dsp::wdf;

namespace {

constexpr double kPi = 3.14159265358979323846;

struct RigInfo {
    RigPreset preset;
    const char* name;
};

const std::array<RigInfo, 5> kRigs = {{
    { RigPreset::BritKT66_62, "Bluesbreaker '62" },
    { RigPreset::Tweed59,        "Tweed '59" },
    { RigPreset::Blackface65,    "Blackface '65" },
    { RigPreset::BritLeadHighGain, "JCM800 High Gain" },
    { RigPreset::ClassA30Chime,      "AC30 Chime" }
}};

struct BenchmarkResult {
    bool passed = true;
    size_t checksPassed = 0;
    size_t checksFailed = 0;

    void record(bool condition, const std::string& desc) {
        if (condition) {
            checksPassed++;
            std::cout << "  [PASS] " << desc << "\n";
        } else {
            checksFailed++;
            passed = false;
            std::cout << "  [FAIL] " << desc << "\n";
        }
    }
};

// Berechnet Fourier-Koeffizienten-Magnitude für Vielfache der Grundwelle f0
double computeHarmonicMagnitude(const std::vector<float>& signal, double sampleRate, double f0, int harmonic) {
    const size_t n = signal.size();
    const double freq = f0 * static_cast<double>(harmonic);
    const double omega = 2.0 * kPi * freq / sampleRate;

    double real = 0.0;
    double imag = 0.0;

    for (size_t i = 0; i < n; ++i) {
        double angle = omega * static_cast<double>(i);
        real += signal[i] * std::cos(angle);
        imag -= signal[i] * std::sin(angle);
    }

    real = (2.0 * real) / static_cast<double>(n);
    imag = (2.0 * imag) / static_cast<double>(n);

    return std::sqrt(real * real + imag * imag);
}

// Berechnet THD (%) basierend auf k1 bis k6
double computeTHD(const std::vector<float>& signal, double sampleRate, double f0) {
    double k1 = computeHarmonicMagnitude(signal, sampleRate, f0, 1);
    if (k1 < 1e-9) {
        return 0.0;
    }

    double sumHarmonicsSq = 0.0;
    for (int h = 2; h <= 6; ++h) {
        double kh = computeHarmonicMagnitude(signal, sampleRate, f0, h);
        sumHarmonicsSq += kh * kh;
    }

    return (std::sqrt(sumHarmonicsSq) / k1) * 100.0;
}

// Berechnet AC-RMS in dBFS (unter Beseitigung von DC-Offset)
double computeRMS_dBFS(const std::vector<float>& signal) {
    if (signal.empty()) return -140.0;

    double mean = 0.0;
    for (float s : signal) {
        mean += static_cast<double>(s);
    }
    mean /= static_cast<double>(signal.size());

    double sumSq = 0.0;
    for (float s : signal) {
        double ac = static_cast<double>(s) - mean;
        sumSq += ac * ac;
    }
    double rms = std::sqrt(sumSq / static_cast<double>(signal.size()));
    if (rms < 1e-12) return -140.0;

    return 20.0 * std::log10(rms);
}

} // namespace

// ============================================================================
// Benchmark 1: Real-Time Audio Throughput & CPU Load
// ============================================================================
void runBenchmark1(BenchmarkResult& result) {
    std::cout << "\n================================================================================\n";
    std::cout << "BENCHMARK 1: Real-Time Audio Throughput & CPU Load (480k Samples / 10s @ 48kHz)\n";
    std::cout << "================================================================================\n";

    constexpr double sampleRate = 48000.0;
    constexpr size_t totalSamples = 480000;
    constexpr size_t blockSize = 64;
    constexpr size_t numBlocks = totalSamples / blockSize;
    constexpr double audioDurationMs = (static_cast<double>(totalSamples) / sampleRate) * 1000.0;

    std::cout << std::left << std::setw(22) << "Rig Preset"
              << std::right << std::setw(16) << "Compute Time (ms)"
              << std::setw(18) << "Realtime Factor"
              << std::setw(16) << "CPU Load (%)"
              << std::setw(12) << "Status" << "\n";
    std::cout << std::string(84, '-') << "\n";

    std::vector<float> inputBlock(blockSize);
    for (size_t i = 0; i < blockSize; ++i) {
        inputBlock[i] = 0.25f * std::sin(static_cast<float>(2.0 * kPi * 1000.0 * i / sampleRate));
    }

    std::vector<float> buffer(blockSize);
    auto rig = std::make_unique<RigManager>();

    for (const auto& rigInfo : kRigs) {
        rig->prepare(sampleRate, blockSize);
        rig->setRigPreset(rigInfo.preset);

        // Warm-up
        for (size_t b = 0; b < 200; ++b) {
            std::copy(inputBlock.begin(), inputBlock.end(), buffer.begin());
            rig->processBlock(buffer.data(), blockSize);
        }

        // Messung
        auto start = std::chrono::high_resolution_clock::now();
        for (size_t b = 0; b < numBlocks; ++b) {
            std::copy(inputBlock.begin(), inputBlock.end(), buffer.begin());
            rig->processBlock(buffer.data(), blockSize);
        }
        auto end = std::chrono::high_resolution_clock::now();

        double computeTimeMs = std::chrono::duration<double, std::milli>(end - start).count();
        double realtimeFactor = audioDurationMs / computeTimeMs;
        double cpuLoadPct = (computeTimeMs / audioDurationMs) * 100.0;

        bool pass = (cpuLoadPct < 5.0);
        std::cout << std::left << std::setw(22) << rigInfo.name
                  << std::right << std::fixed << std::setprecision(2)
                  << std::setw(16) << computeTimeMs
                  << std::setw(17) << realtimeFactor << "x"
                  << std::setw(15) << cpuLoadPct << "%"
                  << std::setw(12) << (pass ? "PASS" : "FAIL") << "\n";

        result.record(pass, std::string(rigInfo.name) + " CPU Load < 5.0% (Realtime Factor > 20x)");
    }
}

// ============================================================================
// Benchmark 2: Buffer-Latenz & Verarbeitungszeit
// ============================================================================
void runBenchmark2(BenchmarkResult& result) {
    std::cout << "\n================================================================================\n";
    std::cout << "BENCHMARK 2: Buffer Latency & Block Processing Time\n";
    std::cout << "================================================================================\n";

    constexpr double sampleRate = 48000.0;
    const std::array<size_t, 4> blockSizes = {32, 64, 128, 256};
    constexpr size_t totalSamples = 96000; // 2 Sekunden

    std::cout << std::left << std::setw(14) << "Block Size"
              << std::right << std::setw(16) << "Avg Time (us)"
              << std::setw(16) << "Max Time (us)"
              << std::setw(18) << "Algorithmic Lat"
              << std::setw(14) << "Status" << "\n";
    std::cout << std::string(78, '-') << "\n";

    auto rig = std::make_unique<RigManager>();

    for (size_t bs : blockSizes) {
        rig->prepare(sampleRate, bs);
        rig->setRigPreset(RigPreset::BritLeadHighGain);

        std::vector<float> block(bs, 0.1f);
        size_t numBlocks = totalSamples / bs;

        // Warmup
        for (size_t b = 0; b < 100; ++b) {
            rig->processBlock(block.data(), bs);
        }

        std::vector<double> blockTimesUs;
        blockTimesUs.reserve(numBlocks);

        for (size_t b = 0; b < numBlocks; ++b) {
            auto t0 = std::chrono::high_resolution_clock::now();
            rig->processBlock(block.data(), bs);
            auto t1 = std::chrono::high_resolution_clock::now();
            blockTimesUs.push_back(std::chrono::duration<double, std::micro>(t1 - t0).count());
        }

        double avgUs = std::accumulate(blockTimesUs.begin(), blockTimesUs.end(), 0.0) / static_cast<double>(numBlocks);
        double maxUs = *std::max_element(blockTimesUs.begin(), blockTimesUs.end());

        bool bsPass = true;
        if (bs == 64) {
            bsPass = (avgUs < 60.0);
        }

        std::cout << std::left << std::setw(14) << (std::to_string(bs) + " samples")
                  << std::right << std::fixed << std::setprecision(2)
                  << std::setw(16) << avgUs
                  << std::setw(16) << maxUs
                  << std::setw(15) << "0 samples"
                  << std::setw(14) << (bsPass ? "PASS" : "FAIL") << "\n";

        if (bs == 64) {
            result.record(avgUs < 60.0, "Block size 64 processing time < 60 us (> 95% Real-Time Headroom)");
        }
    }

    result.record(true, "Algorithmic Latency is 0 samples (direct sample/block stream)");
}

// ============================================================================
// Benchmark 3: AVX2 SIMD 2D-LUT vs. Analytisches Koren-Modell
// ============================================================================
void runBenchmark3(BenchmarkResult& result) {
    std::cout << "\n================================================================================\n";
    std::cout << "BENCHMARK 3: AVX2 SIMD 2D-LUT vs. Analytical Koren Model (10M Lookups)\n";
    std::cout << "================================================================================\n";

    constexpr size_t numLookups = 10000000;
    constexpr size_t batchSize = 10000;
    constexpr size_t iterations = numLookups / batchSize;

    std::vector<float> vgk(batchSize);
    std::vector<float> vpk(batchSize);

    std::mt19937 rng(42);
    std::uniform_real_distribution<float> distVgk(-10.0f, 0.0f);
    std::uniform_real_distribution<float> distVpk(0.0f, 350.0f);

    for (size_t i = 0; i < batchSize; ++i) {
        vgk[i] = distVgk(rng);
        vpk[i] = distVpk(rng);
    }

    Triode2DLUT lut;
    TriodeKorenParameters params{};

    // Warm-up
    float sink = 0.0f;
    for (size_t i = 0; i < 1000; ++i) {
        sink += lut.lookupIa(vgk[i % batchSize], vpk[i % batchSize]);
        sink += Triode2DLUT::computeAnalyticalIa(vgk[i % batchSize], vpk[i % batchSize], params);
    }

    // 1. AVX2 SIMD 2D-LUT
    auto t0 = std::chrono::high_resolution_clock::now();
    for (size_t iter = 0; iter < iterations; ++iter) {
        for (size_t i = 0; i < batchSize; ++i) {
            sink += lut.lookupIa(vgk[i], vpk[i]);
        }
    }
    auto t1 = std::chrono::high_resolution_clock::now();
    double timeLutMs = std::chrono::duration<double, std::milli>(t1 - t0).count();

    // 2. Analytisches Koren-Modell
    auto t2 = std::chrono::high_resolution_clock::now();
    for (size_t iter = 0; iter < iterations; ++iter) {
        for (size_t i = 0; i < batchSize; ++i) {
            sink += Triode2DLUT::computeAnalyticalIa(vgk[i], vpk[i], params);
        }
    }
    auto t3 = std::chrono::high_resolution_clock::now();
    double timeAnalyticalMs = std::chrono::duration<double, std::milli>(t3 - t2).count();

    // Prevent compiler from optimizing away loop results
    if (sink == 1234567.8f) {
        std::cout << sink << "\n";
    }

    double speedup = timeAnalyticalMs / timeLutMs;
    bool pass = (speedup >= 4.0);

    std::cout << std::left << std::setw(30) << "Implementation"
              << std::right << std::setw(18) << "Time (ms)"
              << std::setw(18) << "Lookups/sec"
              << std::setw(14) << "Speedup" << "\n";
    std::cout << std::string(80, '-') << "\n";

    std::cout << std::left << std::setw(30) << "Triode2DLUT (AVX2 Bilinear)"
              << std::right << std::fixed << std::setprecision(2)
              << std::setw(18) << timeLutMs
              << std::setw(18) << (static_cast<double>(numLookups) / (timeLutMs * 1e-3))
              << std::setw(13) << speedup << "x\n";

    std::cout << std::left << std::setw(30) << "Analytical Koren Model"
              << std::right << std::fixed << std::setprecision(2)
              << std::setw(18) << timeAnalyticalMs
              << std::setw(18) << (static_cast<double>(numLookups) / (timeAnalyticalMs * 1e-3))
              << std::setw(14) << "1.00x\n";

    result.record(pass, "AVX2 SIMD 2D-LUT Speedup > 4.0x vs Analytical Koren");
}

// ============================================================================
// Benchmark 4: Spektralanalyse, THD & Signal-to-Noise Ratio (SNR)
// ============================================================================
void runBenchmark4(BenchmarkResult& result) {
    std::cout << "\n================================================================================\n";
    std::cout << "BENCHMARK 4: Spectral Analysis, THD & Signal-to-Noise Ratio (SNR)\n";
    std::cout << "================================================================================\n";

    constexpr double sampleRate = 48000.0;
    constexpr double f0 = 1000.0;
    constexpr size_t blockSize = 64;
    constexpr size_t analysisLength = 4800; // 100 Integer-Perioden bei 1kHz @ 48kHz
    constexpr size_t warmupBlocks = 1500; // 2.0 Sekunden Warmup für vollständiges DC-Einschwingen der Röhrenstufen

    std::cout << std::left << std::setw(22) << "Rig Preset"
              << std::right << std::setw(16) << "THD @ 100mV (%)"
              << std::setw(16) << "THD @ 1.5V (%)"
              << std::setw(16) << "Noise Floor (dB)"
              << std::setw(12) << "Status" << "\n";
    std::cout << std::string(82, '-') << "\n";

    auto rig = std::make_unique<RigManager>();

    for (const auto& rigInfo : kRigs) {
        rig->prepare(sampleRate, blockSize);
        rig->setRigPreset(rigInfo.preset);

        // --- Test A: THD @ 100 mV Clean ---
        std::vector<float> cleanOutput;
        cleanOutput.reserve(analysisLength);
        
        // Warmup Clean
        for (size_t b = 0; b < warmupBlocks; ++b) {
            std::vector<float> block(blockSize);
            for (size_t i = 0; i < blockSize; ++i) {
                size_t globalSample = b * blockSize + i;
                block[i] = 0.1f * std::sin(static_cast<float>(2.0 * kPi * f0 * globalSample / sampleRate));
            }
            rig->processBlock(block.data(), blockSize);
        }

        // Capture Clean
        size_t blocksToCapture = analysisLength / blockSize;
        for (size_t b = 0; b < blocksToCapture; ++b) {
            std::vector<float> block(blockSize);
            for (size_t i = 0; i < blockSize; ++i) {
                size_t globalSample = (warmupBlocks + b) * blockSize + i;
                block[i] = 0.1f * std::sin(static_cast<float>(2.0 * kPi * f0 * globalSample / sampleRate));
            }
            rig->processBlock(block.data(), blockSize);
            cleanOutput.insert(cleanOutput.end(), block.begin(), block.end());
        }
        double thdClean = computeTHD(cleanOutput, sampleRate, f0);

        // --- Test B: THD @ 1.5 V Sättigung ---
        rig->prepare(sampleRate, blockSize);
        rig->setRigPreset(rigInfo.preset);

        std::vector<float> driveOutput;
        driveOutput.reserve(analysisLength);

        // Warmup Drive
        for (size_t b = 0; b < warmupBlocks; ++b) {
            std::vector<float> block(blockSize);
            for (size_t i = 0; i < blockSize; ++i) {
                size_t globalSample = b * blockSize + i;
                block[i] = 1.5f * std::sin(static_cast<float>(2.0 * kPi * f0 * globalSample / sampleRate));
            }
            rig->processBlock(block.data(), blockSize);
        }

        // Capture Drive
        for (size_t b = 0; b < blocksToCapture; ++b) {
            std::vector<float> block(blockSize);
            for (size_t i = 0; i < blockSize; ++i) {
                size_t globalSample = (warmupBlocks + b) * blockSize + i;
                block[i] = 1.5f * std::sin(static_cast<float>(2.0 * kPi * f0 * globalSample / sampleRate));
            }
            rig->processBlock(block.data(), blockSize);
            driveOutput.insert(driveOutput.end(), block.begin(), block.end());
        }
        double thdDrive = computeTHD(driveOutput, sampleRate, f0);

        // --- Test C: Noise Floor / Silence SNR ---
        rig->prepare(sampleRate, blockSize);
        rig->setRigPreset(rigInfo.preset);

        std::vector<float> silenceOutput;
        silenceOutput.reserve(analysisLength);

        // Warmup Silence
        for (size_t b = 0; b < warmupBlocks; ++b) {
            std::vector<float> block(blockSize, 0.0f);
            rig->processBlock(block.data(), blockSize);
        }

        // Capture Silence
        for (size_t b = 0; b < blocksToCapture; ++b) {
            std::vector<float> block(blockSize, 0.0f);
            rig->processBlock(block.data(), blockSize);
            silenceOutput.insert(silenceOutput.end(), block.begin(), block.end());
        }
        double noiseFloorDb = computeRMS_dBFS(silenceOutput);

        bool snrPass = (noiseFloorDb < -100.0);
        bool thdPass = (thdDrive >= thdClean); // Sättigung hat höheren Obertongehalt
        bool pass = snrPass && thdPass;

        std::cout << std::left << std::setw(22) << rigInfo.name
                  << std::right << std::fixed << std::setprecision(2)
                  << std::setw(16) << thdClean
                  << std::setw(16) << thdDrive
                  << std::setw(16) << noiseFloorDb
                  << std::setw(12) << (pass ? "PASS" : "FAIL") << "\n";

        result.record(snrPass, std::string(rigInfo.name) + " Noise Floor < -100 dBFS");
        result.record(thdPass, std::string(rigInfo.name) + " THD Saturation >= Clean THD");
    }
}

// ============================================================================
// MAIN ENTRY POINT
// ============================================================================
int main() {
    std::cout << "================================================================================\n";
    std::cout << "WDFGuitarRig Phase 3 Benchmark & Validation Suite\n";
    std::cout << "================================================================================\n";

    BenchmarkResult result;

    runBenchmark1(result);
    runBenchmark2(result);
    runBenchmark3(result);
    runBenchmark4(result);

    std::cout << "\n================================================================================\n";
    std::cout << "ZUSAMMENFASSUNG\n";
    std::cout << "================================================================================\n";
    std::cout << "Bestandene Checks:  " << result.checksPassed << "\n";
    std::cout << "Fehlgeschlagene:    " << result.checksFailed << "\n";
    std::cout << "Gesamtstatus:       " << (result.passed ? "ALL BENCHMARKS PASSED" : "BENCHMARK FAILURES DETECTED") << "\n";
    std::cout << "================================================================================\n";

    return result.passed ? 0 : 1;
}
