#pragma once

#include "dsp/circuits/pedals/PotTaper.h"
#include "dsp/circuits/poweramps/SolidState25PowerSupply.h"
#include "dsp/circuits/reverb/SpringTank4AB3C1B.h"
#include "dsp/circuits/solidstate/OpAmpNetwork.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace dsp::circuits {

/**
 * @brief Solid State '85 1x10: the complete solid-state reverb combo after the factory drawing
 *        "SCHEMATIC-SIDEKICK-25-REVERB" (June 1985), issue #133.
 *
 * Signal path (part numbers of the drawing; values in docs/solid-state-25-reference.md):
 *  - Inputs: INPUT 1 through R1 || R2 (16.5k), INPUT 2 through the R2 / R1 divider (-6 dB),
 *    into R3 470k || C2 10p at IC1a (+).
 *  - IC1a, non-inverting: feedback T R4 / R5 (C3 across), tap to ground through R7, C5 and
 *    the GAIN rheostat R9. The VOLUME pot R8 has its wiper grounded: one side (R6, C4) is a
 *    second gain leg from IC1a (-), the other side shunts the output divider C6 / R10. Turning
 *    VOLUME up raises both the stage gain and the level at the divider. At high settings the
 *    op-amp clips at its supply swing.
 *  - IC2a: active EQ, R11 into (+), R12 || C7 feedback; the BASS / MIDDLE / TREBLE pots span
 *    (+) and (-), their wipers go to series resonators to ground: two gyrators (C8 + 2.7 H
 *    and C10 + 1.55 H, made by R16/R17/C9 and R18/R19/C11 with an op-amp follower) and
 *    C12 + R20.
 *  - Clipper: R21 1.5k and C13 into D3 / D4 (anti-parallel silicon) || R23 22k; R22 10k
 *    into the virtual ground of the presence stage; R56 feeds the reverb driver.
 *  - Presence stage (inverting): R22 and R69 (reverb return) in, feedback T R24 / R25
 *    (C14 across) with tap R26, C15 and the PRESENCE rheostat R27 to ground.
 *  - C16, R29, loop jacks (no plug), C17, MASTER R30, C18, R31 into the power amplifier.
 *  - Power amplifier: discrete, input pair to a quasi-complementary output, voltage gain
 *    1 + R44 / R37 = 48 above the C21 corner, C24 across R44. Modelled as one op-amp loop
 *    (gain-bandwidth far above the audio band) whose output swing follows the unregulated
 *    rails (SolidState25PowerSupply) minus the driver and output drops and the emitter
 *    resistor (R46 / R47 0.5 ohm) drop at the load current. The speaker is driven directly.
 *  - Reverb: IC driver (non-inverting, R58 18k || C33 / R57 1k + C32) with an inverting
 *    twin (R59 / R60): bridge drive through 2 x 135 ohm and C34 1u into the tank input coil;
 *    recovery op-amp (R65 10k || C36 / R66 4.7k), C37, R67, REVERB pot R68 (footswitch shorts
 *    its top), C38, R69 into the presence stage.
 *
 * Op-amps (M5218): ideal inside their linear range, output swing +/-13.5 V on the +/-15 V
 * preamp rails, slew rate 3 V/us (OpAmpNetwork).
 */
class SolidState25Amplifier {
public:
    using Supply = poweramps::SolidState25PowerSupply;

    void prepare(double rate) noexcept {
        rate_ = std::max(rate, 1000.0);
        T_ = 1.0 / rate_;
        supply_.prepare(rate_);
        buildTopology();
        decimation_ = rate_ >= 176400.0 ? 4 : rate_ >= 88200.0 ? 2 : 1;
        tank_.prepare(rate_ / decimation_);
        const double w = std::tan(3.141592653589793 * 6000.0 / rate_);
        const double n = 1.0 / (1.0 + 1.4142135623730951 * w + w * w);
        b0_ = w * w * n; a1_ = 2.0 * (w * w - 1.0) * n; a2_ = (1.0 - 1.4142135623730951 * w + w * w) * n;
        reset();
    }

