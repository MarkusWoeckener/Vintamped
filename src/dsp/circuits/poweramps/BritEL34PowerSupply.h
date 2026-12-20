#pragma once

#include "TweedPowerSupply.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

namespace dsp::circuits::poweramps {

/**
 * @brief Brit EL34 HT supply (100 W and 50 W versions), as drawn on the Unicord drawings
 *        70-6-11 (1959) and 70-19-11 (1987):
 *
 *   100 W: 4x silicon diodes as a bridge across the whole HT winding -> reservoir 2x 100 uF
 *          in series (50 uF; the centre of the stack is tied to the winding centre tap and
 *          only balances the two capacitors) = anodes (OT centre tap) -> choke -> screen node
 *          2x 100 uF in series (50 uF, 2x 56k bleeders) -> 20k 1 W -> phase inverter node
 *          50 + 50 uF (100 uF).
 *   50 W:  2 silicon diodes, full wave from the centre-tapped winding -> 2x 50 uF in
 *          parallel (100 uF) = anodes -> choke -> screen node 50 uF -> 10k + 10k 1 W ->
 *          phase inverter node 50 uF.
 *   The V2 and V1 nodes behind the phase inverter node (10k / 50 uF each) belong to the
 *   preamp network (BritEL34Preamp); their current is a load on the phase inverter node.
 *
 * Parts the drawings do not specify (see docs/brit-el34-reference.md):
 *   - 100 W mains transformer: Hammond 290HX (listed drop-in for the JMP/JCM800 100 W),
 *     367.8 V rms open circuit on 240 V mains, source resistance 32.43 Ohm (as the Brit Lead
 *     2203 supply).
 *   - 50 W mains transformer: Hammond 290GX (listed drop-in for the JMP 50 W): 705.03 V CT
 *     no load at 240 V, DCR RED-RED 91.5 Ohm, primary BLU-YEL 6.03 Ohm. Per half winding:
 *     352.5 V rms, 45.75 + 6.03 * (352.5 / 240)^2 = 58.76 Ohm.
 *   - 100 W choke: 3 H, 110 Ohm (Dagnall C1999 / Drake 352-114, the 1968-70 parts).
 *   - 50 W choke: Hammond 194F 5 H, 115 Ohm (listed drop-in for the JMP 50 W).
 *   - Diodes: 1N4007 SPICE model, as the Brit Lead supply.
 *
 * The Brit KT66 '65 head (BritKT66HeadPower) uses the same network with a GZ34 valve rectifier
 * (TweedPowerSupply::gz34Anode, the law fitted to the Mullard sheet) and draws its anode current
 * from the screen node, as its drawing shows.
 *
 * Trapezoidal rule on all four states (reservoir, choke current, screen, PI node); the
 * linear part behind the reservoir is eliminated exactly, leaving a scalar Newton solve of
 * the diode law.
 */
class BritEL34PowerSupply {
public:
    struct Parameters {
        bool bridge = true;              // true: bridge across the whole winding; false: CT full wave
        bool gz34 = false;               // true: GZ34 full-wave valve rectifier (Brit KT66 '65 head)
        double openRms = 370.3 * 240.0 / 241.6; // conducting winding (whole for the bridge, half for CT)
        double sourceOhm = 21.08 + 4.830 * (370.3 / 241.6) * (370.3 / 241.6);
        double mainsHz = 50.0;
        double cReservoir = 50.0e-6;
        double chokeH = 3.0, chokeOhm = 110.0;
        double cScreen = 50.0e-6;
        double rPI = 20.0e3, cPI = 100.0e-6;
    };
    static Parameters hundredWatt() noexcept { return {}; }
    static Parameters fiftyWatt() noexcept {
        Parameters p;
        p.bridge = false;
        p.openRms = 705.03 / 2.0;
        p.sourceOhm = 91.5 / 2.0 + 6.03 * (352.515 / 240.0) * (352.515 / 240.0);
        p.cReservoir = 100.0e-6;
        p.chokeH = 5.0; p.chokeOhm = 115.0;
        p.cScreen = 50.0e-6;
        p.rPI = 20.0e3; p.cPI = 50.0e-6;
        return p;
    }

    struct Loads { double plate = 0, screen = 0, pi = 0; };
    struct Rails { double raw = 0, screen = 0, pi = 0, chokeCurrent = 0, rectifierCurrent = 0; };

    static constexpr double kDiodeIs = 7.02767e-9;
    static constexpr double kDiodeN = 1.80803;
    static constexpr double kDiodeRs = 0.0341512;
    static constexpr double kVt = 0.025865;

    BritEL34PowerSupply() noexcept { prepare(48000.0); }

    void setParameters(const Parameters& p) noexcept { p_ = p; updateStep(); }
    [[nodiscard]] const Parameters& getParameters() const noexcept { return p_; }
    void prepare(double rate) noexcept { rate_ = std::max(1000.0, rate); updateStep(); }

    void resetState() noexcept { x_ = {}; hist_ = {}; phase_ = 0.0; iRect_ = 0.0; lastI_ = 0.0; }

