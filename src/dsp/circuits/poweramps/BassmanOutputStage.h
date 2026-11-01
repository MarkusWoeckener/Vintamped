#pragma once
#include "dsp/wdf/TungSol5881Fast.h"
#include <algorithm>
#include <array>
#include <cmath>

namespace dsp::circuits::poweramps {
// Original45249 topology with Hammond1750K published small-signal proxy.
// Parameter provenance and limitations: docs/reference-data/bassman-transformer.
// Aggregate measured leakage is a differential equivalent at the secondary;
// individual winding leakage, capacitance, core loss and saturation are unknown.
class BassmanOutputStage {
public:
    struct Result {double secondary=0,plateCurrent=0,screenCurrent=0;
        std::array<double,2> plate{},screen{},ia{},is{};};
    static constexpr double halfTurnsRatio=22.360679774997896964;
    static constexpr double primaryHalfR=89.43/2,secondaryR=.180;
    static constexpr double magnetizingL=12.5/2000,leakageL=.00334/2000;
    void prepare(double rate){rate_=rate;wdf::TungSol5881Fast::prepare();reset();}
    void reset() noexcept {result_={};emf_=magCurrent_=windingCurrent_=leakVoltage_=0;
        trialE_=trialM_=trialI_=trialLeak_=0;residual_=secondaryResidual_=0;
        converged_=true;iterations_=0;pending_=false;}
    template<class Load>
    Result solveAtSecondary(double grid1,double grid2,double plateRail,double screenRail,
                           Load& load,double feedbackCurrent,double secondary) noexcept {
        const auto port=load.solveTrial(secondary); // already FOUR parallel drivers
        trialI_=port.current+feedbackCurrent;
        trialLeak_=(2*leakageL*rate_)*(trialI_-windingCurrent_)-leakVoltage_;
        trialE_=secondary+secondaryR*trialI_+trialLeak_;
        trialM_=magCurrent_+(trialE_+emf_)/(2*magnetizingL*rate_);
        result_.secondary=secondary;residual_=0;iterations_=0;
        const double grid[2]{grid1,grid2};
        for(int k=0;k<2;++k){
            const double source=plateRail+(k?1.:-1.)*halfTurnsRatio*trialE_;
            double plate=source-primaryHalfR*result_.ia[k];
            double screen=std::min(screenRail,result_.screen[k]>0?result_.screen[k]:screenRail);
            auto tube=wdf::TungSol5881Fast::evaluate(grid[k],plate,screen);
            for(int it=0;it<32;++it){
                ++iterations_;
                const double f=(plate-source)/primaryHalfR+tube.ia;
                const double g=(screen-screenRail)/470+tube.is;
                const double norm=std::max(std::abs(f),std::abs(g));
                if(norm<1e-12)break;
                const double a=1/primaryHalfR+tube.dIa_dVp,b=tube.dIa_dVs;
                const double c=tube.dIs_dVp,d=1./470+tube.dIs_dVs;
                const double det=a*d-b*c;
                if(!std::isfinite(det)||std::abs(det)<1e-20)break;
                const double dp=(-d*f+b*g)/det,ds=(c*f-a*g)/det;
                bool accepted=false;double scale=1;
                for(int line=0;line<12;++line){
                    const double p=plate+scale*dp,s=screen+scale*ds;
                    const auto t=wdf::TungSol5881Fast::evaluate(grid[k],p,s);
                    const double next=std::max(std::abs((p-source)/primaryHalfR+t.ia),std::abs((s-screenRail)/470+t.is));
                    if(next<norm){plate=p;screen=s;tube=t;accepted=true;break;}scale*=.5;
                }
                if(!accepted)break;
            }
            residual_=std::max({residual_,std::abs((plate-source)/primaryHalfR+tube.ia),std::abs((screen-screenRail)/470+tube.is)});
            result_.plate[k]=plate;result_.screen[k]=screen;result_.ia[k]=tube.ia;result_.is[k]=tube.is;
        }
        result_.plateCurrent=result_.ia[0]+result_.ia[1];result_.screenCurrent=result_.is[0]+result_.is[1];
        secondaryResidual_=trialI_+trialM_-halfTurnsRatio*(result_.ia[0]-result_.ia[1]);
        converged_=std::isfinite(residual_)&&residual_<1e-9;pending_=true;
        return result_;
    }
    void commit() noexcept {if(!pending_)return;emf_=trialE_;magCurrent_=trialM_;windingCurrent_=trialI_;leakVoltage_=trialLeak_;pending_=false;}
    const Result& getResult()const noexcept{return result_;}
    bool converged()const noexcept{return converged_;}
    double getResidualAmps()const noexcept{return residual_;}
    double signedSecondaryResidual()const noexcept{return secondaryResidual_;}
    int getIterations()const noexcept{return iterations_;}
    unsigned getFallbackCount()const noexcept{return 0;}
    unsigned getFallbackEvaluations()const noexcept{return 0;}
    double getEMF()const noexcept{return trialE_;}
    double getMagnetizingCurrent()const noexcept{return trialM_;}
    double getWindingCurrent()const noexcept{return trialI_;}
    double getLeakageVoltage()const noexcept{return trialLeak_;}
    double getCopperLoss()const noexcept{return primaryHalfR*(result_.ia[0]*result_.ia[0]+result_.ia[1]*result_.ia[1])+secondaryR*trialI_*trialI_;}
    double getEnergy()const noexcept{return .5*magnetizingL*magCurrent_*magCurrent_+.5*leakageL*windingCurrent_*windingCurrent_;}
    double getTrialEnergyChange()const noexcept{return .5*magnetizingL*(trialM_*trialM_-magCurrent_*magCurrent_)+.5*leakageL*(trialI_*trialI_-windingCurrent_*windingCurrent_);}
    double getTrialReactiveWork()const noexcept{return ((trialE_+emf_)*(trialM_+magCurrent_)+(trialLeak_+leakVoltage_)*(trialI_+windingCurrent_))/(4*rate_);}
private:
    Result result_{};
    double rate_=192000,emf_=0,magCurrent_=0,windingCurrent_=0,leakVoltage_=0;
    double trialE_=0,trialM_=0,trialI_=0,trialLeak_=0,residual_=0,secondaryResidual_=0;
    bool converged_=true,pending_=false;int iterations_=0;
};
}
