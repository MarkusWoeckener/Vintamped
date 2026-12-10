#pragma once

#include "dsp/wdf/Triode12AX7.h"
#include <algorithm>
#include <array>
#include <cmath>

namespace dsp::circuits::poweramps {

/**
 * Fender 5F6-A phase inverter and presence network.
 * Pinned source: Fender BASSMAN Model 5F6-A, I-EG,
 * task/work/verification-2317/bassman-original.gif, SHA256
 * 5ad1f6e4df855d96db011d65efaf2669b4ca5a80379ada4ba5f53476fd92b34c.
 *
 * Explicit components: two 12AX7 sections; 82k/100k plates; 470R shared
 * cathode, 10k tail; two 1M grid returns to tail; 20n input coupling;
 * 100n feedback-grid coupling; 27k secondary feedback; 5k presence pot
 * with 100n from wiper to ground; two 100n output couplers and 220k
 * grid returns to -48V. No fictitious grid stopper or generic HP filter.
 *
 * Five nonlinear node unknowns, with exact Schur elimination of the
 * passive tail/feedback/presence nodes and analytic output-grid solve.
 * All capacitors use trapezoidal companions. Nonlinear grid currents
 * feed the associated cathode/plate KCL, including stored output charge.
 *
 * Boundaries: ideal preamp source, external OT-secondary voltage, supplied
 * PI/bias rails. Default 385V/-48V from drawing. GE12AX7 manufacturer-curve
 * LUT and quadratic grid-current laws are approximations, not a 5881
 * plate/screen model. Caller must close the secondary feedback loop and
 * use the solved grid voltages without another clipping operation.
 */
class PhaseInverterTweed {
public:
    // Node order for diagnostics: grid1, grid2, cathodes, plate1, plate2,
    // tail, feedback, presence wiper, power grid from plate1, from plate2.
    using Nodes = std::array<double,10>;
    struct DrivePair { float drivePos, driveNeg, vG1, vG2; };
    struct CapacitorState { double voltage=0.0, current=0.0; };
    using Capacitors = std::array<CapacitorState,5>;
    // Capacitor order/orientation: grid1-source, grid2-feedback,
    // wiper-ground, plate1-powergrid1, plate2-powergrid2.
    static constexpr std::array<double,5> capacitances{
        20e-9,100e-9,100e-9,100e-9,100e-9};

    PhaseInverterTweed() noexcept { prepare(48000.0); }

    void prepare(double sampleRate) noexcept {
        sampleRate_=std::max(sampleRate,1000.0);
        reset();
    }
    void setPresence(float value) noexcept {
        const double p=std::clamp(static_cast<double>(value),0.0,1.0);
        if(p==presence_) return;
        presence_=p;
        // At the exact grounded endpoint the ideal wiper shorts this cap.
        if(presence_==0.0) caps_[2]={};
        configure(false);
    }
    float getPresence() const noexcept { return static_cast<float>(presence_); }

    void reset() noexcept {
        x_={40.0,40.0,42.0,255.0,245.0};
        caps_={};
        configure(true);
        solve(0.0,0.0,385.0,-48.0,80);
        equilibrium_=nodes_;
        caps_[0]={nodes_[0],0.0};
        caps_[1]={nodes_[1]-nodes_[6],0.0};
        caps_[2]={nodes_[7],0.0};
        caps_[3]={nodes_[3]-nodes_[8],0.0};
        caps_[4]={nodes_[4]-nodes_[9],0.0};
        configure(false);
    }

    // secondaryVoltage is the real OT terminal voltage, NOT a prefiltered NFB.
    DrivePair processSample(float sourceVoltage,float secondaryVoltage,
                            float supplyVoltage=385.0f,
                            float biasVoltage=-48.0f) noexcept {
        solve(sourceVoltage,secondaryVoltage,supplyVoltage,biasVoltage,24);
        const std::array<double,5> v{nodes_[0]-sourceVoltage,
            nodes_[1]-nodes_[6],nodes_[7],
            nodes_[3]-nodes_[8],nodes_[4]-nodes_[9]};
        for(int i=0;i<5;++i) {
            if(i==2 && presence_==0.0) { caps_[i]={}; continue; }
            const double current=gcap_[i]*(v[i]-caps_[i].voltage)-caps_[i].current;
            caps_[i]={v[i],current};
        }
        return {static_cast<float>(nodes_[9]-biasVoltage),
                static_cast<float>(nodes_[8]-biasVoltage),
                static_cast<float>(nodes_[9]),static_cast<float>(nodes_[8])};
    }

