#pragma once
#include "dsp/circuits/pedals/PedalPort.h"

#include "dsp/wdf/WDFNonlinear.h"
#include "dsp/circuits/pedals/OpAmpStage.h"
#include <algorithm>
#include <cmath>

namespace dsp::circuits::pedals {

/**
 * @brief Gold Transparent OD: op-amp overdrive with clean blend after the Klon Centaur
 * schematic. Parts and designators as the Aion Electronics "Refractor" legacy documentation
 * lists them (https://aionfx.com/app/files/docs/refractor_legacy_documentation.pdf, a
 * part-for-part replica). Connections cross-checked against ElectroSmash "Klon Centaur
 * Analysis" (https://electrosmash.com/klon-centaur-analysis), J. Chowdhury's BSD-3 circuit
 * model (github.com/jatinchowdhury18/KlonCentaur, sub-circuits FF1, FF2, gain stage,
 * clipping, tone) and G. Cox's KiCad netlist of a clone (github.com/grant-cox/KLON).
 *
 * All voltages are relative to the 4.5 V bias rail (R29/R30 27k + C18 47u, AC ground).
 * The summing amplifier's inverting input is a virtual ground; the three input networks
 * deliver their currents into it.
 *
 *  1. Input buffer (IC1a TL072, unity): R1 10k, C1 100n, R2 1M to the bias rail.
 *  2. Pre-amp network, driven by the buffer: C3 100n to node A; R6 10k || C5 68n from A to
 *     the gain stage's pin 5, GAIN1 track (pin 5 .. wiper = g * 100k) to the bias rail.
 *     Feed-forward 1: R7 1.5k from A to C16 1u (to ground) and R19 15k into the sum node.
 *  3. Gain stage (IC1b TL072, non-inverting, 9 V supply): R12 422k || C8 390p from the
 *     output to pin 6, R11 15k || C7 82n from pin 6 to R10 2k + the other GAIN1 track
 *     section ((1 - g) * 100k) to the bias rail. Gain 1 + 422k / (17k + track) at mid band.
 *  4. Feed-forward 2 (GAIN2 gang, opposite sense): R5 5.1k || C4 68n from the buffer to node
 *     X; X to ground through R8 1.5k and C6 390n + R9 1k; GAIN2 track X .. wiper W = g * 100k,
 *     W .. ground = (1 - g) * 100k. From W: R17 27k and R18 12k + C12 27n into the sum node,
 *     R15 22k + C11 2.2n to node H.
 *  5. Clipper: gain-stage output -> C9 1u -> R13 1k -> germanium pair to ground -> C10 1u ->
 *     node H -> R16 47k into the sum node. Nodes X, W, H and the diode node are one linear
 *     network solved implicitly with the diode pair (trapezoidal companions, scalar Newton).
 *  6. Summing amplifier (IC2a TL072, inverting, +18 V / -9 V): R20 392k || C13 820p.
 *  7. Treble (IC2b TL072, inverting, unity at mid band): R22 100k in, R24 100k feedback,
 *     C14 3.9n from pin 6 to the TREBLE wiper; TREBLE 10k with R21 1.8k to the input and
 *     R23 4.7k to the output.
 *  8. Output: C15 4.7u + R25 560 into OUTPUT 10k to ground, wiper to the jack (R28 100k
 *     pull-down), solved together with the amp's input network (grid leak, stopper, C_in).
 *
 * Op-amps are the dominant-pole model of OpAmpStage.h with TL072 data (GBW 3 MHz,
 * 13 V/us, A_ol 2e5). Swing: +-3 V on the 9 V rail (IC1), +-12 V on +18 V / -9 V (IC2).
 *
 * Documented assumptions:
 *  - The charge pump is an ideal +18 V / -9 V supply (issue #113 allows it).
 *  - The input networks are solved with the summing node at virtual ground; IC2a's finite
 *    gain and its rail clipping act back on them through their exact driving-point
 *    conductance at that node (taken with the diode pair off).
 *  - The original's germanium diodes are unidentified (ElectroSmash names 1N34A, Aion
 *    measures about 0.35 V forward). Pair modelled with Is 0.12 uA, n 1.5: 0.35 V at 1 mA.
 *  - The 68k anti-pop resistors on the bypass switch throws carry no signal while the
 *    effect is on and are left out.
 *  - Pots: GAIN 100k B dual, TREBLE 10k B, OUTPUT 10k B (linear, as in the original).
 */
class GoldTransparentOD {
public:
    GoldTransparentOD() noexcept {
        clipper_.setDiodeConfiguration(1, 1);
        clipper_.setParameters(kGeIs, kGeN);
        prepare(48000.0);
    }

