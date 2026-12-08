#pragma once

#include "dsp/wdf/Triode12AX7.h"
#include "Poweramp6V6.h"
#include <algorithm>
#include <array>
#include <cmath>

namespace dsp::circuits::poweramps {

// Koren 12AT7 single-section parameters (N. Koren, "Improved VT models",
// published table: mu 60, Ex 1.35, Kg1 460, Kp 300, Kvb 300). Grid
// conduction uses the same quadratic 1k law as the other 12AX7/12AT7 stages.
inline wdf::TriodeKorenParameters make12AT7SectionParams() noexcept {
    return wdf::TriodeKorenParameters{60.0f, 300.0f, 300.0f, 460.0f, 1.35f, 1000.0f};
}

/**
 * Fender AB763 Deluxe Reverb phase inverter V6 (12AT7 long-tailed pair) with
 * its output coupling network into the two 6V6GT grids.
 *
 * Explicit components (docs/ab763-component-map.md):
 *  - 82k plate (input section) and 100k plate (feedback section) from node C
 *  - shared cathodes, 470R to the tail junction, 22k tail to the feedback node
 *  - 1M grid returns of both grids to the tail junction
 *  - 0.1u from the second grid to the feedback node
 *  - 47R from the feedback node to ground, 820R from the 8 Ohm OT tap
 *  - two 0.1u plate couplers, 220k grid returns to the fixed bias rail and
 *    1.5k grid stoppers into the 6V6 grids (quadratic 1k grid conduction,
 *    the same approximation as the Bassman 5881 stage).
 *
 * Seven node unknowns (both grids, cathodes, both plates, tail, feedback) in
 * one Newton solve with trapezoidal capacitor companions. The two power-grid
 * nodes are monotone scalar solves folded into the plate rows. The input grid
 * sees the preamp network as a Thevenin source (see solveTrial).
 */
class PhaseInverterAB763 {
public:
    struct Cap { double v = 0.0, i = 0.0; };
    struct Result {
        double grid1 = 0, grid2 = 0, cathode = 0, plate1 = 0, plate2 = 0, tail = 0, feedback = 0;
        double power1 = 0, power2 = 0;          // power-grid nodes (before stopper)
        double powerVgk1 = 0, powerVgk2 = 0;    // 6V6 internal grid-cathode voltage
        double grid1Current = 0;                // 12AT7 input grid conduction
        double supplyCurrent = 0;               // current drawn from node C
        double secondary = 0;                   // OT secondary terminal voltage
        double plateCurrentA = 0, plateCurrentB = 0;   // 6V6 on the 82k / 100k side
    };

    /**
     * Output stage closing the 820R speaker feedback, solved inside the same
     * Newton iteration as the PI: two 6V6GT (Poweramp6V6 law, explicit grid
     * and screen voltages) and the trial output of the OutputTransformer:
     * secondary = lp + c * (sat(0.5 * Zp * (ipB - ipA)) / n - lp) + emf.
     * The tube on the 100k plate drives the OT's positive half so that the
     * loop is negative feedback.
     */
    struct OutputLoop {
        double plateSupply = 410.0, screenA = 405.0, screenB = 405.0;
        double lpState = 0.0, lpCoeff = 1.0, halfPrimary = 3300.0, vSat = 320.0, invTurns = 1.0 / 28.7;
        double emf = 0.0;   // load impedance x speaker back-EMF
    };

    static constexpr double kR82k = 82.0e3, kR100k = 100.0e3, kRk = 470.0, kRtail = 22.0e3;
    static constexpr double kRgrid = 1.0e6, kRshunt = 47.0, kRfb = 820.0;
    static constexpr double kCgrid2 = 0.1e-6, kCout = 0.1e-6, kRpower = 220.0e3, kRstopper = 1.5e3;
    static constexpr double kRgridLaw = 1000.0;

    PhaseInverterAB763() noexcept : lut_(make12AT7SectionParams()) { prepare(192000.0); }

    void prepare(double rate) noexcept { rate_ = std::max(1000.0, rate); gc_ = 2.0 * kCout * rate_; gc1_ = 2.0 * kCgrid2 * rate_; }

    // Solve the DC operating point for the given rails and charge all caps.
    void reset(double supply, double bias) noexcept {
        x_ = {supply * 0.2, supply * 0.21, supply * 0.55, supply * 0.55, supply * 0.2, 0.0, supply * 0.2, 0.0};
        const double savedGc = gc_, savedGc1 = gc1_;
        gc_ = gc1_ = 0.0; c1_ = co1_ = co2_ = {};
        // DC: the input grid returns through its 1M to the tail junction only.
        dcMode_ = true;
        solve(0.0, 0.0, 0.0, supply, bias, 400);
        dcMode_ = false;
        dc_ = result_;
        gc_ = savedGc; gc1_ = savedGc1;
        c1_ = {result_.grid2 - result_.feedback, 0.0};
        co1_ = {result_.plate1 - result_.power1, 0.0};
        co2_ = {result_.plate2 - result_.power2, 0.0};
        committed_ = previous_ = x_;
        havePrevious_ = false;
    }

