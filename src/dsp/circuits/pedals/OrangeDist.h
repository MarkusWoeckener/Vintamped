#pragma once
#include "dsp/circuits/pedals/PedalPort.h"

#include "dsp/wdf/WDFNonlinear.h"
#include "dsp/circuits/pedals/OpAmpStage.h"
#include <algorithm>
#include <array>
#include <cmath>

namespace dsp::circuits::pedals {

/**
 * @brief Orange Dist 1: transistor booster, op-amp gain stage and hard clipper after the
 * dual op-amp schematic analysed by ElectroSmash ("Boss DS-1 Distortion Analysis"; netlist
 * from the drawing it credits, see docs/models.md).
 *
 * Supply 9 V, bias rail Vref 4.5 V (R24/R25 10k, C15 47u: AC ground). Signal path:
 *
 *  1. Input buffer: R1 1k, C1 47n into the Q1 base (R2 470k to Vref), Q1 2SC2240 emitter
 *     follower with R3 10k. Q1 is linear (small signals): input resistance R2 || (b+1)(re+R3),
 *     emitter as a Thevenin source (gain R3 / (R3 + re), resistance re || R3), re from the
 *     DC operating point.
 *  2. C2 0.47u, R4 100k to Vref, Q6 2SK30A switch (on: its channel resistance), R5 1M to
 *     Vref, C3 47n into the Q2 base.
 *  3. Q2 2SC2240 common emitter (Ebers-Moll, absolute voltages): R6 100k base to ground,
 *     R7 470k || C4 250p collector to base, R8 10k to 9 V, R9 22R emitter; C5 68n to node P
 *     (R10 100k to Vref), R39 47k into IC1A pin 3 with D8 1N4148 to ground. Q2, C3..C5,
 *     R6..R10, R39 and D8 are one implicit network (5-node Newton per sample); the C2/C3
 *     ladder enters as its exact one-port.
 *  4. IC1A follower, IC1B non-inverting: DIST 100k B from the output to the wiper (with
 *     C7 100p across), wiper to pin 6 (through R11 100k, no current), rest of the track +
 *     R13 4k7 + C8 0.47u to ground. Gain 1 .. 1 + 100k / 4k7 = 22.3. Both halves are the
 *     dominant-pole model of OpAmpStage.h with NJM2904 data (fT 0.6 MHz, 0.5 V/us,
 *     100 dB), swing 0.1 V .. Vcc - 1.5 V.
 *  5. R14 2k2 and C9 0.47u into the clip node: D4/D5 1N4148 pair and C10 10n to Vref.
 *  6. Tone: R16 6k8 + C12 100n (low-pass) and C11 22n + R15 2k2 + R17 6k8 (high-pass),
 *     TONE 20k B between them; LEVEL 100k B from the TONE wiper; R18 10k + Q7 (on) to
 *     R19 1M, C13 47n to the Q3 base (R20 1M). The clip node and the whole tone/level
 *     network are one linear system (8 nodes, inverse refreshed when a pot moves); the
 *     diode pair is solved at its Thevenin port.
 *  7. Q3 2SC732 emitter follower (R21 10k, linear like Q1), R22 1k, C14 1u, R23 100k;
 *     C14 and the amp's input network (grid leak, stopper, C_in) are solved as one node.
 */
class OrangeDist {
public:
    OrangeDist() noexcept {
        clipper_.setDiodeConfiguration(1, 1); // D4/D5 1N4148 (default junction data)
        prepare(48000.0);
    }

