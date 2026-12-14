#pragma once

#include "TriodeNodalNetwork.h"
#include "dsp/circuits/pedals/PotTaper.h"
#include "dsp/wdf/Triode12AX7.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace dsp::circuits::preamps {

/**
 * @brief Brit EL34 preamp: V1 (both channels), volume/mixer network, V2a, V2b cathode
 *        follower and tone stack, solved as one nodal network with four triodes.
 *
 * Source: Unicord drawings 70-6-11 ("Marshall 1959", July 70) and 70-19-11 ("Marshall 1987",
 * July 70), drtube.com/schematics/marshall/1959u.gif and 1987u.gif (URL + SHA-256 in
 * docs/reference-data/third-party-sources.md). Both drawings print the same preamp; the only
 * difference is the Normal cathode capacitor (250 uF on the 1959, 320 uF on the 1987).
 *
 *   High Treble channel: 68k / 68k grid feed, V1 triode with 100k plate, 2.7k || 0.68 uF
 *   cathode, 0.0022 uF coupling capacitor, LOUDNESS I 1M with 0.005 uF from its top to its
 *   wiper, wiper -> 470k || 500 pF -> V2a grid.
 *   Normal channel: 68k / 68k, 100k plate, 820 || 250 uF (1987: 320 uF) cathode, 0.022 uF,
 *   LOUDNESS II 1M, wiper -> 470k -> V2a grid.
 *   V2a: 100k plate, 820 || 0.68 uF cathode (the drawings print "820 (1K)"; 820 is used).
 *   V2b: cathode follower, grid on the V2a plate, anode on the V2 supply node, 100k to ground.
 *   Tone stack: 500 pF treble capacitor, 250k TREBLE, 33k slope, 0.022 uF to the treble pot
 *   bottom, BASS 1M as a variable resistor, MIDDLE 25k with the second 0.022 uF on its wiper
 *   (as drawn). The TREBLE wiper drives the phase inverter (.022 uF into 1M).
 *   Supply: V1 and V2 nodes with 50 uF each, 10k 1 W between them and 10k from the phase
 *   inverter node, which the power amp supplies sample by sample (setRailVoltage()).
 *
 * Not printed on the drawings (assumptions):
 *   - Pot tapers: audio (log) for LOUDNESS I/II, TREBLE, BASS and MIDDLE.
 *   - Input jacks: input I of a channel feeds the grid through 68k || 68k (34k, gain 1),
 *     input II through the 68k / 68k divider (Thevenin 34k, gain 1/2), as on the Brit KT66.
 *     The 1M at the jack is part of the input coupling in RigManager.
 *   - The phase inverter input (.022 uF into 1M to the bootstrapped tail node) is modelled
 *     here as .022 uF into 1M to ground (slightly heavier than the real load).
 */
class BritEL34Preamp {
public:
    /// Input jacks, same order as the other dual-channel amps ("amp_input").
    enum class Input { TrebleHigh = 0, NormalHigh = 1, BothHigh = 2, TrebleLow = 3, NormalLow = 4 };

    static constexpr double kNominalRail = 380.0; // phase inverter node, replaced by setRailVoltage()

    BritEL34Preamp() noexcept : lut_(wdf::makeDataSheet12AX7Params()) { prepare(192000.0); }

    void prepare(double rate) noexcept {
        rate_ = std::max(1000.0, rate);
        reset(rail_);
    }

    /// Operating point at the given phase-inverter-node voltage.
    void reset(double rail) noexcept {
        rail_ = rail;
        build(true);
        net_.solveOperatingPoint(sources(0.0));
        build(false);
        outDc_ = net_.v(PIG);
    }
    void reset() noexcept { reset(rail_); }

