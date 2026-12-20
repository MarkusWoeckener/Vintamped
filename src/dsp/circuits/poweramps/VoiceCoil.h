#pragma once

#include <cmath>

namespace dsp::circuits::poweramps {

/**
 * Voice coil: an inductance with eddy currents in the pole piece, whose impedance rises far
 * slower with frequency than an ideal Le (published C12N curve: 22 ohm at 5 kHz, 49 ohm at
 * 20 kHz; Re + 0.9 mH gives 29 and 113 ohm). L0 in series with three R || L sections, fitted
 * to the curve from 400 Hz up (docs/reference-data/deluxe-cabinet). The values belong to one
 * 8 ohm C12N with kLe at 1 kHz. Other drivers use the same shape scaled with their Le, as the
 * simulated cabinets do (docs/simulated-cabinets.md).
 */
struct VoiceCoil {
    static constexpr int kSections = 3;
    static constexpr double kLe = 0.9e-3, kL0 = 0.069e-3;
    static constexpr double kR[kSections] = {6.68, 26.1, 133.9}, kL[kSections] = {1.17e-3, 0.303e-3, 0.122e-3};
    static double impedance(double re, double le, double hz) noexcept {
        const double w = 2.0 * 3.141592653589793 * hz, s = le / kLe;
        double r = re, x = w * s * kL0;
        for (int m = 0; m < kSections; ++m) {
            const double xl = w * kL[m], d = kR[m] * kR[m] + xl * xl;
            r += s * kR[m] * xl * xl / d;
            x += s * kR[m] * kR[m] * xl / d;
        }
        return std::sqrt(r * r + x * x);
    }
};

/// Re and the lossy coil as a backward-Euler companion: i = g (v - emf) + h.
class VoiceCoilLoad {
public:
    void reset() noexcept { current_ = 0.0; for (double& i : section_) i = 0.0; }

    /// Companion of the next step of length T.
    void prepareStep(double re, double le, double T, double& g, double& h) noexcept {
        size_ = le / VoiceCoil::kLe;
        const double l0 = size_ * VoiceCoil::kL0 / T;
        double z = re + l0, history = l0 * current_;
        for (int m = 0; m < VoiceCoil::kSections; ++m) {
            gain_[m] = size_ / (1.0 / VoiceCoil::kR[m] + T / VoiceCoil::kL[m]);
            z += gain_[m];
            history += gain_[m] * section_[m];
        }
        g = 1.0 / z;
        h = history * g;
    }

    /// Takes over the solved coil current.
    void commit(double current) noexcept {
        if (size_ > 0.0)
            for (int m = 0; m < VoiceCoil::kSections; ++m)
                section_[m] = current - gain_[m] * (current - section_[m]) / (size_ * VoiceCoil::kR[m]);
        current_ = current;
    }
    double current() const noexcept { return current_; }

private:
    double current_ = 0.0, size_ = 0.0;
    double section_[VoiceCoil::kSections] = {}, gain_[VoiceCoil::kSections] = {};   // inductor currents; step impedances
};

} // namespace dsp::circuits::poweramps