    void prepare(double sampleRate) noexcept {
        sampleRate_ = std::max(sampleRate, 1000.0);
        const OpAmpSpec ic1{3.0e6, 13.0, 2.0e5, 3.0, -3.0};
        const OpAmpSpec ic2{3.0e6, 13.0, 2.0e5, 12.0, -12.0};
        gainAmp_.prepare(sampleRate_, ic1);
        sumAmp_.prepare(sampleRate_, ic2);
        toneAmp_.prepare(sampleRate_, ic2);
        clipper_.prepare(sampleRate_);
        K_ = 2.0 * sampleRate_;
        // Input: C1 into R2 with R1 in series (ideal pickup source), bilinear high-pass.
        const double kh = K_ * (kR1 + kR2) * kC1;
        inB0_ = (kR2 / (kR1 + kR2)) * kh / (kh + 1.0);
        inA1_ = (1.0 - kh) / (kh + 1.0);
        updateAll();
        reset();
    }

    void reset() noexcept {
        clipper_.reset();
        inX1_ = 0.0;
        inY1_ = 0.0;
        hC3_ = hC5_ = hC16_ = 0.0;
        hC7_ = hC8_ = 0.0;
        hC4_ = hC6_ = hC12_ = hC11_ = hC10_ = hC9_ = 0.0;
        hC13_ = hC14_ = hC15_ = 0.0;
        jCin_ = 0.0;
        gainAmp_.reset();
        sumAmp_.reset();
        toneAmp_.reset();
    }

    /// GAIN [0, 1] (dual gang).
    inline void setGain(float v) noexcept {
        const float c = std::clamp(v, 0.0f, 1.0f);
        if (c == gain_) return;
        gain_ = c;
        updateAll();
    }
    /// TREBLE [0, 1].
    inline void setTreble(float v) noexcept {
        const float c = std::clamp(v, 0.0f, 1.0f);
        if (c == treble_) return;
        treble_ = c;
        updateTone();
    }
    /// OUTPUT [0, 1].
    inline void setOutput(float v) noexcept {
        const float c = std::clamp(v, 0.0f, 1.0f);
        if (c == output_) return;
        output_ = c;
        updateOutput();
    }

    inline void setLoadParameters(float rLeak, float rStopper = 0.0f, float cIn = 0.0f) noexcept {
        rLeak_ = std::max(static_cast<double>(rLeak), 1000.0);
        rStopper_ = std::max(static_cast<double>(rStopper), 0.0);
        cIn_ = std::max(static_cast<double>(cIn), 0.0);
        updateOutput();
    }

    [[nodiscard]] float getGain() const noexcept { return gain_; }
    [[nodiscard]] float getTreble() const noexcept { return treble_; }
    [[nodiscard]] float getOutput() const noexcept { return output_; }

    /// Mid-band gain of the IC1b stage, 1 + R12 / (R11 + R10 + lower GAIN1 track).
    [[nodiscard]] double getGainStageMidband() const noexcept {
        return 1.0 + kR12 / (kR11 + kR10 + rGl_);
    }

    /// Output impedance at the jack: OUTPUT wiper (lower track || upper track + R25) || R28.
    /// C15 + R25 into the OUTPUT pot, R28 at the jack.
    [[nodiscard]] OutputPort getOutputPort() const noexcept {
        return {rOu_ + kR25, kC15, 1.0 / (1.0 / rOl_ + 1.0 / kR28)};
    }
    /// Bypassed: the input buffer drives the jack through the same output parts, without the pot.
    [[nodiscard]] static constexpr OutputPort getBypassPort() noexcept { return {kR25, kC15, kR28}; }
    [[nodiscard]] static constexpr InputLoad getInputLoad() noexcept { return {static_cast<float>(kR1 + kR2), 0.0f}; }
    [[nodiscard]] float getOutputImpedance() const noexcept {
        const double up = rOu_ + kR25;
        const double z = 1.0 / (1.0 / rOl_ + 1.0 / up + 1.0 / kR28);
        return static_cast<float>(z);
    }

