#pragma once

#include "dsp/wdf/Triode12AX7.h"
#include <algorithm>
#include <array>
#include <cmath>

namespace dsp::circuits::preamps {

/**
 * @brief Fender AB763 Deluxe Reverb tremolo ("vibrato" channel), V5 12AX7, as a circuit (issue #31).
 *
 * Schematic (Fender AB763 Deluxe Reverb, annotated by R. Robinette; map: docs/ab763-component-map.md):
 *  - V5a phase-shift oscillator: 220k plate load to node B, cathode 2.7k || 25 uF.
 *    Feedback plate -> 0.02 uF -> N3 -> 0.01 uF -> N2 -> 0.01 uF -> grid.
 *    N3 to ground through the 3M reverse-audio SPEED pot in series with 100k ("max speed").
 *    N2 and the grid each return through 1M to the footswitch node L.
 *  - Footswitch (VIBRATO pedal, closed = on) grounds L. Open, L sits on the -55 V bias tap
 *    through 2.2M, which cuts V5a off ("-55 V tremolo jump start").
 *  - V5b driver: grid on N3, cathode 100k || 25 uF, plate to node B through 10M ("buffer")
 *    and through the neon bulb in series with a 100k load (opto coupler, "roach").
 *  - The LDR of the roach sits between the wiper of the 50k reverse-audio INTENSITY pot and
 *    ground; the pot itself spans node X (V4b output, before the 220k mixing resistor) to ground.
 *
 * Both triodes, the neon bulb and all nine nodes are solved together (Newton, trapezoidal
 * capacitors) at a sub-rate of the amp rate (~12 kHz; the fastest time constant, 2.7k x 25 uF
 * aside which is bypass, is 0.02 uF x 220k = 4.4 ms). The oscillation, its frequency and its
 * wave shape follow from the circuit; there is no LFO.
 *
 * Model boundaries (no data sheet exists for the Fender roach; see the component map):
 *  - Neon bulb: NE-2 class, strike 70 V, maintaining 55 V plus 5k dynamic resistance, open when
 *    the current would reverse. Cross-check: with the chart's 345 V at the V5b plate and 17 V at
 *    its 100k cathode (0.17 mA), 415 V - 17 V - 55 V = 343 V.
 *  - LDR (CdS): R = 10k * (I_neon / 1 mA)^-0.8 in parallel with 5M dark resistance; light follows
 *    the neon current with 5 ms rise and 40 ms decay (CdS class between Vactrol types 1 and 3).
 *  - Pot tapers: reverse audio = 10 % / 90 % at mid rotation.
 *  - Grid conduction: the same quadratic 1k law as the other 12AX7 stages.
 */
class AB763Tremolo {
public:
    static constexpr double kBiasTap = -55.0;   // nominal; the AB763 path feeds the simulated bias filter node
    void setBiasTapVoltage(double v) noexcept { biasTap_ = v; }
    double getBiasTapVoltage() const noexcept { return biasTap_; }

    AB763Tremolo() noexcept { setSpeed(0.5f); setIntensity(0.5f); }

    void prepare(double ampRate) noexcept {
        ampRate_ = std::max(ampRate, 1000.0);
        decimation_ = std::max(1, static_cast<int>(std::lround(ampRate_ / 12000.0)));
        dt_ = static_cast<double>(decimation_) / ampRate_;
        gC3_ = 2.0 * 0.02e-6 / dt_;
        gC2_ = 2.0 * 0.01e-6 / dt_;
        gC1_ = 2.0 * 0.01e-6 / dt_;
        gCk_ = 2.0 * 25.0e-6 / dt_;
        aOn_ = 1.0 - std::exp(-dt_ / 0.005);
        aOff_ = 1.0 - std::exp(-dt_ / 0.040);
        reset();
    }

