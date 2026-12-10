from pathlib import Path
import csv,math
r=Path(__file__).resolve().parent
points=[(float(q['frequency_hz']),float(q['spl_db'])) for q in csv.DictReader((r/'jensen-p10q-8ohm-response.csv').open())]
def interp(f):
 for i in range(1,len(points)):
  if points[i][0]>=f:
   a,b=points[i-1],points[i];return a[1]+math.log(f/a[0])/math.log(b[0]/a[0])*(b[1]-a[1])
ref=interp(1000)
s='''#pragma once
#include "PartitionedConvolver.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <vector>
namespace dsp::convolver {
// Modern P10Q 8-ohm IEC-baffle response, used as a 1959 4x10 proxy.
// Not a measured historical enclosure/microphone response. Allocates at prepare only.
// Exact manufacturer data and validation: docs/reference-data/bassman-cabinet/.
struct Tweed4x10Cabinet {
 static constexpr std::size_t capacity=8192;
 static double responseDb(double f) noexcept {
  if(!std::isfinite(f)||f<=0)return -240;
  const double x=std::clamp(f,20.,20000.);
  std::size_t lo=0,hi=response.size()-1;
  while(lo+1<hi){auto m=(lo+hi)/2;if(response[m][0]<x)lo=m;else hi=m;}
  const auto& a=response[lo];const auto& b=response[hi];
  const double t=std::log(x/a[0])/std::log(b[0]/a[0]);
  double db=a[1]+t*(b[1]-a[1])-referenceDb;
  if(f<20)db+=40*std::log10(f/20);
  if(f>20000)db-=80*std::log10(f/20000);
  return db;
 }
 static std::size_t generate(double rate,float* out) {
  if(out==nullptr)return 0;
  if(!std::isfinite(rate)||rate<=0)rate=48000;
  rate=std::clamp(rate,8000.,384000.);
  constexpr std::size_t n=65536;
  static const FastFFT<n> fft;
  std::vector<float> a(n),b(n),c(n),d(n);
  for(std::size_t k=0;k<n;++k){double f=std::min(k,n-k)*rate/n;a[k]=float(std::max(-23.025850929940457,responseDb(f)*std::log(10.)/20));}
  fft.inverse(a.data(),b.data(),c.data(),d.data());
  for(std::size_t k=1;k<n/2;++k)c[k]*=2;
  std::fill(c.begin()+n/2+1,c.end(),0.f);
  fft.forward(c.data(),nullptr,a.data(),b.data());
  for(std::size_t k=0;k<n;++k){double e=std::exp(a[k]);c[k]=float(e*std::cos(b[k]));d[k]=float(e*std::sin(b[k]));}
  fft.inverse(c.data(),d.data(),a.data(),b.data());
  const std::size_t length=std::min(capacity,std::size_t(std::lround(2048*rate/48000.)));
  const std::size_t fade=std::min(length,std::size_t(std::lround(256*rate/48000.)));
  double real=0,imag=0;
  for(std::size_t k=0;k<length;++k){
   double value=a[k];if(k>=length-fade)value*=.5*(1+std::cos(std::numbers::pi*(k-(length-fade))/(fade-1)));
   out[k]=float(value);double phase=2*std::numbers::pi*1000*k/rate;real+=value*std::cos(phase);imag-=value*std::sin(phase);
  }
  const double norm=1/std::hypot(real,imag);
  for(std::size_t k=0;k<length;++k)out[k]=float(out[k]*norm);
  return length;
 }
private:
 static constexpr double referenceDb=REF;
 inline static constexpr std::array<std::array<double,2>,COUNT> response{{
ROWS
 }};
};
} // namespace dsp::convolver
'''
s=s.replace('REF',format(ref,'.17g')).replace('COUNT',str(len(points))).replace('ROWS',',\n'.join('  {'+format(x,'.12g')+','+format(y,'.12g')+'}' for x,y in points))
p=r.parents[2]/'src/dsp/convolver/Tweed4x10Cabinet.h';p.write_text(s);print(p,'points',len(points),'reference',ref)
