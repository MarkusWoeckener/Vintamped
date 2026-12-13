#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

namespace dsp::circuits::poweramps {

/**
 * @brief Class-A 15 HT supply, JMI drawing OA/031 (29-4-60).
 *
 * Topology as drawn:
 *   T2 HT secondary 300-0-300 V (120 mA) -> EZ81 full-wave rectifier ->
 *   C40 16 uF 450 V (325 V printed) -> CH1 choke (10-20 H, 100 mA) ->
 *   C41 16 uF (315 V printed): output transformer centre tap, EL84 screens
 *   (100 R each), R4 22k (EF86 node), R16 22k (phase inverter node) and the
 *   Vib/Trem channel.
 *
 * Boundaries (not printed on the drawing):
 *   - EZ81 law I = k*Vd^1.5 per anode, k fitted to the three Philips EZ81
 *     operating rows (9.9.1957; within 1.3 V, docs/reference-data/ez81-philips).
 *   - Transformer: the Philips minimum series resistance for 2x300 V (200 R per
 *     anode) stands for the winding resistance; no leakage inductance.
 *   - Choke: 20 H (upper printed value); DC resistance from the printed drop
 *     325 V -> 315 V at the modelled quiescent current (kChokeOhm).
 *   - Mains 50 Hz (UK); secondary amplitude = printed 300 V rms.
 *   - Vib/Trem channel (V5 ECC83, V6 ECC82, V7 ECC83) is not a signal stage here;
 *     its DC draw is a constant load (vibTremCurrent, see there).
 *
 * States (C40, choke current, C41) use the trapezoidal rule; the rectifier is
 * solved implicitly. Loads are the actual valve currents, supplied each sample.
 */
class ClassA15PowerSupply {
public:
    struct Parameters {
        double secondaryRms = 300.0;
        double mainsHz = 50.0;
        double windingOhm = 200.0;     // per anode (Philips EZ81 minimum Rt for 2x300 V)
        double reservoirF = 16.0e-6;   // C40
        double chokeH = 20.0;          // CH1
        double chokeOhm = 110.0;       // CH1 DCR: (325 - 315) V / ~90 mA quiescent
        double htNodeF = 16.0e-6;      // C41
        // V5/V6/V7 from the printed voltages: V6 cathodes 4 V across R42 1k5 (2.7 mA);
        // V5a and V5b about 0.9 mA each (V5b: (210 - 190) V / R39 22k); V7 about
        // 1 mA. Total about 5.5 mA.
        double vibTremCurrent = 5.5e-3;
    };
    struct Loads { double transformer = 0, screen = 0, preamp = 0; };
    struct Rails { double reservoir = 0, ht = 0, chokeCurrent = 0, rectifierCurrent = 0; };

    static constexpr double kEz81 = 0.0019449; // A/V^1.5 per anode

    ClassA15PowerSupply() noexcept { prepare(48000.0); }

    void setParameters(const Parameters& p) noexcept { p_ = p; updateStep(); }
    [[nodiscard]] const Parameters& getParameters() const noexcept { return p_; }

    void prepare(double rate) noexcept { rate_ = std::max(1000.0, rate); updateStep(); }

    /// Settle to the periodic steady state for constant loads (not real-time; call from reset).
    void settle(const Loads& loads, double seconds = 0.8) noexcept {
        const double peak = p_.secondaryRms * std::sqrt(2.0);
        if (x_[0] <= 1.0) { x_ = {peak - 60.0, 0.09, peak - 70.0}; hist_ = {}; }
        const double savedRate = rate_;
        rate_ = 48000.0; updateStep();
        const int n = static_cast<int>(seconds * rate_);
        for (int i = 0; i < n; ++i) (void)process(loads);
        rate_ = savedRate; updateStep();
    }

    void resetState() noexcept { x_ = {}; hist_ = {}; phase_ = 0.0; }

