#pragma once

#include "PowerampBase.h"
#include <algorithm>
#include <cmath>

namespace dsp::circuits::poweramps {

/**
 * @brief Fender Deluxe Reverb 22W Push-Pull Power Amp (2x 6V6GT).
 * 
 * Physical topology:
 *  - Long-Tailed Pair (LTP) 12AT7/12AX7 Phase Inverter.
 *  - 2x 6V6GT Beam Power Tubes in Class AB push-pull.
 *  - GZ34 / 5AR4 Tube Rectifier Sag (~8%, drop ~15-20V), sweet spongy compression.
 *  - NFB loop (fixed feedback ratio).
 *  - Schumacher style Output Transformer (6.6k to 8 Ohm) with early, warm breakup.
 * 
 * Controls:
 *  - Master Volume [0.0 .. 1.0]
 * 
 * Zero-Heap in audio path, inline, noexcept.
 */
class Poweramp6V6 {
public:
    Poweramp6V6() noexcept {
        sag_.setNominalVoltage(410.0f);
        sag_.setMaxSagRatio(0.08f); // 8% GZ34/5AR4 tube rectifier sag (drop ~15-20V)
        sag_.setTimeConstants(0.012f, 0.095f);
        transformer_.setPrimaryImpedance(6600.0f);
        transformer_.setSecondaryImpedance(8.0f);
        transformer_.setSaturationVoltage(320.0f);
        transformer_.setNominalSupplyVoltage(410.0f);
        constexpr float rFb = 820.0f;
        constexpr float rShunt = 47.0f;
        nfb_.setFeedbackFactor(rShunt / (rFb + rShunt)); // 820 Ohm to 47 Ohm divider in LTP tail (~0.0542)
        nfb_.setPresence(0.0f);
        nfb_.setResonance(0.0f);
    }

    void prepare(double sampleRate) noexcept {
        sampleRate_ = std::max(sampleRate, 1000.0);
        phaseInverter_.prepare(sampleRate_);
        sag_.prepare(sampleRate_);
        transformer_.prepare(sampleRate_);
        nfb_.prepare(sampleRate_);
        reset();
    }

    void reset() noexcept {
        phaseInverter_.reset();
        sag_.reset();
        transformer_.reset();
        nfb_.reset();
        prevSecOut_ = 0.0f;
    }

    // --- Controls ---

    inline void setMaster(float master) noexcept {
        master_ = std::clamp(master, 0.0f, 1.0f);
    }

    [[nodiscard]] inline float getMaster() const noexcept { return master_; }
    [[nodiscard]] inline float getSupplyVoltage() const noexcept { return sag_.getSupplyVoltage(); }
    [[nodiscard]] inline float getSagVoltage() const noexcept { return sag_.getSagVoltage(); }

    /**
     * @brief Process a single audio sample (Vin from preamp/master).
     * @param vIn Input signal voltage from preamp.
     * @param backEMF Instantaneous Back-EMF from speaker voice coil (Volts).
     * @return Output secondary voltage across speaker (Volts).
     */
    [[nodiscard]] inline float processSample(float vIn, float backEMF = 0.0f) noexcept {
        // 1. Master volume scaling
        const float vInputMaster = vIn * master_;

        // 2. Compute Negative Feedback voltage (820 Ohm to 47 Ohm divider into LTP tail)
        const float vNfb = nfb_.processSample(prevSecOut_, backEMF);

        // 3. 12AT7 LTP Phase Inverter (82k vs 100k plate asymmetry, 470 + 22k tail)
        const auto drive = phaseInverter_.processSample(vInputMaster, vNfb);

        // 4. Instantaneous B+ voltage (GZ34/5AR4 rectifier sag)
        const float vSupply = sag_.getSupplyVoltage();

        // 5. 2x 6V6GT Push-Pull Anode Currents (Koren beam power tetrode equations with 45V knee)
        const float ip1 = compute6V6Current(drive.drivePos, vSupply);
        const float ip2 = compute6V6Current(drive.driveNeg, vSupply);

        // Current demand for GZ34/5AR4 rectifier sag
        constexpr float kQuiescentTotal = 0.048f; // ~24mA * 2
        const float currentDemand = std::max(0.0f, (ip1 + ip2 - kQuiescentTotal) / 0.120f);
        sag_.update(currentDemand);

        // 6. Schumacher Output Transformer with core saturation
        const float vThev = transformer_.processSample(ip1, ip2, vSupply);

        // 7. Dynamic voice-coil impedance loading (Thévenin terminal voltage)
        // High NFB damping yields controlled +1.0 to +1.8 dB resonance rise
        const float vSec = vThev + kLoadImpedance * backEMF;
        prevSecOut_ = vSec;

        return vSec;
    }