    [[nodiscard]] inline float processSample(float vIn) noexcept {
        // 1. Input high-pass and unity buffer (IC1a, +-3 V swing).
        const double x = static_cast<double>(vIn);
        const double yIn = inB0_ * (x - inX1_) - inA1_ * inY1_;
        inX1_ = x;
        inY1_ = yIn;
        const double vB = std::clamp(yIn, -3.0, 3.0);

        // 2. Pre-amp network: nodes A, P (pin 5), F (FF1). Sum node at 0.
        //    Injections (G v = r): C3 from vB, C5 (A -> P) and C16 histories.
        double r1[3];
        r1[0] = gc3_ * vB - hC3_ + hC5_;
        r1[1] = -hC5_;
        r1[2] = hC16_;
        double v1[3];
        mul3(m1_, r1, v1);
        const double vA = v1[0], vP = v1[1], vF = v1[2];
        {
            hC3_ = 2.0 * gc3_ * (vB - vA) - hC3_;
            hC5_ = 2.0 * gc5_ * (vA - vP) - hC5_;
            hC16_ = 2.0 * gc16_ * vF - hC16_;
        }
        const double iFF1 = vF / kR19;

        // 3. Gain stage IC1b: v- = alpha * vO + gamma. Nodes M (pin 6) and N (R11/R10 junction).
        //    Unknown vO enters M through R12 || C8. Solve the 2x2 for the history part.
        double r2[2];
        r2[0] = hC7_ - hC8_;
        r2[1] = -hC7_;
        double v2h[2];
        mul2(m2_, r2, v2h);
        const double gamma1 = v2h[0];
        const double vO = gainAmp_.solve(vP, alpha1_, gamma1);
        const double vM = alpha1_ * vO + gamma1;
        const double vN = b2N_ * vO + v2h[1];
        hC8_ = 2.0 * gc8_ * (vO - vM) - hC8_;
        hC7_ = 2.0 * gc7_ * (vM - vN) - hC7_;

        // 4./5. FF2 + clipper: nodes X, W, H, D. Diode current leaves D.
        double r3[4];
        // C4 (vB -> X) history, C6+R9 series (X -> gnd), C12+R18 (W -> sum), C11+R15 (W -> H),
        // C10 (D -> H), C9+R13 series (vO -> D).
        const double e6 = hC6_ * rc6_ * gs6_;    // series RC branch: i = gs*(v_ab) - gs*rc*h
        const double e12 = hC12_ * rc12_ * gs12_;
        const double e11 = hC11_ * rc11_ * gs11_;
        const double e9 = hC9_ * rc9_ * gs9_;
        r3[0] = (gc4_ + kG5) * vB - hC4_ + e6;   // X
        r3[1] = e12 + e11;                        // W
        r3[2] = -e11 - hC10_;                     // H
        r3[3] = gs9_ * vO - e9 + hC10_;           // D
        double v3[4];
        mul4(m3_, r3, v3);
        const double vth = v3[3];
        const double vD = clipper_.solveNext(vth);
        const double iD = (vth - vD) / rth3_;
        const double vX = v3[0] - m3_[0][3] * iD;
        const double vW = v3[1] - m3_[1][3] * iD;
        const double vH = v3[2] - m3_[2][3] * iD;
        // Capacitor updates (series RC: capacitor voltage from the branch current).
        hC4_ = 2.0 * gc4_ * (vB - vX) - hC4_;
        {
            const double i6 = gs6_ * vX - e6;
            hC6_ = 2.0 * gc6_ * ((i6 + hC6_) * rc6_) - hC6_;
            const double i12 = gs12_ * vW - e12;
            hC12_ = 2.0 * gc12_ * ((i12 + hC12_) * rc12_) - hC12_;
            const double i11 = gs11_ * (vW - vH) - e11;
            hC11_ = 2.0 * gc11_ * ((i11 + hC11_) * rc11_) - hC11_;
            const double i9 = gs9_ * (vO - vD) - e9;
            hC9_ = 2.0 * gc9_ * ((i9 + hC9_) * rc9_) - hC9_;
            hC10_ = 2.0 * gc10_ * (vD - vH) - hC10_;
            iFF2_ = vW / kR17 + i12 + vH / kR16;
        }

        // 6. Summing amp IC2a (inverting): v- = alpha * vS + gamma.
        const double iIn = iFF1 + iFF2_;
        const double gammaS = (iIn - hC13_) / (gIn_ + gf13_);
        const double vS = sumAmp_.solve(0.0, alphaS_, gammaS);
        const double vSm = alphaS_ * vS + gammaS;
        hC13_ = 2.0 * gc13_ * (vS - vSm) - hC13_;

        // 7. Treble stage IC2b (inverting): nodes Q (pin 6) and T (TREBLE wiper).
        double r4[2];
        r4[0] = vS / kR22 - hC14_;
        r4[1] = vS * gTa_ + hC14_;
        double v4h[2];
        mul2(m4_, r4, v4h);
        const double vT = toneAmp_.solve(0.0, alphaT_, v4h[0]);
        const double vQ = alphaT_ * vT + v4h[0];
        const double vTw = b4T_ * vT + v4h[1];
        hC14_ = 2.0 * gc14_ * (vTw - vQ) - hC14_;

        // 8. Output: C15 + R25 + upper track into the jack node (lower track, R28, amp input).
        const double eCin = jCin_ * rCin_;
        const double vW0 = eCin * gStop_ * rJ_;
        const double iOut = (vT - vW0 - hC15_ * rc15_) * gOut_;
        hC15_ = 2.0 * gc15_ * ((iOut + hC15_) * rc15_) - hC15_;
        const double vJack = vW0 + rJ_ * iOut;
        double vGrid = vJack;
        if (useGridPole_) {
            vGrid = eCin + rCin_ * (vJack - eCin) * gStop_;
            jCin_ = 2.0 * vGrid / rCin_ - jCin_;
        }
        if (output_ <= 1.0e-6f) [[unlikely]] return 0.0f;
        return static_cast<float>(vGrid);
    }

private:
    // Parts (Aion Refractor list = original values).
    static constexpr double kR1 = 10.0e3, kR2 = 1.0e6, kC1 = 100.0e-9;
    static constexpr double kC3 = 100.0e-9, kR6 = 10.0e3, kC5 = 68.0e-9;
    static constexpr double kR7 = 1.5e3, kC16 = 1.0e-6, kR19 = 15.0e3;
    static constexpr double kR10 = 2.0e3, kR11 = 15.0e3, kC7 = 82.0e-9, kR12 = 422.0e3,
                            kC8 = 390.0e-12;
    static constexpr double kR5 = 5.1e3, kG5 = 1.0 / kR5, kC4 = 68.0e-9, kR8 = 1.5e3,
                            kC6 = 390.0e-9, kR9 = 1.0e3;
    static constexpr double kR17 = 27.0e3, kR18 = 12.0e3, kC12 = 27.0e-9;
    static constexpr double kR15 = 22.0e3, kC11 = 2.2e-9, kR16 = 47.0e3;
    static constexpr double kC9 = 1.0e-6, kR13 = 1.0e3, kC10 = 1.0e-6;
    static constexpr double kR20 = 392.0e3, kC13 = 820.0e-12;
    static constexpr double kR21 = 1.8e3, kR22 = 100.0e3, kR23 = 4.7e3, kR24 = 100.0e3,
                            kC14 = 3.9e-9, kRt = 10.0e3;
    static constexpr double kC15 = 4.7e-6, kR25 = 560.0, kRo = 10.0e3, kR28 = 100.0e3;
    static constexpr double kRg = 100.0e3; // GAIN dual 100k B
    static constexpr double kRmin = 1.0;   // pot end stop
    static constexpr float kGeIs = 1.2e-7f, kGeN = 1.5f;