    void reset() noexcept {
        supply_.reset();
        pre_.reset(); pres_.reset(); drv_.reset(); rec_.reset(); post_.reset();
        vD_ = vM3_ = vn3_ = 0.0;
        c13v_ = c13i_ = 0.0;
        coilI_ = coilVL_ = coilVC_ = 0.0;
        is_ = 0.0;
        tank_.reset();
        s1_ = s2_ = i1_ = i2_ = 0.0; accum_ = 0.0; count_ = 0;
        prevOut_ = currOut_ = 0.0; vTank_ = 0.0;
        // Settle the supply and the coupling capacitors at idle.
        for (int i = 0; i < static_cast<int>(0.25 * rate_); ++i) (void)processSample(0.0f, 0.0f);
        tank_.reset();
        prevOut_ = currOut_ = 0.0; vTank_ = 0.0;
    }

    // --- Front panel (0..1) ---
    void setVolume(double v) noexcept { setPot(volume_, v, pre_); }
    void setGain(double v) noexcept { setPot(gain_, v, pre_); }
    void setTreble(double v) noexcept { setPot(treble_, v, pre_); }
    void setMiddle(double v) noexcept { setPot(middle_, v, pre_); }
    void setBass(double v) noexcept { setPot(bass_, v, pre_); }
    void setPresence(double v) noexcept { setPot(presence_, v, pres_); }
    void setMaster(double v) noexcept { setPot(master_, v, post_); }
    void setReverb(double v) noexcept { setPot(reverb_, v, rec_); }
    /// Reverb footswitch jack: true = reverb on (no pedal, or pedal open).
    void setReverbPedal(bool on) noexcept { if (on != reverbOn_) { reverbOn_ = on; rec_.markDirty(); } }
    /// 0 = INPUT 1, 1 = INPUT 2.
    void setInputJack(int jack) noexcept { jack_ = std::clamp(jack, 0, 1); }
    void setSpeakerLoad(double re, double le) noexcept { re_ = std::max(re, 0.1); le_ = std::max(le, 0.0); }

    double getVolume() const noexcept { return volume_; }
    double getGain() const noexcept { return gain_; }
    double getTreble() const noexcept { return treble_; }
    double getMiddle() const noexcept { return middle_; }
    double getBass() const noexcept { return bass_; }
    double getPresence() const noexcept { return presence_; }
    double getMaster() const noexcept { return master_; }
    double getReverb() const noexcept { return reverb_; }
    bool getReverbPedal() const noexcept { return reverbOn_; }