    /** Oscillator and driver at their idle point with the footswitch open, capacitors charged. */
    void reset() noexcept {
        const double g[5] = {gC3_, gC2_, gC1_, gCk_, gCk_};
        gC3_ = gC2_ = gC1_ = gCk_ = 0.0;
        const bool sw = switchClosed_;
        switchClosed_ = false;
        x_ = {vb_ * 0.95, 0.0, kBiasTap * 0.3, kBiasTap * 0.3, kBiasTap * 0.3, 0.0, 0.5, vb_ * 0.9, vb_ * 0.95};
        neonOn_ = false;
        h_.fill(0.0);
        for (int pass = 0; pass < 4; ++pass) { solve(200); updateNeonState(); }
        gC3_ = g[0]; gC2_ = g[1]; gC1_ = g[2]; gCk_ = g[3];
        switchClosed_ = sw;
        // Trapezoidal histories for zero capacitor current at the DC point.
        h_[0] = gC3_ * (x_[P] - x_[N3]);
        h_[1] = gC2_ * (x_[N3] - x_[N2]);
        h_[2] = gC1_ * (x_[N2] - x_[G]);
        h_[3] = gCk_ * x_[K1];
        h_[4] = gCk_ * x_[K2];
        light_ = std::max(neonCurrent(), 0.0);
        counter_ = 0;
        updateLdr();
    }

    /** Node B (V5 plate supply) for the next samples. */
    void setSupplyVoltage(double vb) noexcept { vb_ = vb; }
    /** Footswitch: closed (true) runs the oscillator. */
    void setFootswitch(bool closed) noexcept { switchClosed_ = closed; }
    [[nodiscard]] bool getFootswitch() const noexcept { return switchClosed_; }

    /** SPEED, 3M reverse audio in series with 100k; 1 = fastest. */
    void setSpeed(float rotation) noexcept {
        speed_ = std::clamp(rotation, 0.0f, 1.0f);
        gSpeed_ = 1.0 / (100.0e3 + 3.0e6 * audioTaper(1.0 - speed_));
    }
    /** INTENSITY, 50k reverse audio; returns the wiper-to-ground share. */
    void setIntensity(float rotation) noexcept {
        intensity_ = std::clamp(rotation, 0.0f, 1.0f);
        wiper_ = 1.0 - audioTaper(1.0 - intensity_);
    }
    [[nodiscard]] float getSpeed() const noexcept { return speed_; }
    [[nodiscard]] float getIntensity() const noexcept { return intensity_; }

    /**
     * Advances one amp-rate sample. The circuit is stepped every `decimation` samples.
     * @return true when the node-X shunt conductance changed.
     */
    inline bool tick() noexcept {
        if (++counter_ < decimation_) return false;
        counter_ = 0;
        step();
        return true;
    }

    /**
     * Conductance from node X to ground formed by the 50k INTENSITY pot with the LDR from
     * its wiper to ground (replaces the plain 50k of the network).
     */
    [[nodiscard]] double getNodeXConductance() const noexcept {
        constexpr double Rpot = 50.0e3;
        const double rb = wiper_ * Rpot, rt = (1.0 - wiper_) * Rpot;
        const double rl = 1.0 / gLdr_;
        const double par = rb > 0.0 ? rb * rl / (rb + rl) : 0.0;
        return 1.0 / std::max(rt + par, 1.0e-3);
    }

    /** Current drawn from node B by V5a and V5b. */
    [[nodiscard]] double getSupplyCurrent() const noexcept {
        return (vb_ - x_[P]) / 220.0e3 + (vb_ - x_[P2]) / 10.0e6 + (vb_ - x_[M]) / 100.0e3;
    }

    [[nodiscard]] double getLdrResistance() const noexcept { return 1.0 / gLdr_; }
    [[nodiscard]] double getNeonCurrent() const noexcept { return neonCurrent(); }
    [[nodiscard]] bool isNeonLit() const noexcept { return neonOn_; }
    [[nodiscard]] double getOscillatorPlate() const noexcept { return x_[P]; }
    [[nodiscard]] double getOscillatorGrid() const noexcept { return x_[G]; }
    [[nodiscard]] double getOscillatorCathode() const noexcept { return x_[K1]; }
    [[nodiscard]] double getDriverPlate() const noexcept { return x_[P2]; }
    [[nodiscard]] double getDriverCathode() const noexcept { return x_[K2]; }
    [[nodiscard]] double getSubRate() const noexcept { return 1.0 / dt_; }
    [[nodiscard]] int getDecimation() const noexcept { return decimation_; }

private:
    double biasTap_ = kBiasTap;
    enum : int { P = 0, N3, N2, G, L, K1, K2, P2, M, N };

    static double audioTaper(double x) noexcept {
        // 10 % of the track at mid rotation: (e^(k x) - 1)/(e^k - 1), e^(k/2) = 9.
        constexpr double k = 4.394449154672439;
        return (std::exp(k * x) - 1.0) / (std::exp(k) - 1.0);
    }

