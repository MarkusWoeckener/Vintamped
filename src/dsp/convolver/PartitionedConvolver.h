#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <numbers>
#include <vector>

#if defined(__AVX2__) || (defined(_MSVC_LANG) && defined(__AVX2__))
#include <immintrin.h>
#define WDF_USE_AVX2 1
#else
#define WDF_USE_AVX2 0
#endif

namespace dsp::convolver {

/**
 * @brief High-performance, allocation-free Power-of-2 Complex FFT / IFFT (Cooley-Tukey Radix-2).
 */
template <size_t N>
class FastFFT {
public:
    static_assert((N & (N - 1)) == 0 && N >= 4, "FFT size N must be a power of 2 >= 4");

    FastFFT() noexcept {
        initTables();
    }

    /**
     * @brief Forward Complex FFT: X[k] = sum_{n=0}^{N-1} x[n] * exp(-j * 2 * pi * k * n / N)
     */
    void forward(const float* inReal, const float* inImag, float* outReal, float* outImag) const noexcept {
        transform<false>(inReal, inImag, outReal, outImag);
    }

    /**
     * @brief Inverse Complex FFT: x[n] = (1/N) * sum_{k=0}^{N-1} X[k] * exp(+j * 2 * pi * k * n / N)
     */
    void inverse(const float* inReal, const float* inImag, float* outReal, float* outImag) const noexcept {
        transform<true>(inReal, inImag, outReal, outImag);
    }

private:
    template <bool Inverse>
    void transform(const float* inReal, const float* inImag, float* outReal, float* outImag) const noexcept {
        // 1. Bit-reversal permutation
        if (inImag != nullptr) {
            for (size_t i = 0; i < N; ++i) {
                const size_t rev = bitRevTable_[i];
                outReal[i] = inReal[rev];
                outImag[i] = inImag[rev];
            }
        } else {
            for (size_t i = 0; i < N; ++i) {
                outReal[i] = inReal[bitRevTable_[i]];
                outImag[i] = 0.0f;
            }
        }

        // 2. Stage len=2 (halfLen=1, W=1)
        for (size_t i = 0; i < N; i += 2) {
            const float uR = outReal[i], uI = outImag[i];
            const float vR = outReal[i + 1], vI = outImag[i + 1];
            outReal[i]     = uR + vR;
            outImag[i]     = uI + vI;
            outReal[i + 1] = uR - vR;
            outImag[i + 1] = uI - vI;
        }

        // 3. Stage len=4 (halfLen=2, W_4^0 = 1, W_4^1 = -/+j)
        for (size_t i = 0; i < N; i += 4) {
            const float u0R = outReal[i], u0I = outImag[i];
            const float v0R = outReal[i + 2], v0I = outImag[i + 2];
            outReal[i]     = u0R + v0R;
            outImag[i]     = u0I + v0I;
            outReal[i + 2] = u0R - v0R;
            outImag[i + 2] = u0I - v0I;

            const float u1R = outReal[i + 1], u1I = outImag[i + 1];
            const float v1R = outReal[i + 3], v1I = outImag[i + 3];
            const float t1R = Inverse ? -v1I : v1I;
            const float t1I = Inverse ? v1R : -v1R;
            outReal[i + 1] = u1R + t1R;
            outImag[i + 1] = u1I + t1I;
            outReal[i + 3] = u1R - t1R;
            outImag[i + 3] = u1I - t1I;
        }

        // 4. Stage len=8 (halfLen=4)
        if constexpr (N >= 8) {
            const float* cos4 = stageCos_.data() + 4;
            const float* sin4 = (Inverse ? stageSin_.data() : stageNegSin_.data()) + 4;
#if WDF_USE_AVX2
            const __m128 cW = _mm_loadu_ps(cos4);
            const __m128 sW = _mm_loadu_ps(sin4);
            for (size_t i = 0; i < N; i += 8) {
                const __m128 uR = _mm_loadu_ps(outReal + i);
                const __m128 uI = _mm_loadu_ps(outImag + i);
                const __m128 vR = _mm_loadu_ps(outReal + i + 4);
                const __m128 vI = _mm_loadu_ps(outImag + i + 4);
                const __m128 tR = _mm_fmsub_ps(vR, cW, _mm_mul_ps(vI, sW));
                const __m128 tI = _mm_fmadd_ps(vR, sW, _mm_mul_ps(vI, cW));
                _mm_storeu_ps(outReal + i,     _mm_add_ps(uR, tR));
                _mm_storeu_ps(outImag + i,     _mm_add_ps(uI, tI));
                _mm_storeu_ps(outReal + i + 4, _mm_sub_ps(uR, tR));
                _mm_storeu_ps(outImag + i + 4, _mm_sub_ps(uI, tI));
            }
#else
            for (size_t i = 0; i < N; i += 8) {
                for (size_t j = 0; j < 4; ++j) {
                    const float cW = cos4[j], sW = sin4[j];
                    const float uR = outReal[i + j], uI = outImag[i + j];
                    const float vR = outReal[i + j + 4], vI = outImag[i + j + 4];
                    const float tR = vR * cW - vI * sW;
                    const float tI = vR * sW + vI * cW;
                    outReal[i + j]     = uR + tR;
                    outImag[i + j]     = uI + tI;
                    outReal[i + j + 4] = uR - tR;
                    outImag[i + j + 4] = uI - tI;
                }
            }
#endif
        }

        // 5. Stages len >= 16 (halfLen >= 8)
        for (size_t len = 16; len <= N; len <<= 1) {
            const size_t halfLen = len >> 1;
            const float* cosPtr = stageCos_.data() + halfLen;
            const float* sinPtr = (Inverse ? stageSin_.data() : stageNegSin_.data()) + halfLen;
#if WDF_USE_AVX2
            for (size_t i = 0; i < N; i += len) {
                for (size_t j = 0; j < halfLen; j += 8) {
                    const __m256 cW = _mm256_loadu_ps(cosPtr + j);
                    const __m256 sW = _mm256_loadu_ps(sinPtr + j);
                    const size_t uIdx = i + j;
                    const size_t vIdx = uIdx + halfLen;
                    const __m256 uR = _mm256_loadu_ps(outReal + uIdx);
                    const __m256 uI = _mm256_loadu_ps(outImag + uIdx);
                    const __m256 vR = _mm256_loadu_ps(outReal + vIdx);
                    const __m256 vI = _mm256_loadu_ps(outImag + vIdx);
                    const __m256 tR = _mm256_fmsub_ps(vR, cW, _mm256_mul_ps(vI, sW));
                    const __m256 tI = _mm256_fmadd_ps(vR, sW, _mm256_mul_ps(vI, cW));
                    _mm256_storeu_ps(outReal + uIdx, _mm256_add_ps(uR, tR));
                    _mm256_storeu_ps(outImag + uIdx, _mm256_add_ps(uI, tI));
                    _mm256_storeu_ps(outReal + vIdx, _mm256_sub_ps(uR, tR));
                    _mm256_storeu_ps(outImag + vIdx, _mm256_sub_ps(uI, tI));
                }
            }
#else
            for (size_t i = 0; i < N; i += len) {
                for (size_t j = 0; j < halfLen; ++j) {
                    const float cW = cosPtr[j], sW = sinPtr[j];
                    const size_t uIdx = i + j;
                    const size_t vIdx = uIdx + halfLen;
                    const float uR = outReal[uIdx], uI = outImag[uIdx];
                    const float vR = outReal[vIdx], vI = outImag[vIdx];
                    const float tR = vR * cW - vI * sW;
                    const float tI = vR * sW + vI * cW;
                    outReal[uIdx] = uR + tR;
                    outImag[uIdx] = uI + tI;
                    outReal[vIdx] = uR - tR;
                    outImag[vIdx] = uI - tI;
                }
            }
#endif
        }

        // 6. Normalization by 1/N
        if constexpr (Inverse) {
            constexpr float invN = 1.0f / static_cast<float>(N);
#if WDF_USE_AVX2
            if constexpr (N >= 8) {
                const __m256 invVec = _mm256_set1_ps(invN);
                for (size_t i = 0; i < N; i += 8) {
                    _mm256_storeu_ps(outReal + i, _mm256_mul_ps(_mm256_loadu_ps(outReal + i), invVec));
                    _mm256_storeu_ps(outImag + i, _mm256_mul_ps(_mm256_loadu_ps(outImag + i), invVec));
                }
            } else
#endif
            {
                for (size_t i = 0; i < N; ++i) {
                    outReal[i] *= invN;
                    outImag[i] *= invN;
                }
            }
        }
    }