    /**
     * @param input   input-jack voltage (V)
     * @param backEMF speaker motional EMF (V) from the plugin's speaker model
     * @return speaker terminal voltage (V)
     */
    float processSample(float input, float backEMF) noexcept {
        rebuildIfDirty();
        supply_.processSample(std::max(is_, 0.0), std::max(-is_, 0.0));

        // 1. Reverb return: tank output (from earlier drive) through the recovery stage.
        vTank_ = kPanSensitivity * tankOutput();
        rec_.clear();
        rec_.inject(E_P, kGBig * vTank_);
        rec_.solve();
        vn3_ = rec_.node(E_N3);

        // 2. Input, gain stage and EQ.
        pre_.clear();
        const double vth = (jack_ == 0 ? 1.0 : 0.5) * static_cast<double>(input);
        pre_.inject(A_IN, vth / kRsource);
        pre_.solve();
        const double o2 = pre_.node(A_O2);

        // 3. Clipper node D (one scalar Newton): O2 -R21- m -C13- D, D: R23, R22 to IC (-), diodes.
        solveClipper(o2);

        // 4. Presence stage: R22 from D, R69 from the reverb return into IC (-).
        pres_.clear();
        pres_.inject(C_M, vD_ / kR22 + vn3_ / kR69);
        pres_.solve();
        vM3_ = pres_.node(C_M);
        const double o3 = pres_.node(C_O);

        // 5. Reverb driver from D, bridge drive of the tank input coil.
        drv_.clear();
        drv_.inject(D_P, kGBig * vD_);
        drv_.solve();
        const double oa = drv_.node(D_O);
        const double ob = std::clamp(-oa, -kSwing, kSwing);
        driveCoil(oa - ob);

        // 6. Loop, MASTER and the power amplifier into the speaker.
        auto& pa = post_.opAmp(0);
        pa.vPos = supply_.positiveRail() - kOutputDrop - kEmitterR * std::max(is_, 0.0);
        pa.vNeg = supply_.negativeRail() + kOutputDrop + kEmitterR * std::max(-is_, 0.0);
        post_.clear();
        post_.inject(F_S, kGBig * o3);
        post_.solve();
        const double vout = post_.node(F_X);
        // Voice coil: vout = Re is + Le dis/dt + emf (backward Euler on Le).
        const double fs = rate_;
        is_ = (vout - static_cast<double>(backEMF) + le_ * fs * is_) / (re_ + le_ * fs);
        return static_cast<float>(vout);
    }

    // --- Diagnostics ---
    enum PreNode { A_IN = 0, A_N1, A_O1, A_T, A_A7, A_B9, A_L8, A_D6, A_E6, A_X, A_P2, A_M2, A_O2,
                   A_WB, A_GB1, A_GB2, A_WM, A_GM1, A_GM2, A_WT, A_T20, A_N = 23 };
    double preNode(int n) const noexcept { return pre_.node(n); }
    double getClipperVoltage() const noexcept { return vD_; }
    double getPresenceOutput() const noexcept { return pres_.node(C_O); }
    double getDriverOutput() const noexcept { return drv_.node(D_O); }
    double getCoilCurrent() const noexcept { return coilI_; }
    double getTankOutput() const noexcept { return vTank_; }
    /// Stops the springs and the op-amp stages that drive them, which all rest at 0 V.
    void clearSprings() noexcept {
        pre_.reset(); pres_.reset(); drv_.reset(); rec_.reset();
        vD_ = vM3_ = vn3_ = 0.0;
        c13v_ = c13i_ = 0.0;
        tank_.reset();
        coilI_ = coilVL_ = coilVC_ = 0.0;
        s1_ = s2_ = i1_ = i2_ = 0.0; accum_ = 0.0;
        prevOut_ = currOut_ = 0.0; vTank_ = 0.0;
    }
    double getReturnVoltage() const noexcept { return vn3_; }
    double getPowerAmpInput() const noexcept { return post_.node(F_PIN); }
    double getOutput() const noexcept { return post_.node(F_X); }
    double getSpeakerCurrent() const noexcept { return is_; }
    const Supply& getSupply() const noexcept { return supply_; }
    Supply& getSupplyMutable() noexcept { return supply_; }
    int preampClipState(int k) const noexcept { return pre_.state(k); }
    int powerClipState() const noexcept { return post_.state(0); }

    // Values of the drawing used by the tests.
    static constexpr double kRsource = 16.5e3;   // R1 || R2
    static constexpr double kSwing = 13.5;       // M5218 on +/-15 V
    // Output of the SR01542C pan relative to the 4AB3C1B proxy tank (0.232 V/A). The pan is
    // not documented; the factor is fitted so that REVERB at 10 returns the tail about as loud
    // as the dry signal, as the summing network implies (R22 = R69 = 10k after a recovery
    // stage of only 3.1x). docs/solid-state-25-reference.md.
    static constexpr double kPanSensitivity = 45.0;
    static constexpr double kOutputDrop = 1.65;  // driver saturation + two base-emitter drops
    static constexpr double kEmitterR = 0.5;     // R46 / R47
    static constexpr double kR22 = 10.0e3, kR69 = 10.0e3;

private:
    static constexpr double kGBig = 1.0;          // source conductance of driven nodes (S)
    static constexpr double kSlew = 3.0e6;        // M5218, 3 V/us
    static constexpr double kPowerSlew = 5.0e6;   // input-pair tail 1.4 mA into C22 270p
    // DS442 small-signal silicon diode, 1N4148 parameters.
    static constexpr double kIs = 2.52e-9, kNVt = 1.752 * 0.025852;

