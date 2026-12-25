#include "dsp/circuits/RigManager.h"
#include <iostream>
#include <cmath>
#include <memory>
#include <algorithm>
using namespace dsp::circuits;
int main(){int failures=0;double maxGroundDifference=0;
 for(double rate:{176400.,192000.,384000.}){
  preamps::TweedPreamp pre;TweedAmplifier amp;pre.prepare(rate);pre.enablePhysicalInput(6500);pre.setVolume(.5f);pre.setNormalVolume(.3f);amp.prepare(rate);
  long samples=0,solverBad=0,nonfinite=0;double peak=0;
  auto run=[&](double seconds){for(int i=0;i<int(seconds*rate);++i){float in=float(.1*std::sin(6.283185307179586*220*samples/rate));float y=amp.processSample(in,.5f,pre);++samples;peak=std::max(peak,std::abs(double(y)));
   const auto r=amp.getSupply().getRails();if(!std::isfinite(y)||!std::isfinite(r.plate)||!std::isfinite(r.screen)||!std::isfinite(r.phaseInverter)||!std::isfinite(r.preamp)||!std::isfinite(r.bias))++nonfinite;
   if(!amp.converged()){if(solverBad<4)std::cout<<"UNCONVERGED rate="<<rate<<" sample="<<samples<<" plate="<<r.plate<<" preamp="<<r.preamp<<" bias="<<r.bias<<" residualV="<<amp.getResidualVolts()<<" residualA="<<amp.getResidualAmps()<<std::endl;++solverBad;}
  }};
  run(.03);double warm=amp.getSupply().getRails().plate;
  auto alt=amp;auto altPre=pre;alt.setSwitches(true,true,1);for(int n=0;n<256;++n){float x=float(.1*std::sin(n*.03));double a=amp.processSample(x,.5f,pre),b=alt.processSample(x,.5f,altPre);maxGroundDifference=std::max(maxGroundDifference,std::abs(a-b));}
  amp.setSwitches(true,false,0);run(.15);double standby=amp.getSupply().getRails().plate;
  if(!(standby<warm-5)||amp.getSupply().getAmplifierHeaterRms()!=6.3||amp.getSupply().getRectifierHeaterRms()!=5)++failures;
  amp.setSwitches(true,true,0);run(.10);double resumed=amp.getSupply().getRails().plate;if(!(resumed>standby+5))++failures;
  amp.setSwitches(false,true,0);run(.15);double off=amp.getSupply().getRails().plate;if(!(off<resumed-5)||amp.getSupply().getAmplifierHeaterRms()!=0||amp.getSupply().getRectifierHeaterRms()!=0)++failures;
  amp.setSwitches(true,true,0);run(.10);double restored=amp.getSupply().getRails().plate;if(!(restored>off+5))++failures;
  for(int input=0;input<5;++input){pre.setInputChannel(input);run(.004);}
  for(float bright:{0.f,1.f})for(float normal:{0.f,1.f}){pre.setVolume(bright);pre.setNormalVolume(normal);run(.004);}
  if(solverBad||nonfinite)++failures;
  std::cout<<"RATE "<<rate<<" samples "<<samples<<" failed "<<solverBad<<" nonfinite "<<nonfinite<<" peak "<<peak<<" rails_warm_standby_resume_off_restore "<<warm<<" "<<standby<<" "<<resumed<<" "<<off<<" "<<restored<<std::endl;
 }
 // Actual Rig routing uses exact input only for an unfiltered Thevenin source.
 auto rig=std::make_unique<RigManager>();rig->prepare(48000,128);rig->setRigPreset(RigPreset::Tweed59);rig->setPedalBypass(false);
 for(auto pedal:{PedalType::None,PedalType::BritBluesOD,PedalType::GreenOD9,PedalType::YellowAsymOD,PedalType::RoundFuzzGe,PedalType::TrebleBooster,PedalType::PlusDist,PedalType::BlackOpDist,PedalType::GoldTransparentOD,PedalType::OrangeDist,PedalType::BritFuzzMk2,PedalType::SustainFuzz,PedalType::BritDrive,PedalType::OrangePhase,PedalType::BlueChorus,PedalType::AnalogEcho,PedalType::RedComp,PedalType::PhotoVibe}){
  rig->setPedalType(pedal);const bool expected=pedal==PedalType::None||pedal==PedalType::BritBluesOD;
  if(rig->getTweedPreamp().getInputStage().physicalInputEnabled()!=expected)++failures;
  rig->setPedalBypass(true);if(rig->getTweedPreamp().getInputStage().physicalInputEnabled()==(pedal==PedalType::PhotoVibe))++failures; // its CANCEL switch leaves it in the path
  rig->setPedalBypass(false);
 }
 if(maxGroundDifference!=0)++failures;
 std::cout<<"GROUND audio_maxdiff "<<maxGroundDifference<<" FAILURES "<<failures<<std::endl;return failures?1:0;
}