    static void mul2(const double m[2][2], const double r[2], double o[2]) noexcept {
        o[0] = m[0][0] * r[0] + m[0][1] * r[1];
        o[1] = m[1][0] * r[0] + m[1][1] * r[1];
    }
    static void mul3(const double m[3][3], const double r[3], double o[3]) noexcept {
        for (int i = 0; i < 3; ++i) o[i] = m[i][0] * r[0] + m[i][1] * r[1] + m[i][2] * r[2];
    }
    static void mul4(const double m[4][4], const double r[4], double o[4]) noexcept {
        for (int i = 0; i < 4; ++i)
            o[i] = m[i][0] * r[0] + m[i][1] * r[1] + m[i][2] * r[2] + m[i][3] * r[3];
    }
    template <int N>
    static void invert(double a[N][N], double inv[N][N]) noexcept {
        for (int i = 0; i < N; ++i)
            for (int j = 0; j < N; ++j) inv[i][j] = (i == j) ? 1.0 : 0.0;
        for (int c = 0; c < N; ++c) {
            int p = c;
            for (int r = c + 1; r < N; ++r)
                if (std::abs(a[r][c]) > std::abs(a[p][c])) p = r;
            if (p != c)
                for (int j = 0; j < N; ++j) {
                    std::swap(a[c][j], a[p][j]);
                    std::swap(inv[c][j], inv[p][j]);
                }
            const double d = 1.0 / a[c][c];
            for (int j = 0; j < N; ++j) { a[c][j] *= d; inv[c][j] *= d; }
            for (int r = 0; r < N; ++r) {
                if (r == c) continue;
                const double f = a[r][c];
                if (f == 0.0) continue;
                for (int j = 0; j < N; ++j) { a[r][j] -= f * a[c][j]; inv[r][j] -= f * inv[c][j]; }
            }
        }
    }

