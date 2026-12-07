#pragma once

#include "dsp/wdf/Triode12AX7.h"
#include "DualInputStage.h"
#include "BassmanV2PI.h"
#include "dsp/circuits/ToneStack.h"
#include <algorithm>
#include <cmath>

namespace dsp::circuits::preamps {

/**
 * @brief Fender 5F6-A Tweed Bassman Preamp (1959).
 *
 * Physical circuit topology (referenced from 5F6-A schematic):
 *  - V1 Input Stage: 12AY7 / 12AX7 (Ra = 100k, Rk = 820 Ohm || Ck = 250uF, Vb = 325V, Cout = 20nF).
 *  - 1M Volume Potentiometer with 100pF Bright Capacitor.
 *  - V2a Gain Stage: Ra = 100k, unbypassed Rk = 820 Ohm, Vb = 325V.
 *  - V2b DC-coupled Cathode Follower:
 *      - Grid connected directly to V2a plate (DC quiescent ~200V).
 *      - Physical grid conduction compression: when V2a plate swings positive (Vg > Vk),
 *        V2b draws grid current Ig through V2a Ra (100k), compressing and flattening
 *        the positive waveform peak (authentic Tweed dynamic compression).
 *      - Rk = 100k driving 5F6-A Tone Stack (56k slope, 250pF treble, 20nF bass, 20nF mid, 25k mid pot).
 *
 * Zero-Heap in audio path, noexcept, inline, C++20.
 */
class BassmanPreamp {
public:
    BassmanPreamp() noexcept {
        updateVolumeFilter();
        computeV2OperatingPoint();
    }

    void prepare(double sampleRate) noexcept {
        sampleRate_ = std::max(sampleRate, 1000.0);
        inputStage_.prepare(sampleRate_);
        toneStack_.prepare(sampleRate_);
        coupled_.prepare(sampleRate_);
        updateVolumeFilter();
        reset();
    }

    // Only the complete coupled Bassman path: the old unused tone-stack path
    // is not processed by this method and is not a second state to advance.
    void setCoupledIntegrationRate(double rate)noexcept{
        sampleRate_=std::max(1000.,rate);inputStage_.setIntegrationRate(sampleRate_);coupled_.setIntegrationRate(sampleRate_);
    }
    double getIntegrationRate()const noexcept{return sampleRate_;}
    void reset() noexcept {
        inputStage_.reset();
        toneStack_.reset();
        coupled_.reset();lastInputGridCurrent_=0;couplingConverged_=true;
        portResidual_=portVoltageResidual_=0;portIterations_=0;
        computeV2OperatingPoint();
    }

    // --- Controls ---
    void setNormalVolume(float v) noexcept { normalVolume_=std::clamp(v,0.0f,1.0f); updateVolumeFilter(); }
    void setInputChannel(int channel) noexcept { inputStage_.setInput(channel); }
    // Raw Thevenin source mode for the complete Bassman path. Callers must
    // bypass external input RC/divider processing while this mode is enabled.
    void enablePhysicalInput(double resistance,double capacitance=160e-12) noexcept { inputStage_.enablePhysicalInput(resistance,capacitance); }
    void disablePhysicalInput() noexcept { inputStage_.disablePhysicalInput(); }
    void setSourceResistance(double resistance) noexcept { inputStage_.setSourceResistance(resistance); }
    const DualInputStage& getInputStage()const noexcept { return inputStage_; }
    float getNormalVolume() const noexcept { return normalVolume_; }


    /**
     * @brief Set Preamp Volume / Gain [0.0 .. 1.0].
     */
    inline void setVolume(float volume) noexcept {
        volume_ = std::clamp(volume, 0.0f, 1.0f);
        updateVolumeFilter();
    }

    /**
     * @brief Enable or disable bright capacitor on volume control.
     */
    inline void setBright(bool bright) noexcept {
        bright_ = bright;
        inputStage_.setInput(bright ? 0 : 1);
    }

    /**
     * @brief Set Treble [0.0 .. 1.0].
     */
    inline void setTreble(float treble) noexcept {
        toneStack_.setTreble(treble);
        coupled_.setTreble(treble);
    }

    /**
     * @brief Set Middle [0.0 .. 1.0].
     */
    inline void setMiddle(float middle) noexcept {
        toneStack_.setMiddle(middle);
        coupled_.setMiddle(middle);
    }

