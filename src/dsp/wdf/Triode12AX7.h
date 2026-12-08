#pragma once

#include "WDFNode.h"
#include "WDFLinear.h"
#include "WDFAdaptors.h"
#include "GE12AY7Table.h"
#include "GE12AX7Table.h"

#include <array>
#include <algorithm>
#include <cmath>
#include <memory>
#include <numbers>

#if defined(__AVX2__) || (defined(_MSVC_LANG) && defined(__AVX2__))
#include <immintrin.h>
#define WDF_USE_AVX2 1
#else
#define WDF_USE_AVX2 0
#endif

namespace dsp::wdf {

/**
 * @brief Norman Koren Triode Model Parameters (12AX7 / ECC83 default).
 */
struct TriodeKorenParameters {
    float mu = 100.0f;       // Amplification factor
    float Kp = 600.0f;       // Koren parameter Kp
    float Kvb = 300.0f;      // Koren parameter Kvb
    float Kg = 1060.0f;      // Koren parameter Kg (anode current scale)
    float Ex = 1.4f;         // Exponent (approx. 1.4)
    float Rg0 = 1000.0f;     // Grid conduction resistance parameter (Ohms)
    bool useGE12AY7 = false; // Nominal manufacturer curve table instead of Koren law
    bool useGE12AX7 = false; // Explicitly selected per calibrated circuit
};

inline TriodeKorenParameters make12AX7Params() noexcept {
    return TriodeKorenParameters{ 100.0f, 600.0f, 300.0f, 1060.0f, 1.4f, 1000.0f };
}

inline TriodeKorenParameters makeGE12AX7Params() noexcept {
    auto p = make12AX7Params();
    p.useGE12AX7 = true;
    return p;
}

inline TriodeKorenParameters make12AY7Params() noexcept {
    // GE 12AY7 nominal plate curves. Grid conduction remains a declared approximation.
    auto p = TriodeKorenParameters{};
    p.useGE12AY7 = true;
    return p;
}

inline TriodeKorenParameters make12AT7ParallelParams() noexcept {
    // 12AT7 / ECC81 twin-triode parallel (Fender AB763 reverb driver): mu ~ 60, rp ~ 5.5k parallel
    return TriodeKorenParameters{ 60.0f, 400.0f, 300.0f, 425.0f, 1.35f, 500.0f };
}

/**
 * @brief 2D Look-Up Table (256x256) for Triode Anode Current Ia(Vgk, Vpk)
 * with Bilinear Interpolation & AVX2 / SIMD acceleration.
 */
class Triode2DLUT {
public:
    static constexpr size_t NUM_VGK = 256;
    static constexpr size_t NUM_VPK = 256;

    static constexpr float MIN_VGK = -30.0f;
    static constexpr float MAX_VGK = 6.0f;
    static constexpr float MIN_VPK = 0.0f;
    static constexpr float MAX_VPK = 500.0f;

    struct TableData {
        alignas(32) std::array<std::array<float, NUM_VPK>, NUM_VGK> table{};
    };

    static void fillTable(TableData& data, const TriodeKorenParameters& p) noexcept {
        if (p.useGE12AY7) { data.table = ge12ay7::table; return; }
        if (p.useGE12AX7) { data.table = ge12ax7::table; return; }
        const float dVgk = (MAX_VGK - MIN_VGK) / static_cast<float>(NUM_VGK - 1);
        const float dVpk = (MAX_VPK - MIN_VPK) / static_cast<float>(NUM_VPK - 1);
        for (size_t i = 0; i < NUM_VGK; ++i) {
            const float vgk = MIN_VGK + static_cast<float>(i) * dVgk;
            for (size_t j = 0; j < NUM_VPK; ++j) {
                const float vpk = MIN_VPK + static_cast<float>(j) * dVpk;
                data.table[i][j] = computeAnalyticalIa(vgk, vpk, p);
            }
        }
    }

    static const TableData& getSharedTable12AX7() noexcept {
        static const auto s_table = []() {
            auto data = std::make_unique<TableData>();
            const TriodeKorenParameters params = make12AX7Params();
            fillTable(*data, params);
            return data;
        }();
        return *s_table;
    }

    static const TableData& getSharedTable12AY7() noexcept {
        static const auto s_table = []() {
            auto data = std::make_unique<TableData>();
            const TriodeKorenParameters params = make12AY7Params();
            fillTable(*data, params);
            return data;
        }();
        return *s_table;
    }

    static const TableData& getSharedTableGE12AX7() noexcept {
        static const auto data = []() {
            auto t = std::make_unique<TableData>();
            fillTable(*t, makeGE12AX7Params());
            return t;
        }();
        return *data;
    }

    static const TableData& getSharedTable() noexcept {
        return getSharedTable12AX7();
    }

    Triode2DLUT() noexcept
        : params_(make12AX7Params()),
          pTable_(&getSharedTable12AX7())
    {
        initScales();
    }