    void updateAll() noexcept {
        const double K = K_;
        const double g = static_cast<double>(gain_);
        rGu_ = std::max(g * kRg, kRmin);          // GAIN1: pin 5 .. wiper
        rGl_ = std::max((1.0 - g) * kRg, kRmin);  // GAIN1: wiper .. R10
        rG2t_ = std::max(g * kRg, kRmin);         // GAIN2: X .. wiper
        rG2b_ = std::max((1.0 - g) * kRg, kRmin); // GAIN2: wiper .. ground

        gc3_ = K * kC3;
        gc5_ = K * kC5;
        gc16_ = K * kC16;
        {
            double a[3][3] = {};
            // A
            a[0][0] = gc3_ + 1.0 / kR6 + gc5_ + 1.0 / kR7;
            a[0][1] = -(1.0 / kR6 + gc5_);
            a[0][2] = -1.0 / kR7;
            // P
            a[1][0] = -(1.0 / kR6 + gc5_);
            a[1][1] = 1.0 / kR6 + gc5_ + 1.0 / rGu_;
            // F
            a[2][0] = -1.0 / kR7;
            a[2][2] = 1.0 / kR7 + gc16_ + 1.0 / kR19;
            invert<3>(a, m1_);
        }

        gc7_ = K * kC7;
        gc8_ = K * kC8;
        {
            const double gf = 1.0 / kR12 + gc8_;
            const double g11 = 1.0 / kR11 + gc7_;
            const double gb = 1.0 / (kR10 + rGl_);
            double a[2][2] = {{gf + g11, -g11}, {-g11, g11 + gb}};
            invert<2>(a, m2_);
            // vO enters node M with conductance gf.
            alpha1_ = m2_[0][0] * gf;
            b2N_ = m2_[1][0] * gf;
        }

        gc4_ = K * kC4;
        gc6_ = K * kC6;   rc6_ = 1.0 / gc6_;   gs6_ = 1.0 / (kR9 + rc6_);
        gc12_ = K * kC12; rc12_ = 1.0 / gc12_; gs12_ = 1.0 / (kR18 + rc12_);
        gc11_ = K * kC11; rc11_ = 1.0 / gc11_; gs11_ = 1.0 / (kR15 + rc11_);
        gc9_ = K * kC9;   rc9_ = 1.0 / gc9_;   gs9_ = 1.0 / (kR13 + rc9_);
        gc10_ = K * kC10;
        {
            const double gt = 1.0 / rG2t_;
            double a[4][4] = {};
            // X
            a[0][0] = gc4_ + kG5 + 1.0 / kR8 + gs6_ + gt;
            a[0][1] = -gt;
            // W
            a[1][0] = -gt;
            a[1][1] = gt + 1.0 / rG2b_ + 1.0 / kR17 + gs12_ + gs11_;
            a[1][2] = -gs11_;
            // H
            a[2][1] = -gs11_;
            a[2][2] = gs11_ + 1.0 / kR16 + gc10_;
            a[2][3] = -gc10_;
            // D
            a[3][2] = -gc10_;
            a[3][3] = gc10_ + gs9_;
            invert<4>(a, m3_);
            rth3_ = m3_[3][3];
            clipper_.setPortResistance(static_cast<float>(rth3_));
        }

        gc13_ = K * kC13;
        gf13_ = 1.0 / kR20 + gc13_;
        // Driving-point conductance of the input networks at the summing node (companion
        // models, diode pair off): I_in = I0 - gIn * v-, I0 computed with v- = 0.
        {
            const double g19 = 1.0 / kR19, g16 = 1.0 / kR16, gw = 1.0 / kR17 + gs12_;
            const double gIn1 = g19 - g19 * g19 * m1_[2][2];
            const double gIn3 = gw + g16 - (gw * gw * m3_[1][1] + gw * g16 * (m3_[1][2] + m3_[2][1]) +
                                            g16 * g16 * m3_[2][2]);
            gIn_ = gIn1 + gIn3;
        }
        alphaS_ = gf13_ / (gIn_ + gf13_);

        updateTone();
        updateOutput();
    }

