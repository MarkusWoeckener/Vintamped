#pragma once

#include "dsp/wdf/WDFNode.h"
#include <algorithm>
#include <cmath>
#include <numbers>

namespace dsp::circuits::pedals {

/**
 * @brief Dallas Rangemaster Treble Booster.
 * 
 * Authentic physical circuit simulation of the Mullard OC44 Germanium PNP
 * transistor stage in common-emitter configuration:
 * 
 * 1. Reference & Classification:
 *    - Schematic reference: General Guitar Gadgets (GGG) redraw by JD Sleep (19.04.2003,
 *      Dallas_Rangemaster_pnp.pdf).
 *    - Classification: Historical enthusiast redraw / adaptation (not an original 1965
 *      Dallas Arbiter factory service sheet).
 * 
 * 2. Physical Circuit Topology:
 *    - Power supply: Positive Ground (0V Ground, -9V V_EE supply rail).
 *    - Input coupling: Cin = 5 nF interacts with dynamic BJT base impedance (Rin ~ 2.4k .. 10k)
 *      producing the signature steep bass cut (< 1.35 kHz) and mid/treble bite (+24 dB @ 3 kHz).
 *    - Base bias network: R1 = 470k to negative rail (-9V), R2 = 68k to ground.
 *    - Emitter network: Re = 3.9k parallel with Ce = 47 uF bypass capacitor.
 *      Ce dynamically tracks and buffers the DC operating point, providing authentic
 *      self-biasing, dynamic bias sag, and duty cycle modulation under hard pick attacks.
 *    - Collector load: Rc = 10k potentiometer (Boost control, Lug 1 to -9V, Lug 3 to collector).
 *      No separate artificial collector resistor exists; the pot itself is the collector load.
 *    - Output coupling: Cout = 10 nF capacitor connects from wiper (Lug 2) to output jack,
 *      forming a highpass filter with connected load: fc = 1 / (2*pi * (Zout + Rload) * Cout).
 *    - High-frequency roll-off: Governed physically by source/load Miller and cable interaction
 *      (Rthev * Cin in RigManager), eliminating duplicate fixed artificial low-pass filters.
 * 
 * 3. Large-Signal Germanium Ebers-Moll Transistor Model:
 *    - Modeled as a physical Germanium PNP BJT (Mullard OC44):
 *      - Low forward conduction threshold: Vbe ~ 0.2V .. 0.3V
 *      - Saturation current Is = 20 nA, ideality factor eta = 1.05
 *      - Reverse collector-base leakage: Icbo = 2 uA
 *      - Current gain beta = 85 (alpha = 0.9884)
 *      - Early collector output resistance: ro ~ 100 kOhm
 *    - Base-Emitter forward junction solved via Newton-Raphson on the Norton companion loop.
 *    - Collector-Base junction provides physical soft Germanium saturation (clamped near Ve)
 *      and negative rail cutoff (-9V).
 *    - Natural phase inversion of the common-emitter stage.
 * 
 * 4. Output Volume & Wiper:
 *    - 10k potentiometer wiper with unified physical output impedance:
 *      Zout(r) = (r * Rpot) || ((1 - r) * Rpot + ro)
 *      yielding 0 Ohm at mute, ~4.8k at mid, and ~9.1k (or 10k for ideal ro) at full boost.
 * 
 * Zero-Heap in audio path, unconditionally stable, noexcept, inline.
 */
class TrebleBooster {
public:
    TrebleBooster() noexcept {
        updateParameters();
        updateOutputCoupling();
    }

    void prepare(double sampleRate) noexcept {
        sampleRate_ = std::max(sampleRate, 1000.0);
        updateParameters();
        updateOutputCoupling();
        reset();
    }

    void reset() noexcept {
        Ieq_cin_ = G_cin_ * Vb0_;
        Ieq_ce_ = G_ce_ * Ve0_;
        v_eb_ = Veb0_;
        dc_s1_ = 0.0f;
    }

    /**
     * @brief Set Boost parameter [0.0 .. 1.0] (controls 10k collector pot wiper).
     */
    inline void setBoost(float boost) noexcept {
        boost_ = std::clamp(boost, 0.0f, 1.0f);
        updateOutputCoupling();
    }

    /**
     * @brief Set Level parameter [0.0 .. 1.0] (controls 10k collector pot wiper).
     */
    inline void setLevel(float level) noexcept {
        level_ = std::clamp(level, 0.0f, 1.0f);
        updateOutputCoupling();
    }

