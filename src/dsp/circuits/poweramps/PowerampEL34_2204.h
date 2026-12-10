#pragma once

#include "PowerampBase.h"
#include "PowerampEL34.h"
#include "PhaseInverterBritLead.h"
#include "NFBNetworkBritLead.h"
#include "OutputTransformerFluxCore.h"
#include <algorithm>
#include <cmath>

namespace dsp::circuits::poweramps {

/**
 * @brief Marshall JCM800 Model 2204 50 W push-pull power amp (2x EL34).
 *
 * Reference chosen by Markus on 2026-12-08 for the JCM800 (issue #24). The
 * 2203 100 W stage (PowerampEL34) is kept unchanged.
 *
 * Sources (component values; see docs/brit-lead-2204-output-stage.md):
 *  [M89] Marshall, "2204 STD Output Stage & PSU", issue 1 19-5-88 CPV,
 *        issue 2 18-6-89 CPV (drtube.com/schematics/marshall/2204pwrm.gif),
 *        read 2026-12-08: V3 ECC83 LTP with R18 82k / R21 100k plates,
 *        R16 470, R20 10k tail, R17/R19 1M, C9 .022u, C15 .1u; C14/C16 .022u,
 *        C18 47p, R24/R25 220k grid leaks, R31/R32 5k6 stoppers, V4/V5 EL34
 *        (one per side), R33/R34 1k 5W screens; R22 100k from the 4 Ohm (Ye)
 *        tap, R23 4k7, C17 .1u, VR6 22k presence; R29 10k PI dropper;
 *        C22 and C23 50+50u either side of T3 choke; 4x 1N4007 rectifier;
 *        output TX 789-139; bias R26 56k / R27 15k / RV1 22k lin (adjustable,
 *        so the idle current, not a printed voltage, defines the bias).
 *        These are the same values as the 2203 drawing the existing PI/NFB
 *        model was built from. The drawing prints no DC voltages and no OT
 *        impedance.
 *  [AB]  ampbooks.com, "Marshall JCM800 Model 2204 Power Amp": 345-0-345 V
 *        PT, ~460 V plate B+, ~455 V after the choke, 1k screen resistors,
 *        3.2k plate-to-plate OT (800 Ohm per tube in class B), idle ~40 mA,
 *        about 60 V B+ sag at full power, 100 uF on each side of the choke,
 *        NFB from the 4 Ohm tap via 100k.
 *  [RR]  robrobinette.com, "How the Marshall Plexi, 2204 and JCM800 Amplifiers
 *        Work": 2204 = two EL34 (2203 adds two in parallel), 1k 5 W screen
 *        resistors, 100k NFB from the 4 Ohm tap, 22k presence pot, 4.7k,
 *        0.1 uF presence cap, 220k grid leaks.
 *  [HM]  Hammond 1750N (drop-in replacement for JMP/JCM800 50 W OT):
 *        3,200 Ohm CT primary, 4/8/16 Ohm secondary, 50 W 70 Hz - 15 kHz,
 *        primary inductance 18.3 H (1 kHz, 1 V OC), distortion < 1 % @ 70 Hz.
 *
 * Differences to the 2203 model:
 *  - One EL34 per push-pull side (stopper 5.6k and grid diode not paralleled).
 *  - OT primary Zaa = 3200 Ohm [AB][HM]: per-tube load 800 Ohm (Zaa / 4).
 *    Issue #24 said "about 3.4k"; both sources found give 3.2k.
 *  - Idle current 40 mA per tube [AB]. With the Mullard-table EL34 law (#8,
 *    Markus' choice) this needs Vg1 = -38.71 V; [AB] quotes about -40 V for
 *    40 mA on real curves, the table-anchored law runs hotter (see #8).
 *  - B+ sag of the 50 W supply: 60 V at full power [AB], first order with
 *    tau = R_source * C_reservoir (R_source = 60 V / full-power current rise,
 *    C = 100 uF [AB]). The 2203 model keeps its own 4 % stiff-supply sag.
 *
 * Output transformer: flux-dependent core saturation (#29,
 * OutputTransformerFluxCore) with Lp = 18.3 H and the knee placed at 1 %
 * core THD for 50 W at 70 Hz [HM]. Not sourced, carried over unchanged from
 * the 2203 model: 16 kHz leakage roll-off and the voice-coil loading factor
 * kLoadImpedance.
 *
 * Zero-Heap in audio path, inline, noexcept, C++20.
 */
class PowerampEL34_2204 {
public:
    // --- Schematic / reference constants (see header comment) ---
    static constexpr float kPrimaryImpedance = 3200.0f;   // Zaa [AB][HM]
    static constexpr float kRLTube = kPrimaryImpedance / 4.0f; // 800 Ohm per tube
    static constexpr int kTubesPerSide = 1;
    static constexpr float kNominalBPlus = 460.0f;        // plate node [AB]
    static constexpr float kScreenRailNominal = 455.0f;   // after choke [AB]
    static constexpr float kPhaseInverterRailNominal = 400.0f; // shared drawing, as 2203 model
    static constexpr float kIdleAnodeCurrentTarget = 0.040f;   // A per tube [AB]
    static constexpr float kVBias = -38.71f;              // gives 40.0 mA with the Mullard-table law
    static constexpr float kFullPowerSagVolts = 60.0f;    // [AB]
    static constexpr float kReservoirCapacitance = 100.0e-6f; // [AB]
    // Rise of total EL34 supply current (anode + screen, both tubes) above idle
    // at full output, measured on this model (tests/test_brit_lead_2204.cpp).
    static constexpr float kFullPowerCurrentRise = 0.180f;
    static constexpr float kSourceResistance = kFullPowerSagVolts / kFullPowerCurrentRise; // ~333 Ohm
    static constexpr float kSagTau = kSourceResistance * kReservoirCapacitance;          // ~33 ms
    // PowerSupplySag saturates its normalised demand at 1; normalising to twice
    // the full-power rise keeps the source-resistance law linear up to 2x.
    static constexpr float kSagHeadroom = 2.0f;
    // Output transformer core (#29): saturation depends on flux, i.e. on
    // voltage / frequency. The Hammond 1750N is rated 50 W from 70 Hz to
    // 15 kHz with < 1 % distortion at 70 Hz [HM]; in band the tube stage sets
    // the output power (cf. 50 W rating and ~57 W estimate [AB]).
    static constexpr double kPrimaryInductance = 18.3;     // H [HM], 1 kHz 1 V OC
    static constexpr double kRatedPower = 50.0;            // W [HM]
    static constexpr double kRatedDistortionFrequency = 70.0; // Hz [HM]
    static constexpr double kRatedCoreDistortion = 0.01;
    [[nodiscard]] static double coreKneeFluxLinkage() noexcept {
        return OutputTransformerFluxCore::kneeFromRating(kRatedPower, kRatedDistortionFrequency,
                                                         kPrimaryImpedance, kPrimaryInductance,
                                                         kRatedCoreDistortion);
    }

