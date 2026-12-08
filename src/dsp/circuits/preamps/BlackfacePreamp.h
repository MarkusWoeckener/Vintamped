#pragma once

#include "dsp/wdf/Triode12AX7.h"
#include "dsp/circuits/ToneStack.h"
#include "dsp/circuits/preamps/AB763CoupledSystem.h"
#include <algorithm>
#include <cmath>
#include <array>
#include <iostream>

namespace dsp::circuits::preamps {

/**
 * @brief Frequency-dependent shelving filter modeling the AB763 dry mixer branch
 * (3.3M resistor in parallel with 10pF capacitor loaded by 220k grid leak to ground).
 */
class DryMixShelvingFilter {
public:
    void prepare(double sampleRate) noexcept {
        constexpr double Rdry = 3.3e6, Cdry = 10.0e-12, Rleak = 220.0e3;
        const double K = 2.0 * sampleRate;
        const double num_s1 = Rdry * Cdry, num_s0 = 1.0;
        const double den_s1 = Rdry * Cdry * (Rleak / (Rleak + Rdry)), den_s0 = 1.0;
        const double dcGain = Rleak / (Rleak + Rdry);
        const double a0 = den_s0 + K * den_s1;
        b0_ = static_cast<float>(dcGain * (num_s0 + K * num_s1) / a0);
        b1_ = static_cast<float>(dcGain * (num_s0 - K * num_s1) / a0);
        a1_ = static_cast<float>((den_s0 - K * den_s1) / a0);
        reset();
    }

    void reset() noexcept {
        s1_ = 0.0f;
    }

    [[nodiscard]] inline float processSample(float in) noexcept {
        const float out = b0_ * in + s1_;
        s1_ = b1_ * in - a1_ * out;
        return out;
    }

private:
    float b0_{1.0f}, b1_{0.0f}, a1_{0.0f}, s1_{0.0f};
};

/**
 * @brief Common-cathode 12AX7 stage with an Rk || Ck cathode, solved in double precision.
 *
 * Used for the AB763 V2a input stage, whose plate drives the tone stack directly. Grid,
 * cathode and plate are solved simultaneously (Newton, trapezoidal cathode capacitor), so the
 * stage has no float dead band or period-2 residue that the supply ripple could excite.
 * Same 12AX7 Koren LUT and quadratic 1k grid-conduction law as the other preamp stages.
 */
class AB763TriodeStage {
public:
    AB763TriodeStage(double ra, double rk, double ck, double rg) noexcept : ra_(ra), rk_(rk), ck_(ck), rg_(rg) {}

    void prepare(double rate) noexcept { gc_ = 2.0 * ck_ * std::max(rate, 1000.0); }

    // Solves the quiescent point at supply vb and charges the cathode capacitor.
    void reset(double vb) noexcept {
        vb_ = vb;
        const double gc = gc_;
        gc_ = 0.0; capV_ = 0.0; capI_ = 0.0;
        x_ = {0.0, 1.0, 0.6 * vb};
        solve(0.0, 100);
        gc_ = gc;
        capV_ = x_[1]; capI_ = 0.0;
        vp0_ = x_[2];
        ia0_ = (vb_ - vp0_) / ra_;
    }

    inline void setSupply(double vb) noexcept { vb_ = vb; }

    // Returns the plate AC voltage (plate minus quiescent plate).
    inline double process(double vin) noexcept {
        solve(vin, 12);
        const double i = gc_ * (x_[1] - capV_) - capI_;
        capV_ = x_[1]; capI_ = i;
        return x_[2] - vp0_;
    }