    enum { C_M = 0, C_O, C_T, C_U, C_P };
    enum { D_P = 0, D_M, D_Q, D_O };
    enum { E_P = 0, E_M, E_O, E_N1, E_T, E_W, E_N3 };
    enum { F_S = 0, F_N1, F_M1, F_W, F_Q, F_PIN, F_F, F_H, F_X };

    solidstate::OpAmpNetwork<23, 2> pre_;
    solidstate::OpAmpNetwork<6, 1> pres_;
    solidstate::OpAmpNetwork<5, 1> drv_;
    solidstate::OpAmpNetwork<8, 1> rec_;
    solidstate::OpAmpNetwork<10, 1> post_;
    Supply supply_;
    reverb::SpringTank4AB3C1B tank_;

    double rate_ = 192000.0, T_ = 1.0 / 192000.0;
    double volume_ = 0.5, gain_ = 0.5, treble_ = 0.5, middle_ = 0.5, bass_ = 0.5;
    double presence_ = 0.5, master_ = 0.5, reverb_ = 0.25;
    bool reverbOn_ = true;
    int jack_ = 0;
    double re_ = 6.7, le_ = 0.53e-3, is_ = 0.0;
    double vD_ = 0.0, vM3_ = 0.0, vn3_ = 0.0, c13v_ = 0.0, c13i_ = 0.0;
    double coilI_ = 0.0, coilVL_ = 0.0, coilVC_ = 0.0;
    int decimation_ = 1, count_ = 0;
    double b0_ = 1.0, a1_ = 0.0, a2_ = 0.0, s1_ = 0.0, s2_ = 0.0, i1_ = 0.0, i2_ = 0.0, accum_ = 0.0;
    double prevOut_ = 0.0, currOut_ = 0.0, vTank_ = 0.0;

    template <class Net>
    void setPot(double& slot, double v, Net& net) noexcept {
        v = std::clamp(v, 0.0, 1.0);
        if (v == slot) return;
        slot = v;
        net.markDirty();
    }

    static double part(double r, double frac) noexcept { return std::max(r * frac, 1.0); }

