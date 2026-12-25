#pragma once

#include "TriodeNodalNetwork.h"
#include "dsp/wdf/Triode12AX7.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace dsp::circuits::preamps {

/// Component values that differ between the two drawings.
struct ClassAVibTremValues {
    double anodeUpper;    // V7a anode to the take-off J (0 = J is the anode itself)
    double anodeLower;    // J to node B
    double cathodeK2;     // V7b cathode to X
    double phase2C;       // coupling into the second phase network
    double modFeed;       // node A to node B
    double modFilterC;    // across the 47k between Q and A
    double outputC;       // each of the four output filter capacitors
    double lfoSeries;     // series resistor into D
    double lfoShuntC;     // D to 0V
    double depthPreset;   // depth preset (setting not printed on either drawing)
    double nominalNodeB;  // V

    /// JMI OS/065 issue 4. Depth preset 500k: at 100k the V8 grids stay out of grid current
    /// at the slowest speed (largest LFO swing) with about 0.3 V left for the audio signal on
    /// the grids, as a factory preset would be set. At 250k the grids conduct on every LFO
    /// peak, which gives an audible knock at 2x the LFO rate.
    static constexpr ClassAVibTremValues classA30() noexcept {
        return {47.0e3, 100.0e3, 2.2e3, 0.0022e-6, 15.0e3, 0.047e-6, 0.0047e-6, 750.0e3, 0.022e-6, 100.0e3, 218.0};
    }
    /// JMI OA/031 (29-4-60, changes 7-2-61): R31 150k from the V5a anode, R38 1k5, C28 .002,
    /// R30 12k, C42 .033, C13-C16 .005, R59 1M, C39 .02, node B 210 V. Depth preset
    /// VR4 500k: 180k gives the same 0.3 V margin to grid current as above.
    static constexpr ClassAVibTremValues classA15() noexcept {
        return {0.0, 150.0e3, 1.5e3, 0.002e-6, 12.0e3, 0.033e-6, 0.005e-6, 1.0e6, 0.02e-6, 180.0e3, 210.0};
    }
};

/**
 * @brief Class-A 30 Vib/Trem channel: V7 ECC83 preamp + cathodyne, V8 ECC82 modulator,
 *        V9 ECC83 phase-shift oscillator, JMI OS/065 issue 4 (11-9-64).
 *
 * Audio network (one nodal solve, 4 triodes, run at the amp rate):
 *   input --68k (R31/R32)-- V7a grid; V7a cathode 2k2 || C17 25 uF; anode --R38 47k-- J
 *   --R39 100k-- node B.  J --C18 .01-- V7b grid; V7b grid --R45 1M-- X.
 *   V7b cathodyne: anode --R48 22k-- B; cathode --R47 2k2-- X --R46 22k-- 0V.
 *   Phase networks: A7b --C26 500p-- R58 68k -- M1; X --(R55 330k || C23 100p)-- M1;
 *                   M1 --(R54 180k || C22 200p)-- 0V.
 *                   A7b --C27 .0022-- R59 68k -- M2; X --(R57 330k || C25 500p)-- M2;
 *                   M2 --(R56 180k || C24 750p)-- 0V.
 *   V8 modulator: M1 --C20 .1-- grid a --R49 470k-- LFO a;  M2 --C21 .1-- grid b --R52 470k-- LFO b;
 *                 shared cathode R51 1k5 (unbypassed); anodes R43/R44 10k -- Q;
 *                 Q --R41 47k || C41-- A --R40 15k-- B.
 *   Tremolo (SW3 closed): M2 --C38 .1-- 0V (only the M1 side remains).
 *   Output filter: A --C12-- --C13-- --C14-- --C15 (.0047 each)-- VR4 top, shunts R35/R36/R37 1M,
 *                 VR4 500k log (Vib/Trem volume) to 0V.
 *
 * LFO network (own solve at about 12 kHz, 2 triodes):
 *   V9a: anode --R60 270k-- B; ladder anode --C28-- n1 --C29-- n2 --C30-- grid (.01 each);
 *        R66 (n1) and R67 (grid) 1M to the footswitch return (SW2 closed = 0V);
 *        n2 --speed switch SW1 (R65 1M / R64 560k / R63 330k)-- 0V; cathode R68 3k9 || 25 uF.
 *   anode --R61 220k-- L (C32 .1 to 0V) --C33 .1-- R69 750k -- D;
 *   D: C36 .022 to 0V, VR5 500k log depth preset + R73 150k to 0V, --C35 .1-- V9b grid.
 *   V9b cathodyne: anode --R62 22k-- B; cathode --R70 1k5-- X9 --R72 22k-- 0V; grid --R71 560k-- X9.
 *   Anode --C34 .1-- LFO a (R50 1M to 0V);  X9 --C37 .1-- LFO b (R53 1M to 0V).
 *   The loads of LFO a/b through R49/R52 and C20/C21 into the modulator grids are part of
 *   this solve (the phase networks seen from M1/M2 at LFO rate: R54 || R55, R56 || R57).
 *
 * Boundaries (not from the drawing): node B is AC ground (C19 32 uF) at the supply voltage
 * given by the caller; the LFO network drives the audio network's LFO a/b as ideal sources
 * (its output impedance is part of its own solve); VR5 is not printed and is set to 100k
 * (keeps the V8 grids out of grid current at every speed); C41 is 0.047 uF (the drawing still prints the pre-8-5-61 .005,
 * the change note gives no new value; production chassis carry 0.047 uF); the V9a cathode
 * capacitor value is hidden on the scan (25 uF, the value the drawing's other cathode
 * capacitors carry); V8 uses the Koren ECC82 law (no ECC82 manufacturer table in the project);
 * the VR4 wiper load (C7 into the phase inverter) is not fed back into this network.
 *
 * The Class-A 15 (JMI OA/031) has the same channel with other values (V5/V6/V7 there); see
 * Values::classA15(). The designators above are those of OS/065.
 */
