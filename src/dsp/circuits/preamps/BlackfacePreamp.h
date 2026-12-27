#pragma once

#include "dsp/wdf/Triode12AX7.h"
#include "dsp/wdf/TriodeKorenSmooth.h"
#include "dsp/circuits/ToneStack.h"
#include "dsp/circuits/preamps/AB763CoupledSystem.h"
#include "dsp/circuits/preamps/AB763Tremolo.h"
#include "dsp/circuits/reverb/SpringTank4AB3C1B.h"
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
 * 12AX7 Koren law via the C1 TriodeKorenSmooth (issue #48) and the quadratic 1k grid-conduction
 * law, as in the coupled AB763 preamp network.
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
    wdf::TriodeKorenSmooth tube_{};

    void solve(double vin, int limit) noexcept {
        const double gg = 1.0 / rg_, gk = 1.0 / rk_, ga = 1.0 / ra_;
        const double hk = gc_ * capV_ + capI_;
        for (int it = 0; it < limit; ++it) {
            const double vg = x_[0], vk = x_[1], vp = x_[2];
            double ia, gm, gp;
            tube_.eval(vg - vk, std::max(vp - vk, 0.0), ia, gm, gp);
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
 * @brief Fender AB763 Deluxe Reverb preamp, both channels, up to the phase-inverter grid.
 *
 * Component-faithful path (issues #13, #30-#32; map: docs/ab763-component-map.md):
 *  - Inputs: Input 1 = two 68k in parallel (34k) and 1M; Input 2 = 68k/68k divider (V/2, 136k).
 *    Channel select follows the plugin's input-jack choice: Vibrato, Normal or both (Y cable).
 *  - V1a (Normal) and V2a (Vibrato): Ra = 100k, Rk = 1.5k || 25uF, plate supply node D.
 *  - AB763 tone stack per channel: 100k slope, 250pF treble, 0.1uF bass, 0.047uF / 6.8k mid,
 *    Treble and Bass 250k-A. Volume 1M-A per channel; 47pF bright cap only on the Vibrato
 *    volume (the Normal channel of the Deluxe Reverb has none).
 *  - AB763CoupledSystem: V1b/V2b sharing 820R || 25uF, 0.02uF into the 3.3M || 10pF dry branch
 *    and the 500pF reverb send to the 12AT7 driver V3 + TR4, V4a/V4b sharing 820R || 25uF,
 *    100k REVERB pot + 470k wet branch, V4b 220k grid leak, 0.1uF out, 50k INTENSITY at node X,
 *    channel mixing 220k/220k, Normal 0.047uF, 0.001uF into the PI grid. Exact 9x9 solve.
 *  - Reverb: TR4 drives the Accutronics 4AB3C1B input coil; the tank output coil drives V4a.
 *  - Tremolo: V5 oscillator/driver with neon + LDR shunting node X through the INTENSITY pot.
 *
 * Zero-heap in audio path after prepare(), noexcept.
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
        v1aStage_.prepare(sampleRate_);
        toneStack_.prepare(sampleRate_);
        toneStackNormal_.prepare(sampleRate_);
        updateVolumeFilter();
        updateNormalVolume();
        coupled_.prepare(sampleRate_);
        coupled_.setReverbPot(reverb_);
        tremolo_.prepare(sampleRate_);
        tankDecimation_ = sampleRate_ >= 176400.0 ? 4 : sampleRate_ >= 88200.0 ? 2 : 1;
        tank_.prepare(sampleRate_ / tankDecimation_);
        {   // Anti-alias low-pass on the tank drive before decimation (2nd-order Butterworth, 6 kHz).
            const double w = std::tan(3.141592653589793 * 6000.0 / sampleRate_);
            const double n = 1.0 / (1.0 + 1.4142135623730951 * w + w * w);
            aa_b0_ = w * w * n; aa_a1_ = 2.0 * (w * w - 1.0) * n; aa_a2_ = (1.0 - 1.4142135623730951 * w + w * w) * n;
        }
        reset();
    }

    void reset() noexcept {
        v2aStage_.reset(nominalSupply_);
        v1aStage_.reset(nominalSupply_);
        toneStack_.reset();
        toneStackNormal_.reset();
        vol_s1_ = 0.0f;
        coupled_.setDriverSupplyVoltage(nominalSupplyB_);
        coupled_.setNominalSupplyVoltage(nominalSupply_);
        tremolo_.setSupplyVoltage(nominalSupplyB_);
        tremolo_.reset();
        xG_ = xTarget_ = tremolo_.getNodeXConductance(); xStep_ = 0.0;
        coupled_.setNodeXConductance(xG_);
        tank_.reset();
        aa_s1_ = aa_s2_ = ai_s1_ = ai_s2_ = 0.0; tankAccum_ = 0.0; tankCount_ = 0;
        tankPrev_ = tankCurr_ = 0.0f;
    }

    void clearSprings() noexcept {
        tank_.reset();
        ai_s1_ = ai_s2_ = 0.0;
        tankPrev_ = tankCurr_ = 0.0f; tankOut_ = 0.0f;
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
        v1aStage_.setSupply(vd);
        coupled_.setSupplyVoltage(vd);
    }
    /** Node B (reverb driver V3 through TR4, tremolo V5) for the next sample. */
    inline void setSupplyVoltageB(double vb) noexcept {
        coupled_.setDriverSupplyVoltage(vb);
        tremolo_.setSupplyVoltage(vb);
    }
    /** Quiescent node B used by reset() (chart: 415 V). */
    void setNominalSupplyVoltageB(double vb) noexcept { nominalSupplyB_ = vb; }

    /**
     * @brief Let a phase-inverter model close the PI input-grid node (see
     * AB763CoupledSystem::setDeferredOutputCommit). Off for modular routing.
     */
    void setPICoupled(bool coupled) noexcept { coupled_.setDeferredOutputCommit(coupled); }
    void setBiasTapVoltage(double v) noexcept { tremolo_.setBiasTapVoltage(v); }
    [[nodiscard]] double getPIGridSourceVoltage() const noexcept { return coupled_.getVzOpen(); }
    [[nodiscard]] double getPIGridSourceResistance() const noexcept { return coupled_.getZDrivingPointResistance(); }
    void commitPIGridCurrent(double injection) noexcept { coupled_.commitOutputNetwork(injection); }

    /**
     * @brief Current drawn from node D: V1a, V2a, V1b, V2b, V4a, V4b.
     */
    [[nodiscard]] double getSupplyCurrent() const noexcept {
        return v2aStage_.getAnodeCurrent() + coupled_.getSupplyCurrent() + v1aStage_.getAnodeCurrent();
    }
    /**
     * @brief Current drawn from node B: reverb driver V3 through TR4 and tremolo V5.
     */
    [[nodiscard]] double getDriverSupplyCurrent() const noexcept {
        return coupled_.getDefaultDriverSupplyCurrent() + tremolo_.getSupplyCurrent();
    }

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

    // Normal channel (issue #30)
    inline void setNormalVolume(float volume) noexcept { normalVolume_ = std::clamp(volume, 0.0f, 1.0f); updateNormalVolume(); }
    inline void setNormalTreble(float treble) noexcept { toneStackNormal_.setTreble(treble); }
    inline void setNormalBass(float bass) noexcept { toneStackNormal_.setBass(bass); }
    [[nodiscard]] float getNormalVolume() const noexcept { return normalVolume_; }
    /** 0 Vibrato In 1, 1 Normal In 1, 2 both In 1 (Y cable), 3 Vibrato In 2, 4 Normal In 2. */
    void setInputChannel(int channel) noexcept { inputChannel_ = std::clamp(channel, 0, 4); }
    [[nodiscard]] int getInputChannel() const noexcept { return inputChannel_; }

    // Reverb (issue #32): 100k REVERB pot of the coupled network.
    void setReverb(float level) noexcept {
        reverb_ = std::clamp(level, 0.0f, 1.0f);
        coupled_.setReverbPot(reverb_);
    }
    [[nodiscard]] float getReverb() const noexcept { return reverb_; }
    /** REVERB pedal (open = on). Closed, it grounds the V4a grid (tank output). */
    void setReverbFootswitch(bool reverbOn) noexcept { reverbPedalOn_ = reverbOn; }
    [[nodiscard]] bool getReverbFootswitch() const noexcept { return reverbPedalOn_; }

    // Tremolo (issue #31)
    void setTremolo(float speed, float intensity, bool footswitchClosed) noexcept {
        tremolo_.setSpeed(speed);
        tremolo_.setIntensity(intensity);
        tremolo_.setFootswitch(footswitchClosed);
        xTarget_ = tremolo_.getNodeXConductance();   // reached by the per-sample ramp
        xStep_ = (xTarget_ - xG_) / tremolo_.getDecimation();
    }
    [[nodiscard]] const AB763Tremolo& getTremolo() const noexcept { return tremolo_; }
    [[nodiscard]] const reverb::SpringTank4AB3C1B& getTank() const noexcept { return tank_; }
    [[nodiscard]] double getTankOutputVoltage() const noexcept { return tankOut_; }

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
        // 0. Input jacks: Input 2 is the 68k/68k divider; the Y cable feeds both channels.
        const float vJack = inputChannel_ >= 3 ? 0.5f * vIn : vIn;
        const bool vib = inputChannel_ == 0 || inputChannel_ == 2 || inputChannel_ == 3;
        const bool norm = inputChannel_ == 1 || inputChannel_ == 2 || inputChannel_ == 4;

        // 1. Vibrato: V2a, tone stack on its plate, volume with 47pF bright cap -> V2b grid
        const float v2aAcOut = static_cast<float>(v2aStage_.process(vib ? vJack : 0.0f));
        const float vTone = toneStack_.processSample(v2aAcOut);
        const float vVol = vol_b0_ * vTone + vol_s1_;
        vol_s1_ = vol_b1_ * vTone - vol_a1_ * vVol;

        // 2. Normal: V1a, tone stack, volume (no bright cap) -> V1b grid
        const float v1aAcOut = static_cast<float>(v1aStage_.process(norm ? vJack : 0.0f));
        const float vNorm = normalGain_ * toneStackNormal_.processSample(v1aAcOut);

        // 3. Tremolo: LDR at the INTENSITY wiper shunts node X
        // (stepped at the tremolo sub-rate, ramped linearly per sample: no zero-order-hold steps)
        if (tremolo_.tick()) {
            xTarget_ = tremolo_.getNodeXConductance();
            xStep_ = (xTarget_ - xG_) / tremolo_.getDecimation();
        }
        if (xG_ != xTarget_) {
            xG_ += xStep_;
            if ((xStep_ > 0.0 && xG_ > xTarget_) || (xStep_ < 0.0 && xG_ < xTarget_)) xG_ = xTarget_;
            coupled_.setNodeXConductance(xG_);
        }

        // 4. Tank output coil -> V4a grid (interpolated from the tank rate)
        float vTank = tankCurr_;
        if (tankDecimation_ > 1) {
            // Linear interpolation, then the 6 kHz low-pass to smooth its kinks (images).
            const float frac = static_cast<float>(tankCount_) / static_cast<float>(tankDecimation_);
            const double lin = tankPrev_ + frac * (tankCurr_ - tankPrev_);
            const double y = aa_b0_ * lin + ai_s1_;
            ai_s1_ = 2.0 * aa_b0_ * lin - aa_a1_ * y + ai_s2_;
            ai_s2_ = aa_b0_ * lin - aa_a2_ * y;
            vTank = static_cast<float>(y);
        }
        if (!reverbPedalOn_) vTank = 0.0f;   // pedal closed: V4a grid grounded, tank keeps ringing
        tankOut_ = vTank;

        // 5. Coupled V1b/V2b/V4a/V4b core, V3 driver + TR4, mixer and PI input network
        const auto out = coupled_.processSample(vNorm, vVol, vTank);

        // 6. TR4 secondary current into the tank input coil
        const double i = coupled_.getTankDriveCurrent();
        const double aa = aa_b0_ * i + aa_s1_;
        aa_s1_ = 2.0 * aa_b0_ * i - aa_a1_ * aa + aa_s2_;
        aa_s2_ = aa_b0_ * i - aa_a2_ * aa;
        tankAccum_ += aa;
        if (++tankCount_ >= tankDecimation_) {
            tankCount_ = 0;
            tankPrev_ = tankCurr_;
            tankCurr_ = tank_.process(static_cast<float>(tankAccum_ / tankDecimation_));
            tankAccum_ = 0.0;
        }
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

    void updateNormalVolume() noexcept { normalGain_ = normalVolume_ * normalVolume_; }

    double sampleRate_ = 48000.0;
    double nominalSupply_ = kChartSupplyD;
    double nominalSupplyB_ = 415.0;
    float normalVolume_ = 0.0f, normalGain_ = 0.0f, reverb_ = 0.0f;
    int inputChannel_ = 0;
    bool reverbPedalOn_ = true;
    AB763TriodeStage v1aStage_{100000.0, 1500.0, 25.0e-6, 34000.0};
    ToneStack toneStackNormal_{ToneStackType::Blackface};
    AB763Tremolo tremolo_;
    reverb::SpringTank4AB3C1B tank_;
    int tankDecimation_ = 1, tankCount_ = 0;
    double tankAccum_ = 0.0, aa_b0_ = 1.0, aa_a1_ = 0.0, aa_a2_ = 0.0, aa_s1_ = 0.0, aa_s2_ = 0.0, ai_s1_ = 0.0, ai_s2_ = 0.0;
    double xG_ = 2.0e-5, xTarget_ = 2.0e-5, xStep_ = 0.0;
    float tankPrev_ = 0.0f, tankCurr_ = 0.0f, tankOut_ = 0.0f;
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