    const Nodes& getNodes() const noexcept { return nodes_; }
    const Nodes& getDCNodes() const noexcept { return equilibrium_; }
    const Capacitors& getCapacitors() const noexcept { return caps_; }
    bool converged() const noexcept { return converged_; }
    double getResidualAmps() const noexcept { return residual_; }
    int getIterations() const noexcept { return iterations_; }
    double getInputCurrent() const noexcept { return -caps_[0].current; }
    double getSecondaryCurrent() const noexcept { return (lastSecondary_-nodes_[6])/27000.0; }

private:
    using V5=std::array<double,5>;
    using M5=std::array<V5,5>;
    static constexpr double gg=1.0/1e6, gk=1.0/470.0, gt=1.0/10000.0;
    static constexpr double gfb=1.0/27000.0, ga1=1.0/82000.0, ga2=1.0/100000.0;
    static constexpr double gpwr=1.0/220000.0, gridResistance=1000.0;
    wdf::Triode2DLUT lut_{wdf::makeDataSheet12AX7Params()};
    double sampleRate_=48000.0,presence_=0.5;
    V5 x_{};
    Nodes nodes_{},equilibrium_{};
    Capacitors caps_{};
    std::array<double,5> gcap_{};
    M5 linear_{};
    // B coupling to internal tail/feedback nodes; inverse 2x2 internal block.
    V5 bt_{-gg,-gg,-gk,0.0,0.0},bf_{};
    double invtt_=0, invtf_=0, invff_=0;
    double presenceAdmittance_=0,presenceHistoryFactor_=0;
    double presenceTop_=0,presenceDen_=0;
    bool converged_=false;
    double residual_=0,lastSecondary_=0;
    int iterations_=0;

    void configure(bool dc) noexcept {
        for(int i=0;i<5;++i) gcap_[i]=dc?0.0:2.0*capacitances[i]*sampleRate_;
        if(presence_==0.0) {
            presenceAdmittance_=1.0/5000.0; presenceHistoryFactor_=0.0;
        } else if(presence_==1.0) {
            presenceAdmittance_=1.0/5000.0+gcap_[2]; presenceHistoryFactor_=1.0;
        } else {
            presenceTop_=1.0/(5000.0*(1.0-presence_));
            const double bottom=1.0/(5000.0*presence_);
            presenceDen_=presenceTop_+bottom+gcap_[2];
            presenceAdmittance_=presenceTop_*(bottom+gcap_[2])/presenceDen_;
            presenceHistoryFactor_=presenceTop_/presenceDen_;
        }
        const double a=2.0*gg+gk+gt, b=-gt;
        const double d=gt+gcap_[1]+gfb+presenceAdmittance_;
        const double det=a*d-b*b;
        invtt_=d/det; invtf_=-b/det; invff_=a/det;
        bf_={0.0,-gcap_[1],0.0,0.0,0.0};
        linear_={};
        linear_[0][0]=gg+gcap_[0]; linear_[1][1]=gg+gcap_[1];
        linear_[2][2]=gk; linear_[3][3]=ga1; linear_[4][4]=ga2;
        for(int r=0;r<5;++r) for(int c=0;c<5;++c)
            linear_[r][c]-=bt_[r]*(invtt_*bt_[c]+invtf_*bf_[c])
                          +bf_[r]*(invtf_*bt_[c]+invff_*bf_[c]);
    }

    static double gridCurrent(double v) noexcept { return v>0.0?v*v/gridResistance:0.0; }
    static double gridSlope(double v) noexcept { return v>0.0?2.0*v/gridResistance:0.0; }

    struct Output { double grid,current,conductance; };
    Output output(double plate,double history,double bias,double gc) const noexcept {
        const double a=gc+gpwr, b=gc*plate-history+gpwr*bias;
        const double grid=b<=0.0?b/a:2.0*b/(a+std::sqrt(a*a+4.0*b/gridResistance));
        const double slope=gridSlope(grid);
        // Using grid KCL avoids cancellation of the two large capacitor terms.
        return {grid,(grid-bias)*gpwr+gridCurrent(grid),
                gc*(gpwr+slope)/(a+slope)};
    }