    static double gridCurrent(double v) noexcept { return v > 0.0 ? v * v / 1000.0 : 0.0; }
    static double gridSlope(double v) noexcept { return v > 0.0 ? 2.0 * v / 1000.0 : 0.0; }

    double neonCurrent() const noexcept {
        const double v = x_[M] - x_[P2];
        return neonOn_ ? std::max(0.0, (v - kNeonMaintain) / kNeonR) : 0.0;
    }

    void updateNeonState() noexcept {
        const double v = x_[M] - x_[P2];
        if (!neonOn_ && v > kNeonStrike) neonOn_ = true;
        else if (neonOn_ && v < kNeonMaintain) neonOn_ = false;
    }

    void updateLdr() noexcept {
        const double l = std::max(light_, 1.0e-9) * 1.0e3;   // light in units of 1 mA neon current
        gLdr_ = std::pow(l, 0.8) / 10.0e3 + 1.0 / 5.0e6;
    }

    void step() noexcept {
        const bool wasOn = neonOn_;
        solve(12);
        updateNeonState();
        if (neonOn_ != wasOn) solve(12);   // re-solve once in the new bulb state
        // Commit capacitor histories: i = g v - h, h' = g v + i.
        auto commit = [](double g, double v, double& h) { const double i = g * v - h; h = g * v + i; };
        commit(gC3_, x_[P] - x_[N3], h_[0]);
        commit(gC2_, x_[N3] - x_[N2], h_[1]);
        commit(gC1_, x_[N2] - x_[G], h_[2]);
        commit(gCk_, x_[K1], h_[3]);
        commit(gCk_, x_[K2], h_[4]);
        const double in = neonCurrent();
        light_ += (in - light_) * (in > light_ ? aOn_ : aOff_);
        updateLdr();
    }

    void solve(int limit) noexcept {
        constexpr double gPa = 1.0 / 220.0e3, gM = 1.0e-6, gLb = 1.0 / 2.2e6;
        constexpr double gK1 = 1.0 / 2.7e3, gK2 = 1.0 / 100.0e3, gBuf = 1.0e-7, gLoad = 1.0e-5;
        constexpr double gLeak = 1.0e-12;   // keeps the open bulb's node defined
        const double gSw = switchClosed_ ? 1.0e3 : 0.0;
        for (int it = 0; it < limit; ++it) {
            const double vP = x_[P], vN3 = x_[N3], vN2 = x_[N2], vG = x_[G], vL = x_[L];
            const double vK1 = x_[K1], vK2 = x_[K2], vP2 = x_[P2], vM = x_[M];
            double ia1, gm1, gp1, ia2, gm2, gp2;
            lut_.lookupIaAndDerivativesDouble(vG - vK1, std::max(vP - vK1, 0.0), ia1, gm1, gp1);
            lut_.lookupIaAndDerivativesDouble(vN3 - vK2, std::max(vP2 - vK2, 0.0), ia2, gm2, gp2);
            if (vP - vK1 <= 0.0) gp1 = 0.0;
            if (vP2 - vK2 <= 0.0) gp2 = 0.0;
            const double ig1 = gridCurrent(vG - vK1), sg1 = gridSlope(vG - vK1);
            const double ig2 = gridCurrent(vN3 - vK2), sg2 = gridSlope(vN3 - vK2);
            const double vn = vM - vP2;
            double in = gLeak * vn, gn = gLeak;
            if (neonOn_ && vn > kNeonMaintain) { in += (vn - kNeonMaintain) / kNeonR; gn += 1.0 / kNeonR; }

            const double iC3 = gC3_ * (vP - vN3) - h_[0];
            const double iC2 = gC2_ * (vN3 - vN2) - h_[1];
            const double iC1 = gC1_ * (vN2 - vG) - h_[2];
            const double iCk1 = gCk_ * vK1 - h_[3];
            const double iCk2 = gCk_ * vK2 - h_[4];

            double f[N];
            f[P]  = gPa * (vP - vb_) + iC3 + ia1;
            f[N3] = -iC3 + iC2 + gSpeed_ * vN3 + ig2;
            f[N2] = -iC2 + iC1 + gM * (vN2 - vL);
            f[G]  = -iC1 + gM * (vG - vL) + ig1;
            f[L]  = gM * (vL - vN2) + gM * (vL - vG) + gSw * vL + gLb * (vL - biasTap_);
            f[K1] = gK1 * vK1 + iCk1 - ia1 - ig1;
            f[K2] = gK2 * vK2 + iCk2 - ia2 - ig2;
            f[P2] = gBuf * (vP2 - vb_) + ia2 - in;
            f[M]  = gLoad * (vM - vb_) + in;

            double J[N][N]{};
            J[P][P] = gPa + gC3_ + gp1;  J[P][N3] = -gC3_;  J[P][G] = gm1;  J[P][K1] = -(gm1 + gp1);
            J[N3][P] = -gC3_;  J[N3][N3] = gC3_ + gC2_ + gSpeed_ + sg2;  J[N3][N2] = -gC2_;  J[N3][K2] = -sg2;
            J[N2][N3] = -gC2_;  J[N2][N2] = gC2_ + gC1_ + gM;  J[N2][G] = -gC1_;  J[N2][L] = -gM;
            J[G][N2] = -gC1_;  J[G][G] = gC1_ + gM + sg1;  J[G][L] = -gM;  J[G][K1] = -sg1;
            J[L][N2] = -gM;  J[L][G] = -gM;  J[L][L] = 2.0 * gM + gSw + gLb;
            J[K1][P] = -gp1;  J[K1][G] = -(gm1 + sg1);  J[K1][K1] = gK1 + gCk_ + gm1 + gp1 + sg1;
            J[K2][N3] = -(gm2 + sg2);  J[K2][K2] = gK2 + gCk_ + gm2 + gp2 + sg2;  J[K2][P2] = -gp2;
            J[P2][N3] = gm2;  J[P2][K2] = -(gm2 + gp2);  J[P2][P2] = gBuf + gp2 + gn;  J[P2][M] = -gn;
            J[M][P2] = -gn;  J[M][M] = gLoad + gn;

            double dx[N];
            for (int i = 0; i < N; ++i) dx[i] = -f[i];
            if (!gauss(J, dx)) break;
            double stepMax = 0.0;
            for (int i = 0; i < N; ++i) {
                const double lim = (i == K1 || i == K2) ? 5.0 : 50.0;
                const double d = std::clamp(dx[i], -lim, lim);
                x_[i] += d;
                stepMax = std::max(stepMax, std::abs(dx[i]));
            }
            if (stepMax < 1.0e-6) break;
        }
    }