    /**
     * @brief Set Bass [0.0 .. 1.0].
     */
    inline void setBass(float bass) noexcept {
        toneStack_.setBass(bass);
        coupled_.setBass(bass);
    }

    [[nodiscard]] inline float getVolume() const noexcept { return volume_; }
    [[nodiscard]] inline bool isBright() const noexcept { return bright_; }
    [[nodiscard]] inline float getTreble() const noexcept { return toneStack_.getTreble(); }
    [[nodiscard]] inline float getMiddle() const noexcept { return toneStack_.getMiddle(); }
    [[nodiscard]] inline float getBass() const noexcept { return toneStack_.getBass(); }

    // Diagnostic getters
    [[nodiscard]] inline float getV2aPlateVoltage() const noexcept { return vp2a_; }
    [[nodiscard]] inline float getV2bCathodeVoltage() const noexcept { return vk2b_; }
    [[nodiscard]] inline float getV2bGridCurrent() const noexcept { return ig2b_; }

    /**
     * @brief Process a single input sample (Vin in Volts).
     * @return Preamp output voltage in Volts.
     */
    [[nodiscard]] inline float processSample(float vIn) noexcept {
        const float vMix = inputStage_.processSample(vIn);

        // 3. V2a Gain Stage + V2b DC-coupled Cathode Follower with grid conduction compression
        const float vToneIn = processV2Pair(vMix);

        // 4. Classic 5F6-A Fender Tone Stack (56k slope, 250pF treble, 20nF bass, 20nF mid, 25k mid pot)
        const float vTone = toneStack_.processSample(vToneIn);

        return vTone;
    }

