// Generated coefficients represent manufacturer curves; see adjacent reference README.
namespace dsp::wdf {
namespace tungsol5881_detail {
struct V {
 double v=0,g=0,p=0,s=0;
 constexpr V()=default;
 constexpr V(double value):v(value){}
 constexpr V(double value,double dg,double dp,double ds):v(value),g(dg),p(dp),s(ds){}
};
inline V operator+(V a,V b){return {a.v+b.v,a.g+b.g,a.p+b.p,a.s+b.s};}
inline V operator-(V a,V b){return {a.v-b.v,a.g-b.g,a.p-b.p,a.s-b.s};}
inline V operator*(V a,V b){return {a.v*b.v,a.g*b.v+a.v*b.g,a.p*b.v+a.v*b.p,a.s*b.v+a.v*b.s};}
inline V operator/(V a,V b){double inv=1.0/b.v;return {a.v*inv,(a.g-a.v*inv*b.g)*inv,(a.p-a.v*inv*b.p)*inv,(a.s-a.v*inv*b.s)*inv};}
inline V power(V a,double n){if(a.v<=0)return {};double f=std::pow(a.v,n),d=n*f/a.v;return {f,d*a.g,d*a.p,d*a.s};}
inline V exponential(V a){double f=std::exp(a.v);return {f,f*a.g,f*a.p,f*a.s};}
inline V positive(V a){return a.v>0?a:V{};}
struct Knot {double x,a,b,c,d;};
struct Curve {const Knot* data;std::size_t size;};
inline V curve(Curve f,V x){
 std::size_t lo=0,hi=f.size-1;
 while(lo+1<hi){auto m=(lo+hi)/2;if(x.v<f.data[m].x)hi=m;else lo=m;}
 if(x.v>=f.data[f.size-1].x)lo=f.size-1;
 const auto& k=f.data[lo];V dx=x-k.x;
 return positive(((k.a*dx+k.b)*dx+k.c)*dx+k.d);
}
inline V interiorSlope(double h0,double h1,V d0,V d1){
 if(d0.v*d1.v<=0)return {};
 double w0=2*h1+h0,w1=h1+2*h0;return (w0+w1)/(w0/d0+w1/d1);
}
inline V endSlope(double h0,double h1,V d0,V d1){
 V m=((2*h0+h1)*d0-h0*d1)/(h0+h1);
 if(m.v*d0.v<=0)return {};
 if(d0.v*d1.v<0 && std::abs(m.v)>3*std::abs(d0.v))return 3*d0;
 return m;
}
template<std::size_t N> inline V interpolate(const std::array<double,N>& x,const std::array<V,N>& y,V t){
 std::size_t k=0;while(k+2<N && t.v>=x[k+1])++k;
 auto delta=[&](std::size_t i){return (y[i+1]-y[i])/(x[i+1]-x[i]);};
 auto slope=[&](std::size_t i){
  if(i==0)return endSlope(x[1]-x[0],x[2]-x[1],delta(0),delta(1));
  if(i==N-1)return endSlope(x[N-1]-x[N-2],x[N-2]-x[N-3],delta(N-2),delta(N-3));
  return interiorSlope(x[i]-x[i-1],x[i+1]-x[i],delta(i-1),delta(i));
 };
 if(t.v<x[0])return y[0]+slope(0)*(t-x[0]);
 if(t.v>x[N-1])return y[N-1]+slope(N-1)*(t-x[N-1]);
 double h=x[k+1]-x[k];V u=(t-x[k])/h,u2=u*u,u3=u2*u;
 return (2*u3-3*u2+1)*y[k]+(u3-2*u2+u)*h*slope(k)+(-2*u3+3*u2)*y[k+1]+(u3-u2)*h*slope(k+1);
}
// COEFFICIENTS
inline V tail(V g){return power((g-cutoff)/(-25-cutoff),tailExponent);}
inline V family(V g,V p){
 if(g.v<-25)return curve(plateCurves[0],p)*tail(g);
 std::array<V,7> values{};for(std::size_t i=0;i<7;++i)values[i]=curve(plateCurves[i],p);
 return positive(interpolate(gridAxis,values,g));
}
inline V curveDerivative(Curve f,V x){
 std::size_t lo=0,hi=f.size-1;
 while(lo+1<hi){auto m=(lo+hi)/2;if(x.v<f.data[m].x)hi=m;else lo=m;}
 if(x.v>=f.data[f.size-1].x)lo=f.size-1;
 const auto& k=f.data[lo];V dx=x-k.x;
 return (3*k.a*dx+2*k.b)*dx+k.c;
}
inline V zeroGrid(V s,V p){
 if(s.v>300){
  V ratio=s/300;
  V out=curve(screenCurves[4],p/ratio)*power(ratio,1.5);
  if(s.v<400){
   V y0=curve(screenCurves[2],p),y1=curve(screenCurves[3],p),y2=curve(screenCurves[4],p);
   V wanted=endSlope(50,100,(y2-y1)/50,(y1-y0)/100);
   V homogeneous=(1.5*y2-p*curveDerivative(screenCurves[4],p))/300;
   V fade=1-(s-300)/100;
   out=out+(s-300)*(wanted-homogeneous)*fade*fade*fade;
  }
  return positive(out);
 }
 if(s.v<50){
  V ratio=s/50;
  V y0=curve(screenCurves[0],p),y1=curve(screenCurves[1],p),y2=curve(screenCurves[2],p);
  V wanted=endSlope(50,50,(y1-y0)/50,(y2-y1)/50);
  V homogeneous=(1.5*y0-p*curveDerivative(screenCurves[0],p))/50;
  return positive(curve(screenCurves[0],p/ratio)*power(ratio,1.5)+(s-50)*(wanted-homogeneous)*ratio*ratio*ratio);
 }
 std::array<V,5> values{};for(std::size_t i=0;i<5;++i)values[i]=curve(screenCurves[i],p);
 V base=interpolate(screenAxis,values,s);
 std::size_t k=0;while(k+2<screenAxis.size() && s.v>=screenAxis[k+1])++k;
 const double s0=screenAxis[k],s1=screenAxis[k+1];V lo=values[k],hi=values[k+1];
 if(lo.v<=0 || hi.v<=lo.v)return positive(base);
 V u=(s-s0)/(s1-s0), eased=u*u*(3-2*u);
 V raw=lo*power((s0+(s1-s0)*eased)/s0,1.5),end=lo*std::pow(s1/s0,1.5);
 // Child-Langmuir emission scaling bounded by measured collection current.
 // The 1 mA smoothing width is below the frozen 2 mA source precision.
 auto cap=[&](V x){V d=x-hi;return .5*(x+hi-power(d*d+1,.5));};
 V a=cap(lo),b=cap(end);if(b.v-a.v<=1e-12)return positive(base);
 V collection=lo+(hi-lo)*(cap(raw)-a)/(b-a);
 // Preserve measured endpoints AND their original derivatives (C1 joins).
 V weight=16*u*u*(1-u)*(1-u);
 return positive(base+weight*(collection-base));
}
inline V plateBase(V g,V p,V s){
 if(p.v<=0 || s.v<=0)return {};
 V r=s/250,gn=g/r,pn=p/r;
 V z=curve(plateCurves[3],pn);
 if(z.v<=1e-18)return {};
 return family(gn,pn)*zeroGrid(s,p)/z;
}
inline V bump(V x){if(std::abs(x.v)>=1)return {};V q=1-x*x;return q*q*q;}
inline V plate(V g,V p,V s){
 V out=plateBase(g,p,s);
 if(p.v<=0 || s.v<=0)return {};
 for(const auto& a:anchors){V dg=g-a.g,dp=p-a.p,ds=s-a.s;
  out=out+(a.current+a.gm*dg+a.gp*dp)*bump(dg/2)*bump(dp/100)*bump(ds/25);
 }
 return positive(out);
}
inline V screenBase(V p){
 const auto& last=screenTrace.data[screenTrace.size-1];
 if(p.v>last.x)return last.d*exponential((last.c/last.d)*(p-last.x));
 return curve(screenTrace,p);
}
inline V screen(V g,V p,V s){
 if(s.v<=0)return {};
 if(p.v<0)p=0;
 V r=s/250,gn=g/r,pn=p/r,factor;
 if(gn.v<factorFirstGrid)factor=factorFirstCurrent*power((gn-cutoff)/(factorFirstGrid-cutoff),tailExponent);
 else if(gn.v>=0)factor=1;
 else factor=curve(screenFactor,gn);
 return positive(screenBase(pn)*factor*power(r,1.5));
}
} // namespace tungsol5881_detail
class TungSol5881 {
public:
 struct Result {double ia,is,dIa_dVg,dIa_dVp,dIa_dVs,dIs_dVg,dIs_dVp,dIs_dVs;};
 // Amperes, A/V. vg/vp/vs are electrode-to-cathode voltages.
 // Source fidelity limits remain distinct from numerical/circuit correctness.
 static Result evaluate(double vg,double vp,double vs) noexcept {
  using namespace tungsol5881_detail;
  if(!std::isfinite(vg)||!std::isfinite(vp)||!std::isfinite(vs)||vs<=0)return {};
  V g{vg,1,0,0},p{vp,0,1,0},s{vs,0,0,1};
  V a=plate(g,p,s)*.001,b=screen(g,p,s)*.001;
  return {a.v,b.v,a.g,a.p,a.s,b.g,b.p,b.s};
 }
};
} // namespace dsp::wdf
