#include "dsp/circuits/RigManager.h"

#include <iostream>
#include <fstream>
#include <vector>
#include <string>
#include <chrono>
#include <cmath>
#include <numbers>
#include <cstdint>
#include <algorithm>
#include <iomanip>
#include <array>

namespace {

// ============================================================================
// WAV File Writer (Standard 16-Bit / 24-Bit / 32-Bit Float WAV)
// ============================================================================
enum class WavFormat {
    Pcm16,
    Pcm24,
    Float32
};

struct WavWriter {
    static bool write(const std::string& filename,
                      const std::vector<float>& audio,
                      uint32_t sampleRate,
                      WavFormat format = WavFormat::Pcm24) {
        std::ofstream file(filename, std::ios::binary);
        if (!file.is_open()) {
            std::cerr << "[ERROR] Could not open file for writing: " << filename << "\n";
            return false;
        }

        const uint16_t numChannels = 1;
        uint16_t bitsPerSample = 24;
        uint16_t audioFormat = 1; // 1 = PCM, 3 = IEEE Float

        switch (format) {
            case WavFormat::Pcm16:
                bitsPerSample = 16;
                audioFormat = 1;
                break;
            case WavFormat::Pcm24:
                bitsPerSample = 24;
                audioFormat = 1;
                break;
            case WavFormat::Float32:
                bitsPerSample = 32;
                audioFormat = 3;
                break;
        }

        const uint16_t blockAlign = numChannels * (bitsPerSample / 8);
        const uint32_t byteRate = sampleRate * blockAlign;
        const uint32_t dataSize = static_cast<uint32_t>(audio.size() * blockAlign);
        const uint32_t chunkSize = 36 + dataSize;
        const uint32_t subchunk1Size = 16;

        // --- RIFF Chunk ---
        file.write("RIFF", 4);
        file.write(reinterpret_cast<const char*>(&chunkSize), 4);
        file.write("WAVE", 4);

        // --- fmt Subchunk ---
        file.write("fmt ", 4);
        file.write(reinterpret_cast<const char*>(&subchunk1Size), 4);
        file.write(reinterpret_cast<const char*>(&audioFormat), 2);
        file.write(reinterpret_cast<const char*>(&numChannels), 2);
        file.write(reinterpret_cast<const char*>(&sampleRate), 4);
        file.write(reinterpret_cast<const char*>(&byteRate), 4);
        file.write(reinterpret_cast<const char*>(&blockAlign), 2);
        file.write(reinterpret_cast<const char*>(&bitsPerSample), 2);

        // --- data Subchunk ---
        file.write("data", 4);
        file.write(reinterpret_cast<const char*>(&dataSize), 4);

        // Sample data
        if (format == WavFormat::Pcm16) {
            for (float sample : audio) {
                const float clamped = std::clamp(sample, -1.0f, 1.0f);
                const auto val = static_cast<int16_t>(clamped * 32767.0f);
                file.write(reinterpret_cast<const char*>(&val), 2);
            }
        } else if (format == WavFormat::Pcm24) {
            for (float sample : audio) {
                const float clamped = std::clamp(sample, -1.0f, 1.0f);
                const auto val = static_cast<int32_t>(clamped * 8388607.0f);
                const uint8_t b0 = static_cast<uint8_t>(val & 0xFF);
                const uint8_t b1 = static_cast<uint8_t>((val >> 8) & 0xFF);
                const uint8_t b2 = static_cast<uint8_t>((val >> 16) & 0xFF);
                file.write(reinterpret_cast<const char*>(&b0), 1);
                file.write(reinterpret_cast<const char*>(&b1), 1);
                file.write(reinterpret_cast<const char*>(&b2), 1);
            }
        } else if (format == WavFormat::Float32) {
            for (float sample : audio) {
                file.write(reinterpret_cast<const char*>(&sample), 4);
            }
        }

        return file.good();
    }
};

// ============================================================================
// Synthetic Guitar Powerchord Generator
// ============================================================================
// Generates an authentic 5-second electric guitar powerchord/strum sequence:
// Strings: E2 (82.4 Hz), A2 (110.0 Hz), D3 (146.8 Hz), G3 (196.0 Hz)
// with physical overtones (k1..k6), realistic string decay, and pick attack.
std::vector<float> generateGuitarPowerchordSequence(double sampleRate, double durationSec = 5.0) {
    const size_t totalSamples = static_cast<size_t>(std::round(sampleRate * durationSec));
    std::vector<float> signal(totalSamples, 0.0f);

    struct StringSpec {
        double f0;
        double strumDelaySec;
        float baseAmp;
        double decayRate;
    };

    const std::array<StringSpec, 4> strings = {{
        { 82.4069, 0.000, 0.045f, 0.65 },  // E2 (Low E string)
        { 110.000, 0.012, 0.040f, 0.75 },  // A2 (A string)
        { 146.832, 0.024, 0.035f, 0.85 },  // D3 (D string)
        { 196.000, 0.036, 0.030f, 0.95 }   // G3 (G string)
    }};

    // Harmonic overtone relative amplitudes: k1, k2, k3, k4, k5, k6
    const std::array<float, 6> harmonicAmps = { 1.0f, 0.55f, 0.32f, 0.18f, 0.10f, 0.05f };

    for (const auto& str : strings) {
        const size_t startSample = static_cast<size_t>(std::round(str.strumDelaySec * sampleRate));

        for (size_t n = startSample; n < totalSamples; ++n) {
            const double t = static_cast<double>(n - startSample) / sampleRate;

            // Attack envelope: 2.5ms linear ramp
            const double attackDuration = 0.0025;
            const float envAttack = (t < attackDuration) ? static_cast<float>(t / attackDuration) : 1.0f;

            // String physical decay
            const float envDecay = static_cast<float>(std::exp(-str.decayRate * t));

            // Sum harmonics
            float stringSample = 0.0f;
            for (size_t k = 0; k < harmonicAmps.size(); ++k) {
                const double harmonicNum = static_cast<double>(k + 1);
                const double freq = str.f0 * harmonicNum;
                if (freq >= (sampleRate * 0.48)) break; // Nyquist limit

                // Higher harmonics decay faster
                const double harmonicDecay = std::exp(-str.decayRate * (1.0 + 0.35 * static_cast<double>(k)) * t);
                const double phase = 2.0 * std::numbers::pi * freq * t;
                stringSample += harmonicAmps[k] * static_cast<float>(std::sin(phase) * harmonicDecay);
            }

            // Pick attack click / pluck transient (first 10 ms)
            float pickTransient = 0.0f;
            if (t < 0.010) {
                const double pickPhase = 2.0 * std::numbers::pi * 1850.0 * t;
                const float pickDecay = static_cast<float>(std::exp(-450.0 * t));
                pickTransient = 0.35f * static_cast<float>(std::sin(pickPhase)) * pickDecay;
            }

            signal[n] += (stringSample * envAttack * envDecay + pickTransient) * str.baseAmp;
        }
    }

    return signal;
}

// ============================================================================
// Audio Statistics
// ============================================================================
struct AudioStats {
    float peak = 0.0f;
    float peakDb = -140.0f;
    float rms = 0.0f;
    float rmsDb = -140.0f;
    bool hasNanOrInf = false;
};

AudioStats calculateStats(const std::vector<float>& audio) {
    AudioStats stats;
    if (audio.empty()) return stats;

    double sumSq = 0.0;
    for (float s : audio) {
        if (std::isnan(s) || std::isinf(s)) {
            stats.hasNanOrInf = true;
            continue;
        }
        const float absVal = std::abs(s);
        stats.peak = std::max(stats.peak, absVal);
        sumSq += static_cast<double>(s) * static_cast<double>(s);
    }

    stats.rms = static_cast<float>(std::sqrt(sumSq / static_cast<double>(audio.size())));

    if (stats.peak > 1e-6f) {
        stats.peakDb = 20.0f * std::log10(stats.peak);
    }
    if (stats.rms > 1e-6f) {
        stats.rmsDb = 20.0f * std::log10(stats.rms);
    }

    return stats;
}

struct PresetConfig {
    dsp::circuits::RigPreset preset;
    std::string name;
    std::string filename;
    std::string description;
};

} // anonymous namespace

