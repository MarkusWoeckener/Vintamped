#include "dsp/circuits/poweramps/TweedPowerSupply.h"
#include <array>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <iostream>
#include <numbers>
#include <string>
using Product=dsp::circuits::poweramps::TweedPowerSupply;
constexpr double pi=std::numbers::pi;int failures=0;
void check(bool ok,const std::string& label){std::cout<<(ok?"PASS ":"FAIL ")<<label<<"\n";failures+=!ok;}
constexpr int N=9;using Vec=std::array<double,N>;using Mat=std::array<Vec,N>;
Vec dense(Mat a,Vec b){for(int k=0;k<N;++k){int p=k;for(int i=k+1;i<N;++i)if(std::abs(a[i][k])>std::abs(a[p][k]))p=i;std::swap(a[k],a[p]);std::swap(b[k],b[p]);for(int i=k+1;i<N;++i){double z=a[i][k]/a[k][k];for(int j=k+1;j<N;++j)a[i][j]-=z*a[k][j];b[i]-=z*b[k];}}Vec x{};for(int i=N-1;i>=0;--i){double z=b[i];for(int j=i+1;j<N;++j)z-=a[i][j]*x[j];x[i]=z/a[i][i];}return x;}
// Independent full-node MNA: seven capacitor nodes, choke current, bias
// rectifier current. No product inverse matrix/Norton elimination is used.
struct Reference{
 double fs=48000,phase=0;bool power=true,play=true,biasOn=false;
 Vec x{432,432,430,385,325,-48*71./56.,-48,.014,0};
 std::array<double,7>v{432,432,430,385,325,-48*71./56.,-48},i{};
 double il=.014,vl=2;
 static constexpr std::array<double,7> c{50e-9,40e-6,20e-6,20e-6,8e-6,8e-6,8e-6};
 Vec residual(const Vec& y,Product::Loads load)const{
  double ac=power?325*std::sqrt(2.)*std::sin(phase+2*pi*60/fs):0;
  double bias=power?50*std::sqrt(2.)*std::sin(phase+2*pi*60/fs):0;
  auto diode=[](double a){return a>0?.004043457197815738*a*std::sqrt(a):0.;};
  std::array<double,7> ic{};for(int k=0;k<7;++k)ic[k]=2*fs*c[k]*(y[k]-v[k])-i[k];
  Vec r{ic[0]-diode(ac-y[0])-diode(-ac-y[0]),ic[1]+y[7]+load.plate,
   ic[2]-y[7]+(y[2]-y[3])/4700+load.screen,
   ic[3]+(y[3]-y[2])/4700+(y[3]-y[4])/10000+load.phaseInverter,
   ic[4]+(y[4]-y[3])/10000+load.preamp,
   ic[5]+(y[5]-y[6])/15000+y[8],
   ic[6]+(y[6]-y[5])/15000+y[6]/56000+load.bias,
   y[1]-y[2]-2*fs*4*(y[7]-il)+vl,
   biasOn?y[5]-bias:y[8]};
  if(play){r[1]+=r[0];r[0]=y[0]-y[1];}return r;
 }
 bool step(Product::Loads load){
  bool ok=false;
  for(int active=0;active<3;++active){
   for(int iter=0;iter<50;++iter){auto r=residual(x,load);double error=0;for(double e:r)error=std::max(error,std::abs(e));if(error<1e-9){ok=true;break;}
    Mat j{};for(int k=0;k<N;++k){auto hi=x,lo=x;double h=k<7?1e-5:1e-8;hi[k]+=h;lo[k]-=h;auto a=residual(hi,load),b=residual(lo,load);for(int n=0;n<N;++n)j[n][k]=(a[n]-b[n])/(2*h);}
    for(auto& z:r)z=-z;auto d=dense(j,r);double scale=1;for(int k=0;k<7;++k)if(std::abs(d[k])>100)scale=std::min(scale,100/std::abs(d[k]));for(int k=0;k<N;++k)x[k]+=scale*d[k];
   }
   double bias=power?50*std::sqrt(2.)*std::sin(phase+2*pi*60/fs):0;
   if(biasOn&&x[8]<-1e-10){biasOn=false;ok=false;continue;}
   if(!biasOn&&x[5]>bias+1e-9){biasOn=true;ok=false;continue;}break;
  }
  for(int k=0;k<7;++k){i[k]=2*fs*c[k]*(x[k]-v[k])-i[k];v[k]=x[k];}
  il=x[7];vl=x[1]-x[2];phase+=2*pi*60/fs;return ok;
 }
 void setPlay(bool on){if(on&&!play){double sum=c[0]+c[1],voltage=(c[0]*v[0]+c[1]*v[1])/sum,current=i[0]+i[1];for(int k=0;k<2;++k){v[k]=voltage;i[k]=current*c[k]/sum;}vl=v[1]-v[2];}play=on;}
};
// Independent single-reservoir test circuit from Mullard p1 operating table.
// This is not a different Bassman topology: it checks the tube law independently.
double dataSheetOperatingPoint(double rms,double load,double resistance){
 constexpr double fs=48000,cap=60e-6,g=2*fs*cap;double v=rms*1.1,ic=0,sum=0;int count=0;
 for(int n=0;n<96000;++n){double ac=rms*std::sqrt(2.)*std::sin(2*pi*50*(n+1)/fs),h=g*v+ic;
  double next=v;
  for(int k=0;k<20;++k){auto a=Product::gz34Anode(ac-next,resistance),b=Product::gz34Anode(-ac-next,resistance);double f=g*next-h+load-a.current-b.current;if(std::abs(f)<1e-10)break;next-=f/(g+a.conductance+b.conductance);}
  ic=g*(next-v)-ic;v=next;if(n>=48000){sum+=v;++count;}
 }
 return sum/count;
}
int main(){
 bool curve=true;double worst=0;
 for(auto point:{std::array<double,2>{3,.025892857142857145},{7,.07767857142857143},{10,.12589285714285714},{16,.24910714285714286},{24,.4758928571428571},{32,.7375}}){double actual=Product::gz34Anode(point[0]).current,error=std::abs(actual-point[1]);worst=std::max(worst,error);curve&=error<=std::max(.0055,.05*point[1]);}
 std::cout<<"Mullard six held-out points maximum absolute error "<<worst<<" A\n";
 check(curve,"GZ34 held-out manufacturer curve within5% or5.5mA pixel uncertainty");
 bool law=true;double sourceResidual=0;
 for(double r:{0.,75.,150.})for(double voltage:{0.,1.,10.,30.,100.,450.}){auto q=Product::gz34Anode(voltage,r);double tubeDrop=voltage-r*q.current;double implied=tubeDrop>0?.004043457197815738*tubeDrop*std::sqrt(tubeDrop):0;sourceResidual=std::max(sourceResidual,std::abs(implied-q.current));law&=std::isfinite(q.current)&&q.current>=0&&q.conductance>=0;}
 check(law&&sourceResidual<1e-8,"explicit source resistance satisfies diode voltage/current relation");
 bool operating=true;double maxRegulation=0;
 for(auto p:{std::array<double,4>{300,.250,75,330},{350,.250,100,380},{400,.250,125,430},{450,.250,150,480},{500,.200,175,560},{550,.160,200,640}}){double mean=dataSheetOperatingPoint(p[0],p[1],p[2]),error=std::abs(mean/p[3]-1);operating&=error<.05;maxRegulation=std::max(maxRegulation,error);std::cout<<"Mullard "<<p[0]<<"VAC mean="<<mean<<"V expected="<<p[3]<<"V\n";}
 check(operating,"six independent Mullard capacitor-input operating points within5%");
 Product p;p.prepare(48000);p.reset({432,430,385,325,-48,432},.014);Reference ref;
 double maxNode=0,maxCurrentKCL=0,maxConstraint=0;bool agreement=true;
 for(int n=0;n<4000;++n){
  if(n==1200){p.setSwitches(true,false,1);ref.setPlay(false);}if(n==2400){p.setSwitches(true,true,1);ref.setPlay(true);}if(n==3200){p.setSwitches(false,true,1);ref.power=false;}
  Product::Loads load{.045+.012*std::sin(2*pi*137*n/48000),.005,.003,.006,-.00001};
  auto previous=ref;
  // Check physical equations against the product's actual previous state,
  // separately from the independently integrated reference trajectory.
  for(int k=0;k<7;++k){previous.v[k]=p.getCapacitors()[k].voltage;previous.i[k]=p.getCapacitors()[k].current;}
  previous.il=p.getChokeCurrent();previous.vl=previous.v[1]-previous.v[2];
  agreement&=ref.step(load);p.processSample(load);previous.biasOn=p.getBiasRectifierCurrent()>0;agreement&=p.converged();
  Vec y{};for(int k=0;k<7;++k){y[k]=p.getCapacitors()[k].voltage;maxNode=std::max(maxNode,std::abs(y[k]-ref.x[k]));}y[7]=p.getChokeCurrent();y[8]=p.getBiasRectifierCurrent();auto rr=previous.residual(y,load);
  for(int k=0;k<N;++k){if(k==7||(k==0&&ref.play)||(k==8&&previous.biasOn))maxConstraint=std::max(maxConstraint,std::abs(rr[k]));else maxCurrentKCL=std::max(maxCurrentKCL,std::abs(rr[k]));}
 }
 std::cout<<"Full MNA max voltage difference "<<maxNode<<" V; KCL "<<maxCurrentKCL<<" A; voltage constraints "<<maxConstraint<<" V\n";
 check(agreement&&maxNode<1e-4&&maxCurrentKCL<1e-8&&maxConstraint<1e-7,"independent full MNA with both rectifiers, choke, bias, standby and power transitions");
 Product base;base.prepare(48000);base.reset({432,430,385,325,-48,432},.014);auto direct=base;auto before=base.getCapacitors();auto a=base.solveTrial({.045,.005,.003,.006,0});auto b=base.solveTrial({.045,.005,.003,.006,0});bool trial=a.plate==b.plate&&a.bias==b.bias;
 for(int i=0;i<7;++i)trial&=base.getCapacitors()[i].voltage==before[i].voltage&&base.getCapacitors()[i].current==before[i].current;
 base.commit();auto d=direct.processSample({.045,.005,.003,.006,0});trial&=d.plate==base.getRails().plate&&d.bias==base.getRails().bias;
 check(trial,"trial leaves all capacitor histories/phase unchanged; one commit matches direct sample");
 Product idle;idle.prepare(48000);
 auto passive=[](Product::Rails r){return Product::Loads{std::max(0.,r.plate)/10000,std::max(0.,r.screen)/86000,std::max(0.,r.phaseInverter)/128333,std::max(0.,r.preamp)/54166,0};};
 for(int n=0;n<96000;++n)idle.processSample(passive(idle.getRails()));auto initial=idle.getRails();
 auto standby=idle,normal=idle;standby.setSwitches(true,false,1);
 bool biasSame=true;for(int n=0;n<9600;++n){auto sr=standby.processSample(passive(standby.getRails())),nr=normal.processSample(passive(normal.getRails()));biasSame&=sr.bias==nr.bias;}
 auto after=standby.getRails();std::cout<<"Standby plate "<<initial.plate<<" -> "<<after.plate<<" V; raw rectifier "<<after.rectifier<<" V; bias "<<after.bias<<" V\n";
 check(biasSame&&after.plate<initial.plate*.7&&after.rectifier>400&&standby.getRectifierHeaterRms()==5&&standby.getAmplifierHeaterRms()==6.3,"standby opens cathode/reservoir boundary while heaters and bias remain powered");
 auto g0=idle,g1=idle;g0.setSwitches(false,true,0);g1.setSwitches(false,true,1);double rms=0;bool sameRails=true;
 for(int n=0;n<48000;++n){auto r0=g0.processSample(passive(g0.getRails())),r1=g1.processSample(passive(g1.getRails()));sameRails&=r0.plate==r1.plate&&r0.bias==r1.bias;if(n>=24000)rms+=g0.getGroundCapCurrent()*g0.getGroundCapCurrent();}
 rms=std::sqrt(rms/24000);std::cout<<"Power-off upper-conductor ground-cap RMS current "<<rms<<" A\n";
 check(sameRails&&g0.getRectifierHeaterRms()==0&&g0.getAmplifierHeaterRms()==0&&std::abs(g0.getRails().bias)<std::abs(initial.bias)*.6&&std::abs(rms-2*pi*60*50e-9*117)<1e-5,"Power removes transformer/heaters but Ground capacitor remains on pre-switch mains without fabricated audio feedthrough");
 auto settings=idle.getParameters();settings.mainsHz=50;idle.setParameters(settings);idle.prepare(192000);int bad=0;auto start=std::chrono::steady_clock::now();
 for(int n=0;n<192000;++n){auto r=idle.processSample(passive(idle.getRails()));bad+=!idle.converged()||!std::isfinite(r.plate)||!std::isfinite(r.bias);}
 std::cout<<"192000 supply samples runtime "<<std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count()<<" ms; failures "<<bad<<"\n";
 check(bad==0,"50Hz/192kHz finite startup and passive-load evolution");
 std::cout<<"Failures "<<failures<<"\n";return failures?1:0;
}