    // Productive full Bassman path. Both subnetworks keep capacitor histories
    // fixed while their nonlinear mixer/grid port is closed; commit once/sample.
    BassmanV2PI::DrivePair solveCoupledTrial(float input,double secondary,float presence,
            double preamp=325,double piSupply=385,double bias=-48) noexcept {
        inputStage_.setSupplyVoltage(preamp);
        coupled_.setPresence(presence);
        double current=lastInputGridCurrent_;
        BassmanV2PI::DrivePair drive{};couplingConverged_=false;
        for(portIterations_=0;portIterations_<12;++portIterations_){
            const double mix=inputStage_.solveTrial(input,current);
            // A nonpositive grid and zero previous load cannot conduct. This
            // exact branch avoids an unnecessary differential matrix solve.
            const double resistance=(mix>0||current>0)?inputStage_.mixerPortResistance():0;
            drive=coupled_.solveTrial({mix+resistance*current,resistance},secondary,preamp,piSupply,bias);
            const double next=coupled_.getInputCurrent();
            portResidual_=std::abs(next-current);
            portVoltageResidual_=std::abs(coupled_.getInputVoltage()-mix);
            if(portResidual_<1e-10&&portVoltageResidual_<1e-5){couplingConverged_=coupled_.converged()&&inputStage_.converged();current=next;break;}
            current=next;
        }
        lastInputGridCurrent_=current;

        const auto& nodes=coupled_.getNodes();vp2a_=float(nodes[1]);vk2b_=float(nodes[2]);
        const double vg=nodes[1]-nodes[2];ig2b_=float(vg>0?vg*vg/1000.:0);
        return drive;
    }
    template<class Callback>
    BassmanV2PI::DrivePair solveCoupledJointTrial(float input,double& secondary,float presence,Callback&& output,
            double preamp=325,double piSupply=385,double bias=-48) noexcept {
        inputStage_.setSupplyVoltage(preamp);
        coupled_.setPresence(presence);
        double current=lastInputGridCurrent_;
        BassmanV2PI::DrivePair drive{};couplingConverged_=false;
        for(portIterations_=0;portIterations_<1;++portIterations_){
            const double mix=inputStage_.solveTrial(input,current);
            // A nonpositive grid and zero previous load cannot conduct. This
            // exact branch avoids an unnecessary differential matrix solve.
            const double resistance=(mix>0||current>0)?inputStage_.mixerPortResistance():0;
            drive=coupled_.solveJointTrial({mix+resistance*current,resistance},secondary,output,preamp,piSupply,bias,32);
            const double next=coupled_.getInputCurrent();
            portResidual_=std::abs(next-current);
            portVoltageResidual_=std::abs(coupled_.getInputVoltage()-mix);
            if(portResidual_<1e-10&&portVoltageResidual_<1e-5){couplingConverged_=coupled_.converged()&&inputStage_.converged();current=next;break;}
            current=next;
        }
        lastInputGridCurrent_=current;

        const auto& nodes=coupled_.getNodes();vp2a_=float(nodes[1]);vk2b_=float(nodes[2]);
        const double vg=nodes[1]-nodes[2];ig2b_=float(vg>0?vg*vg/1000.:0);
        return drive;
    }
    template<class Callback>
    BassmanV2PI::DrivePair solveCoupledDynamicTrial(float input,double& secondary,float presence,Callback&& output,
            double preamp=325,double piSupply=385,double bias=-48) noexcept {
        inputStage_.setSupplyVoltage(preamp);
        coupled_.setPresence(presence);
        double current=lastInputGridCurrent_;
        BassmanV2PI::DrivePair drive{};couplingConverged_=false;
        for(portIterations_=0;portIterations_<1;++portIterations_){
            const double mix=inputStage_.solveTrial(input,current);
            // A nonpositive grid and zero previous load cannot conduct. This
            // exact branch avoids an unnecessary differential matrix solve.
            const double resistance=(mix>0||current>0)?inputStage_.mixerPortResistance():0;
            drive=coupled_.solveDynamicTrial({mix+resistance*current,resistance},secondary,output,preamp,piSupply,bias,24);
            const double next=coupled_.getInputCurrent();
            portResidual_=std::abs(next-current);
            portVoltageResidual_=std::abs(coupled_.getInputVoltage()-mix);
            if(portResidual_<1e-10&&portVoltageResidual_<1e-5){couplingConverged_=coupled_.converged()&&inputStage_.converged();current=next;break;}
            current=next;
        }
        lastInputGridCurrent_=current;

        const auto& nodes=coupled_.getNodes();vp2a_=float(nodes[1]);vk2b_=float(nodes[2]);
        const double vg=nodes[1]-nodes[2];ig2b_=float(vg>0?vg*vg/1000.:0);
        return drive;
    }
    void commitCoupled() noexcept { inputStage_.commit();coupled_.commit(); }
    void warmStartDynamicRails(double dPreamp,double dPI,double dBias,double dPlate,double dScreen) noexcept {
        coupled_.warmStartForRailDelta(dPreamp,dPI,dBias,dPlate,dScreen);
    }
    struct TrialState {
        DualInputStage::TrialState input{};
        BassmanV2PI::TrialState coupled{};
        double lastInputGridCurrent=0,portResidual=0,portVoltageResidual=0;
        float vp2a=0,vk2b=0,ig2b=0;
        int portIterations=0;
        bool couplingConverged=true;
    };
    TrialState saveTrialState() const noexcept {
        return {inputStage_.saveTrialState(),coupled_.saveTrialState(),lastInputGridCurrent_,
                portResidual_,portVoltageResidual_,vp2a_,vk2b_,ig2b_,portIterations_,couplingConverged_};
    }
    void restoreTrialState(const TrialState& s) noexcept {
        inputStage_.restoreTrialState(s.input);coupled_.restoreTrialState(s.coupled);
        lastInputGridCurrent_=s.lastInputGridCurrent;portResidual_=s.portResidual;
        portVoltageResidual_=s.portVoltageResidual;vp2a_=s.vp2a;vk2b_=s.vk2b;ig2b_=s.ig2b;
        portIterations_=s.portIterations;couplingConverged_=s.couplingConverged;
    }
    BassmanV2PI::DrivePair processCoupled(float input,float secondary,float presence) noexcept {
        const auto d=solveCoupledTrial(input,secondary,presence);commitCoupled();return d;
    }
    double getPreampSupplyCurrent()const noexcept {return inputStage_.getSupplyCurrent()+coupled_.getPreampSupplyCurrent();}
    double getPISupplyCurrent()const noexcept {return coupled_.getPISupplyCurrent();}
    double getBiasSupplyCurrent(double bias)const noexcept {const auto& n=coupled_.getNodes();return (2*bias-n[16]-n[17])/220000.;}
    const BassmanV2PI& getCoupledNetwork()const noexcept{return coupled_;}
    bool couplingConverged()const noexcept{return couplingConverged_;}
    int getPortIterations()const noexcept{return std::min(portIterations_+1,12);}
    double getPortCurrentResidual()const noexcept{return portResidual_;}
    double getPortVoltageResidual()const noexcept{return portVoltageResidual_;}

private:
    BassmanV2PI coupled_;
    double lastInputGridCurrent_=0,portResidual_=0,portVoltageResidual_=0;
    bool couplingConverged_=true;int portIterations_=0;
    void updateVolumeFilter() noexcept { inputStage_.setVolumes(volume_, normalVolume_); }