    /// Settle to the periodic steady state for constant loads (not real-time).
    void settle(const Loads& loads, double seconds = 1.0) noexcept {
        if (x_[0] <= 1.0) {
            const double peak = p_.openRms * std::sqrt(2.0);
            x_ = {peak - 30.0, loads.screen + loads.pi, peak - 40.0, peak - 110.0};
            hist_ = {};
        }
        const int n = static_cast<int>(seconds * rate_);
        for (int i = 0; i < n; ++i) (void)process(loads);
    }

    Rails process(const Loads& L) noexcept {
        const double peak = p_.openRms * std::sqrt(2.0);
        phase_ += dPhase_;
        if (phase_ >= 2.0 * std::numbers::pi) phase_ -= 2.0 * std::numbers::pi;
        const double vsec = std::abs(peak * std::sin(phase_));

        const double gPI = 1.0 / p_.rPI;
        const double c[3] = {x_[1] + hL_ * hist_[1],
                             x_[2] + hS_ * (hist_[2] - L.screen),
                             x_[3] + hP_ * (hist_[3] - L.pi)};
        double y0[3];
        for (int r = 0; r < 3; ++r) y0[r] = minv_[r][0] * c[0] + minv_[r][1] * c[1] + minv_[r][2] * c[2];
        const double den = 1.0 + hR_ * w_[0];
        const double A = (x_[0] + hR_ * (hist_[0] - L.plate - y0[0])) / den;
        const double B = hR_ / den;
        const double irect = rect(vsec - A, p_.sourceOhm + (p_.gz34 ? 0.0 : diodes() * kDiodeRs) + B);
        const double vr = A + B * irect;
        std::array<double, 4> x{vr, y0[0] + w_[0] * vr, y0[1] + w_[1] * vr, y0[2] + w_[2] * vr};

        hist_[0] = irect - L.plate - x[1];
        hist_[1] = x[0] - x[2] - p_.chokeOhm * x[1];
        hist_[2] = x[1] - L.screen - (x[2] - x[3]) * gPI;
        hist_[3] = (x[2] - x[3]) * gPI - L.pi;
        x_ = x;
        iRect_ = irect;
        return getRails();
    }

    [[nodiscard]] Rails getRails() const noexcept { return {x_[0], x_[2], x_[3], x_[1], iRect_}; }

    /// Current through the conducting diodes and winding for forward voltage v across them
    /// plus a linear resistance r (diode law N * Vt * ln(1 + i / Is) per diode).
    [[nodiscard]] double rect(double v, double r) const noexcept {
        if (v <= 0.0) return 0.0;
        if (p_.gz34) return TweedPowerSupply::gz34Anode(v, r).current;
        const double nvt = diodes() * kDiodeN * kVt;
        double i = v / r;
        if (lastI_ > 0.0 && lastI_ < i && nvt * std::log1p(lastI_ / kDiodeIs) + r * lastI_ - v < 0.0) i = lastI_;
        for (int k = 0; k < 40; ++k) {
            const double f = nvt * std::log1p(i / kDiodeIs) + r * i - v;
            const double fp = nvt / (kDiodeIs + i) + r;
            double next = i - f / fp;
            if (next <= 0.0) next = 0.1 * i;
            const bool done = std::abs(next - i) <= 1.0e-12 + 1.0e-10 * i;
            i = next;
            if (done) break;
        }
        lastI_ = i;
        return i;
    }

private:
    [[nodiscard]] double diodes() const noexcept { return p_.bridge ? 2.0 : 1.0; }

    void updateStep() noexcept {
        T_ = 1.0 / rate_;
        dPhase_ = 2.0 * std::numbers::pi * p_.mainsHz * T_;
        hR_ = T_ / (2.0 * p_.cReservoir);
        hL_ = T_ / (2.0 * p_.chokeH);
        hS_ = T_ / (2.0 * p_.cScreen);
        hP_ = T_ / (2.0 * p_.cPI);
        const double g = 1.0 / p_.rPI;
        // y = [iL, Vs, Vpi]; Vr enters only the choke row (coefficient hL).
        double M[3][3] = {{1.0 + hL_ * p_.chokeOhm, hL_, 0.0},
                          {-hS_, 1.0 + hS_ * g, -hS_ * g},
                          {0.0, -hP_ * g, 1.0 + hP_ * g}};
        double I[3][3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
        for (int c = 0; c < 3; ++c) {
            const double inv = 1.0 / M[c][c];
            for (int k = 0; k < 3; ++k) { M[c][k] *= inv; I[c][k] *= inv; }
            for (int r = 0; r < 3; ++r) {
                if (r == c) continue;
                const double f = M[r][c];
                for (int k = 0; k < 3; ++k) { M[r][k] -= f * M[c][k]; I[r][k] -= f * I[c][k]; }
            }
        }
        for (int r = 0; r < 3; ++r) {
            for (int k = 0; k < 3; ++k) minv_[r][k] = I[r][k];
            w_[r] = hL_ * I[r][0];
        }
    }

    Parameters p_{};
    double rate_ = 48000.0, T_ = 1.0 / 48000.0, dPhase_ = 0.0, phase_ = 0.0;
    std::array<double, 4> x_{}, hist_{};
    double iRect_ = 0.0;
    double hR_ = 0, hL_ = 0, hS_ = 0, hP_ = 0;
    double minv_[3][3] = {};
    double w_[3] = {};
    mutable double lastI_ = 0.0;
};

} // namespace dsp::circuits::poweramps
