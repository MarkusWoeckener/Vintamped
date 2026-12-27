#pragma once

#include "dsp/circuits/reverb/SpringTank4AB3C1B.h"
#include "dsp/wdf/Triode12AX7.h"

#include <algorithm>
#include <cmath>

namespace dsp::circuits::reverb {

/**
 * @brief Blackface reverb send: paralleled 12AT7 driver (2.2k || 25u cathode, plate on the
 *        supply through the 125A20B reverb transformer) -> 4AB3C1B tank -> output coil.
 *
 * Same circuit and the same models as the reverb path inside AB763CoupledSystem /
 * BlackfacePreamp (issue #32): the driver is a wdf::TriodeStage, the transformer primary
 * sees its 1.5k copper, 25 H magnetizing inductance and the reflected input coil
 * (Accutronics type 4 input A: 0.81 Ohm, 1.27 mH; turns ratio 53.385); the tank runs at
 * 48 kHz or below behind a 6 kHz anti-alias low-pass and is interpolated back. Used by the
 * amps whose network solves the driver grid itself (Blackface '65 1x10, '65 2x12).
 *
 * Per sample: tankOutput() before the network solve (output coil voltage for the recovery
 * grid), gridCurrent() inside the Newton loop, commit() with the converged grid voltage.
 */
class ReverbDriverTank {
public:
    void prepare(double rate) noexcept {
        rate_ = std::max(rate, 1000.0);
        const double dt = 1.0 / rate_;
        constexpr double Lm = 25.0;
        constexpr double N2 = kTurns * kTurns;
        gm_ = dt / (1.5 * Lm);
        coilR_ = N2 * kCoilR;
        coilZL_ = 1.5 * N2 * kCoilL / dt;
        coilG_ = 1.0 / (coilR_ + coilZL_);
        rAc_ = 1.0 / (gm_ + coilG_);
        rTh_ = kRdc + rAc_;
        driver_.prepare(rate_);
        decimation_ = rate_ >= 176400.0 ? 4 : rate_ >= 88200.0 ? 2 : 1;
        tank_.prepare(rate_ / decimation_);
        const double w = std::tan(3.141592653589793 * 6000.0 / rate_);
        const double n = 1.0 / (1.0 + 1.4142135623730951 * w + w * w);
        b0_ = w * w * n; a1_ = 2.0 * (w * w - 1.0) * n; a2_ = (1.0 - 1.4142135623730951 * w + w * w) * n;
        reset(vb_);
    }

    /// Quiescent point at the driver plate supply @p vb; tank and filters cleared.
    void reset(double vb) noexcept {
        vb_ = vb;
        driver_.setSupplyVoltage(static_cast<float>(vb_));
        driver_.reset();
        im_ = im1_ = hm_ = driver_.getDCAnodeCurrent();
        coilI_ = coilI1_ = coilJ_ = 0.0;
        updateSource();
        tank_.reset();
        s1_ = s2_ = i1_ = i2_ = 0.0; accum_ = 0.0; count_ = 0;
        prevOut_ = currOut_ = 0.0f; out_ = 0.0;
    }

    /// Stops the springs; the driver keeps its state.
    void clearSprings() noexcept {
        tank_.reset();
        i1_ = i2_ = 0.0;
        prevOut_ = currOut_ = 0.0f; out_ = 0.0;
    }

    void setSupplyVoltage(double vb) noexcept { vb_ = vb; updateSource(); }

    /// Tank output coil voltage for this sample (interpolated from the tank rate).
    double tankOutput() noexcept {
        double v = currOut_;
        if (decimation_ > 1) {
            const float frac = static_cast<float>(count_) / static_cast<float>(decimation_);
            const double lin = prevOut_ + frac * (currOut_ - prevOut_);
            const double y = b0_ * lin + i1_;
            i1_ = 2.0 * b0_ * lin - a1_ * y + i2_;
            i2_ = b0_ * lin - a2_ * y;
            v = y;
        }
        out_ = v;
        return v;
    }