class ClassA30VibTrem {
public:
    enum class Speed { Slow = 0, Medium = 1, Fast = 2 };

    using Values = ClassAVibTremValues;

    explicit ClassA30VibTrem(const Values& values = Values::classA30()) noexcept
        : val_(values), lut12ax7_(wdf::makeDataSheet12AX7Params()), lut12au7_(make12AU7Params()) {
        prepare(192000.0);
    }

    static wdf::TriodeKorenParameters make12AU7Params() noexcept {
        // Koren 12AU7 constants; datasheet check in tests/test_class_a30_channels.cpp.
        return wdf::TriodeKorenParameters{21.5f, 84.0f, 300.0f, 1180.0f, 1.3f, 1000.0f};
    }

    void prepare(double rate) noexcept {
        rate_ = std::max(1000.0, rate);
        lfoDiv_ = std::max(1, static_cast<int>(std::lround(rate_ / 12000.0)));
        lfoRate_ = rate_ / lfoDiv_;
        reset();
    }

    /// Operating point at the given node-B voltage; the oscillator gets a small start kick.
    void reset() noexcept { reset(val_.nominalNodeB); }
    void reset(double vb) noexcept {
        vb_ = vb;
        buildAudio(true);
        audio_.solveOperatingPoint(audioSources(0.0, 0.0, 0.0));
        buildAudio(false);
        buildLfo(true);
        lfo_.solveOperatingPoint(lfoSources());
        buildLfo(false);
        lfo_.nudgeCapacitor(kCapC30, 0.2);
        lfoPrevA_ = lfoNextA_ = lfo_.v(TA); lfoPrevB_ = lfoNextB_ = lfo_.v(TB);
        lfoPhase_ = 0;
        outDc_ = audio_.v(T4);
    }

    // --- Original controls ---
    void setVolume(double w) noexcept { volume_ = std::clamp(w, 0.0, 1.0); }
    [[nodiscard]] double getVolume() const noexcept { return volume_; }
    void setSpeed(Speed s) noexcept {
        if (s == speed_) return;
        speed_ = s; buildLfo(false);
    }
    [[nodiscard]] Speed getSpeed() const noexcept { return speed_; }
    /// SW3: false = vibrato, true = tremolo (M2 side shorted through C38).
    void setTremolo(bool trem) noexcept {
        if (trem == tremolo_) return;
        tremolo_ = trem;
        audio_.setCapacitance(kCapC38, trem ? 0.1e-6 : 1.0e-15);
        lfo_.setCapacitance(kLfoCapC38, trem ? 0.1e-6 : 1.0e-15);
        buildAudio(false); buildLfo(false);
    }
    [[nodiscard]] bool isTremolo() const noexcept { return tremolo_; }
    /// SW2 footswitch: true = effect running (return of R66/R67 grounded).
    void setFootswitch(bool on) noexcept {
        if (on == footswitch_) return;
        footswitch_ = on; buildLfo(false);
    }
    [[nodiscard]] bool isFootswitchOn() const noexcept { return footswitch_; }