    /**
     * @brief Compute quiescent operating point for direct-coupled V2a plate - V2b grid pair.
     */
    void computeV2OperatingPoint() noexcept {
        float vk2a = 1.0f;
        float vp2a = 200.0f;
        float vk2b = 202.0f;

        constexpr float Ra = 100000.0f;
        constexpr float Rk2a = 820.0f;
        constexpr float Rk2b = 100000.0f;
        constexpr float Vb = 325.0f;
        constexpr float Rg0 = 1000.0f;

        for (int iter = 0; iter < 16; ++iter) {
            const float vgk2a = -vk2a;
            const float vpk2a = vp2a - vk2a;
            float ia2a = 0.0f, gm2a = 0.0f, gp2a = 0.0f;
            lut_.lookupIaAndDerivatives(vgk2a, vpk2a, ia2a, gm2a, gp2a);
            const float ig2a = wdf::Triode2DLUT::computeGridCurrent(vgk2a, Rg0);
            const float gg2a = wdf::Triode2DLUT::computeGridConductance(vgk2a, Rg0);

            const float vgk2b = vp2a - vk2b;
            const float vpk2b = Vb - vk2b;
            float ia2b = 0.0f, gm2b = 0.0f, gp2b = 0.0f;
            lut_.lookupIaAndDerivatives(vgk2b, vpk2b, ia2b, gm2b, gp2b);
            const float ig2b = wdf::Triode2DLUT::computeGridCurrent(vgk2b, Rg0);
            const float gg2b = wdf::Triode2DLUT::computeGridConductance(vgk2b, Rg0);

            const float F1 = vk2a - Rk2a * (ia2a + ig2a);
            const float F2 = vp2a - (Vb - Ra * (ia2a + ig2b));
            const float F3 = vk2b - Rk2b * (ia2b + ig2b);

            const float J11 = 1.0f + Rk2a * (gm2a + gp2a + gg2a);
            const float J12 = -Rk2a * gp2a;
            const float J21 = -Ra * (gm2a + gp2a);
            const float J22 = 1.0f + Ra * (gp2a + gg2b);
            const float J23 = -Ra * gg2b;
            const float J32 = -Rk2b * (gm2b + gg2b);
            const float J33 = 1.0f + Rk2b * (gm2b + gp2b + gg2b);

            const float invJ11 = 1.0f / J11;
            const float A = J22 - J21 * J12 * invJ11;
            const float B = J23;
            const float C = J32;
            const float D = J33;

            const float rhs2 = -F2 + (J21 * invJ11) * F1;
            const float rhs3 = -F3;

            const float det = A * D - B * C;
            const float invDet = (std::abs(det) > 1.0e-12f) ? (1.0f / det) : 1.0f;

            const float dvp2a = (rhs2 * D - B * rhs3) * invDet;
            const float dvk2b = (A * rhs3 - rhs2 * C) * invDet;
            const float dvk2a = (-F1 - J12 * dvp2a) * invJ11;

            vk2a += std::clamp(dvk2a, -5.0f, 5.0f);
            vp2a += std::clamp(dvp2a, -25.0f, 25.0f);
            vk2b += std::clamp(dvk2b, -25.0f, 25.0f);

            if (std::abs(dvk2b) < 1.0e-6f && std::abs(dvp2a) < 1.0e-6f) break;
        }

        vk2a_ = vk2a;
        vp2a_ = vp2a;
        vk2b_ = vk2b;
        vk2b0_ = vk2b;
        ig2b_ = 0.0f;
    }

