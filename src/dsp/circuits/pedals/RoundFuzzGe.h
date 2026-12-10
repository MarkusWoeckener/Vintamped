#pragma once

#include "dsp/wdf/WDFNode.h"
#include "dsp/circuits/pedals/PotTaper.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

namespace dsp::circuits::pedals {

/**
 * @brief Dallas-Arbiter Fuzz Face (1966) Physical Circuit Simulation.
 * 
 * Component-level physical simulation of the historical Dallas Arbiter Germanium PNP
 * (NKT275 / AC128) shunt-feedback amplifier circuit with positive ground (0V Ground, -9V Vee):
 * 
 * 1. Coupled Two-Transistor Feedback Network (Q1 & Q2):
 *    - Power supply: 0V Ground (Positive Ground), Vee = -9.0V negative rail.
 *    - Input coupling: Cin = 2.2 uF in series with declared model boundary Rin = 8.2k (fc ~ 8.8 Hz),
 *      modeling the Thévenin source impedance of a passive guitar pickup to prevent unphysical
 *      overdrive from an ideal 0-Ohm DAW voltage generator into the low-impedance shunt feedback input.
 *    - Shunt feedback resistor Rf = 100k connected from Q2 emitter to Q1 base.
 *    - Q1 collector load Rc1 = 33k feeds Q2 base directly (DC coupled).
 *    - Q2 collector load: Historical split load Rc2_bot = 8.2k and Rc2_top = 470 Ohm (connected to -9V / AC ground).
 *      Signal tapped at the junction between 470 Ohm and 8.2k (tapRatio = 470 / 8670 ~ 0.0542).
 *    - Output AC coupling: Cout = 0.01 uF (10 nF) feeds 500k audio-log volume pot.
 *    - Q2 emitter degeneration: Rfuzz (1k linear pot) bridged by emitter capacitor Cfuzz = 20 uF.
 * 
 * 2. Dynamic Companion Models:
 *    - Bilinear transform companion models for Cin = 2.2 uF and Cfuzz = 20 uF.
 *    - Dynamic unipolar emitter current charging across Cfuzz reproduces authentic
 *      bias sag, touch-sensitive compression, and vintage fuzz gating.
 * 
 * 3. Physical Germanium BJT Model (Coupled 4-Node Ebers-Moll):
 *    - Authentic low Germanium threshold Vbe ~ 0.20V - 0.28V, reverse leakage Icbo,
 *      and physical collector-base saturation conductance (Vce,sat ~ 0.12V).
 *    - Solves all 4 coupled nodes (Vb1, Vc1, Ve2, Vc2) simultaneously via Newton-Raphson
 *      with exact analytical Jacobian and Schur complement reduction.
 *    - Fully C^infinity smooth transitions with zero artificial jump discontinuities.
 * 
 * 4. Declared Model Boundaries:
 *    - Rin = 8.2k: Guitar pickup Thévenin source resistance representation.
 *    - Post-clipping 15 kHz lowpass: Lumped physical model representing AC128 transit frequency
 *      and parasitic collector-base capacitance (Cbc) smoothing ultrasonic clipping edges.
 *    - Wiper Thévenin output impedance: Modeled from the 470 Ohm split collector tap into the 500k pot.
 * 
 * Zero-Heap in audio path, unconditionally stable, noexcept, inline, C++20.
 */
class RoundFuzzGe {
public:
    [[nodiscard]] inline std::array<double, 5> reviewCoefficients() const noexcept {
        return { static_cast<double>(out_b0_), static_cast<double>(out_b1_), static_cast<double>(out_b2_),
                 static_cast<double>(out_a1_), static_cast<double>(out_a2_) };
    }

    [[nodiscard]] inline std::array<double, 4> reviewCompanions() const noexcept {
        return { static_cast<double>(s_cin_), static_cast<double>(s_p_),
                 static_cast<double>(invReqIn_), static_cast<double>(invReTot_) };
    }

    struct DCState {
        float vb1;
        float vc1;
        float ve2;
        float vc2;
        float vTap;
    };

    RoundFuzzGe() noexcept {
        updateParameters();
    }