    void updateTone() noexcept {
        const double t = static_cast<double>(treble_);
        const double ra = kR21 + (1.0 - t) * kRt;   // input side of the TREBLE pot
        const double rb = kR23 + t * kRt;           // output side
        gTa_ = 1.0 / ra;
        gTb_ = 1.0 / rb;
        gc14_ = K_ * kC14;
        double a[2][2] = {{1.0 / kR22 + 1.0 / kR24 + gc14_, -gc14_},
                          {-gc14_, gc14_ + gTa_ + gTb_}};
        invert<2>(a, m4_);
        // vT enters Q through R24 and T through rb.
        alphaT_ = m4_[0][0] / kR24 + m4_[0][1] * gTb_;
        b4T_ = m4_[1][0] / kR24 + m4_[1][1] * gTb_;
    }

    void updateOutput() noexcept {
        const double w = static_cast<double>(output_);
        rOl_ = std::max(w * kRo, 1.0e-3);
        rOu_ = std::max((1.0 - w) * kRo, 1.0e-3);
        useGridPole_ = cIn_ >= 1.0e-13;
        rCin_ = useGridPole_ ? 1.0 / (K_ * cIn_) : 0.0;
        gStop_ = useGridPole_ ? 1.0 / (rStopper_ + rCin_) : 0.0;
        rJ_ = 1.0 / (1.0 / rOl_ + 1.0 / kR28 + 1.0 / rLeak_ + gStop_);
        gc15_ = K_ * kC15;
        rc15_ = 1.0 / gc15_;
        gOut_ = 1.0 / (rc15_ + kR25 + rOu_ + rJ_);
    }

    double sampleRate_ = 48000.0, K_ = 96000.0;
    float gain_ = 0.5f, treble_ = 0.5f, output_ = 0.5f;
    double rLeak_ = 1.0e6, rStopper_ = 0.0, cIn_ = 0.0;

    OpAmpStage gainAmp_, sumAmp_, toneAmp_;
    dsp::wdf::DiodeClipper clipper_{1, 1};

    double inB0_ = 1.0, inA1_ = 0.0, inX1_ = 0.0, inY1_ = 0.0;
    double rGu_ = 5.0e4, rGl_ = 5.0e4, rG2t_ = 5.0e4, rG2b_ = 5.0e4;
    double m1_[3][3] = {}, m2_[2][2] = {}, m3_[4][4] = {}, m4_[2][2] = {};
    double gc3_ = 0.0, gc5_ = 0.0, gc16_ = 0.0, hC3_ = 0.0, hC5_ = 0.0, hC16_ = 0.0;
    double gc7_ = 0.0, gc8_ = 0.0, hC7_ = 0.0, hC8_ = 0.0, alpha1_ = 0.5, b2N_ = 0.0;
    double gc4_ = 0.0, hC4_ = 0.0;
    double gc6_ = 0.0, rc6_ = 0.0, gs6_ = 0.0, hC6_ = 0.0;
    double gc12_ = 0.0, rc12_ = 0.0, gs12_ = 0.0, hC12_ = 0.0;
    double gc11_ = 0.0, rc11_ = 0.0, gs11_ = 0.0, hC11_ = 0.0;
    double gc9_ = 0.0, rc9_ = 0.0, gs9_ = 0.0, hC9_ = 0.0;
    double gc10_ = 0.0, hC10_ = 0.0, rth3_ = 1000.0, iFF2_ = 0.0;
    double gc13_ = 0.0, gf13_ = 0.0, gIn_ = 0.0, alphaS_ = 0.5, hC13_ = 0.0;
    double gTa_ = 0.0, gTb_ = 0.0, gc14_ = 0.0, alphaT_ = 0.5, b4T_ = 0.0, hC14_ = 0.0;
    double rOl_ = 5000.0, rOu_ = 5000.0, rJ_ = 5000.0, gc15_ = 0.0, rc15_ = 0.0, gOut_ = 0.0,
           hC15_ = 0.0;
    bool useGridPole_ = false;
    double rCin_ = 0.0, gStop_ = 0.0, jCin_ = 0.0;
};

} // namespace dsp::circuits::pedals
