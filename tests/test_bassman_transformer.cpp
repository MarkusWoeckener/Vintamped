#include "dsp/circuits/poweramps/BassmanOutputStage.h"
#include <cstdio>
struct Resistor {struct Port{double current,conductance;};Port solveTrial(double u){return {u/2,.5};}};
int main(){using OT=dsp::circuits::poweramps::BassmanOutputStage;int fail=0;
 for(double rate:{96000.,192000.,384000.}){
  OT ot;ot.prepare(rate);Resistor load;double maxKCL=0,maxEnergy=0,maxCopperIdentity=0,peak=0,mean=0;
  for(int i=0;i<2400;++i){double drive=2*std::sin(6.283185307179586*440*i/rate),lo=-30,hi=30;
   for(int k=0;k<60;++k){double u=.5*(lo+hi);ot.solveAtSecondary(-48+drive,-48-drive,432,430,load,0,u);double f=ot.signedSecondaryResidual();if(std::abs(f)<1e-11)break;if(f>0)hi=u;else lo=u;}
   const auto r=ot.getResult();double I=ot.getWindingCurrent(),E=ot.getEMF();
   maxKCL=std::max(maxKCL,std::abs(ot.signedSecondaryResidual()));
   maxEnergy=std::max(maxEnergy,std::abs(ot.getTrialEnergyChange()-ot.getTrialReactiveWork()));
   double terminal=432*r.plateCurrent-r.plate[0]*r.ia[0]-r.plate[1]*r.ia[1]-r.secondary*I;
   double internal=ot.getCopperLoss()+ot.getCoreLoss()+ot.getLeakageVoltage()*I+E*ot.getMagnetizingCurrent();
   maxCopperIdentity=std::max(maxCopperIdentity,std::abs(terminal-internal+E*ot.signedSecondaryResidual()));
   peak=std::max(peak,std::abs(r.secondary));mean+=r.secondary;
   if(!ot.converged()||ot.getCopperLoss()<0)++fail;
   ot.commit();double stored=ot.getEnergy();ot.commit();if(ot.getEnergy()!=stored)++fail;
  }
  std::printf("rate=%g maxKCL_A=%.9g reactive_energy_error_J=%.9g copper_identity_error_W=%.9g peak_V=%.9g mean_V=%.9g\n",rate,maxKCL,maxEnergy,maxCopperIdentity,peak,mean/2400);
  if(maxKCL>1e-9||maxEnergy>1e-10||maxCopperIdentity>1e-8)++fail;
 }
 std::printf("FAILURES=%d\n",fail);return fail?1:0;
}