    void prepare(double sampleRate) noexcept {
        sampleRate_ = std::max(sampleRate, 1000.0);
        const double K = 2.0 * sampleRate_;
        const OpAmpSpec njm2904{0.6e6, 0.5, 1.0e5, 3.0, -4.4};
        ic1a_.prepare(sampleRate_, njm2904);
        ic1b_.prepare(sampleRate_, njm2904);
        clipper_.prepare(sampleRate_);

        // --- Q1 / Q3 operating points (base fed from Vref through R2 / R20).
        re1_ = followerRe(kR2, kR3);
        rIn1_ = 1.0 / (1.0 / kR2 + 1.0 / ((kBetaF + 1.0) * (re1_ + kR3)));
        re3_ = followerRe(kR20, kR21);
        const double r21Load = 1.0 / (1.0 / kR21 + 1.0 / (kR22 + kR23));
        rIn3_ = (kBetaF + 1.0) * (re3_ + r21Load);

        // --- Input network: C1 into R_in1 with R1 in series (bilinear one-pole high-pass).
        inGain_ = rIn1_ / (kR1 + rIn1_);
        const double kh = K * kC1 * (kR1 + rIn1_);
        hpB0_ = kh / (kh + 1.0);
        hpA1_ = (1.0 - kh) / (kh + 1.0);
        q1Gain_ = kR3 / (kR3 + re1_);
        rTh1_ = re1_ * kR3 / (re1_ + kR3);

        // --- C2/C3 ladder (N2, N3) seen from the Q2 base.
        rc2_ = 1.0 / (K * kC2);
        g1_ = 1.0 / (rTh1_ + rc2_);
        gc3_ = K * kC3;
        const double gon = 1.0 / kRon;
        m11_ = g1_ + 1.0 / kR4 + gon;
        m12_ = -gon;
        m22_ = gon + 1.0 / kR5 + gc3_;
        invDet_ = 1.0 / (m11_ * m22_ - m12_ * m12_);
        u1_ = m11_ * gc3_ * invDet_;
        b3_ = gc3_ * (1.0 - u1_);
        gc4_ = K * kC4;
        gc5_ = K * kC5;

        // --- IC1B feedback companions, clip/tone network, output.
        gc7_ = K * kC7;
        rc8_ = 1.0 / (K * kC8);
        rc9_ = 1.0 / (K * kC9);
        gSrc_ = 1.0 / (kR14 + rc9_);
        gc10_ = K * kC10;
        gc11_ = K * kC11;
        gc12_ = K * kC12;
        gc13_ = K * kC13;
        rc14_ = 1.0 / (K * kC14);

        solveDcPoint();
        updateGain();
        updateNetwork();
        updateOutput();
        reset();
    }

    void reset() noexcept {
        clipper_.reset();
        hpS_ = 0.0;
        e2_ = 0.0;
        vB_ = dcB_; vC_ = dcC_; vE_ = dcE_; vP_ = kVref; vQ_ = kVref;
        uPrev_ = {vB_, vC_, vE_, vP_, vQ_};
        h3_ = gc3_ * (kVref - dcB_);
        h4_ = gc4_ * (dcB_ - dcC_);
        h5_ = gc5_ * (dcC_ - kVref);
        h7_ = s8_ = 0.0;
        e9_ = h10_ = h11_ = h12_ = h13_ = 0.0;
        s14_ = jCin_ = 0.0;
        ic1a_.reset();
        ic1b_.reset();
    }

    inline void setDist(float v) noexcept {
        const float c = std::clamp(v, 0.0f, 1.0f);
        if (c == dist_) return;
        dist_ = c;
        updateGain();
    }
    inline void setTone(float v) noexcept {
        const float c = std::clamp(v, 0.0f, 1.0f);
        if (c == tone_) return;
        tone_ = c;
        updateNetwork();
    }
    inline void setLevel(float v) noexcept {
        const float c = std::clamp(v, 0.0f, 1.0f);
        if (c == level_) return;
        level_ = c;
        updateNetwork();
    }
    inline void setLoadParameters(float rLeak, float rStopper = 0.0f, float cIn = 0.0f) noexcept {
        rLeak_ = std::max(static_cast<double>(rLeak), 1000.0);
        rStopper_ = std::max(static_cast<double>(rStopper), 0.0);
        cIn_ = std::max(static_cast<double>(cIn), 0.0);
        updateOutput();
    }

    [[nodiscard]] float getDist() const noexcept { return dist_; }
    [[nodiscard]] float getTone() const noexcept { return tone_; }
    [[nodiscard]] float getLevel() const noexcept { return level_; }
    /// Mid-band gain of the IC1B stage, 1 + R_dist / R13.
    [[nodiscard]] double getOpAmpGain() const noexcept { return 1.0 + rA_ / kR13; }
    /// DC operating point of Q2 (base, collector, emitter; volts to ground).
    [[nodiscard]] std::array<double, 3> getQ2DcPoint() const noexcept { return {dcB_, dcC_, dcE_}; }
    /// Q2 solves that did not converge even from the DC operating point (diagnostic).
    [[nodiscard]] long long getFailedSolves() const noexcept { return failedSolves_; }
    /// Q2 solves that needed the retry from the DC operating point (diagnostic).
    [[nodiscard]] long long getRetriedSolves() const noexcept { return retriedSolves_; }
    /// Emitter resistance re of the Q1 and Q3 followers at their operating points.
    [[nodiscard]] double getQ1Re() const noexcept { return re1_; }
    [[nodiscard]] double getQ3Re() const noexcept { return re3_; }
    /// Q3 follower, R22, C14, R23 (behind the LEVEL pot: the same in bypass).
    [[nodiscard]] OutputPort getOutputPort() const noexcept {
        return {re3_ * kR21 / (re3_ + kR21) + kR22, kC14, kR23};
    }
    [[nodiscard]] InputLoad getInputLoad() const noexcept { return {static_cast<float>(kR1 + rIn1_), 0.0f}; }
    [[nodiscard]] float getOutputImpedance() const noexcept {
        return static_cast<float>(re3_ * kR21 / (re3_ + kR21) + kR22);
    }