    void initTables() noexcept {
        // Precalculate bit-reversal table
        size_t numBits = 0;
        while ((size_t(1) << numBits) < N) {
            ++numBits;
        }

        for (size_t i = 0; i < N; ++i) {
            size_t rev = 0;
            size_t val = i;
            for (size_t b = 0; b < numBits; ++b) {
                rev = (rev << 1) | (val & 1);
                val >>= 1;
            }
            bitRevTable_[i] = rev;
        }

        // Precalculate stage-packed contiguous twiddle factors W_N^k = exp(-j * 2 * pi * k / N)
        for (size_t halfLen = 1; halfLen < N; halfLen <<= 1) {
            for (size_t j = 0; j < halfLen; ++j) {
                const double angle = std::numbers::pi * static_cast<double>(j) / static_cast<double>(halfLen);
                const float c = static_cast<float>(std::cos(angle));
                const float s = static_cast<float>(std::sin(angle));
                stageCos_[halfLen + j] = c;
                stageSin_[halfLen + j] = s;
                stageNegSin_[halfLen + j] = -s;
            }
        }
    }

    std::array<size_t, N> bitRevTable_{};
    alignas(32) std::array<float, N> stageCos_{};
    alignas(32) std::array<float, N> stageSin_{};
    alignas(32) std::array<float, N> stageNegSin_{};
};

/**
 * @brief Zero-Latency Two-Stage Non-Uniform Partitioned Convolution Engine.
 *
 * Partitioning (Gardner 2-stage):
 *  - Head Partition (B = 64 samples): Direct time-domain FIR convolution (0 samples latency).
 *  - Short Tail (B = 64 samples, up to 15 partitions): Overlap-Save FFT (N = 128).
 *  - Long Tail (B_L = 1024 samples, IR samples >= 1024): Overlap-Save FFT (N_L = 2048 via
 *    real-packed N_L/2 complex FFT), amortizing older partitions evenly across sub-blocks 0..14.
 */
class PartitionedConvolver {
public:
    static constexpr size_t kBlockSize = 64;             // Short partition block size B
    static constexpr size_t kFftSize = 2 * kBlockSize;   // Short FFT size N = 128
    static constexpr size_t kTailBins = 72;              // 9 AVX2 vectors: bins 0..64 padded to 72
    static constexpr size_t kMaxShortTailPartitions = 15;// Covers samples 64..1023
    static constexpr size_t kLongBlockSize = 1024;       // Long partition block size B_L = 16 * B
    static constexpr size_t kLongFftSize = 2 * kLongBlockSize; // Long FFT size N_L = 2048
    static constexpr size_t kLongHalfFft = kLongBlockSize;     // Real-packed complex FFT size = 1024
    static constexpr size_t kLongBins = 1032;            // 129 AVX2 vectors: bins 0..1024 padded to 1032
    static constexpr size_t kLongRatio = kLongBlockSize / kBlockSize; // 16
    static constexpr size_t kDefaultMaxIrLength = 8192;  // Default max IR length (~170ms @ 48kHz)

    PartitionedConvolver() noexcept {
        initRealTwiddles();
        prepare(kBlockSize, kDefaultMaxIrLength);
    }

    explicit PartitionedConvolver(size_t maxBlockSize, size_t maxIrLength = kDefaultMaxIrLength) noexcept {
        initRealTwiddles();
        prepare(maxBlockSize, maxIrLength);
    }