    /// Node-B (decoupled supply) voltage from the HT supply, volts.
    void setSupplyVoltage(double vb) noexcept { vb_ = vb; }

    /// Advances the oscillator only (one amp-rate sample); used while the channel is muted.
    void advanceLfo() noexcept {
        if (++lfoPhase_ >= lfoDiv_) {
            lfoPhase_ = 0;
            lfo_.step(lfoSources());
            lfoPrevA_ = lfoNextA_; lfoPrevB_ = lfoNextB_;
            lfoNextA_ = lfo_.v(TA); lfoNextB_ = lfo_.v(TB);
        }
    }

    /**
     * @param vIn voltage at the Vib/Trem input jack (volts)
     * @return AC voltage at the top of VR4 (Vib/Trem volume), volts
     */
    double processSample(double vIn) noexcept {
        advanceLfo();
        const double f = static_cast<double>(lfoPhase_ + 1) / lfoDiv_;
        const double la = lfoPrevA_ + f * (lfoNextA_ - lfoPrevA_);
        const double lb = lfoPrevB_ + f * (lfoNextB_ - lfoPrevB_);
        audio_.step(audioSources(vIn, la, lb));
        return audio_.v(T4) - outDc_;
    }

    /// DC current drawn from node B (A), from the present node voltages.
    [[nodiscard]] double supplyCurrent() const noexcept {
        return (vb_ - audio_.v(J)) / val_.anodeLower + (vb_ - audio_.v(A7B)) / 22.0e3 + (vb_ - audio_.v(A)) / val_.modFeed
             + (vb_ - lfo_.v(A9A)) / 270.0e3 + (vb_ - lfo_.v(A9B)) / 22.0e3;
    }

    // Diagnostics (tests)
    [[nodiscard]] double lfoA() const noexcept { return lfo_.v(TA); }
    [[nodiscard]] double lfoB() const noexcept { return lfo_.v(TB); }
    [[nodiscard]] double v7aAnode() const noexcept { return audio_.v(A7A); }
    [[nodiscard]] double v7aCathode() const noexcept { return audio_.v(K7A); }
    [[nodiscard]] double v7bAnode() const noexcept { return audio_.v(A7B); }
    [[nodiscard]] double v7bCathode() const noexcept { return audio_.v(K7B); }
    [[nodiscard]] double v8Anode(int s) const noexcept { return audio_.v(s == 0 ? P8A : P8B); }
    [[nodiscard]] double v8Cathode() const noexcept { return audio_.v(K8); }
    [[nodiscard]] double v8Grid(int s) const noexcept { return audio_.v(s == 0 ? G8A : G8B); }
    [[nodiscard]] double v9aAnode() const noexcept { return lfo_.v(A9A); }
    [[nodiscard]] double v9aCathode() const noexcept { return lfo_.v(K9A); }
    [[nodiscard]] double v9bAnode() const noexcept { return lfo_.v(A9B); }
    [[nodiscard]] double v9bCathode() const noexcept { return lfo_.v(K9B); }
    [[nodiscard]] double lfoRate() const noexcept { return lfoRate_; }
    [[nodiscard]] bool audioConverged() const noexcept { return audio_.lastConverged(); }
    [[nodiscard]] int audioIterations() const noexcept { return audio_.lastIterations(); }
    [[nodiscard]] bool lfoConverged() const noexcept { return lfo_.lastConverged(); }

    static constexpr double kNominalNodeB = Values::classA30().nominalNodeB;

private:
    // audio network nodes
    enum { G7A = 0, K7A, A7A, J, G7B, K7B, X, A7B, N26, N27, M1, M2, G8A, G8B, K8, P8A, P8B, Q, A, H1, H2, H3, T4, NA };
    // LFO network nodes
    enum { A9A = 0, N1, N2, G9A, RET, K9A, L, C33N, D, G9B, K9B, X9, A9B, TA, TB, G8AL, MAL, G8BL, MBL, NL };
    static constexpr int kCapC38 = 10;     // index in the audio network (order of capacitor())
    static constexpr int kLfoCapC30 = 2;
    static constexpr int kCapC30 = kLfoCapC30;
    static constexpr int kLfoCapC38 = 12;

