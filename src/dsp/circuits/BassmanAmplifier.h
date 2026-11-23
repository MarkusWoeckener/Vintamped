#pragma once
#include "preamps/BassmanPreamp.h"
#include "poweramps/BassmanOutputStage.h"
#include "poweramps/BassmanPowerSupply.h"
#include "dsp/speaker/BassmanSpeakerLoad.h"
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace dsp::circuits {
// Complete Bassman electrical path. All stage/supply/speaker trials hold their
// stored energy fixed. Commit once after secondary feedback and supply closure.
// Remaining device/transformer/speaker parameter uncertainty is documented;
// connectivity alone is not a physical-accuracy percentage.
class BassmanAmplifier {
public:
    using Rails=poweramps::BassmanPowerSupply::Rails;
    void prepare(double rate)noexcept{
        output_.prepare(rate);supply_.prepare(rate);speaker_.prepare(rate);
        // Modern Jensen P10Q published small-signal proxy, not measured vintage
        // curves. Undocumented nonlinear and thermal coefficients are neutral.
        speaker_.setParameters({5.57f,.00052f,6.07f,.0197f,1.117239927f,6289.308176f,
                                0.f,0.f,0.f,0.f,1.f,0.f,0.f});
        reset();
    }
    void setIntegrationRate(double rate)noexcept{loadStreak_=0;output_.setIntegrationRate(rate);supply_.setIntegrationRate(rate);speaker_.setIntegrationRate(rate);}
    void reset()noexcept{
        previousInput_=0;adaptive_={};
        if(powerOn_)supply_.reset({432,430,385,325,-48,432},.014);else supply_.reset();output_.reset();speaker_.reset();
        const auto warm=supply_.getRails();output_.initializeCapacitances(warm.plate,warm.screen,warm.bias);
        secondary_=previousSecondary_=0;lastLoads_={.06,.005,.004,.006,0};previousLoads_=lastLoads_;prev2Loads_=lastLoads_;loadStreak_=0;switchDirty_=false;feedbackSlope_=.2;failures_=0;iterations_=0;fallbackCount_=0;jointFallbacks_=0;converged_=true;
    }
    void setSwitches(bool power,bool play,int ground)noexcept{
        if(power!=powerOn_||play!=playOn_||ground!=groundPos_){loadStreak_=0;switchDirty_=true;powerOn_=power;playOn_=play;groundPos_=ground;}
        supply_.setSwitches(power,play,ground);
    }
    float processSampleNested(float input,float presence,preamps::BassmanPreamp& preamp)noexcept{
        const auto committedLoads=lastLoads_;
        const poweramps::BassmanPowerSupply::Loads predictedLoads{
            std::max(0.,2*lastLoads_.plate-previousLoads_.plate),
            std::max(0.,2*lastLoads_.screen-previousLoads_.screen),
            std::max(0.,2*lastLoads_.phaseInverter-previousLoads_.phaseInverter),
            std::max(0.,2*lastLoads_.preamp-previousLoads_.preamp),
            2*lastLoads_.bias-previousLoads_.bias};
        // Only an initial guess: all current/rail equations still meet their
        // original residual limits before any stored energy is committed.
        auto rails=supply_.solveTrial(predictedLoads);
        double secondary=secondary_+std::clamp(secondary_-previousSecondary_,-2.,2.),oldX=0,oldF=0;
        converged_=false;
        // A 4V Newton step forced slow bracket searches on valid inductive
        // flyback. These are search bounds only; final KCL/rail gates are unchanged.
        for(iterations_=0;iterations_<32;++iterations_){
            const auto drive=preamp.solveCoupledTrial(input,secondary,presence,rails.preamp,rails.phaseInverter,rails.bias);
            const auto out=output_.solveAtSecondary(drive.vG1,drive.vG2,rails.plate,rails.screen,speaker_,preamp.getCoupledNetwork().getSecondaryCurrent(),secondary);
            lastLoads_={out.plateCurrent,out.screenCurrent,preamp.getPISupplyCurrent(),preamp.getPreampSupplyCurrent(),preamp.getBiasSupplyCurrent(rails.bias)};
            const auto next=supply_.solveTrial(lastLoads_);
            const double f=output_.signedSecondaryResidual();currentResidual_=std::abs(f);
            voltageResidual_=std::max({std::abs(next.plate-rails.plate),std::abs(next.screen-rails.screen),std::abs(next.phaseInverter-rails.phaseInverter),std::abs(next.preamp-rails.preamp),std::abs(next.bias-rails.bias)});
            if(voltageResidual_<1e-5&&currentResidual_<1e-7){converged_=preamp.couplingConverged()&&output_.converged()&&supply_.converged()&&speaker_.converged();secondary=out.secondary;break;}

            double step=-f/feedbackSlope_;
            if(iterations_>0&&std::abs(f-oldF)>1e-12&&std::abs(secondary-oldX)>1e-8){const double slope=(f-oldF)/(secondary-oldX);if(slope>.001&&slope<100){feedbackSlope_=slope;step=-f/slope;}}
            oldX=secondary;oldF=f;double candidate=secondary+std::clamp(step,-20.,20.);
            secondary=candidate;rails=next;
        }
        if(!converged_){
            ++fallbackCount_;
            closeBracketed(input,presence,preamp,output_.getResult().secondary,rails);
        }
        preamp.commitCoupled();output_.commit();speaker_.commit();supply_.commit();
        previousSecondary_=secondary_;secondary_=output_.getResult().secondary;
        previousLoads_=committedLoads;if(!converged_)++failures_;
        return float(secondary_);
    }
    struct AdaptiveStatistics {
        unsigned long long recoveredIntervals=0,rejectedAttempts=0,fatalIntervals=0,acceptedSubsteps=0;
        unsigned maxSubdivision=1,maxWorkSteps=1;
        std::array<unsigned long long,3> recoveriesByFactor{};
    };
    const AdaptiveStatistics& getAdaptiveStatistics()const noexcept{return adaptive_;}
    float processSample(float input,float presence,preamps::BassmanPreamp& preamp)noexcept{
        if(!preamp.getCoupledNetwork().matchesPresence(presence)) [[unlikely]] {
            const auto beforeAmp=*this;const auto beforePreamp=preamp;
            const float initialInput=previousInput_;
            const double normalRate=preamp.getIntegrationRate();
            float result=processSingleStep(input,presence,preamp);
            if(converged_){previousInput_=input;return result;}
            return retryAdaptive(beforeAmp,beforePreamp,initialInput,normalRate,input,presence,preamp);
        }
        const auto savedSupply=supply_.saveTrialState();
        const auto savedOutput=output_.saveTrialState();
        const auto savedSpeaker=speaker_.saveTrialState();
        const auto savedPreamp=preamp.saveTrialState();
        const auto savedLoads=lastLoads_;
        const auto savedPrevLoads=previousLoads_;
        const auto savedPrev2Loads=prev2Loads_;
        const uint8_t savedLoadStreak=loadStreak_;
        const bool savedSwitchDirty=switchDirty_;
        const double savedCurrentRes=currentResidual_,savedVoltageRes=voltageResidual_;
        const unsigned savedFailures=failures_;
        const int savedIterations=iterations_;
        const bool savedConverged=converged_;
        float result=processSingleStep(input,presence,preamp);
        if(converged_) [[likely]] {previousInput_=input;return result;}
        supply_.restoreTrialState(savedSupply);
        output_.restoreTrialState(savedOutput);
        speaker_.restoreTrialState(savedSpeaker);
        preamp.restoreTrialState(savedPreamp);
        lastLoads_=savedLoads;previousLoads_=savedPrevLoads;prev2Loads_=savedPrev2Loads;loadStreak_=savedLoadStreak;switchDirty_=savedSwitchDirty;
        currentResidual_=savedCurrentRes;voltageResidual_=savedVoltageRes;
        failures_=savedFailures;iterations_=savedIterations;converged_=savedConverged;
        const auto beforeAmp=*this;const auto beforePreamp=preamp;
        return retryAdaptive(beforeAmp,beforePreamp,previousInput_,preamp.getIntegrationRate(),input,presence,preamp);
    }
    float retryAdaptive(const BassmanAmplifier& beforeAmp,const preamps::BassmanPreamp& beforePreamp,
                        float initialInput,double normalRate,float input,float presence,preamps::BassmanPreamp& preamp)noexcept{
        float result=float(secondary_);
        unsigned rejected=1,workSteps=1;
        // Each attempt covers exactly the SAME complete interval. A rejected
        // attempt discards every partial physical commit, including mains time.
        for(unsigned divisions:{4u,16u,64u}){
            *this=beforeAmp;preamp=beforePreamp;
            setIntegrationRate(normalRate*divisions);preamp.setCoupledIntegrationRate(normalRate*divisions);
            bool accepted=true;
            for(unsigned part=1;part<=divisions;++part){
                const float subInput=float(double(initialInput)+(double(input)-initialInput)*part/divisions);
                ++workSteps;result=processSingleStep(subInput,presence,preamp);
                if(!converged_){accepted=false;break;}
            }
            if(accepted){
                // Retiming preserves endpoint voltage/current, charge and flux.
                setIntegrationRate(normalRate);preamp.setCoupledIntegrationRate(normalRate);
                preamp.invalidateDynamicPrediction();loadStreak_=0;
                previousInput_=input;
                ++adaptive_.recoveriesByFactor[divisions==4?0:divisions==16?1:2];
                adaptive_.maxWorkSteps=std::max(adaptive_.maxWorkSteps,workSteps);
                ++adaptive_.recoveredIntervals;adaptive_.rejectedAttempts+=rejected;
                adaptive_.acceptedSubsteps+=divisions;adaptive_.maxSubdivision=std::max(adaptive_.maxSubdivision,divisions);
                return result;
            }
            ++rejected;
        }
        *this=beforeAmp;preamp=beforePreamp;
        adaptive_.rejectedAttempts+=rejected;++adaptive_.fatalIntervals;adaptive_.maxWorkSteps=std::max(adaptive_.maxWorkSteps,workSteps);
        ++failures_;converged_=false;
        // Explicit fatal interval. No physical time or history was accepted.
        return float(secondary_);
    }
    float processSingleStep(float input,float presence,preamps::BassmanPreamp& preamp)noexcept{
        if(switchDirty_){preamp.invalidateDynamicPrediction();switchDirty_=false;}
        const auto committedLoads=lastLoads_;
        // Initial rail guess only; actual signed loads and all closure gates
        // below are unchanged, including after a variable-rate retry.
        poweramps::BassmanPowerSupply::Loads predictedLoads;
        if(loadStreak_>=2){
            predictedLoads={
                std::max(0.,3*lastLoads_.plate-3*previousLoads_.plate+prev2Loads_.plate),
                std::max(0.,3*lastLoads_.screen-3*previousLoads_.screen+prev2Loads_.screen),
                std::max(0.,3*lastLoads_.phaseInverter-3*previousLoads_.phaseInverter+prev2Loads_.phaseInverter),
                std::max(0.,3*lastLoads_.preamp-3*previousLoads_.preamp+prev2Loads_.preamp),
                3*lastLoads_.bias-3*previousLoads_.bias+prev2Loads_.bias};
        }else if(loadStreak_==1){
            predictedLoads={
                std::max(0.,2*lastLoads_.plate-previousLoads_.plate),
                std::max(0.,2*lastLoads_.screen-previousLoads_.screen),
                std::max(0.,2*lastLoads_.phaseInverter-previousLoads_.phaseInverter),
                std::max(0.,2*lastLoads_.preamp-previousLoads_.preamp),
                2*lastLoads_.bias-previousLoads_.bias};
        }else{
            predictedLoads=lastLoads_;
        }
        auto rails=supply_.solveTrial(predictedLoads);double secondary=secondary_;converged_=false;
        struct Callback {
            poweramps::BassmanOutputStage& output;speaker::BassmanSpeakerLoad& load;Rails rails;
            auto initial()const{return output.dynamicInitial();}
            auto operator()(const std::array<double,6>& state,const std::array<double,2>& plates,
                const std::array<double,2>& gc,const std::array<double,2>& hc,double bias,double nfb,double secondary){
                return output.evaluateDynamic(state,plates,gc,hc,bias,rails.plate,rails.screen,load,nfb,secondary);
            }
            auto residualOnly(const std::array<double,6>& state,const std::array<double,2>& plates,
                const std::array<double,2>& gc,const std::array<double,2>& hc,double bias,double nfb,double secondary){
                return output.evaluateDynamicResidual(state,plates,gc,hc,bias,rails.plate,rails.screen,load,nfb,secondary);
            }
        };
        for(iterations_=0;iterations_<12;++iterations_){
            Callback callback{output_,speaker_,rails};
            preamp.solveCoupledDynamicTrial(input,secondary,presence,callback,rails.preamp,rails.phaseInverter,rails.bias);
            if(!preamp.getCoupledNetwork().converged()){++failures_;lastLoads_=committedLoads;return float(secondary_);}
            const auto out=output_.getResult();
            lastLoads_={out.plateCurrent,out.screenCurrent,preamp.getPISupplyCurrent(),preamp.getPreampSupplyCurrent(),preamp.getBiasSupplyCurrent(rails.bias)};
            auto next=supply_.solveTrial(lastLoads_);currentResidual_=std::abs(output_.signedSecondaryResidual());
            voltageResidual_=std::max({std::abs(next.plate-rails.plate),std::abs(next.screen-rails.screen),std::abs(next.phaseInverter-rails.phaseInverter),std::abs(next.preamp-rails.preamp),std::abs(next.bias-rails.bias)});
            if(currentResidual_<1e-7&&voltageResidual_<1e-5&&preamp.couplingConverged()&&output_.converged()&&supply_.converged()&&speaker_.converged()){converged_=true;break;}
            rails=next;
        }
        if(!converged_){
            // Explicit failed sample: leave every physical history frozen.
            // Caller must stop/retry this sample; returning the prior value is
            // diagnostic containment, not an accepted audio fallback.
            ++failures_;lastLoads_=committedLoads;return float(secondary_);
        }
        preamp.commitCoupled();output_.commit();speaker_.commit();supply_.commit();
        previousSecondary_=secondary_;secondary_=output_.getResult().secondary;prev2Loads_=previousLoads_;previousLoads_=committedLoads;loadStreak_=std::min<uint8_t>(2,uint8_t(loadStreak_+1));return float(secondary_);
    }
    unsigned getJointFallbacks()const noexcept{return 0;}
    const poweramps::BassmanPowerSupply& getSupply()const noexcept{return supply_;}
    const poweramps::BassmanOutputStage& getOutputStage()const noexcept{return output_;}
    const speaker::BassmanSpeakerLoad& getSpeaker()const noexcept{return speaker_;}
    bool converged()const noexcept{return converged_;}
    unsigned getFailures()const noexcept{return failures_;}
    unsigned getFallbackCount()const noexcept{return fallbackCount_;}
    int getIterations()const noexcept{return iterations_+1;}
    double getResidualVolts()const noexcept{return voltageResidual_;}
    double getResidualAmps()const noexcept{return currentResidual_;}
    double getSecondary()const noexcept{return secondary_;}
private:
    float previousInput_=0;AdaptiveStatistics adaptive_{};
    unsigned jointFallbacks_=0;
    struct ClosedTrial {double secondary=0,current=0;Rails rails{};bool valid=false;};
    // Secondary brackets are meaningful only after the supply rails have been
    // closed at each endpoint. All trials still share the same stored history.
    ClosedTrial closeRails(float input,float presence,preamps::BassmanPreamp& preamp,
                           double secondary,Rails rails)noexcept{
        bool valid=false;double current=0;
        for(int i=0;i<24;++i){
            const auto drive=preamp.solveCoupledTrial(input,secondary,presence,rails.preamp,rails.phaseInverter,rails.bias);
            const auto out=output_.solveAtSecondary(drive.vG1,drive.vG2,rails.plate,rails.screen,speaker_,preamp.getCoupledNetwork().getSecondaryCurrent(),secondary);
            lastLoads_={out.plateCurrent,out.screenCurrent,preamp.getPISupplyCurrent(),preamp.getPreampSupplyCurrent(),preamp.getBiasSupplyCurrent(rails.bias)};
            const auto next=supply_.solveTrial(lastLoads_);
            current=output_.signedSecondaryResidual();currentResidual_=std::abs(current);
            voltageResidual_=std::max({std::abs(next.plate-rails.plate),std::abs(next.screen-rails.screen),std::abs(next.phaseInverter-rails.phaseInverter),std::abs(next.preamp-rails.preamp),std::abs(next.bias-rails.bias)});
            rails=next;
            if(voltageResidual_<1e-7){valid=preamp.couplingConverged()&&output_.converged()&&supply_.converged()&&speaker_.converged();break;}
        }
        return {secondary,current,rails,valid};
    }
    void closeBracketed(float input,float presence,preamps::BassmanPreamp& preamp,
                        double secondary,Rails rails)noexcept{
        auto centre=closeRails(input,presence,preamp,secondary,rails),left=centre,right=centre,best=centre;
        // Leave margin for the final mutually consistent rail reevaluation.
        // Final acceptance remains 1e-7 A; bracket trials solve tenfold tighter.
        bool bracket=false;
        if(!(centre.valid&&std::abs(centre.current)<1e-8)){
            double radius=.01;
            // Opening a contact with retained speaker/winding flux can require a large
            // flyback voltage. Do not turn the
            // search radius into an undocumented voltage clamp.
            for(int search=0;search<24;++search,radius*=2){
                auto nextLeft=closeRails(input,presence,preamp,secondary-radius,left.rails);
                auto nextRight=closeRails(input,presence,preamp,secondary+radius,right.rails);
                if(nextLeft.valid&&std::abs(nextLeft.current)<std::abs(best.current))best=nextLeft;
                if(nextRight.valid&&std::abs(nextRight.current)<std::abs(best.current))best=nextRight;
                const bool lower=nextLeft.valid&&left.valid&&nextLeft.current*left.current<=0;
                const bool upper=nextRight.valid&&right.valid&&nextRight.current*right.current<=0;
                if(lower){right=left;left=nextLeft;bracket=true;break;}
                if(upper){left=right;right=nextRight;bracket=true;break;}
                left=nextLeft;right=nextRight;
            }
            if(bracket)for(int i=0;i<48;++i){
                ++iterations_;
                const double width=right.secondary-left.secondary;
                double candidate=left.secondary-left.current*width/(right.current-left.current);
                if(!std::isfinite(candidate)||candidate<=left.secondary+.1*width||candidate>=right.secondary-.1*width)
                    candidate=.5*(left.secondary+right.secondary);
                auto trial=closeRails(input,presence,preamp,candidate,best.rails);
                if(trial.valid&&std::abs(trial.current)<std::abs(best.current))best=trial;
                if(trial.valid&&std::abs(trial.current)<1e-8){best=trial;break;}
                if(!trial.valid)break;
                if((trial.current>0)==(left.current>0))left=trial;else right=trial;
            }
        }
        // The last evaluated bracket endpoint need not be the chosen solution.
        // Restore one consistent accepted trial before the single commit below.
        const auto final=closeRails(input,presence,preamp,best.secondary,best.rails);
        converged_=final.valid&&std::abs(final.current)<1e-7&&voltageResidual_<1e-5;
        if(bracket){const double width=right.secondary-left.secondary;
            if(width>1e-10){double slope=(right.current-left.current)/width;if(slope>.001&&slope<100)feedbackSlope_=slope;}}
    }
    poweramps::BassmanPowerSupply supply_;
    poweramps::BassmanOutputStage output_;
    speaker::BassmanSpeakerLoad speaker_;
    poweramps::BassmanPowerSupply::Loads lastLoads_{.06,.005,.004,.006,0};
    poweramps::BassmanPowerSupply::Loads previousLoads_{.06,.005,.004,.006,0};
    poweramps::BassmanPowerSupply::Loads prev2Loads_{.06,.005,.004,.006,0};
    double secondary_=0,previousSecondary_=0,feedbackSlope_=.2,voltageResidual_=0,currentResidual_=0;unsigned failures_=0,fallbackCount_=0;int iterations_=0;uint8_t loadStreak_=0;int groundPos_=1;bool converged_=true,powerOn_=true,playOn_=true,switchDirty_=false;
};
}
