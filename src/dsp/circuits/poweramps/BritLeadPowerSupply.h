#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

namespace dsp::circuits::poweramps {

/**
 * @brief Marshall JCM800 2203 (100 W) HT supply, issue #43.
 *
 * Topology as drawn on Marshall "2203 STD Output Stage & PSU" (issue 6,
 * 7-12-88; drtube.com/schematics/marshall/2203pwrm.gif) and "2203 STD Preamp"
 * (issue 4, 19-5-88; .../2203prem.gif):
 *
 *   T1 mains TX T4145, HT winding B1-Gy (centre tap Ye "C.T. unused")
 *   -> D2..D5 4x 1N4007 bridge across the whole winding
 *   -> C23 50+50 uF in parallel ("raw" node: HT fuse T1A, OT centre tap = anodes)
 *   -> T3 choke -> C22 50+50 uF in parallel ("screen" node: R35-R38 1k 5 W)
 *   -> R29 10k 1 W -> node X with C21 50 uF (V3 phase inverter, V2a via R12 100k,
 *      V2b cathode follower anode)
 *   -> R8 10k 1 W -> C21 50 uF (V1a via R4 100k, V1b via R7 100k)
 *
 * Values the drawings do not print:
 *   - Mains transformer: Hammond 290HX, the drop-in replacement listed for the
 *     "JCM 800 & JMP 100 watt" (drawing hammfg.com/files/parts/pdf/290HX.pdf):
 *     no-load secondary GRY-BLU 370.3 V with 120 V on ORG-RED, ORG-VIO (240 V
 *     tap) 241.6 V in that test, DCR secondary 21.08 Ohm, DCR ORG-VIO 4.830 Ohm.
 *     With 240 V UK mains on the 240 V tap the open-circuit secondary is
 *     370.3 * 240 / 241.6 = 367.8 V rms. The source resistance is the secondary
 *     DCR plus the primary DCR referred through (370.3/241.6)^2: 32.43 Ohm.
 *     Cross-check: 370.3 V - 0.42 A * 32.43 Ohm = 356.7 V, Hammond's full-load
 *     rating is 356 V (175-0-175 V) at 420 mA. Leakage inductance and
 *     magnetising current are not given and not modelled (ideal mains, 50 Hz).
 *   - Choke T3: Hammond 194F (replacement listed for the JCM 800 100 W):
 *     5 H at 120 mA, DCR 115 Ohm.
 *   - 1N4007: SPICE model IS = 7.02767 nA, N = 1.80803, RS = 34.15 mOhm (the
 *     widely distributed LTspice standard.dio model; gives 0.91 V at 1 A,
 *     datasheet maximum 1.1 V). Two diodes conduct in series.
 *
 * All five states (four capacitor voltages and the choke current) use the
 * trapezoidal rule; the bridge current is solved implicitly (the linear part is
 * eliminated exactly, leaving a scalar Newton solve of the diode law). Loads are the actual tube
 * currents; the caller passes them each step (one-step explicit coupling).
 */
class BritLeadPowerSupply {
public:
    struct Parameters {
        double secondaryOpenRms = 370.3 * 240.0 / 241.6;          // V, whole HT winding
        double sourceOhm = 21.08 + 4.830 * (370.3 / 241.6) * (370.3 / 241.6);
        double mainsHz = 50.0;
        double c23 = 100.0e-6;   // 50+50 uF parallel
        double chokeH = 5.0;     // Hammond 194F
        double chokeOhm = 115.0; // Hammond 194F
        double c22 = 100.0e-6;   // 50+50 uF parallel
        double r29 = 10000.0, c21x = 50.0e-6;  // node X
        double r8 = 10000.0, c21v1 = 50.0e-6;  // V1 node
    };
    /// Currents leaving each node (A).
    struct Loads { double plate = 0, screen = 0, x = 0, v1 = 0; };
    struct Rails { double raw = 0, screen = 0, x = 0, v1 = 0, chokeCurrent = 0, rectifierCurrent = 0; };