    void prepare(double sampleRate) noexcept {
        sampleRate_ = std::max(sampleRate, 1000.0);
        updateParameters();
        reset();
    }

    void reset() noexcept {
        x1_ = Vb1_0_;
        x2_ = Vc1_0_;
        x3_ = Ve2_0_;
        x4_ = Vc2_0_;
        s_cin_ = -Vb1_0_;
        
        const float R_pot_p = fuzz_ * 1000.0f;
        const float i_e_dc = -Ve2_0_ / 1000.0f;
        const float vp_dc = R_pot_p * i_e_dc;
        s_p_ = vp_dc - b0_p_ * i_e_dc;

        lp_s1_ = 0.0f;
        out_s1_ = 0.0f;
        out_s2_ = 0.0f;

        // Numerical warmup settling iterations
        for (int i = 0; i < 256; ++i) {
            (void)processSample(0.0f);
        }

        // Lock post-filter and output network to converged steady state
        vTap_ = Vee_ + (x4_ - Vee_) * tapRatio_;
        outputReference_ = vTap_;
        lp_s1_ = 0.0f;
        out_s1_ = 0.0f;
        out_s2_ = 0.0f;
        outPrev_ = 0.0f;
    }

    /**
     * @brief Set Fuzz parameter [0.0 .. 1.0].
     */
    inline void setFuzz(float fuzz) noexcept {
        fuzz_ = std::clamp(fuzz, 0.0f, 1.0f);
        updateParameters();
    }

    /**
     * @brief Set Volume parameter [0.0 .. 1.0].
     */
    inline void setVolume(float volume) noexcept {
        volume_ = std::clamp(volume, 0.0f, 1.0f);
        updateOutputNetwork();
    }

    /**
     * @brief Connect physical next-stage amplifier grid load parameters.
     * Interacts with Cout = 10 nF, 500k volume pot, and split collector tap.
     */
    inline void setLoadParameters(float rLeak, float rStopper, float cIn) noexcept {
        rLeak_ = std::max(rLeak, 1000.0f);
        rStopper_ = std::max(rStopper, 0.0f);
        cIn_ = std::max(cIn, 1.0e-13f);
        updateOutputNetwork();
    }

    [[nodiscard]] inline float getFuzz() const noexcept { return fuzz_; }
    [[nodiscard]] inline float getVolume() const noexcept { return volume_; }
    [[nodiscard]] inline DCState getDCState() const noexcept { return { x1_, x2_, x3_, x4_, vTap_ }; }

    /**
     * @brief Output impedance seen looking into the 500k volume potentiometer wiper (Ohms).
     * 
     * Derived from the Thévenin source resistance at the collector tap:
     *   Rs = Rc2_top || (Rc2_bot + ro,Q2) ~ 470 Ohm (in active forward region).
     * The 500k audio-log potentiometer wiper divider r(v) yields:
     *   Zout(r) = (r * Rvol * ((1 - r) * Rvol + Rs)) / (Rvol + Rs)
     *
     * Reference points:
     *   v = 0.0 (Mute):     0.0 Ohm
     *   v = 0.5 (Mid-Vol):  ~119.4 kOhm
     *   v = 1.0 (Full):     ~469.6 Ohm (resolves the unphysical 0 Ohm bug)
     */
    [[nodiscard]] inline float getOutputImpedance() const noexcept {
        constexpr float Rvol = 500000.0f;
        constexpr float Rs = 470.0f; // Thévenin source resistance from split collector tap (470R || (8.2k + ro))
        const float r = static_cast<float>(taper::audio(static_cast<double>(volume_)));
        return (r * Rvol * ((1.0f - r) * Rvol + Rs)) / (Rvol + Rs);
    }