    /**
     * @brief Pre-allocate all ring buffers, spectra, and frequency-domain delay lines.
     * Real-time safe setup: Call once from prepareToPlay() / audio thread initialization.
     */
    void prepare(size_t /*maxBlockSize*/, size_t maxIrLength = kDefaultMaxIrLength) noexcept {
        maxIrLength_ = std::max(maxIrLength, kBlockSize);
        const size_t totalShortTail = (maxIrLength_ > kBlockSize)
            ? ((maxIrLength_ - kBlockSize + kBlockSize - 1) / kBlockSize)
            : 0;
        maxTailPartitions_ = std::min(kMaxShortTailPartitions, totalShortTail);
        maxLongTailPartitions_ = (maxIrLength_ > kLongBlockSize)
            ? ((maxIrLength_ - kLongBlockSize + kLongBlockSize - 1) / kLongBlockSize)
            : 0;

        // Allocate Head Time-Domain IR buffer
        headIr_.assign(kBlockSize, 0.0f);

        // Allocate Flat Contiguous Short Tail Frequency Partitions (packed 72 bins)
        tailFreqRealFlat_.assign(maxTailPartitions_ * kTailBins, 0.0f);
        tailFreqImagFlat_.assign(maxTailPartitions_ * kTailBins, 0.0f);

        // Allocate Flat Contiguous Short FDL (packed 72 bins)
        numFdlSlots_ = maxTailPartitions_ + 2;
        fdlRealFlat_.assign(numFdlSlots_ * kTailBins, 0.0f);
        fdlImagFlat_.assign(numFdlSlots_ * kTailBins, 0.0f);

        // Allocate Stage 3 Long Tail buffers only when IR length exceeds 1024 samples
        if (maxLongTailPartitions_ > 0) {
            longTailFreqRealFlat_.assign(maxLongTailPartitions_ * kLongBins, 0.0f);
            longTailFreqImagFlat_.assign(maxLongTailPartitions_ * kLongBins, 0.0f);
            numLongFdlSlots_ = maxLongTailPartitions_ + 2;
            longFdlRealFlat_.assign(numLongFdlSlots_ * kLongBins, 0.0f);
            longFdlImagFlat_.assign(numLongFdlSlots_ * kLongBins, 0.0f);
            longAccumReal_.assign(kLongBins, 0.0f);
            longAccumImag_.assign(kLongBins, 0.0f);
            prevLongInput_.assign(kLongBlockSize, 0.0f);
            currLongInput_.assign(kLongBlockSize, 0.0f);
            longOutputBlock_.assign(kLongBlockSize, 0.0f);
            longFftInR_.assign(kLongHalfFft, 0.0f);
            longFftInI_.assign(kLongHalfFft, 0.0f);
            longFftOutR_.assign(kLongHalfFft, 0.0f);
            longFftOutI_.assign(kLongHalfFft, 0.0f);
        } else {
            longTailFreqRealFlat_.clear();
            longTailFreqImagFlat_.clear();
            numLongFdlSlots_ = 0;
            longFdlRealFlat_.clear();
            longFdlImagFlat_.clear();
            longAccumReal_.clear();
            longAccumImag_.clear();
            prevLongInput_.clear();
            currLongInput_.clear();
            longOutputBlock_.clear();
            longFftInR_.clear();
            longFftInI_.clear();
            longFftOutR_.clear();
            longFftOutI_.clear();
        }

        // Scratch buffers for short FFT & accumulation
        timeScratchReal_.assign(kFftSize, 0.0f);
        timeScratchImag_.assign(kFftSize, 0.0f);
        accumReal_.assign(kFftSize, 0.0f);
        accumImag_.assign(kFftSize, 0.0f);

        // Time domain block buffers
        prevInputBlock_.assign(kBlockSize, 0.0f);
        currInputBlock_.assign(kBlockSize, 0.0f);
        tailOutputBlock_.assign(kBlockSize, 0.0f);

        // Circular input history (mirrored 2x for contiguous AVX loads)
        historySize_ = 256;
        historyMask_ = historySize_ - 1;
        inputHistory2x_.assign(historySize_ * 2, 0.0f);

        // Set default impulse response (clean delta impulse)
        loadDeltaImpulse();
        reset();
    }

    /**
     * @brief Reset internal delay lines and state without deallocating memory.
     */
    void reset() noexcept {
        std::fill(inputHistory2x_.begin(), inputHistory2x_.end(), 0.0f);
        std::fill(prevInputBlock_.begin(), prevInputBlock_.end(), 0.0f);
        std::fill(currInputBlock_.begin(), currInputBlock_.end(), 0.0f);
        std::fill(tailOutputBlock_.begin(), tailOutputBlock_.end(), 0.0f);
        std::fill(fdlRealFlat_.begin(), fdlRealFlat_.end(), 0.0f);
        std::fill(fdlImagFlat_.begin(), fdlImagFlat_.end(), 0.0f);

        std::fill(longFdlRealFlat_.begin(), longFdlRealFlat_.end(), 0.0f);
        std::fill(longFdlImagFlat_.begin(), longFdlImagFlat_.end(), 0.0f);
        std::fill(longAccumReal_.begin(), longAccumReal_.end(), 0.0f);
        std::fill(longAccumImag_.begin(), longAccumImag_.end(), 0.0f);
        std::fill(prevLongInput_.begin(), prevLongInput_.end(), 0.0f);
        std::fill(currLongInput_.begin(), currLongInput_.end(), 0.0f);
        std::fill(longOutputBlock_.begin(), longOutputBlock_.end(), 0.0f);

        headWriteIndex_ = 0;
        intraBlockPos_ = 0;
        fdlWriteIndex_ = 0;
        longSubBlockIdx_ = 0;
        longFdlWriteIndex_ = 0;
    }