    void buildAudio(bool dc) noexcept {
        auto& n = audio_;
        n.begin();
        n.resistor(G7A, -1, 68.0e3);                     // R31/R32 from the jack (source in b)
        n.resistor(K7A, -1, 2.2e3);
        n.resistor(A7A, J, val_.anodeUpper > 0.0 ? val_.anodeUpper : 1.0); // R38
        n.resistor(J, -1, val_.anodeLower);              // R39 to B (source in b)
        n.resistor(G7B, X, 1.0e6);                       // R45
        n.resistor(K7B, X, val_.cathodeK2);              // R47
        n.resistor(X, -1, 22.0e3);                       // R46
        n.resistor(A7B, -1, 22.0e3);                     // R48 to B
        n.resistor(N26, M1, 68.0e3);                     // R58
        n.resistor(N27, M2, 68.0e3);                     // R59
        n.resistor(X, M1, 330.0e3);                      // R55
        n.resistor(M1, -1, 180.0e3);                     // R54
        n.resistor(X, M2, 330.0e3);                      // R57
        n.resistor(M2, -1, 180.0e3);                     // R56
        n.resistor(G8A, -1, 470.0e3);                    // R49 to LFO a (source in b)
        n.resistor(G8B, -1, 470.0e3);                    // R52 to LFO b
        n.resistor(K8, -1, 1.5e3);                       // R51
        n.resistor(P8A, Q, 10.0e3);                      // R43
        n.resistor(P8B, Q, 10.0e3);                      // R44
        n.resistor(Q, A, 47.0e3);                        // R41
        n.resistor(A, -1, val_.modFeed);                 // R40 to B
        n.resistor(H1, -1, 1.0e6);                       // R35
        n.resistor(H2, -1, 1.0e6);                       // R36
        n.resistor(H3, -1, 1.0e6);                       // R37
        n.resistor(T4, -1, 500.0e3);                     // VR4 track
        n.capacitor(K7A, -1, 25.0e-6);                   // 0 C17
        n.capacitor(J, G7B, 0.01e-6);                    // 1 C18
        n.capacitor(A7B, N26, 500.0e-12);                // 2 C26
        n.capacitor(A7B, N27, val_.phase2C);             // 3 C27
        n.capacitor(X, M1, 100.0e-12);                   // 4 C23
        n.capacitor(M1, -1, 200.0e-12);                  // 5 C22
        n.capacitor(X, M2, 500.0e-12);                   // 6 C25
        n.capacitor(M2, -1, 750.0e-12);                  // 7 C24
        n.capacitor(M1, G8A, 0.1e-6);                    // 8 C20
        n.capacitor(M2, G8B, 0.1e-6);                    // 9 C21
        n.capacitor(M2, -1, tremolo_ ? 0.1e-6 : 1.0e-15); // 10 C38 via SW3
        n.capacitor(Q, A, val_.modFilterC);              // 11 C41
        n.capacitor(A, H1, val_.outputC);                   // 12 C12
        n.capacitor(H1, H2, val_.outputC);                  // 13 C13
        n.capacitor(H2, H3, val_.outputC);                  // 14 C14
        n.capacitor(H3, T4, val_.outputC);                  // 15 C15
        n.addTriode(G7A, K7A, A7A, &lut12ax7_, 1000.0);
        n.addTriode(G7B, K7B, A7B, &lut12ax7_, 1000.0);
        n.addTriode(G8A, K8, P8A, &lut12au7_, 1000.0);
        n.addTriode(G8B, K8, P8B, &lut12au7_, 1000.0);
        n.finalize(rate_, dc);
    }

    std::array<double, NA> audioSources(double vIn, double la, double lb) const noexcept {
        std::array<double, NA> b{};
        b[G7A] = vIn / 68.0e3;
        b[J] = vb_ / val_.anodeLower;
        b[A7B] = vb_ / 22.0e3;
        b[A] = vb_ / val_.modFeed;
        b[G8A] = la / 470.0e3;
        b[G8B] = lb / 470.0e3;
        return b;
    }