    explicit Triode2DLUT(const TriodeKorenParameters& params)
        : params_(params)
    {
        const auto p12AX7 = make12AX7Params();
        const auto p12AY7 = make12AY7Params();
        auto isClose = [](const TriodeKorenParameters& a, const TriodeKorenParameters& b) noexcept {
            return a.useGE12AY7 == b.useGE12AY7 && a.useGE12AX7 == b.useGE12AX7 &&
                   std::abs(a.mu - b.mu) < 1e-3f &&
                   std::abs(a.Ex - b.Ex) < 1e-3f &&
                   std::abs(a.Kg - b.Kg) < 1e-1f &&
                   std::abs(a.Kp - b.Kp) < 1e-2f &&
                   std::abs(a.Kvb - b.Kvb) < 1e-1f;
        };

        if (params.useGE12AX7 && !params.useGE12AY7) {
            pTable_ = &getSharedTableGE12AX7();
        } else if (isClose(params, p12AX7)) {
            pTable_ = &getSharedTable12AX7();
        } else if (isClose(params, p12AY7)) {
            pTable_ = &getSharedTable12AY7();
        } else {
            auto custom = std::make_shared<TableData>();
            fillTable(*custom, params);
            ownedTable_ = custom;
            pTable_ = custom.get();
        }

        initScales();
    }

    /**
     * @brief Analytical calculation of Koren 12AX7 anode current Ia(Vgk, Vpk).
     */
    [[nodiscard]] static inline float computeAnalyticalIa(float vgk, float vpk, const TriodeKorenParameters& p) noexcept {
        if (p.useGE12AY7 || p.useGE12AX7) {
            double ia, gm, gp;
            lookupManufacturer(vgk, vpk, p.useGE12AY7 ? ge12ay7::table : ge12ax7::table, ia, gm, gp);
            return static_cast<float>(ia);
        }
        if (vpk <= 0.0f) {
            return 0.0f;
        }

        const float denomVpk = std::sqrt(p.Kvb + vpk * vpk);
        const float argExp = p.Kp * ((1.0f / p.mu) + (vgk / denomVpk));

        // Clamp exponential argument for numerical stability
        float logTerm = 0.0f;
        if (argExp > 30.0f) {
            logTerm = argExp; // ln(1 + e^x) ~ x for large x
        } else if (argExp < -30.0f) {
            logTerm = std::exp(argExp); // ln(1 + e^x) ~ e^x for very negative x
        } else {
            logTerm = std::log(1.0f + std::exp(argExp));
        }

        const float E0 = (vpk / p.Kp) * logTerm;
        if (E0 <= 0.0f) {
            return 0.0f;
        }

        // Norman Koren formulation: Ip = 2 * (E0^Ex) / Kg
        return 2.0f * std::pow(E0, p.Ex) / p.Kg;
    }

    /**
     * @brief Grid current Ig(Vgk) when grid is driven positive (grid conduction / clipping).
     */
    [[nodiscard]] static inline float computeGridCurrent(float vgk, float Rg0) noexcept {
        if (vgk <= 0.0f) {
            return 0.0f;
        }
        // Quadratic grid current onset for smooth, authentic clipping
        return (vgk * vgk) / std::max(Rg0, 10.0f);
    }

    /**
     * @brief Grid dynamic conductance dIg / dVgk.
     */
    [[nodiscard]] static inline float computeGridConductance(float vgk, float Rg0) noexcept {
        if (vgk <= 0.0f) {
            return 0.0f;
        }
        return (2.0f * vgk) / std::max(Rg0, 10.0f);
    }

    /**
     * @brief Bilinear interpolation of Ia(Vgk, Vpk) from 2D table with AVX2/SIMD acceleration.
     */
    [[nodiscard]] inline float lookupIa(float vgk, float vpk) const noexcept {
        if (vgk < MIN_VGK || vgk > MAX_VGK || vpk < MIN_VPK || vpk > MAX_VPK) {
            return computeAnalyticalIa(vgk, vpk, params_);
        }

        const float u = (vgk - MIN_VGK) * invDVgk_;
        const float v = (vpk - MIN_VPK) * invDVpk_;

        const auto i = static_cast<size_t>(std::clamp(std::floor(u), 0.0f, static_cast<float>(NUM_VGK - 2)));
        const auto j = static_cast<size_t>(std::clamp(std::floor(v), 0.0f, static_cast<float>(NUM_VPK - 2)));

        const float fx = u - static_cast<float>(i);
        const float fy = v - static_cast<float>(j);

        const auto& table = pTable_->table;
        const float p00 = table[i][j];
        const float p10 = table[i + 1][j];
        const float p01 = table[i][j + 1];
        const float p11 = table[i + 1][j + 1];

        const float w00 = (1.0f - fx) * (1.0f - fy);
        const float w10 = fx * (1.0f - fy);
        const float w01 = (1.0f - fx) * fy;
        const float w11 = fx * fy;
        return (w00 * p00) + (w10 * p10) + (w01 * p01) + (w11 * p11);
    }