    Rails process(const Loads& L) noexcept {
        const double peak = p_.secondaryRms * std::sqrt(2.0);
        phase_ += dPhase_;
        if (phase_ >= 2.0 * std::numbers::pi) phase_ -= 2.0 * std::numbers::pi;
        const double vsec = peak * std::sin(phase_);
        std::array<double, 3> x = x_;
        const double hR = T_ / (2.0 * p_.reservoirF);
        const double hL = T_ / (2.0 * p_.chokeH);
        const double hS = T_ / (2.0 * p_.htNodeF);
        const double load = L.transformer + L.screen + L.preamp + p_.vibTremCurrent;
        double irect = 0.0;
        for (int it = 0; it < 8; ++it) {
            double di = 0.0;
            irect = rect(vsec, x[0], di);
            const double qR = irect - x[1];
            const double eL = x[0] - x[2] - p_.chokeOhm * x[1];
            const double qS = x[1] - load;
            double F[3] = {x[0] - x_[0] - hR * (hist_[0] + qR),
                           x[1] - x_[1] - hL * (hist_[1] + eL),
                           x[2] - x_[2] - hS * (hist_[2] + qS)};
            double J[3][3] = {{1.0 - hR * di, hR, 0.0},
                              {-hL, 1.0 + hL * p_.chokeOhm, hL},
                              {0.0, -hS, 1.0}};
            double d[3];
            solve3(J, F, d);
            double m = 0.0;
            for (int k = 0; k < 3; ++k) { x[k] -= d[k]; m = std::max(m, std::abs(d[k])); }
            if (m < 1.0e-9) break;
        }
        { double unused = 0.0; irect = rect(vsec, x[0], unused); }
        hist_[0] = irect - x[1];
        hist_[1] = x[0] - x[2] - p_.chokeOhm * x[1];
        hist_[2] = x[1] - load;
        x_ = x;
        rectifier_ = irect;
        return getRails();
    }

    [[nodiscard]] Rails getRails() const noexcept { return {x_[0], x_[2], x_[1], rectifier_}; }

private:
    /// Both anodes; each solves i = k*(u - i*Rw)^1.5 (u = winding - reservoir). di = d(i)/d(Vr).
    double rect(double vsec, double vr, double& di) const noexcept {
        double i = 0.0; di = 0.0;
        const double rw = p_.windingOhm;
        for (double u : {vsec - vr, -vsec - vr}) {
            if (u <= 0.0) continue;
            // Newton on g(j) = j - k*(u - j*rw)^1.5, start from the resistor limit
            double j = std::min(u / rw, kEz81 * u * std::sqrt(u));
            for (int n = 0; n < 30; ++n) {
                const double vd = std::max(u - j * rw, 0.0);
                const double sq = std::sqrt(vd);
                const double g = j - kEz81 * vd * sq;
                const double dg = 1.0 + 1.5 * kEz81 * sq * rw;
                const double step = g / dg;
                j -= step;
                if (std::abs(step) < 1.0e-12) break;
            }
            j = std::max(j, 0.0);
            const double sq = std::sqrt(std::max(u - j * rw, 0.0));
            // dj/du = 1.5 k sq / (1 + 1.5 k sq rw); du/dVr = -1
            di -= 1.5 * kEz81 * sq / (1.0 + 1.5 * kEz81 * sq * rw);
            i += j;
        }
        return i;
    }
    static void solve3(double A[3][3], double b[3], double x[3]) noexcept {
        for (int c = 0; c < 3; ++c) {
            int p = c; for (int r = c + 1; r < 3; ++r) if (std::abs(A[r][c]) > std::abs(A[p][c])) p = r;
            if (p != c) { for (int k = 0; k < 3; ++k) std::swap(A[c][k], A[p][k]); std::swap(b[c], b[p]); }
            const double inv = 1.0 / A[c][c];
            for (int r = c + 1; r < 3; ++r) { const double f = A[r][c] * inv; if (f == 0.0) continue; for (int k = c; k < 3; ++k) A[r][k] -= f * A[c][k]; b[r] -= f * b[c]; }
        }
        for (int r = 2; r >= 0; --r) { double s = b[r]; for (int k = r + 1; k < 3; ++k) s -= A[r][k] * x[k]; x[r] = s / A[r][r]; }
    }
    void updateStep() noexcept { T_ = 1.0 / rate_; dPhase_ = 2.0 * std::numbers::pi * p_.mainsHz * T_; }

    Parameters p_{};
    double rate_ = 48000.0, T_ = 1.0 / 48000.0, dPhase_ = 0.0, phase_ = 0.0;
    std::array<double, 3> x_{}, hist_{};
    double rectifier_ = 0.0;
};

} // namespace dsp::circuits::poweramps
