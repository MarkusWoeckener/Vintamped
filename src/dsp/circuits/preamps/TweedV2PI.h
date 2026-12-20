#pragma once
#include "dsp/wdf/Triode12AX7.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <utility>
#if defined(__AVX2__)
#include <immintrin.h>
#endif

namespace dsp::circuits::preamps {
// Fender 5F6-A I-EG, pinned original: task/work/verification-2317/bassman-original.gif
// V2a/V2b, three-capacitor FMV, PI, presence and power-grid coupling form
// one network. The V1 mixer, supply rails, OT secondary and power-tube plate/
// screen characteristics are external boundaries. GE12AX7 plate surface;
// positive-grid currents retain the declared quadratic approximation.
class TweedV2PI {
public:
    // Physical node order (output grids 16/17 are solved analytically):
    // K2a,P2a,K2b,PIg1,PIg2,PIk,PIp1,PIp2,slope,trebleTop,
    // toneOut,bass,mid,tail,feedback,presenceWiper,powerGrid1,powerGrid2.
    using Nodes=std::array<double,18>;
    struct InputPort { double voltage=0.0, resistance=0.0; };
    struct DrivePair { float drivePos,driveNeg;double vG1,vG2; };
    struct CapacitorState { double voltage=0.0,current=0.0; };
    using Capacitors=std::array<CapacitorState,8>;
    static constexpr std::array<double,8> capacitances{
        250e-12,20e-9,20e-9,20e-9,100e-9,100e-9,100e-9,100e-9};
    static constexpr std::array<int,8> capA{2,8,8,3,4,15,6,7};
    static constexpr std::array<int,8> capB{9,11,12,10,14,-1,16,17};

    TweedV2PI() noexcept { prepare(48000); }
    void prepare(double sampleRate) noexcept { rate_=std::max(1000.0,sampleRate); reset(); }
    void setIntegrationRate(double rate)noexcept{rate=std::max(1000.,rate);if(rate==rate_)return;rate_=rate;build(false);}
    void setTreble(float v) noexcept { setControl(treble_,v); }
    void setBass(float v) noexcept { setControl(bass_,v); }
    void setMiddle(float v) noexcept { setControl(mid_,v); }
    void setPresence(float v) noexcept {
        const double p=std::clamp(double(v),0.0,1.0);
        if(p==presence_)return;
        presence_=p;if(p==0)caps_[5]={};++controlEpoch_;build(false);
    }
    bool matchesPresence(float v) const noexcept {
        return std::clamp(double(v),0.0,1.0)==presence_;
    }
    static inline double predictQuadPer2(double v1, double v3, double v4) noexcept {
        return 2.0 * v1 - 2.0 * v3 + v4;
    }
    struct TrialState {
        std::array<double,8> x{};
        Nodes nodes{};
        std::array<double,15> dynamicState{},dynamicResidual{};
        InputPort dynamicInput{};
        double dynamicPreamp=325,dynamicPI=385,dynamicBias=-48;
        double inputGrid=0,inputCurrent=0,inputGM=0,inputGS=0,inputLambda=1;
        double preampCurrent=0,secondary=0,piSupply=385,bias=-48,jointResidual=0,residual=0;
        int iterations=0;
        bool dynamicReady=false,jointHistoryReady=false,converged=false;
        bool lastDynamicClean=false;
    };
    TrialState saveTrialState() const noexcept {
        return {x_,nodes_,dynamicState_,dynamicResidual_,dynamicInput_,dynamicPreamp_,dynamicPI_,dynamicBias_,
                inputGrid_,inputCurrent_,inputGM_,inputGS_,inputLambda_,preampCurrent_,secondary_,piSupply_,bias_,
                jointResidual_,residual_,iterations_,dynamicReady_,jointHistoryReady_,converged_,
                lastDynamicClean_};
    }
    void restoreTrialState(const TrialState& s) noexcept {
        x_=s.x;nodes_=s.nodes;dynamicState_=s.dynamicState;dynamicResidual_=s.dynamicResidual;
        dynamicInput_=s.dynamicInput;dynamicPreamp_=s.dynamicPreamp;dynamicPI_=s.dynamicPI;dynamicBias_=s.dynamicBias;
        inputGrid_=s.inputGrid;inputCurrent_=s.inputCurrent;inputGM_=s.inputGM;inputGS_=s.inputGS;inputLambda_=s.inputLambda;
        preampCurrent_=s.preampCurrent;secondary_=s.secondary;piSupply_=s.piSupply;bias_=s.bias;
        jointResidual_=s.jointResidual;residual_=s.residual;iterations_=s.iterations;
        dynamicReady_=s.dynamicReady;jointHistoryReady_=s.jointHistoryReady;converged_=s.converged;
        lastDynamicClean_=s.lastDynamicClean;
        factoredJacValid_=false;lastJacFromDynamic_=false;
    }
    void invalidateFactoredJacobian() noexcept { factoredJacValid_=false; }
    float getTreble()const noexcept{return float(treble_);}
    float getBass()const noexcept{return float(bass_);}
    float getMiddle()const noexcept{return float(mid_);}
    float getPresence()const noexcept{return float(presence_);}
    void reset(double preamp=325,double piSupply=385,double bias=-48) noexcept {
        dynamicJacobianBuf_[0]={};dynamicJacobianBuf_[1]={};activeJac_=0;factoredJacValid_=false;lastJacFromDynamic_=false;
        histDynCount_=0;histDynHead_=0;lastDynamicClean_=false;
        x_={1.17,181.8,182.4,42,42,44,255,245};caps_={};
        build(true);solve({},0,preamp,piSupply,bias,100);equilibrium_=nodes_;
        for(int i=0;i<8;++i)caps_[i]={voltage(i),0};
        build(false);jointCommitted_=jointPrevious_=x_;jointPredictionReady_=false;jointWasUsed_=false;
    }
    // Trials update the algebraic solution but never capacitor histories.
    // Repeated trials support an upstream coupled port; commit exactly once.
    DrivePair solveTrial(InputPort input,double secondary,double preamp=325,
                         double piSupply=385,double bias=-48) noexcept {
        solve(input,secondary,preamp,piSupply,bias,96);return drive();
    }
    // SCRATCH ONLY: callback returns secondary residual and derivatives with
    // respect to secondary and the TWO power grids, NFB current held fixed.
    template<class OutputCallback>
    DrivePair solveJointTrial(InputPort input,double& secondary,OutputCallback&& output,
        double preamp=325,double piSupply=385,double bias=-48,int jointLimit=40) noexcept {
        piSupply_=piSupply;bias_=bias;
        const int fb=map_[14]-Q;
        if(!jointHistoryReady_){
            if(jointPredictionReady_){for(int i=0;i<Q;++i){const double bound=(i==1||i==2||i>=6)?50:(i==0?5:15);x_[i]=jointCommitted_[i]+std::clamp(jointCommitted_[i]-jointPrevious_[i],-bound,bound);}}
            jointWasUsed_=true;
            updateJointHistory();
            jointHistoryReady_=true;
        }
        const auto& h=jointH_;const auto& ip=jointIp_;
        const auto& ipS=jointIpS_;const auto& rhsS=jointRhsS_;const auto& fbX=jointFbX_;
        Vec rhsBase=jointRhs_;rhsBase[1]+=preamp/100000;rhsBase[6]+=piSupply/82000;rhsBase[7]+=piSupply/100000;
        Vec f{},delta{},rhs{},evaluatedX=x_;double evaluatedSecondary=secondary;Mat jac{};Output o1{},o2{};converged_=false;
        for(iterations_=0;iterations_<jointLimit;++iterations_){
            evaluatedX=x_;evaluatedSecondary=secondary;
            for(int i=0;i<Q;++i)rhs[i]=rhsBase[i]+rhsS[i]*secondary;
            evaluate(x_,rhs,h,input,preamp,bias,f,jac,o1,o2);
            double feedback=ip[fb]+ipS[fb]*secondary;
            for(int i=0;i<Q;++i)feedback+=fbX[i]*x_[i];
            const auto out=output(o2.grid,o1.grid,(secondary-feedback)/27000.,secondary);
            residual_=0;for(double v:f)residual_=std::max(residual_,std::abs(v));
            jointResidual_=std::abs(out.residual);
            if(residual_<1e-12&&jointResidual_<1e-7&&out.powerResidual<1e-9&&out.ok){converged_=true;break;}
            const double fs=out.dSecondary+out.dFeedback*(1-ipS[fb])/27000.;
            Vec fx{};for(int i=0;i<Q;++i)fx[i]=-out.dFeedback*fbX[i]/27000.;
            fx[6]+=out.dGrid2*gcap_[6]/(gcap_[6]+1./220000.+gs(o1.grid));
            fx[7]+=out.dGrid1*gcap_[7]/(gcap_[7]+1./220000.+gs(o2.grid));
            if(!std::isfinite(fs)||std::abs(fs)<1e-16)break;
            Mat joint=jac;Vec right{};
            for(int i=0;i<Q;++i){
                const double rvs=-rhsS[i];right[i]=-f[i]+rvs*out.newtonResidual/fs;
                for(int j=0;j<Q;++j)joint[i][j]-=rvs*fx[j]/fs;
            }
            if(!dense(joint,right,delta))break;
            double ds=-out.newtonResidual;for(int i=0;i<Q;++i)ds-=fx[i]*delta[i];ds/=fs;
            double scale=std::min(1.,20./std::max(1e-20,std::abs(ds)));
            for(int i=0;i<Q;++i){double bound=(i==1||i==2||i>=6)?50:(i==0?5:15);if(std::abs(delta[i])>bound)scale=std::min(scale,bound/std::abs(delta[i]));}
            const double oldMerit=std::max({residual_,jointResidual_*1e-5,out.powerResidual*1e-3});
            const double dg1=delta[7]*gcap_[7]/(gcap_[7]+1./220000.+gs(o2.grid));
            const double dg2=delta[6]*gcap_[6]/(gcap_[6]+1./220000.+gs(o1.grid));
            double dnfb=(1-ipS[fb])*ds;for(int i=0;i<Q;++i)dnfb-=fbX[i]*delta[i];dnfb/=27000.;
            output.beginStep();
            const Vec oldX=x_;const double oldSecondary=secondary;
            bool accepted=false;
            for(int back=0;back<14;++back){
                Vec candidate{},trialF{},trialRhs{};Mat trialJac{};Output trial1{},trial2{};
                const double candidateS=oldSecondary+scale*ds;
                for(int i=0;i<Q;++i){candidate[i]=oldX[i]+scale*delta[i];trialRhs[i]=rhsBase[i]+rhsS[i]*candidateS;}
                evaluate(candidate,trialRhs,h,input,preamp,bias,trialF,trialJac,trial1,trial2);
                double feedbackTrial=ip[fb]+ipS[fb]*candidateS;
                for(int i=0;i<Q;++i)feedbackTrial+=fbX[i]*candidate[i];
                output.step(dg1,dg2,dnfb,ds,scale);
                const auto trialOut=output(trial2.grid,trial1.grid,(candidateS-feedbackTrial)/27000.,candidateS);
                double trialNorm=0;for(double v:trialF)trialNorm=std::max(trialNorm,std::abs(v));
                const double trialJoint=std::abs(trialOut.residual),merit=std::max({trialNorm,trialJoint*1e-5,trialOut.powerResidual*1e-3});
                if(trialOut.ok&&(merit<oldMerit*(1-1e-4*scale)||(trialNorm<1e-12&&trialJoint<1e-7&&trialOut.powerResidual<1e-9))){
                    x_=candidate;secondary=candidateS;evaluatedX=x_;evaluatedSecondary=secondary;
                    f=trialF;jac=trialJac;o1=trial1;o2=trial2;residual_=trialNorm;jointResidual_=trialJoint;
                    converged_=trialNorm<1e-12&&trialJoint<1e-7&&trialOut.powerResidual<1e-9;accepted=true;break;
                }
                scale*=.5;
            }
            if(!accepted){
                x_=oldX;secondary=oldSecondary;evaluatedX=x_;evaluatedSecondary=secondary;
                evaluate(x_,rhs,h,input,preamp,bias,f,jac,o1,o2);
                output.step(0,0,0,0,0);output(o2.grid,o1.grid,(secondary-feedback)/27000.,secondary);break;
            }
            if(converged_)break;
        }
        secondary_=evaluatedSecondary;lastJac_=jac;lastJacFromDynamic_=false;
        Vec pv{};
        for(int i=0;i<passiveCount_;++i){
            double v=jointIp_[i]+jointIpS_[i]*evaluatedSecondary;
            for(int j=0;j<Q;++j)v+=passiveFromXCol_[j][i]*evaluatedX[j];
            pv[i]=v;
        }
        for(int i=0;i<L;++i){int m=map_[i];nodes_[i]=m<0?0:m<Q?evaluatedX[m]:pv[m-Q];}
        nodes_[16]=o1.grid;nodes_[17]=o2.grid;return drive();
    }
    double getJointResidual()const noexcept{return jointResidual_;}