    // --- Original controls (0..1 rotation) ---
    void setLoudness1(double x) noexcept { setControl(loud1_, x); }   // High Treble volume
    void setLoudness2(double x) noexcept { setControl(loud2_, x); }   // Normal volume
    void setTreble(double x) noexcept { setControl(treble_, x); }
    void setMiddle(double x) noexcept { setControl(middle_, x); }
    void setBass(double x) noexcept { setControl(bass_, x); }
    [[nodiscard]] double getLoudness1() const noexcept { return loud1_; }
    [[nodiscard]] double getLoudness2() const noexcept { return loud2_; }
    [[nodiscard]] double getTreble() const noexcept { return treble_; }
    [[nodiscard]] double getMiddle() const noexcept { return middle_; }
    [[nodiscard]] double getBass() const noexcept { return bass_; }

    void setInput(int i) noexcept { input_ = static_cast<Input>(std::clamp(i, 0, 4)); }
    [[nodiscard]] Input getInput() const noexcept { return input_; }

    /// Normal cathode capacitor: 250 uF (1959) or 320 uF (1987).
    void setNormalCathodeCapacitance(double c) noexcept {
        if (c == cNormalK_) return;
        cNormalK_ = c;
        net_.setCapacitance(kCapNormalK, c);
        build(false);
    }

    /// Phase inverter node voltage (V) for this sample; the preamp's own V2/V1 nodes hang
    /// off it through 10k / 50 uF sections.
    void setRailVoltage(double v) noexcept { rail_ = v; }
    /// Current drawn from the phase inverter node (A).
    [[nodiscard]] double supplyCurrent() const noexcept { return (rail_ - net_.v(V2S)) / 10.0e3; }

    /**
     * @param vIn voltage at the guitar jack after the input coupling (V)
     * @return AC voltage at the TREBLE wiper (phase inverter input), V
     */
    double processSample(double vIn) noexcept {
        net_.step(sources(vIn));
        return net_.v(TW) - outDc_;
    }

    // Diagnostics
    [[nodiscard]] double nodeVoltage(int n) const noexcept { return net_.v(n); }
    [[nodiscard]] bool lastConverged() const noexcept { return net_.lastConverged(); }
    [[nodiscard]] int lastIterations() const noexcept { return net_.lastIterations(); }
    [[nodiscard]] double v1TrebleGridCurrent() const noexcept { return net_.gridCurrent(0); }
    [[nodiscard]] double v2aGridCurrent() const noexcept { return net_.gridCurrent(2); }
    [[nodiscard]] double v2bGridCurrent() const noexcept { return net_.gridCurrent(3); }

    // Node indices (public for tests)
    enum Node : int {
        GB = 0, KB, PB,   // V1, High Treble channel
        GN, KN, PN,       // V1, Normal channel
        VB, WB, VN, WN,   // LOUDNESS I top / wiper, LOUDNESS II top / wiper
        G2, K2A, P2A,     // V2a (P2A is also the V2b grid)
        K2B,              // V2b cathode = tone stack input
        V2S, V1S,         // supply nodes
        TA, TW, TB, TS, TM, MW, // tone stack
        PIG,              // phase inverter grid (behind .022)
        kNodes
    };

private:
    static constexpr int kCapNormalK = 1;

    void setControl(double& slot, double x) noexcept {
        x = std::clamp(x, 0.0, 1.0);
        if (x == slot) return;
        slot = x;
        build(false);
    }

    static double sect(double r) noexcept { return std::max(r, 1.0); }

