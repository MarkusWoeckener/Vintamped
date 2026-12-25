#pragma once

#include <algorithm>
#include <cmath>

namespace dsp::circuits::pedals {

/**
 * @brief Building blocks of the NE570 compander, one channel each (ON Semiconductor NE570/D).
 *
 * The rectifier (10k input) charges C_rect through 10k: a mean value of |v| with the time
 * constant 10k C_rect. The mean sets the gain cell, whose output current for a voltage v is
 *
 *     i = 2 |v|_mean v / (R1 R2 I_B),    R1 = 10k, R2 = 20k, I_B = 140 uA
 *
 * i.e. a conductance proportional to the mean, 1 / 20k at |v|_mean = 0.7 V (0 dBm sine).
 * The ripple of the mean at low notes modulates the gain, as in the chip.
 */
class CompanderCell {
public:
    static constexpr double kR3 = 20.0e3, kR1 = 10.0e3, kR2 = 20.0e3, kBias = 140.0e-6;
    /// Output op-amp: rests at 1.8 V (1 + 20k / 30k) = 3.0 V and swings from 0.7 V to 1.4 V below
    /// the 9 V supply.
    static constexpr double kSwingDown = -2.3, kSwingUp = 4.6;
    /// Rectifier bias current (data sheet: below 0.1 uA): the mean never falls to zero.
    static constexpr double kFloor = 50.0e-9 * kR1;

    void prepare(double sampleRate, double cRect) noexcept { decay_ = 1.0 - std::exp(-1.0 / (sampleRate * kR1 * cRect)); }
    void reset() noexcept { mean_ = 0.0; }

    /// Moves the mean on with the rectifier input voltage; returns the cell's conductance.
    [[nodiscard]] inline double track(double v) noexcept {
        mean_ += decay_ * (std::abs(v) - mean_);
        return (mean_ + kFloor) * (2.0 / (kR1 * kR2 * kBias));
    }
    [[nodiscard]] double mean() const noexcept { return mean_; }

private:
    double decay_ = 0.0, mean_ = 0.0;
};

/// Expander: gain cell into the inverting input, R3 as feedback.
class Expander {
public:
    void prepare(double sampleRate, double cRect) noexcept { cell_.prepare(sampleRate, cRect); }
    void reset() noexcept { cell_.reset(); }
    [[nodiscard]] inline double process(double v) noexcept {
        return std::clamp(-CompanderCell::kR3 * cell_.track(v) * v, CompanderCell::kSwingDown, CompanderCell::kSwingUp);
    }

private:
    CompanderCell cell_;
};

/**
 * @brief Compressor: the input currents enter the inverting input, the gain cell and the
 * rectifier sit in the feedback. Two resistors of 10k with 10u to ground from their junction
 * hold the operating point. The op-amp (1 MHz, like a 741) limits the gain when the
 * cell is nearly off, at the start of a note after silence.
 */
class Compressor {
public:
    void prepare(double sampleRate, double cRect) noexcept {
        cell_.prepare(sampleRate, cRect);
        T_ = 1.0 / sampleRate;
        rcDc_ = T_ / (2.0 * kCDc);
        reset();
    }
    void reset() noexcept { cell_.reset(); out_ = sDc_ = node_ = 0.0; }

    /// Output for the input sources seen as a Norton current into, and a conductance at, the inverting input.
    [[nodiscard]] inline double process(double iSource, double gSource) noexcept {
        const double gCell = cell_.track(out_);
        // Junction m of the two 10k: (out - m) / 10k + (n - m) / 10k = (m - s) / rc.
        const double a = 1.0 / (2.0 + kRDc / rcDc_);          // share of out and of n in m
        const double m0 = a * sDc_ * kRDc / rcDc_;
        const double g = gSource + 1.0 / kR4 + (1.0 - a) / kRDc;
        // Node n: n g = iSource + gCell out + (a out + m0) / 10k; out' = -w n.
        const double nOut = (gCell + a / kRDc) / g, n0 = (iSource + m0 / kRDc) / g;
        const double w = T_ * kUnityGain;
        out_ = std::clamp((out_ - w * n0) / (1.0 + w * nOut), CompanderCell::kSwingDown, CompanderCell::kSwingUp);
        node_ = n0 + nOut * out_;
        const double m = a * (out_ + node_) + m0;
        sDc_ += 2.0 * (m - sDc_);
        return out_;
    }
    /// Voltage of the inverting input after process().
    [[nodiscard]] double inputNode() const noexcept { return node_; }

private:
    static constexpr double kRDc = 10.0e3, kCDc = 10.0e-6, kR4 = 30.0e3;
    static constexpr double kUnityGain = 2.0 * 3.14159265358979323846 * 1.0e6;

    CompanderCell cell_;
    double T_ = 1.0 / 48000.0, rcDc_ = 1.0, out_ = 0.0, sDc_ = 0.0, node_ = 0.0;
};

} // namespace dsp::circuits::pedals