    PowerampEL34_2204() noexcept {
        phaseInverter_.configureOutputTubes(kTubesPerSide, kVBias);
        sag_.setNominalVoltage(kNominalBPlus);
        sag_.setMaxSagRatio(kSagHeadroom * kFullPowerSagVolts / kNominalBPlus);
        sag_.setTimeConstants(kSagTau, kSagTau);
        nfb_.setPresence(0.5f);
        nfb_.setResonance(0.0f); // stock 2204 has no resonance/depth control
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
        prevPIReturnCurrent_ = 0.0f;
        prevVnfb_ = 0.0f;
        const auto idle = solveIdle(kNominalBPlus, kScreenRailNominal);
        warmVAk1_ = warmVAk2_ = idle.vAk;
        warmVSk1_ = warmVSk2_ = idle.vSk;
        lastBranch1_ = lastBranch2_ = idle;
        cache1_ = {};
        cache2_ = {};
    }

    // --- Controls ---
    inline void setMaster(float master) noexcept { master_ = std::clamp(master, 0.0f, 1.0f); }
    inline void setPresence(float presence) noexcept {
        presence_ = std::clamp(presence, 0.0f, 1.0f);
        nfb_.setPresence(presence_);
    }
    inline void setResonance(float resonance) noexcept {
        resonance_ = std::clamp(resonance, 0.0f, 1.0f);
        nfb_.setResonance(resonance_);
    }
    inline void setFeedbackFactor(float factor) noexcept { nfb_.setFeedbackFactor(factor); }

    [[nodiscard]] inline float getMaster() const noexcept { return master_; }
    [[nodiscard]] inline float getPresence() const noexcept { return presence_; }
    [[nodiscard]] inline float getResonance() const noexcept { return resonance_; }
    [[nodiscard]] inline float getSupplyVoltage() const noexcept { return sag_.getSupplyVoltage(); }
    [[nodiscard]] inline float getSagVoltage() const noexcept { return sag_.getSagVoltage(); }

