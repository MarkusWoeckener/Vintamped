#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <optional>
#include <string>
#include <vector>

namespace dsp::convolver {

/**
 * @brief Decoded audio buffer container for loaded WAV impulse responses.
 */
struct LoadedAudioData {
    std::vector<float> samplesLeft;
    std::vector<float> samplesRight;
    uint32_t sampleRate = 48000;
    uint16_t numChannels = 1;
};

/**
 * @brief Zero-dependency, pure C++20 RIFF/WAVE file parser.
 * 
 * Supports:
 *   - 16-bit, 24-bit, 32-bit integer PCM (format 1)
 *   - 32-bit IEEE float (format 3)
 *   - Mono and Stereo files
 *   - Automatic chunk skipping (handles metadata/LIST/ID3/bext chunks)
 *   - Peak normalization
 */
class WavLoader {
public:
    static std::optional<LoadedAudioData> loadWav(const std::string& filePath, bool normalize = true) {
        std::ifstream file(filePath, std::ios::binary);
        if (!file.is_open()) {
            return std::nullopt;
        }

        // 1. Read RIFF header
        char riffHeader[12];
        if (!file.read(riffHeader, 12) || std::strncmp(riffHeader, "RIFF", 4) != 0 || std::strncmp(riffHeader + 8, "WAVE", 4) != 0) {
            return std::nullopt;
        }

        uint16_t audioFormat = 0;
        uint16_t numChannels = 0;
        uint32_t sampleRate = 0;
        uint16_t bitsPerSample = 0;
        bool foundFmt = false;
        bool foundData = false;
        uint32_t dataSize = 0;

        // 2. Parse chunks sequentially
        while (file.good() && (!foundFmt || !foundData)) {
            char chunkId[4];
            uint32_t chunkSize = 0;

            if (!file.read(chunkId, 4) || !file.read(reinterpret_cast<char*>(&chunkSize), 4)) {
                break;
            }

            if (std::strncmp(chunkId, "fmt ", 4) == 0) {
                if (chunkSize < 16) return std::nullopt;

                char fmtBuffer[16];
                if (!file.read(fmtBuffer, 16)) return std::nullopt;

                std::memcpy(&audioFormat, fmtBuffer + 0, 2);
                std::memcpy(&numChannels, fmtBuffer + 2, 2);
                std::memcpy(&sampleRate, fmtBuffer + 4, 4);
                std::memcpy(&bitsPerSample, fmtBuffer + 14, 2);

                if (chunkSize > 16) {
                    file.seekg(chunkSize - 16, std::ios::cur);
                }
                foundFmt = true;
            } else if (std::strncmp(chunkId, "data", 4) == 0) {
                dataSize = chunkSize;
                foundData = true;
                break;
            } else {
                // Skip unknown chunk
                file.seekg(chunkSize, std::ios::cur);
            }
        }

        if (!foundFmt || !foundData || numChannels == 0 || sampleRate == 0) {
            return std::nullopt;
        }

        if (audioFormat != 1 && audioFormat != 3) {
            return std::nullopt; // Only PCM (1) and IEEE Float (3) supported
        }

        const size_t bytesPerSample = bitsPerSample / 8;
        if (bytesPerSample == 0) return std::nullopt;

        const size_t totalSamples = dataSize / (bytesPerSample * numChannels);
        if (totalSamples == 0) return std::nullopt;

        LoadedAudioData result;
        result.sampleRate = sampleRate;
        result.numChannels = numChannels;
        result.samplesLeft.resize(totalSamples, 0.0f);
        if (numChannels > 1) {
            result.samplesRight.resize(totalSamples, 0.0f);
        }

        std::vector<uint8_t> rawData(dataSize);
        if (!file.read(reinterpret_cast<char*>(rawData.data()), dataSize)) {
            return std::nullopt;
        }

        const uint8_t* ptr = rawData.data();

        for (size_t i = 0; i < totalSamples; ++i) {
            for (uint16_t ch = 0; ch < numChannels; ++ch) {
                float sampleVal = 0.0f;

                if (audioFormat == 1) { // PCM Integer
                    if (bitsPerSample == 16) {
                        int16_t raw;
                        std::memcpy(&raw, ptr, 2);
                        sampleVal = static_cast<float>(raw) / 32768.0f;
                        ptr += 2;
                    } else if (bitsPerSample == 24) {
                        int32_t raw = (static_cast<int32_t>(ptr[0]) << 8) |
                                      (static_cast<int32_t>(ptr[1]) << 16) |
                                      (static_cast<int32_t>(static_cast<int8_t>(ptr[2])) << 24);
                        sampleVal = static_cast<float>(raw) / 2147483648.0f;
                        ptr += 3;
                    } else if (bitsPerSample == 32) {
                        int32_t raw;
                        std::memcpy(&raw, ptr, 4);
                        sampleVal = static_cast<float>(raw) / 2147483648.0f;
                        ptr += 4;
                    }
                } else if (audioFormat == 3 && bitsPerSample == 32) { // IEEE Float
                    std::memcpy(&sampleVal, ptr, 4);
                    ptr += 4;
                }

                if (ch == 0) {
                    result.samplesLeft[i] = sampleVal;
                } else if (ch == 1) {
                    result.samplesRight[i] = sampleVal;
                }
            }
        }

        // If mono file, copy Left to Right for stereo convenience
        if (numChannels == 1) {
            result.samplesRight = result.samplesLeft;
        }

        if (normalize) {
            float maxPeak = 0.0f;
            for (float s : result.samplesLeft) maxPeak = std::max(maxPeak, std::abs(s));
            for (float s : result.samplesRight) maxPeak = std::max(maxPeak, std::abs(s));

            if (maxPeak > 1.0e-6f) {
                const float invPeak = 1.0f / maxPeak;
                for (float& s : result.samplesLeft) s *= invPeak;
                for (float& s : result.samplesRight) s *= invPeak;
            }
        }

        return result;
    }
};

} // namespace dsp::convolver
