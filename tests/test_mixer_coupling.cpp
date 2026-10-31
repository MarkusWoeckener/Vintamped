#include "dsp/circuits/preamps/DualInputStage.h"
#include <complex>
#include <iostream>
using C=std::complex<double>;
// Independent frequency-domain KCL: solve all ten physical nodes together.
// Triode derivatives are numerical differences, not product Newton derivatives.
C reference(bool m,float volume,float normal,int input,double f,double fs) {
 using namespace dsp; circuits::preamps::DualInputStage dc(m);dc.setVolumes(volume,normal);dc.reset();
 wdf::Triode2DLUT tube(m?wdf::TriodeKorenParameters{}:wdf::make12AY7Params());
 double k=dc.cathode(),p=dc.plate(0),eps=.001;
 auto current=[&](double g,double a){float ia,gm,gp;tube.lookupIaAndDerivatives(float(g),float(a),ia,gm,gp);return double(ia);};
 double gm=(current(-k+eps,p-k)-current(-k-eps,p-k))/(2*eps);
 double gp=(current(-k,p-k+eps)-current(-k,p-k-eps))/(2*eps);
 C a[10][11]{};C s(0,2*fs*std::tan(3.141592653589793*f/fs));
 auto branch=[&](int u,int v,C y){a[u][u]+=y;if(v>=0){a[v][v]+=y;a[u][v]-=y;a[v][u]-=y;}};
 for(int i=0;i<2;++i){branch(i,-1,1e-5);branch(8+i,-1,1./34000);branch(i,3+i,s*20e-9);
  double w=(i?normal:volume);w*=w;branch(3+i,5+i,1/std::max(.001,1e6*(1-w)));branch(5+i,-1,1/std::max(.001,1e6*w));branch(5+i,7,1./270000);
  a[i][i]+=gp;a[i][8+i]+=gm;a[i][2]-=gp+gm;a[2][i]-=gp;a[2][8+i]-=gm;a[2][2]+=gp+gm;
 }
 branch(2,-1,1./820+s*250e-6);branch(3,5,s*100e-12);if(m){branch(5,7,s*500e-12);branch(6,-1,1.0/(93000.0+1.0/(s*100e-9)));}
 a[8][10]=(input==0||input==2)?1./34000:0;a[9][10]=(input==1||input==2)?1./34000:0;
 for(int k=0;k<10;++k){int p=k;for(int i=k+1;i<10;++i)if(abs(a[i][k])>abs(a[p][k]))p=i;
  for(int j=k;j<11;++j)std::swap(a[p][j],a[k][j]);C d=a[k][k];for(int j=k;j<11;++j)a[k][j]/=d;
  for(int i=0;i<10;++i)if(i!=k){C d=a[i][k];for(int j=k;j<11;++j)a[i][j]-=d*a[k][j];}}
 return a[7][10];
}
int main(){int bad=0;constexpr double fs=192000,pi=3.141592653589793;
 for(bool m:{false,true})for(int input=0;input<3;++input)for(float volume:{.25f,.8f})for(double f:{100.,1000.,5000.}){
  dsp::circuits::preamps::DualInputStage d(m);d.setVolumes(volume,.6f);d.setInput(input);d.prepare(fs);C out{},in{};
  for(int n=0;n<96000;++n){double phase=2*pi*f*n/fs;float x=.001f*std::sin(phase),y=d.processSample(x);if(n>=48000){C e=std::exp(C(0,-phase));out+=double(y)*e;in+=double(x)*e;}}
  C ref=reference(m,volume,.6f,input,f,fs),actual=out/in;double error=abs(actual-ref)/abs(ref);
  bool pass=std::isfinite(error)&&error<.02&&d.failures()==0;if(!pass)++bad;
  std::cout<<m<<' '<<input<<' '<<volume<<' '<<f<<" relative_error="<<error<<" pass="<<pass<<'\n';
 }
 // All jack routings, large signal, original pot end points.
 for(bool m:{false,true})for(int input=0;input<5;++input)for(float a:{0.f,.5f,1.f})for(float b:{0.f,.5f,1.f}){
  dsp::circuits::preamps::DualInputStage d(m);d.setVolumes(a,b);d.setInput(input);d.prepare(fs);double peak=0;
  for(int n=0;n<24000;++n){float y=d.processSample(.5f*std::sin(2*pi*997*n/fs));if(!std::isfinite(y))++bad;peak=std::max(peak,double(std::abs(y)));}
  bool pass=peak<200&&d.failures()==0;if(a==0&&b==0)pass&=peak<1e-5;if(!pass)++bad;
  std::cout<<"stress "<<m<<' '<<input<<' '<<a<<' '<<b<<" peak="<<peak<<" failures="<<d.failures()<<" pass="<<pass<<'\n';
 }
 return bad?1:0;
}