    /**
     * @brief Load and partition an impulse response.
     * Optionally peak-normalizes (legacy default), then transforms short and long tail segments.
     * Set normalizePeak=false for already calibrated/sample-rate-scaled responses.
     */
    void loadImpulseResponse(const float* irData, size_t irLength, bool normalizePeak = true) noexcept {
        if (irData == nullptr || irLength == 0) {
            loadDeltaImpulse();
            return;
        }

        const size_t effectiveLength = std::min(irLength, maxIrLength_);

        // Peak normalization
        float peak = 0.0f;
        for (size_t i = 0; i < effectiveLength; ++i) {
            peak = std::max(peak, std::abs(irData[i]));
        }
        const float normFactor = (normalizePeak && peak > 1.0e-9f) ? (1.0f / peak) : 1.0f;

        // 1. Head Partition (Partition 0, length B = 64 samples)
        std::fill(headIr_.begin(), headIr_.end(), 0.0f);
        const size_t headCount = std::min(effectiveLength, kBlockSize);
        for (size_t i = 0; i < headCount; ++i) {
            headIr_[i] = irData[i] * normFactor;
        }

        // 2. Short Tail Partitions (samples 64..1023, up to 15 partitions of 64 samples)
        const size_t shortEnd = std::min(effectiveLength, kLongBlockSize);
        if (shortEnd > kBlockSize && maxTailPartitions_ > 0) {
            const size_t shortTailSamples = shortEnd - kBlockSize;
            numTailPartitions_ = std::min((shortTailSamples + kBlockSize - 1) / kBlockSize, maxTailPartitions_);

            std::array<float, kFftSize> tmpFftReal{}, tmpFftImag{};

            for (size_t k = 1; k <= numTailPartitions_; ++k) {
                std::fill(timeScratchReal_.begin(), timeScratchReal_.end(), 0.0f);
                std::fill(timeScratchImag_.begin(), timeScratchImag_.end(), 0.0f);

                const size_t startSample = k * kBlockSize;
                for (size_t m = 0; m < kBlockSize; ++m) {
                    const size_t irIdx = startSample + m;
                    if (irIdx < shortEnd) {
                        timeScratchReal_[m] = irData[irIdx] * normFactor;
                    }
                }

                fft_.forward(timeScratchReal_.data(), timeScratchImag_.data(),
                             tmpFftReal.data(), tmpFftImag.data());

                float* dstR = &tailFreqRealFlat_[(k - 1) * kTailBins];
                float* dstI = &tailFreqImagFlat_[(k - 1) * kTailBins];
                std::copy_n(tmpFftReal.data(), 65, dstR);
                std::fill_n(dstR + 65, 7, 0.0f);
                std::copy_n(tmpFftImag.data(), 65, dstI);
                std::fill_n(dstI + 65, 7, 0.0f);
            }
        } else {
            numTailPartitions_ = 0;
        }

        // 3. Long Tail Partitions (samples >= 1024, blocks of 1024 samples, 2048-pt FFT)
        if (effectiveLength > kLongBlockSize && maxLongTailPartitions_ > 0) {
            const size_t longSamples = effectiveLength - kLongBlockSize;
            numLongTailPartitions_ = std::min((longSamples + kLongBlockSize - 1) / kLongBlockSize, maxLongTailPartitions_);

            std::array<float, kLongBlockSize> chunk{};
            std::array<float, kLongBlockSize> zeros{};

            for (size_t k = 0; k < numLongTailPartitions_; ++k) {
                std::fill(chunk.begin(), chunk.end(), 0.0f);
                const size_t startSample = kLongBlockSize + k * kLongBlockSize;
                const size_t count = std::min(kLongBlockSize, effectiveLength - startSample);
                for (size_t m = 0; m < count; ++m) {
                    chunk[m] = irData[startSample + m] * normFactor;
                }

                float* dstR = &longTailFreqRealFlat_[k * kLongBins];
                float* dstI = &longTailFreqImagFlat_[k * kLongBins];
                realForward2048(chunk.data(), zeros.data(), dstR, dstI);
            }
        } else {
            numLongTailPartitions_ = 0;
        }

        reset();
    }

    /**
     * @brief Load a synthetic unit delta impulse response (unity pass-through).
     */
    void loadDeltaImpulse() noexcept {
        std::fill(headIr_.begin(), headIr_.end(), 0.0f);
        headIr_[0] = 1.0f;
        numTailPartitions_ = 0;
        numLongTailPartitions_ = 0;
        reset();
    }

    /**
     * @brief Process a single audio sample (Zero-Heap, noexcept, inline, 0 samples latency).
     */
    [[nodiscard]] inline float processSample(float in) noexcept {
        currInputBlock_[intraBlockPos_] = in;
        inputHistory2x_[headWriteIndex_] = in;
        inputHistory2x_[headWriteIndex_ + historySize_] = in;

        // --- 1. Direct Time-Domain Head Convolution (AVX2 Accelerated) ---
        float headOut = 0.0f;
#if WDF_USE_AVX2
        __m256 sum256 = _mm256_setzero_ps();
        const __m256i revMask = _mm256_set_epi32(0, 1, 2, 3, 4, 5, 6, 7);
        for (size_t m = 0; m < kBlockSize; m += 8) {
            const __m256 hVec = _mm256_loadu_ps(&headIr_[m]);
            const __m256 xRaw = _mm256_loadu_ps(&inputHistory2x_[headWriteIndex_ + historySize_ - m - 7]);
            const __m256 xVec = _mm256_permutevar8x32_ps(xRaw, revMask);
            sum256 = _mm256_fmadd_ps(hVec, xVec, sum256);
        }
        __m128 lo = _mm256_castps256_ps128(sum256);
        __m128 hi = _mm256_extractf128_ps(sum256, 1);
        __m128 sum128 = _mm_add_ps(lo, hi);
        sum128 = _mm_hadd_ps(sum128, sum128);
        sum128 = _mm_hadd_ps(sum128, sum128);
        headOut = _mm_cvtss_f32(sum128);
#else
        for (size_t m = 0; m < kBlockSize; ++m) {
            const size_t idx = (headWriteIndex_ + historySize_ - m) & historyMask_;
            headOut += headIr_[m] * inputHistory2x_[idx];
        }
#endif

        // --- 2. Combine Head Output + Short Tail + Long Tail Outputs ---
        const float shortTailOut = (numTailPartitions_ > 0) ? tailOutputBlock_[intraBlockPos_] : 0.0f;
        const float longTailOut = (numLongTailPartitions_ > 0)
            ? longOutputBlock_[longSubBlockIdx_ * kBlockSize + intraBlockPos_]
            : 0.0f;
        const float out = headOut + shortTailOut + longTailOut;

        // --- 3. Advance Indices ---
        headWriteIndex_ = (headWriteIndex_ + 1) & historyMask_;
        ++intraBlockPos_;

        // --- 4. Block Boundary: Trigger Frequency-Domain Tail Update ---
        if (intraBlockPos_ == kBlockSize) {
            processTailBlock();
        }

        return out;
    }

    [[nodiscard]] inline bool canShareInputWith(const PartitionedConvolver& other) const noexcept {
        return numTailPartitions_ == other.numTailPartitions_ &&
               numLongTailPartitions_ == other.numLongTailPartitions_ &&
               numFdlSlots_ == other.numFdlSlots_ &&
               numLongFdlSlots_ == other.numLongFdlSlots_ &&
               intraBlockPos_ == other.intraBlockPos_ &&
               longSubBlockIdx_ == other.longSubBlockIdx_;
    }