    using DynamicState=std::array<double,15>;
    using DynamicMatrix=std::array<DynamicState,15>;
    const DynamicState& getDynamicState()const noexcept{return dynamicState_;}
    const DynamicState& getDynamicResidual()const noexcept{return dynamicResidual_;}
    const DynamicMatrix& getDynamicJacobian()const noexcept{return dynamicJacobianBuf_[activeJac_];}
    static bool dynamicDense(DynamicMatrix a,DynamicState b,DynamicState& x)noexcept{
        for(int k=0;k<15;++k){int p=k;for(int i=k+1;i<15;++i)if(std::abs(a[i][k])>std::abs(a[p][k]))p=i;
            if(!std::isfinite(a[p][k])||std::abs(a[p][k])<1e-22)return false;
            std::swap(a[k],a[p]);std::swap(b[k],b[p]);for(int i=k+1;i<15;++i){double m=a[i][k]/a[k][k];for(int j=k+1;j<15;++j)a[i][j]-=m*a[k][j];b[i]-=m*b[k];}}
        for(int i=14;i>=0;--i){double v=b[i];for(int j=i+1;j<15;++j)v-=a[i][j]*x[j];x[i]=v/a[i][i];}return true;
    }
    // Exact block elimination: two independent local3x3 plate/screen/grid
    // blocks, then the9x9 PI/secondary Schur system. Dense pivoted fallback
    // remains available for a singular local block or bad backward residual.
    // Exact original 15-node support, before either Schur elimination.
    inline static constexpr std::array<unsigned,15> dynamicSupportMasks{
        3,7,14,316,312,504,16488,2224,32568,3896,3584,2688,28984,28672,20544};
    template<std::size_t Row,std::size_t... Col>
    static bool dynamicSupportRow(const DynamicMatrix& matrix,std::index_sequence<Col...>)noexcept{
        return (([&]{if constexpr((dynamicSupportMasks[Row]&(1u<<Col))==0)return matrix[Row][Col]==0;else return true;}())&&...);
    }
    template<std::size_t... Row>
    static bool dynamicHasSupport(const DynamicMatrix& matrix,std::index_sequence<Row...>)noexcept{
        return (dynamicSupportRow<Row>(matrix,std::make_index_sequence<15>{})&&...);
    }
    template<std::size_t Row,std::size_t... Col>
    static bool dynamicResidualRow(const DynamicMatrix& matrix,const DynamicState& right,const DynamicState& result,std::index_sequence<Col...>)noexcept{
        double residual=-right[Row],norm=std::abs(right[Row]);
        // Comma-fold preserves the original ascending column accumulation.
        (([&]{if constexpr((dynamicSupportMasks[Row]&(1u<<Col))!=0){const double product=matrix[Row][Col]*result[Col];residual+=product;norm+=std::abs(product);}}()),...);
        return std::isfinite(residual)&&std::abs(residual)<=1e-10*std::max(1e-20,norm);
    }
    template<std::size_t... Row>
    static bool dynamicBackwardResidual(const DynamicMatrix& matrix,const DynamicState& right,const DynamicState& result,std::index_sequence<Row...>)noexcept{
        // Omitted zero*Inf/NaN products must never hide a nonfinite solution.
        for(double value:result)if(!std::isfinite(value))return false;
        return (dynamicResidualRow<Row>(matrix,right,result,std::make_index_sequence<15>{})&&...);
    }
    template<bool CheckSupport=true>
    static bool dynamicCondensedImpl(const DynamicMatrix& matrix,const DynamicState& right,DynamicState& result)noexcept{
        if constexpr(CheckSupport){
            if(!dynamicHasSupport(matrix,std::make_index_sequence<15>{}))return dynamicDense(matrix,right,result);
        }
        std::array<std::array<double,10>,9> a{};
        for(int i=0;i<9;++i){for(int j=0;j<9;++j)a[i][j]=matrix[i][j];a[i][9]=right[i];}
        double u[2][3]{},v[2][3]{},q[2][3]{};
        for(int block=0;block<2;++block){const int base=9+3*block,pinode=7-block;double m[3][6]{},reciprocal[3]{};
            // C has only plate and grid rows; the grid row couples one PI plate.
            // The original full-matrix support was checked before condensation.

            for(int i=0;i<3;++i){for(int j=0;j<3;++j)m[i][j]=matrix[base+i][base+j];m[i][3]=i==0?1.:0.;m[i][4]=i==2?1.:0.;m[i][5]=right[base+i];}
            for(int k=0;k<3;++k){int p=k;for(int i=k+1;i<3;++i)if(std::abs(m[i][k])>std::abs(m[p][k]))p=i;
                if(!std::isfinite(m[p][k])||std::abs(m[p][k])<1e-20)return dynamicDense(matrix,right,result);
                for(int j=k;j<6;++j)if(p!=k)std::swap(m[k][j],m[p][j]);reciprocal[k]=1./m[k][k];
                for(int i=k+1;i<3;++i){double f=m[i][k]*reciprocal[k];for(int j=k+1;j<6;++j)m[i][j]-=f*m[k][j];}}
            for(int i=2;i>=0;--i){double a0=m[i][3],a2=m[i][4],b=m[i][5];
                for(int j=i+1;j<3;++j){a0-=m[i][j]*u[block][j];a2-=m[i][j]*v[block][j];b-=m[i][j]*q[block][j];}
                u[block][i]=a0*reciprocal[i];v[block][i]=a2*reciprocal[i];q[block][i]=b*reciprocal[i];}
            for(int i:{pinode,8}){double bu=0,bv=0;for(int k=0;k<3;++k){const double b=matrix[i][base+k];a[i][9]-=b*q[block][k];bu+=b*u[block][k];bv+=b*v[block][k];}
                for(int j=0;j<9;++j)a[i][j]-=bu*matrix[base][j];a[i][pinode]-=bv*matrix[base+2][pinode];}
        }
        // The guarded original support guarantees this condensed circuit graph.
        // Weak fixed pivots use the original full pivoted 15-node solve.

        for(int k=0;k<3;++k){
            if(!std::isfinite(a[k][k])||std::abs(a[k][k])<1e-22)return dynamicDense(matrix,right,result);
            const double factor=a[k+1][k]/a[k][k];
            a[k+1][k+1]-=factor*a[k][k+1];a[k+1][9]-=factor*a[k][9];
        }
        constexpr int core[4]={3,4,5,8};
        for(int k:{6,7}){
            if(!std::isfinite(a[k][k])||std::abs(a[k][k])<1e-22)return dynamicDense(matrix,right,result);
            for(int i:{5,8}){const double factor=a[i][k]/a[k][k];for(int j:core)a[i][j]-=factor*a[k][j];a[i][9]-=factor*a[k][9];}
        }
        double reduced[4][5]{};
        for(int i=0;i<4;++i){for(int j=0;j<4;++j)reduced[i][j]=a[core[i]][core[j]];reduced[i][4]=a[core[i]][9];}
        for(int k=0;k<4;++k){int p=k;for(int i=k+1;i<4;++i)if(std::abs(reduced[i][k])>std::abs(reduced[p][k]))p=i;
            if(!std::isfinite(reduced[p][k])||std::abs(reduced[p][k])<1e-22)return dynamicDense(matrix,right,result);
            if(p!=k)for(int j=k;j<5;++j)std::swap(reduced[k][j],reduced[p][j]);
            for(int i=k+1;i<4;++i){double factor=reduced[i][k]/reduced[k][k];for(int j=k+1;j<5;++j)reduced[i][j]-=factor*reduced[k][j];}}
        for(int i=3;i>=0;--i){double value=reduced[i][4];for(int j=i+1;j<4;++j)value-=reduced[i][j]*result[core[j]];result[core[i]]=value/reduced[i][i];}
        for(int k:{6,7}){double value=a[k][9];for(int j:core)value-=a[k][j]*result[j];result[k]=value/a[k][k];}
        for(int k=2;k>=0;--k)result[k]=(a[k][9]-a[k][k+1]*result[k+1])/a[k][k];
        for(int block=0;block<2;++block){const int base=9+3*block,pinode=7-block;double plate=0;
            for(int j=0;j<9;++j)plate+=matrix[base][j]*result[j];const double grid=matrix[base+2][pinode]*result[pinode];
            for(int i=0;i<3;++i)result[base+i]=q[block][i]-u[block][i]*plate-v[block][i]*grid;}
        if(!dynamicBackwardResidual(matrix,right,result,std::make_index_sequence<15>{}))return dynamicDense(matrix,right,result);
        return true;
    }
    static bool dynamicCondensed(const DynamicMatrix& matrix,const DynamicState& right,DynamicState& result)noexcept{
        return dynamicCondensedImpl<true>(matrix,right,result);
    }
    template<class Callback>
    void evaluateDynamicState(const DynamicState& z,Callback& output,DynamicState& f,DynamicMatrix& j)noexcept{
        j={};
        updateDynamicRhsBase();
        evaluateDynamicStateSparse(z,output,f,j);
    }
    template<class Callback>
    void evaluateDynamicStateSparse(const DynamicState& z,Callback& output,DynamicState& f,DynamicMatrix& j)noexcept{
        Vec xx{},rhs{};for(int i=0;i<Q;++i)xx[i]=z[i];
        rhs[0]=dynamicRhsBase_[0];rhs[1]=dynamicRhsBase_[1];rhs[2]=dynamicRhsBase_[2];
        for(int i=3;i<=5;++i)rhs[i]=dynamicRhsBase_[i]+jointRhsS_[i]*z[8];
        rhs[6]=dynamicRhsBase_[6];rhs[7]=dynamicRhsBase_[7];
        Output dummy1{},dummy2{};
        // Caller guarantees off-mask entries of j are already zeroed.
        // All support entries and all fifteen residual entries are assigned below.
        evaluate(xx,rhs,jointH_,dynamicInput_,dynamicPreamp_,dynamicBias_,f,j,dummy1,dummy2,false);
        for(int i=3;i<=5;++i)j[i][8]=-jointRhsS_[i];
        const double i6=gcap_[6]*(z[6]-z[14])-jointH_[6],i7=gcap_[7]*(z[7]-z[11])-jointH_[7];
        f[6]+=i6;f[7]+=i7;j[6][6]+=gcap_[6];j[7][7]+=gcap_[7];j[6][14]=-gcap_[6];j[7][11]=-gcap_[7];
        constexpr double kInv27k=1.0/27000.0;
        const int fb=map_[14]-Q;double feedback=jointIp_[fb]+jointIpS_[fb]*z[8];for(int i=3;i<=5;++i)feedback+=jointFbX_[i]*z[i];
        const double nfb=(z[8]-feedback)*kInv27k,nfbS=(1-jointIpS_[fb])*kInv27k;
        std::array<double,6> power{};for(int i=0;i<6;++i)power[i]=z[9+i];
        const auto o=output(power,std::array<double,2>{z[7],z[6]},std::array<double,2>{gcap_[7],gcap_[6]},std::array<double,2>{jointH_[7],jointH_[6]},dynamicBias_,nfb,z[8]);
        f[8]=o.secondary;j[8][8]=o.dSecondary+o.dFeedback*nfbS;
        for(int i=3;i<=5;++i)j[8][i]=-o.dFeedback*jointFbX_[i]*kInv27k;
        for(int k=0;k<2;++k){const int start=9+3*k,pinode=k?6:7;
            for(int row=0;row<3;++row){f[start+row]=o.residual[k][row];for(int col=0;col<3;++col)j[start+row][start+col]=o.jacobian[k][row][col];j[8][start+row]=o.commonDerivative[k][row];}
            j[start][8]=o.plateSecondary[k]+o.plateFeedback[k]*nfbS;
            for(int i=3;i<=5;++i)j[start][i]=-o.plateFeedback[k]*jointFbX_[i]*kInv27k;
            j[start+2][pinode]=o.gridPI[k];
        }
    }
    template<class Callback>
    void evaluateDynamicResidual(const DynamicState& z,Callback& output,DynamicState& f)noexcept{
        Vec xx{},rhs{};for(int i=0;i<Q;++i)xx[i]=z[i];
        rhs[0]=dynamicRhsBase_[0];rhs[1]=dynamicRhsBase_[1];rhs[2]=dynamicRhsBase_[2];
        for(int i=3;i<=5;++i)rhs[i]=dynamicRhsBase_[i]+jointRhsS_[i]*z[8];
        rhs[6]=dynamicRhsBase_[6];rhs[7]=dynamicRhsBase_[7];
        evaluateResidualOnly(xx,rhs,dynamicInput_,dynamicPreamp_,f);
        const double i6=gcap_[6]*(z[6]-z[14])-jointH_[6],i7=gcap_[7]*(z[7]-z[11])-jointH_[7];
        f[6]+=i6;f[7]+=i7;
        const int fb=map_[14]-Q;double feedback=jointIp_[fb]+jointIpS_[fb]*z[8];for(int i=3;i<=5;++i)feedback+=jointFbX_[i]*z[i];
        const double nfb=(z[8]-feedback)*(1.0/27000.0);
        std::array<double,6> power{};for(int i=0;i<6;++i)power[i]=z[9+i];
        const std::array<double,2> pi{z[7],z[6]},g{gcap_[7],gcap_[6]},h{jointH_[7],jointH_[6]};
        const auto apply=[&](const auto& o){
            f[8]=o.secondary;
            for(int k=0;k<2;++k){const int start=9+3*k;
                for(int row=0;row<3;++row)f[start+row]=o.residual[k][row];
            }
        };
        if constexpr(requires{output.residualOnly(power,pi,g,h,dynamicBias_,nfb,z[8]);})
            apply(output.residualOnly(power,pi,g,h,dynamicBias_,nfb,z[8]));
        else
            apply(output(power,pi,g,h,dynamicBias_,nfb,z[8]));
    }
    static double dynamicMerit(const DynamicState& f)noexcept{
#if defined(__AVX2__)
        alignas(32) static constexpr double sc[16]={1,1,1,1,1,1,1,1,1e-5,1e-3,1e-3,1,1e-3,1e-3,1,0.0};
        const __m256d signMask=_mm256_set1_pd(-0.0);
        const __m256d a0=_mm256_andnot_pd(signMask,_mm256_loadu_pd(f.data()+0));
        const __m256d a1=_mm256_andnot_pd(signMask,_mm256_loadu_pd(f.data()+4));
        const __m256d a2=_mm256_andnot_pd(signMask,_mm256_loadu_pd(f.data()+8));
        const __m256d a3=_mm256_andnot_pd(signMask,_mm256_set_pd(0.0,f[14],f[13],f[12]));
        const __m256d infVec=_mm256_set1_pd(std::numeric_limits<double>::infinity());
        const int fin=
            _mm256_movemask_pd(_mm256_cmp_pd(a0,infVec,_CMP_LT_OQ))&
            _mm256_movemask_pd(_mm256_cmp_pd(a1,infVec,_CMP_LT_OQ))&
            _mm256_movemask_pd(_mm256_cmp_pd(a2,infVec,_CMP_LT_OQ))&
            _mm256_movemask_pd(_mm256_cmp_pd(a3,infVec,_CMP_LT_OQ));
        if(fin!=15)[[unlikely]]return std::numeric_limits<double>::quiet_NaN();
        __m256d mx=_mm256_max_pd(_mm256_mul_pd(a0,_mm256_load_pd(sc+0)),_mm256_mul_pd(a1,_mm256_load_pd(sc+4)));
        mx=_mm256_max_pd(mx,_mm256_mul_pd(a2,_mm256_load_pd(sc+8)));
        mx=_mm256_max_pd(mx,_mm256_mul_pd(a3,_mm256_load_pd(sc+12)));
        const __m128d lo=_mm256_castpd256_pd128(mx),hi=_mm256_extractf128_pd(mx,1);
        const __m128d m2=_mm_max_pd(lo,hi);
        const __m128d m1=_mm_max_sd(m2,_mm_unpackhi_pd(m2,m2));
        return _mm_cvtsd_f64(m1);
#else
        double r=std::abs(f[8])*1e-5;
        for(int i=0;i<15;++i){if(!std::isfinite(f[i]))return std::numeric_limits<double>::quiet_NaN();double scale=(i<8||i==11||i==14)?1:(i==8?1e-5:1e-3);r=std::max(r,std::abs(f[i])*scale);}return r;
#endif
    }
    /// Node currents within 0.1 nA (10 uV across 100k), valve currents within 0.1 uA, secondary
    /// within 10 uA. Tighter limits cost a third of the compute time and leave the distance to
    /// the strict solution (1e-14 A) unchanged at full drive; a signal at -109 dBFS keeps its
    /// error 86 dB below itself.
    static bool dynamicAccepted(const DynamicState& f)noexcept{
#if defined(__AVX2__)
        alignas(32) static constexpr double tol[16]={
            1e-10,1e-10,1e-10,1e-10,1e-10,1e-10,1e-10,1e-10,
            1e-5,1e-7,1e-7,1e-10,1e-7,1e-7,1e-10,1.0};
        const __m256d signMask=_mm256_set1_pd(-0.0);
        const __m256d a0=_mm256_andnot_pd(signMask,_mm256_loadu_pd(f.data()+0));
        const __m256d a1=_mm256_andnot_pd(signMask,_mm256_loadu_pd(f.data()+4));
        const __m256d a2=_mm256_andnot_pd(signMask,_mm256_loadu_pd(f.data()+8));
        const __m256d a3=_mm256_andnot_pd(signMask,_mm256_set_pd(0.0,f[14],f[13],f[12]));
        const int ok=
            _mm256_movemask_pd(_mm256_cmp_pd(a0,_mm256_load_pd(tol+0),_CMP_LT_OQ))&
            _mm256_movemask_pd(_mm256_cmp_pd(a1,_mm256_load_pd(tol+4),_CMP_LT_OQ))&
            _mm256_movemask_pd(_mm256_cmp_pd(a2,_mm256_load_pd(tol+8),_CMP_LT_OQ))&
            _mm256_movemask_pd(_mm256_cmp_pd(a3,_mm256_load_pd(tol+12),_CMP_LT_OQ));
        return ok==15;
#else
        for(int i=0;i<15;++i){double tolerance=(i<8||i==11||i==14)?1e-10:(i==8?1e-5:1e-7);if(!std::isfinite(f[i])||std::abs(f[i])>=tolerance)return false;}return true;
#endif
    }
    static double dynamicMeritAndAccept(const DynamicState& f,bool& accepted)noexcept{
#if defined(__AVX2__)
        alignas(32) static constexpr double sc[16]={1,1,1,1,1,1,1,1,1e-5,1e-3,1e-3,1,1e-3,1e-3,1,0.0};
        alignas(32) static constexpr double tol[16]={
            1e-10,1e-10,1e-10,1e-10,1e-10,1e-10,1e-10,1e-10,
            1e-5,1e-7,1e-7,1e-10,1e-7,1e-7,1e-10,1.0};
        const __m256d signMask=_mm256_set1_pd(-0.0);
        const __m256d a0=_mm256_andnot_pd(signMask,_mm256_loadu_pd(f.data()+0));
        const __m256d a1=_mm256_andnot_pd(signMask,_mm256_loadu_pd(f.data()+4));
        const __m256d a2=_mm256_andnot_pd(signMask,_mm256_loadu_pd(f.data()+8));
        const __m256d a3=_mm256_andnot_pd(signMask,_mm256_set_pd(0.0,f[14],f[13],f[12]));
        const int ok=
            _mm256_movemask_pd(_mm256_cmp_pd(a0,_mm256_load_pd(tol+0),_CMP_LT_OQ))&
            _mm256_movemask_pd(_mm256_cmp_pd(a1,_mm256_load_pd(tol+4),_CMP_LT_OQ))&
            _mm256_movemask_pd(_mm256_cmp_pd(a2,_mm256_load_pd(tol+8),_CMP_LT_OQ))&
            _mm256_movemask_pd(_mm256_cmp_pd(a3,_mm256_load_pd(tol+12),_CMP_LT_OQ));
        accepted=(ok==15);
        const __m256d infVec=_mm256_set1_pd(std::numeric_limits<double>::infinity());
        const int fin=
            _mm256_movemask_pd(_mm256_cmp_pd(a0,infVec,_CMP_LT_OQ))&
            _mm256_movemask_pd(_mm256_cmp_pd(a1,infVec,_CMP_LT_OQ))&
            _mm256_movemask_pd(_mm256_cmp_pd(a2,infVec,_CMP_LT_OQ))&
            _mm256_movemask_pd(_mm256_cmp_pd(a3,infVec,_CMP_LT_OQ));
        if(fin!=15)[[unlikely]]{accepted=false;return std::numeric_limits<double>::quiet_NaN();}
        __m256d mx=_mm256_max_pd(_mm256_mul_pd(a0,_mm256_load_pd(sc+0)),_mm256_mul_pd(a1,_mm256_load_pd(sc+4)));
        mx=_mm256_max_pd(mx,_mm256_mul_pd(a2,_mm256_load_pd(sc+8)));
        mx=_mm256_max_pd(mx,_mm256_mul_pd(a3,_mm256_load_pd(sc+12)));
        const __m128d lo=_mm256_castpd256_pd128(mx),hi=_mm256_extractf128_pd(mx,1);
        const __m128d m2=_mm_max_pd(lo,hi);
        const __m128d m1=_mm_max_sd(m2,_mm_unpackhi_pd(m2,m2));
        return _mm_cvtsd_f64(m1);
#else
        accepted=dynamicAccepted(f);
        return dynamicMerit(f);
#endif
    }
    static double clampDynamicStep(const DynamicState& state,const DynamicState& delta)noexcept{
#if defined(__AVX2__)
        alignas(32) static constexpr double invBounds[16]={
            1./5,1./50,1./50,1./15,1./15,1./15,1./50,1./50,
            1./20,1./100,1./50,1./25,1./100,1./50,1./25,0.0};
        const __m256d signMask=_mm256_set1_pd(-0.0);
        const __m256d a0=_mm256_andnot_pd(signMask,_mm256_loadu_pd(delta.data()+0));
        const __m256d a1=_mm256_andnot_pd(signMask,_mm256_loadu_pd(delta.data()+4));
        const __m256d a2=_mm256_andnot_pd(signMask,_mm256_loadu_pd(delta.data()+8));
        const __m256d a3=_mm256_andnot_pd(signMask,_mm256_set_pd(0.0,delta[14],delta[13],delta[12]));
        __m256d mx=_mm256_max_pd(_mm256_mul_pd(a0,_mm256_load_pd(invBounds+0)),_mm256_mul_pd(a1,_mm256_load_pd(invBounds+4)));
        mx=_mm256_max_pd(mx,_mm256_mul_pd(a2,_mm256_load_pd(invBounds+8)));
        mx=_mm256_max_pd(mx,_mm256_mul_pd(a3,_mm256_load_pd(invBounds+12)));
        const __m128d lo=_mm256_castpd256_pd128(mx),hi=_mm256_extractf128_pd(mx,1);
        const __m128d m2=_mm_max_pd(lo,hi);
        const __m128d m1=_mm_max_sd(m2,_mm_unpackhi_pd(m2,m2));
        const double maxRatio=_mm_cvtsd_f64(m1);
        double scale=(maxRatio>1.0)?(1.0/maxRatio):1.0;
#else
        double scale=1;
        for(int i=0;i<15;++i){
            const double bound=i==0?5:i<8?((i==1||i==2||i>=6)?50:15):i==8?20:((i-9)%3==0?100:(i-9)%3==1?50:25);
            if(std::abs(delta[i])>bound)scale=std::min(scale,bound/std::abs(delta[i]));
        }
#endif
        for(int plate:{9,12}){
            const double v=state[plate],d=delta[plate];
            constexpr double side=1e-12,neighborhood=1e-10;
            if(v<-neighborhood&&d>0&&v+scale*d>0)scale=std::min(scale,(-v+side)/d);
            if(v>neighborhood&&d<0&&v+scale*d<0)scale=std::min(scale,(-v-side)/d);
        }
        return scale;
    }
    void warmStartForRailDelta(double dPreamp,double dPI,double dBias,double dPlate,double dScreen) noexcept {
        if(!dynamicReady_||!factoredJacValid_)return;
        const double maxD=std::max({std::abs(dPreamp),std::abs(dPI),std::abs(dBias),std::abs(dPlate),std::abs(dScreen)});
        if(!(maxD>0.0&&maxD<0.05))return;
        DynamicState right{},delta{};
        right[1]=dPreamp*(1.0/100000.0);
        right[6]=dPI*(1.0/82000.0);
        right[7]=dPI*(1.0/100000.0);
        const double dp=dPlate*(2.0/89.43);
        const double ds=dScreen*(1.0/470.0);
        const double db=dBias*(1.0/220000.0);
        right[9]=dp;right[10]=ds;right[11]=db;
        right[12]=dp;right[13]=ds;right[14]=db;
        if(!factoredJac_.solve(right,delta))return;
        if(clampDynamicStep(dynamicState_,delta)<1.0)return;
        const double p0=dynamicState_[9]+delta[9],p1=dynamicState_[12]+delta[12];
        if(!(p0*dynamicState_[9]>0.0&&p1*dynamicState_[12]>0.0))return;
        for(int i=0;i<15;++i)dynamicState_[i]+=delta[i];
    }
    template<class Callback>
    DrivePair solveDynamicTrial(InputPort input,double& secondary,Callback& output,double preamp=325,double piSupply=385,double bias=-48,int limit=64)noexcept{
        const bool railSmooth=(std::abs(piSupply-dynamicPI_)<0.5&&std::abs(preamp-dynamicPreamp_)<0.5&&std::abs(bias-dynamicBias_)<0.5);
        dynamicInput_=input;dynamicPreamp_=preamp;dynamicPI_=piSupply;dynamicBias_=bias;piSupply_=piSupply;bias_=bias;
        if(!jointHistoryReady_){
            updateJointHistory();
            jointHistoryReady_=true;
        }
        updateDynamicRhsBase();
        if(!dynamicReady_){
            DynamicState base{};
            for(int i=0;i<8;++i)base[i]=x_[i];
            base[8]=secondary;
            auto power=output.initial();
            for(int i=0;i<6;++i)base[9+i]=power[i];
            if(histDynCount_>=4&&railSmooth&&base[9]>80.0&&base[12]>80.0){
                static constexpr std::array<double,15> kPredBounds={
                    0.4,8.0,8.0,3.0,3.0,3.0,8.0,8.0,1.2,25.0,6.0,5.0,25.0,6.0,5.0};
                DynamicState pred{};
                bool ok=true;
                const auto& h1=histDyn_[histDynHead_];
                const auto& h3=histDyn_[(histDynHead_+2)&3];
                const auto& h4=histDyn_[(histDynHead_+3)&3];
                for(int i=0;i<15;++i){
                    const double pv=predictQuadPer2(h1[i],h3[i],h4[i]);
                    if(!std::isfinite(pv)||std::abs(pv-base[i])>=kPredBounds[i]){ok=false;break;}
                    pred[i]=pv;
                }
                dynamicState_=(ok&&pred[9]>60.0&&pred[12]>60.0)?pred:base;
            }else{
                dynamicState_=base;
            }
            dynamicReady_=true;
        }
        const bool hasInputR=input.resistance>0.0;
        if(factoredJacValid_&&hasInputR!=factoredHadInputR_)factoredJacValid_=false;
        if(factoredJacValid_){
            const double dGrid=std::max({std::abs(dynamicState_[3]-jacState_[3]),std::abs(dynamicState_[4]-jacState_[4]),
                                         std::abs(dynamicState_[11]-jacState_[11]),std::abs(dynamicState_[14]-jacState_[14])});
            const double dPlate=std::max(std::abs(dynamicState_[9]-jacState_[9]),std::abs(dynamicState_[12]-jacState_[12]));
            if(dGrid>0.25||dPlate>3.0)factoredJacValid_=false;
        }
        converged_=false;
        auto& activeJ=dynamicJacobianBuf_;
        bool haveJacobian=false;
        if(factoredJacValid_){
            evaluateDynamicResidual(dynamicState_,output,dynamicResidual_);
        }else{
            evaluateDynamicStateSparse(dynamicState_,output,dynamicResidual_,activeJ[activeJac_]);
            jacState_=dynamicState_;
            factoredJacValid_=factoredJac_.factorize(activeJ[activeJac_]);
            factoredHadInputR_=hasInputR;
            haveJacobian=true;
        }
        bool curAccepted=false;
        double curMerit=dynamicMeritAndAccept(dynamicResidual_,curAccepted);
        bool evaluatedState=true;
        int chordSteps=0,totalChord=0,fullIters=0,humpEscapes=0,revCount=0;
        double prevDeltaSec=0.0;
        double meritHist[4]{};int meritCount=0,meritHead=0;
        auto pushMerit=[&](double m) noexcept {
            meritHist[meritHead]=m;meritHead=(meritHead+1)&3;if(meritCount<4)++meritCount;
        };
        auto refMerit=[&]() noexcept {
            double r=meritHist[0];for(int i=1;i<meritCount;++i)if(meritHist[i]>r)r=meritHist[i];return r;
        };
        pushMerit(curMerit);
        for(iterations_=0;fullIters<limit&&iterations_<limit+16;++iterations_){
            if(curAccepted){converged_=true;break;}
            double oldMerit=curMerit;
            if(!haveJacobian&&factoredJacValid_&&chordSteps<3&&totalChord<12){
                DynamicState right{},delta{};for(int i=0;i<15;++i)right[i]=-dynamicResidual_[i];
                if(factoredJac_.solve(right,delta)){
                    const double scale=clampDynamicStep(dynamicState_,delta);
                    DynamicState candidate{},ff{};for(int i=0;i<15;++i)candidate[i]=dynamicState_[i]+scale*delta[i];
                    evaluateDynamicResidual(candidate,output,ff);
                    bool candAccepted=false;
                    const double candMerit=dynamicMeritAndAccept(ff,candAccepted);
                    if(candAccepted){
                        dynamicState_=candidate;dynamicResidual_=ff;
                        curMerit=candMerit;curAccepted=true;
                        converged_=true;evaluatedState=true;break;
                    }
                    const double reqRatio=(chordSteps==0)?0.25:0.02;
                    if(candMerit<oldMerit*reqRatio){
                        prevDeltaSec=0.0;revCount=0;
                        dynamicState_=candidate;dynamicResidual_=ff;
                        curMerit=candMerit;curAccepted=false;
                        pushMerit(candMerit);
                        ++chordSteps;++totalChord;evaluatedState=true;continue;
                    }
                    if(fullIters==0&&candMerit<oldMerit){
                        dynamicState_=candidate;dynamicResidual_=ff;
                        curMerit=candMerit;curAccepted=false;
                        pushMerit(candMerit);
                        evaluatedState=true;
                    }
                }
            }
            ++fullIters;
            if(!haveJacobian){
                evaluateDynamicStateSparse(dynamicState_,output,dynamicResidual_,activeJ[activeJac_]);
                haveJacobian=true;chordSteps=0;
                curMerit=dynamicMeritAndAccept(dynamicResidual_,curAccepted);
                if(curAccepted){converged_=true;break;}
                jacState_=dynamicState_;
                factoredJacValid_=factoredJac_.factorize(activeJ[activeJac_]);
                factoredHadInputR_=hasInputR;
                oldMerit=curMerit;
            }
            DynamicState right{},delta{};for(int i=0;i<15;++i)right[i]=-dynamicResidual_[i];
            bool usedFactored=factoredJacValid_&&factoredJac_.solve(right,delta);
            if(!usedFactored){
                if(!dynamicCondensedImpl<false>(activeJ[activeJac_],right,delta))break;
            }
            const double ref=refMerit();
            bool accepted=false,abortIter=false;
            DynamicState lastRejected{};
            // A bilinear device LUT is continuous but has one-sided Jacobians.
            // If its old-region tangent cannot cross a boundary, retry once
            // using the final directional trial's region, with the SAME F(x).
            for(int directionAttempt=0;directionAttempt<2&&!accepted;++directionAttempt){
                const int trialJacIdx=1-activeJac_;
                if(directionAttempt){
                    DynamicState unusedResidual{};
                    evaluateDynamicStateSparse(lastRejected,output,unusedResidual,activeJ[trialJacIdx]);
                    if(!dynamicCondensedImpl<false>(activeJ[trialJacIdx],right,delta)){abortIter=true;break;}
                }
                double scale=clampDynamicStep(dynamicState_,delta);
                for(int back=0;back<16;++back){
                    DynamicState candidate{},ff{};for(int i=0;i<15;++i)candidate[i]=dynamicState_[i]+scale*delta[i];
                    evaluateDynamicResidual(candidate,output,ff);evaluatedState=false;
                    bool candAccepted=false;
                    const double candMerit=dynamicMeritAndAccept(ff,candAccepted);
                    if(candAccepted||candMerit<ref*(1-1e-4*scale)){
                        const double acceptedDsec=scale*delta[8];
                        const double oldF8=dynamicResidual_[8];
                        if(candMerit<oldMerit*0.25)revCount=0;
                        else if(prevDeltaSec*acceptedDsec<0.0&&std::isfinite(oldF8)&&std::isfinite(ff[8])&&(oldF8*ff[8]>0.0))++revCount;
                        prevDeltaSec=acceptedDsec;
                        dynamicState_=candidate;dynamicResidual_=ff;
                        curMerit=candMerit;curAccepted=candAccepted;
                        pushMerit(candMerit);
                        accepted=true;evaluatedState=true;haveJacobian=false;break;
                    }
                    if(directionAttempt==0&&back==0&&usedFactored){
                        if(!dynamicBackwardResidual(activeJ[activeJac_],right,delta,std::make_index_sequence<15>{})){
                            usedFactored=false;
                            if(!dynamicCondensedImpl<false>(activeJ[activeJac_],right,delta)){abortIter=true;break;}
                            scale=clampDynamicStep(dynamicState_,delta);
                            back=-1;
                            continue;
                        }
                    }
                    if(directionAttempt==0&&back==15)lastRejected=candidate;
                    scale*=.5;
                }
                if(abortIter)break;
            }
            if(abortIter)break;
            if(accepted&&curAccepted){converged_=true;break;}
            if((!accepted||revCount>=2)&&humpEscapes<3){
                const double f8_0=dynamicResidual_[8];
                if(std::isfinite(f8_0)&&f8_0!=0.0){
                    // Matches TweedOutputStage::halfTurnsRatio (sqrt(500)) without header coupling.
                    constexpr double kPushPullTurnsRatio=22.360679774997896964;
                    static constexpr double kRadii[4]={1.5,3.5,7.0,12.0};
                    static constexpr double kFallback[3]={1.5,4.0,8.0};
                    const double dir=(f8_0<0.0)?1.0:-1.0;
                    const DynamicState base=dynamicState_;
                    double prevR=0.0,prevF=f8_0;
                    DynamicState chosen=base,chosenF=dynamicResidual_;
                    DynamicState firstCand{},firstF{};
                    bool flipped=false,haveFirst=false;
                    for(double rad:kRadii){
                        const double dSec=dir*rad;
                        DynamicState cand=base;
                        cand[8]+=dSec;cand[9]-=kPushPullTurnsRatio*dSec;cand[12]+=kPushPullTurnsRatio*dSec;
                        DynamicState ff{};
                        evaluateDynamicResidual(cand,output,ff);
                        if(!std::isfinite(ff[8]))break;
                        if(!haveFirst){firstCand=cand;firstF=ff;haveFirst=true;}
                        if(dynamicAccepted(ff)){chosen=cand;chosenF=ff;flipped=true;break;}
                        if(ff[8]*prevF<=0.0){
                            double sLo=prevR,sHi=rad,fLo=prevF,fHi=ff[8];
                            chosen=cand;chosenF=ff;
                            double bestM=dynamicMerit(ff);
                            for(int b=0;b<5;++b){
                                double sMid=0.5*(sLo+sHi);
                                const double den=fHi-fLo;
                                if(std::isfinite(den)&&std::abs(den)>1e-30){
                                    const double sSec=sLo-fLo*(sHi-sLo)/den;
                                    const double mg=0.1*(sHi-sLo);
                                    if(sSec>sLo+mg&&sSec<sHi-mg)sMid=sSec;
                                }
                                DynamicState bc=base;
                                const double ds=dir*sMid;
                                bc[8]+=ds;bc[9]-=kPushPullTurnsRatio*ds;bc[12]+=kPushPullTurnsRatio*ds;
                                DynamicState bf{};
                                evaluateDynamicResidual(bc,output,bf);
                                if(!std::isfinite(bf[8]))break;
                                bool bfAcc=false;
                                const double m=dynamicMeritAndAccept(bf,bfAcc);
                                if(m<bestM){chosen=bc;chosenF=bf;bestM=m;}
                                if(bfAcc){chosen=bc;chosenF=bf;break;}
                                if(bf[8]*fLo<=0.0){sHi=sMid;fHi=bf[8];}
                                else{sLo=sMid;fLo=bf[8];}
                            }
                            flipped=true;break;
                        }
                        prevR=rad;prevF=ff[8];
                    }
                    if(!flipped){
                        if(humpEscapes==0&&haveFirst){chosen=firstCand;chosenF=firstF;}
                        else{
                            const double dSec=dir*kFallback[humpEscapes];
                            chosen=base;
                            chosen[8]+=dSec;chosen[9]-=kPushPullTurnsRatio*dSec;chosen[12]+=kPushPullTurnsRatio*dSec;
                            evaluateDynamicResidual(chosen,output,chosenF);
                        }
                    }
                    bool chosenAcc=false;
                    const double chosenMerit=dynamicMeritAndAccept(chosenF,chosenAcc);
                    if(std::isfinite(chosenMerit)){
                        dynamicState_=chosen;dynamicResidual_=chosenF;
                        curMerit=chosenMerit;curAccepted=chosenAcc;
                        accepted=true;evaluatedState=true;haveJacobian=false;factoredJacValid_=false;chordSteps=0;++humpEscapes;
                        revCount=0;prevDeltaSec=0.0;
                        meritCount=0;meritHead=0;pushMerit(chosenMerit);
                        if(chosenAcc){converged_=true;break;}
                    }
                }
            }
            if(!accepted)break;
        }
        if(!evaluatedState){
            evaluateDynamicStateSparse(dynamicState_,output,dynamicResidual_,activeJ[activeJac_]);
            haveJacobian=true;jacState_=dynamicState_;factoredJacValid_=factoredJac_.factorize(activeJ[activeJac_]);factoredHadInputR_=hasInputR;
            converged_=dynamicAccepted(dynamicResidual_);
        }else{
            converged_=curAccepted;
        }
        lastDynamicClean_=converged_&&(humpEscapes==0);
        secondary=secondary_=dynamicState_[8];for(int i=0;i<8;++i)x_[i]=dynamicState_[i];
        residual_=0;for(int i=0;i<8;++i)residual_=std::max(residual_,std::abs(dynamicResidual_[i]));
        if(haveJacobian)lastJacFromDynamic_=true;
        jointResidual_=std::abs(dynamicResidual_[8]);
        Vec pv{};
#if defined(__AVX2__)
        const __m256d vsec=_mm256_set1_pd(secondary);
        __m256d pv0=_mm256_add_pd(_mm256_loadu_pd(&jointIp_[0]),_mm256_mul_pd(_mm256_loadu_pd(&jointIpS_[0]),vsec));
        __m256d pv1=_mm256_add_pd(_mm256_loadu_pd(&jointIp_[4]),_mm256_mul_pd(_mm256_loadu_pd(&jointIpS_[4]),vsec));
        for(int k=0;k<Q;++k){
            const __m256d vx=_mm256_set1_pd(x_[k]);
            pv0=_mm256_add_pd(pv0,_mm256_mul_pd(_mm256_loadu_pd(&passiveFromXCol_[k][0]),vx));
            pv1=_mm256_add_pd(pv1,_mm256_mul_pd(_mm256_loadu_pd(&passiveFromXCol_[k][4]),vx));
        }
        _mm256_storeu_pd(&pv[0],pv0);
        _mm256_storeu_pd(&pv[4],pv1);
#else
        for(int i=0;i<passiveCount_;++i){
            double v=jointIp_[i]+jointIpS_[i]*secondary;
            for(int k=0;k<Q;++k)v+=passiveFromXCol_[k][i]*x_[k];
            pv[i]=v;
        }
#endif
        for(int i=0;i<L;++i){int m=map_[i];nodes_[i]=m<0?0:m<Q?x_[m]:pv[m-Q];}
        nodes_[16]=dynamicState_[14];nodes_[17]=dynamicState_[11];return drive();
    }
    void commit() noexcept {
        jointHistoryReady_=false;dynamicReady_=false;
        if(lastDynamicClean_){
            histDynHead_=(histDynHead_+3)&3;
            histDyn_[histDynHead_]=dynamicState_;
            if(histDynCount_<4)++histDynCount_;
        }else{
            histDynCount_=0;
        }
        lastDynamicClean_=false;
        if(jointWasUsed_){jointPrevious_=jointCommitted_;jointCommitted_=x_;jointPredictionReady_=true;}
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
        if(lastJacFromDynamic_){
            Mat j{};const auto& dj=dynamicJacobianBuf_[activeJac_];
            for(int i=0;i<Q;++i)for(int k=0;k<Q;++k)j[i][k]=dj[i][k];
            if(!dense(j,b,d))return 0;
        }else if(!dense(lastJac_,b,d))return 0;
        return inputGS_*inputLambda_*(1-d[0]);
    }
private:
    static constexpr int Q=8,L=16;
    using Vec=std::array<double,Q>;
    using Mat=std::array<Vec,Q>;
    struct Output {double grid,current,conductance;};
    wdf::Triode2DLUT tube_{wdf::makeDataSheet12AX7Params()};
    double rate_=48000,treble_=.5,bass_=.5,mid_=.5,presence_=.5;
    Vec x_{};Nodes nodes_{},equilibrium_{};Capacitors caps_{};
    std::array<double,8> gcap_{};
    std::array<int,L+1> parent_{};
    std::array<int,L> map_{};
    int passiveCount_=0;
    Vec jointCommitted_{},jointPrevious_{};bool jointPredictionReady_=false,jointWasUsed_=false;
    DynamicState dynamicState_{},dynamicResidual_{};std::array<DynamicState,4> histDyn_{};DynamicMatrix dynamicJacobianBuf_[2]{};int activeJac_=0,histDynCount_=0,histDynHead_=0;bool dynamicReady_=false,lastDynamicClean_=false;InputPort dynamicInput_{};double dynamicPreamp_=325,dynamicPI_=385,dynamicBias_=-48;
    struct FactoredDynamicJacobian {
        double inv3[2][3][3]{};
        double bPin2[2]{},bSec[2][3]{};
        double cPlate[2][4]{}; // cols {3,4,5,8}
        double cGrid[2]{};
        double triRecip[3]{},triFactor[3]{},triUpper[3]{};
        double diag67Recip[2]{},elim67[2][2]{},row67Core[2][4]{};
        double coreLU[4][4]{},coreRecip[4]{};
        int corePerm[4]{0,1,2,3};
        bool factorize(const DynamicMatrix& matrix) noexcept {
            double c00[2],c01[2],c02[2],c10[2],c11[2],c12[2],c20[2],c21[2],c22[2],dets[2];
            for(int block=0;block<2;++block){
                const int base=9+3*block;
                const double a00=matrix[base][base],     a01=matrix[base][base+1],   a02=matrix[base][base+2];
                const double a10=matrix[base+1][base],   a11=matrix[base+1][base+1], a12=matrix[base+1][base+2];
                const double a20=matrix[base+2][base],   a21=matrix[base+2][base+1], a22=matrix[base+2][base+2];
                c00[block]=a11*a22-a12*a21; c01[block]=a02*a21-a01*a22; c02[block]=a01*a12-a02*a11;
                c10[block]=a12*a20-a10*a22; c11[block]=a00*a22-a02*a20; c12[block]=a02*a10-a00*a12;
                c20[block]=a10*a21-a11*a20; c21[block]=a01*a20-a00*a21; c22[block]=a00*a11-a01*a10;
                dets[block]=a00*c00[block]+a01*c10[block]+a02*c20[block];
                if(!std::isfinite(dets[block])||std::abs(dets[block])<1e-24)return false;
            }
#if defined(__AVX2__)
            const __m128d vInvDet=_mm_div_pd(_mm_set1_pd(1.0),_mm_loadu_pd(dets));
            double invDet[2]; _mm_storeu_pd(invDet,vInvDet);
#else
            const double invDet[2]={1.0/dets[0],1.0/dets[1]};
#endif
            constexpr int core[4]={3,4,5,8};
            double a66=matrix[6][6],a77=matrix[7][7];
            double r6[4]={matrix[6][3],matrix[6][4],matrix[6][5],matrix[6][8]};
            double r7[4]={matrix[7][3],matrix[7][4],matrix[7][5],matrix[7][8]};
            double a56=matrix[5][6],a57=matrix[5][7],a86=matrix[8][6],a87=matrix[8][7];
            double coreM[4][4];
            for(int i=0;i<4;++i)for(int j=0;j<4;++j)coreM[i][j]=matrix[core[i]][core[j]];

            for(int block=0;block<2;++block){
                const int base=9+3*block,pinode=7-block;
                const double id=invDet[block];
                inv3[block][0][0]=c00[block]*id; inv3[block][0][1]=c01[block]*id; inv3[block][0][2]=c02[block]*id;
                inv3[block][1][0]=c10[block]*id; inv3[block][1][1]=c11[block]*id; inv3[block][1][2]=c12[block]*id;
                inv3[block][2][0]=c20[block]*id; inv3[block][2][1]=c21[block]*id; inv3[block][2][2]=c22[block]*id;
                for(int c=0;c<4;++c)cPlate[block][c]=matrix[base][core[c]];
                cGrid[block]=matrix[base+2][pinode];
                bPin2[block]=matrix[pinode][base+2];
                for(int k=0;k<3;++k)bSec[block][k]=matrix[8][base+k];
                const double buP=bPin2[block]*inv3[block][2][0];
                const double bvP=bPin2[block]*inv3[block][2][2];
                if(pinode==7){
                    for(int c=0;c<4;++c)r7[c]-=buP*cPlate[block][c];
                    a77-=bvP*cGrid[block];
                }else{
                    for(int c=0;c<4;++c)r6[c]-=buP*cPlate[block][c];
                    a66-=bvP*cGrid[block];
                }
                const double bu8=bSec[block][0]*inv3[block][0][0]+bSec[block][1]*inv3[block][1][0]+bSec[block][2]*inv3[block][2][0];
                const double bv8=bSec[block][0]*inv3[block][0][2]+bSec[block][1]*inv3[block][1][2]+bSec[block][2]*inv3[block][2][2];
                for(int c=0;c<4;++c)coreM[3][c]-=bu8*cPlate[block][c];
                if(pinode==7)a87-=bv8*cGrid[block];else a86-=bv8*cGrid[block];
            }
            double d0=matrix[0][0],d1=matrix[1][1],d2=matrix[2][2];
            if(!std::isfinite(d0)||std::abs(d0)<1e-22)return false;
            triRecip[0]=1.0/d0;triUpper[0]=matrix[0][1];triFactor[0]=matrix[1][0]*triRecip[0];
            d1-=triFactor[0]*triUpper[0];
            if(!std::isfinite(d1)||std::abs(d1)<1e-22)return false;
            triRecip[1]=1.0/d1;triUpper[1]=matrix[1][2];triFactor[1]=matrix[2][1]*triRecip[1];
            d2-=triFactor[1]*triUpper[1];
            if(!std::isfinite(d2)||std::abs(d2)<1e-22)return false;
            triRecip[2]=1.0/d2;triUpper[2]=matrix[2][3];triFactor[2]=matrix[3][2]*triRecip[2];
            coreM[0][0]-=triFactor[2]*triUpper[2];

            if(!std::isfinite(a66)||std::abs(a66)<1e-22||!std::isfinite(a77)||std::abs(a77)<1e-22)return false;
#if defined(__AVX2__)
            const __m128d vD67=_mm_div_pd(_mm_set1_pd(1.0),_mm_set_pd(a77,a66));
            _mm_storeu_pd(diag67Recip,vD67);
#else
            diag67Recip[0]=1.0/a66;diag67Recip[1]=1.0/a77;
#endif
            elim67[0][0]=a56*diag67Recip[0];elim67[1][0]=a86*diag67Recip[0];
            elim67[0][1]=a57*diag67Recip[1];elim67[1][1]=a87*diag67Recip[1];
            for(int c=0;c<4;++c){
                row67Core[0][c]=r6[c];row67Core[1][c]=r7[c];
                coreM[2][c]-=elim67[0][0]*r6[c]+elim67[0][1]*r7[c];
                coreM[3][c]-=elim67[1][0]*r6[c]+elim67[1][1]*r7[c];
            }
            for(int i=0;i<4;++i){corePerm[i]=i;for(int j=0;j<4;++j)coreLU[i][j]=coreM[i][j];}
            for(int k=0;k<4;++k){
                int p=k;for(int i=k+1;i<4;++i)if(std::abs(coreLU[i][k])>std::abs(coreLU[p][k]))p=i;
                if(!std::isfinite(coreLU[p][k])||std::abs(coreLU[p][k])<1e-22)return false;
                if(p!=k){std::swap(coreLU[k],coreLU[p]);std::swap(corePerm[k],corePerm[p]);}
                const double rk=1.0/coreLU[k][k];coreRecip[k]=rk;
                for(int i=k+1;i<4;++i){
                    const double f=coreLU[i][k]*rk;coreLU[i][k]=f;
                    for(int j=k+1;j<4;++j)coreLU[i][j]-=f*coreLU[k][j];
                }
            }
            return true;
        }
        inline bool solve(const DynamicState& right,DynamicState& result) const noexcept {
            double rhs[9];for(int i=0;i<9;++i)rhs[i]=right[i];
            double q[2][3]{};
            for(int block=0;block<2;++block){
                const int base=9+3*block,pinode=7-block;
                const double r0=right[base],r1=right[base+1],r2=right[base+2];
                for(int i=0;i<3;++i)q[block][i]=inv3[block][i][0]*r0+inv3[block][i][1]*r1+inv3[block][i][2]*r2;
                rhs[pinode]-=bPin2[block]*q[block][2];
                rhs[8]-=bSec[block][0]*q[block][0]+bSec[block][1]*q[block][1]+bSec[block][2]*q[block][2];
            }
            for(int k=0;k<3;++k)rhs[k+1]-=triFactor[k]*rhs[k];
            rhs[5]-=elim67[0][0]*rhs[6]+elim67[0][1]*rhs[7];
            rhs[8]-=elim67[1][0]*rhs[6]+elim67[1][1]*rhs[7];
            constexpr int core[4]={3,4,5,8};
            double c[4];for(int i=0;i<4;++i)c[i]=rhs[core[corePerm[i]]];
            for(int k=0;k<4;++k)for(int i=k+1;i<4;++i)c[i]-=coreLU[i][k]*c[k];
            double xc[4];
            for(int i=3;i>=0;--i){
                double v=c[i];for(int j=i+1;j<4;++j)v-=coreLU[i][j]*xc[j];
                xc[i]=v*coreRecip[i];result[core[i]]=xc[i];
            }
            for(int idx=0;idx<2;++idx)
                result[6+idx]=(rhs[6+idx]-(row67Core[idx][0]*xc[0]+row67Core[idx][1]*xc[1]+row67Core[idx][2]*xc[2]+row67Core[idx][3]*xc[3]))*diag67Recip[idx];
            for(int k=2;k>=0;--k)result[k]=(rhs[k]-triUpper[k]*result[k+1])*triRecip[k];
            for(int block=0;block<2;++block){
                const int base=9+3*block,pinode=7-block;
                const double plate=cPlate[block][0]*xc[0]+cPlate[block][1]*xc[1]+cPlate[block][2]*xc[2]+cPlate[block][3]*xc[3];
                const double grid=cGrid[block]*result[pinode];
                for(int i=0;i<3;++i)result[base+i]=q[block][i]-inv3[block][i][0]*plate-inv3[block][i][2]*grid;
            }
#if defined(__AVX2__)
            const __m256d signMask=_mm256_set1_pd(-0.0);
            const __m256d infVec=_mm256_set1_pd(std::numeric_limits<double>::infinity());
            const int fin=
                _mm256_movemask_pd(_mm256_cmp_pd(_mm256_andnot_pd(signMask,_mm256_loadu_pd(result.data()+0)),infVec,_CMP_LT_OQ))&
                _mm256_movemask_pd(_mm256_cmp_pd(_mm256_andnot_pd(signMask,_mm256_loadu_pd(result.data()+4)),infVec,_CMP_LT_OQ))&
                _mm256_movemask_pd(_mm256_cmp_pd(_mm256_andnot_pd(signMask,_mm256_loadu_pd(result.data()+8)),infVec,_CMP_LT_OQ))&
                _mm256_movemask_pd(_mm256_cmp_pd(_mm256_andnot_pd(signMask,_mm256_set_pd(0.0,result[14],result[13],result[12])),infVec,_CMP_LT_OQ));
            return fin==15;
#else
            for(double v:result)if(!std::isfinite(v))return false;
            return true;
#endif
        }
    };
    FactoredDynamicJacobian factoredJac_{};DynamicState jacState_{};bool factoredJacValid_=false,factoredHadInputR_=false,lastJacFromDynamic_=false;
    bool jointHistoryReady_=false;
    std::array<double,8> jointH_{};
    Vec jointIp_{},jointRhs_{},dynamicRhsBase_{},jointIpS_{},jointRhsS_{},jointFbX_{};
    alignas(32) std::array<Vec,6> capToIpCol_{},capToRhsCol_{};
    alignas(32) Mat passiveFromXCol_{};
    Mat reduced_{},lastJac_{};
    Mat cross_{},inverse_{}; // cross: active x passive, inverse: passive block
    double inputGrid_=0,inputCurrent_=0,inputGM_=0,inputGS_=0,inputLambda_=1;
    double preampCurrent_=0,secondary_=0,piSupply_=385,bias_=-48,jointResidual_=0;
    bool converged_=false;int iterations_=0;double residual_=0;
    double voltage(int i)const noexcept{return nodes_[capA[i]]-(capB[i]<0?0:nodes_[capB[i]]);}
    DrivePair drive()const noexcept{return {float(nodes_[17]-bias_),float(nodes_[16]-bias_),nodes_[17],nodes_[16]};}
    struct BuildCacheEntry {
        double rate=0;uint64_t epoch=0,stamp=0;bool valid=false;
        std::array<int,L> map{};int passiveCount=0;
        std::array<double,8> gcap{};
        Mat reduced{},cross{},inverse{},passiveFromXCol{};
        Vec jointIpS{},jointRhsS{},jointFbX{};
        std::array<Vec,6> capToIpCol{},capToRhsCol{};
    };
    std::array<BuildCacheEntry,4> buildCache_{};uint64_t controlEpoch_=0,cacheStamp_=0;
    void updateJointHistory() noexcept {
        for(int i=0;i<8;++i)jointH_[i]=gcap_[i]*caps_[i].voltage+caps_[i].current;
#if defined(__AVX2__)
        __m256d ip0=_mm256_setzero_pd(),ip1=_mm256_setzero_pd();
        __m256d r0=_mm256_setzero_pd(),r1=_mm256_setzero_pd();
        for(int c=0;c<6;++c){
            const __m256d vh=_mm256_set1_pd(jointH_[c]);
            ip0=_mm256_add_pd(ip0,_mm256_mul_pd(_mm256_loadu_pd(&capToIpCol_[c][0]),vh));
            ip1=_mm256_add_pd(ip1,_mm256_mul_pd(_mm256_loadu_pd(&capToIpCol_[c][4]),vh));
            r0=_mm256_add_pd(r0,_mm256_mul_pd(_mm256_loadu_pd(&capToRhsCol_[c][0]),vh));
            r1=_mm256_add_pd(r1,_mm256_mul_pd(_mm256_loadu_pd(&capToRhsCol_[c][4]),vh));
        }
        _mm256_storeu_pd(&jointIp_[0],ip0);
        _mm256_storeu_pd(&jointIp_[4],ip1);
        _mm256_storeu_pd(&jointRhs_[0],r0);
        _mm256_storeu_pd(&jointRhs_[4],r1);
#else
        for(int p=0;p<passiveCount_;++p){
            double ip=0.0;
            for(int c=0;c<6;++c)ip+=capToIpCol_[c][p]*jointH_[c];
            jointIp_[p]=ip;
        }
        for(int i=0;i<Q;++i){
            double r=0.0;
            for(int c=0;c<6;++c)r+=capToRhsCol_[c][i]*jointH_[c];
            jointRhs_[i]=r;
        }
#endif
    }
    void updateDynamicRhsBase() noexcept {
        dynamicRhsBase_=jointRhs_;
        dynamicRhsBase_[1]+=dynamicPreamp_*(1.0/100000.0);
        dynamicRhsBase_[6]+=dynamicPI_*(1.0/82000.0);
        dynamicRhsBase_[7]+=dynamicPI_*(1.0/100000.0);
    }
    void setControl(double& target,float v)noexcept{
        double p=std::clamp(double(v),0.,1.);if(p!=target){target=p;++controlEpoch_;build(false);}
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
        jointHistoryReady_=false;dynamicReady_=false;factoredJacValid_=false;
        histDynCount_=0;histDynHead_=0;lastDynamicClean_=false;
        if(!dc){
            for(auto& e:buildCache_){
                if(e.valid&&e.rate==rate_&&e.epoch==controlEpoch_){
                    e.stamp=++cacheStamp_;
                    map_=e.map;passiveCount_=e.passiveCount;gcap_=e.gcap;
                    reduced_=e.reduced;cross_=e.cross;inverse_=e.inverse;passiveFromXCol_=e.passiveFromXCol;
                    jointIpS_=e.jointIpS;jointRhsS_=e.jointRhsS;jointFbX_=e.jointFbX;
                    capToIpCol_=e.capToIpCol;capToRhsCol_=e.capToRhsCol;
                    return;
                }
            }
        }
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
        Mat tmp{};
        for(int j=0;j<Q;++j)for(int p=0;p<passiveCount_;++p){
            double s=0;for(int q=0;q<passiveCount_;++q)s+=inverse_[p][q]*cross_[j][q];tmp[j][p]=s;
        }
        for(int i=0;i<Q;++i)for(int j=0;j<Q;++j)
            for(int p=0;p<passiveCount_;++p)reduced_[i][j]-=cross_[i][p]*tmp[j][p];
        jointIpS_={};jointRhsS_={};jointFbX_={};const int fb=map_[14]-Q;
        for(int i=0;i<passiveCount_;++i)jointIpS_[i]=inverse_[i][fb]/27000.;
        for(int i=0;i<Q;++i)for(int j=0;j<passiveCount_;++j){
            jointRhsS_[i]-=cross_[i][j]*jointIpS_[j];
            jointFbX_[i]-=inverse_[fb][j]*cross_[i][j];}
        capToIpCol_={};capToRhsCol_={};passiveFromXCol_={};
        for(int c=0;c<6;++c){
            const int u=map_[capA[c]],v=capB[c]<0?-1:map_[capB[c]];
            double b[L]{};
            if(u>=0)b[u]+=1.0;
            if(v>=0)b[v]-=1.0;
            for(int p=0;p<passiveCount_;++p){
                double s=0.0;for(int q=0;q<passiveCount_;++q)s+=inverse_[p][q]*b[Q+q];
                capToIpCol_[c][p]=s;
            }
            for(int i=0;i<Q;++i){
                double s=b[i];for(int p=0;p<passiveCount_;++p)s-=cross_[i][p]*capToIpCol_[c][p];
                capToRhsCol_[c][i]=s;
            }
        }
        for(int k=0;k<Q;++k)for(int p=0;p<passiveCount_;++p)passiveFromXCol_[k][p]=-tmp[k][p];
        if(!dc){
            std::size_t victim=0;
            for(std::size_t idx=1;idx<buildCache_.size();++idx)
                if(!buildCache_[idx].valid||(buildCache_[victim].valid&&buildCache_[idx].stamp<buildCache_[victim].stamp))victim=idx;
            buildCache_[victim]={rate_,controlEpoch_,++cacheStamp_,true,map_,passiveCount_,gcap_,reduced_,cross_,inverse_,passiveFromXCol_,jointIpS_,jointRhsS_,jointFbX_,capToIpCol_,capToRhsCol_};
        }
    }
    Output output(double plate,double history,double bias,double gc)const noexcept{
        constexpr double g=1./220000.;const double a=gc+g,b=gc*plate-history+g*bias;
        const double grid=b<=0?b/a:2*b/(a+std::sqrt(a*a+4*b/1000));
        const double slope=gs(grid);return {grid,(grid-bias)*g+ig(grid),gc*(g+slope)/(a+slope)};
    }
    template<class Residual,class Jacobian>
    void evaluate(const Vec& x,const Vec& rhs,const std::array<double,8>& h,
                  InputPort input,double preamp,double bias,Residual& f,Jacobian& j,
                  Output& o1,Output& o2,bool includeOutputs=true)noexcept{
        if constexpr(std::tuple_size_v<Jacobian> == Q){
            j=reduced_;
            for(int i=0;i<Q;++i){f[i]=-rhs[i];for(int k=0;k<Q;++k)f[i]+=reduced_[i][k]*x[k];}
        }else{
            j[0][0]=reduced_[0][0];j[0][1]=0.0;
            j[1][0]=0.0;j[1][1]=reduced_[1][1];j[1][2]=0.0;
            j[2][1]=0.0;j[2][2]=reduced_[2][2];j[2][3]=reduced_[2][3];
            j[3][2]=reduced_[3][2];j[3][3]=reduced_[3][3];j[3][4]=reduced_[3][4];j[3][5]=reduced_[3][5];
            j[4][3]=reduced_[4][3];j[4][4]=reduced_[4][4];j[4][5]=reduced_[4][5];
            j[5][3]=reduced_[5][3];j[5][4]=reduced_[5][4];j[5][5]=reduced_[5][5];j[5][6]=0.0;j[5][7]=0.0;
            j[6][3]=0.0;j[6][5]=0.0;j[6][6]=reduced_[6][6];
            j[7][4]=0.0;j[7][5]=0.0;j[7][7]=reduced_[7][7];
            f[0]=-rhs[0]+reduced_[0][0]*x[0];
            f[1]=-rhs[1]+reduced_[1][1]*x[1];
            f[2]=-rhs[2]+reduced_[2][2]*x[2]+reduced_[2][3]*x[3];
            f[3]=-rhs[3]+reduced_[3][2]*x[2]+reduced_[3][3]*x[3]+reduced_[3][4]*x[4]+reduced_[3][5]*x[5];
            f[4]=-rhs[4]+reduced_[4][3]*x[3]+reduced_[4][4]*x[4]+reduced_[4][5]*x[5];
            f[5]=-rhs[5]+reduced_[5][3]*x[3]+reduced_[5][4]*x[4]+reduced_[5][5]*x[5];
            f[6]=-rhs[6]+reduced_[6][6]*x[6];
            f[7]=-rhs[7]+reduced_[7][7]*x[7];
        }
        // V2 input grid current loads the upstream Thevenin port exactly for
        // its supplied resistance. Zero resistance is an explicit ideal port.
        const double target=input.voltage-x[0],r=std::max(0.,input.resistance);
        const double vg=(target<=0||r==0)?target:2*target/(1+std::sqrt(1+4*r*target/1000));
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
        if(includeOutputs){
        o1=output(x[6],h[6],bias,gcap_[6]);o2=output(x[7],h[7],bias,gcap_[7]);
        f[6]+=o1.current;j[6][6]+=o1.conductance;f[7]+=o2.current;j[7][7]+=o2.conductance;
        }
    }
    template<class Residual>
    void evaluateResidualOnly(const Vec& x,const Vec& rhs,InputPort input,double preamp,Residual& f)noexcept{
        f[0]=-rhs[0]+reduced_[0][0]*x[0];
        f[1]=-rhs[1]+reduced_[1][1]*x[1];
        f[2]=-rhs[2]+reduced_[2][2]*x[2]+reduced_[2][3]*x[3];
        f[3]=-rhs[3]+reduced_[3][2]*x[2]+reduced_[3][3]*x[3]+reduced_[3][4]*x[4]+reduced_[3][5]*x[5];
        f[4]=-rhs[4]+reduced_[4][3]*x[3]+reduced_[4][4]*x[4]+reduced_[4][5]*x[5];
        f[5]=-rhs[5]+reduced_[5][3]*x[3]+reduced_[5][4]*x[4]+reduced_[5][5]*x[5];
        f[6]=-rhs[6]+reduced_[6][6]*x[6];
        f[7]=-rhs[7]+reduced_[7][7]*x[7];
        const double target=input.voltage-x[0],r=std::max(0.,input.resistance);
        const double vg=(target<=0||r==0)?target:2*target/(1+std::sqrt(1+4*r*target/1000));
        double ia=tube_.lookupIaDouble(vg,x[1]-x[0]);
        const double grid=ig(vg);
        inputGrid_=x[0]+vg;inputCurrent_=grid;
        f[0]-=ia+grid;f[1]+=ia;
        const double vg2=x[1]-x[2];ia=tube_.lookupIaDouble(vg2,preamp-x[2]);
        const double grid2=ig(vg2);
        f[1]+=grid2;f[2]-=ia+grid2;
        preampCurrent_=(preamp-x[1])/100000+ia;
        for(int section=0;section<2;++section){
            const int gridNode=3+section,plate=6+section,k=5;
            const double v=x[gridNode]-x[k];ia=tube_.lookupIaDouble(v,x[plate]-x[k]);
            const double current=ig(v);
            f[plate]+=ia;f[gridNode]+=current;f[k]-=ia+current;
        }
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
        lastJac_=jac;lastJacFromDynamic_=false;
        Vec pb{},pv{};
        for(int i=0;i<passiveCount_;++i){pb[i]=b[Q+i];for(int j=0;j<Q;++j)pb[i]-=cross_[j][i]*x_[j];}
        for(int i=0;i<passiveCount_;++i)for(int j=0;j<passiveCount_;++j)pv[i]+=inverse_[i][j]*pb[j];
        for(int i=0;i<L;++i){int m=map_[i];nodes_[i]=m<0?0:m<Q?x_[m]:pv[m-Q];}
        nodes_[16]=o1.grid;nodes_[17]=o2.grid;
    }
};
} // namespace dsp::circuits::preamps