    /**
     * @brief Lookup Ia and analytical derivatives directly from the 2D LUT patch.
     */
    inline void lookupIaAndDerivatives(float vgk, float vpk, float& Ia, float& dIa_dVgk, float& dIa_dVpk) const noexcept {
        if (vgk < MIN_VGK || vgk > MAX_VGK || vpk < MIN_VPK || vpk > MAX_VPK) {
            Ia = computeAnalyticalIa(vgk, vpk, params_);
            constexpr float hG = 0.05f;
            constexpr float hP = 0.5f;
            dIa_dVgk = (computeAnalyticalIa(vgk + hG, vpk, params_) - Ia) / hG;
            dIa_dVpk = (computeAnalyticalIa(vgk, vpk + hP, params_) - Ia) / hP;
            return;
        }

        const float u = (vgk - MIN_VGK) * invDVgk_;
        const float v = (vpk - MIN_VPK) * invDVpk_;

        const auto i = static_cast<size_t>(std::clamp(std::floor(u), 0.0f, static_cast<float>(NUM_VGK - 2)));
        const auto j = static_cast<size_t>(std::clamp(std::floor(v), 0.0f, static_cast<float>(NUM_VPK - 2)));

        const float fx = u - static_cast<float>(i);
        const float fy = v - static_cast<float>(j);

        const auto& table = pTable_->table;
        const float p00 = table[i][j];
        const float p10 = table[i + 1][j];
        const float p01 = table[i][j + 1];
        const float p11 = table[i + 1][j + 1];

        const float oneMinusFx = 1.0f - fx;
        const float oneMinusFy = 1.0f - fy;

        Ia = (oneMinusFx * oneMinusFy * p00) + (fx * oneMinusFy * p10) +
             (oneMinusFx * fy * p01) + (fx * fy * p11);

        dIa_dVgk = (oneMinusFy * (p10 - p00) + fy * (p11 - p01)) * invDVgk_;
        dIa_dVpk = (oneMinusFx * (p01 - p00) + fx * (p11 - p10)) * invDVpk_;
    }

    // Keep interpolation continuous at double precision in coupled Newton solves.
    // Casting the unknowns/current to float can prevent residual convergence and
    // burn the iteration limit even though the stored tube surface is unchanged.
    inline void lookupIaAndDerivativesDouble(double vgk,double vpk,double& ia,double& gm,double& gp) const noexcept {
        if(vgk<MIN_VGK||vgk>MAX_VGK||vpk<MIN_VPK||vpk>MAX_VPK)[[unlikely]]{
            if(vpk<=0){ia=gm=gp=0;return;}
            if(params_.useGE12AY7 || params_.useGE12AX7){lookupManufacturer(vgk,vpk,params_.useGE12AY7 ? ge12ay7::table : ge12ax7::table,ia,gm,gp);return;}
            const auto& p=params_;const double den=std::sqrt(p.Kvb+vpk*vpk);
            const double x=p.Kp*(1./p.mu+vgk/den);
            const double soft=x>30?x:x<-30?std::exp(x):std::log1p(std::exp(x));
            const double sigmoid=x>30?1.:x<-30?std::exp(x):1./(1+std::exp(-x));
            const double e=vpk*soft/p.Kp, factor=2.*p.Ex*std::pow(e,p.Ex-1)/p.Kg;
            ia=2.*std::pow(e,p.Ex)/p.Kg;gm=factor*vpk*sigmoid/den;
            gp=factor*(soft/p.Kp-sigmoid*vgk*vpk*vpk/(den*den*den));return;
        }
        // GE continuation uses these exact double coordinates. The same scales
        // inside the table avoid a nanampere current jump at the outer edges.
        const double invG=invGDouble_,invP=invPDouble_;
        const double u=(vgk-MIN_VGK)*invG,v=(vpk-MIN_VPK)*invP;
        int ii=int(u);if(ii<0)ii=0;else if(ii>int(NUM_VGK-2))ii=int(NUM_VGK-2);
        int jj=int(v);if(jj<0)jj=0;else if(jj>int(NUM_VPK-2))jj=int(NUM_VPK-2);
        const auto i=size_t(ii),j=size_t(jj);
        const double fx=u-i,fy=v-j;
        const auto& t=pTable_->table;
        const double p00=t[i][j],p10=t[i+1][j],p01=t[i][j+1],p11=t[i+1][j+1];
        const double d0=p10-p00,d1=p11-p01,a0=p00+fx*d0,a1=p01+fx*d1;
        ia=a0+fy*(a1-a0);
        gm=(d0+fy*(d1-d0))*invG;
        gp=(a1-a0)*invP;
    }

    inline void lookupIaAndDerivativesCrossDouble(double vgk,double vpk,double& ia,double& gm,double& gp,double& gmp) const noexcept {
        if(vgk<MIN_VGK||vgk>MAX_VGK||vpk<MIN_VPK||vpk>MAX_VPK)[[unlikely]]{
            gmp=0.0;
            lookupIaAndDerivativesDouble(vgk,vpk,ia,gm,gp);
            return;
        }
        const double invG=invGDouble_,invP=invPDouble_;
        const double u=(vgk-MIN_VGK)*invG,v=(vpk-MIN_VPK)*invP;
        int ii=int(u);if(ii<0)ii=0;else if(ii>int(NUM_VGK-2))ii=int(NUM_VGK-2);
        int jj=int(v);if(jj<0)jj=0;else if(jj>int(NUM_VPK-2))jj=int(NUM_VPK-2);
        const auto i=size_t(ii),j=size_t(jj);
        const double fx=u-i,fy=v-j;
        const auto& t=pTable_->table;
        const double p00=t[i][j],p10=t[i+1][j],p01=t[i][j+1],p11=t[i+1][j+1];
        const double d0=p10-p00,d1=p11-p01,a0=p00+fx*d0,a1=p01+fx*d1;
        ia=a0+fy*(a1-a0);
        gm=(d0+fy*(d1-d0))*invG;
        gp=(a1-a0)*invP;
        gmp=(d1-d0)*invGP_;
    }