    /**
     * @brief Process one shared mono input sample through a matched L/R convolver pair.
     */
    inline void processStereoSharedInput(PartitionedConvolver& right, float in,
                                         float& outL, float& outR) noexcept {
        currInputBlock_[intraBlockPos_] = in;
        inputHistory2x_[headWriteIndex_] = in;
        inputHistory2x_[headWriteIndex_ + historySize_] = in;

        float headOutL = 0.0f;
        float headOutR = 0.0f;
#if WDF_USE_AVX2
        __m256 sumL256 = _mm256_setzero_ps();
        __m256 sumR256 = _mm256_setzero_ps();
        const __m256i revMask = _mm256_set_epi32(0, 1, 2, 3, 4, 5, 6, 7);
        for (size_t m = 0; m < kBlockSize; m += 8) {
            const __m256 xRaw = _mm256_loadu_ps(&inputHistory2x_[headWriteIndex_ + historySize_ - m - 7]);
            const __m256 xVec = _mm256_permutevar8x32_ps(xRaw, revMask);
            sumL256 = _mm256_fmadd_ps(_mm256_loadu_ps(&headIr_[m]), xVec, sumL256);
            sumR256 = _mm256_fmadd_ps(_mm256_loadu_ps(&right.headIr_[m]), xVec, sumR256);
        }
        headOutL = hsumAvx2(sumL256);
        headOutR = hsumAvx2(sumR256);
#else
        for (size_t m = 0; m < kBlockSize; ++m) {
            const float x = inputHistory2x_[(headWriteIndex_ + historySize_ - m) & historyMask_];
            headOutL += headIr_[m] * x;
            headOutR += right.headIr_[m] * x;
        }
#endif

        const float shortTailOutL = (numTailPartitions_ > 0) ? tailOutputBlock_[intraBlockPos_] : 0.0f;
        const float shortTailOutR = (numTailPartitions_ > 0) ? right.tailOutputBlock_[intraBlockPos_] : 0.0f;
        const size_t longOffset = longSubBlockIdx_ * kBlockSize + intraBlockPos_;
        const float longTailOutL = (numLongTailPartitions_ > 0) ? longOutputBlock_[longOffset] : 0.0f;
        const float longTailOutR = (numLongTailPartitions_ > 0) ? right.longOutputBlock_[longOffset] : 0.0f;
        outL = headOutL + shortTailOutL + longTailOutL;
        outR = headOutR + shortTailOutR + longTailOutR;

        headWriteIndex_ = (headWriteIndex_ + 1) & historyMask_;
        ++intraBlockPos_;

        if (intraBlockPos_ == kBlockSize) {
            processTailBlockStereoShared(right);
        } else {
            right.intraBlockPos_ = intraBlockPos_;
        }
    }

    /**
     * @brief Process an audio block of arbitrary size (Zero-Heap, noexcept, inline).
     */
    inline void processBlock(const float* in, float* out, size_t numSamples) noexcept {
        if (in == nullptr || out == nullptr || numSamples == 0) {
            return;
        }

        for (size_t i = 0; i < numSamples; ++i) {
            out[i] = processSample(in[i]);
        }
    }

    [[nodiscard]] inline size_t getNumTailPartitions() const noexcept { return numTailPartitions_ + numLongTailPartitions_; }
    [[nodiscard]] inline size_t getMaxIrLength() const noexcept { return maxIrLength_; }

private:
    void initRealTwiddles() noexcept {
        for (size_t k = 0; k <= kLongHalfFft / 2; ++k) {
            const double angle = std::numbers::pi * static_cast<double>(k) / static_cast<double>(kLongHalfFft);
            realTwiddleCos_[k] = static_cast<float>(std::cos(angle));
            realTwiddleSin_[k] = static_cast<float>(std::sin(angle));
        }
    }

    inline void realForward2048(const float* prev1024, const float* curr1024,
                                float* outR1032, float* outI1032) noexcept {
        for (size_t n = 0; n < kLongHalfFft / 2; ++n) {
            longFftInR_[n] = prev1024[2 * n];
            longFftInI_[n] = prev1024[2 * n + 1];
            const size_t hi = kLongHalfFft / 2 + n;
            longFftInR_[hi] = curr1024[2 * n];
            longFftInI_[hi] = curr1024[2 * n + 1];
        }
        longHalfFft_.forward(longFftInR_.data(), longFftInI_.data(),
                             longFftOutR_.data(), longFftOutI_.data());

        outR1032[0] = longFftOutR_[0] + longFftOutI_[0];
        outI1032[0] = 0.0f;
        outR1032[kLongHalfFft] = longFftOutR_[0] - longFftOutI_[0];
        outI1032[kLongHalfFft] = 0.0f;

        for (size_t k = 1; k <= kLongHalfFft / 2; ++k) {
            const size_t mk = kLongHalfFft - k;
            const float zrK = longFftOutR_[k], zrMk = longFftOutR_[mk];
            const float ziK = longFftOutI_[k], ziMk = longFftOutI_[mk];

            const float eR = 0.5f * (zrK + zrMk);
            const float eI = 0.5f * (ziK - ziMk);
            const float oR = 0.5f * (ziK + ziMk);
            const float oI = -0.5f * (zrK - zrMk);

            const float c = realTwiddleCos_[k];
            const float s = realTwiddleSin_[k];
            const float tR = c * oR + s * oI;
            const float tI = c * oI - s * oR;

            outR1032[k] = eR + tR;
            outI1032[k] = eI + tI;
            outR1032[mk] = eR - tR;
            outI1032[mk] = tI - eI;
        }
        std::fill_n(outR1032 + kLongHalfFft + 1, kLongBins - (kLongHalfFft + 1), 0.0f);
        std::fill_n(outI1032 + kLongHalfFft + 1, kLongBins - (kLongHalfFft + 1), 0.0f);
    }

