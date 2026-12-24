#pragma once
#include "dsp/circuits/pedals/PedalPort.h"

#include "dsp/wdf/WDFNonlinear.h"
#include "dsp/circuits/pedals/OpAmpStage.h"
#include "dsp/circuits/pedals/PotTaper.h"
#include <algorithm>
#include <cmath>

namespace dsp::circuits::pedals {

/**
 * @brief Black Op Dist: LM308 distortion after the ProCo RAT schematic
 * (ElectroSmash "ProCo RAT Analysis", https://electrosmash.com/proco-rat).
 *
 * Signal path (voltages relative to the 4.5 V bias rail of R11/R12 100k + C13 1u, AC ground):
 *
 *  1. Input: R1 1M pull-down at the jack, C1 22n coupling, R2 1M to the bias rail
 *     (7.2 Hz), R3 1k into pin 3 with C2 1n to ground (159 kHz).
 *  2. Gain stage (LM308, non-inverting): DISTORTION 100k A in parallel with C4 100p from the
 *     output to pin 2; pin 2 to ground through R4 47R + C5 2.2u (1.54 kHz) and R5 560R + C6
 *     4.7u (60 Hz). Gain 1 + R_dist / (R4 || R5) up to 2305. The LM308 with its 30 pF
 *     compensation (C3) is the dominant-pole model of OpAmpStage.h: slew rate 0.3 V/us and
 *     about 30 dB open-loop gain at 10 kHz (GBW 316 kHz) as ElectroSmash gives, A_ol 3e5,
 *     +-3.5 V swing on the 9 V battery. Slew rate and GBW shape the distortion.
 *  3. Clipper and FILTER: C7 4.7u + R6 1k into the 1N914 pair to ground; FILTER 100k A +
 *     R7 1.5k into C8 3.3n (475 Hz .. 32 kHz), loaded by C9 22n into the buffer gate (R8 1M).
 *     One implicit node solve per sample (trapezoidal companions, diode pair by Newton).
 *  4. Output: Q1 2N5458 source follower (R9 10k, square-law JFET, nominal Idss 6 mA,
 *     Vgs(off) -3.5 V) as an ideal source, C10 1u into VOLUME 100k A; C10, the pot and the
 *     amp's input network (grid leak, stopper, C_in) are solved as one linear node.
 */
class BlackOpDist {
public:
    BlackOpDist() noexcept {
        clipper_.setDiodeConfiguration(1, 1); // 1N914 pair (same junction data as 1N4148)
        prepare(48000.0);
    }

    void prepare(double sampleRate) noexcept {
        sampleRate_ = std::max(sampleRate, 1000.0);
        opAmp_.prepare(sampleRate_, OpAmpSpec{3.16e5, 0.3, 3.0e5, 3.5, -3.5});
        clipper_.prepare(sampleRate_);
        const double K = 2.0 * sampleRate_;
        // C1/R2 high-pass, R3/C2 low-pass (bilinear one-poles).
        const double kh = K * kR2 * kC1;
        hpB0_ = kh / (kh + 1.0);
        hpA1_ = (1.0 - kh) / (kh + 1.0);
        const double kl = K * kR3 * kC2;
        lpB0_ = 1.0 / (1.0 + kl);
        lpA1_ = (1.0 - kl) / (1.0 + kl);
        // Fixed companions.
        gc4_ = K * kC4;
        gA_ = 1.0 / (kR4 + 1.0 / (K * kC5));
        gB_ = 1.0 / (kR5 + 1.0 / (K * kC6));
        rc5_ = 1.0 / (K * kC5);
        rc6_ = 1.0 / (K * kC6);
        rc7_ = 1.0 / (K * kC7);
        g67_ = 1.0 / (kR6 + rc7_);
        gc8_ = K * kC8;
        rc9_ = 1.0 / (K * kC9);
        g9_ = 1.0 / (kR8 + rc9_);
        rT_ = 1.0 / (gc8_ + g9_);
        jfetDc_ = jfetSource(0.0);
        updateGain();
        updateFilter();
        updateOutput();
        reset();
    }

    void reset() noexcept {
        clipper_.reset();
        hpS_ = lpS_ = 0.0;
        j4_ = sA_ = sB_ = 0.0;
        s7_ = j8_ = s9_ = 0.0;
        s10_ = jCin_ = 0.0;
        opAmp_.reset();
    }

    inline void setDistortion(float v) noexcept {
        const float c = std::clamp(v, 0.0f, 1.0f);
        if (c == distortion_) return;
        distortion_ = c;
        updateGain();
    }
    inline void setFilter(float v) noexcept {
        const float c = std::clamp(v, 0.0f, 1.0f);
        if (c == filter_) return;
        filter_ = c;
        updateFilter();
    }
    inline void setVolume(float v) noexcept {
        const float c = std::clamp(v, 0.0f, 1.0f);
        if (c == volume_) return;
        volume_ = c;
        updateOutput();
    }
    inline void setLoadParameters(float rLeak, float rStopper = 0.0f, float cIn = 0.0f) noexcept {
        rLeak_ = std::max(static_cast<double>(rLeak), 1000.0);
        rStopper_ = std::max(static_cast<double>(rStopper), 0.0);
        cIn_ = std::max(static_cast<double>(cIn), 0.0);
        updateOutput();
    }

