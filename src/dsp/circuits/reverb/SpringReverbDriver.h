#pragma once

#include "dsp/wdf/Triode12AX7.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace dsp::circuits::reverb {

/**
 * @brief Fender AB763 12AT7 (ECC81) Reverb Driver Stage & TR4 (125A20B) Linear Transformer Port.
 * 
 * Physical circuit topology:
 *  - Both triode sections of 12AT7 wired in parallel:
 *      Authentic AB763: Shared cathode Rk = 2.2k, Ck = 25uF (modeled in parallel via make12AT7ParallelParams()),
 *      Vb = 410V (Node B on AB763 schematic), Rdc = 1500 Ohm (primary DC copper resistance).
 *  - TR4 Transformer Port (Fender 125A20B / 022921, turns ratio N = 53.385:1):
 *      - Connected directly to 12AT7 plate (no coupling cap).
 *      - Reflected 8-Ohm secondary nominal load: Rref = N^2 * 8 = 22799.9 Ohm (~22.8k).
 *      - Linear magnetizing inductance companion: gm = dt / (2*Lm), Lm = 25.0 H.
 *      - Dynamic AC load: Rac = 1 / (1/Rref + gm) (~22.6k - 22.7k depending on fs).
 *      - Dynamic plate Thevenin resistance: Rth = Rdc + Rac (~24.1k - 24.2k, distinct from nominal 22.8k Rref).
 *      - Thevenin voltage: Vth[n] = Vb + Rac * Ihist_m[n].
 *  - Model Boundaries & Replacement Parameters:
 *      - Rdc = 1.5k and Lm = 25H are engineering replacement parameters (no verified historical Schumacher lab measurement).
 *      - Secondary load is modeled as an idealized nominal 8 Ohm resistive replacement (transducer reactive impedance Z(f) left as open boundary).
 *      - Non-linear B-H magnetic core saturation is currently omitted (linear conservative port).
 *      - 6.5 kHz 2nd-order Butterworth lowpass is an unverified heuristic model filter (one-way, no electrical feedback to primary).
 *  - Generic fallback path: Preserves legacy driver stage (Rk = 1.1k, Ck = 44uF) for non-Blackface software reverb.
 * 
 * Hard real-time safe, zero heap allocations, noexcept, inline.
 */
class SpringReverbDriver {
public:
    SpringReverbDriver() noexcept {
        updateTransformerFilter();
        updateDwellFilter();
    }

    void prepare(double sampleRate) noexcept {
        sampleRate_ = std::max(sampleRate, 1000.0);
        const double dt = 1.0 / sampleRate_;

        // TR4 Transformer parameters (Fender 125A20B / 022921):
        constexpr double Lm = 25.0;            // 25 H magnetizing inductance (air-gapped core)
        R_dc_ = 1500.0;                        // Primary DC copper resistance
        R_ref_ = 53.385 * 53.385 * 8.0;        // Reflected 8-Ohm secondary load: ~22799.9058 Ohm
        gm_ = dt / (2.0 * Lm);
        G_ac_ = (1.0 / R_ref_) + gm_;
        R_ac_ = 1.0 / G_ac_;
        R_th_ = R_dc_ + R_ac_;
        Vb_ = 410.0;

        driverStage_.prepare(sampleRate_);
        genericDriverStage_.prepare(sampleRate_);
        updateTransformerFilter();
        updateDwellFilter();
        reset();
    }

    void reset() noexcept {
        driverStage_.reset();
        genericDriverStage_.reset();

        const float ia0 = driverStage_.getDCAnodeCurrent();
        im_ = ia0;
        Ihist_m_ = ia0;

        lp_s1_ = 0.0;
        lp_s2_ = 0.0;
        tr4_lp_s1_ = 0.0;
        tr4_lp_s2_ = 0.0;
        hp_s1_ = 0.0f;
        coreFlux_ = 0.0f;

        updateTheveninSource();
    }

    inline void updateTheveninSource() noexcept {
        driverStage_.setDynamicPlateLoad(static_cast<float>(Vb_ + R_ac_ * Ihist_m_), static_cast<float>(R_th_));
    }

