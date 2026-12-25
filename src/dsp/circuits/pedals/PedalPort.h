#pragma once
#include <algorithm>
#include <array>
#include <cstddef>

namespace dsp::circuits::pedals {

/// Output network of a pedal seen from its jack: Rs + Cs in series to the internal signal
/// source, Rp and Cp from the jack to ground. cs = 0: no series capacitor. The
/// sections R || C lie in series with Rs (partial fractions of an RC network, r = 0: unused).
struct OutputPort {
    double rs = 0.0, cs = 0.0, rp = 1.0e12, cp = 0.0;
    struct Section { double r = 0.0, c = 0.0; [[nodiscard]] bool operator==(const Section&) const noexcept = default; };
    static constexpr size_t kSections = 6;
    std::array<Section, kSections> sections{};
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
 * (Rs + 1/sCs + sections) || Rp || 1/sCp is put in series with the input here, as one trapezoidal companion:
 * the drop across it is r() * (i + g * h + j). The circuit solves its input with the source
 * voltage effective(v) behind r() and then calls commit() with the input current.
 */
class SourcePort {
public:
    void set(const OutputPort& p, double sampleRate) noexcept {
        const double rp = std::max(p.rp, 1.0e-3);
        rc_ = p.cs > 0.0 ? 1.0 / (2.0 * p.cs * sampleRate) : 0.0;
        double series = p.rs + rc_;
        for (size_t k = 0; k < sections_.size(); ++k) {
            auto& x = sections_[k];
            const auto& in = p.sections[k];
            x.g = in.r > 0.0 ? 2.0 * in.c * sampleRate : 0.0;
            x.r = in.r > 0.0 ? 1.0 / (1.0 / in.r + x.g) : 0.0;
            if (x.g == 0.0) x.j = 0.0;
            series += x.r;
        }
        g_ = 1.0 / std::max(series, 1.0e-3);
        gp_ = p.cp > 0.0 ? 2.0 * p.cp * sampleRate : 0.0;
        r_ = 1.0 / (1.0 / rp + g_ + gp_);
        if (rc_ == 0.0) h_ = 0.0;
        if (gp_ == 0.0) j_ = 0.0;
    }
    void reset() noexcept {
        h_ = j_ = i_ = 0.0;
        for (auto& x : sections_) x.j = 0.0;
    }
    /// Resistance in series with the input (ohms).
    [[nodiscard]] double r() const noexcept { return r_; }
    /// Open-circuit voltage minus the part of the drop the capacitors hold.
    [[nodiscard]] double effective(double vOpen) const noexcept { return vOpen - r_ * g_ * held() - r_ * j_; }
    /// Input current of the solved sample (A, into the pedal).
    void commit(double i) noexcept {
        i_ = i;
        const double held = this->held(), drop = r_ * (i + g_ * held + j_);
        const double series = (drop - held) * g_;
        h_ += 2.0 * rc_ * series;
        for (auto& x : sections_) x.j = 2.0 * x.g * x.r * (series + x.j) - x.j;
        j_ = 2.0 * gp_ * drop - j_;
    }
    /// Input current of the last sample.
    [[nodiscard]] double current() const noexcept { return i_; }

private:
    /// Voltage the series capacitors hold at the start of the sample.
    [[nodiscard]] double held() const noexcept {
        double v = h_;
        for (const auto& x : sections_) v += x.r * x.j;
        return v;
    }

    double rc_ = 0.0, g_ = 1.0, r_ = 1.0, h_ = 0.0, gp_ = 0.0, j_ = 0.0, i_ = 0.0;
    struct Companion { double g = 0.0, r = 0.0, j = 0.0; };
    std::array<Companion, OutputPort::kSections> sections_{};
};

} // namespace dsp::circuits::pedals