int main(int argc, char* argv[]) {
    std::cout << "================================================================================\n";
    std::cout << "  VINTAMPED - AUDIO DEMO RENDERER (C++20 / AVX2)\n";
    std::cout << "================================================================================\n";

    constexpr double sampleRate = 48000.0;
    constexpr double durationSec = 5.0;
    constexpr size_t blockSize = 64;

    std::string outputDir = ".";
    if (argc > 1) {
        outputDir = argv[1];
    }

    // 1. Generate Input Test Signal
    std::cout << "[1/3] Generating 5.0s Guitar Powerchord (E2, A2, D3, G3 + Harmonics)...\n";
    const auto drySignal = generateGuitarPowerchordSequence(sampleRate, durationSec);
    const auto dryStats = calculateStats(drySignal);

    std::cout << "      Dry Input: Peak = " << std::fixed << std::setprecision(4) << dryStats.peak
              << " (" << std::setprecision(2) << dryStats.peakDb << " dBFS)"
              << ", RMS = " << dryStats.rms
              << " (" << dryStats.rmsDb << " dBFS)\n\n";

    // 2. Define Rig Presets
    const std::array<PresetConfig, 13> presets = {{
        {
            dsp::circuits::RigPreset::BritKT66_62,
            "Brit KT66 Tremolo '62 (KT66 + GZ34)",
            "output_brit_kt66_62.wav",
            "Rich creamy tube overdrive with dynamic GZ34 rectifier sag and KT66 warmth"
        },
        {
            dsp::circuits::RigPreset::Tweed59,
            "Tweed '59 4x10 5F6-A (6L6 Push-Pull)",
            "output_tweed59.wav",
            "Organic touch-sensitive crunch with natural cathode-follower dynamics and 6L6 punch"
        },
        {
            dsp::circuits::RigPreset::Blackface65,
            "Blackface '65 Reverb AB763 (6V6 + Bright Cap)",
            "output_blackface65.wav",
            "Pristine glassy clean headroom with 120pF bright-cap sparkle and tight 6V6 response"
        },
        {
            dsp::circuits::RigPreset::BritLeadHighGain,
            "Brit Lead '81 (10k Cold Clipper + EL34)",
            "output_brit_lead.wav",
            "Aggressive high-gain crunch, asymmetric cold-clipper bite, and stiff EL34 power delivery"
        },
        {
            dsp::circuits::RigPreset::ClassA30Chime,
            "Class-A 30 Treble '63 (Class-A EL84 + Zero-NFB)",
            "output_class_a30.wav",
            "Signature British harmonic chime, open zero-NFB dynamics, and passive Cut control"
        },
        {
            dsp::circuits::RigPreset::ClassA15EF86,
            "Class-A 15 '60 (EF86 + 2x EL84 + EZ81)",
            "output_class_a15.wav",
            "EF86 pentode preamp into a cathode-biased EL84 pair, no negative feedback"
        },
        {
            dsp::circuits::RigPreset::BritEL34_69,
            "Brit EL34 '69 (1959: 4x ECC83 + 4x EL34, no master)",
            "output_brit_el34.wav",
            "Non-master-volume British lead: bright High Treble channel, cathode follower tone stack, fixed-bias EL34 quartet"
        },
        {
            dsp::circuits::RigPreset::Tweed57_1x12,
            "Tweed '57 1x12 (12AY7 + 2x 6V6 + 5Y3)",
            "output_tweed_1x12.wav",
            "Two-channel tweed with interactive volumes, cathode-biased 6V6 pair, no negative feedback"
        },
        {
            dsp::circuits::RigPreset::Blackface65_1x10,
            "Blackface '65 1x10 (4x 12AX7 + 12AT7 + 2x 6V6 + 5U4GB)",
            "output_blackface_1x10.wav",
            "Single-channel blackface with spring reverb and bias-vary tremolo, fixed-bias 6V6 pair, light negative feedback"
        },
        {
            dsp::circuits::RigPreset::Blackface65_2x12,
            "Blackface '65 2x12 (5x 12AX7 + 2x 12AT7 + 4x 6L6GC + silicon rectifier)",
            "output_blackface_2x12.wav",
            "Two-channel blackface with MIDDLE and BRIGHT, spring reverb and opto vibrato, fixed-bias 6L6GC quartet, 820R feedback"
        },
        {
            dsp::circuits::RigPreset::SolidState85_1x10,
            "Solid State '85 1x10 (op-amp preamp + discrete 25 W power amp)",
            "output_solid_state_1x10.wav",
            "Solid-state reverb combo: op-amp gain stage, active EQ, diode clipper, spring reverb, class AB transistor power amp"
        },
        {
            dsp::circuits::RigPreset::BritKT66_65,
            "Brit KT66 '65 Head (3x ECC83 + 2x KT66 + GZ34, no master)",
            "output_brit_kt66_head.wav",
            "Two-channel British head without tremolo: cathode follower tone stack, fixed-bias KT66 pair, GZ34 rectifier"
        },
        {
            dsp::circuits::RigPreset::BritGraphic120_72,
            "Brit Graphic 120 '72 (2x ECC83 + 4x EL34, no master)",
            "output_brit_graphic.wav",
            "One-channel head: tone network after the first stage, six-position F.A.C., BOOST in the feedback stage, cathodyne"
        }
    }};

    // 3. Render all presets
    std::cout << "[2/3] Processing audio through all 8 Rig Presets...\n";
    std::cout << std::string(80, '-') << "\n";

    dsp::circuits::RigManager rig;
    rig.prepare(sampleRate, blockSize);

    int renderedCount = 0;

    for (size_t p = 0; p < presets.size(); ++p) {
        const auto& item = presets[p];
        const std::string outPath = (outputDir == "." || outputDir.empty())
                                        ? item.filename
                                        : (outputDir + "/" + item.filename);

        std::cout << "[" << (p + 1) << "/5] " << item.name << "\n";
        std::cout << "      Profile: " << item.description << "\n";

        // Setup preset and reset buffers
        rig.prepare(sampleRate, blockSize);
        rig.setRigPreset(item.preset);

        std::vector<float> processed(drySignal.size());
        const size_t totalSamples = drySignal.size();

        const auto start = std::chrono::high_resolution_clock::now();

        // Process block by block for optimal cache performance
        for (size_t offset = 0; offset < totalSamples; offset += blockSize) {
            const size_t chunk = std::min(blockSize, totalSamples - offset);
            rig.processBlock(drySignal.data() + offset, processed.data() + offset, chunk);
        }

        const auto end = std::chrono::high_resolution_clock::now();
        const double renderMs = std::chrono::duration<double, std::milli>(end - start).count();
        const double audioMs = durationSec * 1000.0;
        const double realtimeSpeedup = audioMs / std::max(0.001, renderMs);

        // Stats of raw physical acoustic pressure
        const auto rawStats = calculateStats(processed);

        if (rawStats.hasNanOrInf) {
            std::cerr << "      [FAIL] Audio contains NaN or Inf values!\n";
        } else {
            // Normalize to target peak -1.0 dBFS (0.89125 linear) for clean WAV export
            constexpr float targetPeak = 0.89125f;
            const float normFactor = (rawStats.peak > 1e-6f) ? (targetPeak / rawStats.peak) : 1.0f;

            std::vector<float> normalizedAudio(processed.size());
            for (size_t i = 0; i < processed.size(); ++i) {
                normalizedAudio[i] = processed[i] * normFactor;
            }

            const auto normStats = calculateStats(normalizedAudio);

            std::cout << "      Render Time: " << std::fixed << std::setprecision(2) << renderMs << " ms"
                      << " (" << realtimeSpeedup << "x Realtime Speedup)\n";
            std::cout << "      Raw Signal:  Peak = " << std::setprecision(4) << rawStats.peak
                      << ", RMS = " << rawStats.rms << "\n";
            std::cout << "      WAV Export:  Peak = " << std::setprecision(4) << normStats.peak
                      << " (" << std::setprecision(2) << normStats.peakDb << " dBFS)"
                      << ", RMS = " << normStats.rms
                      << " (" << normStats.rmsDb << " dBFS)\n";

            // Write 24-bit PCM WAV
            const bool writeOk = WavWriter::write(outPath, normalizedAudio, static_cast<uint32_t>(sampleRate), WavFormat::Pcm24);
            if (writeOk) {
                std::cout << "      [SUCCESS] Saved: " << outPath << " (24-bit PCM, " << (sampleRate / 1000.0) << " kHz)\n";
                ++renderedCount;
            } else {
                std::cerr << "      [FAIL] Could not write WAV to: " << outPath << "\n";
            }
        }
        std::cout << std::string(80, '-') << "\n";
    }

    // 4. Final Summary
    std::cout << "\n[3/3] Audio Demo Rendering Completed: " << renderedCount << "/5 WAV files successfully written.\n";
    std::cout << "================================================================================\n";

    return (renderedCount == 5) ? 0 : 1;
}