    // Model constants shared with the tests' independent netlist.
    static constexpr double kBetaF = 300.0, kBetaR = 5.0, kIsQ = 1.0e-14, kVt = 0.02585;
    static constexpr double kRon = 833.0; // 2SK30A on: 1 / |Yfs| (data-sheet minimum 1.2 mS)
    static constexpr double kVcc = 9.0, kVref = 4.5;

    [[nodiscard]] inline float processSample(float vIn) noexcept {
        // 1. Input high-pass and Q1 follower (AC, relative to Vref).
        const double x = static_cast<double>(vIn) * inGain_;
        const double vB1 = hpB0_ * x + hpS_;
        hpS_ = -hpB0_ * x - hpA1_ * vB1;
        const double vS = kVref + vB1 * q1Gain_;

        // 2. C2/C3 ladder one-port at the Q2 base: i3 = a3 - b3 * vB.
        const double r1 = g1_ * (vS - e2_) + kVref / kR4;
        const double r2base = kVref / kR5 + h3_;
        const double u0 = (m11_ * r2base - m12_ * r1) * invDet_;
        const double a3 = gc3_ * u0 - h3_;

        // 3. Q2 network.
        solveQ2(a3);
        const double vN3 = u0 + u1_ * vB_;
        const double vN2 = (m22_ * r1 - m12_ * (r2base + gc3_ * vB_)) * invDet_;
        const double i1 = (vS - vN2 - e2_) * g1_;
        e2_ += 2.0 * rc2_ * i1;
        h3_ = 2.0 * gc3_ * (vN3 - vB_) - h3_;
        h4_ = 2.0 * gc4_ * (vB_ - vC_) - h4_;
        h5_ = 2.0 * gc5_ * (vC_ - vP_) - h5_;

        // 4. IC1A follower, IC1B gain stage. W = alpha * out + gamma.
        const double y1 = ic1a_.solve(vQ_ - kVref, 1.0, 0.0);
        const double gamma = (gL_ * s8_ - h7_) * invG_;
        const double y2 = ic1b_.solve(y1, alpha_, gamma);
        const double w = alpha_ * y2 + gamma;
        h7_ = 2.0 * gc7_ * (y2 - w) - h7_;
        s8_ += 2.0 * rc8_ * (w - s8_) * gL_;

        // 5./6. Clip node and tone/level network.
        // Columns of the inverse times the node currents (nodes B, W3, W2 carry none).
        using wdf::Double4;
        const Double4 iDn = Double4::all(gSrc_ * (y2 - e9_) + h10_ + h11_), iA = Double4::all(h12_),
                      iK = Double4::all(-h11_), iS = Double4::all(h13_), iG = Double4::all(-h13_);
        alignas(32) double v[kN];
        for (int r = 0; r < kN; r += 4)
            (Double4::load(inv_[kD] + r) * iDn + Double4::load(inv_[kA] + r) * iA + Double4::load(inv_[kK] + r) * iK +
             Double4::load(inv_[kS] + r) * iS + Double4::load(inv_[kG] + r) * iG).store(v + r);
        const double v0D = v[kD];
        const double vD = clipper_.solveNext(v0D);
        const double iInj = (vD - v0D) / zDD_;
        for (int r = 0; r < kN; r += 4) (Double4::load(v + r) + Double4::load(inv_[kD] + r) * Double4::all(iInj)).store(v + r);
        v[kD] = vD;
        e9_ += 2.0 * rc9_ * (y2 - vD - e9_) * gSrc_;
        h10_ = 2.0 * gc10_ * vD - h10_;
        h11_ = 2.0 * gc11_ * (vD - v[kK]) - h11_;
        h12_ = 2.0 * gc12_ * v[kA] - h12_;
        h13_ = 2.0 * gc13_ * (v[kS] - v[kG]) - h13_;

        // 7. Q3 follower, R22 + C14 into R23 and the amp's input network.
        const double vE3 = v[kG] * q3Gain_;
        const double eCin = jCin_ * rCin_;
        const double vJack = (gSer_ * (vE3 - s14_) + gStop_ * eCin) * rJ_;
        s14_ += 2.0 * rc14_ * (vE3 - s14_ - vJack) * gSer_;
        double vGrid = vJack;
        if (useGridPole_) {
            vGrid = eCin + rCin_ * (vJack - eCin) * gStop_;
            jCin_ = 2.0 * vGrid / rCin_ - jCin_;
        }
        if (level_ <= 1.0e-6f) [[unlikely]] return 0.0f;
        return static_cast<float>(vGrid);
    }

private:
    static constexpr double kR1 = 1000.0, kC1 = 47.0e-9, kR2 = 470000.0, kR3 = 10000.0;
    static constexpr double kC2 = 0.47e-6, kR4 = 100000.0, kR5 = 1.0e6, kC3 = 47.0e-9;
    static constexpr double kR6 = 100000.0, kR7 = 470000.0, kC4 = 250.0e-12, kR8 = 10000.0, kR9 = 22.0;
    static constexpr double kC5 = 68.0e-9, kR10 = 100000.0, kR39 = 47000.0;
    static constexpr double kIsD = 2.52e-9, kNd = 1.752; // 1N4148 (D8), same data as the clipper
    static constexpr double kRdist = 100000.0, kC7 = 100.0e-12, kR13 = 4700.0, kC8 = 0.47e-6;
    static constexpr double kR14 = 2200.0, kC9 = 0.47e-6, kC10 = 10.0e-9;
    static constexpr double kR16 = 6800.0, kC12 = 100.0e-9, kC11 = 22.0e-9, kR15 = 2200.0, kR17 = 6800.0;
    static constexpr double kRtone = 20000.0, kRlevel = 100000.0, kR18 = 10000.0;
    static constexpr double kR19 = 1.0e6, kC13 = 47.0e-9, kR20 = 1.0e6, kR21 = 10000.0;
    static constexpr double kR22 = 1000.0, kC14 = 1.0e-6, kR23 = 100000.0;