    void build(bool dc) noexcept {
        auto& n = net_;
        n.begin();
        using pedals::taper::audio;
        // V1, both channels
        n.resistor(GB, -1, 34.0e3);              // 68k || 68k (Norton input in b)
        n.resistor(GN, -1, 34.0e3);
        n.resistor(KB, -1, 2.7e3);
        n.resistor(KN, -1, 820.0);
        n.resistor(PB, V1S, 100.0e3);
        n.resistor(PN, V1S, 100.0e3);
        // LOUDNESS I (High Treble) and LOUDNESS II (Normal), 1M audio
        const double t1 = audio(loud1_), t2 = audio(loud2_);
        n.resistor(VB, WB, sect((1.0 - t1) * 1.0e6));
        n.resistor(WB, -1, sect(t1 * 1.0e6));
        n.resistor(VN, WN, sect((1.0 - t2) * 1.0e6));
        n.resistor(WN, -1, sect(t2 * 1.0e6));
        n.resistor(WB, G2, 470.0e3);
        n.resistor(WN, G2, 470.0e3);
        // V2a / V2b
        n.resistor(K2A, -1, 820.0);
        n.resistor(P2A, V2S, 100.0e3);
        n.resistor(K2B, -1, 100.0e3);
        // supply sections
        n.resistor(V2S, -1, 10.0e3);             // 10k from the PI node (Norton source in b)
        n.resistor(V2S, V1S, 10.0e3);
        // tone stack
        const double tt = audio(treble_), tb = audio(bass_), tm = audio(middle_);
        n.resistor(TA, TW, sect((1.0 - tt) * 250.0e3));
        n.resistor(TW, TB, sect(tt * 250.0e3));
        n.resistor(K2B, TS, 33.0e3);
        n.resistor(TB, TM, sect(tb * 1.0e6));
        n.resistor(TM, MW, sect((1.0 - tm) * 25.0e3));
        n.resistor(MW, -1, sect(tm * 25.0e3));
        n.resistor(PIG, -1, 1.0e6);
        // capacitors (index order is fixed: setCapacitance uses it)
        n.capacitor(KB, -1, 0.68e-6);            // 0
        n.capacitor(KN, -1, cNormalK_);          // 1 kCapNormalK
        n.capacitor(PB, VB, 0.0022e-6);          // 2
        n.capacitor(PN, VN, 0.022e-6);           // 3
        n.capacitor(VB, WB, 0.005e-6);           // 4 bright capacitor
        n.capacitor(WB, G2, 500.0e-12);          // 5 across the 470k mixer
        n.capacitor(K2A, -1, 0.68e-6);           // 6
        n.capacitor(V2S, -1, 50.0e-6);           // 7
        n.capacitor(V1S, -1, 50.0e-6);           // 8
        n.capacitor(K2B, TA, 500.0e-12);         // 9 treble capacitor
        n.capacitor(TS, TB, 0.022e-6);           // 10
        n.capacitor(TS, MW, 0.022e-6);           // 11
        n.capacitor(TW, PIG, 0.022e-6);          // 12 phase inverter input
        n.addTriode(GB, KB, PB, &lut_, 1000.0);
        n.addTriode(GN, KN, PN, &lut_, 1000.0);
        n.addTriode(G2, K2A, P2A, &lut_, 1000.0);
        n.addTriode(P2A, K2B, V2S, &lut_, 1000.0);
        n.finalize(rate_, dc);
    }

    std::array<double, kNodes> sources(double vIn) const noexcept {
        double vt = 0.0, vn = 0.0;
        switch (input_) {
            case Input::TrebleHigh: vt = vIn; break;
            case Input::NormalHigh: vn = vIn; break;
            case Input::BothHigh: vt = vn = vIn; break;
            case Input::TrebleLow: vt = 0.5 * vIn; break;
            case Input::NormalLow: vn = 0.5 * vIn; break;
        }
        std::array<double, kNodes> b{};
        b[GB] = vt / 34.0e3;
        b[GN] = vn / 34.0e3;
        b[V2S] = rail_ / 10.0e3;
        return b;
    }

    wdf::Triode2DLUT lut_;
    TriodeNodalNetwork<kNodes, 4, 13> net_;
    double rate_ = 192000.0;
    double rail_ = kNominalRail;
    double outDc_ = 0.0;
    double cNormalK_ = 250.0e-6;
    double loud1_ = 0.5, loud2_ = 0.0, treble_ = 0.5, middle_ = 0.5, bass_ = 0.5;
    Input input_ = Input::TrebleHigh;
};

} // namespace dsp::circuits::preamps
