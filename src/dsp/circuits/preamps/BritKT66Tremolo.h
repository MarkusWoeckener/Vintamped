#pragma once
#include "dsp/wdf/Triode12AX7.h"
#include <array>
#include <algorithm>
#include <cmath>

namespace dsp::circuits::preamps {
// Readings of the damaged labels: docs/reference-data/bluesbreaker-source-audit.md.
// V2 phase-shift oscillator from the pinned Marshall 1961/1962/1987T sheet.
// P,K,RC1,RC2,G,driver,base; all capacitors keep their physical nodes.
// The subaudio network runs at <=4kHz; its transistor drive is interpolated.
class BritKT66Tremolo {
public:
    void prepare(double rate) noexcept {
        audioRate_=std::max(1000.,rate);steps_=std::max(1,int(audioRate_/4000.));
        rate_=audioRate_/steps_;reset();
    }
    void setSpeed(float value) noexcept {
        value=std::clamp(value,0.f,1.f);if(value==speed_)return;speed_=value;build(false);
    }
    void reset() noexcept {
        hist_.fill(0);v_={140,1.2,0,0,0,140,0};build(true);solve(true);
        auto dc=v_;restPlate_=v_[0];restCathode_=v_[1];build(false);
        for(int c=0;c<5;++c)hist_[c]=-gc_[c]*(dc[ca_[c]]-(cb_[c]<0?0:dc[cb_[c]]));
        hist_[0]+=1e-7; // deterministic initial charge, equivalent to switch-on disturbance
        for(int i=0;i<int(rate_*5);++i)tick();
        previous_=next_=drive();position_=0;failures_=0;
    }
    double process() noexcept {
        if(position_==0){previous_=next_;tick();next_=drive();}
        const double result=previous_+(next_-previous_)*double(position_)/steps_;
        position_=(position_+1)%steps_;return result;
    }
    // DC operating point without oscillation (drawing: 140 V plate, 1.2 V cathode).
    double restPlate() const noexcept{return restPlate_;}
    double restCathode() const noexcept{return restCathode_;}
    double plate() const noexcept{return v_[0];}
    double base() const noexcept{return v_[6];}
    unsigned failures()const noexcept{return failures_;}
private:
    static constexpr int N=7;
    static constexpr int ca_[5]={0,2,3,1,5},cb_[5]={2,3,4,-1,6};
    static constexpr double caps_[5]={22e-9,10e-9,10e-9,50e-6,100e-9};
    void build(bool dc) noexcept {
        for(auto& row:g_)row.fill(0);
        auto branch=[&](int a,int b,double g){g_[a][a]+=g;if(b>=0){g_[b][b]+=g;g_[a][b]-=g;g_[b][a]-=g;}};
        branch(0,-1,1./220000);branch(0,-1,1./150000);branch(1,-1,1./2700);
        branch(2,-1,1./(100000+2000000*(1-speed_)));branch(3,1,1e-6);branch(4,-1,1e-6);
        branch(0,5,1./680000);branch(6,-1,1./4300);
        for(int c=0;c<5;++c){gc_[c]=dc?0:2*rate_*caps_[c];branch(ca_[c],cb_[c],gc_[c]);}
    }
    void tick() noexcept {
        solve(false);
        for(int c=0;c<5;++c)hist_[c]=-2*gc_[c]*(v_[ca_[c]]-(cb_[c]<0?0:v_[cb_[c]]))-hist_[c];
    }
    double drive()const noexcept {return v_[6];}
    void solve(bool dc) noexcept {
        double rhs[N]{};rhs[0]=440./220000;
        if(!dc)for(int c=0;c<5;++c){rhs[ca_[c]]-=hist_[c];if(cb_[c]>=0)rhs[cb_[c]]+=hist_[c];}
        double residual=0;
        for(int iter=0;iter<(dc?64:20);++iter){
            double a[N][N+1]{};
            for(int i=0;i<N;++i){a[i][N]=-rhs[i];for(int j=0;j<N;++j){a[i][j]=g_[i][j];a[i][N]+=g_[i][j]*v_[j];}}
            float ia,gm,gp;const float vgk=float(v_[4]-v_[1]),vpk=float(v_[0]-v_[1]);
            lut_.lookupIaAndDerivatives(vgk,vpk,ia,gm,gp);
            const double ig=wdf::Triode2DLUT::computeGridCurrent(vgk,1000),gg=wdf::Triode2DLUT::computeGridConductance(vgk,1000);
            a[0][N]+=ia;a[4][N]+=ig;a[1][N]-=ia+ig;
            a[0][0]+=gp;a[0][4]+=gm;a[0][1]-=gp+gm;
            a[4][4]+=gg;a[4][1]-=gg;
            a[1][0]-=gp;a[1][4]-=gm+gg;a[1][1]+=gp+gm+gg;
            // Nominal germanium input loading at zero collector audio voltage.
            const double e=std::exp(std::clamp(-v_[6]/.027,-40.,40.));
            a[6][N]-=1e-9*(e-1);a[6][6]+=1e-9*e/.027;
            residual=0;for(int i=0;i<N;++i)residual=std::max(residual,std::abs(a[i][N]));
            if(residual<2e-12)break;
            for(int k=0;k<N;++k){int p=k;for(int i=k+1;i<N;++i)if(std::abs(a[i][k])>std::abs(a[p][k]))p=i;
                for(int j=k;j<=N;++j)std::swap(a[p][j],a[k][j]);
                for(int i=k+1;i<N;++i){double m=a[i][k]/a[k][k];for(int j=k;j<=N;++j)a[i][j]-=m*a[k][j];}}
            double d[N]{};for(int i=N-1;i>=0;--i){double b=a[i][N];for(int j=i+1;j<N;++j)b-=a[i][j]*d[j];d[i]=b/a[i][i];}
            double scale=1;for(int i=0;i<N;++i)scale=std::min(scale,(i==6?.1:i==0||i==5?30.:2.)/std::max(1e-12,std::abs(d[i])));
            for(int i=0;i<N;++i)v_[i]-=scale*d[i];
        }
        if(residual>1e-6)++failures_;
    }
    wdf::Triode2DLUT lut_;
    double audioRate_=192000,rate_=4000,previous_=0,next_=0,restPlate_=0,restCathode_=0;
    int steps_=48,position_=0;float speed_=.5f;unsigned failures_=0;
    std::array<double,N> v_{};std::array<std::array<double,N>,N> g_{};
    std::array<double,5>gc_{},hist_{};
};
}