    static constexpr float kLoadImpedance = 0.32f;
    [[nodiscard]] constexpr float getLoadImpedance() const noexcept { return kLoadImpedance; }

    // Diagnostics / sub-component access
    [[nodiscard]] const PhaseInverterLTP& getPhaseInverter() const noexcept { return phaseInverter_; }
    [[nodiscard]] const PowerSupplySag& getSag() const noexcept { return sag_; }
    [[nodiscard]] const OutputTransformer& getTransformer() const noexcept { return transformer_; }
    [[nodiscard]] const NFBNetwork& getNFB() const noexcept { return nfb_; }

private:
    /**
     * @brief 6V6GT Beam Power Tube Anode Current transfer function.
     * 
     * Physical Koren Beam Power Tetrode formulation:
     *  - Effective control-to-screen potential E1
     *  - 45V Knee voltage saturation
     *  - Screen grid compression under deep drive
     *  - Zero std::tanh heuristics, unconditionally stable.
     */
    [[nodiscard]] static inline float compute6V6Current(float vDrive, float vSupply) noexcept {
        constexpr float V_bias = -35.0f;
        float vgk = vDrive + V_bias;
        if (vgk > 0.0f) {
            // Physical grid conduction loading
            vgk = vgk / (1.0f + vgk * 0.15f);
        }
        return compute6V6CurrentAtGrid(vgk, vSupply, vSupply);
    }

public:
    /**
     * @brief Same 6V6GT law for an explicitly solved grid-cathode voltage.
     * @param vgk Internal grid-cathode voltage (grid conduction handled by the caller's network).
     * @param vScreen Screen-grid voltage.
     * @param vPlateSupply Plate supply at the OT centre tap (load-line origin).
     */
    [[nodiscard]] static inline float compute6V6CurrentAtGrid(float vgk, float vScreen, float vPlateSupply) noexcept {
        constexpr float mu = 10.0f;
        constexpr float Kp = 45.0f;
        constexpr float invMu = 1.0f / mu;
        constexpr float invKp = 1.0f / Kp;
        constexpr float Ex = 1.45f;
        constexpr float invKg1 = 1.0f / 1150.0f;
        constexpr float V_knee = 45.0f;
        constexpr float V_knee_sq = V_knee * V_knee;
        constexpr float Za = 1650.0f; // Half-primary dynamic plate load in push-pull class-B / full drive (6.6k / 4)
        constexpr float Za_V_knee_sq = Za * V_knee_sq;
        constexpr float I_q0 = 0.024f; // ~24 mA quiescent current per tube

        const float vg2 = vScreen; // Screen grid voltage tracks B+ sag
        const float vSupply = vPlateSupply;
        const float arg = Kp * (invMu + (vgk / vg2));

        if (arg < -8.0f) {
            return 0.0f; // Cutoff tube
        }

        const float logTerm = (arg > 6.0f) ? arg : std::log1p(std::exp(arg));

        const float E1 = (vg2 * invKp) * logTerm;
        if (E1 <= 0.0f) return 0.0f;

        const float Ik = std::pow(E1, Ex) * invKg1;
        if (Ik <= 1.0e-6f) return 0.0f;

        // Physical load-line operating point: Ip = Ik * f_knee(Vpk) where Vpk = vSupply - (Ip - I_q0) * Za
        float Ip = std::min(Ik, 0.140f);
        for (int iter = 0; iter < 2; ++iter) {
            const float vpk = std::max(vSupply - (Ip - I_q0) * Za, 1.0f);
            const float denom_sq = vpk * vpk + V_knee_sq;
            const float denom = std::sqrt(denom_sq);
            const float invDenom = 1.0f / denom;
            const float f_knee = vpk * invDenom;
            const float F = Ip - Ik * f_knee;
            if (std::abs(F) < 2.0e-5f) break;

            const float df_knee_term = (Ik * Za_V_knee_sq) * (invDenom / denom_sq);
            const float dF_dIp = 1.0f + df_knee_term;
            Ip = std::max(Ip - F / dF_dIp, 0.0001f);
        }

        return Ip;
    }