    [[nodiscard]] inline float getBoost() const noexcept { return boost_; }
    [[nodiscard]] inline float getLevel() const noexcept { return level_; }

    /**
     * @brief Effective normalized wiper position of the 10k collector potentiometer [0.0 .. 1.0].
     */
    [[nodiscard]] inline float getWiper() const noexcept {
        return std::clamp(boost_ * level_, 0.0f, 1.0f);
    }

    /**
     * @brief Output impedance seen looking into the 10k collector potentiometer wiper (Ohms).
     * 
     * Derived from Dallas Rangemaster circuit topology (JD Sleep / GGG redraw, 19.04.2003):
     * The 10k pot is the collector load resistor connected between the OC44 collector and the -9V
     * supply rail (AC ground). Looking into the wiper at position r in [0, 1]:
     * - Branch to -9V rail (AC ground): r * Rpot
     * - Branch to collector: (1 - r) * Rpot in series with BJT Early collector output resistance ro (~100k)
     * Total parallel impedance:
     *   Zout(r) = (r * Rpot) || ((1 - r) * Rpot + ro)
     * At r = 0: 0 Ohm (wiper at -9V AC ground -> mute)
     * At r = 0.5: ~4.77k Ohm (or 5.0k for ideal current source)
     * At r = 1.0: Rpot || ro = 10k || 100k = 9091 Ohm (resolving old 5k error from artificial duplicate Rcoll)
     */
    [[nodiscard]] inline float getOutputImpedance() const noexcept {
        const float w = getWiper();
        const float r = std::clamp(w * (0.40f + 0.60f * w), 0.0f, 1.0f);
        constexpr float Rpot = 10000.0f;
        constexpr float ro = 100000.0f; // BJT Early collector output resistance (~100k)
        const float rTop = (1.0f - r) * Rpot + ro;
        const float rBot = r * Rpot;
        return (rTop + rBot > 0.0f) ? (rTop * rBot) / (rTop + rBot) : 0.0f;
    }

    /**
     * @brief Set connected amplifier / next stage load resistance (Ohms).
     * Interacts with Cout = 10 nF to determine low-frequency cutoff: fc = 1 / (2*pi*(Zout + Rload)*Cout).
     */
    inline void setLoadResistance(float rLoad) noexcept {
        loadResistance_ = std::max(rLoad, 100.0f);
        updateOutputCoupling();
    }

    [[nodiscard]] inline float getLoadResistance() const noexcept { return loadResistance_; }