    void evaluate(const V5& x,const V5& rhs,const std::array<double,5>& h,
                  double bias,V5& f,M5& j,Output& o1,Output& o2) const noexcept {
        j=linear_;
        for(int r=0;r<5;++r) {
            f[r]=-rhs[r];
            for(int c=0;c<5;++c) f[r]+=linear_[r][c]*x[c];
        }
        for(int section=0;section<2;++section) {
            const int g=section,p=section+3,k=2;
            const double vg=x[g]-x[k],vp=x[p]-x[k];
            double ia,gm,gp;
            lut_.lookupIaAndDerivativesDouble(vg,vp,ia,gm,gp);
            const double ig=gridCurrent(vg),gs=gridSlope(vg);
            f[p]+=ia; f[g]+=ig; f[k]-=ia+ig;
            j[p][g]+=gm; j[p][p]+=gp; j[p][k]-=gm+gp;
            j[g][g]+=gs; j[g][k]-=gs;
            j[k][g]-=gm+gs; j[k][p]-=gp; j[k][k]+=gm+gp+gs;
        }
        o1=output(x[3],h[3],bias,gcap_[3]);
        o2=output(x[4],h[4],bias,gcap_[4]);
        f[3]+=o1.current; j[3][3]+=o1.conductance;
        f[4]+=o2.current; j[4][4]+=o2.conductance;
    }

    static bool linearSolve(M5 a,V5 b,V5& out) noexcept {
        for(int c=0;c<5;++c) {
            int pivot=c;
            for(int r=c+1;r<5;++r) if(std::abs(a[r][c])>std::abs(a[pivot][c])) pivot=r;
            if(!std::isfinite(a[pivot][c]) || std::abs(a[pivot][c])<1e-20) return false;
            if(pivot!=c) { std::swap(a[c],a[pivot]); std::swap(b[c],b[pivot]); }
            for(int r=c+1;r<5;++r) {
                const double q=a[r][c]/a[c][c];
                for(int k=c+1;k<5;++k) a[r][k]-=q*a[c][k];
                b[r]-=q*b[c];
            }
        }
        for(int r=4;r>=0;--r) {
            double t=b[r]; for(int c=r+1;c<5;++c) t-=a[r][c]*out[c];
            out[r]=t/a[r][r];
        }
        return true;
    }

    void solve(double source,double secondary,double supply,double bias,int limit) noexcept {
        lastSecondary_=secondary;
        std::array<double,5> h{};
        for(int i=0;i<5;++i) h[i]=gcap_[i]*caps_[i].voltage+caps_[i].current;
        const double internalF=gfb*secondary+presenceHistoryFactor_*h[2]-h[1];
        V5 rhs{gcap_[0]*source+h[0],h[1],0.0,ga1*supply,ga2*supply};
        for(int r=0;r<5;++r) rhs[r]-=(bt_[r]*invtf_+bf_[r]*invff_)*internalF;
        V5 f{},delta{};
        M5 j{};
        Output o1{},o2{};
        converged_=false;
        for(iterations_=0;iterations_<limit;++iterations_) {
            evaluate(x_,rhs,h,bias,f,j,o1,o2);
            residual_=0.0;
            for(double v:f) residual_=std::max(residual_,std::abs(v));
            if(residual_<1e-12) { converged_=true; break; }
            for(double& v:f) v=-v;
            if(!linearSolve(j,f,delta)) break;
            double scale=1.0;
            for(int i=0;i<5;++i) {
                const double bound=i>=3?50.0:15.0;
                if(std::abs(delta[i])>bound) scale=std::min(scale,bound/std::abs(delta[i]));
            }
            for(int i=0;i<5;++i) x_[i]+=scale*delta[i];
        }
        // Always evaluate final state if the last Newton update reached the cap.
        if(!converged_) {
            evaluate(x_,rhs,h,bias,f,j,o1,o2);
            residual_=0.0;
            for(double v:f) residual_=std::max(residual_,std::abs(v));
            converged_=residual_<1e-12;
        }
        double it=0.0,iff=internalF;
        for(int i=0;i<5;++i) { it-=bt_[i]*x_[i]; iff-=bf_[i]*x_[i]; }
        const double tail=invtt_*it+invtf_*iff;
        const double feedback=invtf_*it+invff_*iff;
        const double w=presence_==0.0?0.0:presence_==1.0?feedback:
            (presenceTop_*feedback+h[2])/presenceDen_;
        nodes_={x_[0],x_[1],x_[2],x_[3],x_[4],tail,feedback,w,o1.grid,o2.grid};
    }
};
} // namespace dsp::circuits::poweramps
