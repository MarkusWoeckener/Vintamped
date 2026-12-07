#pragma once

#include "KlippelModel.h"
#include <algorithm>
#include <cmath>

namespace dsp::speaker {

// Four identical drivers connected in parallel, with each driver's parameters
// supplied separately. The current parameter set is a nominal proxy, not a
// measured vintage Jensen identification. No acoustic gain is applied here.
//
// Endpoint voltage/current port. Linear elements use trapezoidal integration;
// nonlinear storage uses discrete gradients. Le(x) includes flux-motion and
// reciprocal reluctance force, unlike the older explicit Klippel integrator.
// This preserves electrical + mechanical energy (apart from the declared Re
// and Rms losses) without adding circuit elements. Thermal resistance remains
// per coil: total current is four times the solved single-coil current.
class BassmanSpeakerLoad {
public:
    struct Port { double current=0.0, conductance=0.0; };

    void prepare(double rate) noexcept {
        dt_=1.0/std::max(rate,1000.0);
        thermalDecay_=std::exp(-dt_/std::max(double(params_.tauTh),1.0e-6));
        reset();
    }
    void setIntegrationRate(double rate)noexcept{
        const double next=1.0/std::max(rate,1000.0);if(next==dt_)return;
        dt_=next;thermalDecay_=std::exp(-dt_/std::max(double(params_.tauTh),1.0e-6));updateCache();
    }
    void reset() noexcept {
        i_=v_=x_=temperature_=voltage_=0.0;
        trialI_=trialV_=trialX_=trialVoltage_=0.0;
        trialPort_={}; converged_=true; hasTrial_=false; iterations_=0;
        residual_=0.0; updateCache();
    }
    void setParameters(const KlippelParameters& singleDriverParams) noexcept {
        params_=singleDriverParams;
        thermalDecay_=std::exp(-dt_/std::max(double(params_.tauTh),1.0e-6)); updateCache();
    }
    [[nodiscard]] const KlippelParameters& getParameters() const noexcept { return params_; }