    /**
     * @brief Process a single input sample (Zero-Heap, inline, noexcept).
     * @param vIn Input voltage in Volts.
     * @return Output voltage in Volts.
     */
    [[nodiscard]] inline float processSample(float vIn) noexcept {
        // 1. Physical Rangemaster input: Guitar connects directly to Cin = 5 nF (no artificial pre-gain)
        const float vInEff = vIn;

        // 2. Base & Emitter Thévenin/Norton companion sources
        const float iSrcB = G_cin_ * vInEff + Ieq_cin_ + Vee_G1_;
        const float vThB = iSrcB * invGb_;
        const float vThE = Ieq_ce_ * invGePrime_;
        const float vTarget = (vThE - vThB) - RthB_Icbo_;

        // 3. Newton-Raphson solve of BJT Base-Emitter junction: veb + Rloop * Ie(veb) = vTarget
        float veb = v_eb_;
        for (int iter = 0; iter < 4; ++iter) {
            const float arg = std::clamp(veb * invVt_, -40.0f, 40.0f);
            const float expArg = std::exp(arg);
            const float ie = Is_ * (expArg - 1.0f);
            const float f = veb + Rloop_ * ie - vTarget;
            const float fPrime = 1.0f + Rloop_ * Is_invVt_ * expArg;
            veb -= f / fPrime;
        }
        v_eb_ = veb;

        const float arg = std::clamp(veb * invVt_, -40.0f, 40.0f);
        const float expArg = std::exp(arg);
        const float ie = Is_ * (expArg - 1.0f);
        const float ib = ie * invBetaPlus1_ + Icbo_;

        const float ve = vThE - RthE_ * ie;
        const float vb = vThB + RthB_ * ib;

        // 4. Ebers-Moll Collector junction:
        // Solves Vc with physical Germanium collector-base diode for soft saturation:
        // Vc + Rc * Ics * (exp((Vc - Vb)/Vt) - 1) = Vee + Rc * alpha * ie
        const float vcThev = Vee_ + Rc_ * (alpha_ * ie + Ics_);
        float vc = std::min(vcThev, vb + 0.1f);
        for (int iter = 0; iter < 4; ++iter) {
            const float argC = std::clamp((vc - vb) * invVt_, -40.0f, 40.0f);
            const float expArgC = std::exp(argC);
            const float fC = vc + Rc_ * Ics_ * (expArgC - 1.0f) - (Vee_ + Rc_ * alpha_ * ie);
            const float fPrimeC = 1.0f + Rc_ * Ics_invVt_ * expArgC;
            vc -= fC / fPrimeC;
        }

        // 5. AC collector output picked off at the 10k collector potentiometer wiper:
        // Authentic 10k log pot taper from -9V rail (wiper = 0 -> mute) to collector (wiper = 1 -> full boost)
        const float w = getWiper();
        const float wiperTaper = w * (0.40f + 0.60f * w);
        const float vColAC = wiperTaper * (vc - Vc0_);

        // 6. Trapezoidal companion state updates for Cin and Ce
        Ieq_cin_ = - (twoGCin_ * (vInEff - vb) + Ieq_cin_);
        Ieq_ce_ = - (twoGCe_ * (-ve) + Ieq_ce_);

        // 7. Output DC-Blocking capacitor Cout = 10 nF interacting with load resistance:
        // fc = 1 / (2*pi * (Zout + Rload) * Cout)
        const float vDc = dc_b0_ * vColAC + dc_s1_;
        dc_s1_ = dc_b1_ * vColAC - dc_a1_ * vDc;

        return vDc;
    }

private:
    void updateParameters() noexcept {
        constexpr double Cin = 5.0e-9;   // 5 nF input coupling capacitor
        constexpr double Ce  = 47.0e-6;  // 47 uF emitter bypass capacitor
        constexpr double R1  = 470.0e3;  // 470k bias resistor to -9V
        constexpr double R2  = 68.0e3;   // 68k bias resistor to Ground
        constexpr double Re  = 3900.0;   // 3.9k emitter degeneration resistor
        constexpr double Rc  = 10000.0;  // 10k collector load potentiometer
        constexpr double Vee = -9.0;     // -9V negative power rail

        // Germanium PNP OC44 model parameters
        constexpr double Is   = 2.0e-8;  // 20 nA saturation current
        constexpr double eta  = 1.05;    // Ideality factor
        constexpr double beta = 85.0;    // Forward current gain hFE
        constexpr double Icbo = 2.0e-6;  // 2 uA reverse leakage current
        constexpr double Ics  = Icbo;

        constexpr double Vt   = 0.02585 * eta;
        constexpr double alpha = beta / (beta + 1.0);

        Is_ = static_cast<float>(Is);
        Vt_ = static_cast<float>(Vt);
        invVt_ = static_cast<float>(1.0 / Vt);
        Is_invVt_ = static_cast<float>(Is / Vt);
        beta_ = static_cast<float>(beta);
        alpha_ = static_cast<float>(alpha);
        invBetaPlus1_ = static_cast<float>(1.0 / (beta + 1.0));
        Icbo_ = static_cast<float>(Icbo);
        Ics_ = static_cast<float>(Ics);
        Ics_invVt_ = static_cast<float>(Ics / Vt);
        Vee_ = static_cast<float>(Vee);
        Rc_ = static_cast<float>(Rc);

        // 1. Solve exact continuous-time DC operating point via Newton-Raphson
        const double Gb_dc = 1.0 / R1 + 1.0 / R2;
        double veb = 0.25;
        for (int iter = 0; iter < 50; ++iter) {
            const double ie = Is * (std::exp(veb / Vt) - 1.0);
            const double ib = ie / (beta + 1.0) + Icbo;
            const double ve = -ie * Re;
            const double vb = (Vee / R1 + ib) / Gb_dc;
            const double f = ve - vb - veb;

            const double dIe = (Is / Vt) * std::exp(veb / Vt);
            const double dIb = dIe / (beta + 1.0);
            const double dVe = -dIe * Re;
            const double dVb = dIb / Gb_dc;
            const double df = dVe - dVb - 1.0;
            veb -= f / df;
        }

        Veb0_ = static_cast<float>(veb);
        const double ie0 = Is * (std::exp(veb / Vt) - 1.0);
        Ve0_ = static_cast<float>(-ie0 * Re);
        Vb0_ = static_cast<float>(Ve0_ - Veb0_);

        // Solve DC collector voltage with Germanium collector diode
        const double vcThev0 = Vee + Rc * (alpha * ie0 + Ics);
        double vc0 = std::min(vcThev0, static_cast<double>(Vb0_) + 0.1);
        for (int iter = 0; iter < 10; ++iter) {
            const double argC = std::clamp((vc0 - Vb0_) / Vt, -40.0, 40.0);
            const double expArgC = std::exp(argC);
            const double fC = vc0 + Rc * Ics * (expArgC - 1.0) - (Vee + Rc * alpha * ie0);
            const double fPrimeC = 1.0 + Rc * (Ics / Vt) * expArgC;
            vc0 -= fC / fPrimeC;
        }
        Vc0_ = static_cast<float>(vc0);

        // 2. Discrete Companion Conductances & Resistances
        const double G_cin = 2.0 * Cin * sampleRate_;
        const double G_ce = 2.0 * Ce * sampleRate_;
        const double G1 = 1.0 / R1;
        const double G2 = 1.0 / R2;
        const double Ge = 1.0 / Re;
        const double Ge_prime = G_ce + Ge;
        const double Gb = G_cin + G1 + G2;

        const double Rth_e = 1.0 / Ge_prime;
        const double Rth_b = 1.0 / Gb;
        const double R_loop = Rth_e + Rth_b / (beta + 1.0);

        G_cin_ = static_cast<float>(G_cin);
        G_ce_ = static_cast<float>(G_ce);
        twoGCin_ = static_cast<float>(2.0 * G_cin);
        twoGCe_ = static_cast<float>(2.0 * G_ce);
        Vee_G1_ = static_cast<float>(Vee * G1);
        invGb_ = static_cast<float>(1.0 / Gb);
        invGePrime_ = static_cast<float>(1.0 / Ge_prime);
        RthE_ = static_cast<float>(Rth_e);
        RthB_ = static_cast<float>(Rth_b);
        RthB_Icbo_ = static_cast<float>(Rth_b * Icbo);
        Rloop_ = static_cast<float>(R_loop);

    }