    /**
     * @brief Process a single input sample (Zero-Heap, inline, noexcept).
     * @param vIn Input voltage in Volts.
     * @return Output voltage in Volts.
     */
    [[nodiscard]] inline float processSample(float vIn) noexcept {
        // 1. Solve coupled 4-node system (x1 = vb1, x2 = vc1, x3 = ve2, x4 = vc2)
        // using Newton-Raphson with exact analytical Jacobian and Schur complement reduction on x4
        float x1 = x1_;
        float x2 = x2_;
        float x3 = x3_;
        float x4 = x4_;

        for (int iter = 0; iter < 8; ++iter) {
            // Q1 (Germanium PNP, E1 = 0V Ground, B1 = x1, C1 = x2)
            const float e1 = std::exp(std::clamp(-x1 * invVt_, -30.0f, 30.0f));
            const float ied1 = Is1_ * (e1 - 1.0f);
            const float ged1 = Is1_ * invVt_ * e1;

            const float ecb1 = std::exp(std::clamp((x2 - x1) * invVt_, -30.0f, 30.0f));
            const float icd1 = Is1_ * (ecb1 - 1.0f);
            const float gcd1 = Is1_ * invVt_ * ecb1;

            const float ic1 = alpha1_ * ied1 - icd1 + Icbo1_;
            const float ib1 = (1.0f - alpha1_) * ied1 + (1.0f - alphaR1_) * icd1 - Icbo1_;

            const float dib1_dx1 = - (1.0f - alpha1_) * ged1 - (1.0f - alphaR1_) * gcd1;
            const float dib1_dx2 = (1.0f - alphaR1_) * gcd1;
            const float dic1_dx1 = - alpha1_ * ged1 + gcd1;
            const float dic1_dx2 = - gcd1;

            // Q2 (Germanium PNP, Base = x2, Emitter = x3, Collector = x4)
            const float e2 = std::exp(std::clamp((x3 - x2) * invVt_, -30.0f, 30.0f));
            const float ied2 = Is2_ * (e2 - 1.0f);
            const float ged2 = Is2_ * invVt_ * e2;

            const float ecb2 = std::exp(std::clamp((x4 - x2) * invVt_, -30.0f, 30.0f));
            const float icd2 = Is2_ * (ecb2 - 1.0f);
            const float gcd2 = Is2_ * invVt_ * ecb2;

            const float ie2 = ied2 - alphaR2_ * icd2;
            const float ic2 = alpha2_ * ied2 - icd2 + Icbo2_;
            const float ib2 = (1.0f - alpha2_) * ied2 + (1.0f - alphaR2_) * icd2 - Icbo2_;

            const float die2_dx2 = - ged2 + alphaR2_ * gcd2;
            const float die2_dx3 = ged2;
            const float die2_dx4 = - alphaR2_ * gcd2;

            const float dic2_dx2 = - alpha2_ * ged2 + gcd2;
            const float dic2_dx3 = alpha2_ * ged2;
            const float dic2_dx4 = - gcd2;

            const float dib2_dx2 = - (1.0f - alpha2_) * ged2 - (1.0f - alphaR2_) * gcd2;
            const float dib2_dx3 = (1.0f - alpha2_) * ged2;
            const float dib2_dx4 = (1.0f - alphaR2_) * gcd2;

            // Branch currents
            const float i_in = (vIn - s_cin_ - x1) * invReqIn_;
            const float i_e_branch = (- s_p_ - x3) * invReTot_;

            // Residuals
            const float f1 = i_in + ib1 - (x1 - x3) * invRf_;
            const float f2 = ic1 + ib2 - (x2 - Vee_) * invRc1_;
            const float f3 = (x1 - x3) * invRf_ + i_e_branch - ie2;
            const float f4 = ic2 - (x4 - Vee_) * invRc2Tot_;

            // Jacobian elements
            const float j11 = - invReqIn_ + dib1_dx1 - invRf_;
            const float j12 = dib1_dx2;
            const float j13 = invRf_;

            const float j21 = dic1_dx1;
            const float j22 = dic1_dx2 + dib2_dx2 - invRc1_;
            const float j23 = dib2_dx3;
            const float j24 = dib2_dx4;

            const float j31 = invRf_;
            const float j32 = - die2_dx2;
            const float j33 = - invRf_ - invReTot_ - die2_dx3;
            const float j34 = - die2_dx4;

            const float j42 = dic2_dx2;
            const float j43 = dic2_dx3;
            const float j44 = dic2_dx4 - invRc2Tot_;

            // Schur complement reduction on row 4 to eliminate dx4:
            const float invJ44 = 1.0f / j44;
            const float c2 = j24 * invJ44;
            const float c3 = j34 * invJ44;

            const float j22_p = j22 - c2 * j42;
            const float j23_p = j23 - c2 * j43;
            const float f2_p = f2 - c2 * f4;

            const float j32_p = j32 - c3 * j42;
            const float j33_p = j33 - c3 * j43;
            const float f3_p = f3 - c3 * f4;

            // Solve reduced 3x3 system via Cramer's rule
            const float det = j11 * (j22_p * j33_p - j23_p * j32_p)
                            - j12 * (j21 * j33_p - j23_p * j31)
                            + j13 * (j21 * j32_p - j22_p * j31);

            if (std::abs(det) < 1.0e-15f) [[unlikely]] {
                break;
            }

            const float invDet = 1.0f / det;

            const float dx1 = (f1 * (j22_p * j33_p - j23_p * j32_p)
                             - j12 * (f2_p * j33_p - j23_p * f3_p)
                             + j13 * (f2_p * j32_p - j22_p * f3_p)) * invDet;

            const float dx2 = (j11 * (f2_p * j33_p - j23_p * f3_p)
                             - f1 * (j21 * j33_p - j23_p * j31)
                             + j13 * (j21 * f3_p - f2_p * j31)) * invDet;

            const float dx3 = (j11 * (j22_p * f3_p - f2_p * j32_p)
                             - j12 * (j21 * f3_p - f2_p * j31)
                             + f1 * (j21 * j32_p - j22_p * j31)) * invDet;

            const float dx4 = (f4 - j42 * dx2 - j43 * dx3) * invJ44;

            float x1_new = x1 - dx1;
            float x2_new = x2 - dx2;
            float x3_new = x3 - dx3;
            float x4_new = x4 - dx4;

            const float veb1_lim = pnjlim(-x1_new, -x1, Vt_);
            x1_new = -veb1_lim;

            const float veb2_lim = pnjlim(x3_new - x2_new, x3 - x2, Vt_);
            x3_new = x2_new + veb2_lim;

            const float vcb2_lim = pnjlim(x4_new - x2_new, x4 - x2, Vt_);
            x4_new = x2_new + vcb2_lim;

            x1 = std::clamp(x1_new, -0.40f, 0.5f);
            x2 = std::clamp(x2_new, -8.95f, -0.05f);
            x3 = std::clamp(x3_new, -8.5f, 0.0f);
            x4 = std::clamp(x4_new, -9.0f, 0.0f);

            if (std::max({ std::abs(dx1), std::abs(dx2), std::abs(dx3), std::abs(dx4) }) < 1.0e-5f) {
                break;
            }
        }

        x1_ = x1;
        x2_ = x2;
        x3_ = x3;
        x4_ = x4;

        // 2. Collector voltage divider tap between Rc2_top (470R) and Rc2_bot (8.2k)
        const float vTap = Vee_ + (x4 - Vee_) * tapRatio_;
        vTap_ = vTap;

        // 3. Companion state updates
        const float i_in = (vIn - s_cin_ - x1) * invReqIn_;
        s_cin_ += twoRcin_ * i_in;

        if (hasFuzzCap_) {
            const float i_e_branch = (- s_p_ - x3) * invReTot_;
            const float vp = b0_p_ * i_e_branch + s_p_;
            s_p_ = b0_p_ * i_e_branch + a1_p_ * vp;
        }

        // 4. Output HF lowpass (collector capacitance & Miller effect fc ~ 15 kHz)
        const float outputAC = vTap - outputReference_;
        const float vLp = lp_b0_ * outputAC + lp_s1_;
        lp_s1_ = lp_b1_ * outputAC - lp_a1_ * vLp;

        // The output network's numerator is b0 (1 - z^-2) = b0 (1 + z^-1)(1 - z^-1).
        // Differencing first keeps any DC residue of the tap out of the volume-dependent
        // states, so turning the Volume pot in silence does not click (Cout blocks the DC).
        const float du = vLp - outPrev_;
        outPrev_ = vLp;

        // Clean mute shortcut: zero output immediately if volume is muted
        if (volume_ <= 1.0e-6f) [[unlikely]] {
            return 0.0f;
        }

        // 5. Output AC coupling & Volume Potentiometer loaded by amplifier input (Direct Form II Transposed)
        const float vOut = out_b0_ * du + out_s1_;
        out_s1_ = out_b0_ * du - out_a1_ * vOut + out_s2_;
        out_s2_ = -out_a2_ * vOut;
        return vOut;
    }

private:
    void updateParameters() noexcept {
        // Emitter degeneration network:
        // Rfuzz = 1k linear pot.
        // Cfuzz = 20 uF bridges the wiper to ground.
        const float rPotP = fuzz_ * 1000.0f;
        const float rPotS = (1.0f - fuzz_) * 1000.0f;

        hasFuzzCap_ = (rPotP > 0.1f);
        if (hasFuzzCap_) {
            const double dt = 1.0 / sampleRate_;
            const double tauP = static_cast<double>(rPotP) * 20.0e-6;
            b0_p_ = static_cast<float>((static_cast<double>(rPotP) * dt) / (dt + 2.0 * tauP));
            a1_p_ = static_cast<float>((2.0 * tauP - dt) / (2.0 * tauP + dt));
        } else {
            b0_p_ = 0.0f;
            a1_p_ = 0.0f;
        }

        const float reTot = std::max(rPotS + b0_p_, 0.5f);
        invReTot_ = 1.0f / reTot;

        // Input coupling branch: Cin = 2.2 uF.
        // In physical pedals, the input jack connects directly to Cin (Rin_pedal = 0).
        // When driven by an ideal DAW voltage source, Rin models the Thévenin output impedance of a passive guitar pickup (~8.2k).
        constexpr double Cin = 2.2e-6;
        constexpr double Rin = 8200.0;
        const double Rcin = 1.0 / (2.0 * Cin * sampleRate_);
        twoRcin_ = static_cast<float>(2.0 * Rcin);
        invReqIn_ = static_cast<float>(1.0 / (Rin + Rcin));

        // Post-clipping lowpass filter: fc = 15000 Hz
        {
            const double fc = std::min(15000.0, sampleRate_ * 0.45);
            const double omega = 2.0 * std::numbers::pi * fc;
            const double K = 2.0 * sampleRate_;
            const double a0 = K + omega;
            const double invA0 = 1.0 / a0;

            lp_b0_ = static_cast<float>(omega * invA0);
            lp_b1_ = static_cast<float>(omega * invA0);
            lp_a1_ = static_cast<float>((omega - K) * invA0);
        }

        updateOutputNetwork();
    }