    // Trial calls never advance capacitor/inductor, mechanical or thermal history.
    [[nodiscard]] Port solveTrial(double terminalVoltage) noexcept {
        trialVoltage_=terminalVoltage;
        if(linear_){
            const double ni=cachedI0_+cachedIU_*terminalVoltage;
            const double nv=cachedV0_+cachedVU_*terminalVoltage;
            const double rhs1=cachedRhs10_+.5*(terminalVoltage+voltage_);
            residual_=std::max(std::abs(cachedA_*ni+cachedB_*nv-rhs1),std::abs(-cachedB_*ni+cachedD_*nv-cachedRhs2_));
            converged_=std::isfinite(residual_)&&residual_<1e-9;iterations_=1;
            return finishTrial(ni,nv,cachedConductance_);
        }
        const double re=params_.Re0*(1.0+params_.alphaCu*temperature_);
        double ni=hasTrial_?trialI_:i_, nv=hasTrial_?trialV_:v_;
        converged_=false; iterations_=0;
        for(int n=0;n<12;++n) {
            iterations_=n+1;
            const auto e=evaluate(ni,nv,terminalVoltage,re);
            residual_=std::max(std::abs(e.electrical),std::abs(e.mechanical));
            if(residual_<1.0e-10) { converged_=true; break; }
            const double determinant=e.a*e.d-e.b*e.c;
            if(!std::isfinite(determinant)||std::abs(determinant)<1.0e-20)break;
            const double di=(e.d*e.electrical-e.b*e.mechanical)/determinant;
            const double dv=(e.a*e.mechanical-e.c*e.electrical)/determinant;
            // Bounded damping only when a full Newton step increases residual.
            double step=1.0;
            for(int search=0;search<7;++search) {
                const auto next=evaluate(ni-step*di,nv-step*dv,terminalVoltage,re);
                if(std::max(std::abs(next.electrical),std::abs(next.mechanical))<residual_||search==6)break;
                step*=0.5;
            }
            ni-=step*di; nv-=step*dv;
        }
        const auto e=evaluate(ni,nv,terminalVoltage,re);
        residual_=std::max(std::abs(e.electrical),std::abs(e.mechanical));
        const double determinant=e.a*e.d-e.b*e.c;
        converged_=std::isfinite(residual_)&&residual_<1.0e-9&&std::isfinite(determinant)&&std::abs(determinant)>1.0e-20;
        // dU_mid/dU_new=1/2; port current is endpoint 4*i_new.
        return finishTrial(ni,nv,2.0*e.d/determinant);
    }
    void commit() noexcept {
        if(!hasTrial_)return;
        const double re=params_.Re0*(1.0+params_.alphaCu*temperature_);
        const double im=0.5*(i_+trialI_);
        temperature_=thermalDecay_*temperature_+(1.0-thermalDecay_)*params_.Rth*re*im*im;
        i_=trialI_;v_=trialV_;x_=trialX_;voltage_=trialVoltage_;
        hasTrial_=false;
        if(params_.alphaCu!=0.0f)updateLinearCoefficients();
        updateLinearHistory();
    }
    struct TrialState {
        double trialI=0,trialV=0,trialX=0,trialVoltage=0;
        double residual=0;
        Port trialPort{};
        int iterations=0;
        bool converged=true,hasTrial=false;
    };
    [[nodiscard]] TrialState saveTrialState() const noexcept {
        return {trialI_,trialV_,trialX_,trialVoltage_,
                residual_,trialPort_,iterations_,converged_,hasTrial_};
    }
    void restoreTrialState(const TrialState& s) noexcept {
        trialI_=s.trialI;trialV_=s.trialV;trialX_=s.trialX;trialVoltage_=s.trialVoltage;
        residual_=s.residual;trialPort_=s.trialPort;iterations_=s.iterations;
        converged_=s.converged;hasTrial_=s.hasTrial;
    }
    [[nodiscard]] double getCurrent() const noexcept { return 4.0*i_; }
    [[nodiscard]] double getBackEMF() const noexcept { return bl(x_)*v_; }
    [[nodiscard]] double getDisplacement() const noexcept { return x_; }
    [[nodiscard]] double getVelocity() const noexcept { return v_; }
    [[nodiscard]] double getVoiceCoilTemp() const noexcept { return temperature_; }
    [[nodiscard]] bool converged() const noexcept { return converged_; }
    [[nodiscard]] int getIterations() const noexcept { return iterations_; }
    [[nodiscard]] double getResidual() const noexcept { return residual_; }
    [[nodiscard]] double getStoredEnergy() const noexcept { return storedEnergy(i_,v_,x_); }
    [[nodiscard]] double getTrialInputWork() const noexcept {
        if(!hasTrial_)return 0.0;
        return 4.0*dt_*0.5*(voltage_+trialVoltage_)*0.5*(i_+trialI_);
    }
    [[nodiscard]] double getTrialDissipatedEnergy() const noexcept {
        if(!hasTrial_)return 0.0;
        const double re=params_.Re0*(1.0+params_.alphaCu*temperature_);
        const double im=0.5*(i_+trialI_),vm=0.5*(v_+trialV_);
        return 4.0*dt_*(re*im*im+params_.Rms*vm*vm);
    }
    [[nodiscard]] double getTrialEnergyChange() const noexcept {
        if(!hasTrial_)return 0.0;
        return storedEnergy(trialI_,trialV_,trialX_)-storedEnergy(i_,v_,x_);
    }

private:
    void updateLinearCoefficients() noexcept {
        linear_=params_.betaBl==0&&params_.betaKms==0&&params_.gammaKms==0&&params_.betaLe==0;
        if(!linear_)return;
        const double re=params_.Re0*(1.0+params_.alphaCu*temperature_);
        cachedA_=params_.Le0/dt_+.5*re;cachedB_=.5*params_.Bl0;
        cachedD_=params_.Mms/dt_+.5*params_.Rms+.25*dt_*params_.Kms0;
        cachedInvDet_=1.0/(cachedA_*cachedD_+cachedB_*cachedB_);
        cachedRhs1A_=params_.Le0/dt_-.5*re;
        cachedRhs2D_=params_.Mms/dt_-.5*params_.Rms-.25*dt_*params_.Kms0;
        cachedIU_=.5*cachedD_*cachedInvDet_;
        cachedVU_=.5*cachedB_*cachedInvDet_;
        cachedConductance_=2.0*cachedD_*cachedInvDet_;
    }
    void updateLinearHistory() noexcept {
        if(!linear_)return;
        cachedRhs10_=cachedRhs1A_*i_-cachedB_*v_;
        cachedRhs2_=cachedB_*i_+cachedRhs2D_*v_-params_.Kms0*x_;
        const double rh=cachedRhs10_+.5*voltage_;
        cachedI0_=(cachedD_*rh-cachedB_*cachedRhs2_)*cachedInvDet_;
        cachedV0_=(cachedA_*cachedRhs2_+cachedB_*rh)*cachedInvDet_;
    }
    void updateCache() noexcept {
        updateLinearCoefficients();
        updateLinearHistory();
    }
    bool linear_=false;
    double cachedA_=0,cachedB_=0,cachedD_=0,cachedInvDet_=0,cachedRhs1A_=0,cachedRhs2D_=0,cachedRhs10_=0,cachedRhs2_=0,cachedI0_=0,cachedIU_=0,cachedV0_=0,cachedVU_=0,cachedConductance_=0;
    [[nodiscard]] Port finishTrial(double ni,double nv,double conductance)noexcept {
        trialI_=ni;trialV_=nv;trialX_=x_+0.5*dt_*(v_+nv);
        trialPort_={4.0*ni,conductance};
        hasTrial_=true;return trialPort_;
    }
    struct Evaluation { double electrical,mechanical,a,b,c,d; };
    [[nodiscard]] double inductance(double x) const noexcept {
        return params_.Le0*std::max(0.2,1.0-params_.betaLe*x);
    }
    [[nodiscard]] double inductanceDerivative(double x) const noexcept {
        return 1.0-params_.betaLe*x>0.2?-double(params_.Le0)*params_.betaLe:0.0;
    }
    [[nodiscard]] double bl(double x) const noexcept {
        return params_.Bl0*std::max(0.1,1.0-params_.betaBl*x*x);
    }
    [[nodiscard]] double blDerivative(double x) const noexcept {
        return 1.0-params_.betaBl*x*x>0.1?-2.0*params_.Bl0*params_.betaBl*x:0.0;
    }
    [[nodiscard]] double storedEnergy(double i,double v,double x) const noexcept {
        const double x2=x*x;
        return 4.0*(0.5*inductance(x)*i*i+0.5*params_.Mms*v*v+
                    params_.Kms0*x2*(0.5+params_.betaKms*x2/4.0+params_.gammaKms*x2*x2/6.0));
    }
    [[nodiscard]] Evaluation evaluate(double ni,double nv,double u,double re) const noexcept {
        const double nx=x_+0.5*dt_*(v_+nv),xm=0.5*(x_+nx);
        const double im=0.5*(i_+ni),vm=0.5*(v_+nv),dx=nx-x_;
        const double l0=inductance(x_),l1=inductance(nx),lp=inductanceDerivative(nx);
        double ls=lp,lsp=0.0;
        // Same linear Le branch: exact slope without cancellation at tiny dx.
        if(inductanceDerivative(x_)!=lp&&std::abs(dx)>1.0e-15) {
            ls=(l1-l0)/dx;
            lsp=(lp-ls)/dx;
        }
        // (H_spring(nx)-H_spring(x))/dx and derivative w.r.t. nx,
        // polynomial form remains well-conditioned when nx == x.
        double powersNew[6]{1.0},powersOld[6]{1.0};
        for(int k=1;k<6;++k){powersNew[k]=powersNew[k-1]*nx;powersOld[k]=powersOld[k-1]*x_;}
        double f=0.0,fp=0.0;
        for(int degree : {2,4,6}) {
            const double coefficient=double(params_.Kms0)*(degree==2?1.0:degree==4?params_.betaKms:params_.gammaKms)/degree;
            for(int k=0;k<degree;++k) {
                f+=coefficient*powersNew[degree-1-k]*powersOld[k];
                if(degree-1-k>0)fp+=coefficient*(degree-1-k)*powersNew[degree-2-k]*powersOld[k];
            }
        }
        const double b=bl(xm),bp=blDerivative(xm),reluctance=0.5*ni*i_*ls;
        return {
            (l1*ni-l0*i_)/dt_-0.5*(u+voltage_)+re*im+b*vm,
            params_.Mms*(nv-v_)/dt_-b*im-reluctance+params_.Rms*vm+f,
            l1/dt_+0.5*re,
            0.5*lp*ni+0.25*dt_*bp*vm+0.5*b,
            -0.5*b-0.5*i_*ls,
            params_.Mms/dt_-0.25*dt_*bp*im-0.25*dt_*ni*i_*lsp+0.5*params_.Rms+0.5*dt_*fp
        };
    }
    KlippelParameters params_{};
    double dt_=1.0/192000.0,thermalDecay_=std::exp(-dt_/2.0);
    double i_=0.0,v_=0.0,x_=0.0,temperature_=0.0,voltage_=0.0;
    double trialI_=0.0,trialV_=0.0,trialX_=0.0,trialVoltage_=0.0;
    Port trialPort_{};
    bool converged_=true,hasTrial_=false;
    int iterations_=0;
    double residual_=0.0;
};
} // namespace dsp::speaker
