#pragma once
#include "dsp/wdf/TungSol5881Fast.h"
#include <algorithm>
#include <array>
#include <cmath>

namespace dsp::circuits::poweramps {
// SCRATCH: 45249 topology with Hammond1750K measured small-signal proxy.
// Aggregate measured leakage is a differential equivalent at the secondary.
// Individual winding leakage and saturation are unknown; winding capacitance and core
// loss are documented estimates (#66).
class BassmanOutputStage {
public:
    struct Result {double secondary=0,plateCurrent=0,screenCurrent=0;
        std::array<double,2> plate{},screen{},ia{},is{};};
    static constexpr double halfTurnsRatio=22.360679774997896964;
    static constexpr double primaryHalfR=89.43/2,secondaryR=.180;
    static constexpr double magnetizingL=12.5/2000,leakageL=.00334/2000;
    // Primary parasitics (#66). Not published for the 45249 / 1750K: ESTIMATES, see
    // docs/bassman-ot-parasitics.md. Without them a cut-off push-pull pair leaves the
    // stored winding energy no path but the 9.5 pF tube capacitance, and the plates fly
    // back to +-10 kV under fuzz drive (no solution within the solver's search).
    //  - windingCapacitance: distributed primary self-capacitance, lumped per half from
    //    plate to the grounded core/frame.
    //  - coreLossResistance: core (eddy/hysteresis) loss as a plate-to-plate resistance
    //    across the full primary, i.e. in parallel with the magnetizing inductance.
    static constexpr double windingCapacitance=500e-12,coreLossResistance=100e3;
    static constexpr double coreLossG=4*halfTurnsRatio*halfTurnsRatio/coreLossResistance; // secondary-referred
    BassmanOutputStage() noexcept { updateRateConstants(); }
    void prepare(double rate){rate_=rate;wdf::TungSol5881Fast::prepare();updateRateConstants();reset();}
    void setIntegrationRate(double rate)noexcept{rate_=std::max(1000.,rate);updateRateConstants();updateCapHistories();}
    void reset() noexcept {capState_={};capTrial_={};dynamicPending_=false;primaryCurrent_={};result_={};emf_=magCurrent_=windingCurrent_=leakVoltage_=0;
        trialE_=trialM_=trialI_=trialLeak_=0;residual_=secondaryResidual_=0;
        converged_=true;iterations_=0;pending_=false;updateCapHistories();}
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
            primaryCurrent_[k]=tube.ia;result_.plate[k]=plate;result_.screen[k]=screen;result_.ia[k]=tube.ia;result_.is[k]=tube.is;
        }
        result_.plateCurrent=result_.ia[0]+result_.ia[1];result_.screenCurrent=result_.is[0]+result_.is[1];
        secondaryResidual_=trialI_+trialM_+coreLossG*trialE_-halfTurnsRatio*(result_.ia[0]-result_.ia[1]);
        converged_=std::isfinite(residual_)&&residual_<1e-9;pending_=true;
        return result_;
    }
    struct Derivatives {double secondary,grid1,grid2,feedback;};
    Derivatives getDerivatives()const noexcept{
        double gp[2]{},gm[2]{};for(int k=0;k<2;++k){const auto&t=solvedTubes_[k];
            const double d=1./470+t.dIs_dVs;
            const double p=t.dIa_dVp-t.dIa_dVs*t.dIs_dVp/d;
            const double g=t.dIa_dVg-t.dIa_dVs*t.dIs_dVg/d;
            gp[k]=p/(1+primaryHalfR*p);gm[k]=g/(1+primaryHalfR*p);}
        const double z=secondaryR+2*leakageL*rate_,m=1/(2*magnetizingL*rate_)+coreLossG;
        const double t=m+halfTurnsRatio*halfTurnsRatio*(gp[0]+gp[1]);
        return {loadConductance_+t*(1+z*loadConductance_),-halfTurnsRatio*gm[0],halfTurnsRatio*gm[1],1+z*t};
    }
    struct JointEquation {double residual,newtonResidual,dSecondary,dGrid1,dGrid2,dFeedback,powerResidual;bool ok;};
    void startJoint(double plateRail,double screenRail) noexcept {
        for(int k=0;k<2;++k){jointPower_[2*k]=result_.plate[k];jointPower_[2*k+1]=result_.screen[k];
            if(result_.plate[k]==0&&result_.screen[k]==0){jointPower_[2*k]=plateRail;jointPower_[2*k+1]=screenRail;}}
    }
    template<class Load>
    JointEquation evaluateJoint(double grid1,double grid2,double plateRail,double screenRail,
                                Load& load,double feedbackCurrent,double secondary) noexcept {
        const auto port=load.solveTrial(secondary);loadConductance_=port.conductance;
        trialI_=port.current+feedbackCurrent;
        trialLeak_=(2*leakageL*rate_)*(trialI_-windingCurrent_)-leakVoltage_;
        trialE_=secondary+secondaryR*trialI_+trialLeak_;
        trialM_=magCurrent_+(trialE_+emf_)/(2*magnetizingL*rate_);
        const double grid[2]{grid1,grid2};result_.secondary=secondary;residual_=0;
        double eliminated=0;bool valid=true;
        for(int k=0;k<2;++k){
            const double plate=jointPower_[2*k],screen=jointPower_[2*k+1];
            const auto tube=wdf::TungSol5881Fast::evaluate(grid[k],plate,screen);solvedTubes_[k]=tube;
            const double source=plateRail+(k?1.:-1.)*halfTurnsRatio*trialE_;
            const double rp=(plate-source)/primaryHalfR+tube.ia,rs=(screen-screenRail)/470+tube.is;
            jointResidual_[2*k]=rp;jointResidual_[2*k+1]=rs;
            const double a=1/primaryHalfR+tube.dIa_dVp,b=tube.dIa_dVs,c=tube.dIs_dVp,d=1./470+tube.dIs_dVs;
            const double det=a*d-b*c;valid=valid&&std::isfinite(det)&&std::abs(det)>1e-20;
            jointInverse_[k]={d/det,-b/det,-c/det,a/det};
            const double ep=(d*rp-b*rs)/det,es=(-c*rp+a*rs)/det;
            eliminated+=(k?1.:-1.)*halfTurnsRatio*(tube.dIa_dVp*ep+tube.dIa_dVs*es);
            primaryCurrent_[k]=tube.ia;result_.plate[k]=plate;result_.screen[k]=screen;result_.ia[k]=tube.ia;result_.is[k]=tube.is;
            residual_=std::max({residual_,std::abs(rp),std::abs(rs)});
        }
        result_.plateCurrent=result_.ia[0]+result_.ia[1];result_.screenCurrent=result_.is[0]+result_.is[1];
        secondaryResidual_=trialI_+trialM_+coreLossG*trialE_-halfTurnsRatio*(result_.ia[0]-result_.ia[1]);
        converged_=std::isfinite(residual_)&&residual_<1e-9;pending_=true;
        const auto d=getDerivatives();
        return {secondaryResidual_,secondaryResidual_-eliminated,d.secondary,d.grid1,d.grid2,d.feedback,residual_,valid&&std::isfinite(secondaryResidual_)};
    }
    void beginJointStep() noexcept {jointBase_=jointPower_;jointBaseResidual_=jointResidual_;jointBaseInverse_=jointInverse_;jointBaseTubes_=solvedTubes_;jointBaseLoadG_=loadConductance_;}
    void stepJoint(double dg1,double dg2,double dFeedback,double dSecondary,double scale) noexcept {
        const double z=secondaryR+2*leakageL*rate_;
        const double de=(1+z*jointBaseLoadG_)*dSecondary+z*dFeedback,grid[2]{dg1,dg2};
        for(int k=0;k<2;++k){const auto&t=jointBaseTubes_[k];const auto&m=jointBaseInverse_[k];
            const double rp=jointBaseResidual_[2*k]+t.dIa_dVg*grid[k]-(k?1.:-1.)*halfTurnsRatio*de/primaryHalfR;
            const double rs=jointBaseResidual_[2*k+1]+t.dIs_dVg*grid[k];
            jointPower_[2*k]=jointBase_[2*k]-scale*(m[0]*rp+m[1]*rs);
            jointPower_[2*k+1]=jointBase_[2*k+1]-scale*(m[2]*rp+m[3]*rs);
        }
    }
    // Tung-Sol6L6G nominal proxy: Cin and Cout exclude mutual Cgp.
    // Reduced AC-fixed-reference matrix; screen-capacitance partition unknown.
    static constexpr double inputCapacitance=11.5e-12,outputCapacitance=9.5e-12,mutualCapacitance=.9e-12;
    struct CapState {double voltage=0,current=0;};
    using CapStates=std::array<std::array<CapState,3>,2>;
    struct DynamicEvaluation {
        double secondary=0,dSecondary=0,dFeedback=0;
        std::array<std::array<double,3>,2> residual{},commonDerivative{};
        std::array<std::array<std::array<double,3>,3>,2> jacobian{};
        std::array<double,2> plateSecondary{},plateFeedback{},gridPI{};
        bool finite=true;
    };
    void initializeCapacitances(double plateRail,double screenRail,double bias) noexcept {
        struct ZeroLoad{struct Port{double current=0,conductance=0;};Port solveTrial(double){return {};}}load;
        solveAtSecondary(bias,bias,plateRail,screenRail,load,0,0);
        for(int k=0;k<2;++k){capState_[k][0]={bias,0};capState_[k][1]={result_.plate[k],0};capState_[k][2]={bias-result_.plate[k],0};}
        dynamicPending_=false;pending_=false;updateCapHistories();
    }
    std::array<double,6> dynamicInitial()const noexcept {
        return {result_.plate[0],result_.screen[0],capState_[0][0].voltage,result_.plate[1],result_.screen[1],capState_[1][0].voltage};
    }
    const CapStates& getCapacitanceStates()const noexcept{return capState_;}
    double getCapacitanceEnergy()const noexcept {
        double e=0;for(const auto&c:capState_)e+=.5*(inputCapacitance*c[0].voltage*c[0].voltage+(outputCapacitance+windingCapacitance)*c[1].voltage*c[1].voltage+mutualCapacitance*c[2].voltage*c[2].voltage);return e;
    }
    struct DynamicResidualEvaluation {
        double secondary=0;
        std::array<std::array<double,3>,2> residual{};
        bool finite=true;
    };
    template<class Load>
    DynamicResidualEvaluation evaluateDynamicResidual(const std::array<double,6>& state,const std::array<double,2>& piPlate,
        const std::array<double,2>& couplingG,const std::array<double,2>& couplingH,double bias,
        double plateRail,double screenRail,Load& load,double feedback,double secondary) noexcept {
        const auto port=load.solveTrial(secondary);
        trialI_=port.current+feedback;trialLeak_=twoLeakRate_*(trialI_-windingCurrent_)-leakVoltage_;
        trialE_=secondary+secondaryR*trialI_+trialLeak_;trialM_=magCurrent_+(trialE_+emf_)*magG_;
        DynamicResidualEvaluation out;
        result_.secondary=secondary;result_.plateCurrent=0;result_.screenCurrent=0;double totalPlate[2]{};residual_=0;
        wdf::TungSol5881Fast::Values pairTubes[2];
        [&]<class T>(){
            if constexpr(requires{T::evaluateValuesPair(state[2],state[0],state[1],state[5],state[3],state[4],pairTubes[0],pairTubes[1]);})
                T::evaluateValuesPair(state[2],state[0],state[1],state[5],state[3],state[4],pairTubes[0],pairTubes[1]);
            else{
                pairTubes[0]=T::evaluateValues(state[2],state[0],state[1]);
                pairTubes[1]=T::evaluateValues(state[5],state[3],state[4]);
            }
        }.template operator()<wdf::TungSol5881Fast>();
        for(int k=0;k<2;++k){
            const double p=state[3*k],s=state[3*k+1],g=state[3*k+2],sign=k?1.:-1.;
            const double ii=gi_*g-capHist_[k][0],io=go_*p-capHist_[k][1],im=gm_*(g-p)-capHist_[k][2];
            const auto& tube=pairTubes[k];
            const double jp=tube.ia+io-im;
            const double source=plateRail+sign*halfTurnsRatio*trialE_;
            const double ig=g>0?g*g/1000.:0;
            out.residual[k]={(p-source)*invPrimaryHalfR_+jp,(s-screenRail)*inv470_+tube.is,
                (g-bias)*inv220k_+ig+ii+im-couplingG[k]*(piPlate[k]-g)+couplingH[k]};
            totalPlate[k]=jp;primaryCurrent_[k]=jp;result_.plate[k]=p;result_.screen[k]=s;result_.ia[k]=tube.ia;result_.is[k]=tube.is;
            result_.plateCurrent+=jp;result_.screenCurrent+=tube.is;
            capTrial_[k]={CapState{g,ii},CapState{p,io},CapState{g-p,im}};
            for(double v:out.residual[k]){residual_=std::max(residual_,std::abs(v));out.finite=out.finite&&std::isfinite(v);}
        }
        out.secondary=trialI_+trialM_+coreLossG*trialE_-halfTurnsRatio*(totalPlate[0]-totalPlate[1]);secondaryResidual_=out.secondary;
        converged_=out.finite&&residual_<1e-9;pending_=dynamicPending_=true;return out;
    }
    template<class Load>
    DynamicEvaluation evaluateDynamic(const std::array<double,6>& state,const std::array<double,2>& piPlate,
        const std::array<double,2>& couplingG,const std::array<double,2>& couplingH,double bias,
        double plateRail,double screenRail,Load& load,double feedback,double secondary) noexcept {
        const auto port=load.solveTrial(secondary);
        trialI_=port.current+feedback;trialLeak_=twoLeakRate_*(trialI_-windingCurrent_)-leakVoltage_;
        trialE_=secondary+secondaryR*trialI_+trialLeak_;trialM_=magCurrent_+(trialE_+emf_)*magG_;
        DynamicEvaluation out;out.dSecondary=port.conductance+(magG_+coreLossG)*(1+z_*port.conductance);out.dFeedback=1+(magG_+coreLossG)*z_;
        result_.secondary=secondary;result_.plateCurrent=0;result_.screenCurrent=0;double totalPlate[2]{};residual_=0;
        wdf::TungSol5881Fast::Result pairTubes[2];
        [&]<class T>(){
            if constexpr(requires{T::evaluatePair(state[2],state[0],state[1],state[5],state[3],state[4],pairTubes[0],pairTubes[1]);})
                T::evaluatePair(state[2],state[0],state[1],state[5],state[3],state[4],pairTubes[0],pairTubes[1]);
            else{
                pairTubes[0]=T::evaluate(state[2],state[0],state[1]);
                pairTubes[1]=T::evaluate(state[5],state[3],state[4]);
            }
        }.template operator()<wdf::TungSol5881Fast>();
        for(int k=0;k<2;++k){
            const double p=state[3*k],s=state[3*k+1],g=state[3*k+2],sign=k?1.:-1.;
            const double ii=gi_*g-capHist_[k][0],io=go_*p-capHist_[k][1],im=gm_*(g-p)-capHist_[k][2];
            const auto& tube=pairTubes[k];
            const double jp=tube.ia+io-im,jpP=tube.dIa_dVp+go_+gm_,jpS=tube.dIa_dVs,jpG=tube.dIa_dVg-gm_;
            const double source=plateRail+sign*halfTurnsRatio*trialE_;
            const double ig=g>0?g*g/1000.:0,dig=g>0?2*g/1000.:0;
            out.residual[k]={(p-source)*invPrimaryHalfR_+jp,(s-screenRail)*inv470_+tube.is,
                (g-bias)*inv220k_+ig+ii+im-couplingG[k]*(piPlate[k]-g)+couplingH[k]};
            out.jacobian[k]={{{invPrimaryHalfR_+jpP,jpS,jpG},{tube.dIs_dVp,inv470_+tube.dIs_dVs,tube.dIs_dVg},{-gm_,0,inv220k_+dig+gi_+gm_+couplingG[k]}}};
            out.plateSecondary[k]=-sign*halfTurnsRatio*(1+z_*port.conductance)*invPrimaryHalfR_;
            out.plateFeedback[k]=-sign*halfTurnsRatio*z_*invPrimaryHalfR_;out.gridPI[k]=-couplingG[k];
            out.commonDerivative[k]={sign*halfTurnsRatio*jpP,sign*halfTurnsRatio*jpS,sign*halfTurnsRatio*jpG};
            totalPlate[k]=jp;primaryCurrent_[k]=jp;result_.plate[k]=p;result_.screen[k]=s;result_.ia[k]=tube.ia;result_.is[k]=tube.is;
            result_.plateCurrent+=jp;result_.screenCurrent+=tube.is;
            capTrial_[k]={CapState{g,ii},CapState{p,io},CapState{g-p,im}};
            for(double v:out.residual[k]){residual_=std::max(residual_,std::abs(v));out.finite=out.finite&&std::isfinite(v);}
        }
        out.secondary=trialI_+trialM_+coreLossG*trialE_-halfTurnsRatio*(totalPlate[0]-totalPlate[1]);secondaryResidual_=out.secondary;
        converged_=out.finite&&residual_<1e-9;pending_=dynamicPending_=true;return out;
    }
    void commit() noexcept {if(dynamicPending_){capState_=capTrial_;dynamicPending_=false;updateCapHistories();}if(!pending_)return;emf_=trialE_;magCurrent_=trialM_;windingCurrent_=trialI_;leakVoltage_=trialLeak_;pending_=false;}
    struct TrialState {
        std::array<double,2> primaryCurrent{};
        CapStates capTrial{};
        Result result{};
        double trialE=0,trialM=0,trialI=0,trialLeak=0,residual=0,secondaryResidual=0;
        int iterations=0;
        bool dynamicPending=false,converged=true,pending=false;
    };
    TrialState saveTrialState() const noexcept {
        return {primaryCurrent_,capTrial_,result_,trialE_,trialM_,trialI_,trialLeak_,residual_,secondaryResidual_,iterations_,dynamicPending_,converged_,pending_};
    }
    void restoreTrialState(const TrialState& s) noexcept {
        primaryCurrent_=s.primaryCurrent;capTrial_=s.capTrial;result_=s.result;
        trialE_=s.trialE;trialM_=s.trialM;trialI_=s.trialI;trialLeak_=s.trialLeak;
        residual_=s.residual;secondaryResidual_=s.secondaryResidual;iterations_=s.iterations;
        dynamicPending_=s.dynamicPending;converged_=s.converged;pending_=s.pending;
    }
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
    double getCopperLoss()const noexcept{return primaryHalfR*(primaryCurrent_[0]*primaryCurrent_[0]+primaryCurrent_[1]*primaryCurrent_[1])+secondaryR*trialI_*trialI_;}
    double getCoreLoss()const noexcept{return coreLossG*trialE_*trialE_;}
    double getEnergy()const noexcept{return .5*magnetizingL*magCurrent_*magCurrent_+.5*leakageL*windingCurrent_*windingCurrent_;}
    double getTrialEnergyChange()const noexcept{return .5*magnetizingL*(trialM_*trialM_-magCurrent_*magCurrent_)+.5*leakageL*(trialI_*trialI_-windingCurrent_*windingCurrent_);}
    double getTrialReactiveWork()const noexcept{return ((trialE_+emf_)*(trialM_+magCurrent_)+(trialLeak_+leakVoltage_)*(trialI_+windingCurrent_))/(4*rate_);}