    void buildTopology() noexcept {
        pre_ = {}; pres_ = {}; drv_ = {}; rec_ = {}; post_ = {};
        pre_.prepare(rate_); pres_.prepare(rate_); drv_.prepare(rate_); rec_.prepare(rate_); post_.prepare(rate_);
        // Network A: input, IC1a, volume/gain, IC2a EQ.
        pre_.addCap(A_IN, -1, 10.0e-12);       // C2
        pre_.addCap(A_N1, A_O1, 33.0e-12);     // C3
        pre_.addCap(A_A7, A_B9, 4.7e-6);       // C5
        pre_.addCap(A_D6, A_L8, 10.0e-6);      // C4
        pre_.addCap(A_O1, A_E6, 10.0e-6);      // C6
        pre_.addCap(A_M2, A_O2, 1.0e-9);       // C7
        pre_.addCap(A_WB, A_GB1, 10.0e-6);     // C8
        pre_.addCap(A_GB1, A_GB2, 0.1e-6);     // C9
        pre_.addCap(A_WM, A_GM1, 0.15e-6);     // C10
        pre_.addCap(A_GM1, A_GM2, 0.047e-6);   // C11
        pre_.addCap(A_WT, A_T20, 0.068e-6);    // C12
        pre_.setOpAmp(0, {A_IN, A_N1, A_O1, kSwing, -kSwing, kSlew});
        pre_.setOpAmp(1, {A_P2, A_M2, A_O2, kSwing, -kSwing, kSlew});
        // Network C: presence stage (IC (+) grounded).
        pres_.addCap(C_M, C_O, 100.0e-12);     // C14
        pres_.addCap(C_U, C_P, 0.022e-6);      // C15
        pres_.setOpAmp(0, {-1, C_M, C_O, kSwing, -kSwing, kSlew});
        // Network D: reverb driver.
        drv_.addCap(D_Q, -1, 3.3e-6);          // C32
        drv_.addCap(D_M, D_O, 1.0e-9);         // C33
        drv_.setOpAmp(0, {D_P, D_M, D_O, kSwing, -kSwing, kSlew});
        // Network E: reverb recovery and REVERB pot.
        rec_.addCap(E_M, E_O, 2.2e-9);         // C36
        rec_.addCap(E_O, E_N1, 1.0e-6);        // C37
        rec_.addCap(E_W, E_N3, 1.0e-6);        // C38
        rec_.setOpAmp(0, {E_P, E_M, E_O, kSwing, -kSwing, kSlew});
        // Network F: C16 .. MASTER .. power amplifier loop.
        post_.addCap(F_S, F_N1, 10.0e-6);      // C16
        post_.addCap(F_N1, F_M1, 1.0e-6);      // C17
        post_.addCap(F_W, F_Q, 1.0e-6);        // C18
        post_.addCap(F_PIN, -1, 100.0e-12);    // C19
        post_.addCap(F_X, F_F, 100.0e-12);     // C24
        post_.addCap(F_H, -1, 4.7e-6);         // C21
        post_.setOpAmp(0, {F_PIN, F_F, F_X, 26.0, -26.0, kPowerSlew});
        pre_.markDirty(); pres_.markDirty(); drv_.markDirty(); rec_.markDirty(); post_.markDirty();
        rebuildIfDirty();
    }