    [[nodiscard]] inline double lookupIaDouble(double vgk,double vpk) const noexcept {
        if(vgk<MIN_VGK||vgk>MAX_VGK||vpk<MIN_VPK||vpk>MAX_VPK)[[unlikely]]{
            if(vpk<=0)return 0.;
            if(params_.useGE12AY7||params_.useGE12AX7){return lookupManufacturerIa(vgk,vpk,params_.useGE12AY7?ge12ay7::table:ge12ax7::table);}
            const auto& p=params_;const double den=std::sqrt(p.Kvb+vpk*vpk);
            const double x=p.Kp*(1./p.mu+vgk/den);
            const double soft=x>30?x:x<-30?std::exp(x):std::log1p(std::exp(x));
            const double e=vpk*soft/p.Kp;
            return 2.*std::pow(e,p.Ex)/p.Kg;
        }
        const double u=(vgk-MIN_VGK)*invGDouble_,v=(vpk-MIN_VPK)*invPDouble_;
        int ii=int(u);if(ii<0)ii=0;else if(ii>int(NUM_VGK-2))ii=int(NUM_VGK-2);
        int jj=int(v);if(jj<0)jj=0;else if(jj>int(NUM_VPK-2))jj=int(NUM_VPK-2);
        const auto i=size_t(ii),j=size_t(jj);
        const double fx=u-i,fy=v-j;
        const auto& t=pTable_->table;
        const double p00=t[i][j],p10=t[i+1][j],p01=t[i][j+1],p11=t[i+1][j+1];
        const double a0=p00+fx*(p10-p00),a1=p01+fx*(p11-p01);
        return a0+fy*(a1-a0);
    }

private:
    void initScales() noexcept {
        const float dVgk = (MAX_VGK - MIN_VGK) / static_cast<float>(NUM_VGK - 1);
        const float dVpk = (MAX_VPK - MIN_VPK) / static_cast<float>(NUM_VPK - 1);
        invDVgk_ = 1.0f / dVgk;
        invDVpk_ = 1.0f / dVpk;
        const bool manufacturer = params_.useGE12AY7 || params_.useGE12AX7;
        invGDouble_ = manufacturer ? double(NUM_VGK - 1) / (MAX_VGK - MIN_VGK) : double(invDVgk_);
        invPDouble_ = manufacturer ? double(NUM_VPK - 1) / (MAX_VPK - MIN_VPK) : double(invDVpk_);
        invGP_ = invGDouble_ * invPDouble_;
    }
    static double lookupManufacturerIa(double vg,double vp,
        const std::array<std::array<float,NUM_VPK>,NUM_VGK>& t) noexcept {
        if(vp<=0||vg<MIN_VGK)return 0.;
        constexpr double ug=double(NUM_VGK-1)/(MAX_VGK-MIN_VGK);
        constexpr double up=double(NUM_VPK-1)/(MAX_VPK-MIN_VPK);
        const double u=(vg-MIN_VGK)*ug,v=vp*up;
        const auto i=size_t(std::clamp(std::floor(u),0.,double(NUM_VGK-2)));
        const auto j=size_t(std::clamp(std::floor(v),0.,double(NUM_VPK-2)));
        const double x=u-i,y=v-j;
        const double a=t[i][j],b=t[i+1][j],c=t[i][j+1],d=t[i+1][j+1];
        const double ia=(1-x)*(1-y)*a+x*(1-y)*b+(1-x)*y*c+x*y*d;
        return ia<=0?0.:ia;
    }
    // Same calibrated surface for nominal lookups and out-of-range continuation.
    // Linear edge continuation is an explicit approximation outside the GE plot;
    // it never falls back to the uncalibrated Koren law.
    static void lookupManufacturer(double vg,double vp,
        const std::array<std::array<float,NUM_VPK>,NUM_VGK>& t,
        double& ia,double& gm,double& gp) noexcept {
        if(vp<=0 || vg<MIN_VGK){ia=gm=gp=0;return;}
        constexpr double ug=double(NUM_VGK-1)/(MAX_VGK-MIN_VGK);
        constexpr double up=double(NUM_VPK-1)/(MAX_VPK-MIN_VPK);
        const double u=(vg-MIN_VGK)*ug,v=vp*up;
        const auto i=size_t(std::clamp(std::floor(u),0.,double(NUM_VGK-2)));
        const auto j=size_t(std::clamp(std::floor(v),0.,double(NUM_VPK-2)));
        const double x=u-i,y=v-j;
        const double a=t[i][j],b=t[i+1][j],c=t[i][j+1],d=t[i+1][j+1];
        ia=(1-x)*(1-y)*a+x*(1-y)*b+(1-x)*y*c+x*y*d;
        gm=((1-y)*(b-a)+y*(d-c))*ug;
        gp=((1-x)*(c-a)+x*(d-b))*up;
        if(ia<=0){ia=gm=gp=0;}
    }
    TriodeKorenParameters params_{};
    std::shared_ptr<const TableData> ownedTable_;
    const TableData* pTable_ = nullptr;
    float invDVgk_ = 1.0f;
    float invDVpk_ = 1.0f;
    double invGDouble_ = 1.0;
    double invPDouble_ = 1.0;
    double invGP_ = 1.0;
};

/**
 * @brief Complete 12AX7 Triode Preamplifier Stage (Kathoden-Basis-Schaltung)
 * 
 * Circuit topology:
 *  - Grid (G): Driven by input signal Vin through grid resistor Rg.
 *  - Cathode (K): Biased by Rk || Ck parallel network to ground.
 *  - Plate (A / P): Plate load resistor Ra connected to B+ (Vb).
 *  - Output: AC-coupled via Cout and load resistor RL.
 * 
 * Wave equations & non-linear multi-port Newton-Raphson solver:
 *   vg = ag - Rg * Ig(Vgk)
 *   vp = ap - Ra * Ia(Vgk, Vpk)
 *   vk = ak + Rk * (Ia(Vgk, Vpk) + Ig(Vgk))
 * 
 * Model Boundary Notice:
 *   - The next-stage load resistor RL is modeled in the linear output AC coupling filter
 *     H(s) = s * RL * Cout / (1 + s * ((Ra || rp) + RL) * Cout).
 *   - Anode non-linear solver operates with the internal plate load Ra; dynamic AC load loading
 *     from RL is transferred through the output highpass rather than back-coupling into the 2D solver.
 */
class TriodeStage {
public:
    TriodeStage(float Ra = 100000.0f,     // 100 kOhm plate resistor
                float Rk = 1500.0f,       // 1.5 kOhm cathode resistor
                float Ck = 22.0e-6f,      // 22 uF cathode bypass capacitor
                float Rg = 68000.0f,      // 68 kOhm grid stopper
                float Vb = 250.0f,        // 250 V plate supply (B+)
                float Cout = 22.0e-9f,    // 22 nF output coupling capacitor
                float RL = 1000000.0f,    // 1 MOhm next stage load
                const TriodeKorenParameters& params = TriodeKorenParameters{},
                float Rdc = -1.0f)        // Optional DC plate load resistance (e.g. transformer primary Rdc ~ 1.5k)
        : Ra_val_(Ra), Rk_val_(Rk), Ck_val_(Ck), Rg_val_(Rg), Vb_(Vb),
          Cout_val_(Cout), RL_val_(RL),
          params_(params),
          lut_(params),
          Rdc_val_(Rdc)
    {
        updateCircuit();
    }

