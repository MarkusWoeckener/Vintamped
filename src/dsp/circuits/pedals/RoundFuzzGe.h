#pragma once
#include "dsp/circuits/pedals/PedalPort.h"

#include "dsp/wdf/Double4.h"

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
 * 5. Silicon factory version (switch on the pedal, issue #115):
 *    - Same topology with BC108C NPN transistors, negative ground and the 470 Ohm of the
 *      Q2 collector split changed to 330 Ohm (fuzzcentral.ssguitar.com/fuzzface.php: "the
 *      470-ohm resistor became 330-ohm", the only part changed besides the transistors).
 *    - The NPN circuit is the mirror image of the PNP one: it is solved as the PNP network
 *      with silicon parameters on the negated input, and the output is negated back.
 *    - BC108C (Central Semiconductor BC107-109 data sheet): hFE 500 (small-signal typical),
 *      VBE 0.62 V at 2 mA (mid of 0.55..0.70 V), reverse beta 5 and no leakage (ICBO <= 15 nA).
 *    - DC operating point solved once at construction (caps open).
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
        solveSiliconOperatingPoint();
        updateParameters();
    }

    /// Factory version: false = germanium (PNP, 1966), true = silicon (BC108C NPN, 330 Ohm).
    inline void setSilicon(bool silicon) noexcept {
        if (silicon == silicon_) return;
        silicon_ = silicon;
        applyVersionConstants();
        updateParameters();
        reset();
    }
    [[nodiscard]] inline bool getSilicon() const noexcept { return silicon_; }
    /// Solved DC operating point of the active version (vb1, vc1, ve2, vc2; PNP coordinates).
    [[nodiscard]] inline std::array<float, 4> getDCOperatingPoint() const noexcept { return dc_; }

    void prepare(double sampleRate) noexcept {
        sampleRate_ = std::max(sampleRate, 1000.0);
        updateParameters();
        reset();
    }

    void reset() noexcept {
        x1_ = dc_[0];
        x2_ = dc_[1];
        x3_ = dc_[2];
        x4_ = dc_[3];
        xPrev_ = {x1_, x2_, x3_, x4_};
        s_cin_ = -dc_[0];
        source_.reset();
        
        const float R_pot_p = fuzz_ * 1000.0f;
        const float i_e_dc = -dc_[2] / 1000.0f;
        const float vp_dc = R_pot_p * i_e_dc;
        s_p_ = vp_dc - b0_p_ * i_e_dc;

        lp_s1_ = 0.0f;
        out_s1_ = 0.0f;
        out_s2_ = 0.0f;

        // Numerical warmup settling iterations
        for (int i = 0; i < 256; ++i) {
            (void)processCore(0.0f);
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

    /// The pedal in front of this one (its output network); nullptr = the guitar.
    void setSource(const OutputPort* port) noexcept {
        if (!hasSource_ && port == nullptr) return;
        if (hasSource_ != (port != nullptr)) source_.reset();
        hasSource_ = port != nullptr;
        if (hasSource_) source_.set(*port, sampleRate_);
        updateParameters();
    }
    /// Output network: collector tap, 10 nF, VOLUME pot.
    /// Current this input draws from the pedal in front (A).
    [[nodiscard]] double getSourceCurrent() const noexcept { return hasSource_ ? source_.current() : 0.0; }
    [[nodiscard]] OutputPort getOutputPort() const noexcept {
        const double r = taper::audio(static_cast<double>(volume_));
        return {static_cast<double>(Rc2_top_) + (1.0 - r) * 500000.0, 10.0e-9, r * 500000.0};
    }

    [[nodiscard]] inline float getFuzz() const noexcept { return fuzz_; }
    [[nodiscard]] inline float getVolume() const noexcept { return volume_; }
    [[nodiscard]] inline DCState getDCState() const noexcept { return { static_cast<float>(x1_), static_cast<float>(x2_), static_cast<float>(x3_), static_cast<float>(x4_), vTap_ }; }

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
        const float Rs = Rc2_top_; // Thévenin source resistance from split collector tap (470R / 330R || (8.2k + ro))
        const float r = static_cast<float>(taper::audio(static_cast<double>(volume_)));
        return (r * Rvol * ((1.0f - r) * Rvol + Rs)) / (Rvol + Rs);
    }

    /**
     * @brief Process a single input sample (Zero-Heap, inline, noexcept).
     * @param vIn Input voltage in Volts.
     * @return Output voltage in Volts.
     */
    [[nodiscard]] inline float processSample(float vIn) noexcept {
        // NPN silicon version: mirror image of the PNP network (all node voltages negated).
        return silicon_ ? -processCore(-vIn) : processCore(vIn);
    }

private:
    /// Newton solve of the coupled Q1/Q2 nodes, in double; true on convergence: the rounding of a float junction
    /// exponent alone moves the silicon collector by about 1 mV.
    inline bool solveNodes(double vIn, double& x1, double& x2, double& x3, double& x4) noexcept {
        const double Vee_ = static_cast<double>(RoundFuzzGe::Vee_);
        const double invVt_ = static_cast<double>(RoundFuzzGe::invVt_);
        const double Vt_ = static_cast<double>(RoundFuzzGe::Vt_);
        const double invRf_ = static_cast<double>(RoundFuzzGe::invRf_);
        const double invRc1_ = static_cast<double>(RoundFuzzGe::invRc1_);
        const double invRc2Tot_ = static_cast<double>(this->invRc2Tot_);
        const double Is1_ = static_cast<double>(this->Is1_), Is2_ = static_cast<double>(this->Is2_);
        const double alpha1_ = static_cast<double>(this->alpha1_), alpha2_ = static_cast<double>(this->alpha2_);
        const double alphaR1_ = static_cast<double>(this->alphaR1_), alphaR2_ = static_cast<double>(this->alphaR2_);
        const double Icbo1_ = static_cast<double>(this->Icbo1_), Icbo2_ = static_cast<double>(this->Icbo2_);
        const double invReqIn_ = static_cast<double>(this->invReqIn_), invReTot_ = static_cast<double>(this->invReTot_);
        const double s_cin_ = static_cast<double>(this->s_cin_), s_p_ = static_cast<double>(this->s_p_);
        const double vcrit = static_cast<double>(vcrit_), vjMax = static_cast<double>(vjMax_), x2Max = static_cast<double>(x2Max_);
        
        for (int iter = 0; iter < 60; ++iter) {
            // Q1 (Germanium PNP, E1 = 0V Ground, B1 = x1, C1 = x2)
            using wdf::Double4;
            alignas(32) double e[4] = {-x1, x2 - x1, x3 - x2, x4 - x2};
            exp(max(min(Double4::load(e) * Double4::all(invVt_), Double4::all(30.0)), Double4::all(-30.0))).store(e);
            const double e1 = e[0];
            const double ied1 = Is1_ * (e1 - 1.0);
            const double ged1 = Is1_ * invVt_ * e1;

            const double ecb1 = e[1];
            const double icd1 = Is1_ * (ecb1 - 1.0);
            const double gcd1 = Is1_ * invVt_ * ecb1;

            const double ic1 = alpha1_ * ied1 - icd1 + Icbo1_;
            const double ib1 = (1.0 - alpha1_) * ied1 + (1.0 - alphaR1_) * icd1 - Icbo1_;

            const double dib1_dx1 = - (1.0 - alpha1_) * ged1 - (1.0 - alphaR1_) * gcd1;
            const double dib1_dx2 = (1.0 - alphaR1_) * gcd1;
            const double dic1_dx1 = - alpha1_ * ged1 + gcd1;
            const double dic1_dx2 = - gcd1;

            // Q2 (Germanium PNP, Base = x2, Emitter = x3, Collector = x4)
            const double e2 = e[2];
            const double ied2 = Is2_ * (e2 - 1.0);
            const double ged2 = Is2_ * invVt_ * e2;

            const double ecb2 = e[3];
            const double icd2 = Is2_ * (ecb2 - 1.0);
            const double gcd2 = Is2_ * invVt_ * ecb2;

            const double ie2 = ied2 - alphaR2_ * icd2;
            const double ic2 = alpha2_ * ied2 - icd2 + Icbo2_;
            const double ib2 = (1.0 - alpha2_) * ied2 + (1.0 - alphaR2_) * icd2 - Icbo2_;

            const double die2_dx2 = - ged2 + alphaR2_ * gcd2;
            const double die2_dx3 = ged2;
            const double die2_dx4 = - alphaR2_ * gcd2;

            const double dic2_dx2 = - alpha2_ * ged2 + gcd2;
            const double dic2_dx3 = alpha2_ * ged2;
            const double dic2_dx4 = - gcd2;

            const double dib2_dx2 = - (1.0 - alpha2_) * ged2 - (1.0 - alphaR2_) * gcd2;
            const double dib2_dx3 = (1.0 - alpha2_) * ged2;
            const double dib2_dx4 = (1.0 - alphaR2_) * gcd2;

            // Branch currents
            const double i_in = (vIn - s_cin_ - x1) * invReqIn_;
            const double i_e_branch = (- s_p_ - x3) * invReTot_;

            // Residuals
            const double f1 = i_in + ib1 - (x1 - x3) * invRf_;
            const double f2 = ic1 + ib2 - (x2 - Vee_) * invRc1_;
            const double f3 = (x1 - x3) * invRf_ + i_e_branch - ie2;
            const double f4 = ic2 - (x4 - Vee_) * invRc2Tot_;

            // Jacobian elements
            const double j11 = - invReqIn_ + dib1_dx1 - invRf_;
            const double j12 = dib1_dx2;
            const double j13 = invRf_;

            const double j21 = dic1_dx1;
            const double j22 = dic1_dx2 + dib2_dx2 - invRc1_;
            const double j23 = dib2_dx3;
            const double j24 = dib2_dx4;

            const double j31 = invRf_;
            const double j32 = - die2_dx2;
            const double j33 = - invRf_ - invReTot_ - die2_dx3;
            const double j34 = - die2_dx4;

            const double j42 = dic2_dx2;
            const double j43 = dic2_dx3;
            const double j44 = dic2_dx4 - invRc2Tot_;

            // Schur complement reduction on row 4 to eliminate dx4:
            const double invJ44 = 1.0 / j44;
            const double c2 = j24 * invJ44;
            const double c3 = j34 * invJ44;

            const double j22_p = j22 - c2 * j42;
            const double j23_p = j23 - c2 * j43;
            const double f2_p = f2 - c2 * f4;

            const double j32_p = j32 - c3 * j42;
            const double j33_p = j33 - c3 * j43;
            const double f3_p = f3 - c3 * f4;

            // Solve reduced 3x3 system via Cramer's rule
            const double det = j11 * (j22_p * j33_p - j23_p * j32_p)
                            - j12 * (j21 * j33_p - j23_p * j31)
                            + j13 * (j21 * j32_p - j22_p * j31);

            if (std::abs(det) < 1.0e-15) [[unlikely]] {
                break;
            }

            const double invDet = 1.0 / det;

            const double dx1 = (f1 * (j22_p * j33_p - j23_p * j32_p)
                             - j12 * (f2_p * j33_p - j23_p * f3_p)
                             + j13 * (f2_p * j32_p - j22_p * f3_p)) * invDet;

            const double dx2 = (j11 * (f2_p * j33_p - j23_p * f3_p)
                             - f1 * (j21 * j33_p - j23_p * j31)
                             + j13 * (j21 * f3_p - f2_p * j31)) * invDet;

            const double dx3 = (j11 * (j22_p * f3_p - f2_p * j32_p)
                             - j12 * (j21 * f3_p - f2_p * j31)
                             + f1 * (j21 * j32_p - j22_p * j31)) * invDet;

            const double dx4 = (f4 - j42 * dx2 - j43 * dx3) * invJ44;

            double x1_new = x1 - dx1;
            double x2_new = x2 - dx2;
            double x3_new = x3 - dx3;
            double x4_new = x4 - dx4;

            const double veb1_lim = pnjlimT<double>(-x1_new, -x1, Vt_, vcrit, vjMax);
            x1_new = -veb1_lim;

            const double veb2_lim = pnjlimT<double>(x3_new - x2_new, x3 - x2, Vt_, vcrit, vjMax);
            x3_new = x2_new + veb2_lim;

            const double vcb2_lim = pnjlimT<double>(x4_new - x2_new, x4 - x2, Vt_, vcrit, vjMax);
            x4_new = x2_new + vcb2_lim;

            x1 = std::clamp(x1_new, -vjMax, 0.5);
            x2 = std::clamp(x2_new, -8.95, x2Max);
            x3 = std::clamp(x3_new, -8.5, 0.0);
            x4 = std::clamp(x4_new, -9.0, 0.0);

            if (std::max({ std::abs(dx1), std::abs(dx2), std::abs(dx3), std::abs(dx4) }) < 1.0e-5) {
                return true;
            }
        }
        return false;
    }

    [[nodiscard]] inline float processCore(float vJack) noexcept {
        const double vIn = hasSource_ ? source_.effective(static_cast<double>(vJack)) : static_cast<double>(vJack);
        // 1. Solve coupled 4-node system (x1 = vb1, x2 = vc1, x3 = ve2, x4 = vc2)
        // using Newton-Raphson with exact analytical Jacobian and Schur complement reduction on x4
        // Start from the linear extrapolation of the last two samples.
        double x1 = 2.0 * x1_ - xPrev_[0], x2 = 2.0 * x2_ - xPrev_[1];
        double x3 = 2.0 * x3_ - xPrev_[2], x4 = 2.0 * x4_ - xPrev_[3];
        xPrev_ = {x1_, x2_, x3_, x4_};
        if (!solveNodes(vIn, x1, x2, x3, x4)) [[unlikely]] {
            // A jump the extrapolation missed: once more from the previous sample.
            x1 = x1_; x2 = x2_; x3 = x3_; x4 = x4_;
            (void)solveNodes(vIn, x1, x2, x3, x4);
        }
        x1_ = x1;
        x2_ = x2;
        x3_ = x3;
        x4_ = x4;

        // 2. Collector voltage divider tap between Rc2_top (470R) and Rc2_bot (8.2k)
        const double vTap = Vee_ + (x4 - Vee_) * tapRatio_;
        vTap_ = static_cast<float>(vTap);

        // 3. Companion state updates
        const double i_in = (vIn - s_cin_ - x1) * invReqIn_;
        s_cin_ += twoRcin_ * i_in;
        if (hasSource_) source_.commit(i_in);

        if (hasFuzzCap_) {
            const double i_e_branch = (- s_p_ - x3) * invReTot_;
            const double vp = b0_p_ * i_e_branch + s_p_;
            s_p_ = b0_p_ * i_e_branch + a1_p_ * vp;
        }

        // 4. Output HF lowpass (collector capacitance & Miller effect fc ~ 15 kHz)
        const double outputAC = vTap - outputReference_;
        const double vLp = lp_b0_ * outputAC + lp_s1_;
        lp_s1_ = lp_b1_ * outputAC - lp_a1_ * vLp;

        // The output network's numerator is b0 (1 - z^-2) = b0 (1 + z^-1)(1 - z^-1).
        // Differencing first keeps any DC residue of the tap out of the volume-dependent
        // states, so turning the Volume pot in silence does not click (Cout blocks the DC).
        const double du = vLp - outPrev_;
        outPrev_ = vLp;

        // Clean mute shortcut: zero output immediately if volume is muted
        if (volume_ <= 1.0e-6f) [[unlikely]] {
            return 0.0f;
        }

        // 5. Output AC coupling & Volume Potentiometer loaded by amplifier input (Direct Form II Transposed)
        const double vOut = out_b0_ * du + out_s1_;
        out_s1_ = out_b0_ * du - out_a1_ * vOut + out_s2_;
        out_s2_ = -out_a2_ * vOut;
        return static_cast<float>(vOut);
    }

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
            b0_p_ = (static_cast<double>(rPotP) * dt) / (dt + 2.0 * tauP);
            a1_p_ = (2.0 * tauP - dt) / (2.0 * tauP + dt);
        } else {
            b0_p_ = 0.0f;
            a1_p_ = 0.0f;
        }

        const double reTot = std::max(rPotS + b0_p_, 0.5);
        invReTot_ = 1.0f / reTot;

        // Input coupling branch: Cin = 2.2 uF.
        // In physical pedals, the input jack connects directly to Cin (Rin_pedal = 0).
        // When driven by an ideal DAW voltage source, Rin models the Thévenin output impedance of a passive guitar pickup (~8.2k).
        constexpr double Cin = 2.2e-6;
        // Behind another pedal the source is that pedal's output network instead.
        const double Rin = hasSource_ ? source_.r() : 8200.0;
        const double Rcin = 1.0 / (2.0 * Cin * sampleRate_);
        twoRcin_ = 2.0 * Rcin;
        invReqIn_ = 1.0 / (Rin + Rcin);

        // Post-clipping lowpass filter: fc = 15000 Hz
        {
            const double fc = std::min(15000.0, sampleRate_ * 0.45);
            const double omega = 2.0 * std::numbers::pi * fc;
            const double K = 2.0 * sampleRate_;
            const double a0 = K + omega;
            const double invA0 = 1.0 / a0;

            lp_b0_ = omega * invA0;
            lp_b1_ = omega * invA0;
            lp_a1_ = (omega - K) * invA0;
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

        out_b0_ = (K * beta1) * invA0;
        out_b1_ = 0.0f;
        out_b2_ = (-K * beta1) * invA0;
        out_a1_ = (2.0 * alpha0 - 2.0 * K2 * alpha2) * invA0;
        out_a2_ = (alpha0 - K * alpha1 + K2 * alpha2) * invA0;
    }

    double sampleRate_ = 48000.0;
    SourcePort source_;
    bool hasSource_ = false;
    double outPrev_ = 0.0;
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
    static constexpr float Rc2_bot_ = 8200.0f; // 8.2k connected to Q2 collector
    float Rc2_top_ = 470.0f;  // 470 Ohm (germanium) / 330 Ohm (silicon) connected to Vee rail
    double invRc2Tot_ = 1.0f / (470.0f + Rc2_bot_);
    double tapRatio_ = 470.0f / (470.0f + Rc2_bot_);

    // Transistor constants: germanium AC128 / NKT275 by default, BC108C for the silicon version.
    static constexpr float Vt_ = 0.026f * 1.05f;
    static constexpr float invVt_ = 1.0f / (0.026f * 1.05f); // ~36.63 V^-1
    static constexpr float kSiIs = 2.741144e-13f;            // 2 mA * exp(-0.62 V / Vt_): VBE 0.62 V at 2 mA
    float Is1_ = 2.0e-7f;
    float Is2_ = 3.0e-7f;
    float alpha1_ = 40.0f / 41.0f;
    float alpha2_ = 100.0f / 101.0f;
    float alphaR1_ = 0.20f;
    float alphaR2_ = 0.20f;
    float Icbo1_ = 0.5e-6f;
    float Icbo2_ = 1.0e-6f;
    float vcrit_ = 0.35f;   // junction-limiting knee (pnjlim)
    float vjMax_ = 0.40f;   // largest forward junction voltage a Newton step may reach
    float x2Max_ = -0.05f;  // Q1 collector limit (germanium Vce,sat ~ 0.12 V; silicon saturates lower)
    bool silicon_ = false;

    void applyVersionConstants() noexcept {
        if (silicon_) {
            Rc2_top_ = 330.0f;
            Is1_ = Is2_ = kSiIs;
            alpha1_ = alpha2_ = 500.0f / 501.0f;
            alphaR1_ = alphaR2_ = 5.0f / 6.0f;
            Icbo1_ = Icbo2_ = 0.0f;
            vcrit_ = 0.68f;
            vjMax_ = 0.95f;
            x2Max_ = -0.001f;
            dc_ = dcSilicon_;
        } else {
            Rc2_top_ = 470.0f;
            Is1_ = 2.0e-7f;
            Is2_ = 3.0e-7f;
            alpha1_ = 40.0f / 41.0f;
            alpha2_ = 100.0f / 101.0f;
            alphaR1_ = alphaR2_ = 0.20f;
            Icbo1_ = 0.5e-6f;
            Icbo2_ = 1.0e-6f;
            vcrit_ = 0.35f;
            vjMax_ = 0.40f;
            x2Max_ = -0.05f;
            dc_ = kDcGermanium;
        }
        invRc2Tot_ = 1.0f / (Rc2_top_ + Rc2_bot_);
        tapRatio_ = Rc2_top_ / (Rc2_top_ + Rc2_bot_);
    }

    /// DC operating point of the silicon version (Cin and Cfuzz open, 1k from Q2 emitter
    /// to ground): damped Newton with a numerical Jacobian, once per instance.
    void solveSiliconOperatingPoint() noexcept {
        const double is = kSiIs, af = 500.0 / 501.0, ar = 5.0 / 6.0, vt = Vt_;
        auto ebers = [&](double vbe, double vbc, double& ie, double& ic, double& ib) {
            const double idf = is * (std::exp(std::min(vbe / vt, 60.0)) - 1.0);
            const double idr = is * (std::exp(std::min(vbc / vt, 60.0)) - 1.0);
            ie = idf - ar * idr;
            ic = af * idf - idr;
            ib = ie - ic;
        };
        // PNP coordinates (mirror of the NPN circuit): emitter-base forward = E above B.
        auto residual = [&](const std::array<double, 4>& x, std::array<double, 4>& f) {
            double ie1, ic1, ib1, ie2, ic2, ib2;
            ebers(0.0 - x[0], x[1] - x[0], ie1, ic1, ib1);
            ebers(x[2] - x[1], x[3] - x[1], ie2, ic2, ib2);
            f[0] = ib1 - (x[0] - x[2]) / 100000.0;
            f[1] = ic1 + ib2 - (x[1] + 9.0) / 33000.0;
            f[2] = (x[0] - x[2]) / 100000.0 - x[2] / 1000.0 - ie2;
            f[3] = ic2 - (x[3] + 9.0) / (330.0 + 8200.0);
        };
        std::array<double, 4> x{-0.58, -1.2, -0.6, -3.0}, f{}, fh{};
        for (int it = 0; it < 200; ++it) {
            residual(x, f);
            double J[4][5];
            for (int c = 0; c < 4; ++c) {
                auto xh = x;
                xh[c] += 1.0e-7;
                residual(xh, fh);
                for (int r = 0; r < 4; ++r) J[r][c] = (fh[r] - f[r]) / 1.0e-7;
            }
            for (int r = 0; r < 4; ++r) J[r][4] = -f[r];
            for (int c = 0; c < 4; ++c) {          // Gauss elimination, partial pivoting
                int p = c;
                for (int r = c + 1; r < 4; ++r) if (std::abs(J[r][c]) > std::abs(J[p][c])) p = r;
                for (int k = 0; k < 5; ++k) std::swap(J[c][k], J[p][k]);
                for (int r = c + 1; r < 4; ++r) {
                    const double m = J[r][c] / J[c][c];
                    for (int k = c; k < 5; ++k) J[r][k] -= m * J[c][k];
                }
            }
            std::array<double, 4> dx{};
            for (int r = 3; r >= 0; --r) {
                double acc = J[r][4];
                for (int k = r + 1; k < 4; ++k) acc -= J[r][k] * dx[k];
                dx[r] = acc / J[r][r];
            }
            double step = 0.0;
            for (int i = 0; i < 4; ++i) {
                dx[i] = std::clamp(dx[i], -0.05, 0.05); // damping: junctions move <= 50 mV per step
                x[i] += dx[i];
                step = std::max(step, std::abs(dx[i]));
            }
            if (step < 1.0e-12) break;
        }
        for (int i = 0; i < 4; ++i) dcSilicon_[i] = static_cast<float>(x[i]);
    }

    template <typename T>
    static inline T pnjlimT(T vnew, T vold, T vt, T vcrit, T vmax) noexcept {
        const T dv = vnew - vold;
        if (vnew > vcrit && std::abs(dv) > (T(2.0) * vt)) {
            if (vold > T(0.0)) {
                const T arg = T(1.0) + dv / vt;
                if (arg > T(0.0)) {
                    vnew = vold + vt * std::log(arg);
                } else {
                    vnew = vcrit;
                }
            } else {
                vnew = (vnew > 0.0f) ? (vt * std::log(1.0f + vnew / vt)) : vnew;
            }
        }
        return std::clamp(vnew, T(-12.0), vmax);
    }

    // DC operating points (vb1, vc1, ve2, vc2) in PNP coordinates.
    static constexpr std::array<float, 4> kDcGermanium{-0.1939947f, -0.9353632f, -0.7225757f, -2.7411655f};
    std::array<float, 4> dcSilicon_{};
    std::array<float, 4> dc_ = kDcGermanium;

    // Dynamic state
    double x1_ = -0.1939947;
    double x2_ = -0.9353632;
    double x3_ = -0.7225757;
    double x4_ = -2.7411655;
    std::array<double, 4> xPrev_{}; // the same nodes one sample earlier
    float vTap_ = -8.660709f;
    double outputReference_ = -8.660709;
    double s_cin_ = 0.1939947;
    double s_p_ = 0.0;
    bool hasFuzzCap_ = true;

    double invReqIn_ = 1.0f / 8205.0;
    double twoRcin_ = 9.46;
    double invReTot_ = 1.0f / 1330.0;
    double b0_p_ = 0.0;
    double a1_p_ = 0.0;

    // Lowpass filter states
    double lp_b0_ = 1.0;
    double lp_b1_ = 0.0;
    double lp_a1_ = 0.0;
    double lp_s1_ = 0.0;

    // Exact output network biquad states (Direct Form II Transposed)
    double out_b0_ = 1.0;
    double out_b1_ = 0.0;
    double out_b2_ = 0.0;
    double out_a1_ = 0.0;
    double out_a2_ = 0.0;
    double out_s1_ = 0.0;
    double out_s2_ = 0.0;
};

} // namespace dsp::circuits::pedals
