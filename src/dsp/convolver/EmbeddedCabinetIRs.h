#pragma once

#include "dsp/circuits/RigEnums.h"
#include "OpenBackAlnicoCabinet.h"
#include "Tweed4x10Cabinet.h"
#include "DriverProxyCabinet.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <span>

namespace dsp::convolver {

/**
 * @brief Struct holding stereo impulse response span views.
 */
struct StereoIRView {
    std::span<const float> leftIR;
    std::span<const float> rightIR;
    size_t length = 0;
};

/**
 * @brief Factory cabinet responses. Every cabinet is a documented manufacturer-curve
 * proxy (Tweed4x10Cabinet, OpenBackAlnicoCabinet, DriverProxyCabinet), not a measured
 * cabinet/microphone IR. All are mono: left and right views share one response.
 * Generation allocates FFT buffers; call outside the audio callback.
 */
class EmbeddedCabinetIRs {
public:
    static constexpr size_t kMaxIrLength = DriverProxyCabinet::capacity;

    static StereoIRView getStereoIR(dsp::circuits::CabType cab, double sampleRate) noexcept {
        thread_local std::array<float, kMaxIrLength> combo;
        size_t n = 0;
        if (cab == dsp::circuits::CabType::Tweed4x10) n = Tweed4x10Cabinet::generate(sampleRate, combo.data());
        else if (cab == dsp::circuits::CabType::OpenBackAlnico2x12) n = OpenBackAlnicoCabinet::generate(sampleRate, combo.data());
        else n = DriverProxyCabinet::generate(cab, sampleRate, combo.data());
        return {std::span<const float>(combo.data(), n), std::span<const float>(combo.data(), n), n};
    }

    /** Copies up to @p length samples of the factory response into both buffers (zero padded). */
    static void generateStereoIR(dsp::circuits::CabType cab, double sampleRate,
                                 float* outL, float* outR, size_t length) noexcept {
        if (outL == nullptr || outR == nullptr || length == 0) return;
        std::fill_n(outL, length, 0.0f);
        std::fill_n(outR, length, 0.0f);
        const auto view = getStereoIR(cab, sampleRate);
        const size_t n = std::min(length, view.length);
        std::copy_n(view.leftIR.data(), n, outL);
        std::copy_n(view.rightIR.data(), n, outR);
    }
};

} // namespace dsp::convolver