    void rebuildIfDirty() noexcept {
        using pedals::taper::audio;
        if (pre_.dirty()) {
            // Tapers (docs/solid-state-25-reference.md): "RA" on the drawing = reverse audio,
            // "L" = linear. The share measured from the knob-0 lug (wiper at rotation 0)
            // follows rA(x) = 1 - audio(1 - x): VOLUME from the X end, BASS / TREBLE from the
            // (+) (cut) end; the GAIN and PRESENCE rheostats keep the other part in circuit.
            auto rA = [](double x) { return 1.0 - audio(1.0 - x); };
            const double vol = rA(volume_);                 // X-to-wiper share of R8
            const double gainR = 10.0e3 * (1.0 - rA(gain_));
            const double b = rA(bass_), t = rA(treble_), m = middle_;
            pre_.rebuild([&](auto& G) {
                using Net = decltype(pre_);
                Net::stamp(G, A_IN, -1, 1.0 / kRsource + 1.0 / 470.0e3);   // source, R3
                Net::stamp(G, A_N1, A_T, 1.0 / 10.0e3);                     // R4
                Net::stamp(G, A_T, A_O1, 1.0 / 10.0e3);                     // R5
                Net::stamp(G, A_T, A_A7, 1.0 / 100.0);                      // R7
                Net::stamp(G, A_B9, -1, 1.0 / std::max(gainR, 1.0));       // R9 GAIN
                Net::stamp(G, A_N1, A_D6, 1.0 / 3.3e3);                     // R6
                Net::stamp(G, A_L8, -1, 1.0 / part(10.0e3, 1.0 - vol));    // R8, C4 side
                Net::stamp(G, A_X, -1, 1.0 / part(10.0e3, vol));           // R8, output side
                Net::stamp(G, A_E6, A_X, 1.0 / 1.0e3);                      // R10
                Net::stamp(G, A_X, A_P2, 1.0 / 6.8e3);                      // R11
                Net::stamp(G, A_M2, A_O2, 1.0 / 6.8e3);                     // R12
                // EQ pots: wiper share measured from the (+) (cut) end.
                Net::stamp(G, A_P2, A_WB, 1.0 / part(50.0e3, b));          // R13 BASS
                Net::stamp(G, A_WB, A_M2, 1.0 / part(50.0e3, 1.0 - b));
                Net::stamp(G, A_P2, A_WM, 1.0 / part(50.0e3, m));          // R14 MIDDLE
                Net::stamp(G, A_WM, A_M2, 1.0 / part(50.0e3, 1.0 - m));
                Net::stamp(G, A_P2, A_WT, 1.0 / part(50.0e3, t));          // R15 TREBLE
                Net::stamp(G, A_WT, A_M2, 1.0 / part(50.0e3, 1.0 - t));
                Net::stamp(G, A_T20, -1, 1.0 / 820.0);                      // R20
                // Gyrators: R16 / R18 from the resonator node to the follower output (= v(GB2)).
                G[A_GB1][A_GB1] += 1.0 / 1.0e3; G[A_GB1][A_GB2] -= 1.0 / 1.0e3;   // R16
                Net::stamp(G, A_GB2, -1, 1.0 / 27.0e3);                     // R17
                G[A_GM1][A_GM1] += 1.0 / 1.0e3; G[A_GM1][A_GM2] -= 1.0 / 1.0e3;   // R18
                Net::stamp(G, A_GM2, -1, 1.0 / 33.0e3);                     // R19
            });
        }
        if (pres_.dirty()) {
            const double rp = 50.0e3 * audio(1.0 - presence_);   // PRESENCE R27, reverse audio
            pres_.rebuild([&](auto& G) {
                using Net = decltype(pres_);
                Net::stamp(G, C_M, -1, 1.0 / kR22 + 1.0 / kR69);           // R22, R69 (sources)
                Net::stamp(G, C_M, C_T, 1.0 / 10.0e3);                      // R24
                Net::stamp(G, C_T, C_O, 1.0 / 10.0e3);                      // R25
                Net::stamp(G, C_T, C_U, 1.0 / 2.2e3);                       // R26
                Net::stamp(G, C_P, -1, 1.0 / std::max(rp, 1.0));            // R27 PRESENCE
            });
        }
        if (drv_.dirty()) {
            drv_.rebuild([&](auto& G) {
                using Net = decltype(drv_);
                Net::stamp(G, D_P, -1, kGBig);
                Net::stamp(G, D_M, D_Q, 1.0 / 1.0e3);                       // R57
                Net::stamp(G, D_M, D_O, 1.0 / 18.0e3);                      // R58
            });
        }
        if (rec_.dirty()) {
            const double r = reverb_;
            rec_.rebuild([&](auto& G) {
                using Net = decltype(rec_);
                Net::stamp(G, E_P, -1, kGBig);
                Net::stamp(G, E_M, -1, 1.0 / 4.7e3);                        // R66
                Net::stamp(G, E_M, E_O, 1.0 / 10.0e3);                      // R65
                Net::stamp(G, E_N1, E_T, 1.0 / 2.2e3);                      // R67
                Net::stamp(G, E_T, E_W, 1.0 / part(10.0e3, 1.0 - r));     // R68 REVERB
                Net::stamp(G, E_W, -1, 1.0 / part(10.0e3, r));
                if (!reverbOn_) Net::stamp(G, E_T, -1, 1.0e3);              // pedal shorts the pot top
                Net::stamp(G, E_N3, -1, 1.0 / kR69);                        // R69 to the virtual ground
            });
        }
        if (post_.dirty()) {
            const double m = master_;
            post_.rebuild([&](auto& G) {
                using Net = decltype(post_);
                Net::stamp(G, F_S, -1, kGBig);
                Net::stamp(G, F_N1, -1, 1.0 / 10.0e3);                      // R29
                Net::stamp(G, F_M1, F_W, 1.0 / part(50.0e3, 1.0 - m));     // R30 MASTER
                Net::stamp(G, F_W, -1, 1.0 / part(50.0e3, m));
                Net::stamp(G, F_Q, F_PIN, 1.0 / 5.6e3);                     // R31
                Net::stamp(G, F_PIN, -1, 1.0 / 47.0e3);                     // R32
                Net::stamp(G, F_X, F_F, 1.0 / 47.0e3);                      // R44
                Net::stamp(G, F_F, F_H, 1.0 / 1.0e3);                       // R37
            });
        }
    }