    [[nodiscard]] double getAnodeCurrent() const noexcept { return (vb_ - x_[2]) / ra_; }
    [[nodiscard]] double getDCAnodeCurrent() const noexcept { return ia0_; }
    [[nodiscard]] double getDCPlateVoltage() const noexcept { return vp0_; }
    [[nodiscard]] double getPlateVoltage() const noexcept { return x_[2]; }
    [[nodiscard]] double getCathodeVoltage() const noexcept { return x_[1]; }
    [[nodiscard]] double getSupply() const noexcept { return vb_; }

private:
    double ra_, rk_, ck_, rg_;
    double gc_ = 0.0, capV_ = 0.0, capI_ = 0.0, vb_ = 280.0, vp0_ = 180.0, ia0_ = 0.0;
    std::array<double, 3> x_{0.0, 1.0, 180.0};   // grid, cathode, plate
    wdf::Triode2DLUT lut_{};

    void solve(double vin, int limit) noexcept {
        const double gg = 1.0 / rg_, gk = 1.0 / rk_, ga = 1.0 / ra_;
        const double hk = gc_ * capV_ + capI_;
        for (int it = 0; it < limit; ++it) {
            const double vg = x_[0], vk = x_[1], vp = x_[2];
            double ia, gm, gp;
            lut_.lookupIaAndDerivativesDouble(vg - vk, std::max(vp - vk, 0.0), ia, gm, gp);
            const double v = vg - vk;
            const double ig = v > 0.0 ? v * v / 1000.0 : 0.0, s = v > 0.0 ? 2.0 * v / 1000.0 : 0.0;
            const double f0 = gg * (vg - vin) + ig;
            const double f1 = (gk + gc_) * vk - hk - ia - ig;
            const double f2 = ga * (vp - vb_) + ia;
            // Jacobian
            const double j00 = gg + s, j01 = -s;
            const double j10 = -(gm + s), j11 = gk + gc_ + gm + gp + s, j12 = -gp;
            const double j20 = gm, j21 = -(gm + gp), j22 = ga + gp;
            // Cramer's rule (3x3, well conditioned)
            const double det = j00 * (j11 * j22 - j12 * j21) - j01 * (j10 * j22 - j12 * j20);
            if (!(std::abs(det) > 0.0) || !std::isfinite(det)) break;
            const double b0 = -f0, b1 = -f1, b2 = -f2;
            const double d0 = (b0 * (j11 * j22 - j12 * j21) - j01 * (b1 * j22 - j12 * b2)) / det;
            const double d1 = (j00 * (b1 * j22 - j12 * b2) - b0 * (j10 * j22 - j12 * j20)) / det;
            const double d2 = (j00 * (j11 * b2 - b1 * j21) - j01 * (j10 * b2 - b1 * j20) + b0 * (j10 * j21 - j11 * j20)) / det;
            x_[0] += std::clamp(d0, -5.0, 5.0);
            x_[1] += std::clamp(d1, -5.0, 5.0);
            x_[2] += std::clamp(d2, -50.0, 50.0);
            if (std::abs(d0) < 1e-10 && std::abs(d1) < 1e-10 && std::abs(d2) < 1e-8) break;
        }
    }
};

/**
 * @brief Fender AB763 Deluxe Reverb Vibrato-channel preamp up to the phase-inverter grid.
 *
 * Productive component-faithful path (issue #13, map: docs/ab763-component-map.md):
 *  - V2a input stage: Ra = 100k, Rk = 1.5k || Ck = 25uF, input 1 grid stoppers 2x68k parallel (34k),
 *    1M grid leak (in the RigManager input coupling), plate supply node D.
 *  - AB763 tone stack: 100k slope, 250pF treble, 0.1uF bass, 0.047uF mid, 6.8k mid resistor.
 *  - Vibrato volume pot 1M with 47pF bright capacitor.
 *  - AB763CoupledSystem: V2b and V1b sharing the 820R || 25uF cathode, 0.02uF into the
 *    3.3M || 10pF dry branch and the 500pF reverb send (12AT7 driver V3 loads it), V4a/V4b
 *    sharing 820R || 25uF, reverb pot + 470k wet branch, V4b 220k grid leak, 0.1uF out,
 *    channel mixing 220k/220k with the 50k tremolo intensity load and the Normal-channel
 *    0.047uF/220k branch, 0.001uF into the 1M PI grid. Exact simultaneous 9x9 solve.
 *
 * The original spring tank is not in the productive path: the reverb pot of the coupled
 * net stays at zero (wiper grounded, the 470k wet resistor loads the V4b grid) and the
 * tank recovery input is silent. The plugin's reverb remains the post-cabinet AKG BX20.
 * The Normal channel input (V1a) is not modelled as a signal path; its idle current is
 * counted as a supply load. Tremolo is not modelled.
 *
 * Zero-heap in audio path, noexcept.
 */
class BlackfacePreamp {
public:
    // Fender AB763 Deluxe Reverb voltage chart, node D (R. Robinette annotation).
    static constexpr double kChartSupplyD = 280.0;