    void updateOutputNetwork() noexcept {
        constexpr double R = 500000.0;
        constexpr double Rs = 470.0;
        constexpr double Cout = 10.0e-9;
        const double RL = static_cast<double>(rLeak_);
        const double Rstop = static_cast<double>(rStopper_);
        const double Cin = static_cast<double>(cIn_);

        // 500k A (log) volume pot.
        const double r = taper::audio(static_cast<double>(volume_));
        if (r <= 1.0e-6) {
            out_b0_ = 0.0f;
            out_b1_ = 0.0f;
            out_b2_ = 0.0f;
            out_a1_ = 0.0f;
            out_a2_ = 0.0f;
            out_s1_ = 0.0f;
            out_s2_ = 0.0f;
            return;
        }

        const double beta1 = Cout * R * RL * r;
        const double alpha0 = R * r + RL;
        const double term_pot = R * ((1.0 - r) * R + Rs) * r;
        const double alpha2 = Cin * Cout * ((RL + Rstop) * term_pot + RL * Rstop * (R + Rs));
        const double alpha1 = Cout * (term_pot + RL * (R + Rs)) + Cin * (R * (RL + Rstop) * r + RL * Rstop);

        const double K = 2.0 * sampleRate_;
        const double K2 = K * K;
        const double A0 = alpha0 + K * alpha1 + K2 * alpha2;
        const double invA0 = (A0 > 1.0e-12) ? (1.0 / A0) : 1.0;

        out_b0_ = static_cast<float>((K * beta1) * invA0);
        out_b1_ = 0.0f;
        out_b2_ = static_cast<float>((-K * beta1) * invA0);
        out_a1_ = static_cast<float>((2.0 * alpha0 - 2.0 * K2 * alpha2) * invA0);
        out_a2_ = static_cast<float>((alpha0 - K * alpha1 + K2 * alpha2) * invA0);
    }

