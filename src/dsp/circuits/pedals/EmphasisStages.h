#pragma once

#include "dsp/circuits/pedals/PedalPort.h"
#include "dsp/wdf/Double4.h"

#include <algorithm>
#include <cmath>

namespace dsp::circuits::pedals {

/// 2SC732TM-GR (hFE 200 .. 400) on 9 V, the transistor of all buffers in the Blue Chorus and the Analog Echo.
struct BufferTransistor {
    static constexpr double kVt = 0.02585, kHfe = 300.0;
    static constexpr double kIs = 1.0e-14;          ///< V_BE 0.63 V at 0.4 mA
    static constexpr double kSupply = 9.0, kReference = 4.5, kEmitterResistor = 10.0e3;
    /// Transconductance of a follower whose base is fed from the reference through rBase.
    [[nodiscard]] static constexpr double transconductance(double rBase) noexcept {
        const double current = (kReference - 0.63) / (kEmitterResistor + rBase / kHfe);
        return current / kVt;
    }
};

/**
 * @brief Input buffer and treble boost in front of a bucket-brigade delay.
 *
 * R1 and C1 (47n) in series into the base, 470k to the 4.5 V reference; emitter follower with
 * 10k; coupling capacitor; inverting op-amp (4558) with 47k || (6.8n + 10k) at its input and
 * 47k || 100p as feedback: gain -1 below 410 Hz, rising to -5.7 above 2.3 kHz. The matching cut
 * is in DeEmphasisOutput. The follower is solved with its exponential law and the network it
 * drives, so it cuts off when a hot treble signal pulls more current than the 10k carries.
 */
class EmphasisInput {
public:
    EmphasisInput(double rSeries, double cCouple) noexcept : rSeries_(rSeries), cCouple_(cCouple) {}

    /// Resistance at the jack in the audio band.
    [[nodiscard]] static constexpr double inputResistance(double rSeries) noexcept {
        const double base = (BufferTransistor::kHfe + 1.0) / (1.0 / kRe + 1.0 / kRg);
        return rSeries + 1.0 / (1.0 / kRb + 1.0 / base);
    }

    void prepare(double sampleRate) noexcept {
        const double K = 2.0 * sampleRate;
        rc1_ = 1.0 / (K * kC1);
        rc2_ = 1.0 / (K * cCouple_);
        rc3_ = 1.0 / (K * kC3);
        gc4_ = K * kC4;
        g1_ = 1.0 / (rSeries_ + rc1_);
        g3_ = 1.0 / (kR5 + rc3_);
        gA_ = 1.0 / kRg + g3_;
        gL_ = 1.0 / (rc2_ + 1.0 / gA_);
        rE_ = 1.0 / (1.0 / kRe + gL_);
        rB_ = 1.0 / (g1_ + 1.0 / kRb);
        rQ_ = rE_ + rB_ / (BufferTransistor::kHfe + 1.0);
        reset();
    }

    void reset() noexcept {
        // Operating point: no signal, capacitors charged.
        double vbe = 0.63, ie = 0.0;
        for (int i = 0; i < 50; ++i) {
            ie = (BufferTransistor::kReference - vbe) / (kRe + kRb / (BufferTransistor::kHfe + 1.0));
            vbe = BufferTransistor::kVt * std::log(ie / BufferTransistor::kIs);
        }
        vbe_ = vbe;
        s2_ = ie * kRe;
        s1_ = -(s2_ + vbe);                         // C1: jack side minus base side
        s3_ = j4_ = 0.0;
    }

    /// Op-amp output relative to the reference for the jack voltage.
    [[nodiscard]] inline double process(double vIn) noexcept {
        using Q = BufferTransistor;
        const double hL = gL_ * (s2_ + s3_ * g3_ / gA_);
        const double vTh = rB_ * (g1_ * (vIn - s1_) + Q::kReference / kRb);
        const double v = vTh - rE_ * hL;
        // vbe + rQ Is exp(vbe / Vt) = v
        double x = vbe_, ie = 0.0;
        for (int it = 0; it < 40; ++it) {
            ie = Q::kIs * wdf::expInline(std::clamp(x / Q::kVt, -40.0, 40.0));
            double step = (v - x - rQ_ * ie) / (1.0 + rQ_ * ie / Q::kVt);
            if (step > Q::kVt) step = Q::kVt * std::log1p(step / Q::kVt);
            x += step;
            if (std::abs(step) < 1.0e-6) { ie += ie * step / Q::kVt; break; }
        }
        vbe_ = std::max(x, -5.0);
        const double vE = std::min(rE_ * (ie + hL), Q::kSupply - 0.1);
        const double i1 = (vIn - s1_ - (vE + x)) * g1_;
        s1_ += 2.0 * rc1_ * i1;
        const double i2 = vE * gL_ - hL;
        const double vA = (i2 + s3_ * g3_) / gA_;
        s2_ += 2.0 * rc2_ * i2;
        s3_ += 2.0 * rc3_ * (vA - s3_) * g3_;
        const double vOut = std::clamp((j4_ - i2) / (1.0 / kRf + gc4_), -kSwing, kSwing);
        j4_ = 2.0 * gc4_ * vOut - j4_;
        return vOut;
    }