    [[nodiscard]] float getDistortion() const noexcept { return distortion_; }
    [[nodiscard]] float getFilter() const noexcept { return filter_; }
    [[nodiscard]] float getVolume() const noexcept { return volume_; }
    /// Mid-band gain of the LM308 stage, 1 + R_dist / (R4 || R5).
    [[nodiscard]] double getMidbandGain() const noexcept { return 1.0 + rDist_ * (kR4 + kR5) / (kR4 * kR5); }
    /// FILTER corner 1 / (2 pi (R_filter + R7) C8), without the buffer load.
    [[nodiscard]] double getFilterCornerHz() const noexcept {
        return 1.0 / (2.0 * 3.14159265358979323846 * (rFilter_ + kR7) * kC8);
    }
    /// Small-signal gain of the Q1 source follower at its operating point.
    [[nodiscard]] double getBufferGain() const noexcept {
        const double h = 1.0e-4;
        return (jfetSource(h) - jfetSource(-h)) / (2.0 * h);
    }
    /// Follower, C10, VOLUME pot.
    [[nodiscard]] OutputPort getOutputPort() const noexcept { return {rUpper_, kC10, rLower_}; }
    /// R1 1M and R2 1M in parallel, C2 1n behind R3 1k.
    [[nodiscard]] static constexpr InputLoad getInputLoad() noexcept { return {5.0e5f, 1.0e-9f}; }
    [[nodiscard]] float getOutputImpedance() const noexcept {
        return static_cast<float>(rUpper_ * rLower_ / std::max(rUpper_ + rLower_, 1.0e-9));
    }

    [[nodiscard]] inline float processSample(float vIn) noexcept {
        // 1. Input network.
        const double x = static_cast<double>(vIn);
        const double vN1 = hpB0_ * x + hpS_;
        hpS_ = -hpB0_ * x - hpA1_ * vN1;
        const double vPlus = lpB0_ * vN1 + lpS_;
        lpS_ = lpB0_ * vN1 - lpA1_ * vPlus;

        // 2. LM308 stage. v- = alpha * vOut + gamma.
        const double gamma = (gA_ * sA_ + gB_ * sB_ - j4_) * invG_;
        const double vOut = opAmp_.solve(vPlus, alpha_, gamma);
        const double vMinus = alpha_ * vOut + gamma;
        const double u4 = vOut - vMinus;
        j4_ = 2.0 * gc4_ * u4 - j4_;
        sA_ += 2.0 * rc5_ * (vMinus - sA_) * gA_;
        sB_ += 2.0 * rc6_ * (vMinus - sB_) * gB_;

        // 3. Clip node D with the FILTER branch into node T (C8 || C9 + R8).
        const double vT0 = (j8_ + s9_ * g9_) * rT_;
        const double iD = (vOut - s7_) * g67_ + vT0 * gF_;
        const double vD = clipper_.solveNext(iD * rD_);
        s7_ += 2.0 * rc7_ * (vOut - vD - s7_) * g67_;
        const double iF = (vD - vT0) * gF_;
        const double vT = vT0 + rT_ * iF;
        j8_ = 2.0 * gc8_ * vT - j8_;
        const double i9 = (vT - s9_) * g9_;
        s9_ += 2.0 * rc9_ * i9;
        const double vGate = kR8 * i9;

        // 4. Q1 follower, C10 into VOLUME, wiper into the amp input network.
        const double vS = jfetSource(vGate) - jfetDc_;
        // C10 + upper track into the wiper W (lower track, grid leak, stopper + C_in): one
        // linear node with trapezoidal companions for C10 and C_in.
        const double eCin = jCin_ * rCin_;
        const double vJack = (gSer_ * (vS - s10_) + gStop_ * eCin) * rW_;
        s10_ += 2.0 * rc10_ * (vS - s10_ - vJack) * gSer_;
        double vGrid = vJack;
        if (useGridPole_) {
            vGrid = eCin + rCin_ * (vJack - eCin) * gStop_;   // voltage across C_in
            jCin_ = 2.0 * vGrid / rCin_ - jCin_;
        }
        if (volume_ <= 1.0e-6f) [[unlikely]] return 0.0f;
        return static_cast<float>(vGrid);
    }

private:
    static constexpr double kR2 = 1.0e6, kC1 = 22.0e-9, kR3 = 1000.0, kC2 = 1.0e-9;
    static constexpr double kRdist = 100000.0, kC4 = 100.0e-12;
    static constexpr double kR4 = 47.0, kC5 = 2.2e-6, kR5 = 560.0, kC6 = 4.7e-6;
    static constexpr double kC7 = 4.7e-6, kR6 = 1000.0;
    static constexpr double kRfilter = 100000.0, kR7 = 1500.0, kC8 = 3.3e-9;
    static constexpr double kC9 = 22.0e-9, kR8 = 1.0e6, kR9 = 10000.0;
    static constexpr double kC10 = 1.0e-6, kRvol = 100000.0;
    static constexpr double kBias = 4.5, kIdss = 6.0e-3, kVp = -3.5;