    /**
     * Trial solve; no capacitor history is changed.
     * @param sourceVoltage Open-circuit AC voltage of the preamp network at the
     *        input grid (AB763CoupledSystem::getVzOpen), added to the DC tail.
     * @param sourceResistance Driving-point resistance of that node
     *        (AB763CoupledSystem::getZDrivingPointResistance).
     * The input grid's 1M return to the tail junction and its grid current
     * are solved simultaneously; getSourceInjection() is the current to hand
     * back to the preamp network (commitOutputNetwork).
     */
    const Result& solveTrial(double sourceVoltage, double sourceResistance, double secondary,
                             double supply, double bias) noexcept {
        loop_ = nullptr;
        x_[7] = secondary;
        solve(dc_.tail + sourceVoltage, 1.0 / sourceResistance, secondary, supply, bias, 30);
        return result_;
    }
    /**
     * As solveTrial, with the output stage of @p loop solved simultaneously
     * (secondary voltage is the eighth unknown, warm-started from the last commit).
     */
    const Result& solveClosedLoop(double sourceVoltage, double sourceResistance, double supply,
                                  double bias, const OutputLoop& loop) noexcept {
        loop_ = &loop;
        // Linear predictor from the last two committed states as the Newton start.
        if (havePrevious_) for (int i = 0; i < 8; ++i) x_[i] = 2.0 * committed_[i] - previous_[i];
        solve(dc_.tail + sourceVoltage, 1.0 / sourceResistance, x_[7], supply, bias, 30);
        loop_ = nullptr;
        return result_;
    }
    double getSourceInjection() const noexcept {
        return (result_.tail - dc_.tail) / kRgrid - result_.grid1Current;
    }
    void commit() noexcept {
        auto upd = [](Cap& c, double v, double g) { c.i = g * (v - c.v) - c.i; c.v = v; };
        upd(c1_, result_.grid2 - result_.feedback, gc1_);
        upd(co1_, result_.plate1 - result_.power1, gc_);
        upd(co2_, result_.plate2 - result_.power2, gc_);
        previous_ = committed_;
        committed_ = x_;
        havePrevious_ = true;
    }
    void restoreGuess() noexcept { x_ = committed_; }

    const Result& getResult() const noexcept { return result_; }
    const Result& getDC() const noexcept { return dc_; }
    bool converged() const noexcept { return converged_; }
    double getResidualAmps() const noexcept { return residual_; }
    int getIterations() const noexcept { return iterations_; }

    // Quadratic 6V6 grid conduction behind the 1.5k stopper, solved for the
    // node voltage o (cathode at 0 V): o = x + Rstop*x^2/Rg.
    static void powerGrid(double o, double& vgk, double& ig, double& dig) noexcept {
        if (o <= 0.0) { vgk = o; ig = 0.0; dig = 0.0; return; }
        const double a = kRstopper / kRgridLaw;            // 1.5
        const double x = (-1.0 + std::sqrt(1.0 + 4.0 * a * o)) / (2.0 * a);
        vgk = x; ig = x * x / kRgridLaw; dig = (2.0 * x / kRgridLaw) / (1.0 + 2.0 * a * x);
    }

private:
    using V6 = std::array<double, 8>;
    using M6 = std::array<V6, 8>;
    wdf::Triode2DLUT lut_;
    double rate_ = 192000.0, gc_ = 0.0, gc1_ = 0.0;
    Cap c1_{}, co1_{}, co2_{};
    V6 x_{}, committed_{}, previous_{};
    bool havePrevious_ = false;
    Result result_{}, dc_{};
    bool converged_ = false, dcMode_ = false;
    const OutputLoop* loop_ = nullptr;
    double residual_ = 0.0;
    int iterations_ = 0;

