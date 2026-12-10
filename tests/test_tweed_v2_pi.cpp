#include "dsp/circuits/preamps/TweedV2PI.h"
#include <array>
#include <complex>
#include <chrono>
#include <iostream>
#include <numbers>
#include <string>
using Product=dsp::circuits::preamps::TweedV2PI;
constexpr int N=19;constexpr double pi=std::numbers::pi;
template<class T>using V=std::array<T,N>;
template<class T>using M=std::array<V<T>,N>;
using Vec=V<double>;using Mat=M<double>;
int failures=0;
void check(bool good,const std::string& label){std::cout<<(good?"PASS ":"FAIL ")<<label<<"\n";failures+=!good;}
template<class T> V<T> dense(M<T> a,V<T> b){
 for(int k=0;k<N;++k){int p=k;for(int i=k+1;i<N;++i)if(std::abs(a[i][k])>std::abs(a[p][k]))p=i;
  std::swap(a[k],a[p]);std::swap(b[k],b[p]);for(int i=k+1;i<N;++i){T q=a[i][k]/a[k][k];for(int j=k+1;j<N;++j)a[i][j]-=q*a[k][j];b[i]-=q*b[k];}}
 V<T> x{};for(int i=N-1;i>=0;--i){T q=b[i];for(int j=i+1;j<N;++j)q-=a[i][j]*x[j];x[i]=q/a[i][i];}return x;
}
// Full physical-node KCL, finite-difference Newton Jacobian, no passive Schur
// reduction and no analytic grid elimination. Only the GE device constitutive
// law is shared. Endpoint constraints combine full KCL rows exactly.
struct Reference{
 dsp::wdf::Triode2DLUT tube{dsp::wdf::makeDataSheet12AX7Params()};
 double fs=192000,t=.5,b=.5,m=.5,p=.5,rs=0;
 Vec x{1.17,181.8,182.4,42,42,44,255,245,182.4,0,0,0,0,42,12,6,-48,-48,0};
 std::array<double,8> cv{},ci{};
 static constexpr std::array<int,8> ca{2,8,8,3,4,15,6,7},cb{9,11,12,10,14,-1,16,17};
 static constexpr std::array<double,8> caps{250e-12,20e-9,20e-9,20e-9,100e-9,100e-9,100e-9,100e-9};
 static double ig(double v){return v>0?v*v/1000.:0;}
 template<class T> void constraints(M<T>& a,V<T>& rhs)const{
  auto join=[&](int from,int to){for(int j=0;j<N;++j)a[to][j]+=a[from][j];rhs[to]+=rhs[from];a[from]={};a[from][from]=1;a[from][to]=-1;rhs[from]=0;};
  auto ground=[&](int i){a[i]={};a[i][i]=1;rhs[i]=0;};
  if(t==0)join(10,11);if(t==1)join(9,10);
  if(b==0&&m==1)join(11,12);if(m==0)ground(12);
  if(p==0)ground(15);if(p==1)join(15,14);
  if(rs==0){a[18]={};a[18][18]=1;} // imposed source RHS supplied by caller
 }
 Vec residual(const Vec& y,double in,double sec,bool dc=false,bool constrained=true)const{
  Vec r{};
  auto current=[&](int a,int bb,double i){r[a]+=i;if(bb>=0)r[bb]-=i;};
  auto resistor=[&](int a,int bb,double resistance,double external=0){if(resistance>0)current(a,bb,(y[a]-(bb<0?external:y[bb]))/resistance);};
  resistor(0,-1,820);resistor(1,-1,100000,325);resistor(2,-1,100000);
  resistor(2,8,56000);resistor(9,10,250000*(1-t));resistor(10,11,250000*t);
  resistor(11,12,1e6*b*b*b+25000*(1-m));resistor(12,-1,25000*m);
  resistor(3,13,1e6);resistor(4,13,1e6);resistor(5,13,470);resistor(13,14,10000);
  resistor(14,-1,27000,sec);resistor(14,15,5000*(1-p));resistor(15,-1,5000*p);
  resistor(6,-1,82000,385);resistor(7,-1,100000,385);
  resistor(16,-1,220000,-48);resistor(17,-1,220000,-48);resistor(18,-1,rs,in);
  for(int q=0;q<8;++q){double v=y[ca[q]]-(cb[q]<0?0:y[cb[q]]);current(ca[q],cb[q],dc?0:2*fs*caps[q]*(v-cv[q])-ci[q]);}
  auto triode=[&](int g,int plate,int k,double externalPlate=0){double ia,gm,gp;double vg=y[g]-y[k],vp=(plate<0?externalPlate:y[plate])-y[k];tube.lookupIaAndDerivativesDouble(vg,vp,ia,gm,gp);current(g,k,ig(vg));if(plate>=0)current(plate,k,ia);else r[k]-=ia;};
  triode(18,1,0);triode(1,-1,2,325);triode(3,6,5);triode(4,7,5);
  r[16]+=ig(y[16]);r[17]+=ig(y[17]);
  if(constrained){
   auto join=[&](int from,int to){r[to]+=r[from];r[from]=y[from]-y[to];};
   if(t==0)join(10,11);if(t==1)join(9,10);if(b==0&&m==1)join(11,12);if(m==0)r[12]=y[12];
   if(p==0)r[15]=y[15];if(p==1)join(15,14);if(rs==0)r[18]=y[18]-in;
  }
  return r;
 }
 Mat jacobian(const Vec& y,double in,double sec,bool dc,bool constrained=true)const{
  Mat a{};constexpr double e=1e-5;
  for(int j=0;j<N;++j){auto hi=y,lo=y;hi[j]+=e;lo[j]-=e;auto rh=residual(hi,in,sec,dc,constrained),rl=residual(lo,in,sec,dc,constrained);for(int i=0;i<N;++i)a[i][j]=(rh[i]-rl[i])/(2*e);}return a;
 }
 bool solve(double in,double sec,bool dc=false){
  if(rs==0)x[18]=in;
  for(int n=0;n<120;++n){auto r=residual(x,in,sec,dc);double err=0;for(double v:r)err=std::max(err,std::abs(v));if(err<1e-12)return true;
   auto a=jacobian(x,in,sec,dc);for(auto&v:r)v=-v;auto d=dense(a,r);double scale=1;for(double v:d)if(std::abs(v)>20)scale=std::min(scale,20/std::abs(v));if(n<40){for(int i=0;i<N;++i)x[i]+=scale*d[i];continue;}
   Vec candidate{};
   for(int attempt=0;attempt<16;++attempt){for(int i=0;i<N;++i)candidate[i]=x[i]+scale*d[i];auto trial=residual(candidate,in,sec,dc);double e=0;for(double v:trial)e=std::max(e,std::abs(v));if(e<err||e<1e-12)break;scale*=.5;}
   x=candidate;}return false;
 }
 bool reset(){bool ok=solve(0,0,true);for(int i=0;i<8;++i)cv[i]=x[ca[i]]-(cb[i]<0?0:x[cb[i]]);ci={};return ok;}
 bool step(double in,double sec){bool ok=solve(in,sec);for(int i=0;i<8;++i){double v=x[ca[i]]-(cb[i]<0?0:x[cb[i]]);ci[i]=2*fs*caps[i]*(v-cv[i])-ci[i];cv[i]=v;}return ok;}
 std::complex<double> transfer(double hz,bool feedback){
  using C=std::complex<double>;M<C>a{};V<C>rhs{};auto j=jacobian(x,0,0,true,false);
  for(int i=0;i<N;++i)for(int k=0;k<N;++k)a[i][k]=j[i][k];
  C s(0,2*fs*std::tan(pi*hz/fs));
  for(int q=0;q<8;++q){int u=ca[q],v=cb[q];C g=s*caps[q];a[u][u]+=g;if(v>=0){a[v][v]+=g;a[u][v]-=g;a[v][u]-=g;}}
  if(feedback)rhs[14]=1./27000;else rhs[18]=rs>0?1/rs:1;
  constraints(a,rhs);auto z=dense(a,rhs);return z[17]-z[16];
 }
};
void controls(Product& p,double t,double b,double m,double presence){p.setTreble(float(t));p.setBass(float(b));p.setMiddle(float(m));p.setPresence(float(presence));p.reset();}
int main(){
 double dcError=0;bool dcGood=true;
 for(double t:{0.,.5,1.})for(double b:{0.,.5,1.})for(double m:{0.,.5,1.})for(double presence:{0.,.5,1.}){
  Product p;p.prepare(192000);controls(p,t,b,m,presence);Reference r;r.t=t;r.b=b;r.m=m;r.p=presence;dcGood&=r.reset()&&p.converged();
  for(int k=0;k<18;++k)dcError=std::max(dcError,std::abs(p.getNodes()[k]-r.x[k]));
  for(int k=0;k<8;++k)dcError=std::max(dcError,std::abs(p.getCapacitors()[k].voltage-r.cv[k]));
 }
 std::cout<<"81 control combinations DC/cap voltage max difference "<<dcError<<" V\n";
 check(dcGood&&dcError<1e-5,"all exact tone/presence endpoints and DC capacitor charge");
 double maxDiff=0,maxKCL=0,maxInput=0,maxGrid=0,maxCapChange=0;bool dynamic=true;int transientMaxUpdates=0;
 for(double resistance:{0.,270000.}){
  Product p;p.prepare(192000);Reference r;r.rs=resistance;dynamic&=r.reset();const double initial=p.getCapacitors()[6].voltage;
  for(int n=0;n<1800;++n){double in=(n<300?.002:n<1000?2.:12.)*std::sin(2*pi*997*n/r.fs),sec=2*std::sin(2*pi*137*n/r.fs);auto previous=r;
   bool refok=r.step(in,sec);dynamic&=refok;p.processSample(Product::InputPort{in,resistance},sec);dynamic&=p.converged();transientMaxUpdates=std::max(transientMaxUpdates,p.getIterations());
   if(!refok||!p.converged())std::cout<<"Transient solve failure Rs="<<resistance<<" n="<<n<<" in="<<in<<" ref="<<refok<<" product="<<p.converged()<<" residual="<<p.getResidualAmps()<<std::endl;
   Vec y{};for(int k=0;k<18;++k){y[k]=p.getNodes()[k];maxDiff=std::max(maxDiff,std::abs(y[k]-r.x[k]));}y[18]=p.getInputVoltage();maxDiff=std::max(maxDiff,std::abs(y[18]-r.x[18]));
   for(double v:previous.residual(y,in,sec))maxKCL=std::max(maxKCL,std::abs(v));
   maxInput=std::max(maxInput,p.getInputCurrent());maxGrid=std::max({maxGrid,y[16],y[17]});maxCapChange=std::max(maxCapChange,std::abs(p.getCapacitors()[6].voltage-initial));
  }
 }
 std::cout<<"Transient node difference "<<maxDiff<<" V; KCL "<<maxKCL<<" A; input Ig "<<maxInput<<" A; power-grid max "<<maxGrid<<" V; cap shift "<<maxCapChange<<" V\n";
 check(dynamic&&maxDiff<.002&&maxKCL<1e-8&&maxInput>1e-6&&maxGrid>0&&maxCapChange>.1,"full transient KCL, finite V1 port, positive-grid currents and stored output charge");
 double endpointDiff=0;bool endpointGood=true;
 for(double t:{0.,.5,1.})for(double b:{0.,.5,1.})for(double mid:{0.,.5,1.}){
  Product p;p.prepare(48000);controls(p,t,b,mid,.5);Reference r;r.fs=48000;r.t=t;r.b=b;r.m=mid;r.rs=270000;endpointGood&=r.reset();
  for(int n=0;n<100;++n){double input=4*std::sin(2*pi*997*n/r.fs),sec=std::sin(2*pi*137*n/r.fs);auto previous=r;bool rok=r.step(input,sec);endpointGood&=rok;p.processSample(Product::InputPort{input,270000},sec);endpointGood&=p.converged();
   for(int k=0;k<18;++k){double error=std::abs(p.getNodes()[k]-r.x[k]);if(error>.01&&error>endpointDiff)std::cout<<"Endpoint error t/b/m="<<t<<","<<b<<","<<mid<<" n="<<n<<" node="<<k<<" product="<<p.getNodes()[k]<<" reference="<<r.x[k]<<" converged="<<p.converged()<<" residual="<<p.getResidualAmps()<<std::endl;endpointDiff=std::max(endpointDiff,error);}
  }
 }
 std::cout<<"27 exact-tone endpoint transient max node difference "<<endpointDiff<<" V"<<std::endl;
 check(endpointGood&&endpointDiff<.002,"dynamic finite loading through exact tone-control endpoints");
 bool trialGood=true;double derivativeError=0;
 for(double input:{.1,2.,20.}){
  Product p;p.prepare(192000);const auto before=p.getCapacitors();auto d=p.solveTrial({input,270000},0);(void)d;const double g=p.getInputConductance();const double delta=.001;
  auto plus=p,minus=p;plus.solveTrial({input+delta,270000},0);minus.solveTrial({input-delta,270000},0);
  const double numerical=(plus.getInputCurrent()-minus.getInputCurrent())/(2*delta);derivativeError=std::max(derivativeError,std::abs(g-numerical));
  for(int i=0;i<8;++i)trialGood&=p.getCapacitors()[i].voltage==before[i].voltage&&p.getCapacitors()[i].current==before[i].current;
  auto direct=Product{};direct.prepare(192000);direct.processSample(Product::InputPort{input,270000},0);p.commit();
  for(int i=0;i<8;++i)trialGood&=p.getCapacitors()[i].voltage==direct.getCapacitors()[i].voltage&&p.getCapacitors()[i].current==direct.getCapacitors()[i].current;
 }
 std::cout<<"Input differential conductance finite-difference max error "<<derivativeError<<" S\n";
 check(trialGood&&derivativeError<1e-8,"trials preserve charge, one commit matches direct step, exact input port tangent");
 double acWorst=0;bool acGood=true;int cases=0;
 for(double presence:{0.,.5,1.})for(double hz:{100.,1000.,8000.})for(bool feedback:{false,true}){
  Product p;p.prepare(192000);controls(p,.5,.5,.5,presence);Reference r;r.p=presence;r.rs=270000;r.reset();auto expected=r.transfer(hz,feedback);
  constexpr int settle=115200,measure=19200;std::complex<double> sum{};
  for(int n=0;n<settle+measure;++n){double phase=2*pi*hz*n/r.fs,v=.0001*std::sin(phase);auto d=p.processSample(Product::InputPort{feedback?0:v,270000},feedback?v:0);
   if(n>=settle)sum+=double(d.drivePos-d.driveNeg)*std::complex<double>(std::sin(phase),std::cos(phase));}
  sum*=2./measure/.0001;double error=std::abs(sum-expected)/std::max(1e-6,std::abs(expected));acWorst=std::max(acWorst,error);acGood&=p.converged();++cases;
  if(error>.01)std::cout<<"AC mismatch p="<<presence<<" f="<<hz<<" feedback="<<feedback<<" actual "<<sum<<" expected "<<expected<<" rel "<<error<<"\n";
 }
 std::cout<<cases<<" loaded complex AC responses worst relative error "<<acWorst<<"\n";
 check(acGood&&acWorst<.01,"independent loaded V2/FMV/PI complex AC input and secondary responses");
 int bad=0,maxIterations=0;bool finite=true;
 for(double fs:{44100.,48000.,96000.,192000.})for(double presence:{0.,.5,1.}){
  Product p;p.prepare(fs);controls(p,.5,.5,.5,presence);
  for(int n=0;n<int(.1*fs);++n){auto d=p.processSample(Product::InputPort{12*std::sin(2*pi*997*n/fs),270000},10*std::sin(2*pi*137*n/fs));if(!p.converged()&&bad<12)std::cout<<"Stress failure fs="<<fs<<" presence="<<presence<<" n="<<n<<" residual="<<p.getResidualAmps()<<std::endl;bad+=!p.converged();maxIterations=std::max(maxIterations,p.getIterations());finite&=std::isfinite(d.drivePos)&&std::isfinite(d.driveNeg)&&std::isfinite(p.getPreampSupplyCurrent())&&std::isfinite(p.getPISupplyCurrent());}
 }
 std::cout<<"Multirate nonconverged "<<bad<<" max updates "<<maxIterations<<"\n";
 check(finite&&bad==0,"multirate strong-drive finite convergence including presence endpoints");
 Product perf;perf.prepare(192000);auto start=std::chrono::steady_clock::now();for(int n=0;n<192000;++n){auto d=perf.processSample(Product::InputPort{2*std::sin(n*.0326),270000},2*std::sin(n*.008));(void)d;}
 std::cout<<"192000-sample standalone stage runtime "<<std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count()<<" ms (not a whole-plugin ASIO claim)\n";
 std::cout<<"Failures "<<failures<<"\n";return failures?1:0;
}
