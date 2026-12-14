#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

namespace dsp::circuits::poweramps {

/**
 * @brief Vox AC30/6 HT supply, JMI drawing OS/065 issue 4 (11-9-64) plus the
 *        Top Boost feed of OS/010 issue 3 (15-2-65).
 *
 * Topology as drawn:
 *   T2 HT secondary 280-0-280 V (160 mA rating) -> GZ34 full-wave rectifier ->
 *   C39 16 uF reservoir ("raw" node, feeds the output transformer centre tap)
 *   -> CH1 choke (10-20 H, 100 mA) -> C40 16 uF ("320 V" node: EL84 screens via
 *   100 R each, R11/R10 junction, Top Boost feed "C")
 *   -> R11 22k -> C8 8 uF      phase-inverter anode node (PI plates 230 V printed)
 *   -> R10 22k -> C4 8 uF      "290 V" V1 node (290 V printed, was 265 V)
 *   -> 10k -> 32 uF            Top Boost V2 node (290 V printed on OS/010)
 *   -> R42 22k -> C19 32 uF    Vib/Trem node B (V7, V8, V9; 218 V from the printed voltages)
 *
 * Boundaries (not printed on the drawings):
 *   - Mains transformer is ideal (no winding resistance / leakage data).
 *   - Choke: 20 H / 500 R from a surviving Radiospares choke label reported on
 *     voxac30.org.uk (vox_ac30_transformers.html); the drawing gives 10-20 H.
 *   - GZ34 law I = k*V^1.5 from the Mullard GZ34 sheet (same fit as the Bassman
 *     supply, docs/reference-data/bassman-supply).
 *   - Mains 50 Hz (UK); the secondary amplitude is the printed 280 V rms.
 *
 * All seven states (the capacitor voltages and the choke current) are integrated with the trapezoidal rule. The rectifier is solved
 * implicitly (Newton). Load currents are the actual tube currents of the amp;
 * the caller provides them each sample (one-sample explicit coupling to the
 * tube stages, which see rails that move on millisecond time scales).
 */
class ClassA30PowerSupply {
public:
    struct Parameters {
        double secondaryRms = 280.0;   // per half, OS/065
        double mainsHz = 50.0;
        double reservoirF = 16.0e-6;   // C39
        double chokeH = 20.0;          // CH1 (label 20 H)
        double chokeOhm = 500.0;       // CH1 DCR (label)
        double screenNodeF = 16.0e-6;  // C40
        double r11 = 22000.0, c8 = 8.0e-6;    // PI node
        double r10 = 22000.0, c4 = 8.0e-6;    // V1 290 V node
        double rTb = 10000.0, cTb = 32.0e-6;  // Top Boost node (OS/010)
        double r42 = 22000.0, c19 = 32.0e-6;  // Vib/Trem node B (OS/065)
    };
    struct Loads { double plate = 0, screen = 0, phaseInverter = 0, v1 = 0, toneUnit = 0, vibTrem = 0; };
    struct Rails { double raw = 0, screen = 0, phaseInverter = 0, v1 = 0, toneUnit = 0, chokeCurrent = 0, rectifierCurrent = 0, vibTrem = 0; };

    static constexpr double kGz34 = 0.004043457197815738; // A/V^1.5, Mullard GZ34 sheet p3

    ClassA30PowerSupply() noexcept { prepare(192000.0); }

    void setParameters(const Parameters& p) noexcept { p_ = p; updateStep(); }
    [[nodiscard]] const Parameters& getParameters() const noexcept { return p_; }

    void prepare(double rate) noexcept { rate_ = std::max(1000.0, rate); updateStep(); }

    /// Settle to the periodic steady state for constant loads (not real-time; call from reset).
    void settle(const Loads& loads, double seconds = 0.8) noexcept {
        const double peak = p_.secondaryRms * std::sqrt(2.0);
        if (x_[0] <= 1.0) {
            x_ = {peak - 40.0, 0.03, peak - 60.0, peak - 80.0, peak - 80.0, peak - 80.0, peak - 150.0};
            hist_ = {};
        }
        const double savedRate = rate_;
        rate_ = 48000.0; updateStep();
        const int n = static_cast<int>(seconds * rate_);
        for (int i = 0; i < n; ++i) (void)process(loads);
        rate_ = savedRate; updateStep();
    }

    void resetState() noexcept { x_ = {}; hist_ = {}; phase_ = 0.0; }