    static constexpr double kDiodeIs = 7.02767e-9;
    static constexpr double kDiodeN = 1.80803;
    static constexpr double kDiodeRs = 0.0341512;
    static constexpr double kVt = 0.025865; // kT/q at 27 C (SPICE default)

    BritLeadPowerSupply() noexcept { prepare(48000.0); }

    void setParameters(const Parameters& p) noexcept { p_ = p; updateStep(); }
    [[nodiscard]] const Parameters& getParameters() const noexcept { return p_; }

    void prepare(double rate) noexcept { rate_ = std::max(1000.0, rate); updateStep(); }

    /// Settle to the periodic steady state for constant loads (not real-time).
    void settle(const Loads& loads, double seconds = 1.0) noexcept {
        if (x_[0] <= 1.0) {
            const double peak = p_.secondaryOpenRms * std::sqrt(2.0);
            x_ = {peak - 30.0, loads.screen + loads.x + loads.v1, peak - 40.0, peak - 110.0, peak - 120.0};
            hist_ = {};
        }
        const int n = static_cast<int>(seconds * rate_);
        for (int i = 0; i < n; ++i) (void)process(loads);
    }

    void resetState() noexcept { x_ = {}; hist_ = {}; phase_ = 0.0; iRect_ = 0.0; lastI_ = 0.0; }

    /// Advance one step with the given load currents.
    ///
    /// Trapezoidal rule on all five states. Everything behind C23 is linear, so the
    /// unknowns y = [iL, Vs, Vx, V1] are an affine function of Vr (constant 4x4
    /// inverse, see updateStep), and Vr is affine in the bridge current. That leaves
    /// one scalar equation, the diode law of the bridge, solved by Newton: the step
    /// is the exact solution of the discretised circuit, not a truncated iteration.
    Rails process(const Loads& L) noexcept {
        const double peak = p_.secondaryOpenRms * std::sqrt(2.0);
        phase_ += dPhase_;
        if (phase_ >= 2.0 * std::numbers::pi) phase_ -= 2.0 * std::numbers::pi;
        const double vsec = std::abs(peak * std::sin(phase_)); // full-wave bridge

        const double g29 = 1.0 / p_.r29, g8 = 1.0 / p_.r8;
        // right-hand sides of the linear block for Vr = 0
        const double c[4] = {x_[1] + hL_ * hist_[1],
                             x_[2] + hS_ * (hist_[2] - L.screen),
                             x_[3] + hX_ * (hist_[3] - L.x),
                             x_[4] + h1_ * (hist_[4] - L.v1)};
        double y0[4];
        for (int r = 0; r < 4; ++r)
            y0[r] = minv_[r][0] * c[0] + minv_[r][1] * c[1] + minv_[r][2] * c[2] + minv_[r][3] * c[3];
        // C23 node: Vr = A + B * i_bridge
        const double den = 1.0 + hR_ * w_[0];
        const double A = (x_[0] + hR_ * (hist_[0] - L.plate - y0[0])) / den;
        const double B = hR_ / den;
        double unused = 0.0;
        const double irect = rectWith(vsec - A, p_.sourceOhm + 2.0 * kDiodeRs + B, unused);
        const double vr = A + B * irect;
        std::array<double, 5> x{vr, y0[0] + w_[0] * vr, y0[1] + w_[1] * vr, y0[2] + w_[2] * vr, y0[3] + w_[3] * vr};

        hist_[0] = irect - L.plate - x[1];
        hist_[1] = x[0] - x[2] - p_.chokeOhm * x[1];
        hist_[2] = x[1] - L.screen - (x[2] - x[3]) * g29;
        hist_[3] = (x[2] - x[3]) * g29 - L.x - (x[3] - x[4]) * g8;
        hist_[4] = (x[3] - x[4]) * g8 - L.v1;
        x_ = x;
        iRect_ = irect;
        return getRails();
    }

    [[nodiscard]] Rails getRails() const noexcept {
        return {x_[0], x_[2], x_[3], x_[4], x_[1], iRect_};
    }

