#pragma once
#include "TungSol5881.h"
#include <atomic>
#include <mutex>
#include <vector>
#include <algorithm>
namespace dsp::wdf {
// Fast sampling of TungSol5881; no changed circuit/device law.
// prepare() is an explicit non-audio-thread operation. Until then evaluate()
// uses the allocation-free direct reference, never lazy allocation in callback.
class TungSol5881Fast {
public:
 using Result=TungSol5881::Result;
 static void prepare(){std::call_once(initialized_,[]{
  using namespace tungsol5881_detail;
  family_.resize(NG*NP);zero_.resize(NS*NZP);screen_.resize(NP);factor_.resize(NG);
  for(int j=0;j<NP;++j){double p=plateCoordinate(j);
   screen_[j]=float(screenBase(V{p}).v);
   for(int i=0;i<NG;++i)family_[i*NP+j]=float(family(V{gridCoordinate(i)},V{p}).v);
  }
  for(int i=0;i<NS;++i)for(int j=0;j<NZP;++j)zero_[i*NZP+j]=i==0?0.f:float(zeroGrid(V{double(i)*2},V{plateCoordinate(j)}).v);
  for(int i=0;i<NG;++i){double g=gridCoordinate(i),v;
   if(g<factorFirstGrid)v=factorFirstCurrent*std::pow(std::max((g-cutoff)/(factorFirstGrid-cutoff),0.0),tailExponent);
   else if(g>=0)v=1;else v=curve(screenFactor,V{g}).v;
   factor_[i]=float(v);
  }
  ready_.store(true,std::memory_order_release);
 });}
 static bool ready() noexcept{return ready_.load(std::memory_order_acquire);}
 static Result evaluate(double vg,double vp,double vs) noexcept {
  using namespace tungsol5881_detail;
  if(!ready())return TungSol5881::evaluate(vg,vp,vs);
  if(!std::isfinite(vg)||!std::isfinite(vp)||!std::isfinite(vs)||vs<=0)return {};
  const double r=vs/250,gn=vg/r,pn=std::max(vp,0.0)/r;
  if(vs>600||vp>1000||gn>15||pn>30000)return TungSol5881::evaluate(vg,vp,vs);
  if(gn<=cutoff && vg<-25 && !nearAnchor(vg,vp,vs))return {};
  auto g=gridIndex(std::max(gn,-50.0));auto p=plateIndex(pn);
  // The physical cutoff falls inside the first nonzero table cell. Its
  // zero-valued left endpoint is at cutoff, not at the preceding uniform
  // grid coordinate. Otherwise the early cutoff branch introduces an
  // artificial current jump and can leave a KCL root unsatisfiable.
  constexpr int cutoffCell=int((cutoff+50)*8);
  constexpr double cutoffUpper=-50+(cutoffCell+1)*.125;
  if(g.i==cutoffCell){
   if(gn<=cutoff)g={cutoffCell,0,0};
   else g={cutoffCell,(gn-cutoff)/(cutoffUpper-cutoff),1/(cutoffUpper-cutoff)};
  }
  auto f=sample(family_,NP,g,p);
  auto c=sampleRow(family_,NP*400,p); // g=0 row: (-50)/.125 => 400.
  auto z=sample(zero_,NZP,uniformIndex(vs,2,NS),zeroIndex(std::max(vp,0.0)));
  Result out{};
  if(vp>0 && c.v>1e-18){
   double ratio=f.v/c.v,ng=f.dx/c.v,np=(f.dy-ratio*c.d)/c.v;
   out.ia=ratio*z.v;
   out.dIa_dVg=ng*z.v/r;
   out.dIa_dVp=np*z.v/r+ratio*z.dy;
   out.dIa_dVs=(-ng*gn-np*pn)*z.v/vs+ratio*z.dx;
   for(const auto& a:anchors){
    double dg=vg-a.g,dp=vp-a.p,ds=vs-a.s;
    if(std::abs(dg)>=2||std::abs(dp)>=100||std::abs(ds)>=25)continue;
    auto bg=bumpValue(dg/2,2),bp=bumpValue(dp/100,100),bs=bumpValue(ds/25,25);
    double delta=a.current+a.gm*dg+a.gp*dp,w=bg.v*bp.v*bs.v;
    out.ia+=delta*w;
    out.dIa_dVg+=a.gm*w+delta*bg.d*bp.v*bs.v;
    out.dIa_dVp+=a.gp*w+delta*bg.v*bp.d*bs.v;
    out.dIa_dVs+=delta*bg.v*bp.v*bs.d;
   }
   if(out.ia<=0)out.ia=out.dIa_dVg=out.dIa_dVp=out.dIa_dVs=0;
  }
  auto ib=sampleRow(screen_,0,p),sf=sampleRow(factor_,0,g);
  double scale=r*std::sqrt(r);
  out.is=ib.v*sf.v*scale;
  out.dIs_dVg=ib.v*sf.d*scale/r;
  out.dIs_dVp=vp>=0?ib.d*sf.v*scale/r:0;
  out.dIs_dVs=(1.5*ib.v*sf.v-ib.d*pn*sf.v-ib.v*sf.d*gn)*scale/vs;
  out.ia*=.001;out.is*=.001;out.dIa_dVg*=.001;out.dIa_dVp*=.001;out.dIa_dVs*=.001;out.dIs_dVg*=.001;out.dIs_dVp*=.001;out.dIs_dVs*=.001;
  if(gn>14||vp>980||vs>580||pn>29000){
   Weight w{};
   addWeight(w,gn,14,15,1/r,0,-gn/vs);
   addWeight(w,vp,980,1000,0,1,0);
   addWeight(w,vs,580,600,0,0,1);
   addWeight(w,pn,29000,30000,0,vp>0?1/r:0,-pn/vs);
   auto ref=TungSol5881::evaluate(vg,vp,vs);double a=ref.ia-out.ia,b=ref.is-out.is;
   out.dIa_dVg=out.dIa_dVg*(1-w.v)+ref.dIa_dVg*w.v+a*w.g;
   out.dIa_dVp=out.dIa_dVp*(1-w.v)+ref.dIa_dVp*w.v+a*w.p;
   out.dIa_dVs=out.dIa_dVs*(1-w.v)+ref.dIa_dVs*w.v+a*w.s;
   out.dIs_dVg=out.dIs_dVg*(1-w.v)+ref.dIs_dVg*w.v+b*w.g;
   out.dIs_dVp=out.dIs_dVp*(1-w.v)+ref.dIs_dVp*w.v+b*w.p;
   out.dIs_dVs=out.dIs_dVs*(1-w.v)+ref.dIs_dVs*w.v+b*w.s;
   out.ia+=a*w.v;out.is+=b*w.v;
  }
  return out;
 }
private:
 struct Weight{double v=0,g=0,p=0,s=0;};
 static void addWeight(Weight& a,double x,double lo,double hi,double dg,double dp,double ds){
  if(x<=lo)return;double t=std::clamp((x-lo)/(hi-lo),0.,1.),v=t*t*(3-2*t),d=6*t*(1-t)/(hi-lo);
  double remaining=1-a.v;a.g=a.g*(1-v)+remaining*d*dg;a.p=a.p*(1-v)+remaining*d*dp;a.s=a.s*(1-v)+remaining*d*ds;a.v+=remaining*v;
 }