    void prepare(double sampleRate) noexcept {
        sampleRate_ = sampleRate;
        updateCircuit();
        reset();
    }

    void reset() noexcept {
        cathodeC_.reset();
        cathodeAdaptor_.reset();

        updateOperatingPoint();

        ia_ = ia0_;
        vk_ = Rk_val_ * ia_;
        vp_ = vp0_;
        vgk_ = -vk_;
        vpk_ = vp_ - vk_;
        vg_ = 0.0f;
        ig_ = 0.0f;

        // Pre-charge cathode and AC coupling states to exact DC operating point equilibrium
        cathodeC_.incident(vk_);
        // The coupling high-pass runs on (vp - vpRef_) rather than on the raw
        // ~150-300 V plate voltage. For a constant vpRef_ this is the same
        // linear filter (a high-pass removes the offset), but the recursion no
        // longer carries a large DC term: in float, a pole this close to z = 1
        // (more so at 4x rate) otherwise accumulates the rounding of the plate
        // DC (~1.5e-5 V per sample) into ~1e-4 V of low-frequency noise.
        vpRef_ = vp_;
        hpS1_ = 0.0f;
        lastPlateAC_ = 0.0f;
    }

    /**
     * @brief Process a single input sample (Vin in Volts, e.g. -2V .. +2V).
     * @return Output AC voltage in Volts.
     */
    [[nodiscard]] float processSample(float vin) noexcept {
        // 1. Upstream incident waves from linear subtrees
        // Grid incident wave
        const float ag = vin;
        const float Rg = Rg_val_;

        // Plate incident wave (Resistive voltage source ap with AC plate resistance Ra)
        const float ap = (Rdc_val_ > 0.0f) ? ap_ : Vb_;
        const float Ra = Ra_val_;

        // Cathode sub-tree incident wave (Parallel Rk || Ck)
        const float ak = cathodeAdaptor_.reflected();
        const float Rk = cathodeAdaptor_.getR();

        // 2. Solve 2D non-linear system for (Vgk, Vpk) via 2x2 Newton-Raphson
        // Initial guess from previous sample
        float Vgk = vgk_;
        float Vpk = vpk_;

        for (int iter = 0; iter < 4; ++iter) {
            float Ia = 0.0f, dIa_dVgk = 0.0f, dIa_dVpk = 0.0f;
            lut_.lookupIaAndDerivatives(Vgk, Vpk, Ia, dIa_dVgk, dIa_dVpk);

            const float Ig = Triode2DLUT::computeGridCurrent(Vgk, params_.Rg0);
            const float dIg_dVgk = Triode2DLUT::computeGridConductance(Vgk, params_.Rg0);

            // Residual equations:
            // F1: Vgk + (Rg + Rk)*Ig + Rk*Ia - (ag - ak) = 0
            // F2: Vpk + (Ra + Rk)*Ia + Rk*Ig - (ap - ak) = 0
            const float F1 = Vgk + (Rg + Rk) * Ig + Rk * Ia - (ag - ak);
            const float F2 = Vpk + (Ra + Rk) * Ia + Rk * Ig - (ap - ak);

            // Never accept the warm start unchanged: always take at least one
            // Newton correction. With the loose residual tolerance below, a
            // pure residual test at iter 0 lets the solution stick to the
            // previous sample whenever the per-sample change is small (high
            // oversampled rates, quiet input). The resulting dead-band error
            // (up to ~1e-4 V at the grid, amplified by the stage gain) is
            // history dependent and shows up as broadband non-harmonic noise
            // (JCM800 High Gain spikes at 2-2.7 kHz, issue #6).
            if (iter > 0 && std::abs(F1) < 1.0e-4f && std::abs(F2) < 1.0e-3f) {
                break;
            }

            // Jacobian matrix elements:
            const float J11 = 1.0f + (Rg + Rk) * dIg_dVgk + Rk * dIa_dVgk;
            const float J12 = Rk * dIa_dVpk;
            const float J21 = (Ra + Rk) * dIa_dVgk + Rk * dIg_dVgk;
            const float J22 = 1.0f + (Ra + Rk) * dIa_dVpk;

            const float det = J11 * J22 - J12 * J21;
            const float invDet = (std::abs(det) > 1.0e-12f) ? (1.0f / det) : 1.0f;

            // Newton step: delta = - J^(-1) * F
            const float dVgk = -(J22 * F1 - J12 * F2) * invDet;
            const float dVpk = -(-J21 * F1 + J11 * F2) * invDet;

            Vgk += std::clamp(dVgk, -5.0f, 5.0f);
            Vpk += std::clamp(dVpk, -20.0f, 20.0f);

            if (std::abs(dVgk) < 5.0e-5f && std::abs(dVpk) < 5.0e-4f) {
                break;
            }
        }

        // Store solved voltages and currents evaluated at final (Vgk, Vpk)
        vgk_ = Vgk;
        vpk_ = Vpk;
        ia_ = lut_.lookupIa(Vgk, Vpk);
        ig_ = Triode2DLUT::computeGridCurrent(Vgk, params_.Rg0);

        vg_ = ag - Rg * ig_;
        vp_ = ap - Ra * ia_;
        vk_ = ak + Rk * (ia_ + ig_);

        // 3. Propagate reflected wave back into cathode sub-tree
        const float bk = 2.0f * vk_ - ak;
        cathodeAdaptor_.incident(bk);

        // 4. Output AC coupling filter (Direct Form II Transposed 1-pole highpass)
        // H(s) = s * RL * Cout / (1 + s * (Ra_parallel_rp + RL) * Cout)
        const float vpAC = vp_ - vpRef_;
        const float vOut = hpB0_ * vpAC + hpS1_;
        hpS1_ = -hpB0_ * vpAC - hpA1_ * vOut;
        lastPlateAC_ = vOut;

        return vOut;
    }

