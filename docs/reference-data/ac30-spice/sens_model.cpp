// Drive the full AC30 output section (supply, PI, EL84, OT) with a 110 Hz sine through
// R9 into the mixer and write (output, EL84 cathode) as raw doubles. Used by sensitivity.py.
// Usage: sens_model <drive V> <out.bin> <sample rate> <Re ohm> <Le H> [freeze rails]
// Re/Le: voice-coil load as RigManager passes it (Blue Alnico cab: 6.2 R, 0.40 mH);
// the speaker back-EMF of the full rig is not part of this standalone run.
#define private public
#include "dsp/circuits/poweramps/PowerampEL84.h"
#undef private
#include <cstdio>
#include <cmath>
#include <memory>
#include <vector>
#include <cstdlib>
using namespace dsp::circuits::poweramps;
int main(int argc,char**argv){
  const double fs=atof(argv[3]); const double amp=atof(argv[1]); const double f=110;
  auto p=std::make_unique<PowerampEL84>();
  if(argc>6){auto prm=p->supply_.getParameters(); prm.reservoirF=2.0; prm.screenNodeF=2.0; prm.c8=2.0; prm.c4=2.0; prm.cTb=2.0; p->supply_.setParameters(prm);}
  p->setToneUnitSource(false); p->setSpeakerLoad(atof(argv[4]),atof(argv[5])); p->prepare(fs);
  for(int i=0;i<fs*2;i++) (void)p->processSample(0.0f);
  FILE*o=fopen(argv[2],"wb");
  for(int i=0;i<fs*1.0;i++){double t=i/fs;double x=amp*std::sin(2*M_PI*f*t);
    double v=p->processSample((float)x); double vk=p->getCathodeVoltage(); fwrite(&v,8,1,o); fwrite(&vk,8,1,o);}
  fclose(o);}