    /**
     * @brief Double-precision, fully converged evaluation of the same 6V6GT law.
     *
     * The float variant above stops its load-line Newton after at most two
     * steps or at a 20 uA residual, which makes the current a discontinuous
     * function of the grid voltage. Inside a closed feedback solve that
     * discontinuity turns into a small relaxation oscillation, so the AB763
     * path uses this continuous version (same constants, same equations).
     */
    [[nodiscard]] static inline double compute6V6CurrentAtGridExact(double vgk, double vScreen, double vPlateSupply) noexcept {
        double ip = 0.0, slope = 0.0;
        compute6V6CurrentAtGridExact(vgk, vScreen, vPlateSupply, ip, slope);
        return ip;
    }
    /**
     * @brief As above, also returning dIp/dVgk (analytic, for coupled Newton solves).
     */
    static inline void compute6V6CurrentAtGridExact(double vgk, double vScreen, double vPlateSupply,
                                                    double& ip, double& dIpdVgk) noexcept {
        constexpr double mu = 10.0, Kp = 45.0, Ex = 1.45, Kg1 = 1150.0;
        constexpr double V_knee_sq = 45.0 * 45.0, Za = 1650.0, I_q0 = 0.024;
        ip = 0.0; dIpdVgk = 0.0;
        const double arg = Kp * (1.0 / mu + vgk / vScreen);
        if (arg < -30.0) return;   // below 1e-13 A, continuous to the tolerance
        const double ea = std::exp(-std::abs(arg));
        const double softplus = std::max(arg, 0.0) + std::log1p(ea);
        const double sigmoid = arg >= 0.0 ? 1.0 / (1.0 + ea) : ea / (1.0 + ea);
        const double E1 = (vScreen / Kp) * softplus;
        if (E1 <= 0.0) return;
        const double E1pow = std::pow(E1, Ex - 1.0);
        const double Ik = E1pow * E1 / Kg1;
        const double dIkdVgk = Ex * E1pow / Kg1 * sigmoid;
        // No current floor/threshold here: both would make Ip jump near cutoff.
        double Ip = std::min(Ik, 0.140);
        double fk = 1.0, dF = 1.0;
        bool clamped = false;
        for (int iter = 0; iter < 30; ++iter) {
            const double raw = vPlateSupply - (Ip - I_q0) * Za;
            const bool floor = raw < 1.0;
            const double vpk = floor ? 1.0 : raw;
            const double denom_sq = vpk * vpk + V_knee_sq;
            const double denom = std::sqrt(denom_sq);
            fk = vpk / denom;
            const double F = Ip - Ik * fk;
            dF = 1.0 + (floor ? 0.0 : Ik * Za * V_knee_sq / (denom * denom_sq));
            const double step = F / dF;
            clamped = (Ip - step) < 0.0;
            Ip = clamped ? 0.0 : Ip - step;
            if (std::abs(step) < 1.0e-13) break;
        }
        ip = Ip;
        dIpdVgk = clamped ? 0.0 : fk / dF * dIkdVgk;
    }

