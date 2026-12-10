#include "dsp/circuits/poweramps/PhaseInverterTweed.h"
#include <array>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <complex>
#include <iostream>
#include <numbers>
#include <string>

using Product=dsp::circuits::poweramps::PhaseInverterTweed;
using Vec=std::array<double,10>;
using Mat=std::array<Vec,10>;
constexpr double pi=std::numbers::pi;
int failures=0;
void check(bool ok,const std::string& name) {
    std::cout<<(ok?"PASS ":"FAIL ")<<name<<"\n";
    if(!ok) ++failures;
}
template<class T>
std::array<T,10> dense(std::array<std::array<T,10>,10> a,std::array<T,10> b) {
    for(int k=0;k<10;++k) {
        int p=k;for(int i=k+1;i<10;++i)if(std::abs(a[i][k])>std::abs(a[p][k]))p=i;
        std::swap(a[k],a[p]);std::swap(b[k],b[p]);
        for(int i=k+1;i<10;++i){T z=a[i][k]/a[k][k];
            for(int j=k+1;j<10;++j)a[i][j]-=z*a[k][j];b[i]-=z*b[k];}
    }
    std::array<T,10> x{};
    for(int i=9;i>=0;--i){T z=b[i];for(int j=i+1;j<10;++j)z-=a[i][j]*x[j];x[i]=z/a[i][i];}
    return x;
}