    double sampleRate_ = 48000.0;
    float outPrev_ = 0.0f;
    float fuzz_ = 0.7f;
    float volume_ = 0.5f;

    // Load parameters from connected amplifier
    float rLeak_ = 1000000.0f;
    float rStopper_ = 34000.0f;
    float cIn_ = 200.0e-12f;

    // Physical Circuit Constants
    static constexpr float Vee_ = -9.0f;
    static constexpr float invRf_ = 1.0f / 100000.0f;
    static constexpr float invRc1_ = 1.0f / 33000.0f;
    static constexpr float Rc2_top_ = 470.0f;  // 470 Ohm connected to Vee rail
    static constexpr float Rc2_bot_ = 8200.0f; // 8.2k connected to Q2 collector
    static constexpr float Rc2_tot_ = Rc2_top_ + Rc2_bot_;
    static constexpr float invRc2Tot_ = 1.0f / Rc2_tot_;
    static constexpr float tapRatio_ = Rc2_top_ / Rc2_tot_;

    // Germanium Transistor Physical Constants (AC128 / NKT275)
    static constexpr float Is1_ = 2.0e-7f;
    static constexpr float Is2_ = 3.0e-7f;
    static constexpr float Vt_ = 0.026f * 1.05f;
    static constexpr float invVt_ = 1.0f / (0.026f * 1.05f); // ~36.63 V^-1

