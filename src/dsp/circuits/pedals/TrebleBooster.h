#pragma once
#include <algorithm>
#include <cmath>
#include <array>

namespace dsp::circuits::pedals {
// JD Sleep/GGG 2003-04-19 PNP positive-ground circuit. All R/C/Q positions
// retain their drawn nodes. B1 is an ideal -9 V battery; C3 is consequently
// voltage-clamped, not an invented series sag resistor. Nominal germanium
// Ebers-Moll parameters are an approximation, not measured OC44 data.
class TrebleBooster {
public:
    TrebleBooster() noexcept { prepare(48000); }
    void prepare(double rate) noexcept {
        rate_=std::max(rate,1000.0);gi_=2*rate_*5e-9;ge_=2*rate_*47e-6;
        go_=2*rate_*10e-9;gs_=2*rate_*47e-6;updateLoad();reset();
    }
    void reset() noexcept {
        v_={-1.0,-0.75,-6.5};hi_=he_=ho_=hg_=0;
        solve(0,true);
        const double w=taper()*v_[2]+(1-taper())*rail_;
        hi_=gi_*v_[0];he_=-ge_*v_[1];ho_=-go_*w;
        hs_=-gs_*rail_;supplyCurrent_=0;output_=0;failures_=0;
    }
    void setBoost(float x) noexcept { boost_=std::clamp(x,0.f,1.f); }
    void setLevel(float x) noexcept { level_=std::clamp(x,0.f,1.f); }
    float getBoost() const noexcept {return boost_;}
    float getLevel() const noexcept {return level_;}
    float getWiper() const noexcept {return boost_*level_;}
    float getOutputImpedance() const noexcept {return float(10000*taper());}
    void setLoadResistance(float x) noexcept {load_=std::max(double(x),100.0);updateLoad();}
    float getLoadResistance() const noexcept {return float(load_);}
    void setLoadParameters(float r,float stopper,float cap) noexcept {
        load_=std::max(double(r),100.0);stopper_=std::max(double(stopper),0.0);
        cap_=std::max(double(cap),0.0);updateLoad();
    }
    std::array<double,3> getNodeVoltages() const noexcept {return v_;}
    double getResidual() const noexcept {return residual_;}
    unsigned getSolverFailures() const noexcept {return failures_;}
    double getSupplyCapCurrent() const noexcept {return supplyCurrent_;}
    float processSample(float input) noexcept {
        solve(input,false);
        const double w=wC_*v_[2]+wS_;
        const double jack=(go_*w+ho_-qGrid_)/(go_+yJack_);
        const double grid=(jack-stopper_*hg_)/(1+stopper_*gg_);
        hi_=-2*gi_*(double(input)-v_[0])-hi_;
        he_=-2*ge_*v_[1]-he_;
        ho_=-2*go_*(w-jack)-ho_;
        hg_=-2*gg_*grid-hg_;
        // C3 between B1 negative rail and positive ground. With ideal B1 its
        // steady current is exactly zero; keep its companion explicitly.
        supplyCurrent_=gs_*rail_+hs_;hs_=-2*gs_*rail_-hs_;
        output_=grid;return float(grid);
    }
private:
    double taper() const noexcept {double w=getWiper();return w*(.4+.6*w);}
    void updateLoad() noexcept {gg_=2*rate_*cap_;}
    void network(bool dc) noexcept {
        double y=0,q=0;
        if(!dc){
            qGrid_=hg_/(1+stopper_*gg_);
            yJack_=1/load_+gg_/(1+stopper_*gg_);
            y=go_*yJack_/(go_+yJack_);
            q=(yJack_*ho_+go_*qGrid_)/(go_+yJack_);
        }
        const double t=taper();
        if(t==0){wC_=0;wS_=rail_;gc_=1e-4;sc_=rail_*1e-4;}
        else if(t==1){wC_=1;wS_=0;gc_=1e-4+y;sc_=rail_*1e-4-q;}
        else {double a=1/(10000*(1-t)),b=1/(10000*t),den=a+b+y;
            wC_=a/den;wS_=(b*rail_-q)/den;gc_=a*(b+y)/den;sc_=a*wS_;}
    }
    double equations(const std::array<double,3>& v,double input,bool dc,double a[3][4]) const noexcept {
        const double ef=std::exp(std::clamp((v[1]-v[0])/vt_,-80.0,40.0));
        const double er=std::exp(std::clamp((v[2]-v[0])/vt_,-80.0,40.0));
        const double f=isf_*(ef-1),r=isr_*(er-1),df=isf_*ef/vt_,dr=isr_*er/vt_;
        const double ib=(1-af_)*f+(1-ar_)*r,ie=f-ar_*r,ic=af_*f-r;
        const double bG=1/470000.0+1/68000.0+(dc?0:gi_);
        const double eG=1/3900.0+(dc?0:ge_);
        a[0][0]=bG+(1-af_)*df+(1-ar_)*dr;a[0][1]=-(1-af_)*df;a[0][2]=-(1-ar_)*dr;
        a[1][0]=-df+ar_*dr;a[1][1]=eG+df;a[1][2]=-ar_*dr;
        a[2][0]=af_*df-dr;a[2][1]=-af_*df;a[2][2]=gc_+dr;
        a[0][3]=bG*v[0]-rail_/470000.0-(dc?0:gi_*input+hi_)-ib;
        a[1][3]=eG*v[1]+(dc?0:he_)+ie;
        a[2][3]=gc_*v[2]-sc_-ic;
        return std::max({std::abs(a[0][3]),std::abs(a[1][3]),std::abs(a[2][3])});
    }
    void solve(double input,bool dc) noexcept {
        network(dc);
        // The accepted line-search trial already holds F and J at the new
        // v_: reuse it instead of evaluating the same point again (same
        // values, half the exp() calls).
        double cur[3][4];residual_=equations(v_,input,dc,cur);
        for(int n=0;n<64;++n){
            if(residual_<1e-12)return;
            double a[3][4];for(int r=0;r<3;++r)for(int c=0;c<4;++c)a[r][c]=cur[r][c];
            for(int c=0;c<3;++c){
                int p=c;for(int j=c+1;j<3;++j)if(std::abs(a[j][c])>std::abs(a[p][c]))p=j;
                if(p!=c)for(int j=c;j<4;++j)std::swap(a[p][j],a[c][j]);
                for(int j=c+1;j<3;++j){double m=a[j][c]/a[c][c];for(int k=c;k<4;++k)a[j][k]-=m*a[c][k];}
            }
            double d[3];for(int j=2;j>=0;--j){double f=a[j][3];for(int k=j+1;k<3;++k)f-=a[j][k]*d[k];d[j]=f/a[j][j];}
            double step=1;
            for(int tries=0;tries<14;++tries){
                auto next=v_;for(int j=0;j<3;++j)next[j]-=step*d[j];
                double b[3][4];double err=equations(next,input,dc,b);
                if(err<residual_){v_=next;residual_=err;for(int r=0;r<3;++r)for(int c=0;c<4;++c)cur[r][c]=b[r][c];break;}step*=.5;
            }
        }
        double a[3][4];residual_=equations(v_,input,dc,a);if(residual_>=1e-12)++failures_;
    }
    static constexpr double rail_=-9,vt_=.02585*1.05,isf_=2e-8,isr_=2e-6;
    static constexpr double af_=85.0/86,ar_=af_*isf_/isr_;
    double rate_=48000,load_=1e6,stopper_=0,cap_=0;
    double gi_=0,ge_=0,go_=0,gs_=0,gg_=0,hi_=0,he_=0,ho_=0,hs_=0,hg_=0;
    double wC_=0,wS_=0,gc_=0,sc_=0,yJack_=0,qGrid_=0;
    double output_=0,supplyCurrent_=0,residual_=0;
    std::array<double,3> v_{};
    unsigned failures_=0;
    float boost_=1,level_=.7f;
};
}