    struct Out { double o, vgk, current, conductance, dvgkdp; };
    // Coupling cap plate->o, 220k to bias, grid conduction. Monotone in o.
    Out output(double plate, const Cap& c, double bias, double guess) const noexcept {
        constexpr double gl = 1.0 / kRpower;
        const double h = gc_ * c.v + c.i;      // trapezoidal history
        const double a = gc_ + gl;
        double o = (gc_ * plate - h + gl * bias) / a;
        double vgk = o, ig = 0.0, dig = 0.0;
        if (o > 0.0) {
            double hi = o, lo = 0.0;
            o = std::clamp(guess, lo, hi);
            for (int it = 0; it < 30; ++it) {
                powerGrid(o, vgk, ig, dig);
                const double f = a * o - (gc_ * plate - h + gl * bias) + ig;
                if (f > 0) hi = o; else lo = o;
                if (std::abs(f) < 1.0e-13) break;
                double n = o - f / (a + dig);
                if (!(n > lo && n < hi)) n = 0.5 * (lo + hi);
                o = n;
            }
            powerGrid(o, vgk, ig, dig);
        }
        // Current leaving the plate node through the cap, and its slope.
        const double current = gc_ * (plate - o) - h;
        const double conductance = gc_ * (gl + dig) / (a + dig);
        // d(6V6 grid-cathode voltage)/d(plate): do/dp = gc/(a+dig), dvgk/do from the stopper law.
        const double dodp = gc_ / (a + dig);
        const double dvgkdo = o > 0.0 ? 1.0 / (1.0 + 2.0 * (kRstopper / kRgridLaw) * vgk) : 1.0;
        return {o, vgk, current, conductance, dodp * dvgkdo};
    }