    /**
     * @brief Process V2a Gain Stage direct-coupled to V2b Cathode Follower.
     * Large positive V2a excursions cause V2b grid conduction (Ig > 0),
     * pulling current through V2a Ra (100k) and strongly compressing the positive peak.
     */
    [[nodiscard]] inline float processV2Pair(float vIn) noexcept {
        float vk2a = vk2a_;
        float vp2a = vp2a_;
        float vk2b = vk2b_;

        constexpr float Ra = 100000.0f;
        constexpr float Rk2a = 820.0f;
        constexpr float Rk2b = 100000.0f;
        constexpr float Vb = 325.0f;
        constexpr float Rg0 = 1000.0f;

        float ig2bFinal = 0.0f;

        for (int iter = 0; iter < 4; ++iter) {
            const float vgk2a = vIn - vk2a;
            const float vpk2a = vp2a - vk2a;
            float ia2a = 0.0f, gm2a = 0.0f, gp2a = 0.0f;
            lut_.lookupIaAndDerivatives(vgk2a, vpk2a, ia2a, gm2a, gp2a);
            const float ig2a = wdf::Triode2DLUT::computeGridCurrent(vgk2a, Rg0);
            const float gg2a = wdf::Triode2DLUT::computeGridConductance(vgk2a, Rg0);

            const float vgk2b = vp2a - vk2b;
            const float vpk2b = Vb - vk2b;
            float ia2b = 0.0f, gm2b = 0.0f, gp2b = 0.0f;
            lut_.lookupIaAndDerivatives(vgk2b, vpk2b, ia2b, gm2b, gp2b);
            const float ig2b = wdf::Triode2DLUT::computeGridCurrent(vgk2b, Rg0);
            const float gg2b = wdf::Triode2DLUT::computeGridConductance(vgk2b, Rg0);
            ig2bFinal = ig2b;

            const float F1 = vk2a - Rk2a * (ia2a + ig2a);
            const float F2 = vp2a - (Vb - Ra * (ia2a + ig2b));
            const float F3 = vk2b - Rk2b * (ia2b + ig2b);

            const float J11 = 1.0f + Rk2a * (gm2a + gp2a + gg2a);
            const float J12 = -Rk2a * gp2a;
            const float J21 = -Ra * (gm2a + gp2a);
            const float J22 = 1.0f + Ra * (gp2a + gg2b);
            const float J23 = -Ra * gg2b;
            const float J32 = -Rk2b * (gm2b + gg2b);
            const float J33 = 1.0f + Rk2b * (gm2b + gp2b + gg2b);

            const float invJ11 = 1.0f / J11;
            const float A = J22 - J21 * J12 * invJ11;
            const float B = J23;
            const float C = J32;
            const float D = J33;

            const float rhs2 = -F2 + (J21 * invJ11) * F1;
            const float rhs3 = -F3;

            const float det = A * D - B * C;
            const float invDet = (std::abs(det) > 1.0e-12f) ? (1.0f / det) : 1.0f;

            const float dvp2a = (rhs2 * D - B * rhs3) * invDet;
            const float dvk2b = (A * rhs3 - rhs2 * C) * invDet;
            const float dvk2a = (-F1 - J12 * dvp2a) * invJ11;

            vk2a += std::clamp(dvk2a, -5.0f, 5.0f);
            vp2a += std::clamp(dvp2a, -25.0f, 25.0f);
            vk2b += std::clamp(dvk2b, -25.0f, 25.0f);

            if (std::abs(dvk2b) < 1.0e-4f && std::abs(dvp2a) < 1.0e-4f) break;
        }

        vk2a_ = vk2a;
        vp2a_ = vp2a;
        vk2b_ = vk2b;
        ig2b_ = ig2bFinal;

        // AC audio drive into 5F6-A Tone Stack
        return vk2b - vk2b0_;
    }

    double sampleRate_ = 48000.0;
    float volume_ = 0.6f;
    bool bright_ = true;

    float normalVolume_ = 0.0f;
    DualInputStage inputStage_{false};

    // Shared 12AX7 2D LUT
    wdf::Triode2DLUT lut_{wdf::makeGE12AX7Params()};

    // Dynamic states for V2a-V2b pair
    float vk2a_ = 1.0f;
    float vp2a_ = 200.0f;
    float vk2b_ = 202.0f;
    float vk2b0_ = 202.0f;
    float ig2b_ = 0.0f;

    // 5F6-A Tone Stack
    ToneStack toneStack_{ToneStackType::Fender};
};

} // namespace dsp::circuits::preamps