    /// 4558 output swing around the reference on 9 V.
    static constexpr double kSwing = 3.0;

private:
    static constexpr double kC1 = 47.0e-9, kRb = 470.0e3, kRe = BufferTransistor::kEmitterResistor;
    static constexpr double kRg = 47.0e3, kR5 = 10.0e3, kC3 = 6.8e-9, kRf = 47.0e3, kC4 = 100.0e-12;

    double rSeries_, cCouple_;
    double rc1_ = 1.0, rc2_ = 1.0, rc3_ = 1.0, gc4_ = 0.0, g1_ = 1.0, g3_ = 1.0, gA_ = 1.0, gL_ = 1.0;
    double rE_ = 1.0, rB_ = 1.0, rQ_ = 1.0;
    double s1_ = 0.0, s2_ = 0.0, s3_ = 0.0, j4_ = 0.0, vbe_ = 0.63;
};

/**
 * @brief Summing op-amp with the treble cut and the output jack behind it.
 *
 * 47k from the dry signal and the wet current into the summing node; feedback 47k || 100p ||
 * (6.8n + 10k); 470 ohm, 1u and 100k to ground at the jack, with the amp's input network.
 */
class DeEmphasisOutput {
public:
    static constexpr double kRSum = 47.0e3, kSwing = EmphasisInput::kSwing;
    static constexpr double kRs = 470.0, kCs = 1.0e-6, kRp = 100.0e3;

    void prepare(double sampleRate) noexcept {
        K_ = 2.0 * sampleRate;
        gc16_ = K_ * 100.0e-12;
        rc15_ = 1.0 / (K_ * 6.8e-9);
        g15_ = 1.0 / (10.0e3 + rc15_);
        gF_ = 1.0 / 47.0e3 + gc16_ + g15_;
        rcs_ = 1.0 / (K_ * kCs);
        updateLoad();
        reset();
    }
    void reset() noexcept { j16_ = s15_ = sCs_ = eCin_ = 0.0; }

    void setLoad(double rLeak, double rStopper, double cIn) noexcept {
        rLeak_ = std::max(rLeak, 1000.0);
        rStopper_ = std::max(rStopper, 0.0);
        cIn_ = std::max(cIn, 0.0);
        updateLoad();
    }

    [[nodiscard]] static constexpr double outputImpedance() noexcept { return 1.0 / (1.0 / kRs + 1.0 / kRp); }
    [[nodiscard]] static OutputPort port() noexcept { return {kRs, kCs, kRp}; }

    /// Voltage at the amp's grid (or the jack) for the dry voltage and the wet summing current.
    [[nodiscard]] inline double process(double vDry, double iWet) noexcept {
        const double v = std::clamp((j16_ + s15_ * g15_ - vDry * (1.0 / kRSum) - iWet) / gF_, -kSwing, kSwing);
        j16_ = 2.0 * gc16_ * v - j16_;
        s15_ += 2.0 * rc15_ * g15_ * (v - s15_);
        const double vJ0 = eCin_ * gStop_ * rJ_;
        const double i = (v - sCs_ - vJ0) * gOut_;
        sCs_ += 2.0 * rcs_ * i;
        const double vJack = vJ0 + rJ_ * i;
        if (gStop_ == 0.0) return vJack;
        const double iC = (vJack - eCin_) * gStop_;
        const double vGrid = eCin_ + rCin_ * iC;
        eCin_ += 2.0 * rCin_ * iC;
        return vGrid;
    }

private:
    void updateLoad() noexcept {
        const bool pole = cIn_ >= 1.0e-13;
        rCin_ = pole ? 1.0 / (K_ * cIn_) : 0.0;
        gStop_ = pole ? 1.0 / (rStopper_ + rCin_) : 0.0;
        rJ_ = 1.0 / (1.0 / kRp + 1.0 / rLeak_ + gStop_);
        gOut_ = 1.0 / (kRs + rcs_ + rJ_);
    }

    double K_ = 96000.0, gc16_ = 0.0, rc15_ = 1.0, g15_ = 1.0, gF_ = 1.0, rcs_ = 1.0;
    double rLeak_ = 1.0e6, rStopper_ = 0.0, cIn_ = 0.0, rCin_ = 0.0, gStop_ = 0.0, rJ_ = 1.0e5, gOut_ = 1.0e-5;
    double j16_ = 0.0, s15_ = 0.0, sCs_ = 0.0, eCin_ = 0.0;
};

} // namespace dsp::circuits::pedals