    // Tone/level network node indices.
    static constexpr int kD = 0, kA = 1, kK = 2, kB = 3, kW3 = 4, kW2 = 5, kS = 6, kG = 7, kN = 8;

    /// re of an emitter follower biased from Vref through rBase with emitter resistor rE.
    [[nodiscard]] static double followerRe(double rBase, double rE) noexcept {
        double ie = 0.35e-3;
        for (int i = 0; i < 60; ++i) {
            const double vbe = kVt * std::log(ie * kBetaF / (kBetaF + 1.0) / kIsQ + 1.0);
            const double vb = kVref - rBase * ie / (kBetaF + 1.0);
            ie = 0.5 * ie + 0.5 * std::max((vb - vbe) / rE, 1.0e-6);
        }
        const double ic = ie * kBetaF / (kBetaF + 1.0);
        return kVt / ic;
    }

    /// Newton on (vB, vC, vE, vP, vQ); i3 = a3 - b3 vB from the input ladder.
    inline void solveQ2(double a3) noexcept { newtonQ2(a3, b3_, gc4_, h4_, gc5_, h5_); }

    void newtonQ2(double a3, double b3, double gc4, double h4, double gc5, double h5) noexcept {
        // Start from the extrapolation of the last two samples; if that does not converge (a fast jump into or out
        // of saturation), retry from the DC operating point with more iterations.
        double u[5] = {2.0 * vB_ - uPrev_[0], 2.0 * vC_ - uPrev_[1], 2.0 * vE_ - uPrev_[2],
                       2.0 * vP_ - uPrev_[3], 2.0 * vQ_ - uPrev_[4]};
        uPrev_ = {vB_, vC_, vE_, vP_, vQ_};
        if (!newtonIterate(u, a3, b3, gc4, h4, gc5, h5, 30)) {
            ++retriedSolves_;
            u[0] = dcB_; u[1] = dcC_; u[2] = dcE_; u[3] = kVref; u[4] = kVref;
            if (!newtonIterate(u, a3, b3, gc4, h4, gc5, h5, 200)) ++failedSolves_;
        }
        vB_ = u[0]; vC_ = u[1]; vE_ = u[2]; vP_ = u[3]; vQ_ = u[4];
    }

