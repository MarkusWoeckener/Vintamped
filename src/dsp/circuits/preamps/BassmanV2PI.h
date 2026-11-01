#pragma once
#include "dsp/wdf/Triode12AX7.h"
#include <algorithm>
#include <array>
#include <cmath>

namespace dsp::circuits::preamps {
// Fender 5F6-A I-EG, pinned original: task/work/verification-2317/bassman-original.gif
// V2a/V2b, three-capacitor FMV, PI, presence and power-grid coupling form
// one network. The V1 mixer, supply rails, OT secondary and power-tube plate/
// screen characteristics are external boundaries. GE12AX7 plate surface;
// positive-grid currents retain the declared quadratic approximation.
class BassmanV2PI {
public:
    // Physical node order (output grids 16/17 are solved analytically):
    // K2a,P2a,K2b,PIg1,PIg2,PIk,PIp1,PIp2,slope,trebleTop,
    // toneOut,bass,mid,tail,feedback,presenceWiper,powerGrid1,powerGrid2.
    using Nodes=std::array<double,18>;
    struct InputPort { double voltage=0.0, resistance=0.0; };
    struct DrivePair { float drivePos,driveNeg,vG1,vG2; };
    struct CapacitorState { double voltage=0.0,current=0.0; };
    using Capacitors=std::array<CapacitorState,8>;
    static constexpr std::array<double,8> capacitances{
        250e-12,20e-9,20e-9,20e-9,100e-9,100e-9,100e-9,100e-9};
    static constexpr std::array<int,8> capA{2,8,8,3,4,15,6,7};
    static constexpr std::array<int,8> capB{9,11,12,10,14,-1,16,17};