    /**
     * @brief Process one sample (Vin from the preamp master wiper).
     * @param vIn Input signal voltage.
     * @param backEMF Instantaneous voice-coil back-EMF (Volts).
     * @return Secondary terminal voltage across the 8 Ohm load (Volts).
     */
    [[nodiscard]] inline float processSample(float vIn, float backEMF = 0.0f) noexcept {
        const float vInputMaster = vIn * master_;

        const float vNfb = nfb_.processSample(prevSecOut_, prevPIReturnCurrent_, backEMF);
        prevVnfb_ = vNfb;

        const float vSupply = sag_.getSupplyVoltage();
        const float vSupplyPI = vSupply * (kPhaseInverterRailNominal / kNominalBPlus);
        const float vScreenRail = vSupply * (kScreenRailNominal / kNominalBPlus);

        const auto drive = phaseInverter_.processSample(vInputMaster, vNfb, vSupplyPI);
        prevPIReturnCurrent_ = phaseInverter_.getReturnCurrentToNodeF(vNfb);

        const auto b1 = PowerampEL34::solveBranchLoaded(drive.drivePos, vSupply, vScreenRail,
                                                        warmVAk1_, warmVSk1_, kRLTube, kVBias,
                                                        kTubesPerSide, false, &cache1_);
        const auto b2 = PowerampEL34::solveBranchLoaded(drive.driveNeg, vSupply, vScreenRail,
                                                        warmVAk2_, warmVSk2_, kRLTube, kVBias,
                                                        kTubesPerSide, false, &cache2_);
        warmVAk1_ = b1.vAk;
        warmVSk1_ = b1.vSk;
        warmVAk2_ = b2.vAk;
        warmVSk2_ = b2.vSk;
        lastBranch1_ = b1;
        lastBranch2_ = b2;

        const float totalCurrent = b1.iAnodeBranch + b2.iAnodeBranch + b1.iScreenBranch + b2.iScreenBranch;
        lastTotalCurrent_ = totalCurrent;
        const float currentDemand = std::max(0.0f, (totalCurrent - kIdleTotalCurrent) / (kSagHeadroom * kFullPowerCurrentRise));
        sag_.update(currentDemand);

        const float vThev = transformer_.processSample(b1.iAnodeBranch, b2.iAnodeBranch);
        const float vSec = vThev + kLoadImpedance * backEMF;
        prevSecOut_ = vSec;
        return vSec;
    }

    static constexpr float kLoadImpedance = 0.40f;
    [[nodiscard]] constexpr float getLoadImpedance() const noexcept { return kLoadImpedance; }

    /**
     * @brief Static idle operating point of one EL34 at the given rails (no drive).
     */
    [[nodiscard]] static inline EL34BranchResult solveIdle(float vSupply, float vScreenRail) noexcept {
        EL34BranchResult r = PowerampEL34::solveBranchLoaded(0.0f, vSupply, vScreenRail, vSupply - 30.0f,
                                                             vScreenRail - 5.0f, kRLTube, kVBias, kTubesPerSide);
        for (int i = 0; i < 8; ++i) {
            r = PowerampEL34::solveBranchLoaded(0.0f, vSupply, vScreenRail, r.vAk, r.vSk,
                                                kRLTube, kVBias, kTubesPerSide);
        }
        return r;
    }

    // Diagnostics / sub-component access
    [[nodiscard]] const PhaseInverterBritLead& getPhaseInverter() const noexcept { return phaseInverter_; }
    [[nodiscard]] const PowerSupplySag& getSag() const noexcept { return sag_; }
    [[nodiscard]] const OutputTransformerFluxCore& getTransformer() const noexcept { return transformer_; }
    [[nodiscard]] const NFBNetworkBritLead& getNFB() const noexcept { return nfb_; }
    [[nodiscard]] NFBNetworkBritLead& getNFB() noexcept { return nfb_; }
    [[nodiscard]] inline float getVnfb() const noexcept { return prevVnfb_; }
    [[nodiscard]] const EL34BranchResult& getLastBranch1() const noexcept { return lastBranch1_; }
    [[nodiscard]] const EL34BranchResult& getLastBranch2() const noexcept { return lastBranch2_; }
    [[nodiscard]] inline float getLastTotalCurrent() const noexcept { return lastTotalCurrent_; }

private:
    // Idle anode + screen current of both tubes at nominal rails (2 x (40.0 + 5.96) mA).
    static constexpr float kIdleTotalCurrent = 2.0f * (0.04000f + 0.00596f);

    double sampleRate_ = 48000.0;
    float master_ = 1.0f;
    float presence_ = 0.5f;
    float resonance_ = 0.0f;
    float prevSecOut_ = 0.0f;
    float prevPIReturnCurrent_ = 0.0f;
    float prevVnfb_ = 0.0f;
    float lastTotalCurrent_ = 0.0f;

    float warmVAk1_ = 428.0f;
    float warmVSk1_ = 449.0f;
    float warmVAk2_ = 428.0f;
    float warmVSk2_ = 449.0f;
    EL34BranchResult lastBranch1_{};
    EL34BranchResult lastBranch2_{};
    PowerampEL34::EL34BranchCache cache1_{};
    PowerampEL34::EL34BranchCache cache2_{};

    PhaseInverterBritLead phaseInverter_;
    PowerSupplySag sag_{kNominalBPlus, kSagHeadroom * kFullPowerSagVolts / kNominalBPlus, kSagTau, kSagTau};
    OutputTransformerFluxCore transformer_{kPrimaryImpedance, 8.0f, kPrimaryInductance, coreKneeFluxLinkage()};
    NFBNetworkBritLead nfb_;
};

} // namespace dsp::circuits::poweramps
