#ifdef USE_FAST_5881
#include "dsp/wdf/TungSol5881Fast.h"
#else
#include "dsp/wdf/TungSol5881.h"
#endif
#include <array>
#include <cmath>
#include <iostream>
#include <string>
#include <chrono>
#ifdef USE_FAST_5881
using Tube=dsp::wdf::TungSol5881Fast;
#else
using Tube=dsp::wdf::TungSol5881;
#endif
struct Point{double g,p,s,current;bool screen;};
static constexpr Point held[]={
{-5,18.13685078318219,250,0.061885967210188179,false},
{-5,34.624896949711456,250,0.091637026213609182,false},
{-5,55.23495465787304,250,0.11235138538798432,false},
{-5,75.845012366034624,250,0.12235734258542373,false},
{-5,117.06512778235778,250,0.13166085500336666,false},
{-5,158.28524319868094,250,0.13602202804733934,false},
{-5,199.5053586150041,250,0.1379120314043269,false},
{-5,240.72547403132728,250,0.13980203476131431,false},
{-5,281.94558944765043,250,0.14169203811830181,false},
{-5,323.16570486397359,250,0.14358204147528925,false},
{-5,364.38582028029674,250,0.14464832160328173,false},
{-15,18.13685078318219,250,0.036350547111341391,false},
{-15,34.624896949711456,250,0.039742462786920549,false},
{-15,55.23495465787304,250,0.044806080610389591,false},
{-15,75.845012366034624,250,0.047398528746873468,false},
{-15,117.06512778235778,250,0.055878317935821362,false},
{-15,158.28524319868094,250,0.058592044521803936,false},
{-15,199.5053586150041,250,0.062129494336781568,false},
{-15,240.72547403132728,250,0.064843220922764053,false},
{-15,281.94558944765043,250,0.067556947508746634,false},
{-15,364.38582028029674,250,0.072160677451716629,false},
{-15,446.82605111294311,250,0.074293237707701465,false},
{-15,529.26628194558941,250,0.077249521192681345,false},
{0,18.13685078318219,250,0.066828306584158531,true},
{0,51.112943116240722,250,0.027483637111593608,true},
{0,100.57708161582852,250,0.0071816246655140295,true},
{0,183.01731244847485,250,0.0043718455475285122,true},
{0,20.576131687242796,200,0.086073344793457282,false},
{0,32.921810699588477,200,0.10257331874772099,false},
{0,49.382716049382715,200,0.11332499869771318,false},
{0,82.304526748971185,200,0.11919049851539303,false},
{0,164.60905349794237,200,0.12768140855341978,false},
{0,246.91358024691357,200,0.13411470542272227,false},
{0,329.21810699588474,200,0.13931343439079022,false},
{0,452.67489711934155,200,0.14505391467416787,false},
{0,576.13168724279831,200,0.14914830442256599,false},
{0,641.97530864197529,200,0.15100276084804912,false},
{-40,100.57708161582852,271.24814509480626,0.0019621709124989558,false},
{-40,200.32976092333058,314.14179719703213,0.0088838715174235465,false},
{-40,303.38004946413849,358.45342126957956,0.025719519468347985,false},
{-40,399.83511953833471,399.92910140148393,0.044214876033057855,false},
{-40,496.29018961253087,441.40478153338825,0.070561472267189201,false},
{-40,599.34047815333884,485.71640560593568,0.10268637641646076,false},
};
int main(int argc,char**argv){
#ifdef USE_FAST_5881
 Tube::prepare();
#endif
 bool numericalOnly=argc>1 && std::string(argv[1])=="--numerical";
 int numerical=0,fidelity=0;
 for(double s:{-50.,0.,1.,25.,50.,100.,200.,250.,300.,430.,600.,900.})
 for(double p:{-100.,0.,1.,5.,20.,50.,100.,250.,432.,700.,1200.,2000.})
 for(double g:{-150.,-100.,-80.,-48.,-30.,-20.,-14.,-5.,0.,5.,15.,30.,100.}){
  auto a=Tube::evaluate(g,p,s);
  for(double v:{a.ia,a.is,a.dIa_dVg,a.dIa_dVp,a.dIa_dVs,a.dIs_dVg,a.dIs_dVp,a.dIs_dVs})if(!std::isfinite(v))++numerical;
  if(a.ia<0||a.is<0||(s<=0&&(a.ia!=0||a.is!=0))||(p<=0&&a.ia!=0))++numerical;
 }
 constexpr std::array<std::array<double,3>,10> probes{{{-48,432,430},{-14,250,250},{-18,350,250},{-12.5,300,200},{-5,25,200},{0,75,250},{8,50,300},{-100,432,430},{10,900,500},{-20,5,80}}};
 for(auto x:probes){
#ifdef USE_FAST_5881
  // Bilinear values are continuous; cell-edge derivatives are one-sided.
  // Check the exact analytic Jacobian inside cells, never average two cells.
  x[0]+=.0037;x[1]+=.013;x[2]+=.017;
#endif
 auto a=Tube::evaluate(x[0],x[1],x[2]);std::array<double,6> analytic{a.dIa_dVg,a.dIa_dVp,a.dIa_dVs,a.dIs_dVg,a.dIs_dVp,a.dIs_dVs};
  for(int j=0;j<3;++j){double h=1e-5;auto l=x,u=x;l[j]-=h;u[j]+=h;auto al=Tube::evaluate(l[0],l[1],l[2]),au=Tube::evaluate(u[0],u[1],u[2]);
   for(int k=0;k<2;++k){double fd=((k?au.is:au.ia)-(k?al.is:al.ia))/(2*h),av=analytic[k*3+j];if(std::abs(fd-av)>1e-8+1e-4*std::abs(fd)){++numerical;std::cout<<"JAC_FAIL "<<x[0]<<" "<<x[1]<<" "<<x[2]<<" field "<<k*3+j<<" analytic "<<av<<" fd "<<fd<<std::endl;}}
  }
 }
 struct Nom{double g,p,s,ia,is,gm,rp;};
 constexpr Nom nom[]={{-14,250,250,.075,.0043,.0061,30000},{-12.5,300,200,.048,.0025,.0053,35000},{-18,350,250,.053,.0025,.0052,48000}};
 for(auto q:nom){auto a=Tube::evaluate(q.g,q.p,q.s);double rp=1/a.dIa_dVp;
  bool ok=std::abs(a.ia/q.ia-1)<=.05&&std::abs(a.is-q.is)<=std::max(.1*q.is,.00025)&&std::abs(a.dIa_dVg/q.gm-1)<=.1&&std::abs(rp/q.rp-1)<=.1;
  if(!ok)++numerical;std::cout<<"CALIBRATION "<<q.g<<" "<<q.p<<" "<<q.s<<" Ia "<<a.ia<<" Is "<<a.is<<" gm "<<a.dIa_dVg<<" rp "<<rp<<" pass "<<ok<<std::endl;
 }
 for(Point q:std::array<Point,4>{{{-22.5,360,270,.044,false},{-18,360,225,.039,false},{-22.5,360,270,.0025,true},{-18,360,225,.00175,true}}}){auto a=Tube::evaluate(q.g,q.p,q.s);double current=q.screen?a.is:a.ia;if(std::abs(current/q.current-1)>.1)++numerical;}
 for(std::size_t i=0;i<std::size(held);++i){auto q=held[i];auto a=Tube::evaluate(q.g,q.p,q.s);double actual=q.screen?a.is:a.ia,limit=std::max(q.current*(q.screen?.2:.1),.002);bool ok=std::abs(actual-q.current)<=limit;
  if(!ok)++fidelity;std::cout<<"HOLDOUT "<<i<<" "<<(q.screen?"Is":"Ia")<<" "<<q.g<<" "<<q.p<<" "<<q.s<<" ref "<<q.current<<" actual "<<actual<<" error "<<actual-q.current<<" limit "<<limit<<" pass "<<ok<<std::endl;
 }
 double sum=0;auto start=std::chrono::steady_clock::now();for(int i=0;i<100000;++i){auto a=Tube::evaluate(-48+30*std::sin(i*.001),432-200*std::sin(i*.001),430);sum+=a.ia+a.is;}
 auto ns=std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now()-start).count();
 std::cout<<"BENCH_NS_PER_EVAL "<<double(ns)/100000<<" checksum "<<sum<<std::endl;
 std::cout<<"SUMMARY numerical_failures="<<numerical<<" fidelity_failures="<<fidelity<<" holdouts="<<std::size(held)<<std::endl;
 return numerical || (!numericalOnly&&fidelity)?1:0;
}