    /**
     * @brief Same 6V6GT law as compute6V6CurrentAtGridExact, with the grid
     * term softplus(arg)^Ex from a cubic Hermite table (C1-continuous value
     * and slope; relative deviation from the exact law below 1e-7, see
     * ab763_tests). Used inside the AB763 PI Newton, where exp/log1p/pow per
     * evaluation dominated the cost.
     *
     * Ik = (vScreen/Kp)^Ex * softplus(arg)^Ex / Kg1 with arg = Kp (1/mu + vgk/vScreen);
     * the screen factor changes once per sample (ScreenTerm).
     */
    struct ScreenTerm {
        double scale = 0.0, invScreen = 0.0;
        static ScreenTerm make(double vScreen) noexcept {
            if (!(vScreen > 0.0)) return {};
            return {std::pow(vScreen / 45.0, 1.45), 1.0 / vScreen};
        }
    };
    class GridTermTable {
    public:
        static constexpr double kLo = -30.0, kHi = 40.0, kInvStep = 32.0;
        static constexpr int kN = static_cast<int>((kHi - kLo) * kInvStep) + 1;
        static const GridTermTable& instance() noexcept { static const GridTermTable t; return t; }
        static void exact(double arg, double& g, double& dg) noexcept {
            constexpr double Ex = 1.45;
            const double ea = std::exp(-std::abs(arg));
            const double sp = std::max(arg, 0.0) + std::log1p(ea);
            const double sig = arg >= 0.0 ? 1.0 / (1.0 + ea) : ea / (1.0 + ea);
            const double spe = std::pow(sp, Ex - 1.0);
            g = spe * sp;
            dg = Ex * spe * sig;
        }
        void eval(double arg, double& g, double& dg) const noexcept {
            if (arg >= kHi) { exact(arg, g, dg); return; }
            const double u = (arg - kLo) * kInvStep;
            int i = static_cast<int>(u);
            if (i < 0) i = 0; else if (i > kN - 2) i = kN - 2;
            const double t = u - i, h = 1.0 / kInvStep;
            const double y0 = v_[i], y1 = v_[i + 1], m0 = d_[i] * h, m1 = d_[i + 1] * h;
            const double t2 = t * t, t3 = t2 * t;
            g = (2 * t3 - 3 * t2 + 1) * y0 + (t3 - 2 * t2 + t) * m0 + (-2 * t3 + 3 * t2) * y1 + (t3 - t2) * m1;
            dg = ((6 * t2 - 6 * t) * y0 + (3 * t2 - 4 * t + 1) * m0 + (-6 * t2 + 6 * t) * y1 + (3 * t2 - 2 * t) * m1) * kInvStep;
        }
    private:
        GridTermTable() noexcept {
            for (int i = 0; i < kN; ++i) exact(kLo + i / kInvStep, v_[i], d_[i]);
        }
        double v_[kN]{}, d_[kN]{};
    };
    static inline void compute6V6CurrentAtGridTabulated(double vgk, const ScreenTerm& screen, double vPlateSupply,
                                                        double& ip, double& dIpdVgk, double guess = -1.0) noexcept {
        constexpr double mu = 10.0, Kp = 45.0, Kg1 = 1150.0;
        constexpr double V_knee_sq = 45.0 * 45.0, Za = 1650.0, I_q0 = 0.024;
        ip = 0.0; dIpdVgk = 0.0;
        const double arg = Kp * (1.0 / mu + vgk * screen.invScreen);
        if (arg < GridTermTable::kLo || screen.scale <= 0.0) return;   // as the exact law: below 1e-13 A
        double g, dg;
        GridTermTable::instance().eval(arg, g, dg);
        if (g <= 0.0) return;
        const double Ik = screen.scale * g / Kg1;
        const double dIkdVgk = screen.scale * dg * Kp * screen.invScreen / Kg1;
        // Load-line Newton converges to 1e-13 A from any start; a start near the
        // root (last evaluation) only saves iterations.
        double Ip = (guess > 0.0 && guess < Ik) ? guess : std::min(Ik, 0.140);
        double fk = 1.0, dF = 1.0;
        bool clamped = false;
        for (int iter = 0; iter < 30; ++iter) {
            const double raw = vPlateSupply - (Ip - I_q0) * Za;
            const bool floor = raw < 1.0;
            const double vpk = floor ? 1.0 : raw;
            const double denom_sq = vpk * vpk + V_knee_sq;
            const double denom = std::sqrt(denom_sq);
            fk = vpk / denom;
            const double F = Ip - Ik * fk;
            dF = 1.0 + (floor ? 0.0 : Ik * Za * V_knee_sq / (denom * denom_sq));
            const double step = F / dF;
            clamped = (Ip - step) < 0.0;
            Ip = clamped ? 0.0 : Ip - step;
            // Quadratic convergence: after a step below 1e-9 A the remaining
            // error is of order 1e-17 A, so stop without a confirming iteration.
            if (std::abs(step) < 1.0e-9) break;
        }
        ip = Ip;
        dIpdVgk = clamped ? 0.0 : fk / dF * dIkdVgk;
    }

private:
    double sampleRate_ = 48000.0;
    float master_ = 1.0f;
    float prevSecOut_ = 0.0f;

    PhaseInverterLTP phaseInverter_{16.0f, 0.065f, 38.0f};
    PowerSupplySag sag_{410.0f, 0.08f, 0.012f, 0.095f};
    OutputTransformer transformer_{6600.0f, 8.0f, 320.0f};
    NFBNetwork nfb_{0.05421f, 0.25f};
};

} // namespace dsp::circuits::poweramps