    static bool gauss(double (&a)[N][N], double (&b)[N]) noexcept {
        for (int c = 0; c < N; ++c) {
            int p = c;
            for (int r = c + 1; r < N; ++r) if (std::abs(a[r][c]) > std::abs(a[p][c])) p = r;
            if (!(std::abs(a[p][c]) > 1.0e-300)) return false;
            if (p != c) { for (int k = c; k < N; ++k) std::swap(a[c][k], a[p][k]); std::swap(b[c], b[p]); }
            const double inv = 1.0 / a[c][c];
            for (int r = c + 1; r < N; ++r) {
                if (a[r][c] == 0.0) continue;
                const double q = a[r][c] * inv;
                for (int k = c + 1; k < N; ++k) a[r][k] -= q * a[c][k];
                b[r] -= q * b[c];
            }
        }
        for (int r = N - 1; r >= 0; --r) {
            double s = b[r];
            for (int k = r + 1; k < N; ++k) s -= a[r][k] * b[k];
            b[r] = s / a[r][r];
            if (!std::isfinite(b[r])) return false;
        }
        return true;
    }

    static constexpr double kNeonStrike = 70.0;
    static constexpr double kNeonMaintain = 55.0;
    static constexpr double kNeonR = 5.0e3;

    double ampRate_ = 192000.0, dt_ = 1.0 / 12000.0;
    int decimation_ = 16, counter_ = 0;
    double vb_ = 415.0;
    bool switchClosed_ = false, neonOn_ = false;
    float speed_ = 0.5f, intensity_ = 0.5f;
    double gSpeed_ = 1.0 / 400.0e3, wiper_ = 0.9;
    double gC3_ = 0.0, gC2_ = 0.0, gC1_ = 0.0, gCk_ = 0.0;
    double aOn_ = 0.0, aOff_ = 0.0;
    double light_ = 0.0, gLdr_ = 1.0 / 5.0e6;
    std::array<double, N> x_{};
    std::array<double, 5> h_{};
    wdf::Triode2DLUT lut_{};
};

} // namespace dsp::circuits::preamps