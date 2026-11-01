#include "dsp/circuits/preamps/DualInputStage.h"
#include <iostream>
#include <cmath>
#include <algorithm>
int main(){
 int bad=0; dsp::wdf::Triode2DLUT tube(dsp::wdf::make12AY7Params());
 // GE12AY7 page3: held-out .588/3.1mA rows and independently digitized75.9uA row.
 // These points must not be consumed by the table generator.
 const double reference[][3]={{0,77.3696682464,0.00310182615165},
{-1,120.260663507,0.00310426379955},
{-2,165.165876777,0.00310681592263},
{-3,209.123222749,0.00310931417504},
{-4,253.08056872,0.00311181242745},
{-5,297.748815166,0.00311435108286},
{0,11.0636277303,0.000588075880759},
{-0.5,27.8252611586,0.000588075880759},
{-1,48.433048433,0.000588075880759},
{-1.5,69.943019943,0.000588075880759},
{-2,91.1680911681,0.000588075880759},
{-2.5,112.583095916,0.000588075880759},
{-3,132.905982906,0.000588075880759},
{-3.5,153.323836657,0.000588075880759},
{-1,18.7084520418,7.58807588076e-05},
{-1.5,37.7967711301,7.58807588076e-05},
{-2,56.1253561254,7.58807588076e-05},
{-2.5,75.0237416904,7.58807588076e-05},
{-3,93.9221272555,7.58807588076e-05},
{-3.5,112.820512821,7.58807588076e-05},
{-4,129.914529915,7.58807588076e-05},
{-4.5,147.293447293,7.58807588076e-05},
{-5,164.957264957,7.58807588076e-05},
{-5.5,183.095916429,7.58807588076e-05}};
 double worst=0, worstAbs=0;
 for(auto& p:reference){double i,gm,gp;tube.lookupIaAndDerivativesDouble(p[0],p[1],i,gm,gp);
  double e=std::abs(i-p[2]);worst=std::max(worst,e/p[2]);worstAbs=std::max(worstAbs,e);
  bool pass=e<=std::max(.1*p[2],10e-6);if(!pass)++bad;
  std::cout<<"curve vg="<<p[0]<<" vp="<<p[1]<<" reference_A="<<p[2]<<" actual_A="<<i<<" pass="<<pass<<std::endl;}
 double i,gm,gp;tube.lookupIaAndDerivativesDouble(-4,250,i,gm,gp);
 bool nominal=std::abs(i/.003-1)<.05&&std::abs(gm/.00175-1)<.1&&std::abs((1/gp)/25000-1)<.1;
 if(!nominal)++bad;
 std::cout<<"nominal Ia_mA="<<i*1000<<" gm_mS="<<gm*1000<<" rp="<<1/gp<<" pass="<<nominal<<std::endl;
 tube.lookupIaAndDerivativesDouble(-8,250,i,gm,gp);bool cutoff=std::abs(i-10e-6)<=10e-6;if(!cutoff)++bad;
 std::cout<<"approx_cutoff_A="<<i<<" pass="<<cutoff<<std::endl;
 int nonmonotone=0;
 for(int g=0;g<256;++g)for(int a=0;a<256;++a){double x=-30.+36.*g/255.,y=500.*a/255.;tube.lookupIaAndDerivativesDouble(x,y,i,gm,gp);
  if(!std::isfinite(i)||i<0||gm< -1e-9||gp< -1e-9||(a==0&&i!=0))++nonmonotone;}
 if(nonmonotone)++bad;std::cout<<"nonmonotone="<<nonmonotone<<std::endl;
 int badEdges=0;for(double g:{-35.,-30.,-12.,0.,6.,7.})for(double a:{-1.,0.,.01,499.,501.,600.}){
  tube.lookupIaAndDerivativesDouble(g,a,i,gm,gp);if(!std::isfinite(i)||i<0||!std::isfinite(gm)||!std::isfinite(gp)||gm< -1e-9||gp< -1e-9)++badEdges;}
 if(badEdges)++bad;std::cout<<"bad_edges="<<badEdges<<std::endl;
 for(double fs:{44100.,48000.,96000.,192000.}){dsp::circuits::preamps::DualInputStage v1(false);v1.prepare(fs);v1.reset();
  bool dc=v1.plate(0)>=120&&v1.plate(0)<=180&&v1.failures()==0;if(!dc)++bad;
  std::cout<<"V1_DC fs="<<fs<<" plate="<<v1.plate(0)<<" cathode="<<v1.cathode()<<" pass="<<dc<<std::endl;}
 std::cout<<"holdout_max_relative="<<worst<<" max_abs_A="<<worstAbs<<" failures="<<bad<<std::endl;return bad?1:0;
}
