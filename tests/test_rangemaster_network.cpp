#include "dsp/circuits/pedals/TrebleBooster.h"
#include <iostream>
#include <iomanip>
#include <cmath>
int main(int argc,char**argv){
 using dsp::circuits::pedals::TrebleBooster;
 if(argc>1){TrebleBooster t;t.setBoost(.8f);t.setLevel(1);t.setLoadParameters(10000,34000,120e-12f);t.prepare(48000);
 std::cout<<std::setprecision(17);for(int i=0;i<2000;++i){double in=.8*std::sin(6.28318530718*997*i/48000);float y=t.processSample(float(in));auto v=t.getNodeVoltages();std::cout<<float(in)<<','<<v[0]<<','<<v[1]<<','<<v[2]<<','<<y<<'\n';}return 0;}
 int bad=0;for(double fs:{44100.,48000.,96000.,192000.})for(float load:{1000.f,10000.f,1e6f})for(float w:{0.f,.01f,.5f,1.f}){
 TrebleBooster t;t.setBoost(w);t.setLevel(1);t.setLoadParameters(load,34000,120e-12f);t.prepare(fs);double peak=0,maxResidual=0;
 for(int i=0;i<int(fs);++i){float y=t.processSample(float(2*std::sin(6.28318530718*997*i/fs)));peak=std::max(peak,double(std::abs(y)));maxResidual=std::max(maxResidual,t.getResidual());if(!std::isfinite(y))++bad;}
 bool ok=t.getSolverFailures()==0&&maxResidual<1e-10&&t.getSupplyCapCurrent()==0&&(w!=0||peak<1e-10);if(!ok)++bad;
 std::cout<<fs<<' '<<load<<' '<<w<<" peak="<<peak<<" residual="<<maxResidual<<" failures="<<t.getSolverFailures()<<" pass="<<ok<<'\n';}
 return bad?1:0;
}