    /// Damped Newton on the Q2 network from u; true when the last step is below 1 uV.
    [[nodiscard]] static bool newtonIterate(double (&u)[5], double a3, double b3, double gc4, double h4,
                                            double gc5, double h5, int maxIt) noexcept {
        for (int it = 0; it < maxIt; ++it) {
            const double vbe = std::min(u[0] - u[2], 1.2);
            const double vbc = std::min(u[0] - u[1], 1.2);
            // D8 only conducts with pin 3 below ground; above 0.3 V its current is -Is.
            alignas(32) double e[4] = {vbe * (1.0 / kVt), vbc * (1.0 / kVt), std::min(-u[4] * (1.0 / (kNd * kVt)), 60.0), 0.0};
            exp(max(wdf::Double4::load(e), wdf::Double4::all(-690.0))).store(e);
            const double eF = e[0], eR = e[1], eD = u[4] > 0.3 ? 0.0 : e[2];
            const double iF = kIsQ * (eF - 1.0), iR = kIsQ * (eR - 1.0);
            constexpr double isVt = kIsQ / kVt, invBF = 1.0 / kBetaF, invBR = 1.0 / kBetaR;
            const double gF = isVt * eF, gR = isVt * eR;
            const double kr = 1.0 + 1.0 / kBetaR, kf = 1.0 + 1.0 / kBetaF;
            const double iC = iF - iR * kr;
            const double iB = iF * invBF + iR * invBR;
            const double iE = iF * kf - iR;
            const double iD = kIsD * (eD - 1.0);
            const double gD = (kIsD / (kNd * kVt)) * eD;
            const double g7 = 1.0 / kR7 + gc4;

            double F[5];
            F[0] = -(a3 - b3 * u[0]) + u[0] * (1.0 / kR6) + (u[0] - u[1]) * g7 - h4 + iB;
            F[1] = (u[1] - kVcc) * (1.0 / kR8) + (u[1] - u[0]) * g7 + h4 + iC + gc5 * (u[1] - u[3]) - h5;
            F[2] = u[2] * (1.0 / kR9) - iE;
            F[3] = -(gc5 * (u[1] - u[3]) - h5) + (u[3] - kVref) * (1.0 / kR10) + (u[3] - u[4]) * (1.0 / kR39);
            F[4] = (u[4] - u[3]) * (1.0 / kR39) - iD;

            // Jacobian entries (sparse: Q couples to P, P to C, E to B/C).
            const double j00 = b3 + 1.0 / kR6 + g7 + gF * invBF + gR * invBR;
            const double j01 = -g7 - gR * invBR;
            const double j02 = -gF * invBF;
            const double j10 = -g7 + gF - gR * kr;
            const double j11 = 1.0 / kR8 + g7 + gR * kr + gc5;
            const double j12 = -gF;
            const double j13 = -gc5;
            const double j20 = -(gF * kf - gR);
            const double j21 = -gR;
            const double j22 = 1.0 / kR9 + gF * kf;
            const double j31 = -gc5;
            const double j34 = -1.0 / kR39;
            const double j43 = -1.0 / kR39;
            const double j44 = 1.0 / kR39 + gD;
            // Eliminate Q, P and E, then solve the 2x2 system in (B, C).
            const double i44 = 1.0 / j44, i22 = 1.0 / j22;
            const double i33 = 1.0 / (gc5 + 1.0 / kR10 + 1.0 / kR39 - j34 * j43 * i44);
            const double f3p = F[3] - j34 * F[4] * i44;
            const double r20 = j20 * i22, r21 = j21 * i22, f2 = F[2] * i22;
            const double a00 = j00 - j02 * r20, a01 = j01 - j02 * r21, c0 = F[0] - j02 * f2;
            const double a10 = j10 - j12 * r20, a11 = j11 - j12 * r21 - j13 * j31 * i33;
            const double c1 = F[1] - j12 * f2 - j13 * f3p * i33;
            const double invDet = 1.0 / (a00 * a11 - a01 * a10);
            double d[5];
            d[0] = (c0 * a11 - a01 * c1) * invDet;
            d[1] = (a00 * c1 - a10 * c0) * invDet;
            d[2] = f2 - r20 * d[0] - r21 * d[1];
            d[3] = (f3p - j31 * d[1]) * i33;
            d[4] = (F[4] - j43 * d[3]) * i44;
            // Step limit on the junction voltages (damped Newton).
            const double dbe = std::abs(d[0] - d[2]), dbc = std::abs(d[0] - d[1]);
            const double lim = 0.1;
            double scale = 1.0;
            if (dbe > lim) scale = std::min(scale, lim / dbe);
            if (dbc > lim) scale = std::min(scale, lim / dbc);
            if (std::abs(d[4]) > 0.5) scale = std::min(scale, 0.5 / std::abs(d[4]));
            double step = 0.0;
            for (int k = 0; k < 5; ++k) {
                u[k] -= scale * d[k];
                step = std::max(step, std::abs(scale * d[k]));
            }
            if (step < 1.0e-6) return true; // quadratic: the error left is below 1 nV
        }
        return false;
    }