    /// Driver grid current and its slope at grid voltage @p vs (no change of state). Double
    /// precision: the callers' Newton solves resolve 1e-9 A, the float operating point does not.
    void gridCurrent(double vs, double& ig, double& dig) noexcept {
        ig = 0.0; dig = 0.0;
        if (vs > static_cast<double>(driver_.getCathodeVoltage()) - 1.0)
            driver_.gridCurrentDouble(vs, ig, dig);
    }

    /// Commits the driver at the converged grid voltage, steps the transformer and the tank.
    void commit(double vs) noexcept {
        driver_.commitGridVoltageDouble(vs);
        const float vp = driver_.getPlateVoltage();
        const float ia = driver_.getAnodeCurrent();
        const double vL = (vb_ - kRdc * ia) - vp;
        // BDF2: v = L fs (1.5 i - 2 i[n-1] + 0.5 i[n-2]); no ringing at the sample rate when the
        // driver cuts off, unlike the trapezoidal rule.
        const double im = gm_ * vL + hm_, coil = coilG_ * vL + coilJ_;
        im1_ = im_; im_ = im;
        coilI1_ = coilI_; coilI_ = coil;
        hm_ = (4.0 * im_ - im1_) / 3.0;
        coilJ_ = coilG_ * coilZL_ * (4.0 * coilI_ - coilI1_) / 3.0;
        updateSource();
        // TR3 secondary current into the tank input coil, anti-aliased and decimated.
        const double i = coilI_ * kTurns;
        const double aa = b0_ * i + s1_;
        s1_ = 2.0 * b0_ * i - a1_ * aa + s2_;
        s2_ = b0_ * i - a2_ * aa;
        accum_ += aa;
        if (++count_ >= decimation_) {
            count_ = 0;
            prevOut_ = currOut_;
            currOut_ = tank_.process(static_cast<float>(accum_ / decimation_));
            accum_ = 0.0;
        }
    }

    [[nodiscard]] double supplyCurrent() const noexcept { return driver_.getAnodeCurrent(); }
    [[nodiscard]] double cathodeVoltage() const noexcept { return driver_.getCathodeVoltage(); }
    [[nodiscard]] double driveCurrent() const noexcept { return coilI_ * kTurns; }
    [[nodiscard]] double lastOutput() const noexcept { return out_; }
    [[nodiscard]] const SpringTank4AB3C1B& tank() const noexcept { return tank_; }

private:
    static constexpr double kTurns = 53.385;
    static constexpr double kCoilR = 0.81, kCoilL = 1.27e-3, kRdc = 1500.0;

    void updateSource() noexcept {
        const double J = hm_ + coilJ_;
        driver_.setDynamicPlateLoad(static_cast<float>(vb_ + rAc_ * J), static_cast<float>(rTh_));
    }

    double rate_ = 192000.0, vb_ = 400.0;
    wdf::TriodeStage driver_{22800.0f, 2200.0f, 25.0e-6f, 1000000.0f, 400.0f, 100.0e-9f, 22800.0f,
                             wdf::make12AT7ParallelParams(), 1500.0f};
    double gm_ = 0.0, coilR_ = 0.0, coilZL_ = 0.0, coilG_ = 0.0, rAc_ = 22700.0, rTh_ = 24200.0;
    double im_ = 0.0, im1_ = 0.0, hm_ = 0.0, coilI_ = 0.0, coilI1_ = 0.0, coilJ_ = 0.0;
    SpringTank4AB3C1B tank_;
    int decimation_ = 1, count_ = 0;
    double b0_ = 1.0, a1_ = 0.0, a2_ = 0.0, s1_ = 0.0, s2_ = 0.0, i1_ = 0.0, i2_ = 0.0, accum_ = 0.0, out_ = 0.0;
    float prevOut_ = 0.0f, currOut_ = 0.0f;
};

} // namespace dsp::circuits::reverb