    /**
     * @brief Commits converged operating point for direct-coupled TR4 transformer and advances magnetizing state.
     * @return Stepped-down secondary drive voltage (Volts) feeding the 8-Ohm reverb tank transducer.
     */
    [[nodiscard]] inline float commitHistoricalTransformerStep() noexcept {
        const float vp = driverStage_.getPlateVoltage();
        const float ia = driverStage_.getAnodeCurrent();

        // Primary induced winding voltage vL = (Vb - Rdc * Ia) - Vp
        const double vL = (Vb_ - R_dc_ * ia) - vp;

        // Magnetizing companion trapezoidal update
        im_ = gm_ * vL + Ihist_m_;
        Ihist_m_ = im_ + gm_ * vL;

        // Advance Thévenin equivalent plate source for next time step
        updateTheveninSource();

        // Stepped-down secondary voltage (N = 53.385)
        constexpr double invN = 1.0 / 53.385;
        const double vSecRaw = vL * invN;

        // Butterworth 6.5 kHz roll-off
        const double y = lp_b0_ * vSecRaw + tr4_lp_s1_;
        tr4_lp_s1_ = lp_b1_ * vSecRaw - lp_a1_ * y + tr4_lp_s2_;
        tr4_lp_s2_ = lp_b2_ * vSecRaw - lp_a2_ * y;

        return static_cast<float>(y);
    }

    /**
     * @brief Set Reverb Dwell drive [0.0 .. 1.0] (Nominal sweet-spot: 0.50).
     */
    inline void setDwell(float dwell) noexcept {
        dwell_ = std::clamp(dwell, 0.0f, 1.0f);
    }

    [[nodiscard]] inline float getDwell() const noexcept { return dwell_; }
    [[nodiscard]] inline const wdf::TriodeStage& getDriverStage() const noexcept { return driverStage_; }
    [[nodiscard]] inline const wdf::TriodeStage& getGenericDriverStage() const noexcept { return genericDriverStage_; }

    /**
     * @brief Process a single input voltage sample from preamp.
     * @param vIn Input voltage in Volts (typically 5V - 25V peak from preamp).
     * @return Secondary coil drive voltage in Volts (scaled to 8-Ohm tank input).
     */
    [[nodiscard]] inline float processSample(float vIn) noexcept {
        // 1. Dwell 500pF / 1M Input Highpass (fc ~ 318 Hz) + Dwell Potentiometer Attenuation:
        // Fixed 500pF into 1M pot track, wiper scales grid drive proportionally without altering cutoff
        const float vHp = hp_b0_ * vIn + hp_s1_;
        hp_s1_ = hp_b1_ * vIn - hp_a1_ * vHp;
        const float gridDrive = vHp * (dwell_ * 0.15f);

        // 2. Generic 12AT7 Software-Hall Driver Stage (Non-linear WDF Triode Stage, Rk=1.1k, Ck=44uF)
        const float vPlateAc = genericDriverStage_.processSample(gridDrive);

        // 3. Fender 125A20B Step-down Transformer + Saturation + Lowpass
        return finishDriverSampleFromPlateVoltage(vPlateAc);
    }

    [[nodiscard]] inline float finishDriverSampleFromPlateVoltage(float vPlateAc) noexcept {
        // Fender 125A20B Step-down Transformer (turns ratio N ~ 53.39)
        constexpr float kTurnsRatio = 53.385f;
        const float vSecRaw = vPlateAc / kTurnsRatio;

        // Core saturation
        coreFlux_ = coreFlux_ * kFluxLeak_ + vSecRaw * (1.0f - kFluxLeak_);
        constexpr float kSatLevel = 1.25f;
        const float vCombined = vSecRaw - 0.35f * coreFlux_;
        const float vSaturated = std::tanh(vCombined / kSatLevel) * kSatLevel;

        // Butterworth 6.5 kHz lowpass
        const double x = static_cast<double>(vSaturated);
        const double y = lp_b0_ * x + lp_s1_;
        lp_s1_ = lp_b1_ * x - lp_a1_ * y + lp_s2_;
        lp_s2_ = lp_b2_ * x - lp_a2_ * y;

        return static_cast<float>(y);
    }

    /**
     * @brief Process driver from coupled AB763 Send port (voltage across 1M post-500pF cap).
     * @param vSend Send port voltage in Volts (already incorporates authentic 500pF/1M network).
     * @return Secondary coil drive voltage in Volts.
     */
    [[nodiscard]] inline float processDriverSample(float vSend) noexcept {
        // Authentic AB763: Direct grid coupling with Rg = 0.0 and direct-coupled TR4 transformer
        const auto op = driverStage_.solveOperatingPointForGridVoltage(vSend, 0.0f);
        driverStage_.commitOperatingPoint(op, vSend, 0.0f);
        return commitHistoricalTransformerStep();
    }

    [[nodiscard]] inline wdf::TriodeStage& getDriverStageMutable() noexcept { return driverStage_; }