    BlackfacePreamp() noexcept {
        updateVolumeFilter();
        setNominalSupplyVoltage(kChartSupplyD);
    }

    void prepare(double sampleRate) noexcept {
        sampleRate_ = std::max(sampleRate, 1000.0);
        v2aStage_.prepare(sampleRate_);
        toneStack_.prepare(sampleRate_);
        updateVolumeFilter();
        coupled_.prepare(sampleRate_);
        coupled_.setReverbPot(0.0f);
        reset();
    }

    void reset() noexcept {
        v2aStage_.reset(nominalSupply_);
        toneStack_.reset();
        vol_s1_ = 0.0f;
        coupled_.setNominalSupplyVoltage(nominalSupply_);
    }

    /**
     * @brief Quiescent node-D voltage; re-solves every DC operating point and resets state.
     */
    void setNominalSupplyVoltage(double vd) noexcept {
        nominalSupply_ = std::max(vd, 50.0);
        reset();
    }
    [[nodiscard]] double getNominalSupplyVoltage() const noexcept { return nominalSupply_; }

    /**
     * @brief Instantaneous node-D voltage for the next sample (power-supply sag and ripple).
     */
    inline void setSupplyVoltage(double vd) noexcept {
        v2aStage_.setSupply(vd);
        coupled_.setSupplyVoltage(vd);
    }

    /**
     * @brief Let a phase-inverter model close the PI input-grid node (see
     * AB763CoupledSystem::setDeferredOutputCommit). Off for modular routing.
     */
    void setPICoupled(bool coupled) noexcept { coupled_.setDeferredOutputCommit(coupled); }
    [[nodiscard]] double getPIGridSourceVoltage() const noexcept { return coupled_.getVzOpen(); }
    [[nodiscard]] double getPIGridSourceResistance() const noexcept { return coupled_.getZDrivingPointResistance(); }
    void commitPIGridCurrent(double injection) noexcept { coupled_.commitOutputNetwork(injection); }

    /**
     * @brief Current drawn from node D: V2a, V1b, V2b, V4a, V4b and the idle Normal-channel V1a.
     */
    [[nodiscard]] double getSupplyCurrent() const noexcept {
        return v2aStage_.getAnodeCurrent() + coupled_.getSupplyCurrent() + v2aStage_.getDCAnodeCurrent();
    }
    /**
     * @brief Reverb driver V3 current drawn from node B through the reverb transformer.
     */
    [[nodiscard]] double getDriverSupplyCurrent() const noexcept { return coupled_.getDefaultDriverSupplyCurrent(); }

    // --- Controls ---

    inline void setVolume(float volume) noexcept {
        volume_ = std::clamp(volume, 0.0f, 1.0f);
        updateVolumeFilter();
    }

    /**
     * @brief Switch 47pF Bright Capacitor on/off (authentic AB763 Deluxe Reverb Vibrato channel).
     */
    inline void setBrightSwitch(bool bright) noexcept {
        brightSwitch_ = bright;
        updateVolumeFilter();
    }

