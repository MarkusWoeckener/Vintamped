#pragma once
#include "OpenBackAlnicoCabinetData.h"
#include "PartitionedConvolver.h"
#include <algorithm>
#include <cmath>
#include <numbers>
#include <vector>
namespace dsp::convolver {
// Open 2x12 Alnico proxy, NOT a captured original cabinet. Source/limits in
// docs/reference-data/bluesbreaker-source-audit.md. Allocates during prepare ONLY.
struct OpenBackAlnicoCabinet {
    static constexpr size_t capacity=8192;
    static double responseDb(double f) noexcept {
        const auto& p=openBackAlnicoResponse;
        const double x=std::clamp(f,20.,20000.);
        size_t k=1;while(k<p.size()-1&&p[k][0]<x)++k;
        const double t=std::clamp(std::log(x/p[k-1][0])/std::log(p[k][0]/p[k-1][0]),0.,1.);
        double db=p[k-1][1]+t*(p[k][1]-p[k-1][1])-100;
        if(f<20)db+=40*std::log10(std::max(f,.01)/20);
        if(f>20000)db-=60*(f-20000)/4000;
        // Nominal open-back radiation, not a measured historical cabinet dimension.
        return db+20*std::log10(std::max(f,.001)/std::hypot(f,100));
    }
    static size_t generate(double rate,float* out) {
        rate=std::clamp(rate,8000.,384000.);
        constexpr size_t n=65536;
        static const FastFFT<n> fft;
        std::vector<float> a(n),b(n),c(n),d(n);
        for(size_t k=0;k<n;++k) {
            const double f=std::min(k,n-k)*rate/n;
            a[k]=float(std::max(-23.02585092994,responseDb(f)*std::log(10.)/20));
        }
        fft.inverse(a.data(),b.data(),c.data(),d.data());
        for(size_t k=1;k<n/2;++k)c[k]*=2;
        std::fill(c.begin()+n/2+1,c.end(),0.f);
        fft.forward(c.data(),nullptr,a.data(),b.data());
        for(size_t k=0;k<n;++k){const double e=std::exp(a[k]);c[k]=float(e*std::cos(b[k]));d[k]=float(e*std::sin(b[k]));}
        fft.inverse(c.data(),d.data(),a.data(),b.data());
        const size_t length=std::min(capacity,size_t(std::lround(1024*rate/48000.)));
        const size_t fade=size_t(std::lround(128*rate/48000.));
        double real=0,imag=0;
        for(size_t k=0;k<length;++k){
            double value=a[k];if(k>=length-fade)value*=.5*(1+std::cos(std::numbers::pi*(k-(length-fade))/(fade-1)));
            out[k]=float(value);const double phase=2*std::numbers::pi*1000*k/rate;
            real+=value*std::cos(phase);imag-=value*std::sin(phase);
        }
        const double norm=1/std::hypot(real,imag);
        for(size_t k=0;k<length;++k)out[k]=float(out[k]*norm);
        return length;
    }
};
}
