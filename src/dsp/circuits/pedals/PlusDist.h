#pragma once
#include "dsp/circuits/pedals/PedalPort.h"

#include "dsp/wdf/WDFNonlinear.h"
#include "dsp/circuits/pedals/OpAmpStage.h"
#include "dsp/circuits/pedals/PotTaper.h"
#include <algorithm>
#include <cmath>

namespace dsp::circuits::pedals {

/**
 * @brief Plus Dist: op-amp distortion after the MXR Distortion+ schematic
 * (ElectroSmash "MXR Distortion+ Analysis", https://electrosmash.com/mxr-distortion-plus-analysis).
 *
 * Signal path (voltages relative to the 4.5 V bias rail, which R6/R7 1M + C6 1u hold at AC ground):
 *
 *  1. Input: C1 1n from the jack to ground, C2 10n coupling, R2 1M to the bias rail,
 *     R1 10k in series into pin 3. With the plugin's ideal pickup source C1 carries no
 *     signal current and R1 none either (op-amp input), so pin 3 sees the C2/R2 high-pass.
 *  2. Gain stage (741, non-inverting): R4 1M from the output to pin 2; pin 2 to ground
 *     through R3 4.7k + DISTORTION (1M rheostat) + C3 47n. Gain 1 + R4 / (R3 + RV) up to
 *     213; C3 makes the stage unity gain at DC. The 741 is a dominant-pole macro-model
 *     (GBW 1 MHz, slew rate 0.5 V/us, A_ol 2e5, swing +-3.5 V on the 9 V battery).
 *  3. Clipper: C4 1u, R5 10k into the 1N270 germanium pair to ground, C5 1n across the
 *     diodes, OUTPUT pot 10k from this node to ground. One implicit node solve per sample
 *     (trapezoidal companions for C4/C5, diode pair by Newton).
 *  4. Output: the OUTPUT wiper drives the amp input directly (grid leak, grid stopper and
 *     input capacitance of the connected amp). That network is solved together with the clip
 *     node (C_in companion), so the amp's input capacitance also loads R5 and the diodes.
 *
 * Pot tapers: DISTORTION 1M linear, wired so that resistance falls clockwise; OUTPUT 10k
 * audio. 1N270: Is = 0.2 uA, n = 1.5 (0.33 V at 1 mA, inside ElectroSmash's 0.3-0.45 V).
 */
class PlusDist {
public:
    PlusDist() noexcept {
        clipper_.setDiodeConfiguration(1, 1);
        clipper_.setParameters(kGeIs, kGeN);
        prepare(48000.0);
    }

    void prepare(double sampleRate) noexcept {
        sampleRate_ = std::max(sampleRate, 1000.0);
        opAmp_.prepare(sampleRate_, OpAmpSpec{1.0e6, 0.5, 2.0e5, 3.5, -3.5});
        clipper_.prepare(sampleRate_);
        updateInput();
        updateGain();
        updateClipNode();
        reset();
    }

    void reset() noexcept {
        clipper_.reset();
        inS_ = 0.0;
        sC3_ = 0.0;
        sC4_ = 0.0;
        hC5_ = 0.0;
        jCin_ = 0.0;
        opAmp_.reset();
    }

    /// DISTORTION [0, 1].
    inline void setDistortion(float v) noexcept {
        const float c = std::clamp(v, 0.0f, 1.0f);
        if (c == distortion_) return;
        distortion_ = c;
        updateGain();
    }
    /// OUTPUT [0, 1].
    inline void setOutput(float v) noexcept {
        const float c = std::clamp(v, 0.0f, 1.0f);
        if (c == output_) return;
        output_ = c;
        updateClipNode();
    }

    inline void setLoadParameters(float rLeak, float rStopper = 0.0f, float cIn = 0.0f) noexcept {
        rLeak_ = std::max(static_cast<double>(rLeak), 1000.0);
        rStopper_ = std::max(static_cast<double>(rStopper), 0.0);
        cIn_ = std::max(static_cast<double>(cIn), 0.0);
        updateClipNode();
    }

    [[nodiscard]] float getDistortion() const noexcept { return distortion_; }
    [[nodiscard]] float getOutput() const noexcept { return output_; }

    /// Gain of the 741 stage at mid band (1 + R4 / (R3 + RV)).
    [[nodiscard]] double getMidbandGain() const noexcept { return 1.0 + kR4 / (kR3 + rv_); }

    /// Output impedance at the jack: the OUTPUT wiper (upper || lower track).
    /// OUTPUT pot fed by the clip node (taken as the source; the diodes hold it while clipping).
    [[nodiscard]] OutputPort getOutputPort() const noexcept { return {rUpper_, 0.0, rLower_}; }
    /// C1 1n at the jack, R2 1M behind C2.
    [[nodiscard]] static constexpr InputLoad getInputLoad() noexcept { return {1.0e6f, 1.0e-9f}; }
    [[nodiscard]] float getOutputImpedance() const noexcept {
        return static_cast<float>(rUpper_ * rLower_ / std::max(rUpper_ + rLower_, 1.0e-9));
    }

