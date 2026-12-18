#pragma once

#include "dsp/wdf/Double4.h"

#include <algorithm>
#include <cmath>

namespace dsp::circuits::pedals {

/**
 * @brief Data-sheet parameters of a voltage-feedback op-amp with one dominant pole.
 *
 * gbwHz      unity-gain bandwidth (Hz)
 * slewVperUs slew rate (V/us)
 * aol        DC open-loop gain (V/V)
 * vPos/vNeg  output swing limits relative to the pedal's bias rail (V)
 */
struct OpAmpSpec {
    double gbwHz = 1.0e6;
    double slewVperUs = 0.5;
    double aol = 2.0e5;
    double vPos = 3.5;
    double vNeg = -3.5;
};

/**
 * @brief Dominant-pole op-amp with slew-rate limit and output swing limit.
 *
 * Macro-model of a compensated two-stage op-amp (741, LM308, 4558, ...): the input
 * differential pair delivers a current I_tail * tanh(v_d / V_lin) into the compensation
 * capacitor, so the output moves at
 *
 *     dx/dt = SR * tanh(w_t * v_d / SR) - w_p * x,      w_t = 2 pi GBW, w_p = w_t / A_ol
 *
 * Small signals see the single-pole open-loop gain A_ol * w_p / (s + w_p) (gain-bandwidth
 * product GBW); large differential voltages saturate the pair and the output slews at
 * SR. The output is clamped to the supply swing (anti-windup: the integrator state is
 * clamped too).
 *
 * The caller describes the feedback network by v- = alpha * x + gamma for the current
 * sample (alpha, gamma from its own capacitor companion models), so the closed loop is
 * solved implicitly (exponentially fitted theta-method, monotone scalar Newton with bracket).
 */
class OpAmpStage {
public:
    void prepare(double sampleRate, const OpAmpSpec& spec) noexcept {
        spec_ = spec;
        T_ = 1.0 / std::max(sampleRate, 1000.0);
        wt_ = 2.0 * 3.14159265358979323846 * spec.gbwHz;
        sr_ = spec.slewVperUs * 1.0e6;
        wp_ = wt_ / std::max(spec.aol, 1.0);
        thetaAlpha_ = -1.0;
        reset();
    }

    void reset() noexcept { x_ = 0.0; g_ = 0.0; }

    [[nodiscard]] double output() const noexcept { return x_; }
    [[nodiscard]] const OpAmpSpec& spec() const noexcept { return spec_; }

    /**
     * @brief Advance one sample.
     * @param vPlus non-inverting input voltage
     * @param alpha dv-/dx of the feedback network this sample (0 <= alpha <= 1)
     * @param gamma v- at x = 0 this sample
     * @return output voltage
     */
    [[nodiscard]] inline double solve(double vPlus, double alpha, double gamma) noexcept {
        if (alpha != thetaAlpha_) updateTheta(alpha);
        const double x0 = x_;
        const double k = wt_ / sr_;
        const double tTheta = T_ * theta_;
        const double d = 1.0 + tTheta * wp_;
        const double c = x0 + T_ * (1.0 - theta_) * g_;
        // f(x) = x*d - c - T*theta*SR*tanh(k*(vPlus - alpha*x - gamma)), strictly increasing.
        double lo = (c - tTheta * sr_) / d;
        double hi = (c + tTheta * sr_) / d;
        // Linear (unsaturated) estimate, clipped into the bracket.
        double x = (c + tTheta * wt_ * (vPlus - gamma)) / (d + tTheta * wt_ * alpha);
        x = std::clamp(x, lo, hi);
        double th = 0.0;
        for (int it = 0; it < 40; ++it) {
            th = tanhInline(k * (vPlus - alpha * x - gamma));
            const double f = x * d - c - tTheta * sr_ * th;
            if (f > 0.0) hi = x; else lo = x;
            const double slope = 1.0 - th * th;
            double xn = x - f / (d + tTheta * wt_ * alpha * slope);
            if (!(xn >= lo && xn <= hi)) xn = 0.5 * (lo + hi);
            const double step = xn - x;
            x = xn;
            // Quadratic convergence: the error left after a step below 0.1 uV is under 1e-12 V;
            // tanh follows the last step with its own slope.
            if (std::abs(step) < 1.0e-7) {
                th -= slope * k * alpha * step;
                break;
            }
        }
        g_ = sr_ * th - wp_ * x;
        if (x > spec_.vPos || x < spec_.vNeg) {
            x = std::clamp(x, spec_.vNeg, spec_.vPos);
            g_ = 0.0; // output stage saturated: the internal node stops at the rail
        }
        x_ = x;
        return x_;
    }

private:
    /// tanh(z): Taylor series below 0.05 (relative error under 1e-12), else from exp(2 z).
    [[nodiscard]] static double tanhInline(double z) noexcept {
        const double z2 = z * z;
        if (z2 < 0.0025) return z * (1.0 + z2 * (-1.0 / 3 + z2 * (2.0 / 15 - z2 * (17.0 / 315))));
        return 1.0 - 2.0 / (wdf::expInline(2.0 * std::clamp(z, -20.0, 20.0)) + 1.0);
    }

    OpAmpSpec spec_{};
    double T_ = 1.0 / 48000.0;
    double wt_ = 2.0 * 3.14159265358979323846 * 1.0e6;
    double sr_ = 0.5e6;
    double wp_ = 31.4;
    double x_ = 0.0;
    double g_ = 0.0;          // dx/dt at the last sample (theta-method history)
    double theta_ = 1.0;
    double thetaAlpha_ = -1.0;

    // Exponentially fitted theta-method: the linear closed-loop pole a = w_t*alpha + w_p
    // maps to exp(-a T) exactly (theta -> 1/2 for slow poles, -> 1 (backward Euler) for
    // poles far above Nyquist, so low-gain settings stay free of Nyquist ringing).
    void updateTheta(double alpha) noexcept {
        thetaAlpha_ = alpha;
        const double aT = (wt_ * alpha + wp_) * T_;
        if (aT < 1.0e-4) { theta_ = 0.5; return; }
        const double e = std::exp(-aT);
        theta_ = std::clamp((1.0 - aT - e) / (aT * (e - 1.0)), 0.5, 1.0);
    }
};

} // namespace dsp::circuits::pedals