// Independent full ten-node KCL reference. No Schur reduction, no product
// companion or residual helper. Triode LUT is the explicitly shared device
// constitutive law; topology/discretization are independently implemented.
// This validates the nominal mathematical circuit, NOT a real 12AX7 specimen.
struct Reference {
    dsp::wdf::Triode2DLUT tube{dsp::wdf::makeDataSheet12AX7Params()};
    double fs=192000,presence=.5;
    Vec x{35,35,37,230,230,35,10,5,-48,-48};
    std::array<double,5> v{},i{};
    static constexpr std::array<double,5> c{20e-9,100e-9,100e-9,100e-9,100e-9};
    static double ig(double g){return g>0?g*g/1000.:0.;}
    Vec residual(Vec y,double in,double sec,double supply=385,double bias=-48,bool dc=false)const{
        double a1,gm,gp,a2;
        tube.lookupIaAndDerivativesDouble(y[0]-y[2],y[3]-y[2],a1,gm,gp);
        tube.lookupIaAndDerivativesDouble(y[1]-y[2],y[4]-y[2],a2,gm,gp);
        const double g1=ig(y[0]-y[2]),g2=ig(y[1]-y[2]);
        const std::array<double,5> voltage{y[0]-in,y[1]-y[6],y[7],y[3]-y[8],y[4]-y[9]};
        std::array<double,5> ic{};
        for(int k=0;k<5;++k)ic[k]=dc?0:2*c[k]*fs*(voltage[k]-v[k])-i[k];
        Vec r{
            (y[0]-y[5])/1e6+g1+ic[0],
            (y[1]-y[5])/1e6+g2+ic[1],
            (y[2]-y[5])/470-a1-g1-a2-g2,
            (y[3]-supply)/82000+a1+ic[3],
            (y[4]-supply)/100000+a2+ic[4],
            (y[5]-y[0])/1e6+(y[5]-y[1])/1e6+(y[5]-y[2])/470+(y[5]-y[6])/10000,
            (y[6]-y[5])/10000+(y[6]-sec)/27000-ic[1],
            0,
            (y[8]-bias)/220000+ig(y[8])-ic[3],
            (y[9]-bias)/220000+ig(y[9])-ic[4]};
        if(presence==0){r[6]+=y[6]/5000;r[7]=y[7];}
        else if(presence==1){r[6]+=y[6]/5000+ic[2];r[7]=y[7]-y[6];}
        else{
            r[6]+=(y[6]-y[7])/(5000*(1-presence));
            r[7]=(y[7]-y[6])/(5000*(1-presence))+y[7]/(5000*presence)+ic[2];
        }
        return r;
    }
    Mat jacobian(const Vec& y,double in,double sec,bool dc=false)const{
        Mat j{};constexpr double eps=1e-4;
        for(int k=0;k<10;++k){
            auto hi=y,lo=y;hi[k]+=eps;lo[k]-=eps;
            const auto rhi=residual(hi,in,sec,385,-48,dc),rlo=residual(lo,in,sec,385,-48,dc);
            for(int n=0;n<10;++n)j[n][k]=(rhi[n]-rlo[n])/(2*eps);
        }
        return j;
    }
    bool solve(double in,double sec,bool dc=false){
        for(int k=0;k<100;++k){
            auto r=residual(x,in,sec,385,-48,dc);
            double err=0;for(auto z:r)err=std::max(err,std::abs(z));
            if(err<1e-12)return true;
            auto j=jacobian(x,in,sec,dc);
            for(auto& z:r)z=-z;
            auto d=dense(j,r);double scale=1;
            for(auto z:d)if(std::abs(z)>20)scale=std::min(scale,20/std::abs(z));
            for(int n=0;n<10;++n)x[n]+=scale*d[n];
        }
        return false;
    }
    void reset(){solve(0,0,true);v={x[0],x[1]-x[6],x[7],x[3]-x[8],x[4]-x[9]};i={};}
    bool step(double in,double sec){
        bool good=solve(in,sec);
        std::array<double,5> nv{x[0]-in,x[1]-x[6],x[7],x[3]-x[8],x[4]-x[9]};
        for(int k=0;k<5;++k){i[k]=2*c[k]*fs*(nv[k]-v[k])-i[k];v[k]=nv[k];}
        return good;
    }
    std::complex<double> transfer(double hz,bool feedback) {
        // Independent full frequency-domain network. Trap frequency maps the
        // continuous admittance to the implemented integration frequency.
        using C=std::complex<double>;
        std::array<std::array<C,10>,10> m{};
        const auto j=jacobian(x,0,0,true);
        for(int r=0;r<10;++r)for(int q=0;q<10;++q)m[r][q]=j[r][q];
        const C s(0,2*fs*std::tan(pi*hz/fs));
        auto branch=[&](int a,int b,C g){
            m[a][a]+=g;if(b>=0){m[b][b]+=g;m[a][b]-=g;m[b][a]-=g;}
        };
        branch(0,-1,s*c[0]);branch(1,6,s*c[1]);
        if(presence==1)branch(6,-1,s*c[2]);
        else if(presence>0)branch(7,-1,s*c[2]);
        branch(3,8,s*c[3]);branch(4,9,s*c[4]);
        std::array<C,10> b{};
        if(feedback)b[6]=1./27000;else b[0]=s*c[0];
        const auto z=dense(m,b);
        return z[9]-z[8];
    }
};