 static constexpr int NG=641,NP=1091,NS=301,NZP=801;
 struct Index{int i;double t,inv;};
 struct One{double v,d;};
 struct Two{double v,dx,dy;};
 inline static std::once_flag initialized_;
 inline static std::atomic<bool> ready_{false};
 inline static std::vector<float> family_,zero_,screen_,factor_;
 static double gridCoordinate(int i){return -50+i*.125;}
 static double plateCoordinate(int i){if(i<=400)return i*.5;if(i<=800)return 200+(i-400)*2.;return 1000+(i-800)*100.;}
 static Index uniformIndex(double x,double step,int count){double u=x/step;int i=std::min(int(u),count-2);i=std::max(i,0);return {i,std::clamp(u-i,0.,1.),1/step};}
 static Index gridIndex(double g){return uniformIndex(g+50,.125,NG);}
 static Index zeroIndex(double p){if(p>=1000)return {799,1,.5};return plateIndex(p);}
 static Index plateIndex(double p){
  if(p<200)return uniformIndex(p,.5,401);
  if(p<1000){auto a=uniformIndex(p-200,2,401);a.i+=400;return a;}
  auto a=uniformIndex(p-1000,100,291);a.i+=800;return a;
 }
 static One sampleRow(const std::vector<float>& a,int offset,Index x){double v0=a[offset+x.i],v1=a[offset+x.i+1];return {v0+(v1-v0)*x.t,(v1-v0)*x.inv};}
 static Two sample(const std::vector<float>& a,int stride,Index x,Index y){
  auto l=sampleRow(a,x.i*stride,y),u=sampleRow(a,(x.i+1)*stride,y);
  return {l.v+(u.v-l.v)*x.t,(u.v-l.v)*x.inv,l.d+(u.d-l.d)*x.t};
 }
 static One bumpValue(double x,double width){double q=1-x*x;return {q*q*q,-6*x*q*q/width};}
 static bool nearAnchor(double g,double p,double s){for(const auto& a:tungsol5881_detail::anchors)if(std::abs(g-a.g)<2&&std::abs(p-a.p)<100&&std::abs(s-a.s)<25)return true;return false;}
};
} // namespace dsp::wdf