    struct OperatingPoint {
        float Vgk = 0.0f;
        float Vpk = 0.0f;
        float vk = 0.0f;
        float vp = 0.0f;
        float Ia = 0.0f;
        float Ig = 0.0f;
        float dIg_dVs = 0.0f;
    };

    /**
     * @brief Solves non-linear triode port response for a candidate grid voltage without advancing state.
     * Evaluates exact simultaneous cathode & plate equilibrium for Newton-Raphson outer loop.
     */
    [[nodiscard]] inline OperatingPoint solveOperatingPointForGridVoltage(float vin, float customRg = 0.0f) noexcept {
        const float ag = vin;
        const float Rg = customRg;

        const float ap = (Rdc_val_ > 0.0f) ? ap_ : Vb_;
        const float Ra = Ra_val_;

        const float ak = cathodeAdaptor_.reflected();
        const float Rk = cathodeAdaptor_.getR();

        float Vgk = vgk_;
        float Vpk = vpk_;

        float dIg_dVgk_final = 0.0f;
        float J22_final = 1.0f;
        float invDet_final = 1.0f;

        for (int iter = 0; iter < 10; ++iter) {
            float Ia = 0.0f, dIa_dVgk = 0.0f, dIa_dVpk = 0.0f;
            // Outside the table the float lookup differentiates the Koren law
            // by three analytic evaluations; the double path returns the same
            // law with analytic derivatives in one evaluation.
            if (Vgk < Triode2DLUT::MIN_VGK || Vgk > Triode2DLUT::MAX_VGK ||
                Vpk < Triode2DLUT::MIN_VPK || Vpk > Triode2DLUT::MAX_VPK) {
                double ia = 0.0, gm = 0.0, gp = 0.0;
                lut_.lookupIaAndDerivativesDouble(Vgk, Vpk, ia, gm, gp);
                Ia = static_cast<float>(ia); dIa_dVgk = static_cast<float>(gm); dIa_dVpk = static_cast<float>(gp);
            } else {
                lut_.lookupIaAndDerivatives(Vgk, Vpk, Ia, dIa_dVgk, dIa_dVpk);
            }

            const float Ig = Triode2DLUT::computeGridCurrent(Vgk, params_.Rg0);
            const float dIg_dVgk = Triode2DLUT::computeGridConductance(Vgk, params_.Rg0);

            const float F1 = Vgk + (Rg + Rk) * Ig + Rk * Ia - (ag - ak);
            const float F2 = Vpk + (Ra + Rk) * Ia + Rk * Ig - (ap - ak);

            const float J11 = 1.0f + (Rg + Rk) * dIg_dVgk + Rk * dIa_dVgk;
            const float J12 = Rk * dIa_dVpk;
            const float J21 = (Ra + Rk) * dIa_dVgk + Rk * dIg_dVgk;
            const float J22 = 1.0f + (Ra + Rk) * dIa_dVpk;

            const float det = J11 * J22 - J12 * J21;
            const float invDet = (std::abs(det) > 1.0e-12f) ? (1.0f / det) : 1.0f;

            dIg_dVgk_final = dIg_dVgk;
            J22_final = J22;
            invDet_final = invDet;

            if (std::abs(F1) < 1.0e-8f && std::abs(F2) < 1.0e-6f) {
                break;
            }

            const float dVgk = -(J22 * F1 - J12 * F2) * invDet;
            const float dVpk = -(-J21 * F1 + J11 * F2) * invDet;

            Vgk += std::clamp(dVgk, -5.0f, 5.0f);
            Vpk += std::clamp(dVpk, -20.0f, 20.0f);

            // Stop once both steps are at float resolution (4 ulp of the
            // voltages); the former absolute 1e-8/1e-7 V limits lie below
            // float resolution and made every call run all 10 iterations.
            if (std::abs(dVgk) <= 4.8e-7f * std::max(1.0f, std::abs(Vgk)) &&
                std::abs(dVpk) <= 4.8e-7f * std::max(1.0f, std::abs(Vpk))) {
                break;
            }
        }

        const float Ia = lut_.lookupIa(Vgk, Vpk);
        const float Ig = Triode2DLUT::computeGridCurrent(Vgk, params_.Rg0);
        const float vp = ap - Ra * Ia;
        const float vk = (customRg <= 0.0f) ? (vin - Vgk) : (ak + Rk * (Ia + Ig));
        const float dIg_dVs = dIg_dVgk_final * J22_final * invDet_final;

        return OperatingPoint{ Vgk, Vpk, vk, vp, Ia, Ig, dIg_dVs };
    }

