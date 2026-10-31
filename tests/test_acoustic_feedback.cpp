#include "dsp/circuits/RigManager.h"
#include <memory>
#include <cmath>
#include <iostream>
int main(){int failed=0;constexpr double pi=3.141592653589793;
 for(int r=0;r<5;++r){auto p=std::make_unique<dsp::circuits::RigManager>();p->prepare(48000,128);p->setRigPreset(static_cast<dsp::circuits::RigPreset>(r));p->setPedalBypass(true);p->setReverbMixInstant(0);
 double re[3]{},im[3]{};const double f[3]={97,2903,3097};
 for(int n=0;n<144000;n+=128){float x[128];int count=std::min(128,144000-n);for(int i=0;i<count;++i)x[i]=.02f*std::sin(2*pi*97*(n+i)/48000);p->processBlock(x,count);
 for(int i=0;i<count;++i)if(n+i>=96000){int k=n+i-96000;double w=.5-.5*std::cos(2*pi*k/48000);for(int j=0;j<3;++j){re[j]+=x[i]*w*std::cos(2*pi*f[j]*k/48000);im[j]+=x[i]*w*std::sin(2*pi*f[j]*k/48000);}}}
 double signal=std::hypot(re[0],im[0]);double side=std::max(std::hypot(re[1],im[1]),std::hypot(re[2],im[2]));double dbc=20*std::log10(side/signal);
 bool ok=std::isfinite(dbc)&&dbc<-70;std::cout<<"rig="<<r<<" fs/16-sidebands_dBc="<<dbc<<" pass="<<ok<<'\n';if(!ok)++failed;}
 return failed?1:0;}