    /// Bridge current for a forward voltage v across (two diodes + source resistance).
    /// di = d i / d v. Public for tests.
    [[nodiscard]] double rect(double v, double& di) const noexcept {
        return rectWith(v, p_.sourceOhm + 2.0 * kDiodeRs, di);
    }

    /// Current i >= 0 solving 2*N*Vt*ln(1 + i/Is) + r*i = v (two 1N4007 in series
    /// with a total linear resistance r); 0 when v <= 0.
    [[nodiscard]] double rectWith(double v, double r, double& di) const noexcept {
        di = 0.0;
        if (v <= 0.0) return 0.0;
        const double nvt2 = 2.0 * kDiodeN * kVt;
        // f(i) is concave and increasing. Start from the last solution (warm start)
        // if it lies left of the root, else from the upper bound v/r; from the left
        // Newton climbs monotonically, from the right it lands left of the root first.
        double i = v / r;
        if (lastI_ > 0.0 && lastI_ < i
            && nvt2 * std::log1p(lastI_ / kDiodeIs) + r * lastI_ - v < 0.0) i = lastI_;
        for (int k = 0; k < 40; ++k) {
            const double f = nvt2 * std::log1p(i / kDiodeIs) + r * i - v;
            const double fp = nvt2 / (kDiodeIs + i) + r;
            double next = i - f / fp;
            if (next <= 0.0) next = 0.1 * i;
            const bool done = std::abs(next - i) <= 1.0e-12 + 1.0e-10 * i;
            i = next;
            if (done) break;
        }
        lastI_ = i;
        di = 1.0 / (nvt2 / (kDiodeIs + i) + r);
        return i;
    }

private:
    void updateStep() noexcept {
        T_ = 1.0 / rate_;
        dPhase_ = 2.0 * std::numbers::pi * p_.mainsHz * T_;
        hR_ = T_ / (2.0 * p_.c23);
        hL_ = T_ / (2.0 * p_.chokeH);
        hS_ = T_ / (2.0 * p_.c22);
        hX_ = T_ / (2.0 * p_.c21x);
        h1_ = T_ / (2.0 * p_.c21v1);
        const double g29 = 1.0 / p_.r29, g8 = 1.0 / p_.r8;
        // Linear block in y = [iL, Vs, Vx, V1] (trapezoidal residuals of choke, C22,
        // C21 at X, C21 at V1); Vr enters only the choke row, with coefficient hL.
        double M[4][4] = {{1.0 + hL_ * p_.chokeOhm, hL_, 0.0, 0.0},
                          {-hS_, 1.0 + hS_ * g29, -hS_ * g29, 0.0},
                          {0.0, -hX_ * g29, 1.0 + hX_ * (g29 + g8), -hX_ * g8},
                          {0.0, 0.0, -h1_ * g8, 1.0 + h1_ * g8}};
        double I[4][4] = {{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}};
        for (int c = 0; c < 4; ++c) { // Gauss-Jordan; M is diagonally dominant
            const double inv = 1.0 / M[c][c];
            for (int k = 0; k < 4; ++k) { M[c][k] *= inv; I[c][k] *= inv; }
            for (int r = 0; r < 4; ++r) {
                if (r == c) continue;
                const double f = M[r][c];
                for (int k = 0; k < 4; ++k) { M[r][k] -= f * M[c][k]; I[r][k] -= f * I[c][k]; }
            }
        }
        for (int r = 0; r < 4; ++r) {
            for (int k = 0; k < 4; ++k) minv_[r][k] = I[r][k];
            w_[r] = hL_ * I[r][0];
        }
    }

    Parameters p_{};
    double rate_ = 48000.0, T_ = 1.0 / 48000.0, dPhase_ = 0.0, phase_ = 0.0;
    std::array<double, 5> x_{}, hist_{};
    double iRect_ = 0.0;
    double hR_ = 0, hL_ = 0, hS_ = 0, hX_ = 0, h1_ = 0;
    double minv_[4][4] = {};
    double w_[4] = {};
    mutable double lastI_ = 0.0; // warm start of the diode-law solve (not part of the circuit state)
};

} // namespace dsp::circuits::poweramps