    /// Advance one sample with the given load currents (A, leaving each node).
    Rails process(const Loads& L) noexcept {
        const double peak = p_.secondaryRms * std::sqrt(2.0);
        phase_ += dPhase_;
        if (phase_ >= 2.0 * std::numbers::pi) phase_ -= 2.0 * std::numbers::pi;
        const double vsec = peak * std::sin(phase_);

        // Unknowns x = [Vr, iL, Vs, Vpi, V1, Vtb, Vb]
        std::array<double, 7> x = x_;
        const double hR = T_ / (2.0 * p_.reservoirF);
        const double hL = T_ / (2.0 * p_.chokeH);
        const double hS = T_ / (2.0 * p_.screenNodeF);
        const double hP = T_ / (2.0 * p_.c8);
        const double h1 = T_ / (2.0 * p_.c4);
        const double hT = T_ / (2.0 * p_.cTb);
        const double hB = T_ / (2.0 * p_.c19);
        const double g11 = 1.0 / p_.r11, g10 = 1.0 / p_.r10, gT = 1.0 / p_.rTb, gB = 1.0 / p_.r42;
        double irect = 0.0;
        for (int it = 0; it < 8; ++it) {
            double di = 0.0;
            irect = rect(vsec, x[0], di);
            // residuals
            const double qR = irect - L.plate - x[1];
            const double eL = x[0] - x[2] - p_.chokeOhm * x[1];
            const double qS = x[1] - L.screen - (x[2] - x[3]) * g11 - (x[2] - x[4]) * g10 - (x[2] - x[5]) * gT - (x[2] - x[6]) * gB;
            const double qP = (x[2] - x[3]) * g11 - L.phaseInverter;
            const double q1 = (x[2] - x[4]) * g10 - L.v1;
            const double qT = (x[2] - x[5]) * gT - L.toneUnit;
            const double qB = (x[2] - x[6]) * gB - L.vibTrem;
            double F[7] = {
                x[0] - x_[0] - hR * (hist_[0] + qR),
                x[1] - x_[1] - hL * (hist_[1] + eL),
                x[2] - x_[2] - hS * (hist_[2] + qS),
                x[3] - x_[3] - hP * (hist_[3] + qP),
                x[4] - x_[4] - h1 * (hist_[4] + q1),
                x[5] - x_[5] - hT * (hist_[5] + qT),
                x[6] - x_[6] - hB * (hist_[6] + qB)};
            double J[7][7] = {};
            J[0][0] = 1.0 - hR * di; J[0][1] = hR;
            J[1][0] = -hL; J[1][1] = 1.0 + hL * p_.chokeOhm; J[1][2] = hL;
            J[2][1] = -hS; J[2][2] = 1.0 + hS * (g11 + g10 + gT + gB); J[2][3] = -hS * g11; J[2][4] = -hS * g10; J[2][5] = -hS * gT; J[2][6] = -hS * gB;
            J[3][2] = -hP * g11; J[3][3] = 1.0 + hP * g11;
            J[4][2] = -h1 * g10; J[4][4] = 1.0 + h1 * g10;
            J[5][2] = -hT * gT; J[5][5] = 1.0 + hT * gT;
            J[6][2] = -hB * gB; J[6][6] = 1.0 + hB * gB;
            double d[7];
            solve7(J, F, d);
            double m = 0.0;
            for (int k = 0; k < 7; ++k) { x[k] -= d[k]; m = std::max(m, std::abs(d[k])); }
            if (m < 1.0e-9) break;
        }
        { double unused = 0.0; irect = rect(vsec, x[0], unused); }
        // commit histories (derivative terms at n+1)
        hist_[0] = irect - L.plate - x[1];
        hist_[1] = x[0] - x[2] - p_.chokeOhm * x[1];
        hist_[2] = x[1] - L.screen - (x[2] - x[3]) * g11 - (x[2] - x[4]) * g10 - (x[2] - x[5]) * gT - (x[2] - x[6]) * gB;
        hist_[3] = (x[2] - x[3]) * g11 - L.phaseInverter;
        hist_[4] = (x[2] - x[4]) * g10 - L.v1;
        hist_[5] = (x[2] - x[5]) * gT - L.toneUnit;
        hist_[6] = (x[2] - x[6]) * gB - L.vibTrem;
        x_ = x;
        rectifier_ = irect;
        return getRails();
    }

    [[nodiscard]] Rails getRails() const noexcept {
        return {x_[0], x_[2], x_[3], x_[4], x_[5], x_[1], rectifier_, x_[6]};
    }

private:
    static double rect(double vsec, double vr, double& di) noexcept {
        // two GZ34 anodes on opposite halves of the 280-0-280 V winding
        double i = 0.0; di = 0.0;
        for (double v : {vsec - vr, -vsec - vr}) {
            if (v > 0.0) { const double r = std::sqrt(v); i += kGz34 * v * r; di -= 1.5 * kGz34 * r; }
        }
        return i;
    }
    static void solve7(double A[7][7], double b[7], double x[7]) noexcept {
        for (int c = 0; c < 7; ++c) {
            int p = c; for (int r = c + 1; r < 7; ++r) if (std::abs(A[r][c]) > std::abs(A[p][c])) p = r;
            if (p != c) { for (int k = 0; k < 7; ++k) std::swap(A[c][k], A[p][k]); std::swap(b[c], b[p]); }
            const double inv = 1.0 / A[c][c];
            for (int r = c + 1; r < 7; ++r) {
                const double f = A[r][c] * inv; if (f == 0.0) continue;
                for (int k = c; k < 7; ++k) A[r][k] -= f * A[c][k];
                b[r] -= f * b[c];
            }
        }
        for (int r = 6; r >= 0; --r) { double s = b[r]; for (int k = r + 1; k < 7; ++k) s -= A[r][k] * x[k]; x[r] = s / A[r][r]; }
    }
    void updateStep() noexcept { T_ = 1.0 / rate_; dPhase_ = 2.0 * std::numbers::pi * p_.mainsHz * T_; }

    Parameters p_{};
    double rate_ = 192000.0, T_ = 1.0 / 192000.0, dPhase_ = 0.0, phase_ = 0.0;
    std::array<double, 7> x_{}, hist_{};
    double rectifier_ = 0.0;
};

} // namespace dsp::circuits::poweramps