    /// DC operating point: capacitors open, no input.
    void solveDcPoint() noexcept {
        // C3, C4, C5 open: no ladder current, P/Q at Vref.
        double u[5] = {0.64, 4.4, 0.01, kVref, kVref};
        (void)newtonIterate(u, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 400);
        dcB_ = vB_ = u[0]; dcC_ = vC_ = u[1]; dcE_ = vE_ = u[2]; vP_ = kVref; vQ_ = kVref;
        dcB_ = vB_; dcC_ = vC_; dcE_ = vE_;
    }

    void updateGain() noexcept {
        const double x = static_cast<double>(dist_);     // 100k B (linear)
        rA_ = std::max(x * kRdist, 1.0);                  // output .. wiper
        const double rB = (1.0 - x) * kRdist;             // wiper .. R13
        const double ga = 1.0 / rA_;
        gL_ = 1.0 / (rB + kR13 + rc8_);
        invG_ = 1.0 / (ga + gc7_ + gL_);
        alpha_ = (ga + gc7_) * invG_;
    }

    void updateNetwork() noexcept {
        const double t = static_cast<double>(tone_);  // 20k B: CW towards the high-pass leg
        const double l = static_cast<double>(level_); // 100k B
        const double rTa = std::max(t * kRtone, 1.0);
        const double rTb = std::max((1.0 - t) * kRtone, 1.0);
        const double rLu = std::max((1.0 - l) * kRlevel, 1.0);
        const double rLl = std::max(l * kRlevel, 1.0);
        std::array<double, kN * kN> m{};
        auto add = [&](int a, int b, double g) {
            if (a >= 0) m[static_cast<size_t>(a * kN + a)] += g;
            if (b >= 0) m[static_cast<size_t>(b * kN + b)] += g;
            if (a >= 0 && b >= 0) {
                m[static_cast<size_t>(a * kN + b)] -= g;
                m[static_cast<size_t>(b * kN + a)] -= g;
            }
        };
        add(kD, -1, gSrc_);
        add(kD, -1, gc10_);
        add(kD, kA, 1.0 / kR16);
        add(kA, -1, gc12_);
        add(kD, kK, gc11_);
        add(kK, kB, 1.0 / kR15);
        add(kB, -1, 1.0 / kR17);
        add(kA, kW3, 1.0 / rTa);
        add(kW3, kB, 1.0 / rTb);
        add(kW3, kW2, 1.0 / rLu);
        add(kW2, -1, 1.0 / rLl);
        add(kW2, kS, 1.0 / (kR18 + kRon));
        add(kS, -1, 1.0 / kR19);
        add(kS, kG, gc13_);
        add(kG, -1, 1.0 / kR20);
        add(kG, -1, 1.0 / rIn3_);
        invert(m);
        zDD_ = inv_[kD][kD];
        clipper_.setPortResistance(static_cast<float>(zDD_));
    }

