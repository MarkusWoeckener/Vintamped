#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <numbers>

namespace dsp::circuits::poweramps {
// Original Fender 5F6-A I-EG passive supply topology. Nominal transformer
// voltages are boundaries; original winding DCR, choke loss/core and bias
// rectifier type are not established. Defaults for those losses are ideal,
// never presented as measurements. GZ34 law is fitted to Mullard sheet p3.
class BassmanPowerSupply {
public:
    struct Parameters {
        double mainsRms=117,mainsHz=60,highVoltageRms=325,biasTapRms=50;
        double anodeSourceResistance=0,chokeHenries=4,chokeResistance=0;
        double biasForwardDrop=0,biasResistance=0;
        double emission=1; // Warm-cathode boundary; no invented heater time constant.
    };
    struct Loads {double plate=0,screen=0,phaseInverter=0,preamp=0,bias=0;};
    struct Rails {double plate=0,screen=0,phaseInverter=0,preamp=0,bias=0,rectifier=0;};
    struct CapacitorState {double voltage=0,current=0;};
    struct CurrentSlope {double current=0,conductance=0;};
    // Raw cathode before standby, 2x20u reservoir, post-choke, PI, preamp,
    // negative-bias rectifier and bias output. Mains/chassis cap is separate.
    static constexpr std::array<double,7> capacitances{50e-9,40e-6,20e-6,20e-6,8e-6,8e-6,8e-6};
    BassmanPowerSupply()noexcept{prepare(192000);}
    void prepare(double rate)noexcept{rate_=std::max(1000.,rate);updateMainsStep();build();reset();}
    void setIntegrationRate(double rate)noexcept{rate=std::max(1000.,rate);if(rate==rate_)return;rate_=rate;updateMainsStep();build();}
    double getMainsPhase()const noexcept{return phase_;}
    void setParameters(Parameters p)noexcept{
        p.mainsRms=std::max(0.,p.mainsRms);p.mainsHz=std::max(.1,p.mainsHz);
        p.highVoltageRms=std::max(0.,p.highVoltageRms);p.biasTapRms=std::max(0.,p.biasTapRms);
        p.anodeSourceResistance=std::max(0.,p.anodeSourceResistance);p.chokeHenries=std::max(1e-9,p.chokeHenries);
        p.chokeResistance=std::max(0.,p.chokeResistance);p.biasForwardDrop=std::max(0.,p.biasForwardDrop);
        p.biasResistance=std::max(0.,p.biasResistance);p.emission=std::clamp(p.emission,0.,1.);
        parameters_=p;++parametersEpoch_;updateMainsStep();build();
    }
    const Parameters& getParameters()const noexcept{return parameters_;}
    void setSwitches(bool powerOn,bool standbyPlay,int groundPosition)noexcept{
        power_=powerOn;const int selected=std::clamp(groundPosition,0,1);
        if(selected!=ground_){groundImpulse_+=50e-9*((selected==0?1.:0.)-(ground_==0?1.:0.))*parameters_.mainsRms*std::sqrt(2.)*std::sin(phase_);ground_=selected;}
        if(standbyPlay!=play_){
            if(standbyPlay){
                // Ideal contact closure conserves charge while the 50n cathode
                // and 40u reservoir equalise. No fictitious switch resistor.
                const double sum=capacitances[0]+capacitances[1];
                const double v=(capacitances[0]*caps_[0].voltage+capacitances[1]*caps_[1].voltage)/sum;
                const double i=caps_[0].current+caps_[1].current;
                for(int k=0;k<2;++k)caps_[k]={v,i*capacitances[k]/sum};
                nodes_[0]=nodes_[1]=v;chokeVoltage_=v-caps_[2].voltage;
            }
            play_=standbyPlay;build();
        }
    }
    // Initial rails are explicit capacitor conditions, not a regulated target.
    void reset()noexcept{reset(Rails{},0,0);}
    void reset(Rails initial,double chokeCurrent=0,double phase=0)noexcept{
        nodes_={initial.rectifier,initial.plate,initial.screen,initial.phaseInverter,initial.preamp,initial.bias*71./56.,initial.bias};
        if(play_){double v=(nodes_[0]*capacitances[0]+nodes_[1]*capacitances[1])/(capacitances[0]+capacitances[1]);nodes_[0]=nodes_[1]=v;}
        for(int i=0;i<7;++i)caps_[i]={nodes_[i],0};
        chokeCurrent_=trialChoke_=chokeCurrent;chokeVoltage_=nodes_[1]-nodes_[2];phase_=phase;syncPhaseTrig();
        const double phaseVoltage=ground_==0?parameters_.mainsRms*std::sqrt(2.)*sinPhase_:0;
        const double phaseCurrent=ground_==0?50e-9*parameters_.mainsRms*std::sqrt(2.)*2*std::numbers::pi*parameters_.mainsHz*cosPhase_:0;
        groundCap_={phaseVoltage,phaseCurrent};trialGround_=groundCap_;lastChassis_=trialChassis_=groundImpulse_=0;lastResidual_=0;converged_=true;
        updateHistoryOpen();
    }
    Rails solveTrial(Loads load,double chassisVoltage=0)noexcept;
    struct TrialState {
        std::array<double,7> nodes{};
        double trialChoke=0,rectifierCurrent=0,biasCurrent=0,lastResidual=0,trialChassis=0;
        CapacitorState trialGround{};
        bool converged=true;
    };
    TrialState saveTrialState()const noexcept{
        return {nodes_,trialChoke_,rectifierCurrent_,biasCurrent_,lastResidual_,trialChassis_,trialGround_,converged_};
    }
    void restoreTrialState(const TrialState& s)noexcept{
        nodes_=s.nodes;trialChoke_=s.trialChoke;rectifierCurrent_=s.rectifierCurrent;
        biasCurrent_=s.biasCurrent;lastResidual_=s.lastResidual;trialChassis_=s.trialChassis;
        trialGround_=s.trialGround;converged_=s.converged;
    }
    void commit()noexcept{
        for(int i=0;i<7;++i)caps_[i]={nodes_[i],gcap_[i]*(nodes_[i]-caps_[i].voltage)-caps_[i].current};
        chokeCurrent_=trialChoke_;chokeVoltage_=nodes_[1]-nodes_[2];groundCap_=trialGround_;lastChassis_=trialChassis_;groundImpulse_=0;
        phase_+=dPhase_;
        if(phase_>=2*std::numbers::pi)[[unlikely]]phase_=std::fmod(phase_,2*std::numbers::pi);
        if(++trigSyncCount_>=2048)[[unlikely]]{syncPhaseTrig();}
        else{const double s=sinPhase_*cosStep_+cosPhase_*sinStep_,c=cosPhase_*cosStep_-sinPhase_*sinStep_;sinPhase_=s;cosPhase_=c;}
        updateHistoryOpen();
    }
    Rails processSample(Loads loads,double chassisVoltage=0)noexcept{const auto r=solveTrial(loads,chassisVoltage);commit();return r;}
    Rails getRails()const noexcept{return {nodes_[1],nodes_[2],nodes_[3],nodes_[4],nodes_[6],nodes_[0]};}
    const std::array<CapacitorState,7>& getCapacitors()const noexcept{return caps_;}
    double getChokeCurrent()const noexcept{return trialChoke_;}
    double getRectifierCurrent()const noexcept{return rectifierCurrent_;}
    double getBiasRectifierCurrent()const noexcept{return biasCurrent_;}
    double getGroundCapCurrent()const noexcept{return trialGround_.current;}
    double getRectifierHeaterRms()const noexcept{return power_?5*parameters_.mainsRms/117.:0;}
    double getAmplifierHeaterRms()const noexcept{return power_?6.3*parameters_.mainsRms/117.:0;}
    double getResidualAmps()const noexcept{return lastResidual_;}
    bool converged()const noexcept{return converged_;}
    // Two source-impedance terms are never hidden in the tube law. With R=0,
    // I=k*V^(3/2) matches six held-out Mullard points within 5% or 5.5mA.
    static CurrentSlope gz34Anode(double totalVoltage,double sourceResistance=0)noexcept{
        constexpr double k=.004043457197815738;if(totalVoltage<=0)return {};
        const double r=std::max(0.,sourceResistance);
        double v=totalVoltage;
        if(r>0){
            // Safeguarded scalar solve Vtube + R*k*Vtube^(3/2) = total.
            double low=0,high=totalVoltage;v=totalVoltage/(1+r*k*std::sqrt(totalVoltage));
            for(int i=0;i<12;++i){double root=std::sqrt(v),f=v+r*k*v*root-totalVoltage;
                if(f>0)high=v;else low=v;
                if(std::abs(f)<1e-11)break;
                double next=v-f/(1+1.5*r*k*root);v=(next>low&&next<high)?next:.5*(low+high);
            }
        }
        const double root=std::sqrt(v),g=1.5*k*root;return {k*v*root,g/(1+r*g)};
    }
private:
    using Vec=std::array<double,5>;using Mat=std::array<Vec,5>;
    Parameters parameters_{};double rate_=192000,phase_=0;bool power_=true,play_=true;int ground_=1;
    std::array<double,7>nodes_{},gcap_{};std::array<CapacitorState,7>caps_{};
    Mat inverse_{};std::array<int,5>map_{};int count_=4;
    double chokeG_=0,chokeCurrent_=0,chokeVoltage_=0,trialChoke_=0;
    double biasInv00_=0,biasInv01_=0,biasInv11_=0;
    Vec histOpen_{};double histChoke_=0,biasOpen0_=0,biasOpen1_=0;
    double rectifierCurrent_=0,biasCurrent_=0,lastResidual_=0;bool converged_=true;
    CapacitorState groundCap_{},trialGround_{};
    double lastChassis_=0,trialChassis_=0,groundImpulse_=0;
    double dPhase_=0,sinStep_=0,cosStep_=1,sinPhase_=0,cosPhase_=1;int trigSyncCount_=0;
    void updateMainsStep()noexcept{dPhase_=2*std::numbers::pi*parameters_.mainsHz/rate_;sinStep_=std::sin(dPhase_);cosStep_=std::cos(dPhase_);}
    void syncPhaseTrig()noexcept{trigSyncCount_=0;sinPhase_=std::sin(phase_);cosPhase_=std::cos(phase_);}
    struct BuildCacheEntry {
        double rate=0;bool play=true;uint64_t epoch=0,stamp=0;bool valid=false;
        std::array<double,7> gcap{};std::array<int,5> map{};int count=4;
        double chokeG=0,biasInv00=0,biasInv01=0,biasInv11=0;
        Mat inverse{};
    };
    std::array<BuildCacheEntry,4> buildCache_{};uint64_t parametersEpoch_=0,cacheStamp_=0;
    void build()noexcept;
    void updateHistoryOpen()noexcept{
        Vec rhs{};for(int i=0;i<5;++i)rhs[map_[i]]+=gcap_[i]*caps_[i].voltage+caps_[i].current;
        histChoke_=chokeG_*(chokeVoltage_+(2*rate_*parameters_.chokeHenries-parameters_.chokeResistance)*chokeCurrent_);
        rhs[map_[1]]-=histChoke_;rhs[map_[2]]+=histChoke_;
        for(int i=0;i<count_;++i){double s=0;for(int j=0;j<count_;++j)s+=inverse_[i][j]*rhs[j];histOpen_[i]=s;}
        const double br0=gcap_[5]*caps_[5].voltage+caps_[5].current;
        const double br1=gcap_[6]*caps_[6].voltage+caps_[6].current;
        biasOpen0_=biasInv00_*br0+biasInv01_*br1;
        biasOpen1_=biasInv01_*br0+biasInv11_*br1;
    }
};
inline void BassmanPowerSupply::build()noexcept{
    for(auto& e:buildCache_){
        if(e.valid&&e.rate==rate_&&e.play==play_&&e.epoch==parametersEpoch_){
            e.stamp=++cacheStamp_;
            gcap_=e.gcap;map_=e.map;count_=e.count;chokeG_=e.chokeG;
            inverse_=e.inverse;biasInv00_=e.biasInv00;biasInv01_=e.biasInv01;biasInv11_=e.biasInv11;
            updateHistoryOpen();
            return;
        }
    }
    for(int i=0;i<7;++i)gcap_[i]=2*rate_*capacitances[i];
    map_=play_?std::array<int,5>{0,0,1,2,3}:std::array<int,5>{0,1,2,3,4};count_=play_?4:5;
    Mat a{};for(int i=0;i<5;++i)a[map_[i]][map_[i]]+=gcap_[i];
    auto branch=[&](int u,int v,double g){int i=map_[u],j=map_[v];a[i][i]+=g;a[j][j]+=g;a[i][j]-=g;a[j][i]-=g;};
    chokeG_=1/(2*rate_*parameters_.chokeHenries+parameters_.chokeResistance);
    branch(1,2,chokeG_);branch(2,3,1./4700);branch(3,4,1./10000);
    if(count_<5)a[4][4]=1;
    inverse_={};for(int i=0;i<5;++i)inverse_[i][i]=1;
    for(int k=0;k<5;++k){double d=a[k][k];for(int j=0;j<5;++j){a[k][j]/=d;inverse_[k][j]/=d;}
        for(int i=0;i<5;++i)if(i!=k){double m=a[i][k];for(int j=0;j<5;++j){a[i][j]-=m*a[k][j];inverse_[i][j]-=m*inverse_[k][j];}}}
    const double aa=gcap_[5]+1./15000,dd=gcap_[6]+1./15000+1./56000,det=aa*dd-1./(15000.*15000.);
    biasInv00_=dd/det;biasInv01_=(1./15000)/det;biasInv11_=aa/det;
    std::size_t victim=0;
    for(std::size_t idx=1;idx<buildCache_.size();++idx)
        if(!buildCache_[idx].valid||(buildCache_[victim].valid&&buildCache_[idx].stamp<buildCache_[victim].stamp))victim=idx;
    buildCache_[victim]={rate_,play_,parametersEpoch_,++cacheStamp_,true,gcap_,map_,count_,chokeG_,biasInv00_,biasInv01_,biasInv11_,inverse_};
    updateHistoryOpen();
}
inline BassmanPowerSupply::Rails BassmanPowerSupply::solveTrial(Loads load,double chassisVoltage)noexcept{
    const double sine=sinPhase_*cosStep_+cosPhase_*sinStep_,ratio=parameters_.mainsRms/117;
    const double ac=power_?parameters_.highVoltageRms*std::sqrt(2.)*ratio*sine:0;
    const double biasAC=power_?parameters_.biasTapRms*std::sqrt(2.)*ratio*sine:0;
    const int m1=map_[1],m2=map_[2],m3=map_[3],m4=map_[4];
    Vec open{};
    for(int i=0;i<count_;++i)open[i]=histOpen_[i]-(inverse_[i][m1]*load.plate+inverse_[i][m2]*load.screen+inverse_[i][m3]*load.phaseInverter+inverse_[i][m4]*load.preamp);
    const int cathode=map_[0];const double z=inverse_[cathode][cathode],vOpen=open[cathode];
    auto rectifier=[&](double voltage){
        const double emission=parameters_.emission;
        auto a=gz34Anode(ac-voltage,parameters_.anodeSourceResistance*emission);
        auto b=gz34Anode(-ac-voltage,parameters_.anodeSourceResistance*emission);
        return CurrentSlope{emission*(a.current+b.current),emission*(a.conductance+b.conductance)};
    };
    double v=vOpen;rectifierCurrent_=0;lastResidual_=0;converged_=true;
    if(parameters_.emission>0&&vOpen<std::abs(ac)){
        double low=vOpen,high=std::abs(ac);v=std::clamp(nodes_[0],low,high);
        for(int iter=0;iter<24;++iter){const auto diode=rectifier(v);const double f=v-vOpen-z*diode.current;
            if(std::abs(f)<1e-12)break;
            if(f>0)high=v;else low=v;
            double next=v-f/(1+z*diode.conductance);v=(next>low&&next<high)?next:.5*(low+high);
        }
        const auto diode=rectifier(v);rectifierCurrent_=diode.current;
        lastResidual_=std::abs((v-vOpen)/z-diode.current);converged_=lastResidual_<2e-9;
    }
    for(int i=0;i<5;++i)nodes_[i]=open[map_[i]]+inverse_[map_[i]][cathode]*rectifierCurrent_;
    trialChoke_=chokeG_*(nodes_[1]-nodes_[2])+histChoke_;
    const double b0=biasOpen0_-biasInv01_*load.bias,b1=biasOpen1_-biasInv11_*load.bias;
    const double threshold=biasAC+parameters_.biasForwardDrop;
    biasCurrent_=std::max(0.,(b0-threshold)/(biasInv00_+parameters_.biasResistance));
    nodes_[5]=b0-biasInv00_*biasCurrent_;nodes_[6]=b1-biasInv01_*biasCurrent_;
    // Both ground-switch wires are before Power/fuse. This capacitor therefore
    // still sees mains when Power is off. It does not inject invented audio hum.
    const double line=ground_==0?parameters_.mainsRms*std::sqrt(2.)*sine:0;
    const double gv=line-chassisVoltage;
    // Differentiate the known sinusoidal source analytically. Trapezoidal
    // current histories for a prescribed voltage would create an undamped
    // alternating numerical current after changing the ground switch.
    double lineSlope=0;
    if(ground_==0){
        const double cosine=cosPhase_*cosStep_-sinPhase_*sinStep_;
        lineSlope=parameters_.mainsRms*std::sqrt(2.)*2*std::numbers::pi*parameters_.mainsHz*cosine;
    }
    trialChassis_=chassisVoltage;
    trialGround_={gv,50e-9*(lineSlope-(chassisVoltage-lastChassis_)*rate_)+groundImpulse_*rate_};
    return getRails();
}
} // namespace dsp::circuits::poweramps