    [[nodiscard]] inline float processSample(float vIn) noexcept {
        // 1. C2/R2 high-pass at pin 3.
        const double x = static_cast<double>(vIn);
        const double vPlus = inB0_ * x + inS_;
        inS_ = -inB0_ * x - inA1_ * vPlus;

        // 2. 741 with R4 / (R3 + RV + C3) feedback; v- = alpha * vOut + gamma.
        const double gamma = sC3_ * gz_ / (gf_ + gz_);
        const double vOut = opAmp_.solve(vPlus, alpha_, gamma);
        const double vMinus = alpha_ * vOut + gamma;
        const double iz = (vMinus - sC3_) * gz_;
        sC3_ += 2.0 * rc3_ * iz;

        // 3. Clip node: C4 + R5 branch, C5, OUTPUT pot with the amp's input network, 1N270 pair.
        // The jack network (wiper W: lower track, grid leak, stopper into C_in) is linear; its
        // Thevenin source vW0 / resistance rW at W loads the clip node through the upper track.
        const double eCin = jCin_ * rCin_;                      // C_in companion voltage source
        const double vW0 = eCin * gStop_ * rW_;
        const double iSrc = (vOut - sC4_) * g45_ + hC5_ * gc5_ + vW0 * gDW_;
        const double vD = clipper_.solveNext(iSrc * rth_);
        const double i45 = (vOut - vD - sC4_) * g45_;
        sC4_ += 2.0 * rc4_ * i45;
        hC5_ = 2.0 * vD - hC5_;

        // 4. OUTPUT wiper into the amp's grid network.
        const double vJack = vW0 + rW_ * (vD - vW0) * gDW_;
        double vGrid = vJack;
        if (useGridPole_) {
            vGrid = eCin + rCin_ * (vJack - eCin) * gStop_;   // voltage across C_in
            jCin_ = 2.0 * vGrid / rCin_ - jCin_;
        }
        if (output_ <= 1.0e-6f) [[unlikely]] return 0.0f;
        return static_cast<float>(vGrid);
    }

private:
    static constexpr double kC2 = 10.0e-9, kR2 = 1.0e6;
    static constexpr double kR3 = 4700.0, kR4 = 1.0e6, kC3 = 47.0e-9, kRv = 1.0e6;
    static constexpr double kC4 = 1.0e-6, kR5 = 10000.0, kC5 = 1.0e-9, kRout = 10000.0;
    static constexpr float kGeIs = 2.0e-7f, kGeN = 1.5f;

    void updateInput() noexcept {
        const double K = 2.0 * sampleRate_ * kR2 * kC2;
        inB0_ = K / (K + 1.0);
        inA1_ = (1.0 - K) / (K + 1.0);
    }

    void updateGain() noexcept {
        rv_ = (1.0 - static_cast<double>(distortion_)) * kRv; // linear track, CW = less resistance
        rc3_ = 1.0 / (2.0 * sampleRate_ * kC3);
        gz_ = 1.0 / (kR3 + rv_ + rc3_);
        gf_ = 1.0 / kR4;
        alpha_ = gf_ / (gf_ + gz_);
    }

    void updateClipNode() noexcept {
        const double w = taper::audio(static_cast<double>(output_));
        rLower_ = std::max(w * kRout, 1.0e-3);
        rUpper_ = std::max((1.0 - w) * kRout, 1.0e-3);
        useGridPole_ = cIn_ >= 1.0e-13;
        rCin_ = useGridPole_ ? 1.0 / (2.0 * sampleRate_ * cIn_) : 0.0;
        gStop_ = useGridPole_ ? 1.0 / (rStopper_ + rCin_) : 0.0;
        rW_ = 1.0 / (1.0 / rLower_ + 1.0 / rLeak_ + gStop_);
        gDW_ = 1.0 / (rUpper_ + rW_);

        rc4_ = 1.0 / (2.0 * sampleRate_ * kC4);
        g45_ = 1.0 / (kR5 + rc4_);
        gc5_ = 2.0 * sampleRate_ * kC5;
        rth_ = 1.0 / (g45_ + gc5_ + gDW_);
        clipper_.setPortResistance(static_cast<float>(rth_));
    }

    double sampleRate_ = 48000.0;
    float distortion_ = 0.5f;
    float output_ = 0.5f;
    double rLeak_ = 1.0e6, rStopper_ = 0.0, cIn_ = 0.0;

    OpAmpStage opAmp_;
    dsp::wdf::DiodeClipper clipper_{1, 1};

    double inB0_ = 1.0, inA1_ = 0.0, inS_ = 0.0;
    double rv_ = 5.0e5, rc3_ = 1.0, gz_ = 1.0e-6, gf_ = 1.0e-6, alpha_ = 0.5, sC3_ = 0.0;
    double rc4_ = 1.0, g45_ = 1.0e-4, gc5_ = 1.0e-4, rth_ = 5000.0, sC4_ = 0.0, hC5_ = 0.0;
    double rUpper_ = 9000.0, rLower_ = 1000.0, rW_ = 1000.0, gDW_ = 1.0e-4;
    bool useGridPole_ = false;
    double rCin_ = 0.0, gStop_ = 0.0, jCin_ = 0.0;   // C_in trapezoidal companion (Norton J, R = T/2C)
};

} // namespace dsp::circuits::pedals