    void solve(double es, double gsrc, double vsec, double vs, double bias, int limit) noexcept {
        constexpr double gg = 1.0 / kRgrid, gk = 1.0 / kRk, gt = 1.0 / kRtail;
        constexpr double gs = 1.0 / kRshunt, gfb = 1.0 / kRfb, ga1 = 1.0 / kR82k, ga2 = 1.0 / kR100k;
        const double h1 = gc1_ * c1_.v + c1_.i;
        V6 f{}, d{};
        M6 j{};
        Out o1{result_.power1, 0, 0, 0, 0}, o2{result_.power2, 0, 0, 0, 0};
        double ipA = 0.0, ipB = 0.0, sA = 0.0, sB = 0.0;
        double ia1 = 0, ia2 = 0, ig1 = 0, ig2 = 0;
        converged_ = false;
        auto evaluate = [&](const V6& x) {
            const double G2 = x[0], K = x[1], P1 = x[2], P2 = x[3], T = x[4], F = x[5], g1 = x[6], S = x[7];
            double gm1, gp1, gm2, gp2;
            lut_.lookupIaAndDerivativesDouble(g1 - K, P1 - K, ia1, gm1, gp1);
            lut_.lookupIaAndDerivativesDouble(G2 - K, P2 - K, ia2, gm2, gp2);
            const double v1 = g1 - K, v2 = G2 - K;
            ig1 = v1 > 0 ? v1 * v1 / kRgridLaw : 0.0; const double s1 = v1 > 0 ? 2 * v1 / kRgridLaw : 0.0;
            ig2 = v2 > 0 ? v2 * v2 / kRgridLaw : 0.0; const double s2 = v2 > 0 ? 2 * v2 / kRgridLaw : 0.0;
            o1 = output(P1, co1_, bias, o1.o);
            o2 = output(P2, co2_, bias, o2.o);
            const double iC1 = gc1_ * (G2 - F) - h1;
            f[0] = gg * (G2 - T) + iC1 + ig2;
            f[1] = gk * (K - T) - (ia1 + ig1 + ia2 + ig2);
            f[2] = ga1 * (P1 - vs) + ia1 + o1.current;
            f[3] = ga2 * (P2 - vs) + ia2 + o2.current;
            f[4] = gk * (T - K) + gt * (T - F) + gg * (T - g1) + gg * (T - G2);
            f[5] = gt * (F - T) + gs * F + gfb * (F - S) - iC1;
            // Input grid: Thevenin source (es, 1/gsrc) whose 1M-to-ground part
            // is replaced by the 1M return to the tail (see solveTrial).
            if (dcMode_) f[6] = gg * (g1 - T) + ig1;
            else f[6] = gsrc * (g1 - es) - gg * (T - dc_.tail) + ig1;
            j = {};
            j[6][6] = (dcMode_ ? gg : gsrc) + s1; j[6][1] = -s1; j[6][4] = -gg;
            j[1][6] = -(gm1 + s1); j[2][6] = gm1; j[4][6] = -gg;
            j[5][7] = -gfb;
            if (loop_ != nullptr) {
                const auto& L = *loop_;
                Poweramp6V6::compute6V6CurrentAtGridExact(o1.vgk, L.screenA, L.plateSupply, ipA, sA);
                Poweramp6V6::compute6V6CurrentAtGridExact(o2.vgk, L.screenB, L.plateSupply, ipB, sB);
                const double vsatDyn = std::max(L.vSat, 20.0);
                const double v = L.halfPrimary * (ipB - ipA);
                const double xr = v / vsatDyn, q = 1.0 + xr * xr, rq = 1.0 / std::sqrt(q);
                const double thev = L.lpState + L.lpCoeff * (v * rq * L.invTurns - L.lpState);
                const double K = L.lpCoeff * L.invTurns * rq / q * L.halfPrimary;   // d thev / d(ipB - ipA)
                f[7] = S - thev - L.emf;
                j[7][7] = 1.0;
                j[7][2] = K * sA * o1.dvgkdp;
                j[7][3] = -K * sB * o2.dvgkdp;
            } else {
                f[7] = S - vsec;
                j[7][7] = 1.0;
            }
            // g2 row
            j[0][0] = gg + gc1_ + s2; j[0][1] = -s2; j[0][4] = -gg; j[0][5] = -gc1_;
            // k row: -(ia1+ig1+ia2+ig2)
            j[1][1] = gk + (gm1 + gp1 + s1) + (gm2 + gp2 + s2);
            j[1][0] = -(gm2 + s2); j[1][2] = -gp1; j[1][3] = -gp2; j[1][4] = -gk;
            // p1 row
            j[2][2] = ga1 + gp1 + o1.conductance; j[2][1] = -(gm1 + gp1);
            // p2 row
            j[3][3] = ga2 + gp2 + o2.conductance; j[3][0] = gm2; j[3][1] = -(gm2 + gp2);
            // t row
            j[4][4] = gk + gt + 2 * gg; j[4][1] = -gk; j[4][5] = -gt; j[4][0] = -gg;
            // f row
            j[5][5] = gt + gs + gfb + gc1_; j[5][4] = -gt; j[5][0] = -gc1_;
        };
        // Currents to 1e-11 A; the secondary row (volts) to 1e-8 V.
        auto residualOf = [&]() {
            double r = 0.0;
            for (int i = 0; i < 7; ++i) r = std::max(r, std::abs(f[i]));
            return std::max(r, 1.0e-3 * std::abs(f[7]));
        };
        for (iterations_ = 0; iterations_ < limit; ++iterations_) {
            evaluate(x_);
            residual_ = residualOf();
            if (residual_ < 1.0e-11) { converged_ = true; break; }
            for (int r = 0; r < 8; ++r) d[r] = -f[r];
            if (!linearSolve(j, d)) break;
            double scale = 1.0;
            for (int i = 0; i < 8; ++i) {
                const double bound = (i == 2 || i == 3) ? 50.0 : (i == 7 ? 20.0 : 15.0);
                if (std::abs(d[i]) > bound) scale = std::min(scale, bound / std::abs(d[i]));
            }
            for (int i = 0; i < 8; ++i) x_[i] += scale * d[i];
        }
        if (!converged_) {
            evaluate(x_);
            residual_ = residualOf();
            converged_ = residual_ < 1.0e-11;
        }
        result_.grid1 = x_[6]; result_.grid2 = x_[0]; result_.cathode = x_[1];
        result_.plate1 = x_[2]; result_.plate2 = x_[3]; result_.tail = x_[4]; result_.feedback = x_[5];
        result_.power1 = o1.o; result_.power2 = o2.o;
        result_.powerVgk1 = o1.vgk; result_.powerVgk2 = o2.vgk;
        result_.grid1Current = ig1;
        result_.supplyCurrent = ga1 * (vs - x_[2]) + ga2 * (vs - x_[3]);
        result_.secondary = x_[7];
        result_.plateCurrentA = ipA; result_.plateCurrentB = ipB;
    }

    static bool linearSolve(M6& a, V6& b) noexcept {
        for (int c = 0; c < 8; ++c) {
            int p = c;
            for (int r = c + 1; r < 8; ++r) if (std::abs(a[r][c]) > std::abs(a[p][c])) p = r;
            if (!std::isfinite(a[p][c]) || std::abs(a[p][c]) < 1e-30) return false;
            if (p != c) { std::swap(a[c], a[p]); std::swap(b[c], b[p]); }
            for (int r = c + 1; r < 8; ++r) {
                const double q = a[r][c] / a[c][c];
                if (q == 0.0) continue;
                for (int k = c + 1; k < 8; ++k) a[r][k] -= q * a[c][k];
                b[r] -= q * b[c];
            }
        }
        for (int r = 7; r >= 0; --r) {
            double t = b[r];
            for (int c = r + 1; c < 8; ++c) t -= a[r][c] * b[c];
            b[r] = t / a[r][r];
        }
        return true;
    }
};

} // namespace dsp::circuits::poweramps
