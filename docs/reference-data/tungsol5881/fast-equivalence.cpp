#include "dsp/wdf/TungSol5881Fast.h"
#include <iostream>
#include <cmath>
#include <chrono>
#include <cstdint>
using Fast=dsp::wdf::TungSol5881Fast;
using Ref=dsp::wdf::TungSol5881;
int main(){auto t=std::chrono::steady_clock::now();Fast::prepare();std::cout<<"prepare_seconds "<<std::chrono::duration<double>(std::chrono::steady_clock::now()-t).count()<<std::endl;
 uint32_t seed=1234567;auto rnd=[&](){seed=1664525*seed+1013904223;return double(seed)/4294967296.;};
 int failed=0;double ma=0,ms=0,mratio=0;double worst[6]{};
 for(int i=0;i<100000;++i){double g=-100+120*rnd(),p=1000*rnd(),s=1+599*rnd();auto a=Ref::evaluate(g,p,s),b=Fast::evaluate(g,p,s);
  double ea=std::abs(a.ia-b.ia),es=std::abs(a.is-b.is);ma=std::max(ma,ea);ms=std::max(ms,es);double rat=std::max(ea/std::max(.01*a.ia,.0002),es/std::max(.01*a.is,.0002));
  if(rat>mratio){mratio=rat;worst[0]=g;worst[1]=p;worst[2]=s;worst[3]=a.ia;worst[4]=b.ia;worst[5]=es;}
  if(rat>1){++failed;std::cout<<"FAIL "<<g<<" "<<p<<" "<<s<<" Ia "<<a.ia<<" "<<b.ia<<" Is "<<a.is<<" "<<b.is<<std::endl;}
 }
 int jacfail=0;
 for(int i=0;i<5000;++i){std::array<double,3> x{-100+120*rnd(),1000*rnd(),1+599*rnd()};auto a=Fast::evaluate(x[0],x[1],x[2]);double exact[]={a.dIa_dVg,a.dIa_dVp,a.dIa_dVs,a.dIs_dVg,a.dIs_dVp,a.dIs_dVs};
  for(int j=0;j<3;++j){auto l=x,u=x;double h=1e-6;l[j]-=h;u[j]+=h;auto al=Fast::evaluate(l[0],l[1],l[2]),au=Fast::evaluate(u[0],u[1],u[2]);double fd[]={(au.ia-al.ia)/(2*h),(au.is-al.is)/(2*h)};
   for(int k=0;k<2;++k)if(std::abs(fd[k]-exact[k*3+j])>1e-7+1e-3*std::abs(fd[k]))++jacfail;
  }
 }
 std::cout<<"dense_jacobian_failures "<<jacfail<<std::endl;
 std::cout<<"100000 domain points: g[-100,20] p[0,1000] s[1,600]; limit max(1%,0.2mA) "<<std::endl;
 std::cout<<"failures "<<failed<<" max_ia_error_A "<<ma<<" max_is_error_A "<<ms<<" max_limit_ratio "<<mratio<<std::endl;
 std::cout<<"worst ";for(double v:worst)std::cout<<v<<" ";std::cout<<std::endl;
 return failed||jacfail?1:0;
}
