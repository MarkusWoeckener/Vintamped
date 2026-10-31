#include "dsp/circuits/RigManager.h"
#include <fstream>
#include <iostream>
#include <array>
#include <cmath>
int main(int argc,char**argv){
 if(argc!=2)return 2;int bad=0;
 for(double rate:{44100.,48000.,96000.,192000.}){
  dsp::circuits::RigManager rig;rig.prepare(rate,128);rig.setRigPreset(dsp::circuits::RigPreset::Bluesbreaker62);
  bool selected=rig.getCabType()==dsp::circuits::CabType::BluesbreakerAlnico2x12;
  auto p=rig.getSpeaker().getParameters();double fs=std::sqrt(p.Kms0/p.Mms)/(2*std::numbers::pi);
  bool load=std::abs(p.Re0-5.9)<1e-5&&std::abs(fs-75)<.01;
  std::ofstream file(std::string(argv[1])+"/cab-"+std::to_string(int(rate))+".csv");
  file<<"left,right\n";double delta=0,tail=0;
  for(int n=0;n<int(rate*.08);++n){auto l=rig.getCabConvolverL().processSample(n==0?1.f:0.f),r=rig.getCabConvolverR().processSample(n==0?1.f:0.f);file<<l<<','<<r<<'\n';delta=std::max(delta,double(std::abs(l-r)));if(!std::isfinite(l)||!std::isfinite(r))++bad;if(n>rate*.04)tail=std::max(tail,double(std::abs(l)));}
  bool ok=selected&&load&&delta==0&&tail<1e-6;if(!ok)++bad;
  std::cout<<"rate="<<rate<<" original_configuration="<<selected<<" Re="<<p.Re0<<" Fs="<<fs<<" LR="<<delta<<" tail="<<tail<<" pass="<<ok<<'\n';
 }
 return bad?1:0;
}