    BassmanV2PI() noexcept { prepare(48000); }
    void prepare(double sampleRate) noexcept { rate_=std::max(1000.0,sampleRate); reset(); }
    void setTreble(float v) noexcept { setControl(treble_,v); }
    void setBass(float v) noexcept { setControl(bass_,v); }
    void setMiddle(float v) noexcept { setControl(mid_,v); }
    void setPresence(float v) noexcept {
        const double p=std::clamp(double(v),0.0,1.0);
        if(p==presence_)return;
        presence_=p;if(p==0)caps_[5]={};build(false);
    }
    float getTreble()const noexcept{return float(treble_);}
    float getBass()const noexcept{return float(bass_);}
    float getMiddle()const noexcept{return float(mid_);}
    float getPresence()const noexcept{return float(presence_);}
    void reset(double preamp=325,double piSupply=385,double bias=-48) noexcept {
        x_={1.17,181.8,182.4,42,42,44,255,245};caps_={};
        build(true);solve({},0,preamp,piSupply,bias,100);equilibrium_=nodes_;
        for(int i=0;i<8;++i)caps_[i]={voltage(i),0};
        build(false);
    }
    // Trials update the algebraic solution but never capacitor histories.
    // Repeated trials support an upstream coupled port; commit exactly once.
    DrivePair solveTrial(InputPort input,double secondary,double preamp=325,
                         double piSupply=385,double bias=-48) noexcept {
        solve(input,secondary,preamp,piSupply,bias,96);return drive();
    }
    void commit() noexcept {
        for(int i=0;i<8;++i){
            if(i==5&&presence_==0){caps_[i]={};continue;}
            const double v=voltage(i);
            caps_[i]={v,gcap_[i]*(v-caps_[i].voltage)-caps_[i].current};
        }
    }
    DrivePair processSample(InputPort input,double secondary,double preamp=325,
                            double piSupply=385,double bias=-48) noexcept {
        const auto d=solveTrial(input,secondary,preamp,piSupply,bias);commit();return d;
    }
    DrivePair processSample(float input,float secondary) noexcept {
        return processSample(InputPort{input,0},secondary);
    }
    const Nodes& getNodes()const noexcept{return nodes_;}
    const Nodes& getDCNodes()const noexcept{return equilibrium_;}
    const Capacitors& getCapacitors()const noexcept{return caps_;}
    bool converged()const noexcept{return converged_;}
    int getIterations()const noexcept{return iterations_;}
    double getResidualAmps()const noexcept{return residual_;}
    double getInputVoltage()const noexcept{return inputGrid_;}
    double getInputCurrent()const noexcept{return inputCurrent_;}
    double getSecondaryCurrent()const noexcept{return (secondary_-nodes_[14])/27000.;}
    double getPreampSupplyCurrent()const noexcept{return preampCurrent_;}
    double getPISupplyCurrent()const noexcept{return (piSupply_-nodes_[6])/82000.+(piSupply_-nodes_[7])/100000.;}
    // Differential input current of the solved complete stage, histories fixed.
    double getInputConductance()const noexcept {
        Vec b{},d{};b[0]=(inputGM_+inputGS_)*inputLambda_;b[1]=-inputGM_*inputLambda_;
        if(!dense(lastJac_,b,d))return 0;
        return inputGS_*inputLambda_*(1-d[0]);
    }
private:
    static constexpr int Q=8,L=16;
    using Vec=std::array<double,Q>;
    using Mat=std::array<Vec,Q>;
    struct Output {double grid,current,conductance;};
    wdf::Triode2DLUT tube_{wdf::makeGE12AX7Params()};
    double rate_=48000,treble_=.5,bass_=.5,mid_=.5,presence_=.5;
    Vec x_{};Nodes nodes_{},equilibrium_{};Capacitors caps_{};
    std::array<double,8> gcap_{};
    std::array<int,L+1> parent_{};
    std::array<int,L> map_{};
    int passiveCount_=0;
    Mat reduced_{},lastJac_{};
    Mat cross_{},inverse_{}; // cross: active x passive, inverse: passive block
    double inputGrid_=0,inputCurrent_=0,inputGM_=0,inputGS_=0,inputLambda_=1;
    double preampCurrent_=0,secondary_=0,piSupply_=385,bias_=-48;
    bool converged_=false;int iterations_=0;double residual_=0;
    double voltage(int i)const noexcept{return nodes_[capA[i]]-(capB[i]<0?0:nodes_[capB[i]]);}
    DrivePair drive()const noexcept{return {float(nodes_[17]-bias_),float(nodes_[16]-bias_),float(nodes_[17]),float(nodes_[16])};}
    void setControl(double& target,float v)noexcept{
        double p=std::clamp(double(v),0.,1.);if(p!=target){target=p;build(false);}
    }
    int root(int i)const noexcept{while(parent_[i]!=i)i=parent_[i];return i;}
    void join(int a,int b)noexcept{a=root(a);b=root(b);if(a!=b)parent_[a]=b;}
    static double ig(double v)noexcept{return v>0?v*v/1000.:0;}
    static double gs(double v)noexcept{return v>0?2*v/1000.:0;}
    static bool dense(Mat a,Vec b,Vec& x)noexcept{
        for(int k=0;k<Q;++k){int p=k;for(int i=k+1;i<Q;++i)if(std::abs(a[i][k])>std::abs(a[p][k]))p=i;
            if(!std::isfinite(a[p][k])||std::abs(a[p][k])<1e-22)return false;
            std::swap(a[k],a[p]);std::swap(b[k],b[p]);
            for(int i=k+1;i<Q;++i){double m=a[i][k]/a[k][k];for(int j=k+1;j<Q;++j)a[i][j]-=m*a[k][j];b[i]-=m*b[k];}}
        for(int i=Q-1;i>=0;--i){double v=b[i];for(int j=i+1;j<Q;++j)v-=a[i][j]*x[j];x[i]=v/a[i][i];}return true;
    }
    void build(bool dc)noexcept{
        for(int i=0;i<=L;++i)parent_[i]=i;
        // Exact zero-ohm pot endpoints, without epsilon resistors.
        if(treble_==0)join(10,11);if(treble_==1)join(9,10);
        if(mid_==0)join(12,L);
        const double bassTrack=1e6*bass_*bass_*bass_+25000*(1-mid_);
        if(bassTrack==0)join(11,12);
        if(presence_==0)join(15,L);if(presence_==1)join(15,14);
        std::array<int,L+1> indices;indices.fill(-2);indices[root(L)]=-1;
        for(int i=0;i<Q;++i)indices[root(i)]=i;
        passiveCount_=0;
        for(int i=0;i<L;++i){int r=root(i);if(indices[r]==-2)indices[r]=Q+passiveCount_++;map_[i]=indices[r];}
        std::array<std::array<double,L>,L> a{};
        auto branch=[&](int u,int v,double g){
            int i=map_[u],j=v<0?-1:map_[v];if(i==j)return;
            if(i>=0)a[i][i]+=g;if(j>=0)a[j][j]+=g;
            if(i>=0&&j>=0){a[i][j]-=g;a[j][i]-=g;}
        };
        auto resistor=[&](int u,int v,double r){if(r>0)branch(u,v,1/r);};
        resistor(0,-1,820);resistor(1,-1,100000);resistor(2,-1,100000);
        resistor(2,8,56000);resistor(9,10,250000*(1-treble_));resistor(10,11,250000*treble_);
        // Bass rheostat and unused upper middle-track section are exactly in
        // series: eliminating their degree-two junction preserves both parts.
        resistor(11,12,bassTrack);resistor(12,-1,25000*mid_);
        resistor(3,13,1e6);resistor(4,13,1e6);resistor(5,13,470);
        resistor(13,14,10000);resistor(14,-1,27000);
        resistor(14,15,5000*(1-presence_));resistor(15,-1,5000*presence_);
        resistor(6,-1,82000);resistor(7,-1,100000);
        for(int i=0;i<8;++i){gcap_[i]=dc?0:2*rate_*capacitances[i];if(i<6)branch(capA[i],capB[i],gcap_[i]);}
        Mat pp{};cross_={};inverse_={};
        for(int i=0;i<Q;++i){
            for(int j=0;j<Q;++j){reduced_[i][j]=a[i][j];cross_[i][j]=a[i][Q+j];pp[i][j]=a[Q+i][Q+j];}
            if(i>=passiveCount_)pp[i][i]=1;
        }
        for(int j=0;j<Q;++j){Vec b{},v{};b[j]=1;dense(pp,b,v);for(int i=0;i<Q;++i)inverse_[i][j]=v[i];}
        for(int i=0;i<Q;++i)for(int j=0;j<Q;++j)
            for(int p=0;p<passiveCount_;++p)for(int q=0;q<passiveCount_;++q)
                reduced_[i][j]-=cross_[i][p]*inverse_[p][q]*cross_[j][q];
    }
    Output output(double plate,double history,double bias,double gc)const noexcept{
        constexpr double g=1./220000.;const double a=gc+g,b=gc*plate-history+g*bias;
        const double grid=b<=0?b/a:2*b/(a+std::sqrt(a*a+4*b/1000));
        const double slope=gs(grid);return {grid,(grid-bias)*g+ig(grid),gc*(g+slope)/(a+slope)};
    }
    void evaluate(const Vec& x,const Vec& rhs,const std::array<double,8>& h,
                  InputPort input,double preamp,double bias,Vec& f,Mat& j,
                  Output& o1,Output& o2)noexcept{
        j=reduced_;for(int i=0;i<Q;++i){f[i]=-rhs[i];for(int k=0;k<Q;++k)f[i]+=reduced_[i][k]*x[k];}
        // V2 input grid current loads the upstream Thevenin port exactly for
        // its supplied resistance. Zero resistance is an explicit ideal port.
        const double target=input.voltage-x[0],r=std::max(0.,input.resistance);
        const double vg=target<=0?target:2*target/(1+std::sqrt(1+4*r*target/1000));
        const double g=gs(vg),lambda=1/(1+r*g);
        double ia,gm,gp;tube_.lookupIaAndDerivativesDouble(vg,x[1]-x[0],ia,gm,gp);
        const double grid=ig(vg);
        inputGrid_=x[0]+vg;inputCurrent_=grid;inputGM_=gm;inputGS_=g;inputLambda_=lambda;
        f[0]-=ia+grid;f[1]+=ia;
        j[0][0]+=(gm+g)*lambda+gp;j[0][1]-=gp;
        j[1][0]-=gm*lambda+gp;j[1][1]+=gp;
        // V2b is directly coupled to V2a's plate. Its plate sits at preamp B+.
        const double vg2=x[1]-x[2];tube_.lookupIaAndDerivativesDouble(vg2,preamp-x[2],ia,gm,gp);
        const double grid2=ig(vg2),g2=gs(vg2);
        f[1]+=grid2;f[2]-=ia+grid2;
        j[1][1]+=g2;j[1][2]-=g2;j[2][1]-=gm+g2;j[2][2]+=gm+gp+g2;
        preampCurrent_=(preamp-x[1])/100000+ia;
        for(int section=0;section<2;++section){
            const int gridNode=3+section,plate=6+section,k=5;
            const double v=x[gridNode]-x[k];tube_.lookupIaAndDerivativesDouble(v,x[plate]-x[k],ia,gm,gp);
            const double current=ig(v),slope=gs(v);
            f[plate]+=ia;f[gridNode]+=current;f[k]-=ia+current;
            j[plate][gridNode]+=gm;j[plate][plate]+=gp;j[plate][k]-=gm+gp;
            j[gridNode][gridNode]+=slope;j[gridNode][k]-=slope;
            j[k][gridNode]-=gm+slope;j[k][plate]-=gp;j[k][k]+=gm+gp+slope;
        }
        o1=output(x[6],h[6],bias,gcap_[6]);o2=output(x[7],h[7],bias,gcap_[7]);
        f[6]+=o1.current;j[6][6]+=o1.conductance;f[7]+=o2.current;j[7][7]+=o2.conductance;
    }
    void solve(InputPort input,double secondary,double preamp,double piSupply,double bias,int limit)noexcept{
        secondary_=secondary;piSupply_=piSupply;bias_=bias;
        std::array<double,8> h{};std::array<double,L> b{};
        for(int i=0;i<8;++i)h[i]=gcap_[i]*caps_[i].voltage+caps_[i].current;
        b[1]=preamp/100000;b[6]=piSupply/82000;b[7]=piSupply/100000;
        if(map_[14]>=0)b[map_[14]]+=secondary/27000;
        for(int i=0;i<6;++i){int u=map_[capA[i]],v=capB[i]<0?-1:map_[capB[i]];
            if(u>=0)b[u]+=h[i];if(v>=0)b[v]-=h[i];}
        Vec rhs{},ip{};
        for(int i=0;i<passiveCount_;++i)for(int j=0;j<passiveCount_;++j)ip[i]+=inverse_[i][j]*b[Q+j];
        for(int i=0;i<Q;++i){rhs[i]=b[i];for(int j=0;j<passiveCount_;++j)rhs[i]-=cross_[i][j]*ip[j];}
        Vec f{},delta{},best=x_;Mat jac{};Output o1{},o2{};converged_=false;double bestError=1e100;
        for(iterations_=0;iterations_<limit;++iterations_){
            if(iterations_==32)x_=best;
            evaluate(x_,rhs,h,input,preamp,bias,f,jac,o1,o2);
            residual_=0;for(double v:f)residual_=std::max(residual_,std::abs(v));
            if(residual_<1e-12){converged_=true;break;}
            if(residual_<bestError){bestError=residual_;best=x_;}
            for(double& v:f)v=-v;if(!dense(jac,f,delta))break;
            double scale=1;
            for(int i=0;i<Q;++i){const double bound=(i==1||i==2||i>=6)?50:(i==0?5:15);
                if(std::abs(delta[i])>bound)scale=std::min(scale,bound/std::abs(delta[i]));}
            if(iterations_<32){for(int i=0;i<Q;++i)x_[i]+=scale*delta[i];continue;}
            // A hard input step can cross the low-plate-voltage knee. Backtrack
            // on physical KCL instead of cycling between two LUT cells.
            Vec candidate{},trialF{};Mat trialJ{};Output trial1{},trial2{};
            for(int back=0;back<12;++back){
                for(int i=0;i<Q;++i)candidate[i]=x_[i]+scale*delta[i];
                evaluate(candidate,rhs,h,input,preamp,bias,trialF,trialJ,trial1,trial2);
                double error=0;for(double v:trialF)error=std::max(error,std::abs(v));
                if(error<1e-12||error<residual_*(1-1e-4*scale))break;
                scale*=.5;
            }
            x_=candidate;
        }
        if(!converged_){evaluate(x_,rhs,h,input,preamp,bias,f,jac,o1,o2);residual_=0;
            for(double v:f)residual_=std::max(residual_,std::abs(v));converged_=residual_<1e-12;}
        lastJac_=jac;
        Vec pb{},pv{};
        for(int i=0;i<passiveCount_;++i){pb[i]=b[Q+i];for(int j=0;j<Q;++j)pb[i]-=cross_[j][i]*x_[j];}
        for(int i=0;i<passiveCount_;++i)for(int j=0;j<passiveCount_;++j)pv[i]+=inverse_[i][j]*pb[j];
        for(int i=0;i<L;++i){int m=map_[i];nodes_[i]=m<0?0:m<Q?x_[m]:pv[m-Q];}
        nodes_[16]=o1.grid;nodes_[17]=o2.grid;
    }
};
} // namespace dsp::circuits::preamps