    /**
     * @brief Commits converged operating point and advances internal WDF filter states exactly once.
     */
    inline float commitOperatingPoint(const OperatingPoint& op, float vin, float customRg = 0.0f) noexcept {
        vgk_ = op.Vgk;
        vpk_ = op.Vpk;
        ia_  = op.Ia;
        ig_  = op.Ig;
        vg_  = vin - customRg * op.Ig;
        vp_  = op.vp;
        vk_  = op.vk;

        const float ak = cathodeAdaptor_.reflected();
        const float bk = 2.0f * vk_ - ak;
        cathodeAdaptor_.incident(bk);

        const float vpAC = vp_ - vpRef_;
        const float vOut = hpB0_ * vpAC + hpS1_;
        hpS1_ = -hpB0_ * vpAC - hpA1_ * vOut;
        lastPlateAC_ = vOut;
        return vOut;
    }

    // --- Parameter Modifiers ---

    void setSupplyVoltage(float Vb) noexcept {
        Vb_ = std::max(Vb, 10.0f);
        updateCircuit();
    }

    /**
     * @brief Per-sample plate supply (sag/ripple) without recomputing the
     * quiescent reference used for the AC output. Only for Rdc <= 0 stages.
     */
    inline void setPlateSupplyDynamic(float Vb) noexcept { Vb_ = Vb; }
    [[nodiscard]] inline float getPlateSupply() const noexcept { return Vb_; }

    void setPlateResistor(float Ra) noexcept {
        Ra_val_ = std::max(Ra, 100.0f);
        updateCircuit();
    }

    void setCathodeResistor(float Rk) noexcept {
        Rk_val_ = std::max(Rk, 10.0f);
        updateCircuit();
    }

    void setCathodeCapacitor(float Ck) noexcept {
        Ck_val_ = std::max(Ck, 1.0e-9f);
        updateCircuit();
    }

    void setCouplingCapacitor(float Cout) noexcept {
        Cout_val_ = std::max(Cout, 1.0e-12f);
        updateCircuit();
    }

    void setLoadResistor(float RL) noexcept {
        RL_val_ = std::max(RL, 100.0f);
        updateCircuit();
    }

    void setDCPlateResistor(float Rdc) noexcept {
        Rdc_val_ = Rdc;
        updateCircuit();
    }

    inline void setDynamicPlateLoad(float ap, float Ra) noexcept {
        ap_ = ap;
        Ra_val_ = Ra;
    }

    // --- State & Diagnostic Accessors ---

