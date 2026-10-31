#pragma once
#include "dsp/wdf/Triode12AX7.h"
#include <array>
#include <algorithm>
#include <cmath>

namespace dsp::circuits::preamps {
// Two triodes with the actual single 820R/250u shared cathode, both 100k
// plate loads, both coupling capacitors, both 1M volumes and 270k mixers.
// Linear nodes are eliminated once per control change, not approximated by
// two independent cathodes or a muted second-channel resistor.
class DualInputStage {
public:
    explicit DualInputStage(bool marshall=false):marshall_(marshall),lut_(marshall?wdf::TriodeKorenParameters{}:wdf::make12AY7Params()) {prepare(48000);}
    void prepare(double rate){rate_=rate;build(false);reset();}
    void setVolumes(float bright,float normal){
        if(bright==vol_[0]&&normal==vol_[1])return;
        vol_={std::clamp(bright,0.f,1.f),std::clamp(normal,0.f,1.f)};build(false);
    }
    // 0 Bright high,1 Normal high,2 both high (external Y cable),3 Bright low,4 Normal low.
    void setInput(int i){input_=std::clamp(i,0,4);}
    void reset(){
        hist_.fill(0);build(true);x_={-1.5,180,-1.5,180};solve(0,true);
        auto dc=v_;build(false);
        for(int i=0;i<5;++i)hist_[i]=-capG_[i]*(dc[ca_[i]]-(cb_[i]<0?0:dc[cb_[i]]));
        failures_=0;
    }
    float processSample(float in){solve(in,false);
        for(int i=0;i<5;++i)hist_[i]=-2*capG_[i]*(v_[ca_[i]]-(cb_[i]<0?0:v_[cb_[i]]))-hist_[i];
        return float(v_[7]);
    }
    double cathode()const{return v_[2];}
    double plate(int i)const{return v_[i];}
    unsigned failures()const{return failures_;}
private:
    static constexpr int N=10;
    // Nodes Pbright,Pnormal,K,Tbright,Tnormal,Wbright,Wnormal,Mix,Gbright,Gnormal.
    static constexpr std::array<int,5> ca_={2,0,1,3,5},cb_={-1,3,4,5,7};
    static constexpr int pn_[4]={8,0,9,1},kn_=2;
    void build(bool dc){
        double a[N][2*N]{};
        auto branch=[&](int u,int v,double g){a[u][u]+=g;if(v>=0){a[v][v]+=g;a[u][v]-=g;a[v][u]-=g;}};
        branch(0,-1,1e-5);branch(1,-1,1e-5);branch(2,-1,1/820.0);
        branch(8,-1,1/34000.0);branch(9,-1,1/34000.0);
        for(int i=0;i<2;++i){double w=double(vol_[i])*vol_[i];branch(3+i,5+i,1/std::max(1e-3,1e6*(1-w)));branch(5+i,-1,1/std::max(1e-3,1e6*w));branch(5+i,7,1/270000.0);}
        const double c[5]={250e-6,20e-9,20e-9,100e-12,marshall_?500e-12:0};
        for(int i=0;i<5;++i){capG_[i]=dc?0:2*rate_*c[i];branch(ca_[i],cb_[i],capG_[i]);}
        for(int i=0;i<N;++i)a[i][N+i]=1;
        for(int k=0;k<N;++k){int p=k;for(int j=k+1;j<N;++j)if(std::abs(a[j][k])>std::abs(a[p][k]))p=j;
            for(int j=0;j<2*N;++j) { std::swap(a[p][j],a[k][j]); }
            double d=a[k][k];for(int j=0;j<2*N;++j)a[k][j]/=d;
            for(int i=0;i<N;++i)if(i!=k){double m=a[i][k];for(int j=0;j<2*N;++j)a[i][j]-=m*a[k][j];}}
        for(int i=0;i<N;++i)for(int j=0;j<N;++j)inv_[i][j]=a[i][N+j];
        // Current order Ig1,Ia1,Ig2,Ia2, flowing from their terminal to shared K.
        for(int i=0;i<N;++i)for(int j=0;j<4;++j)M_[i][j]=inv_[i][pn_[j]]-inv_[i][kn_];
        for(int i=0;i<4;++i)for(int j=0;j<4;++j)R_[i][j]=M_[pn_[i]][j]-M_[kn_][j];
    }
    void currents(const std::array<double,4>& x,double* c,double J[4][4])const{
        for(int i=0;i<2;++i){float ia,gm,gp;lut_.lookupIaAndDerivatives(float(x[2*i]),float(x[2*i+1]),ia,gm,gp);
            c[2*i]=wdf::Triode2DLUT::computeGridCurrent(float(x[2*i]),1000);c[2*i+1]=ia;
            J[2*i][2*i]=wdf::Triode2DLUT::computeGridConductance(float(x[2*i]),1000);
            J[2*i+1][2*i]=gm;J[2*i+1][2*i+1]=gp;}
    }
    void solve(float input,bool dc){
        double b[N]{},vlin[N]{},xl[4]{};
        b[0]=b[1]=(marshall_?310.:325.)/100000;
        const double in=dc?0:input*(input_>=3?.5:1.0);
        b[8]=(input_==0||input_==2||input_==3)?in/34000:0;
        b[9]=(input_==1||input_==2||input_==4)?in/34000:0;
        if(!dc)for(int i=0;i<5;++i){b[ca_[i]]-=hist_[i];if(cb_[i]>=0)b[cb_[i]]+=hist_[i];}
        for(int i=0;i<N;++i)for(int j=0;j<N;++j)vlin[i]+=inv_[i][j]*b[j];
        for(int i=0;i<4;++i)xl[i]=vlin[pn_[i]]-vlin[kn_];
        double c[4]{},err=0;
        for(int iter=0;iter<(dc?48:10);++iter){
            double jac[4][4]{},a[4][5]{};currents(x_,c,jac);err=0;
            for(int i=0;i<4;++i){a[i][4]=x_[i]-xl[i];for(int j=0;j<4;++j){a[i][4]+=R_[i][j]*c[j];a[i][j]=(i==j);for(int k=0;k<4;++k)a[i][j]+=R_[i][k]*jac[k][j];}err=std::max(err,std::abs(a[i][4]));}
            if(err<1e-5)break;
            for(int k=0;k<4;++k){int p=k;for(int j=k+1;j<4;++j)if(std::abs(a[j][k])>std::abs(a[p][k]))p=j;
                for(int j=k;j<5;++j) { std::swap(a[p][j],a[k][j]); }
                for(int i=k+1;i<4;++i){double m=a[i][k]/a[k][k];for(int j=k;j<5;++j)a[i][j]-=m*a[k][j];}}
            double d[4];for(int i=3;i>=0;--i){double v=a[i][4];for(int j=i+1;j<4;++j)v-=a[i][j]*d[j];d[i]=v/a[i][i];}
            double scale=1;for(int i=0;i<4;++i)scale=std::min(scale,(i%2?30.:2.)/std::max(1e-10,std::abs(d[i])));
            for(int i=0;i<4;++i)x_[i]-=scale*d[i];
        }
        double jac[4][4]{};currents(x_,c,jac);
        for(int i=0;i<N;++i){v_[i]=vlin[i];for(int j=0;j<4;++j)v_[i]-=M_[i][j]*c[j];}
        if(err>=.01)++failures_;
    }
    bool marshall_;wdf::Triode2DLUT lut_;
    double rate_=48000;int input_=0;std::array<float,2> vol_{.6f,0};
    double inv_[N][N]{},M_[N][4]{},R_[4][4]{};
    std::array<double,5> capG_{},hist_{};std::array<double,4>x_{};std::array<double,N>v_{};
    unsigned failures_=0;
};
}
