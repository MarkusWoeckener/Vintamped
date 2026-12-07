#pragma once
#include "dsp/wdf/Triode12AX7.h"
#include <array>
#include <algorithm>
#include <cmath>
#include <cstdint>
#if defined(__AVX2__)
#include <immintrin.h>
#endif

namespace dsp::circuits::preamps {
// Two triodes with the actual single 820R/250u shared cathode, both 100k
// plate loads, both coupling capacitors, both 1M volumes and 270k mixers.
// Linear nodes are eliminated once per control change, not approximated by
// two independent cathodes or a muted second-channel resistor.
class DualInputStage {
public:
    explicit DualInputStage(bool marshall=false):marshall_(marshall),lut_(marshall?wdf::TriodeKorenParameters{}:wdf::make12AY7Params()) {supply_=marshall?310.:325.;prepare(48000);}
    void prepare(double rate){rate_=rate;build(false);reset();}
    // Call only on a committed state or a restored pre-trial snapshot.
    // hist=-G*V-I, so changing G must preserve the actual endpoint V/I.
    void setIntegrationRate(double rate){
        rate=std::max(1000.,rate);if(rate==rate_)return;
        const auto oldG=capG_;rate_=rate;build(false);
        for(int i=0;i<capacitorCount();++i)hist_[i]+=(oldG[i]-capG_[i])*(v_[ca_[i]]-(cb_[i]<0?0:v_[cb_[i]]));
        updateHistVlin();
    }
    void setVolumes(float bright,float normal){
        bright=std::clamp(bright,0.f,1.f);normal=std::clamp(normal,0.f,1.f);
        if(bright==vol_[0]&&normal==vol_[1])return;
        const bool smooth=(std::abs(bright-vol_[0])<0.05f&&std::abs(normal-vol_[1])<0.05f);
        vol_={bright,normal};++configEpoch_;build(false,!smooth);
    }
    // 0 Bright high,1 Normal high,2 both high (external Y cable),3 Bright low,4 Normal low.
    void setTremoloDepth(float d) {d=std::clamp(d,0.f,1.f);if(d!=depth_){depth_=d;++configEpoch_;build(false);}}
    void setTremoloBase(double base,bool enabled) noexcept {base_=base; tremolo_=enabled;
        if(enabled)collectorOffset_=1.98e-9+.99e-9*std::expm1(std::clamp(-base_/.027,-40.,40.));}
    void setInput(int i){i=std::clamp(i,0,4);if(i==input_)return;input_=i;if(physicalInput_){++configEpoch_;build(false);}}
    // Bassman only: raw input is the upstream Thevenin voltage. The two
    // original68k resistors, jack contacts and1M leaks share this input port.
    // Cin is a declared effective valve-capacitance approximation per grid.
    void enablePhysicalInput(double resistance,double capacitance=160e-12){
        if(marshall_)return;
        resistance=std::isfinite(resistance)?std::max(0.,resistance):0.;
        capacitance=std::isfinite(capacitance)?std::max(0.,capacitance):0.;
        if(physicalInput_&&sourceResistance_==resistance&&inputCapacitance_==capacitance)return;
        const bool newCap=!physicalInput_||inputCapacitance_!=capacitance;
        physicalInput_=true;sourceResistance_=resistance;inputCapacitance_=capacitance;++configEpoch_;build(false);
        if(newCap){for(int i=6;i<8;++i)hist_[i]=-capG_[i]*v_[ca_[i]];updateHistVlin();}
    }
    void disablePhysicalInput(){if(!physicalInput_)return;physicalInput_=false;hist_[6]=hist_[7]=0;++configEpoch_;build(false);}
    void setSourceResistance(double resistance){enablePhysicalInput(resistance,inputCapacitance_);}
    bool physicalInputEnabled()const{return physicalInput_;}
    double inputJackVoltage()const{return physicalInput_?v_[10]:0.;}
    double inputGridVoltage(int channel)const{return v_[8+std::clamp(channel,0,1)];}
    double inputGridCurrent(int channel)const{double u=x_[2*std::clamp(channel,0,1)];return u>0?u*u/1000.:0.;}
    double inputSourceCurrent()const{
        if(!physicalInput_)return 0;
        const double jack=v_[10];double current=input_>=3?0:jack*(input_==2?2e-6:1e-6);
        for(int i=0;i<2;++i)if(activeInput(i))current+=(jack-v_[8+i])/(input_>=3?68000.:34000.);
        return current;
    }
    void setSupplyVoltage(double volts) noexcept { supply_=volts; }
    double getSupplyCurrent()const noexcept{return (2*supply_-v_[0]-v_[1])/100000.;}
    void reset(){
        hist_.fill(0);hasXCommitted_=false;xPredictReady_=false;solvedTrial_=false;hasXc_=false;invAValid_=false;
        build(true);x_={-1.5,180,-1.5,180,0};solve(0,true);
        auto dc=v_;build(false);
        for(int i=0;i<capacitorCount();++i)hist_[i]=-capG_[i]*(dc[ca_[i]]-(cb_[i]<0?0:dc[cb_[i]]));
        updateHistVlin();
        failures_=0;
    }
    float processSample(float in){solveTrial(in,0.0);commit();return float(v_[7]);}
    // External current leaves the mixer into the next valve grid. Trial solves
    // keep capacitor histories fixed for an outer coupled-port Newton iteration.
    double solveTrial(float in,double mixerCurrent=0.0){solve(in,false,mixerCurrent);return v_[7];}
    void commit(){
        if(!marshall_){
            if(lastConverged_){
                const std::array<double,4> curX={x_[0],x_[1],x_[2],x_[3]};
                if(hasXCommitted_){
                    static constexpr std::array<double,4> kStepMax={0.2,2.0,0.2,2.0};
                    std::array<double,4> nextDelta{};
                    bool ok=true;
                    for(int k=0;k<4;++k){
                        const double d=curX[k]-prevXCommitted_[k];
                        if(!std::isfinite(d)||std::abs(d)>=kStepMax[k]){ok=false;break;}
                        nextDelta[k]=(d*xDelta_[k]<0.0)?0.0:d;
                    }
                    xDelta_=nextDelta;
                    xPredictReady_=ok;
                }else{
                    xPredictReady_=false;
                }
                prevXCommitted_=curX;
                hasXCommitted_=true;
            }else{
                hasXCommitted_=false;
                xPredictReady_=false;
            }
            solvedTrial_=false;
            for(int i=0;i<4;++i)hist_[i]=-2*capG_[i]*(v_[ca_[i]]-(cb_[i]<0?0:v_[cb_[i]]))-hist_[i];
            if(physicalInput_)for(int i=6;i<8;++i)hist_[i]=-2*capG_[i]*v_[ca_[i]]-hist_[i];
        }else{
            for(int i=0;i<capacitorCount();++i)hist_[i]=-2*capG_[i]*(v_[ca_[i]]-(cb_[i]<0?0:v_[cb_[i]]))-hist_[i];
        }
        updateHistVlin();
    }
    struct TrialState {
        double supply=325,lastCollectorSlope=0;
        double lastGg0=0,lastGm0=0,lastGp0=0,lastGg1=0,lastGm1=0,lastGp1=0;
        std::array<double,5> x{};
        std::array<double,12> v{};
        unsigned failures=0;
        bool lastConverged=true,solvedTrial=false;
    };
    TrialState saveTrialState() const noexcept {
        return {supply_,lastCollectorSlope_,lastGg0_,lastGm0_,lastGp0_,lastGg1_,lastGm1_,lastGp1_,x_,v_,
                failures_,lastConverged_,solvedTrial_};
    }
    void restoreTrialState(const TrialState& s) noexcept {
        supply_=s.supply;lastCollectorSlope_=s.lastCollectorSlope;
        lastGg0_=s.lastGg0;lastGm0_=s.lastGm0;lastGp0_=s.lastGp0;
        lastGg1_=s.lastGg1;lastGm1_=s.lastGm1;lastGp1_=s.lastGp1;
        x_=s.x;v_=s.v;
        failures_=s.failures;lastConverged_=s.lastConverged;solvedTrial_=s.solvedTrial;
        hasXc_=false;invAValid_=false;
    }
    double mixerVoltage()const{return v_[7];}
    // Exact incremental -dVmixer/dIexternal at this nonlinear operating point.
    // Includes both triodes, their shared cathode and all passive/capacitor ports.
    double mixerPortResistance()const{
        if(!marshall_){
            if(lastGg0_==0.0&&lastGg1_==0.0){
                double di1=0.0,di3=0.0;
                if(invAValid_){
                    const double r0=lastGm0_*port7_[0]+lastGp0_*port7_[1];
                    const double r1=lastGm1_*port7_[2]+lastGp1_*port7_[3];
                    di1=invA00_*r0+invA01_*r1;
                    di3=invA10_*r0+invA11_*r1;
                    return inv_[7][7]-(M_[7][1]*di1+M_[7][3]*di3);
                }
                if(solveZeroGrid2x2(R_,port7_.data(),lastGm0_,lastGp0_,lastGm1_,lastGp1_,di1,di3))
                    return inv_[7][7]-(M_[7][1]*di1+M_[7][3]*di3);
            }
            double a[4][5]{};
            for(int i=0;i<4;++i){
                a[i][0]=(i==0?1.:0.)+R_[i][0]*lastGg0_+R_[i][1]*lastGm0_;
                a[i][1]=(i==1?1.:0.)+R_[i][1]*lastGp0_;
                a[i][2]=(i==2?1.:0.)+R_[i][2]*lastGg1_+R_[i][3]*lastGm1_;
                a[i][3]=(i==3?1.:0.)+R_[i][3]*lastGp1_;
                a[i][4]=port7_[i];
            }
            for(int k=0;k<4;++k){int p=k;for(int i=k+1;i<4;++i)if(std::abs(a[i][k])>std::abs(a[p][k]))p=i;
                if(p!=k)for(int q=k;q<5;++q)std::swap(a[p][q],a[k][q]);
                for(int i=k+1;i<4;++i){const double f=a[i][k]/a[k][k];for(int q=k;q<5;++q)a[i][q]-=f*a[k][q];}}
            double d[4]{};for(int i=3;i>=0;--i){double v=a[i][4];for(int k=i+1;k<4;++k)v-=a[i][k]*d[k];d[i]=v/a[i][i];}
            const double di0=lastGg0_*d[0],di1=lastGm0_*d[0]+lastGp0_*d[1],di2=lastGg1_*d[2],di3=lastGm1_*d[2]+lastGp1_*d[3];
            return inv_[7][7]-(M_[7][0]*di0+M_[7][1]*di1+M_[7][2]*di2+M_[7][3]*di3);
        }
        double c[Q]{},j[Q][Q]{},a[4][5]{};currents(x_,c,j);
        double port[Q]{};
        for(int i=0;i<Q;++i)port[i]=inv_[pn_[i]][7]-(kn_[i]<0?0:inv_[kn_[i]][7]);
        for(int i=0;i<4;++i){
            a[i][4]=port[i]-R_[i][4]*lastCollectorSlope_*port[4];
            for(int k=0;k<4;++k){a[i][k]=(i==k);for(int t=0;t<4;++t)
                a[i][k]+=(R_[i][t]-R_[i][4]*lastCollectorSlope_*R_[4][t])*j[t][k];}
        }
        for(int k=0;k<4;++k){int p=k;for(int i=k+1;i<4;++i)if(std::abs(a[i][k])>std::abs(a[p][k]))p=i;
            for(int q=k;q<5;++q)std::swap(a[p][q],a[k][q]);
            for(int i=k+1;i<4;++i){const double f=a[i][k]/a[k][k];for(int q=k;q<5;++q)a[i][q]-=f*a[k][q];}}
        double d[4]{};for(int i=3;i>=0;--i){double v=a[i][4];for(int k=i+1;k<4;++k)v-=a[i][k]*d[k];d[i]=v/a[i][i];}
        double r=inv_[7][7]-M_[7][4]*lastCollectorSlope_*port[4];
        for(int t=0;t<4;++t){double di=0;for(int k=0;k<4;++k)di+=j[t][k]*d[k];r-=(M_[7][t]-M_[7][4]*lastCollectorSlope_*R_[4][t])*di;}
        return r;
    }
    bool converged()const{return lastConverged_;}
    double cathode()const{return v_[2];}
    double plate(int i)const{return v_[i];}
    unsigned failures()const{return failures_;}
private:
    static constexpr int N=12, Q=5;
    // Nodes Pbright,Pnormal,K,Tbright,Tnormal,Wbright,Wnormal,Mix,
    // Gbright,Gnormal,TremTap,TremCollector.
    // In physical Bassman mode node10 is the common input jack; Marshall
    // retains its original TremTap node10 and the identical legacy solve.
    static constexpr std::array<int,8> ca_={2,0,1,3,5,6,8,9},cb_={-1,3,4,5,7,10,-1,-1};
    int capacitorCount()const{return physicalInput_?8:6;}
    bool activeInput(int channel)const{return channel==0?(input_==0||input_==2||input_==3):(input_==1||input_==2||input_==4);}
    static constexpr int pn_[Q]={8,0,9,1,11},kn_[Q]={2,2,2,2,-1};
    static inline bool solveZeroGrid2x2(const double R[Q][Q],const double rhs[4],
        double gm0,double gp0,double gm1,double gp1,double& di1,double& di3) noexcept {
        const double a00=1.0+gm0*R[0][1]+gp0*R[1][1];
        const double a01=gm0*R[0][3]+gp0*R[1][3];
        const double a10=gm1*R[2][1]+gp1*R[3][1];
        const double a11=1.0+gm1*R[2][3]+gp1*R[3][3];
        const double det=a00*a11-a01*a10;
        if(!(std::abs(det)>1e-22))return false;
        const double invDet=1.0/det;
        const double r0=gm0*rhs[0]+gp0*rhs[1];
        const double r1=gm1*rhs[2]+gp1*rhs[3];
        di1=(a11*r0-a01*r1)*invDet;
        di3=(a00*r1-a10*r0)*invDet;
        return true;
    }
    void build(bool dc,bool resetPred=true){
        hasXc_=false;invAValid_=false;
        if(dc||resetPred){hasXCommitted_=false;xPredictReady_=false;solvedTrial_=false;}
        if(!dc){
            for(auto& e:buildCache_){
                if(e.valid&&e.rate==rate_&&e.epoch==configEpoch_){
                    e.stamp=++cacheStamp_;
                    capG_=e.capG;collectorLogG_=e.collectorLogG;port7_=e.port7;
                    for(int i=0;i<N;++i){for(int j=0;j<N;++j)inv_[i][j]=e.inv[i][j];for(int j=0;j<Q;++j)M_[i][j]=e.M[i][j];}
                    for(int i=0;i<Q;++i)for(int j=0;j<Q;++j)R_[i][j]=e.R[i][j];
                    capToVlin_=e.capToVlin;
                    invCol01_=e.invCol01;invCol7_=e.invCol7;invCol8_=e.invCol8;invCol9_=e.invCol9;invCol10_=e.invCol10;
                    mCol_=e.mCol;
                    updateHistVlin();
                    return;
                }
            }
        }
        double a[N][2*N]{};
        auto branch=[&](int u,int v,double g){a[u][u]+=g;if(v>=0){a[v][v]+=g;a[u][v]-=g;a[v][u]-=g;}};
        branch(0,-1,1e-5);branch(1,-1,1e-5);branch(2,-1,1/820.0);
        if(physicalInput_){
            for(int i=0;i<2;++i){
                if(activeInput(i)){
                    branch(8+i,10,input_>=3?1./68000:1./34000);
                    if(input_>=3)branch(8+i,-1,1./68000);
                }else branch(8+i,-1,1./34000);
            }
            if(input_<3)branch(10,-1,input_==2?2e-6:1e-6);
            if(sourceResistance_>0)branch(10,-1,1/sourceResistance_);
        }else{branch(8,-1,1/34000.0);branch(9,-1,1/34000.0);}
        for(int i=0;i<2;++i){double w=double(vol_[i])*vol_[i];branch(3+i,5+i,1/std::max(1e-3,1e6*(1-w)));branch(5+i,-1,1/std::max(1e-3,1e6*w));branch(5+i,7,1/270000.0);}
        // Normal-wiper tap: 100n, 10k, full 50k Intensity track and 33k.
        // Opening the original footswitch removes Q, not this passive load.
        if(!physicalInput_)branch(10,11,marshall_?1./(10000+50000*(1-depth_)):1.);
        branch(11,-1,marshall_?1./(33000+50000*depth_):1.);
        const double c[8]={250e-6,20e-9,20e-9,100e-12,marshall_?500e-12:0,marshall_?100e-9:0,inputCapacitance_,inputCapacitance_};
        for(int i=0;i<capacitorCount();++i){capG_[i]=dc?0:2*rate_*c[i];branch(ca_[i],cb_[i],capG_[i]);}
        // Rs=0 is an exact voltage boundary, not a small substitute resistor.
        if(physicalInput_&&sourceResistance_==0){for(int j=0;j<N;++j)a[10][j]=0;a[10][10]=1;}
        for(int i=0;i<N;++i)a[i][N+i]=1;
        for(int k=0;k<N;++k){int p=k;for(int j=k+1;j<N;++j)if(std::abs(a[j][k])>std::abs(a[p][k]))p=j;
            if(p!=k)for(int j=k;j<2*N;++j) { std::swap(a[p][j],a[k][j]); }
            double d=1.0/a[k][k];for(int j=k;j<2*N;++j)a[k][j]*=d;
            for(int i=0;i<N;++i)if(i!=k){const double m=a[i][k];if(m!=0.0)for(int j=k+1;j<2*N;++j)a[i][j]-=m*a[k][j];}}
        for(int i=0;i<N;++i)for(int j=0;j<N;++j)inv_[i][j]=a[i][N+j];
        // Current order Ig1,Ia1,Ig2,Ia2, flowing from their terminal to shared K.
        for(int i=0;i<N;++i)for(int j=0;j<Q;++j)M_[i][j]=inv_[i][pn_[j]]-(kn_[j]<0?0:inv_[i][kn_[j]]);
        for(int i=0;i<Q;++i)for(int j=0;j<Q;++j)R_[i][j]=M_[pn_[i]][j]-(kn_[i]<0?0:M_[kn_[i]][j]);
        for(int i=0;i<4;++i)port7_[i]=inv_[pn_[i]][7]-inv_[kn_[i]][7];
        collectorLogG_=std::log(R_[4][4]*1.98e-9/.027);
        capToVlin_={};
        invCol01_={};invCol7_={};invCol8_={};invCol9_={};invCol10_={};mCol_={};
        if(!marshall_){
            static constexpr std::array<int,6> kMap={0,1,2,3,6,7};
            for(int cIdx=0;cIdx<6;++cIdx){
                const int cap=kMap[cIdx];
                const int aNode=ca_[cap],bNode=cb_[cap];
                for(int i=0;i<11;++i){
                    capToVlin_[cIdx][i]=-inv_[i][aNode]+(bNode>=0?inv_[i][bNode]:0.0);
                }
            }
            for(int i=0;i<11;++i){
                invCol01_[i]=inv_[i][0]+inv_[i][1];
                invCol7_[i]=inv_[i][7];
                invCol8_[i]=inv_[i][8];
                invCol9_[i]=inv_[i][9];
                invCol10_[i]=inv_[i][10];
                for(int j=0;j<4;++j)mCol_[j][i]=M_[i][j];
            }
        }
        if(!dc){
            std::size_t victim=0;
            for(std::size_t idx=1;idx<buildCache_.size();++idx)
                if(!buildCache_[idx].valid||(buildCache_[victim].valid&&buildCache_[idx].stamp<buildCache_[victim].stamp))victim=idx;
            auto& dst=buildCache_[victim];
            dst.rate=rate_;dst.epoch=configEpoch_;dst.stamp=++cacheStamp_;dst.valid=true;
            dst.capG=capG_;dst.collectorLogG=collectorLogG_;dst.port7=port7_;
            for(int i=0;i<N;++i){for(int j=0;j<N;++j)dst.inv[i][j]=inv_[i][j];for(int j=0;j<Q;++j)dst.M[i][j]=M_[i][j];}
            for(int i=0;i<Q;++i)for(int j=0;j<Q;++j)dst.R[i][j]=R_[i][j];
            dst.capToVlin=capToVlin_;
            dst.invCol01=invCol01_;dst.invCol7=invCol7_;dst.invCol8=invCol8_;dst.invCol9=invCol9_;dst.invCol10=invCol10_;
            dst.mCol=mCol_;
            updateHistVlin();
        }
    }
    void updateHistVlin() noexcept {
        if(!marshall_){
#if defined(__AVX2__)
            __m256d acc0=_mm256_setzero_pd(),acc1=_mm256_setzero_pd(),acc2=_mm256_setzero_pd();
            for(int cIdx=0;cIdx<4;++cIdx){
                const double h=hist_[cIdx];
                if(h!=0.0){
                    const __m256d hv=_mm256_set1_pd(h);
                    acc0=_mm256_add_pd(acc0,_mm256_mul_pd(hv,_mm256_loadu_pd(&capToVlin_[cIdx][0])));
                    acc1=_mm256_add_pd(acc1,_mm256_mul_pd(hv,_mm256_loadu_pd(&capToVlin_[cIdx][4])));
                    acc2=_mm256_add_pd(acc2,_mm256_mul_pd(hv,_mm256_loadu_pd(&capToVlin_[cIdx][8])));
                }
            }
            if(physicalInput_){
                for(int idx=0;idx<2;++idx){
                    const double h=hist_[6+idx];
                    if(h!=0.0){
                        const __m256d hv=_mm256_set1_pd(h);
                        const int cIdx=4+idx;
                        acc0=_mm256_add_pd(acc0,_mm256_mul_pd(hv,_mm256_loadu_pd(&capToVlin_[cIdx][0])));
                        acc1=_mm256_add_pd(acc1,_mm256_mul_pd(hv,_mm256_loadu_pd(&capToVlin_[cIdx][4])));
                        acc2=_mm256_add_pd(acc2,_mm256_mul_pd(hv,_mm256_loadu_pd(&capToVlin_[cIdx][8])));
                    }
                }
            }
            alignas(32) double tail[4];
            _mm256_storeu_pd(&histVlin_[0],acc0);
            _mm256_storeu_pd(&histVlin_[4],acc1);
            _mm256_store_pd(tail,acc2);
            histVlin_[8]=tail[0];histVlin_[9]=tail[1];histVlin_[10]=tail[2];histVlin_[11]=0.0;
#else
            histVlin_.fill(0.0);
            for(int cIdx=0;cIdx<4;++cIdx){
                const double h=hist_[cIdx];
                if(h!=0.0)for(int i=0;i<11;++i)histVlin_[i]+=capToVlin_[cIdx][i]*h;
            }
            if(physicalInput_){
                for(int idx=0;idx<2;++idx){
                    const double h=hist_[6+idx];
                    if(h!=0.0)for(int i=0;i<11;++i)histVlin_[i]+=capToVlin_[4+idx][i]*h;
                }
            }
#endif
            return;
        }
        double hb[N]{};
        for(int i=0;i<capacitorCount();++i){hb[ca_[i]]-=hist_[i];if(cb_[i]>=0)hb[cb_[i]]+=hist_[i];}
        histVlin_.fill(0.0);
        for(int j=0;j<N-1;++j){const double hbj=hb[j];if(hbj!=0.0)for(int i=0;i<N;++i)histVlin_[i]+=inv_[i][j]*hbj;}
    }
    void currents(const std::array<double,Q>& x,double* c,double J[Q][Q])const{
        for(int i=0;i<2;++i){double ia,gm,gp;lut_.lookupIaAndDerivativesDouble(x[2*i],x[2*i+1],ia,gm,gp);
            c[2*i]=(x[2*i]>0?x[2*i]*x[2*i]/1000:0);c[2*i+1]=ia;
            J[2*i][2*i]=(x[2*i]>0?2*x[2*i]/1000:0);
            J[2*i+1][2*i]=gm;J[2*i+1][2*i+1]=gp;}
    }
    // Solve the monotone transistor/linear-port equation analytically through W.
    // Log-domain Lambert W avoids exponent overflow at pedal-level input swings.
    double collector(double target,double& slope) const noexcept {
        slope=0;if(!marshall_||!tremolo_)return 0;
        constexpr double vt=.027;
        const double resistance=R_[4][4];
        const double offset=collectorOffset_;
        const double a=target+resistance*offset;
        const double t=collectorLogG_+(a-base_)/vt;
        double w;
        if(t < -20) w=std::exp(t);
        else {
            w=t>1?t-std::log(t):std::exp(t);
            // Halley converges cubically; four bounded steps cover this initial guess.
            for(int k=0;k<4;++k){double f=w+std::log(w)-t;w-=f*w/(w+1+f/(2*(w+1)));}
        }
        slope=w/(resistance*(1+w));
        return (vt*w)/resistance-offset;
    }
    void solve(float input,bool dc,double mixerCurrent=0.0){
        const double in=dc?0:input*(physicalInput_?1.0:(input_>=3?.5:1.0));
        if(!marshall_){
            const double b0=supply_/100000;
            const double b8=(!physicalInput_&&(input_==0||input_==2||input_==3))?in/34000:0.0;
            const double b9=(!physicalInput_&&(input_==1||input_==2||input_==4))?in/34000:0.0;
            const double b10=physicalInput_?(sourceResistance_>0?in/sourceResistance_:in):0.0;
            double xl[4]{};
#if defined(__AVX2__)
            const __m256d vb0=_mm256_set1_pd(b0);
            __m256d vl0=_mm256_mul_pd(_mm256_load_pd(&invCol01_[0]),vb0);
            __m256d vl1=_mm256_mul_pd(_mm256_load_pd(&invCol01_[4]),vb0);
            __m256d vl2=_mm256_mul_pd(_mm256_load_pd(&invCol01_[8]),vb0);
            if(!dc){
                vl0=_mm256_add_pd(_mm256_load_pd(&histVlin_[0]),vl0);
                vl1=_mm256_add_pd(_mm256_load_pd(&histVlin_[4]),vl1);
                vl2=_mm256_add_pd(_mm256_load_pd(&histVlin_[8]),vl2);
            }
            auto addCol=[&](double coeff,const std::array<double,12>& col) noexcept {
                const __m256d vc=_mm256_set1_pd(coeff);
                vl0=_mm256_add_pd(vl0,_mm256_mul_pd(_mm256_load_pd(&col[0]),vc));
                vl1=_mm256_add_pd(vl1,_mm256_mul_pd(_mm256_load_pd(&col[4]),vc));
                vl2=_mm256_add_pd(vl2,_mm256_mul_pd(_mm256_load_pd(&col[8]),vc));
            };
            if(b8!=0.0)addCol(b8,invCol8_);
            if(b9!=0.0)addCol(b9,invCol9_);
            if(b10!=0.0)addCol(b10,invCol10_);
            if(mixerCurrent!=0.0)addCol(-mixerCurrent,invCol7_);
            const __m128d lo0=_mm256_castpd256_pd128(vl0);
            const __m128d hi0=_mm256_extractf128_pd(vl0,1);
            const __m128d lo2=_mm256_castpd256_pd128(vl2);
            const double v2=_mm_cvtsd_f64(hi0);
            xl[0]=_mm_cvtsd_f64(lo2)-v2;
            xl[1]=_mm_cvtsd_f64(lo0)-v2;
            xl[2]=_mm_cvtsd_f64(_mm_unpackhi_pd(lo2,lo2))-v2;
            xl[3]=_mm_cvtsd_f64(_mm_unpackhi_pd(lo0,lo0))-v2;
#else
            double vlin[11]{};
            for(int i=0;i<11;++i){
                double vi=(dc?0.0:histVlin_[i])+invCol01_[i]*b0;
                if(b8!=0.0)vi+=invCol8_[i]*b8;
                if(b9!=0.0)vi+=invCol9_[i]*b9;
                if(b10!=0.0)vi+=invCol10_[i]*b10;
                if(mixerCurrent!=0.0)vi-=invCol7_[i]*mixerCurrent;
                vlin[i]=vi;
            }
            for(int i=0;i<4;++i)xl[i]=vlin[pn_[i]]-vlin[kn_[i]];
#endif
            if(!dc){
                if(hasXc_&&invAValid_&&lastGg0_==0.0&&lastGg1_==0.0){
                    const double r0[4]={lastXc_[0]-xl[0],lastXc_[1]-xl[1],lastXc_[2]-xl[2],lastXc_[3]-xl[3]};
                    const double b0p=lastGm0_*r0[0]+lastGp0_*r0[1];
                    const double b1p=lastGm1_*r0[2]+lastGp1_*r0[3];
                    const double di1=invA00_*b0p+invA01_*b1p;
                    const double di3=invA10_*b0p+invA11_*b1p;
                    const double d0=r0[0]-R_[0][1]*di1-R_[0][3]*di3;
                    const double d1=r0[1]-R_[1][1]*di1-R_[1][3]*di3;
                    const double d2=r0[2]-R_[2][1]*di1-R_[2][3]*di3;
                    const double d3=r0[3]-R_[3][1]*di1-R_[3][3]*di3;
                    if(std::abs(d0)<0.2&&std::abs(d1)<2.0&&std::abs(d2)<0.2&&std::abs(d3)<2.0){
                        const double q1=lastGmp0_*d0*d1;
                        const double q3=lastGmp1_*d2*d3;
                        const double e1=invA00_*q1+invA01_*q3;
                        const double e3=invA10_*q1+invA11_*q3;
                        x_[0]-=d0+R_[0][1]*e1+R_[0][3]*e3;
                        x_[1]-=d1+R_[1][1]*e1+R_[1][3]*e3;
                        x_[2]-=d2+R_[2][1]*e1+R_[2][3]*e3;
                        x_[3]-=d3+R_[3][1]*e1+R_[3][3]*e3;
                    }
                }else if(!solvedTrial_&&xPredictReady_){
                    for(int i=0;i<4;++i)x_[i]+=xDelta_[i];
                }
                solvedTrial_=true;
            }
            double c[4]{},err=0;bool converged=false;
            double gg0=0,gm0=0,gp0=0,gmp0=0,gg1=0,gm1=0,gp1=0,gmp1=0;
            std::array<double,4> xcBuf{};
            lastCollectorSlope_=0.0;
            auto evalTriode=[&]() noexcept {
                double ia0,ia1;
                lut_.lookupIaAndDerivativesCrossDouble(x_[0],x_[1],ia0,gm0,gp0,gmp0);
                lut_.lookupIaAndDerivativesCrossDouble(x_[2],x_[3],ia1,gm1,gp1,gmp1);
                c[0]=x_[0]>0?x_[0]*x_[0]/1000.:0.;gg0=x_[0]>0?2.*x_[0]/1000.:0.;c[1]=ia0;
                c[2]=x_[2]>0?x_[2]*x_[2]/1000.:0.;gg1=x_[2]>0?2.*x_[2]/1000.:0.;c[3]=ia1;
            };
            for(int iter=0;iter<(dc?48:20);++iter){
                double res[4]{};
                evalTriode();
                err=0;
                for(int i=0;i<4;++i){
                    double xc=x_[i]+R_[i][1]*c[1]+R_[i][3]*c[3];
                    if(c[0]!=0.0)xc+=R_[i][0]*c[0];
                    if(c[2]!=0.0)xc+=R_[i][2]*c[2];
                    xcBuf[i]=xc;
                    const double r=xc-xl[i];
                    res[i]=r;
                    err=std::max(err,std::abs(r));
                }
                if(err<1e-9){converged=true;break;}
                double d[4]{};
                double di1=0.0,di3=0.0;
                if(gg0==0.0&&gg1==0.0&&solveZeroGrid2x2(R_,res,gm0,gp0,gm1,gp1,di1,di3)){
                    for(int i=0;i<4;++i)d[i]=res[i]-R_[i][1]*di1-R_[i][3]*di3;
                }else{
                    double a[4][5]{};
                    for(int i=0;i<4;++i){
                        a[i][0]=(i==0?1.:0.)+R_[i][0]*gg0+R_[i][1]*gm0;
                        a[i][1]=(i==1?1.:0.)+R_[i][1]*gp0;
                        a[i][2]=(i==2?1.:0.)+R_[i][2]*gg1+R_[i][3]*gm1;
                        a[i][3]=(i==3?1.:0.)+R_[i][3]*gp1;
                        a[i][4]=res[i];
                    }
                    for(int k=0;k<4;++k){int p=k;for(int j=k+1;j<4;++j)if(std::abs(a[j][k])>std::abs(a[p][k]))p=j;
                        if(p!=k)for(int j=k;j<5;++j)std::swap(a[p][j],a[k][j]);
                        for(int i=k+1;i<4;++i){double m=a[i][k]/a[k][k];for(int j=k;j<5;++j)a[i][j]-=m*a[k][j];}}
                    for(int i=3;i>=0;--i){double v=a[i][4];for(int j=i+1;j<4;++j)v-=a[i][j]*d[j];d[i]=v/a[i][i];}
                }
                double scale=1.0;
                if(std::abs(d[0])>2.0||std::abs(d[1])>30.0||std::abs(d[2])>2.0||std::abs(d[3])>30.0)[[unlikely]]{
                    for(int i=0;i<4;++i)scale=std::min(scale,(i%2?30.:2.)/std::max(1e-10,std::abs(d[i])));
                }
                for(int i=0;i<4;++i)x_[i]-=scale*d[i];
            }
            if(!converged)evalTriode();
            lastGg0_=gg0;lastGm0_=gm0;lastGp0_=gp0;lastGmp0_=gmp0;
            lastGg1_=gg1;lastGm1_=gm1;lastGp1_=gp1;lastGmp1_=gmp1;
            if(converged){
                lastXc_=xcBuf;hasXc_=true;
                if(gg0==0.0&&gg1==0.0){
                    const double a00=1.0+gm0*R_[0][1]+gp0*R_[1][1];
                    const double a01=gm0*R_[0][3]+gp0*R_[1][3];
                    const double a10=gm1*R_[2][1]+gp1*R_[3][1];
                    const double a11=1.0+gm1*R_[2][3]+gp1*R_[3][3];
                    const double det=a00*a11-a01*a10;
                    if(std::abs(det)>1e-22){
                        const double invDet=1.0/det;
                        invA00_=a11*invDet;invA01_=-a01*invDet;
                        invA10_=-a10*invDet;invA11_=a00*invDet;
                        invAValid_=true;
                    }else{
                        invAValid_=false;
                    }
                }else{
                    invAValid_=false;
                }
            }else{
                hasXc_=false;invAValid_=false;
            }
#if defined(__AVX2__)
            if(c[0]!=0.0)addCol(-c[0],mCol_[0]);
            addCol(-c[1],mCol_[1]);
            if(c[2]!=0.0)addCol(-c[2],mCol_[2]);
            addCol(-c[3],mCol_[3]);
            _mm256_store_pd(&v_[0],vl0);
            _mm256_store_pd(&v_[4],vl1);
            _mm256_store_pd(&v_[8],vl2);
#else
            for(int i=0;i<11;++i){double vi=vlin[i];for(int j=0;j<4;++j)vi-=mCol_[j][i]*c[j];v_[i]=vi;}
            v_[11]=0.0;
#endif
            lastConverged_=converged;
            if(err>=.01)++failures_;
            return;
        }
        double b[N]{},vlin[N]{},xl[Q]{};
        b[0]=b[1]=supply_/100000;
        if(mixerCurrent!=0.0)b[7]-=mixerCurrent;
        if(physicalInput_)b[10]=sourceResistance_>0?in/sourceResistance_:in;
        else{
        b[8]=(input_==0||input_==2||input_==3)?in/34000:0;
        b[9]=(input_==1||input_==2||input_==4)?in/34000:0;}
        if(!dc)for(int i=0;i<capacitorCount();++i){b[ca_[i]]-=hist_[i];if(cb_[i]>=0)b[cb_[i]]+=hist_[i];}
        for(int i=0;i<N;++i)for(int j=0;j<N;++j)vlin[i]+=inv_[i][j]*b[j];
        for(int i=0;i<Q;++i)xl[i]=vlin[pn_[i]]-(kn_[i]<0?0:vlin[kn_[i]]);
        double c[Q]{},err=0;bool converged=false;
        for(int iter=0;iter<(dc?48:20);++iter){
            double jac[Q][Q]{},a[4][5]{};currents(x_,c,jac);err=0;
            double target=xl[4];for(int j=0;j<4;++j)target-=R_[4][j]*c[j];
            double slope=0;c[4]=collector(target,slope);lastCollectorSlope_=slope;
            for(int i=0;i<4;++i){
                a[i][4]=x_[i]-xl[i];for(int j=0;j<Q;++j)a[i][4]+=R_[i][j]*c[j];
                for(int j=0;j<4;++j){a[i][j]=(i==j);for(int k=0;k<4;++k)a[i][j]+=(R_[i][k]-R_[i][4]*slope*R_[4][k])*jac[k][j];}
                err=std::max(err,std::abs(a[i][4]));
            }
            if(err<(marshall_?1e-5:1e-9)){converged=true;break;}
            for(int k=0;k<4;++k){int p=k;for(int j=k+1;j<4;++j)if(std::abs(a[j][k])>std::abs(a[p][k]))p=j;
                for(int j=k;j<5;++j)std::swap(a[p][j],a[k][j]);
                for(int i=k+1;i<4;++i){double m=a[i][k]/a[k][k];for(int j=k;j<5;++j)a[i][j]-=m*a[k][j];}}
            double d[4];for(int i=3;i>=0;--i){double v=a[i][4];for(int j=i+1;j<4;++j)v-=a[i][j]*d[j];d[i]=v/a[i][i];}
            double scale=1;for(int i=0;i<4;++i)scale=std::min(scale,(i%2?30.:2.)/std::max(1e-10,std::abs(d[i])));
            for(int i=0;i<4;++i)x_[i]-=scale*d[i];
        }
        // A converged iteration already evaluated c at the final x_. Reuse it.
        // If the iteration budget was exhausted, the final Newton update changed
        // x_, so refresh currents before reconstructing the physical node voltages.
        if(!converged){
            double jac[Q][Q]{};currents(x_,c,jac);
            double target=xl[4];for(int j=0;j<4;++j)target-=R_[4][j]*c[j];
            double slope;c[4]=collector(target,slope);lastCollectorSlope_=slope;
        }
        for(int i=0;i<N;++i){v_[i]=vlin[i];for(int j=0;j<Q;++j)v_[i]-=M_[i][j]*c[j];}
        lastConverged_=converged;
        if(err>=.01)++failures_;
    }
    double lastCollectorSlope_=0.0;bool lastConverged_=true;
    double lastGg0_=0,lastGm0_=0,lastGp0_=0,lastGmp0_=0.0,lastGg1_=0,lastGm1_=0,lastGp1_=0,lastGmp1_=0.0;
    std::array<double,4> lastXc_{};
    double invA00_=0.0,invA01_=0.0,invA10_=0.0,invA11_=0.0;
    bool hasXc_=false,invAValid_=false;
    bool tremolo_=false;float depth_=.5f;double base_=0,collectorOffset_=1.98e-9,collectorLogG_=0;
    bool marshall_;wdf::Triode2DLUT lut_;
    double supply_=325;
    bool physicalInput_=false;double sourceResistance_=0,inputCapacitance_=160e-12;
    double rate_=48000;int input_=0;std::array<float,2> vol_{.6f,0};
    struct BuildCacheEntry {
        double rate=0;uint64_t epoch=0,stamp=0;bool valid=false;
        double inv[N][N]{},M[N][Q]{},R[Q][Q]{};
        alignas(32) std::array<std::array<double,12>,6> capToVlin{};
        alignas(32) std::array<double,12> invCol01{},invCol7{},invCol8{},invCol9{},invCol10{};
        alignas(32) std::array<std::array<double,12>,4> mCol{};
        std::array<double,8> capG{};std::array<double,4> port7{};double collectorLogG=0;
    };
    std::array<BuildCacheEntry,4> buildCache_{};uint64_t configEpoch_=0,cacheStamp_=0;
    double inv_[N][N]{},M_[N][Q]{},R_[Q][Q]{};
    alignas(32) std::array<std::array<double,12>,6> capToVlin_{};
    alignas(32) std::array<double,12> invCol01_{},invCol7_{},invCol8_{},invCol9_{},invCol10_{};
    alignas(32) std::array<std::array<double,12>,4> mCol_{};
    std::array<double,4> prevXCommitted_{},xDelta_{};
    bool hasXCommitted_=false,xPredictReady_=false,solvedTrial_=false;
    alignas(32) std::array<double,N> histVlin_{};std::array<double,4> port7_{};
    std::array<double,8> capG_{},hist_{};std::array<double,Q>x_{};alignas(32) std::array<double,N>v_{};
    unsigned failures_=0;
};
}