    [[nodiscard]] inline float getVgk() const noexcept { return vgk_; }
    [[nodiscard]] inline float getVpk() const noexcept { return vpk_; }
    [[nodiscard]] inline float getPlateVoltage() const noexcept { return vp_; }
    [[nodiscard]] inline float getDCPlateVoltage() const noexcept { return vp0_; }
    [[nodiscard]] inline float getDCAnodeCurrent() const noexcept { return ia0_; }
    [[nodiscard]] inline float getDCPlateResistor() const noexcept { return Rdc_val_; }
    [[nodiscard]] inline float getPlateVoltageAC() const noexcept { return vp_ - vp0_; }
    [[nodiscard]] inline float getCathodeVoltage() const noexcept { return vk_; }
    [[nodiscard]] inline float getGridVoltage() const noexcept { return vg_; }
    [[nodiscard]] inline float getAnodeCurrent() const noexcept { return ia_; }
    [[nodiscard]] inline float getGridCurrent() const noexcept { return ig_; }
    [[nodiscard]] inline float getLastPlateAC() const noexcept { return lastPlateAC_; }

private:
    inline void updateCircuit() noexcept {
        cathodeR_.setResistance(Rk_val_);
        cathodeC_.setCapacitance(Ck_val_);
        cathodeC_.prepare(sampleRate_);
        cathodeAdaptor_.connect(cathodeR_, cathodeC_);
        cathodeAdaptor_.prepare(sampleRate_);

        updateOperatingPoint();
        updateHighpassFilter();
    }

    inline void updateOperatingPoint() noexcept {
        const float Rdc = (Rdc_val_ > 0.0f) ? Rdc_val_ : Ra_val_;
        float Ia = 0.001f;
        for (int iter = 0; iter < 8; ++iter) {
            const float Vgk = -Rk_val_ * Ia;
            const float Vpk = Vb_ - (Rdc + Rk_val_) * Ia;
            float Ia_eval = 0.0f, dIa_dVgk = 0.0f, dIa_dVpk = 0.0f;
            lut_.lookupIaAndDerivatives(Vgk, Vpk, Ia_eval, dIa_dVgk, dIa_dVpk);

            const float F = Ia - Ia_eval;
            const float dF = 1.0f + Rk_val_ * dIa_dVgk + (Rdc + Rk_val_) * dIa_dVpk;
            const float step = (std::abs(dF) > 1.0e-6f) ? (F / dF) : 0.0f;
            Ia -= std::clamp(step, -0.001f, 0.001f);
            if (std::abs(step) < 1.0e-7f) break;
        }

        ia0_ = Ia;
        vp0_ = Vb_ - Rdc * ia0_;
        ap_ = (Rdc_val_ > 0.0f) ? (vp0_ + Ra_val_ * ia0_) : Vb_;
    }

    inline void updateHighpassFilter() noexcept {
        const float rp = (params_.mu < 60.0f) ? 25000.0f : 62500.0f; // 12AY7 ~25k, 12AX7 ~62.5k internal plate resistance
        const float ra_parallel_rp = (Ra_val_ * rp) / (Ra_val_ + rp);
        const float Req = ra_parallel_rp + RL_val_;
        const double rate = (sampleRate_ > 1000.0) ? sampleRate_ : 48000.0;
        const double K = 2.0 * rate;
        const double alpha = K * static_cast<double>(Req) * static_cast<double>(Cout_val_);
        const double beta = K * static_cast<double>(RL_val_) * static_cast<double>(Cout_val_);
        const double a0 = 1.0 + alpha;
        const double invA0 = (std::abs(a0) > 1.0e-12) ? (1.0 / a0) : 1.0;

        hpB0_ = static_cast<float>(beta * invA0);
        hpA1_ = static_cast<float>((1.0 - alpha) * invA0);
    }

    double sampleRate_ = 48000.0;
    float Ra_val_ = 100000.0f;
    float Rk_val_ = 1500.0f;
    float Ck_val_ = 22.0e-6f;
    float Rg_val_ = 68000.0f;
    float Vb_ = 250.0f;
    float Cout_val_ = 22.0e-9f;
    float RL_val_ = 1000000.0f;

    TriodeKorenParameters params_{};
    Triode2DLUT lut_;

    // Cathode WDF components
    Resistor cathodeR_{1500.0f};
    Capacitor cathodeC_{22.0e-6f, 48000.0};
    ParallelAdaptor cathodeAdaptor_{cathodeR_, cathodeC_};

    // Output AC coupling 1-pole highpass filter (DF2T)
    float hpB0_ = 1.0f;
    float hpA1_ = 0.0f;
    float hpS1_ = 0.0f;
    float vpRef_ = 0.0f;   // fixed plate reference of the coupling high-pass, set in reset()

    // Dynamic operating state
    float vgk_ = -1.5f;
    float vpk_ = 150.0f;
    float vk_ = 1.5f;
    float vp_ = 151.5f;
    float vp0_ = 151.5f;
    float vg_ = 0.0f;
    float ia_ = 0.001f;
    float ia0_ = 0.001f;
    float ig_ = 0.0f;
    float ap_ = 250.0f;
    float Rdc_val_ = -1.0f;
    float lastPlateAC_ = 0.0f;
};

} // namespace dsp::wdf