private:
    std::array<double,2> primaryCurrent_{};CapStates capState_{},capTrial_{};bool dynamicPending_=false;
    std::array<double,4> jointPower_{},jointResidual_{},jointBase_{},jointBaseResidual_{};
    std::array<std::array<double,4>,2> jointInverse_{},jointBaseInverse_{};
    std::array<wdf::TungSol5881Fast::Result,2> jointBaseTubes_{};double jointBaseLoadG_=0;

    std::array<wdf::TungSol5881Fast::Result,2> solvedTubes_{};double loadConductance_=0;
    Result result_{};
    double rate_=192000,emf_=0,magCurrent_=0,windingCurrent_=0,leakVoltage_=0;
    double magG_=0,twoLeakRate_=0,z_=0,gi_=0,go_=0,gm_=0;
    static constexpr double invPrimaryHalfR_=1./primaryHalfR,inv470_=1./470,inv220k_=1./220000;
    std::array<std::array<double,3>,2> capHist_{};
    void updateRateConstants() noexcept {
        magG_=1/(2*magnetizingL*rate_);twoLeakRate_=2*leakageL*rate_;z_=secondaryR+twoLeakRate_;
        gi_=2*rate_*inputCapacitance;go_=2*rate_*(outputCapacitance+windingCapacitance);gm_=2*rate_*mutualCapacitance;
    }
    void updateCapHistories() noexcept {
        for(int k=0;k<2;++k){
            capHist_[k][0]=gi_*capState_[k][0].voltage+capState_[k][0].current;
            capHist_[k][1]=go_*capState_[k][1].voltage+capState_[k][1].current;
            capHist_[k][2]=gm_*capState_[k][2].voltage+capState_[k][2].current;
        }
    }
    double trialE_=0,trialM_=0,trialI_=0,trialLeak_=0,residual_=0,secondaryResidual_=0;
    bool converged_=true,pending_=false;int iterations_=0;
};
}