    inline void realInverse2048SecondHalf(const float* inR1032, const float* inI1032,
                                          float* outSecondHalf1024) noexcept {
        longFftInR_[0] = 0.5f * (inR1032[0] + inR1032[kLongHalfFft]);
        longFftInI_[0] = 0.5f * (inR1032[0] - inR1032[kLongHalfFft]);

        for (size_t k = 1; k <= kLongHalfFft / 2; ++k) {
            const size_t mk = kLongHalfFft - k;
            const float rK = inR1032[k], rMk = inR1032[mk];
            const float iK = inI1032[k], iMk = inI1032[mk];

            const float eR = 0.5f * (rK + rMk);
            const float eI = 0.5f * (iK - iMk);
            const float dR = 0.5f * (rK - rMk);
            const float dI = 0.5f * (iK + iMk);

            const float c = realTwiddleCos_[k];
            const float s = realTwiddleSin_[k];
            const float oR = c * dR - s * dI;
            const float oI = s * dR + c * dI;

            longFftInR_[k] = eR - oI;
            longFftInI_[k] = eI + oR;
            longFftInR_[mk] = eR + oI;
            longFftInI_[mk] = oR - eI;
        }

        longHalfFft_.inverse(longFftInR_.data(), longFftInI_.data(),
                             longFftOutR_.data(), longFftOutI_.data());

        for (size_t j = 0; j < kLongHalfFft / 2; ++j) {
            const size_t src = kLongHalfFft / 2 + j;
            outSecondHalf1024[2 * j] = longFftOutR_[src];
            outSecondHalf1024[2 * j + 1] = longFftOutI_[src];
        }
    }

#if WDF_USE_AVX2
    static inline float hsumAvx2(__m256 v) noexcept {
        __m128 s = _mm_add_ps(_mm256_castps256_ps128(v), _mm256_extractf128_ps(v, 1));
        s = _mm_hadd_ps(s, s);
        s = _mm_hadd_ps(s, s);
        return _mm_cvtss_f32(s);
    }
#endif

    inline void accumLongPartitionFromFdl(size_t partIdx, const float* xr, const float* xi) noexcept {
        const float* hr = &longTailFreqRealFlat_[partIdx * kLongBins];
        const float* hi = &longTailFreqImagFlat_[partIdx * kLongBins];
        float* ar = longAccumReal_.data();
        float* ai = longAccumImag_.data();

#if WDF_USE_AVX2
        for (size_t b = 0; b < kLongBins; b += 8) {
            const __m256 hrv = _mm256_loadu_ps(hr + b);
            const __m256 hiv = _mm256_loadu_ps(hi + b);
            const __m256 xrv = _mm256_loadu_ps(xr + b);
            const __m256 xiv = _mm256_loadu_ps(xi + b);
            __m256 arv = _mm256_loadu_ps(ar + b);
            __m256 aiv = _mm256_loadu_ps(ai + b);
            arv = _mm256_fmadd_ps(hrv, xrv, arv);
            arv = _mm256_fnmadd_ps(hiv, xiv, arv);
            aiv = _mm256_fmadd_ps(hrv, xiv, aiv);
            aiv = _mm256_fmadd_ps(hiv, xrv, aiv);
            _mm256_storeu_ps(ar + b, arv);
            _mm256_storeu_ps(ai + b, aiv);
        }
#else
        for (size_t b = 0; b <= kLongHalfFft; ++b) {
            ar[b] += hr[b] * xr[b] - hi[b] * xi[b];
            ai[b] += hr[b] * xi[b] + hi[b] * xr[b];
        }
#endif
    }

    inline void accumLongPartition(size_t partIdx, size_t fdlSlot) noexcept {
        accumLongPartitionFromFdl(partIdx, &longFdlRealFlat_[fdlSlot * kLongBins], &longFdlImagFlat_[fdlSlot * kLongBins]);
    }