    void invert(std::array<double, kN * kN> a) noexcept {
        std::array<double, kN * kN> r{};
        for (int i = 0; i < kN; ++i) r[static_cast<size_t>(i * kN + i)] = 1.0;
        for (int c = 0; c < kN; ++c) {
            int p = c;
            for (int k = c + 1; k < kN; ++k)
                if (std::abs(a[static_cast<size_t>(k * kN + c)]) > std::abs(a[static_cast<size_t>(p * kN + c)])) p = k;
            if (p != c) {
                for (int k = 0; k < kN; ++k) {
                    std::swap(a[static_cast<size_t>(c * kN + k)], a[static_cast<size_t>(p * kN + k)]);
                    std::swap(r[static_cast<size_t>(c * kN + k)], r[static_cast<size_t>(p * kN + k)]);
                }
            }
            const double inv = 1.0 / a[static_cast<size_t>(c * kN + c)];
            for (int k = 0; k < kN; ++k) {
                a[static_cast<size_t>(c * kN + k)] *= inv;
                r[static_cast<size_t>(c * kN + k)] *= inv;
            }
            for (int rr = 0; rr < kN; ++rr) {
                if (rr == c) continue;
                const double f = a[static_cast<size_t>(rr * kN + c)];
                if (f == 0.0) continue;
                for (int k = 0; k < kN; ++k) {
                    a[static_cast<size_t>(rr * kN + k)] -= f * a[static_cast<size_t>(c * kN + k)];
                    r[static_cast<size_t>(rr * kN + k)] -= f * r[static_cast<size_t>(c * kN + k)];
                }
            }
        }
        for (int row = 0; row < kN; ++row)
            for (int col = 0; col < kN; ++col) inv_[col][row] = r[static_cast<size_t>(row * kN + col)];
    }

    void updateOutput() noexcept {
        q3Gain_ = kR21 / (kR21 + re3_);
        const double rTh3 = re3_ * kR21 / (re3_ + kR21);
        gSer_ = 1.0 / (rTh3 + kR22 + rc14_);
        useGridPole_ = cIn_ >= 1.0e-13;
        rCin_ = useGridPole_ ? 1.0 / (2.0 * sampleRate_ * cIn_) : 0.0;
        gStop_ = useGridPole_ ? 1.0 / (rStopper_ + rCin_) : 0.0;
        rJ_ = 1.0 / (gSer_ + 1.0 / kR23 + 1.0 / rLeak_ + gStop_);
    }

    double sampleRate_ = 48000.0;
    float dist_ = 0.5f, tone_ = 0.5f, level_ = 0.5f;
    double rLeak_ = 1.0e6, rStopper_ = 0.0, cIn_ = 0.0;

    OpAmpStage ic1a_, ic1b_;
    dsp::wdf::DiodeClipper clipper_{1, 1};

    // Input, Q1.
    double re1_ = 77.0, rIn1_ = 4.0e5, inGain_ = 1.0, hpB0_ = 1.0, hpA1_ = 0.0, hpS_ = 0.0;
    double q1Gain_ = 1.0, rTh1_ = 77.0;
    // Ladder and Q2.
    double rc2_ = 1.0, g1_ = 0.0, gc3_ = 0.0, m11_ = 1.0, m12_ = 0.0, m22_ = 1.0, invDet_ = 1.0;
    double u1_ = 0.0, b3_ = 0.0, gc4_ = 0.0, gc5_ = 0.0;
    double e2_ = 0.0, h3_ = 0.0, h4_ = 0.0, h5_ = 0.0;
    double vB_ = 0.64, vC_ = 4.4, vE_ = 0.01, vP_ = kVref, vQ_ = kVref;
    std::array<double, 5> uPrev_{0.64, 4.4, 0.01, kVref, kVref}; // Q2 nodes one sample earlier
    long long failedSolves_ = 0, retriedSolves_ = 0;
    double dcB_ = 0.64, dcC_ = 4.4, dcE_ = 0.01;
    // IC1B feedback.
    double rA_ = 5.0e4, gc7_ = 0.0, rc8_ = 1.0, gL_ = 0.0, invG_ = 1.0, alpha_ = 0.5, h7_ = 0.0, s8_ = 0.0;
    // Clip and tone network.
    double rc9_ = 1.0, gSrc_ = 0.0, gc10_ = 0.0, gc11_ = 0.0, gc12_ = 0.0, gc13_ = 0.0;
    double e9_ = 0.0, h10_ = 0.0, h11_ = 0.0, h12_ = 0.0, h13_ = 0.0, zDD_ = 1000.0;
    alignas(32) double inv_[kN][kN]{}; // [column][row]
    // Q3 and output.
    double re3_ = 90.0, rIn3_ = 2.7e6, q3Gain_ = 1.0, rc14_ = 1.0, gSer_ = 1.0e-3, rJ_ = 1.0e3, s14_ = 0.0;
    bool useGridPole_ = false;
    double rCin_ = 0.0, gStop_ = 0.0, jCin_ = 0.0;
};

} // namespace dsp::circuits::pedals
