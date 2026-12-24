#pragma once
#include <algorithm>

namespace dsp::circuits::pedals {

/// Output network of a pedal seen from its jack: Rs + Cs in series to the internal signal
/// source, Rp and Cp from the jack to ground. cs = 0: no series capacitor.
struct OutputPort {
    double rs = 0.0, cs = 0.0, rp = 1.0e12, cp = 0.0;
    [[nodiscard]] bool operator==(const OutputPort&) const noexcept = default;
};

/// Input of a pedal as a load on the pedal in front of it (R and C to ground).
struct InputLoad {
    float r = 1.0e6f, c = 0.0f;
};

/**
 * @brief The source impedance in front of a low-impedance pedal input (fuzzes, Treble Booster).
 *
 * The pedal in front delivers its open-circuit voltage; its output impedance
 * (Rs + 1/sCs) || Rp || 1/sCp is put in series with the input here, as one trapezoidal companion:
 * the drop across it is r() * (i + g * h + j). The circuit solves its input with the source
 * voltage effective(v) behind r() and then calls commit() with the input current.
 */
class SourcePort {
public:
    void set(const OutputPort& p, double sampleRate) noexcept {
        const double rp = std::max(p.rp, 1.0e-3);
        rc_ = p.cs > 0.0 ? 1.0 / (2.0 * p.cs * sampleRate) : 0.0;
        g_ = 1.0 / std::max(p.rs + rc_, 1.0e-3);
        gp_ = p.cp > 0.0 ? 2.0 * p.cp * sampleRate : 0.0;
        r_ = 1.0 / (1.0 / rp + g_ + gp_);
        if (rc_ == 0.0) h_ = 0.0;
        if (gp_ == 0.0) j_ = 0.0;
    }
    void reset() noexcept { h_ = j_ = 0.0; }
    /// Resistance in series with the input (ohms).
    [[nodiscard]] double r() const noexcept { return r_; }
    /// Open-circuit voltage minus the part of the drop the capacitors hold.
    [[nodiscard]] double effective(double vOpen) const noexcept { return vOpen - r_ * g_ * h_ - r_ * j_; }
    /// Input current of the solved sample (A, into the pedal).
    void commit(double i) noexcept {
        const double drop = r_ * (i + g_ * h_ + j_);
        h_ += 2.0 * rc_ * (drop - h_) * g_;
        j_ = 2.0 * gp_ * drop - j_;
    }

private:
    double rc_ = 0.0, g_ = 1.0, r_ = 1.0, h_ = 0.0, gp_ = 0.0, j_ = 0.0;
};

} // namespace dsp::circuits::pedals