    inline void finishShortTailFromFdl(const float* fdlRFlat, const float* fdlIFlat,
                                       size_t writeIdx, size_t numSlots) noexcept {
        std::fill_n(accumReal_.data(), kFftSize, 0.0f);
        std::fill_n(accumImag_.data(), kFftSize, 0.0f);

        int curFdlSlot = static_cast<int>(writeIdx);
        const int slots = static_cast<int>(numSlots);

#if WDF_USE_AVX2
        __m256 a0_r = _mm256_setzero_ps(), a0_i = _mm256_setzero_ps();
        __m256 a1_r = _mm256_setzero_ps(), a1_i = _mm256_setzero_ps();
        __m256 a2_r = _mm256_setzero_ps(), a2_i = _mm256_setzero_ps();
        __m256 a3_r = _mm256_setzero_ps(), a3_i = _mm256_setzero_ps();
        __m256 a4_r = _mm256_setzero_ps(), a4_i = _mm256_setzero_ps();
        __m256 a5_r = _mm256_setzero_ps(), a5_i = _mm256_setzero_ps();
        __m256 a6_r = _mm256_setzero_ps(), a6_i = _mm256_setzero_ps();
        __m256 a7_r = _mm256_setzero_ps(), a7_i = _mm256_setzero_ps();
        __m256 a8_r = _mm256_setzero_ps(), a8_i = _mm256_setzero_ps();

        const float* hBaseR = tailFreqRealFlat_.data();
        const float* hBaseI = tailFreqImagFlat_.data();

        for (size_t k = 1; k <= numTailPartitions_; ++k) {
            const float* xSlotR = &fdlRFlat[curFdlSlot * kTailBins];
            const float* xSlotI = &fdlIFlat[curFdlSlot * kTailBins];

            #define ACCUM_BIN(idx) \
            { \
                const __m256 hr = _mm256_loadu_ps(hBaseR + (idx)*8); \
                const __m256 hi = _mm256_loadu_ps(hBaseI + (idx)*8); \
                const __m256 xr = _mm256_loadu_ps(xSlotR + (idx)*8); \
                const __m256 xi = _mm256_loadu_ps(xSlotI + (idx)*8); \
                a##idx##_r = _mm256_fmadd_ps(hr, xr, a##idx##_r); \
                a##idx##_r = _mm256_fnmadd_ps(hi, xi, a##idx##_r); \
                a##idx##_i = _mm256_fmadd_ps(hr, xi, a##idx##_i); \
                a##idx##_i = _mm256_fmadd_ps(hi, xr, a##idx##_i); \
            }

            ACCUM_BIN(0); ACCUM_BIN(1); ACCUM_BIN(2); ACCUM_BIN(3);
            ACCUM_BIN(4); ACCUM_BIN(5); ACCUM_BIN(6); ACCUM_BIN(7);
            ACCUM_BIN(8);

            #undef ACCUM_BIN

            hBaseR += kTailBins;
            hBaseI += kTailBins;

            --curFdlSlot;
            if (curFdlSlot < 0) curFdlSlot = slots - 1;
        }

        _mm256_storeu_ps(&accumReal_[0],  a0_r); _mm256_storeu_ps(&accumImag_[0],  a0_i);
        _mm256_storeu_ps(&accumReal_[8],  a1_r); _mm256_storeu_ps(&accumImag_[8],  a1_i);
        _mm256_storeu_ps(&accumReal_[16], a2_r); _mm256_storeu_ps(&accumImag_[16], a2_i);
        _mm256_storeu_ps(&accumReal_[24], a3_r); _mm256_storeu_ps(&accumImag_[24], a3_i);
        _mm256_storeu_ps(&accumReal_[32], a4_r); _mm256_storeu_ps(&accumImag_[32], a4_i);
        _mm256_storeu_ps(&accumReal_[40], a5_r); _mm256_storeu_ps(&accumImag_[40], a5_i);
        _mm256_storeu_ps(&accumReal_[48], a6_r); _mm256_storeu_ps(&accumImag_[48], a6_i);
        _mm256_storeu_ps(&accumReal_[56], a7_r); _mm256_storeu_ps(&accumImag_[56], a7_i);

        float a8_r_arr[8];
        _mm256_storeu_ps(a8_r_arr, a8_r);
        accumReal_[64] = a8_r_arr[0];
        accumImag_[64] = 0.0f;

        for (size_t i = 1; i < 64; ++i) {
            accumReal_[128 - i] = accumReal_[i];
            accumImag_[128 - i] = -accumImag_[i];
        }
#else
        for (size_t k = 1; k <= numTailPartitions_; ++k) {
            const float* hr = &tailFreqRealFlat_[(k - 1) * kTailBins];
            const float* hi = &tailFreqImagFlat_[(k - 1) * kTailBins];
            const float* xr = &fdlRFlat[curFdlSlot * kTailBins];
            const float* xi = &fdlIFlat[curFdlSlot * kTailBins];

            for (size_t bin = 0; bin <= 64; ++bin) {
                accumReal_[bin] += hr[bin] * xr[bin] - hi[bin] * xi[bin];
                accumImag_[bin] += hr[bin] * xi[bin] + hi[bin] * xr[bin];
            }

            --curFdlSlot;
            if (curFdlSlot < 0) curFdlSlot = slots - 1;
        }

        accumImag_[64] = 0.0f;
        for (size_t i = 1; i < 64; ++i) {
            accumReal_[128 - i] = accumReal_[i];
            accumImag_[128 - i] = -accumImag_[i];
        }
#endif

        fft_.inverse(accumReal_.data(), accumImag_.data(),
                     timeScratchReal_.data(), timeScratchImag_.data());

        std::copy_n(timeScratchReal_.data() + kBlockSize, kBlockSize, tailOutputBlock_.data());
    }

    inline void finishLongTailBlock(const float* fdlR, const float* fdlI) noexcept {
        accumLongPartitionFromFdl(0, fdlR, fdlI);
        longAccumImag_[0] = 0.0f;
        longAccumImag_[kLongHalfFft] = 0.0f;
        realInverse2048SecondHalf(longAccumReal_.data(), longAccumImag_.data(),
                                  longOutputBlock_.data());
    }

    inline void forwardShortBlockToFdl() noexcept {
        std::copy_n(prevInputBlock_.data(), kBlockSize, timeScratchReal_.data());
        std::copy_n(currInputBlock_.data(), kBlockSize, timeScratchReal_.data() + kBlockSize);
        std::fill_n(timeScratchImag_.data(), kFftSize, 0.0f);

        std::array<float, kFftSize> tmpFftReal{}, tmpFftImag{};
        fft_.forward(timeScratchReal_.data(), timeScratchImag_.data(), tmpFftReal.data(), tmpFftImag.data());

        float* fdlR = &fdlRealFlat_[fdlWriteIndex_ * kTailBins];
        float* fdlI = &fdlImagFlat_[fdlWriteIndex_ * kTailBins];
        std::copy_n(tmpFftReal.data(), 65, fdlR);
        std::fill_n(fdlR + 65, 7, 0.0f);
        std::copy_n(tmpFftImag.data(), 65, fdlI);
        std::fill_n(fdlI + 65, 7, 0.0f);
    }

    /**
     * @brief Compute frequency-domain Overlap-Save convolution for short & long tail partitions.
     */
    inline void processTailBlock() noexcept {
        // --- Stage 2: Short Tail (B = 64, N = 128) ---
        if (numTailPartitions_ > 0) {
            forwardShortBlockToFdl();
            finishShortTailFromFdl(fdlRealFlat_.data(), fdlImagFlat_.data(), fdlWriteIndex_, numFdlSlots_);
            fdlWriteIndex_ = (fdlWriteIndex_ + 1) % numFdlSlots_;
        }

        // --- Stage 3: Long Tail (B_L = 1024, N_L = 2048, distributed across sub-blocks 0..14) ---
        if (numLongTailPartitions_ > 0) {
            std::copy_n(currInputBlock_.data(), kBlockSize,
                        currLongInput_.data() + longSubBlockIdx_ * kBlockSize);

            if (longSubBlockIdx_ == 0) {
                std::fill_n(longAccumReal_.data(), kLongBins, 0.0f);
                std::fill_n(longAccumImag_.data(), kLongBins, 0.0f);
            }

            if (longSubBlockIdx_ < 15) {
                // Note: longFdlWriteIndex_ currently points to the next slot to write; the most
                // recently committed slot (corresponding to partIdx=1) is at writeIdx - 1.
                const size_t olderCount = numLongTailPartitions_ - 1;
                const size_t pStart = 1 + (olderCount * longSubBlockIdx_) / 15;
                const size_t pEnd = 1 + (olderCount * (longSubBlockIdx_ + 1)) / 15;
                for (size_t idx = pStart; idx < pEnd; ++idx) {
                    const size_t slot = (longFdlWriteIndex_ + numLongFdlSlots_ - idx) % numLongFdlSlots_;
                    accumLongPartition(idx, slot);
                }
            } else {
                float* fdlR = &longFdlRealFlat_[longFdlWriteIndex_ * kLongBins];
                float* fdlI = &longFdlImagFlat_[longFdlWriteIndex_ * kLongBins];
                realForward2048(prevLongInput_.data(), currLongInput_.data(), fdlR, fdlI);
                finishLongTailBlock(fdlR, fdlI);
                prevLongInput_.swap(currLongInput_);
                longFdlWriteIndex_ = (longFdlWriteIndex_ + 1) % numLongFdlSlots_;
            }

            longSubBlockIdx_ = (longSubBlockIdx_ + 1) & (kLongRatio - 1);
        }

        prevInputBlock_ = currInputBlock_;
        intraBlockPos_ = 0;
    }