    // Read-only TR4 diagnostic accessors
    [[nodiscard]] inline double getVb() const noexcept { return Vb_; }
    [[nodiscard]] inline double getRdc() const noexcept { return R_dc_; }
    [[nodiscard]] inline double getRref() const noexcept { return R_ref_; }
    [[nodiscard]] inline double getRth() const noexcept { return R_th_; }
    [[nodiscard]] inline double getRac() const noexcept { return R_ac_; }
    [[nodiscard]] inline double getGac() const noexcept { return G_ac_; }
    [[nodiscard]] inline double getGm() const noexcept { return gm_; }
    [[nodiscard]] inline double getIm() const noexcept { return im_; }
    [[nodiscard]] inline double getIhistM() const noexcept { return Ihist_m_; }

private:
    void updateDwellFilter() noexcept {
        // Physical Fender AB763 input network:
        // Fixed 500pF coupling capacitor into 1M Dwell potentiometer track (fc ~ 318.3 Hz).
        // The Dwell pot wiper acts as a linear voltage divider without shifting cutoff frequency.
        constexpr double R = 1000000.0;
        constexpr double C = 500.0e-12;
        constexpr double tau = R * C;
        const double K = 2.0 * sampleRate_;
        const double a0 = 1.0 + K * tau;
        const double invA0 = (std::abs(a0) > 1.0e-12) ? (1.0 / a0) : 1.0;

        hp_b0_ = static_cast<float>((K * tau) * invA0);
        hp_b1_ = static_cast<float>((-K * tau) * invA0);
        hp_a1_ = static_cast<float>((1.0 - K * tau) * invA0);
    }

    void updateTransformerFilter() noexcept {
        constexpr double fc = 6500.0;
        const double w0 = 2.0 * std::numbers::pi * fc / sampleRate_;
        const double cosw0 = std::cos(w0);
        const double sinw0 = std::sin(w0);
        constexpr double q = 0.7071067811865475; // Butterworth Q
        const double alpha = sinw0 / (2.0 * q);

        const double a0 = 1.0 + alpha;
        const double invA0 = 1.0 / a0;

        lp_b0_ = ((1.0 - cosw0) * 0.5) * invA0;
        lp_b1_ = (1.0 - cosw0) * invA0;
        lp_b2_ = ((1.0 - cosw0) * 0.5) * invA0;
        lp_a1_ = (-2.0 * cosw0) * invA0;
        lp_a2_ = (1.0 - alpha) * invA0;

        // Sampling-rate invariant leaky integrator factor for ~150 Hz magnetizing cutoff
        kFluxLeak_ = static_cast<float>(std::exp(-2.0 * std::numbers::pi * 150.0 / sampleRate_));
    }

    double sampleRate_ = 48000.0;
    float dwell_ = 0.50f;

    // Authentic AB763 12AT7 Twin-Triode Stage:
    // Ra (dynamic AC load) = 22.8k, Rk = 2200 Ohm, Ck = 25uF, Rg = 1M (coupled path overrides with customRg = 0),
    // Vb = 410V, Cout = 100nF, RL = 22.8k,
    // Rdc (transformer primary DC copper resistance) = 1500 Ohm (Vp0 ~ 405.5V, Vk0 ~ 6.61V, Ia0 ~ 3.00mA).
    wdf::TriodeStage driverStage_{22800.0f, 2200.0f, 25.0e-6f, 1000000.0f, 410.0f, 100.0e-9f, 22800.0f,
                                  wdf::make12AT7ParallelParams(), 1500.0f};

    // Generic software-hall driver stage (unaffected by historical AB763 component correction):
    wdf::TriodeStage genericDriverStage_{22800.0f, 1100.0f, 44.0e-6f, 1000000.0f, 410.0f, 100.0e-9f, 22800.0f,
                                         wdf::make12AT7ParallelParams(), 1500.0f};

    float coreFlux_ = 0.0f;
    float kFluxLeak_ = 0.9806f;

    // Dwell 500pF / 1M input highpass filter state & coefficients
    float hp_b0_ = 1.0f, hp_b1_ = -1.0f, hp_a1_ = 0.0f, hp_s1_ = 0.0f;

    // 2nd-order lowpass filter state & coefficients
    double lp_b0_ = 1.0, lp_b1_ = 0.0, lp_b2_ = 0.0;
    double lp_a1_ = 0.0, lp_a2_ = 0.0;
    double lp_s1_ = 0.0, lp_s2_ = 0.0;

    // TR4 Physical Transformer Parameters & State
    double Vb_ = 410.0;
    double R_dc_ = 1500.0;
    double R_ref_ = 53.385 * 53.385 * 8.0;
    double R_th_ = 24200.0;
    double R_ac_ = 22700.0;
    double G_ac_ = 0.0;
    double gm_ = 0.0;

    double im_ = 0.003002448;
    double Ihist_m_ = 0.003002448;

    double tr4_lp_s1_ = 0.0, tr4_lp_s2_ = 0.0;
};

} // namespace dsp::circuits::reverb