    void solveClipper(double o2) noexcept {
        constexpr double r21 = 1.5e3, r23 = 22.0e3;
        const double gc = 2.0 * 0.1e-6 / T_;                  // C13 trapezoidal
        const double jc = gc * c13v_ + c13i_;                  // i_C = gc (vm - vD) - jc
        // Series R21 + C13: i = (o2 - vD - jc / gc) / (r21 + 1 / gc)  ->  i = alpha - beta vD
        const double rs = r21 + 1.0 / gc;
        const double alpha = (o2 - jc / gc) / rs, beta = 1.0 / rs;
        const double gL = beta + 1.0 / r23 + 1.0 / kR22;
        double v = vD_;
        for (int it = 0; it < 30; ++it) {
            const double e1 = std::exp(std::clamp(v / kNVt, -80.0, 80.0));
            const double e2 = 1.0 / e1;
            const double id = kIs * (e1 - e2), gd = kIs * (e1 + e2) / kNVt;
            const double f = alpha + vM3_ / kR22 - gL * v - id;
            const double fp = -gL - gd;
            double dv = -f / fp;
            dv = std::clamp(dv, -0.1, 0.1);
            v += dv;
            if (std::abs(dv) < 1.0e-10) break;
        }
        vD_ = v;
        const double i = alpha - beta * v;
        const double vm = o2 - r21 * i;
        const double vc = vm - v;
        c13i_ = gc * (vc - c13v_) - c13i_;
        c13v_ = vc;
    }

    void driveCoil(double vd) noexcept {
        // 2 x (270 || 270) + input coil (type 4 input A: 0.81 ohm, 1.27 mH) + C34 1u.
        constexpr double rs = 270.0 + 0.81, L = 1.27e-3, C = 1.0e-6;
        const double zl = 2.0 * L / T_, zc = T_ / (2.0 * C);
        const double ip = coilI_;
        const double i = (vd + zl * ip + coilVL_ - coilVC_ - zc * ip) / (rs + zl + zc);
        coilVL_ = zl * (i - ip) - coilVL_;
        coilVC_ = coilVC_ + zc * (i + ip);
        coilI_ = i;
        // Tank input: anti-aliased, decimated to the tank rate.
        const double aa = b0_ * i + s1_;
        s1_ = 2.0 * b0_ * i - a1_ * aa + s2_;
        s2_ = b0_ * i - a2_ * aa;
        accum_ += aa;
        if (++count_ >= decimation_) {
            count_ = 0;
            prevOut_ = currOut_;
            currOut_ = tank_.process(static_cast<float>(accum_ / decimation_));
            accum_ = 0.0;
        }
    }

    double tankOutput() noexcept {
        double v = currOut_;
        if (decimation_ > 1) {
            const double frac = static_cast<double>(count_) / decimation_;
            const double lin = prevOut_ + frac * (currOut_ - prevOut_);
            const double y = b0_ * lin + i1_;
            i1_ = 2.0 * b0_ * lin - a1_ * y + i2_;
            i2_ = b0_ * lin - a2_ * y;
            v = y;
        }
        return v;
    }
};

} // namespace dsp::circuits