    inline void processTailBlockStereoShared(PartitionedConvolver& right) noexcept {
        if (numTailPartitions_ > 0) {
            forwardShortBlockToFdl();
            finishShortTailFromFdl(fdlRealFlat_.data(), fdlImagFlat_.data(), fdlWriteIndex_, numFdlSlots_);
            right.finishShortTailFromFdl(fdlRealFlat_.data(), fdlImagFlat_.data(), fdlWriteIndex_, numFdlSlots_);
            fdlWriteIndex_ = (fdlWriteIndex_ + 1) % numFdlSlots_;
            right.fdlWriteIndex_ = fdlWriteIndex_;
        }

        if (numLongTailPartitions_ > 0) {
            std::copy_n(currInputBlock_.data(), kBlockSize,
                        currLongInput_.data() + longSubBlockIdx_ * kBlockSize);

            if (longSubBlockIdx_ == 0) {
                std::fill_n(longAccumReal_.data(), kLongBins, 0.0f);
                std::fill_n(longAccumImag_.data(), kLongBins, 0.0f);
                std::fill_n(right.longAccumReal_.data(), kLongBins, 0.0f);
                std::fill_n(right.longAccumImag_.data(), kLongBins, 0.0f);
            }

            if (longSubBlockIdx_ < 15) {
                const size_t olderCount = numLongTailPartitions_ - 1;
                const size_t pStart = 1 + (olderCount * longSubBlockIdx_) / 15;
                const size_t pEnd = 1 + (olderCount * (longSubBlockIdx_ + 1)) / 15;
                for (size_t idx = pStart; idx < pEnd; ++idx) {
                    const size_t slot = (longFdlWriteIndex_ + numLongFdlSlots_ - idx) % numLongFdlSlots_;
                    const float* xr = &longFdlRealFlat_[slot * kLongBins];
                    const float* xi = &longFdlImagFlat_[slot * kLongBins];
                    accumLongPartitionFromFdl(idx, xr, xi);
                    right.accumLongPartitionFromFdl(idx, xr, xi);
                }
            } else {
                float* fdlR = &longFdlRealFlat_[longFdlWriteIndex_ * kLongBins];
                float* fdlI = &longFdlImagFlat_[longFdlWriteIndex_ * kLongBins];
                realForward2048(prevLongInput_.data(), currLongInput_.data(), fdlR, fdlI);
                finishLongTailBlock(fdlR, fdlI);
                right.finishLongTailBlock(fdlR, fdlI);
                prevLongInput_.swap(currLongInput_);
                longFdlWriteIndex_ = (longFdlWriteIndex_ + 1) % numLongFdlSlots_;
                right.longFdlWriteIndex_ = longFdlWriteIndex_;
            }

            longSubBlockIdx_ = (longSubBlockIdx_ + 1) & (kLongRatio - 1);
            right.longSubBlockIdx_ = longSubBlockIdx_;
        }

        prevInputBlock_ = currInputBlock_;
        intraBlockPos_ = 0;
        right.intraBlockPos_ = 0;
    }

    FastFFT<kFftSize> fft_{};
    FastFFT<kLongHalfFft> longHalfFft_{};
    std::array<float, kLongHalfFft / 2 + 1> realTwiddleCos_{};
    std::array<float, kLongHalfFft / 2 + 1> realTwiddleSin_{};

    size_t maxIrLength_ = kDefaultMaxIrLength;
    size_t maxTailPartitions_ = 0;
    size_t numTailPartitions_ = 0;

    size_t maxLongTailPartitions_ = 0;
    size_t numLongTailPartitions_ = 0;
    size_t numLongFdlSlots_ = 0;
    size_t longFdlWriteIndex_ = 0;
    size_t longSubBlockIdx_ = 0;

    // Head partition FIR
    std::vector<float> headIr_;

    // Short tail frequency-domain partitions H_k (flat contiguous memory)
    std::vector<float> tailFreqRealFlat_;
    std::vector<float> tailFreqImagFlat_;

    // Short frequency-domain delay line (FDL) (flat contiguous memory)
    size_t numFdlSlots_ = 0;
    size_t fdlWriteIndex_ = 0;
    std::vector<float> fdlRealFlat_;
    std::vector<float> fdlImagFlat_;

    // Long tail spectra, FDL, accumulators, and time buffers
    std::vector<float> longTailFreqRealFlat_;
    std::vector<float> longTailFreqImagFlat_;
    std::vector<float> longFdlRealFlat_;
    std::vector<float> longFdlImagFlat_;
    std::vector<float> longAccumReal_;
    std::vector<float> longAccumImag_;
    std::vector<float> prevLongInput_;
    std::vector<float> currLongInput_;
    std::vector<float> longOutputBlock_;
    std::vector<float> longFftInR_;
    std::vector<float> longFftInI_;
    std::vector<float> longFftOutR_;
    std::vector<float> longFftOutI_;

    // Scratch buffers
    std::vector<float> timeScratchReal_;
    std::vector<float> timeScratchImag_;
    std::vector<float> accumReal_;
    std::vector<float> accumImag_;

    // Block buffers
    std::vector<float> prevInputBlock_;
    std::vector<float> currInputBlock_;
    std::vector<float> tailOutputBlock_;

    // Direct head convolution circular history
    size_t historySize_ = 256;
    size_t historyMask_ = 255;
    size_t headWriteIndex_ = 0;
    std::vector<float> inputHistory2x_;

    size_t intraBlockPos_ = 0;
};

} // namespace dsp::convolver