int main(){
    Product p;p.prepare(192000);Reference ref;ref.reset();
    double err=0;
    for(int n=0;n<10;++n)err=std::max(err,std::abs(p.getNodes()[n]-ref.x[n]));
    std::cout<<"DC max node difference "<<err<<" V; actual nodes ";
    for(auto v:p.getNodes())std::cout<<v<<" ";std::cout<<"\n";
    check(p.converged()&&err<.001,"DC agrees with independent full nodal Newton solve");
    // OEM chart tolerances are reported, not substituted for nominal-model KCL.
    std::cout<<"OEM chart: plate1 220V, plate2 230V, cathode34V (+/-20%). "
                "GE12AX7 manufacturer curve gives cathode "<<p.getNodes()[2]<<"V.\n";

    double maxDiff=0,maxKCL=0;bool all=true;
    for(int n=0;n<1200;++n){
        const float in=static_cast<float>((n<600?.05:8.)*std::sin(2*pi*997*n/ref.fs));
        const float sec=static_cast<float>(2*std::sin(2*pi*173*n/ref.fs));
        const auto prior=ref;
        all&=ref.step(in,sec);
        p.processSample(in,sec);
        all&=p.converged();
        for(int k=0;k<10;++k)maxDiff=std::max(maxDiff,std::abs(p.getNodes()[k]-ref.x[k]));
        const auto residual=prior.residual(p.getNodes(),in,sec);
        for(auto r:residual)maxKCL=std::max(maxKCL,std::abs(r));
    }
    std::cout<<"Transient full nodal max difference "<<maxDiff<<" V, cross-reference KCL "<<maxKCL<<" A\n";
    check(all&&maxDiff<.002,"coupled dynamic nodes agree within2mV including grid conduction");

    double worstAC=0;bool phases=true;
    for(float presence:{0.f,.5f,1.f}){
        for(double hz:{20.,100.,1000.,8000.}){
            for(bool feedback:{false,true}){
                Product model;model.prepare(192000);model.setPresence(presence);model.reset();
                Reference ac;ac.presence=presence;ac.reset();
                auto expected=ac.transfer(hz,feedback);
                const int settle=115200,measure=19200;
                std::complex<double> out{};
                for(int n=0;n<settle+measure;++n){
                    const float v=static_cast<float>(.001*std::sin(2*pi*hz*n/192000));
                    const auto z=model.processSample(feedback?0.f:v,feedback?v:0.f);
                    if(n>=settle)out+=static_cast<double>(z.drivePos-z.driveNeg)*
                        std::complex<double>(std::sin(2*pi*hz*n/192000),std::cos(2*pi*hz*n/192000));
                }
                out*=2./measure/.001;
                const double e=std::abs(out-expected)/std::max(1e-8,std::abs(expected));
                worstAC=std::max(worstAC,e);
                if(hz==1000&&presence==0)phases&=feedback?out.real()<0:out.real()>0;
                if(e>.01)std::cout<<"AC mismatch p="<<presence<<" hz="<<hz<<" nfb="<<feedback<<" measured "<<out<<" expected "<<expected<<" rel "<<e<<"\n";
            }
        }
    }
    std::cout<<"AC worst complex transfer relative error "<<worstAC<<"\n";
    check(worstAC<.01&&phases,"24 input/NFB frequency responses, presence endpoints and NFB polarity");

    bool stress=true;int nonconverged=0,maxIterations=0;double maxGrid=0,maxChargeShift=0;
    for(double fs:{44100.,48000.,96000.,192000.})for(float presence:{0.f,.5f,1.f}){
        Product m;m.prepare(fs);m.setPresence(presence);m.reset();
        const double q0=m.getCapacitors()[3].voltage;
        for(int n=0;n<static_cast<int>(fs*.1);++n){
            const float in=static_cast<float>(20*std::sin(2*pi*997*n/fs));
            const float sec=static_cast<float>(10*std::sin(2*pi*137*n/fs));
            m.processSample(in,sec);
            nonconverged+=!m.converged();maxIterations=std::max(maxIterations,m.getIterations());
            for(auto v:m.getNodes())stress&=std::isfinite(v);
            maxGrid=std::max({maxGrid,m.getNodes()[8],m.getNodes()[9]});
            maxChargeShift=std::max(maxChargeShift,std::abs(m.getCapacitors()[3].voltage-q0));
        }
        m.reset();stress&=std::abs(m.getNodes()[8]+48)<1e-6&&std::abs(m.getNodes()[9]+48)<1e-6;
    }
    std::cout<<"Stress nonconverged "<<nonconverged<<" max iterations "<<maxIterations<<" positive grid "<<maxGrid<<" V; capacitor shift "<<maxChargeShift<<" V\n";
    check(stress&&nonconverged==0&&maxGrid>.01&&maxChargeShift>1,"multirate large signals store charge, conduct grid current and reset");

    Product timed;timed.prepare(192000);volatile float sink=0;
    const auto t0=std::chrono::steady_clock::now();
    for(int n=0;n<192000;++n){auto z=timed.processSample(static_cast<float>(3*std::sin(2*pi*997*n/192000)),0);sink=z.drivePos;}
    std::cout<<"192000 sample PI-only runtime ms "<<std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-t0).count()<<"\n";
    std::cout<<"Failures "<<failures<<"\n";
    return failures?1:0;
}