    /// Source voltage (above ground) of the 2N5458 follower for gate = 4.5 V + vg.
    [[nodiscard]] static double jfetSource(double vg) noexcept {
        // Id = Vs / R9 = Idss (1 - Vgs/Vp)^2, Vgs = Vg - Vs in (Vp, 0]. With w = 1 - Vgs/Vp:
        // (Vg - Vp + Vp w) / R9 = Idss w^2  ->  a w^2 + b w - c = 0, b = -Vp > 0.
        const double Vg = kBias + vg;
        const double a = kIdss * kR9, b = -kVp, c = Vg - kVp;
        const double w = (-b + std::sqrt(b * b + 4.0 * a * std::max(c, 0.0))) / (2.0 * a);
        const double ww = std::clamp(w, 0.0, 1.0); // w = 1: Vgs = 0 (gate current ignored)
        if (ww >= 1.0) return Vg;                  // follower at Vgs = 0
        return Vg - kVp * (1.0 - ww);              // Vs = Vg - Vgs
    }

    void updateGain() noexcept {
        rDist_ = std::max(taper::audio(static_cast<double>(distortion_)) * kRdist, 1.0);
        const double gd = 1.0 / rDist_;
        const double G = gd + gc4_ + gA_ + gB_;
        invG_ = 1.0 / G;
        alpha_ = (gd + gc4_) * invG_;
    }

    void updateFilter() noexcept {
        rFilter_ = taper::audio(static_cast<double>(filter_)) * kRfilter;
        gF_ = 1.0 / (rFilter_ + kR7 + rT_);
        rD_ = 1.0 / (g67_ + gF_);
        clipper_.setPortResistance(static_cast<float>(rD_));
    }

    void updateOutput() noexcept {
        const double w = taper::audio(static_cast<double>(volume_));
        rLower_ = std::max(w * kRvol, 1.0e-3);
        rUpper_ = std::max((1.0 - w) * kRvol, 1.0e-3);
        rc10_ = 1.0 / (2.0 * sampleRate_ * kC10);
        gSer_ = 1.0 / (rc10_ + rUpper_);
        useGridPole_ = cIn_ >= 1.0e-13;
        rCin_ = useGridPole_ ? 1.0 / (2.0 * sampleRate_ * cIn_) : 0.0;
        gStop_ = useGridPole_ ? 1.0 / (rStopper_ + rCin_) : 0.0;
        rW_ = 1.0 / (gSer_ + 1.0 / rLower_ + 1.0 / rLeak_ + gStop_);
    }

    double sampleRate_ = 48000.0;
    float distortion_ = 0.5f, filter_ = 0.5f, volume_ = 0.5f;
    double rLeak_ = 1.0e6, rStopper_ = 0.0, cIn_ = 0.0;

    OpAmpStage opAmp_;
    dsp::wdf::DiodeClipper clipper_{1, 1};

    double hpB0_ = 1.0, hpA1_ = 0.0, hpS_ = 0.0, lpB0_ = 1.0, lpA1_ = 0.0, lpS_ = 0.0;
    double rDist_ = 1.0e4, gc4_ = 0.0, gA_ = 0.0, gB_ = 0.0, rc5_ = 0.0, rc6_ = 0.0;
    double invG_ = 1.0, alpha_ = 0.5, j4_ = 0.0, sA_ = 0.0, sB_ = 0.0;
    double rc7_ = 0.0, g67_ = 0.0, gc8_ = 0.0, rc9_ = 0.0, g9_ = 0.0, rT_ = 1.0;
    double rFilter_ = 1.0e4, gF_ = 0.0, rD_ = 1000.0, s7_ = 0.0, j8_ = 0.0, s9_ = 0.0;
    double jfetDc_ = 0.0;
    double rUpper_ = 9.0e4, rLower_ = 1.0e4, rc10_ = 1.0, gSer_ = 1.0e-5, rW_ = 1.0e4, s10_ = 0.0;
    bool useGridPole_ = false;
    double rCin_ = 0.0, gStop_ = 0.0, jCin_ = 0.0;   // C_in trapezoidal companion (Norton J, R = T/2C)
};

} // namespace dsp::circuits::pedals