    inline void setTreble(float treble) noexcept { toneStack_.setTreble(treble); }
    inline void setBass(float bass) noexcept { toneStack_.setBass(bass); }
    inline void setMiddle(float middle) noexcept { toneStack_.setMiddle(middle); }

    [[nodiscard]] inline float getVolume() const noexcept { return volume_; }
    [[nodiscard]] inline bool getBrightSwitch() const noexcept { return brightSwitch_; }
    [[nodiscard]] inline float getTreble() const noexcept { return toneStack_.getTreble(); }
    [[nodiscard]] inline float getBass() const noexcept { return toneStack_.getBass(); }
    [[nodiscard]] inline float getMiddle() const noexcept { return toneStack_.getMiddle(); }

    [[nodiscard]] const AB763CoupledSystem& getCoupledSystem() const noexcept { return coupled_; }
    [[nodiscard]] const AB763TriodeStage& getInputStage() const noexcept { return v2aStage_; }

    /**
     * @brief Process a single input sample (Vin in Volts at the V2a grid network).
     * @return AC voltage at the phase-inverter input grid (node Z of the coupled net, Volts).
     */
    [[nodiscard]] inline float processSample(float vIn) noexcept {
        // 1. V2a input stage; the tone stack hangs directly on its plate
        const float v2aAcOut = static_cast<float>(v2aStage_.process(vIn));

        // 2. AB763 passive tone stack
        const float vTone = toneStack_.processSample(v2aAcOut);

        // 3. Volume pot with 47pF bright cap -> V2b grid
        const float vVol = vol_b0_ * vTone + vol_s1_;
        vol_s1_ = vol_b1_ * vTone - vol_a1_ * vVol;

        // 4. Coupled V1b/V2b/V4a/V4b core, mixer and PI input network
        const auto out = coupled_.processSample(0.0f, vVol, 0.0f);
        return out.vPI;
    }

private:
    void updateVolumeFilter() noexcept {
        const double w = static_cast<double>(std::clamp(volume_ * volume_, 0.0f, 1.0f));

        if (brightSwitch_ && w > 0.0001 && w < 0.999) {
            constexpr double Rp = 1000000.0;    // 1 MOhm Volume Pot
            constexpr double Cb = 47.0e-12;     // 47 pF fixed Bright Cap (AB763 Deluxe Reverb)

            const double tau_z = (1.0 - w) * Rp * Cb;
            const double tau_p = w * (1.0 - w) * Rp * Cb;

            const double K = 2.0 * sampleRate_;
            const double a0 = 1.0 + K * tau_p;
            const double invA0 = 1.0 / a0;

            vol_b0_ = static_cast<float>((w * (1.0 + K * tau_z)) * invA0);
            vol_b1_ = static_cast<float>((w * (1.0 - K * tau_z)) * invA0);
            vol_a1_ = static_cast<float>((1.0 - K * tau_p) * invA0);
        } else {
            vol_b0_ = static_cast<float>(w);
            vol_b1_ = 0.0f;
            vol_a1_ = 0.0f;
        }
    }

    double sampleRate_ = 48000.0;
    double nominalSupply_ = kChartSupplyD;
    float volume_ = 0.5f;
    bool brightSwitch_ = true;

    float vol_b0_ = 1.0f;
    float vol_b1_ = 0.0f;
    float vol_a1_ = 0.0f;
    float vol_s1_ = 0.0f;

    // V2a: Ra = 100k, Rk = 1.5k, Ck = 25uF, Rg = 34k (two 68k in parallel at Input 1), node D
    AB763TriodeStage v2aStage_{100000.0, 1500.0, 25.0e-6, 34000.0};

    // AB763 Tone Stack (100k slope, 250pF treble, 100nF bass, 47nF mid)
    ToneStack toneStack_{ToneStackType::Blackface};

    AB763CoupledSystem coupled_;
};

} // namespace dsp::circuits::preamps
