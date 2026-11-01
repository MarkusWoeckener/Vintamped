#include "dsp/circuits/preamps/BassmanPreamp.h"
#include "dsp/circuits/poweramps/Poweramp6L6.h"
#include <iostream>
#include <cmath>
#include <chrono>
int main(){
 int bad=0;
 // Independent finite-difference check of the V1 nonlinear output port.
 for(float volume:{.1f,.5f,1.f}){
  dsp::circuits::preamps::DualInputStage input(false);input.prepare(192000);input.setVolumes(volume,.7f);input.setInput(2);
  for(float signal:{-.5f,0.f,.1f,1.f})for(double current:{0.,10e-6,100e-6}){
   input.solveTrial(signal,current);const double r=input.mixerPortResistance();
   const double h=1e-8,plus=input.solveTrial(signal,current+h),minus=input.solveTrial(signal,current-h);
   const double fd=-(plus-minus)/(2*h);if(!std::isfinite(r)||r<=0||std::abs(fd-r)>.002*r)++bad;
   input.solveTrial(signal,current);auto once=input,repeated=input;
   once.solveTrial(signal,current);once.commit();repeated.solveTrial(signal+.1f,current+1e-6);repeated.solveTrial(signal,current);repeated.commit();
   if(std::abs(once.processSample(.02f)-repeated.processSample(.02f))>1e-4)++bad;
  }
 }
 auto start=std::chrono::steady_clock::now();
 std::cout<<"volume,inputV,nonfinite,stageFailures,portFailures,maxPortIts,maxStageIts,maxPortA,maxPortV,maxOutputV,maxGridA"<<std::endl;
 for(float volume:{.1f,.5f,1.f})for(float amplitude:{.01f,.2f,1.f,4.f,12.f}){
  dsp::circuits::preamps::BassmanPreamp pre;dsp::circuits::poweramps::Poweramp6L6 power;
  pre.prepare(192000);power.prepare(192000);pre.setInputChannel(2);pre.setVolume(volume);pre.setNormalVolume(volume);
  int nonfinite=0,stageFail=0,portFail=0,maxPort=0,maxStage=0;double maxA=0,maxV=0,peak=0,maxGrid=0;
  for(int n=0;n<38400;++n){
   if(n%12800==0){const float control=float(n/12800)*.5f;pre.setBass(control);pre.setMiddle(control);pre.setTreble(control);power.setPresence(control);}
   const float in=n<28800?amplitude*std::sin(2*3.141592653589793*440*n/192000):0;
   const auto d=pre.processCoupled(in,power.getSecondaryVoltage(),power.getPresence());const float out=power.processGridDrive(d.drivePos,d.driveNeg);
   const auto& net=pre.getCoupledNetwork();nonfinite+=!std::isfinite(out);stageFail+=!net.converged();portFail+=!pre.couplingConverged();
   maxPort=std::max(maxPort,pre.getPortIterations());maxStage=std::max(maxStage,net.getIterations());maxA=std::max(maxA,pre.getPortCurrentResidual());maxV=std::max(maxV,pre.getPortVoltageResidual());peak=std::max(peak,std::abs(double(out)));maxGrid=std::max(maxGrid,net.getInputCurrent());
  }
  std::cout<<volume<<","<<amplitude<<","<<nonfinite<<","<<stageFail<<","<<portFail<<","<<maxPort<<","<<maxStage<<","<<maxA<<","<<maxV<<","<<peak<<","<<maxGrid<<std::endl;
  if(nonfinite||stageFail||portFail||peak>100)++bad;
 }
 std::cout<<"failures="<<bad<<" runtime_ms="<<std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count()<<std::endl;
 return bad?1:0;
}
