#include "dsp/circuits/preamps/BritKT66Tremolo.h"
#include "dsp/circuits/preamps/DualInputStage.h"
#include <iostream>
#include <complex>
using namespace dsp::circuits::preamps;
constexpr double pi=3.141592653589793;
int main(){int bad=0;double slow=0,fast=0;
 // Valve voltage chart of the drawing, V2: plate 140 V, cathode 1.2 V.
 {BritKT66Tremolo lfo;lfo.prepare(48000);const double p=lfo.restPlate(),k=lfo.restCathode();
  const bool pass=std::abs(p-140)<140*.05&&std::abs(k-1.2)<1.2*.1;if(!pass)++bad;
  std::cout<<"V2 rest plate="<<p<<" cathode="<<k<<" pass="<<pass<<'\n';}
 for(float speed:{0.f,.5f,1.f}){
  BritKT66Tremolo lfo;lfo.setSpeed(speed);lfo.prepare(48000);int crossings=0;double last=lfo.plate(),lo=1000,hi=-1000;
  for(int i=0;i<480000;++i){lfo.process();double v=lfo.plate();if(v>lfo.restPlate()&&last<=lfo.restPlate())++crossings;last=v;lo=std::min(lo,v);hi=std::max(hi,v);}
  double hz=crossings/10.;bool pass=hz>2&&hz<12&&hi-lo>40&&lfo.failures()==0;if(!pass)++bad;if(speed==0)slow=hz;if(speed==1)fast=hz;
  std::cout<<"self-start speed="<<speed<<" hz="<<hz<<" span="<<hi-lo<<" pass="<<pass<<'\n';
 }if(fast<slow*1.4)++bad;
 double lowDepth=0,highDepth=0;
 for(float depth:{0.f,1.f}){
  BritKT66Tremolo lfo;lfo.prepare(48000);DualInputStage stage(true);stage.prepare(48000);stage.setVolumes(0,.5);stage.setInput(1);stage.setTremoloDepth(depth);
  double min=1e9,max=0;std::complex<double> carrier{};
  for(int i=0;i<144000;++i){stage.setTremoloBase(lfo.process(),true);double phase=2*pi*440*i/48000,y=stage.processSample(float(.02*std::sin(phase)));carrier+=y*std::exp(std::complex<double>(0,-phase));
   if(i%1200==1199){if(i>=48000){min=std::min(min,std::abs(carrier));max=std::max(max,std::abs(carrier));}carrier={};}}
  double amount=1-min/max;if(depth==0)lowDepth=amount;else highDepth=amount;bool pass=stage.failures()==0&&std::isfinite(amount);if(!pass)++bad;
  std::cout<<"intensity="<<depth<<" carrier_modulation="<<amount<<" pass="<<pass<<'\n';
 }if(!(highDepth>lowDepth+.25&&highDepth>.6))++bad;
 // Footswitch opens the transistor while preserving the passive tap.
 DualInputStage a(true),b(true);a.setInput(1);b.setInput(1);a.setVolumes(.6,.6);b.setVolumes(.6,.6);double diff=0;
 for(int i=0;i<48000;++i){double x=.02*std::sin(2*pi*440*i/48000);a.setTremoloBase(-.3,false);b.setTremoloBase(4,false);diff=std::max(diff,double(std::abs(a.processSample(x)-b.processSample(x))));}
 if(diff!=0)++bad;std::cout<<"footswitch-off drive-independence max_diff="<<diff<<'\n';
 // Regression: large input changes must not cause the former 5D Newton blow-up.
 for(double rate:{44100.,48000.,96000.,192000.})for(float depth:{0.f,1.f})for(int input:{0,1,2}){
  BritKT66Tremolo lfo;lfo.prepare(rate);DualInputStage stage(true);stage.prepare(rate);stage.setVolumes(1,1);stage.setInput(input);stage.setTremoloDepth(depth);double peak=0;
  for(int i=0;i<int(rate*.5);++i){stage.setTremoloBase(lfo.process(),true);double y=stage.processSample(2*std::sin(2*pi*997*i/rate));if(!std::isfinite(y))++bad;peak=std::max(peak,std::abs(y));}
  bool pass=stage.failures()==0&&peak<150;if(!pass)++bad;std::cout<<"stress "<<rate<<' '<<depth<<' '<<input<<" peak="<<peak<<" pass="<<pass<<'\n';
 }std::cout<<"failures="<<bad<<'\n';return bad?1:0;}