    double speedResistor() const noexcept {
        switch (speed_) {
            case Speed::Slow: return 1.0e6;     // R65
            case Speed::Medium: return 560.0e3; // R64
            case Speed::Fast: return 330.0e3;   // R63
        }
        return 560.0e3;
    }

    void buildLfo(bool dc) noexcept {
        auto& n = lfo_;
        n.begin();
        n.resistor(A9A, -1, 270.0e3);                    // R60 to B
        n.resistor(N1, RET, 1.0e6);                      // R66
        n.resistor(N2, -1, speedResistor());             // SW1
        n.resistor(G9A, RET, 1.0e6);                     // R67
        n.resistor(RET, -1, footswitch_ ? 10.0 : 1.0e10); // SW2
        n.resistor(K9A, -1, 3.9e3);                      // R68
        n.resistor(A9A, L, 220.0e3);                     // R61
        n.resistor(C33N, D, val_.lfoSeries);             // R69
        n.resistor(D, -1, 150.0e3 + val_.depthPreset);   // R73 + VR5
        n.resistor(G9B, X9, 560.0e3);                    // R71
        n.resistor(K9B, X9, 1.5e3);                      // R70
        n.resistor(X9, -1, 22.0e3);                      // R72
        n.resistor(A9B, -1, 22.0e3);                     // R62 to B
        n.resistor(TA, -1, 1.0e6);                       // R50
        n.resistor(TB, -1, 1.0e6);                       // R53
        n.resistor(TA, G8AL, 470.0e3);                   // R49
        n.resistor(TB, G8BL, 470.0e3);                   // R52
        n.resistor(MAL, -1, 180.0e3 * 330.0e3 / 510.0e3); // R54 || R55 at LFO rate
        n.resistor(MBL, -1, 180.0e3 * 330.0e3 / 510.0e3); // R56 || R57
        n.capacitor(A9A, N1, 0.01e-6);                   // 0 C28
        n.capacitor(N1, N2, 0.01e-6);                    // 1 C29
        n.capacitor(N2, G9A, 0.01e-6);                   // 2 C30
        n.capacitor(K9A, -1, 25.0e-6);                   // 3 V9a cathode
        n.capacitor(L, -1, 0.1e-6);                      // 4 C32
        n.capacitor(L, C33N, 0.1e-6);                    // 5 C33
        n.capacitor(D, -1, val_.lfoShuntC);              // 6 C36
        n.capacitor(D, G9B, 0.1e-6);                     // 7 C35
        n.capacitor(A9B, TA, 0.1e-6);                    // 8 C34
        n.capacitor(X9, TB, 0.1e-6);                     // 9 C37
        n.capacitor(G8AL, MAL, 0.1e-6);                  // 10 C20
        n.capacitor(G8BL, MBL, 0.1e-6);                  // 11 C21
        n.capacitor(MBL, -1, tremolo_ ? 0.1e-6 : 1.0e-15); // 12 C38 via SW3
        n.addTriode(G9A, K9A, A9A, &lut12ax7_, 1000.0);
        n.addTriode(G9B, K9B, A9B, &lut12ax7_, 1000.0);
        n.finalize(lfoRate_, dc);
    }

    std::array<double, NL> lfoSources() const noexcept {
        std::array<double, NL> b{};
        b[A9A] = vb_ / 270.0e3;
        b[A9B] = vb_ / 22.0e3;
        return b;
    }

    Values val_;
    wdf::Triode2DLUT lut12ax7_;
    wdf::Triode2DLUT lut12au7_;
    TriodeNodalNetwork<NA, 4, 16> audio_;
    TriodeNodalNetwork<NL, 2, 13> lfo_;
    double rate_ = 192000.0, lfoRate_ = 12000.0;
    int lfoDiv_ = 16, lfoPhase_ = 0;
    double vb_ = kNominalNodeB;
    double volume_ = 0.0;
    Speed speed_ = Speed::Medium;
    bool tremolo_ = false, footswitch_ = true;
    double lfoPrevA_ = 0, lfoNextA_ = 0, lfoPrevB_ = 0, lfoNextB_ = 0;
    double outDc_ = 0.0;
};

} // namespace dsp::circuits::preamps