    void updateOutputCoupling() noexcept {
        constexpr double Cout = 10.0e-9; // 10 nF output coupling capacitor
        const double rTot = static_cast<double>(getOutputImpedance()) + static_cast<double>(loadResistance_);
        const double tau = rTot * Cout;
        const double K = 2.0 * sampleRate_;
        const double a0 = 1.0 + K * tau;
        const double invA0 = 1.0 / a0;

        dc_b0_ = static_cast<float>(K * tau * invA0);
        dc_b1_ = -dc_b0_;
        dc_a1_ = static_cast<float>((1.0 - K * tau) * invA0);
    }

    double sampleRate_ = 48000.0;
    float boost_ = 1.0f;
    float level_ = 0.7f;
    float loadResistance_ = 1000000.0f; // 1M standard tube preamp grid leak

    // Physical model constants
    float Is_ = 2.0e-8f;
    float Vt_ = 0.0271425f;
    float invVt_ = 36.842f;
    float Is_invVt_ = 7.368e-7f;
    float beta_ = 85.0f;
    float alpha_ = 0.988372f;
    float invBetaPlus1_ = 0.0116279f;
    float Icbo_ = 2.0e-6f;
    float Ics_ = 2.0e-6f;
    float Ics_invVt_ = 7.368e-5f;
    float Vee_ = -9.0f;
    float Rc_ = 10000.0f;

    // DC Operating Point
    float Veb0_ = 0.245f;
    float Ve0_ = -0.657f;
    float Vb0_ = -0.902f;
    float Vc0_ = -7.315f;

    // Companion network parameters
    float G_cin_ = 0.00048f;
    float G_ce_ = 4.512f;
    float twoGCin_ = 0.00096f;
    float twoGCe_ = 9.024f;
    float Vee_G1_ = -1.91489e-5f;
    float invGb_ = 2012.3f;
    float invGePrime_ = 0.2216f;
    float RthE_ = 0.2216f;
    float RthB_ = 2012.3f;
    float RthB_Icbo_ = 0.0040246f;
    float Rloop_ = 23.621f;

    // Companion states
    float Ieq_cin_ = 0.0f;
    float Ieq_ce_ = 0.0f;
    float v_eb_ = 0.245f;

    // Output DC-Blocking capacitor states (Cout = 10 nF interacting with load)
    float dc_b0_ = 1.0f;
    float dc_b1_ = -1.0f;
    float dc_a1_ = 0.0f;
    float dc_s1_ = 0.0f;
};

} // namespace dsp::circuits::pedals

