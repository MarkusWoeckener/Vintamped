#include "dsp/circuits/preamps/DualInputStage.h"
#include <array>
#include <complex>
#include <cmath>
#include <iostream>
#include <algorithm>
using Stage=dsp::circuits::preamps::DualInputStage;
constexpr double pi=3.14159265358979323846;
// Independent three-node nodal reference for the actual two68k jack network.
// Its cathode voltage is supplied by the existing validated V1 solve; input
// charge histories and nonlinear grid currents are recomputed independently.
struct InputReference {
 double r,c,g;int mode;std::array<double,3>v{};double h[2]{};
 InputReference(double rs,double cap,double fs,int m):r(rs),c(cap),g(2*fs*cap),mode(m){}
 bool active(int i)const{return mode==2||(i==0?(mode==0||mode==3):(mode==1||mode==4));}
 void solve(double source,double cathode){
  for(int it=0;it<40;++it){double a[3][4]{};
   auto branch=[&](int u,int w,double q){a[u][u]+=q;a[u][3]+=q*v[u];if(w>=0){a[w][w]+=q;a[u][w]-=q;a[w][u]-=q;a[u][3]-=q*v[w];a[w][3]+=q*(v[w]-v[u]);}};
   if(mode<3)branch(2,-1,mode==2?2e-6:1e-6);
   for(int i=0;i<2;++i){
    if(active(i)){branch(i,2,mode>=3?1./68000:1./34000);if(mode>=3)branch(i,-1,1./68000);}
    else branch(i,-1,1./34000);
    branch(i,-1,g);a[i][3]+=h[i];
    const double u=std::max(0.,v[i]-cathode);a[i][3]+=u*u/1000.;a[i][i]+=2*u/1000.;
   }
   if(r>0){branch(2,-1,1/r);a[2][3]-=source/r;}else{for(int k=0;k<4;++k)a[2][k]=0;a[2][2]=1;a[2][3]=v[2]-source;}
   double residual=std::max({std::abs(a[0][3]),std::abs(a[1][3]),std::abs(a[2][3])});if(residual<1e-13)break;
   for(int k=0;k<3;++k){int p=k;for(int i=k+1;i<3;++i)if(std::abs(a[i][k])>std::abs(a[p][k]))p=i;for(int j=k;j<4;++j)std::swap(a[p][j],a[k][j]);for(int i=k+1;i<3;++i){double z=a[i][k]/a[k][k];for(int j=k;j<4;++j)a[i][j]-=z*a[k][j];}}
   double d[3]{};for(int i=2;i>=0;--i){double y=a[i][3];for(int j=i+1;j<3;++j)y-=a[i][j]*d[j];d[i]=y/a[i][i];}
   for(int i=0;i<3;++i)v[i]-=d[i];
  }
 }
 void commit(){for(int i=0;i<2;++i)h[i]=-2*g*v[i]-h[i];}
};
int main(){int bad=0,nonconverged=0;double maxV=0,maxSourceKcl=0,maxGridI=0,maxTrial=0,maxAC=0,maxZero=0;
 for(double rs:{0.,6500.,100000.})for(int mode:{0,1,2,3,4}){
  Stage s;s.prepare(192000);s.enablePhysicalInput(rs);s.setInput(mode);s.setVolumes(.6f,.3f);s.reset();InputReference ref(rs,160e-12,192000,mode);
  for(int n=0;n<10000;++n){float in=float((n<1000?.05:12.)*std::sin(2*pi*937*n/192000)+.1*std::sin(n*.02));
   s.solveTrial(in);ref.solve(in,s.cathode());
   maxV=std::max({maxV,std::abs(s.inputGridVoltage(0)-ref.v[0]),std::abs(s.inputGridVoltage(1)-ref.v[1]),std::abs(s.inputJackVoltage()-ref.v[2])});
   if(rs>0)maxSourceKcl=std::max(maxSourceKcl,std::abs((in-s.inputJackVoltage())/rs-s.inputSourceCurrent()));
   maxGridI=std::max({maxGridI,s.inputGridCurrent(0),s.inputGridCurrent(1)});if(!s.converged())++nonconverged;
   if(n%500==0){auto once=s,again=s;once.commit();again.solveTrial(in+.2f);again.solveTrial(in);again.commit();maxTrial=std::max(maxTrial,std::abs(double(once.processSample(.05f))-again.processSample(.05f)));}
   s.commit();ref.commit();
  }
 }
 // Independent small-signal analytic transfer, with bilinear frequency mapping.
 for(double rs:{0.,6500.,100000.})for(int mode:{0,1,2,3,4})for(double hz:{200.,3500.,15000.}){
  Stage s;s.prepare(192000);s.enablePhysicalInput(rs);s.setInput(mode);s.reset();std::complex<double> sum{},sin{};
  const int count=19200;for(int n=0;n<count*2;++n){float in=float(.02*std::cos(2*pi*hz*n/192000));s.processSample(in);if(n>=count){auto e=std::polar(1.,-2*pi*hz*n/192000);sum+=s.inputGridVoltage(mode==1||mode==4?1:0)*e;sin+=double(in)*e;}}
  double gain,R;
  if(mode>=3){gain=68000/(rs+136000);R=68000*(68000+rs)/(136000+rs);}
  else{double leak=mode==2?500000:1e6;gain=leak/(leak+rs);double parallel=rs*leak/(rs+leak);R=34000+(mode==2?2:1)*parallel;}
  const auto expected=gain/std::complex<double>(1.,2*192000*std::tan(pi*hz/192000)*R*160e-12);
  maxAC=std::max(maxAC,std::abs(sum/sin-expected)/std::abs(expected));
 }
 // Both original volume endpoints, all original input routings.
 for(float bright:{0.f,1.f})for(float normal:{0.f,1.f})for(int mode:{0,1,2,3,4}){
  Stage s;s.prepare(192000);s.enablePhysicalInput(6500);s.setInput(mode);s.setVolumes(bright,normal);s.reset();
  for(int n=0;n<3000;++n){float out=s.processSample(float(.8*std::sin(n*.03)));if(!std::isfinite(out)||!s.converged())++bad;if(bright==0&&normal==0)maxZero=std::max(maxZero,std::abs(double(out)));}
 }
 if(maxV>2e-5||maxSourceKcl>1e-10||maxTrial>2e-5||maxAC>1e-5||maxZero>1e-6||nonconverged)++bad;
 std::cout<<"input_modes=5 Rs=0,6500,100000 reference_samples=150000 max_node_error_V="<<maxV<<" max_source_KCL_A="<<maxSourceKcl<<" max_grid_current_A="<<maxGridI<<" nonconverged="<<nonconverged<<" trial_repeat_error_V="<<maxTrial<<" AC_cases=45 max_complex_relative_error="<<maxAC<<" volume_zero_max_V="<<maxZero<<" failures="<<bad<<"\n";
 return bad?1:0;
}
