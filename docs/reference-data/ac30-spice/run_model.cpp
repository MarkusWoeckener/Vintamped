#define private public
#include "dsp/circuits/poweramps/PowerampEL84.h"
#undef private
#include <cstdio>
#include <cmath>
#include <cstdlib>
#include <memory>
using namespace dsp::circuits::poweramps;
int main(int argc,char**argv){
  const double fs=192000; const double amp=atof(argv[1]); const double f=110;
  if(amp<0){ // dump table
    dsp::wdf::Triode2DLUT lut(dsp::wdf::makeDataSheet12AX7Params());
    FILE*o=fopen("data_sheet_12ax7.tbl","w");
    int nx=256,ny=256; fprintf(o,"*ge\n%d\n%d\n",nx,ny);
    for(int i=0;i<nx;i++)fprintf(o,"%.10g ",-30.0+36.0*i/255);fprintf(o,"\n");
    for(int j=0;j<ny;j++)fprintf(o,"%.10g ",500.0*j/255);fprintf(o,"\n");
    for(int j=0;j<ny;j++){for(int i=0;i<nx;i++){double ia,gm,gp;lut.lookupIaAndDerivativesDouble(-30.0+36.0*i/255,500.0*j/255,ia,gm,gp);fprintf(o,"%.10g ",ia);}fprintf(o,"\n");}
    fclose(o);return 0;}
  auto p=std::make_unique<PowerampEL84>();
  auto prm=p->supply_.getParameters(); prm.reservoirF=2.0; prm.screenNodeF=2.0; prm.c8=2.0; prm.c4=2.0; prm.cTb=2.0; p->supply_.setParameters(prm);
  p->setToneUnitSource(false); p->setSpeakerLoad(8.0,0.0); p->prepare(fs);
  // settle supply with no signal
  for(int i=0;i<fs*2;i++) (void)p->processSample(0.0f);
  auto r=p->getRails();
  fprintf(stderr,"rails raw %.4f screen %.4f pi %.4f vk %.4f\n",r.raw,r.screen,r.phaseInverter,p->getCathodeVoltage());
  FILE*o=fopen(argv[2],"w");
  fprintf(o,"# raw %.6f screen %.6f pi %.6f\n",r.raw,r.screen,r.phaseInverter);
  for(int i=0;i<fs*1.0;i++){double t=i/fs;double x=amp*std::sin(2*M_PI*f*t);double vs=p->processSample((float)x);
    const auto&pi=p->getPhaseInverter().last();
    fprintf(o,"%.8f %.6f %.6f %.6f %.6f %.6f %.6f\n",t,vs,p->getCathodeVoltage(),p->getPlateCurrent(),pi.u1,pi.u2,pi.cathode);}
  fclose(o);}