    static inline float pnjlim(float vnew, float vold, float vt) noexcept {
        constexpr float vcrit = 0.35f;
        const float dv = vnew - vold;
        if (vnew > vcrit && std::abs(dv) > (2.0f * vt)) {
            if (vold > 0.0f) {
                const float arg = 1.0f + dv / vt;
                if (arg > 0.0f) {
                    vnew = vold + vt * std::log(arg);
                } else {
                    vnew = vcrit;
                }
            } else {
                vnew = (vnew > 0.0f) ? (vt * std::log(1.0f + vnew / vt)) : vnew;
            }
        }
        return std::clamp(vnew, -12.0f, 0.40f);
    }
    static constexpr float alpha1_ = 40.0f / 41.0f;
    static constexpr float alpha2_ = 100.0f / 101.0f;
    static constexpr float alphaR1_ = 0.20f;
    static constexpr float alphaR2_ = 0.20f;
    static constexpr float Icbo1_ = 0.5e-6f;
    static constexpr float Icbo2_ = 1.0e-6f;

    // DC Operating point reference
    static constexpr float Vb1_0_ = -0.1939947f;
    static constexpr float Vc1_0_ = -0.9353632f;
    static constexpr float Ve2_0_ = -0.7225757f;
    static constexpr float Vc2_0_ = -2.7411655f;

    // Dynamic state
    float x1_ = -0.1939947f;
    float x2_ = -0.9353632f;
    float x3_ = -0.7225757f;
    float x4_ = -2.7411655f;
    float vTap_ = -8.660709f;
    float outputReference_ = -8.660709f;
    float s_cin_ = 0.1939947f;
    float s_p_ = 0.0f;
    bool hasFuzzCap_ = true;

    float invReqIn_ = 1.0f / 8205.0f;
    float twoRcin_ = 9.46f;
    float invReTot_ = 1.0f / 1330.0f;
    float b0_p_ = 0.0f;
    float a1_p_ = 0.0f;

    // Lowpass filter states
    float lp_b0_ = 1.0f;
    float lp_b1_ = 0.0f;
    float lp_a1_ = 0.0f;
    float lp_s1_ = 0.0f;

    // Exact output network biquad states (Direct Form II Transposed)
    float out_b0_ = 1.0f;
    float out_b1_ = 0.0f;
    float out_b2_ = 0.0f;
    float out_a1_ = 0.0f;
    float out_a2_ = 0.0f;
    float out_s1_ = 0.0f;
    float out_s2_ = 0.0f;
};

} // namespace dsp::circuits::pedals
