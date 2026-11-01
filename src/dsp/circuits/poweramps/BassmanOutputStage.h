#pragma once
#include "dsp/wdf/TungSol5881Fast.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <limits>

namespace dsp::circuits::poweramps {
// Original two5881s, separate470Rscreen feeds and center-tapped45249 OT.
// The ideal lossless4k:2ohm transformer is an explicitly reduced component,
// not a measured45249 magnetic model. No invented saturation or extra16kHz pole.
// Nominal ratio corroborated by Hammond1750K/1760K replacement specifications.
// The terminal load must return total current of the FOUR parallel drivers.
class BassmanOutputStage {
public:
    struct Result {double secondary=0,plateCurrent=0,screenCurrent=0;
        std::array<double,2> plate{},screen{},ia{},is{};};
    // Explicitly call outside the audio thread before using the fast surface.
    void prepare() {wdf::TungSol5881Fast::prepare();reset();}
    void reset() noexcept {x_={0,430,430};result_={};converged_=true;fallbackCount_=0;fallbackEvaluations_=0;iterations_=0;residual_=0;secondaryResidual_=0;}
    // A common amplifier solve owns secondary KCL and NFB closure. This method
    // fixes secondary voltage and solves only the two original screen feeds.
    template<class Load>
    Result solveAtSecondary(double grid1,double grid2,double plateRail,double screenRail,
            Load& load,double feedbackCurrent,double secondary) noexcept {
        const double g[2]{grid1,grid2};iterations_=0;
        const auto point=scalarPoint(g,plateRail,screenRail,load,feedbackCurrent,secondary,false);
        x_=point.point;result_=point.result;
        secondaryResidual_=point.residual;residual_=point.screenResidual;
        converged_=std::isfinite(residual_)&&residual_<1e-9;
        return result_;
    }
    // Load::solveTrial(voltage)->{current,conductance}; no history advancement.
    template<class Load>
    Result solveTrial(double grid1,double grid2,double plateRail,double screenRail,
                      Load& load,double feedbackCurrent=0) noexcept {
        const double previousSecondary=x_[0];
        double g[2]{grid1,grid2};converged_=false;
        for(iterations_=0;iterations_<32;++iterations_){
            std::array<double,3> f{};std::array<std::array<double,3>,3> j{};
            evaluate(g,plateRail,screenRail,load,feedbackCurrent,x_,f,j);
            residual_=std::max({std::abs(f[0]),std::abs(f[1]),std::abs(f[2])});
            if(residual_<1e-9){converged_=true;break;}
            auto a=j;auto d=f;
            bool singular=false;
            for(int k=0;k<3;++k){int p=k;for(int i=k+1;i<3;++i)if(std::abs(a[i][k])>std::abs(a[p][k]))p=i;
                std::swap(a[k],a[p]);std::swap(d[k],d[p]);
                if(!std::isfinite(a[k][k])||std::abs(a[k][k])<1e-20){singular=true;break;}
                for(int i=k+1;i<3;++i){double m=a[i][k]/a[k][k];for(int z=k+1;z<3;++z)a[i][z]-=m*a[k][z];d[i]-=m*d[k];}}
            if(singular)break;
            for(int i=2;i>=0;--i){for(int k=i+1;k<3;++k)d[i]-=a[i][k]*d[k];d[i]/=a[i][i];}
            double scale=1;scale=std::min(scale,4./std::max(1e-20,std::abs(d[0])));
            for(int i=1;i<3;++i)scale=std::min(scale,40./std::max(1e-20,std::abs(d[i])));
            bool accepted=false;
            for(int step=0;step<12;++step){auto next=x_;for(int i=0;i<3;++i)next[i]-=scale*d[i];
                std::array<double,3> nf{};std::array<std::array<double,3>,3> nj{};
                evaluate(g,plateRail,screenRail,load,feedbackCurrent,next,nf,nj);
                const double r=std::max({std::abs(nf[0]),std::abs(nf[1]),std::abs(nf[2])});
                if(r<residual_){x_=next;accepted=true;break;}scale*=.5;
            }
            if(!accepted)break;
        }
        // Re-evaluate accepted point to leave the load trial consistent.
        std::array<double,3> f{};std::array<std::array<double,3>,3> j{};
        evaluate(g,plateRail,screenRail,load,feedbackCurrent,x_,f,j);
        residual_=std::max({std::abs(f[0]),std::abs(f[1]),std::abs(f[2])});
        if(!(residual_<1e-9)) {
            ++fallbackCount_;
            bracketedFallback(g,plateRail,screenRail,load,feedbackCurrent,previousSecondary);
            evaluate(g,plateRail,screenRail,load,feedbackCurrent,x_,f,j);
            residual_=std::max({std::abs(f[0]),std::abs(f[1]),std::abs(f[2])});
        }
        secondaryResidual_=f[0];
        converged_=std::isfinite(residual_)&&residual_<1e-9;return result_;
    }
    const Result& getResult()const noexcept{return result_;}
    bool converged()const noexcept{return converged_;}
    double getResidualAmps()const noexcept{return residual_;}
    double signedSecondaryResidual()const noexcept{return secondaryResidual_;}
    int getIterations()const noexcept{return std::min(iterations_+1,32);}
    unsigned getFallbackCount()const noexcept{return fallbackCount_;}
    unsigned getFallbackEvaluations()const noexcept{return fallbackEvaluations_;}
    static constexpr double halfTurnsRatio=22.360679774997896964;
private:
    struct ScalarPoint { std::array<double,3> point{};double residual=0,screenResidual=0;Result result{}; };
    // Eliminate the two screen nodes by bounded scalar solves. With positive
    // screen supply their physical roots lie between ground and the supply:
    // the screen cannot generate current through its original 470R feed.
    template<class Load>
    ScalarPoint scalarPoint(const double* grid,double plateRail,double screenRail,
            Load& load,double feedback,double secondary,bool countFallback=true) noexcept {
        if(countFallback)++fallbackEvaluations_;
        ScalarPoint out;out.point[0]=secondary;out.result.secondary=secondary;
        for(int k=0;k<2;++k){
            const double plate=plateRail+(k?1.:-1.)*halfTurnsRatio*secondary;
            double low=0,high=std::max(0.,screenRail),screen=std::clamp(x_[k+1],low,high);
            wdf::TungSol5881Fast::Result tube{};double evaluatedScreen=std::numeric_limits<double>::quiet_NaN();
            if(screenRail<=0)screen=screenRail;
            else for(int j=0;j<48;++j){
                tube=wdf::TungSol5881Fast::evaluate(grid[k],plate,screen);evaluatedScreen=screen;
                const double f=(screen-screenRail)/470.+tube.is;
                if(std::abs(f)<1e-12)break;
                if(f>0)high=screen;else low=screen;
                const double next=screen-f/(1./470.+tube.dIs_dVs);
                screen=std::isfinite(next)&&next>low&&next<high?next:.5*(low+high);
            }
            if(screen!=evaluatedScreen)tube=wdf::TungSol5881Fast::evaluate(grid[k],plate,screen);
            out.point[k+1]=screen;
            out.result.plate[k]=plate;out.result.screen[k]=screen;
            out.result.ia[k]=tube.ia;out.result.is[k]=tube.is;
            out.screenResidual=std::max(out.screenResidual,std::abs((screen-screenRail)*(1./470.)+tube.is));
        }
        out.result.plateCurrent=out.result.ia[0]+out.result.ia[1];
        out.result.screenCurrent=out.result.is[0]+out.result.is[1];
        out.residual=load.solveTrial(secondary).current+feedback-halfTurnsRatio*(out.result.ia[0]-out.result.ia[1]);
        return out;
    }
    template<class Load>
    ScalarPoint bracketRoot(const double* grid,double plateRail,double screenRail,
            Load& load,double feedback,ScalarPoint left,ScalarPoint right) noexcept {
        ScalarPoint mid=left;
        for(int i=0;i<48;++i){
            mid=scalarPoint(grid,plateRail,screenRail,load,feedback,.5*(left.point[0]+right.point[0]));
            if(std::abs(mid.residual)<1e-11)break;
            if((mid.residual>0)==(left.residual>0))left=mid;else right=mid;
        }
        return mid;
    }
    template<class Load>
    void bracketedFallback(const double* grid,double plateRail,double screenRail,
            Load& load,double feedback,double previous) noexcept {
        auto left=scalarPoint(grid,plateRail,screenRail,load,feedback,previous),right=left;
        if(std::abs(left.residual)<1e-11){x_=left.point;return;}
        // A tetrode kink can make the full Newton Jacobian indefinite. Search
        // outward from the preceding solution, retaining the nearest bracketed
        // branch instead of jumping arbitrarily to the ends of a global range.
        for(int shell=1;shell<=256;++shell){
            auto nextLeft=scalarPoint(grid,plateRail,screenRail,load,feedback,previous-.25*shell);
            auto nextRight=scalarPoint(grid,plateRail,screenRail,load,feedback,previous+.25*shell);
            const bool hasLeft=nextLeft.residual*left.residual<=0;
            const bool hasRight=nextRight.residual*right.residual<=0;
            if(hasLeft||hasRight){
                ScalarPoint candidate;
                if(hasLeft)candidate=bracketRoot(grid,plateRail,screenRail,load,feedback,nextLeft,left);
                if(hasRight){auto other=bracketRoot(grid,plateRail,screenRail,load,feedback,right,nextRight);
                    if(!hasLeft||std::abs(other.point[0]-previous)<std::abs(candidate.point[0]-previous))candidate=other;}
                x_=candidate.point;return;
            }
            left=nextLeft;right=nextRight;
        }
        // Failure remains visible to the caller; never relax the KCL tolerance.
    }
    template<class Load>
    void evaluate(const double* grid,double plateRail,double screenRail,Load& load,double feedback,
            const std::array<double,3>& x,std::array<double,3>& f,std::array<std::array<double,3>,3>& j) noexcept {
        constexpr double n=halfTurnsRatio,gs=1./470.;
        const auto t0=wdf::TungSol5881Fast::evaluate(grid[0],plateRail-n*x[0],x[1]);
        const auto t1=wdf::TungSol5881Fast::evaluate(grid[1],plateRail+n*x[0],x[2]);
        const auto speaker=load.solveTrial(x[0]);
        f[0]=speaker.current+feedback-n*(t0.ia-t1.ia);
        f[1]=(x[1]-screenRail)*gs+t0.is;
        f[2]=(x[2]-screenRail)*gs+t1.is;
        j[0]={speaker.conductance+n*n*(t0.dIa_dVp+t1.dIa_dVp),-n*t0.dIa_dVs,n*t1.dIa_dVs};
        j[1]={-n*t0.dIs_dVp,gs+t0.dIs_dVs,0};
        j[2]={n*t1.dIs_dVp,0,gs+t1.dIs_dVs};
        result_={x[0],t0.ia+t1.ia,t0.is+t1.is,{plateRail-n*x[0],plateRail+n*x[0]},
            {x[1],x[2]},{t0.ia,t1.ia},{t0.is,t1.is}};
    }
    std::array<double,3> x_{0,430,430};Result result_{};
    double residual_=0,secondaryResidual_=0;int iterations_=0;bool converged_=true;
    unsigned fallbackCount_=0,fallbackEvaluations_=0;
};
}
