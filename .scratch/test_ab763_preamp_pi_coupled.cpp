#include "dsp/wdf/Triode12AX7.h"
#include <iostream>
#include <iomanip>
#include <cmath>
#include <vector>
#include <array>
#include <string>
#include <algorithm>
#include <limits>

namespace dsp::circuits::coupled_candidate {

// 12AT7 Koren Single Section Parameters
inline wdf::TriodeKorenParameters make12AT7SingleParams() noexcept {
    return wdf::TriodeKorenParameters{ 60.0f, 400.0f, 300.0f, 850.0f, 1.35f, 1000.0f };
}

inline double computeAnalyticalIa(double vgk, double vpk, const wdf::TriodeKorenParameters& p) noexcept {
    if (vpk <= 0.0) return 0.0;
    const double denomVpk = std::sqrt(p.Kvb + vpk * vpk);
    const double argExp = p.Kp * ((1.0 / p.mu) + (vgk / denomVpk));

    double logTerm = 0.0;
    if (argExp > 30.0) {
        logTerm = argExp;
    } else if (argExp < -30.0) {
        logTerm = std::exp(argExp);
    } else {
        logTerm = std::log(1.0 + std::exp(argExp));
    }

    const double E0 = (vpk / p.Kp) * logTerm;
    if (E0 <= 0.0) return 0.0;
    return 2.0 * std::pow(E0, p.Ex) / p.Kg;
}


inline void computeAnalyticalIaWithDerivatives(double vgk, double vpk, const wdf::TriodeKorenParameters& p,
                                              double& Ia, double& dIa_dvgk, double& dIa_dvpk) noexcept {
    Ia = 0.0; dIa_dvgk = 0.0; dIa_dvpk = 0.0;
    if (vpk <= 0.0) return;

    const double denomVpk2 = p.Kvb + vpk * vpk;
    const double denomVpk = std::sqrt(denomVpk2);
    const double argExp = p.Kp * ((1.0 / p.mu) + (vgk / denomVpk));

    double logTerm = 0.0;
    double S = 0.0;
    if (argExp > 30.0) {
        logTerm = argExp;
        S = 1.0;
    } else if (argExp < -30.0) {
        const double exp_val = std::exp(argExp);
        logTerm = exp_val;
        S = exp_val;
    } else {
        const double exp_val = std::exp(argExp);
        logTerm = std::log(1.0 + exp_val);
        S = exp_val / (1.0 + exp_val);
    }

    const double E0 = (vpk / p.Kp) * logTerm;
    if (E0 <= 0.0) return;

    Ia = 2.0 * std::pow(E0, p.Ex) / p.Kg;
    const double dIa_dE0 = p.Ex * Ia / E0;

    const double dE0_dvgk = (vpk / denomVpk) * S;
    const double dE0_dvpk = (logTerm / p.Kp) - (vpk * vpk * vgk * S) / (denomVpk2 * denomVpk);

    dIa_dvgk = dIa_dE0 * dE0_dvgk;
    dIa_dvpk = dIa_dE0 * dE0_dvpk;
}

inline double computeGridCurrent(double vgk, double Rg0) noexcept {
    if (vgk <= 0.0) return 0.0;
    return (vgk * vgk) / std::max(Rg0, 10.0);
}

/**
 * @brief 6V6 Control Grid Conduction Model (Grid Pin G and Bias Node B with 1.5k Grid Stopper)
 * 
 * Model Declaration, Source Data & Boundaries:
 * - Primary Datasheet Curves for Positive Grid Conduction:
 *   GE ET-T914 (March 1955), PDF p. 3, bottom diagram "AVERAGE PLATE CHARACTERISTICS":
 *   Contains measured grid number 1 current curves Ic1 at Ec2 = 250 V for Ec1 = +5 V, +10 V, +15 V as a function of Va.
 *   Verified manual reading coordinates (from ge-readings.csv and enlarged diagram ge-lower-detail-3.png):
 *     - Va = 250 V (Plateau):
 *       Ec1 = +5.0 V:  Ic1 = 2.5 mA (+/- 0.5 mA)
 *       Ec1 = +10.0 V: Ic1 = 7.5 mA (+/- 1.0 mA)
 *       Ec1 = +15.0 V: Ic1 = 10.5 mA (+/- 1.0 mA)
 *     - Va = 0 V (Anode cutoff, left axis intercept):
 *       Ec1 = +5.0 V:  Ic1 = 11.5 mA (+/- 1.0 mA) [curve start 11-12 mA]
 *       Ec1 = +10.0 V: Ic1 = 23.5 mA (+/- 1.5 mA) [curve start 23-24 mA]
 *       Ec1 = +15.0 V: Ic1 = 31.0 mA (+/- 2.0 mA) [curve start ~31 mA]
 * - Calibrated Piecewise Monotonic Interpolation Model:
 *   Rather than forcing an unphysical quadratic law that diverges at high positive voltages (+114% at 15V),
 *   this model directly interpolates the measured curves monotonically between nodes:
 *     (0 V, 0 mA) -> (+5 V, i5) -> (+10 V, i10) -> (+15 V, i15)
 *   where i5, i10, i15 smoothly depend on Va via the tube's continuous physical knee transition fk(Va):
 *     fk(Va) = v_norm / sqrt(1 + v_norm^2), v_norm = max(Va, 0) / V_knee
 *     i_k(Va) = fk(Va) * i_plat + (1 - fk(Va)) * i_zero
 * - Circuit Equations between Bias Node B and Control Grid Pin G (grounded cathode, Vk = 0):
 *   1. Pin G KCL: (Vb - Vg) / Rg - Ig(Vg, Va) = 0  =>  Vb = Vg + Rg * Ig(Vg, Va).
 *   2. Since Ig(Vg, Va) is strictly monotonic with Vg, Vb(Vg) is strictly monotonic with Vg.
 *      The breakpoints Vb_k = Vg_k + Rg * Ig_k allow an EXACT, CLOSED-FORM, zero-iteration solution
 *      for Vg, Ig, and dynamic conductance dIg / dVb across all operating regimes.
 * - Remaining Model Boundaries Disclosed:
 *   1. Sub-threshold regime (0 < Vg < 5 V) is monotonically interpolated with initial slope i5/5.0.
 *   2. Extrapolation: GE primary curves were recorded at Vg2 = 250 V; Deluxe AB763 screen operates at ~ 415 V.
 */
struct GridConductionResult {
    double Vg = 0.0;      // Control grid pin voltage (Volts)
    double Ig = 0.0;      // Grid conduction current (Amperes)
    double dIg_dVb = 0.0; // Dynamic conductance dIg / dVb (Siemens)
};

inline double evaluate6V6GridCurrent(double Vg, double Va = 250.0, double V_knee = 21.0) noexcept {
    if (Vg <= 0.0) return 0.0;

    const double v_norm = std::max(Va, 0.0) / std::max(V_knee, 1.0);
    const double fk = v_norm / std::sqrt(1.0 + v_norm * v_norm);

    const double i5  = fk * 0.0025 + (1.0 - fk) * 0.0115;
    const double i10 = fk * 0.0075 + (1.0 - fk) * 0.0235;
    const double i15 = fk * 0.0105 + (1.0 - fk) * 0.0310;

    if (Vg <= 5.0) {
        return (i5 / 5.0) * Vg;
    } else if (Vg <= 10.0) {
        return i5 + ((i10 - i5) / 5.0) * (Vg - 5.0);
    } else if (Vg <= 15.0) {
        return i10 + ((i15 - i10) / 5.0) * (Vg - 10.0);
    } else {
        return i15 + ((i15 - i10) / 5.0) * (Vg - 15.0);
    }
}

inline GridConductionResult solve6V6GridConduction(double Vb, double Rg = 1500.0, double Va = 250.0, double V_knee = 21.0) noexcept {
    if (Vb <= 0.0) {
        return { Vb, 0.0, 0.0 };
    }

    const double v_norm = std::max(Va, 0.0) / std::max(V_knee, 1.0);
    const double fk = v_norm / std::sqrt(1.0 + v_norm * v_norm);

    const double i5  = fk * 0.0025 + (1.0 - fk) * 0.0115;
    const double i10 = fk * 0.0075 + (1.0 - fk) * 0.0235;
    const double i15 = fk * 0.0105 + (1.0 - fk) * 0.0310;

    const double m0 = i5 / 5.0;
    const double m1 = (i10 - i5) / 5.0;
    const double m2 = (i15 - i10) / 5.0;
    const double m3 = m2;

    const double vb1 = 5.0  + Rg * i5;
    const double vb2 = 10.0 + Rg * i10;
    const double vb3 = 15.0 + Rg * i15;

    double Vg = 0.0;
    double m = 0.0;
    if (Vb <= vb1) {
        Vg = Vb / (1.0 + Rg * m0);
        m = m0;
    } else if (Vb <= vb2) {
        Vg = 5.0 + (Vb - vb1) / (1.0 + Rg * m1);
        m = m1;
    } else if (Vb <= vb3) {
        Vg = 10.0 + (Vb - vb2) / (1.0 + Rg * m2);
        m = m2;
    } else {
        Vg = 15.0 + (Vb - vb3) / (1.0 + Rg * m3);
        m = m3;
    }

    const double Ig = (Vb - Vg) / std::max(Rg, 10.0);
    const double dIg_dVb = m / (1.0 + Rg * m);
    return { Vg, Ig, dIg_dVb };
}

inline GridConductionResult solve6V6GridConductionQuadratic(double Vb, double Rg = 1500.0, double K = 0.0001) noexcept {
    if (Vb <= 0.0) {
        return { Vb, 0.0, 0.0 };
    }
    const double a = Rg * K;
    const double disc = 1.0 + 4.0 * a * Vb;
    const double sqrt_disc = std::sqrt(std::max(disc, 1.0));
    const double Vg = (sqrt_disc - 1.0) / (2.0 * a);
    const double Ig = (Vb - Vg) / std::max(Rg, 10.0);
    const double dVg_dVb = 1.0 / (1.0 + 2.0 * a * Vg);
    const double dIg_dVb = (2.0 * K * Vg) * dVg_dVb;
    return { Vg, Ig, dIg_dVb };
}


/**
 * @brief 6V6GT Beam Power Tetrode Anode and Screen Grid Characteristic Model.
 * 
 * Model Formulation & Origin:
 * - Phenomenological Beam Tetrode space-charge formulation based on Koren (2003) / Reefman (2012):
 *   Effective space-charge potential:
 *     E1 = (Vg2k / Kp) * ln(1 + exp(Kp * (1/mu + Vg1k / Vg2k)))
 *   Total space-charge current:
 *     Ispace = E1^Ex / Kg1
 *   Smooth algebraic knee transition (virtual cathode breakdown at low Vpk):
 *     v_norm = Vpk / V_knee
 *     f_knee = v_norm / sqrt(1 + v_norm^2)
 *   Phenomenological current partition between Anode and Screen Grid:
 *     NOTE: The equations `Ia = (1 - alpha0) * Ispace * f_knee` and `Ig2 = Ispace - Ia`
 *     represent our own phenomenological engineering approximation (not a textbook Koren/RCA equation).
 *     Guarantees exact charge conservation Ispace = Ia + Ig2.
 *     As Vpk -> 0, Ia -> 0 and Ig2 -> Ispace (screen current takeoff below knee).
 *     As Vpk >> V_knee, Ia -> (1 - alpha0) * Ispace and Ig2 -> alpha0 * Ispace.
 *   Physical Cathode Current Note:
 *     In Class AB1/A1 with Vg1k <= 0 (no grid current), total cathode current Ik = Ia + Ig2 = Ispace.
 *     When control grid conducts (Vg1k > 0, Ig1 > 0), grid current enters the cathode:
 *     Ik_total = Ia + Ig2 + Ig1.
 * 
 * Parameter fit against published manufacturer references:
 *   mu = 9.85, Kp = 70.0, Ex = 1.33, Kg1 = 650.0, V_knee = 21.0 V, alpha0 = 0.068.
 *   Calibrated against:
 *     - RCA-HB3 6V6GTA p. 2: Class A1 (250V/250V/-12.5V: Ia=45mA, Ig2=4.5mA; 180V/180V/-8.5V: Ia=29mA, Ig2=3.0mA)
 *     - RCA-HB3 6V6GTA p. 3: Class AB1 Push-Pull (285V/285V/-19V, table lists 70mA/4mA for 2 tubes -> Ia=35mA, Ig2=2.0mA per tube)
 *     - GE ET-T914 p. 3: Knee curve (40V/250V/0V: Ia=87+/-5mA, Ig2=18+/-3mA)
 *   Independently verified against:
 *     - RCA-HB3 6V6GTA p. 2: Class A1 (315V/225V/-13V: Ia=34mA, Ig2=2.2mA)
 *     - GE ET-T914 p. 3: Plateau curve (250V/250V/0V: Ia=95+/-5mA, Ig2=6.5+/-1mA)
 *   Disclosed model boundaries:
 *   1. Class AB1/A1 domain (Vg1k <= 0) is well grounded; positive grid Vg1k > 0 is calibrated at +5V plateau.
 *   2. Output transformer and dynamic power supply are excluded from this component step.
 */
struct Tube6V6Params {
    double mu = 9.85;
    double Kp = 70.0;
    double Ex = 1.33;
    double Kg1 = 650.0;
    double V_knee = 21.0;
    double alpha0 = 0.068;
};

struct Tube6V6Currents {
    double Ia = 0.0;
    double Ig2 = 0.0;
    double Ik = 0.0;
    double dIk_dVg2 = 0.0;
    double dIg2_dVg2 = 0.0;
};

inline Tube6V6Currents compute6V6CurrentsFast(double Vg1k, double Vpk, double Vg2k, double f_knee, const Tube6V6Params& p = Tube6V6Params{}) noexcept {
    if (Vg2k <= 0.0) {
        return { 0.0, 0.0, 0.0, 0.0 };
    }

    const double arg = p.Kp * ((1.0 / p.mu) + (Vg1k / Vg2k));
    double logTerm = 0.0;
    double dlogTerm_darg = 0.0;

    if (arg > 35.0) {
        logTerm = arg;
        dlogTerm_darg = 1.0;
    } else if (arg < -35.0) {
        logTerm = std::exp(arg);
        dlogTerm_darg = logTerm;
    } else {
        const double exp_arg = std::exp(arg);
        logTerm = std::log1p(exp_arg);
        dlogTerm_darg = exp_arg / (1.0 + exp_arg);
    }

    const double E1 = (Vg2k / p.Kp) * logTerm;
    if (E1 <= 0.0) {
        return { 0.0, 0.0, 0.0, 0.0 };
    }

    const double Ik = std::pow(E1, p.Ex) / p.Kg1;

    // Current division with precomputed f_knee
    const double Ia = (1.0 - p.alpha0) * Ik * f_knee;
    const double Ig2 = Ik - Ia;

    // Derivative dIk/dVg2 for Newton solver
    const double dE1_dVg2 = (logTerm / p.Kp) + (Vg2k / p.Kp) * dlogTerm_darg * (p.Kp * (-Vg1k / (Vg2k * Vg2k)));
    const double dIk_dVg2 = (p.Ex * (Ik / E1)) * dE1_dVg2;
    const double dIg2_dVg2 = dIk_dVg2 * (1.0 - (1.0 - p.alpha0) * f_knee);

    return { Ia, Ig2, Ik, dIk_dVg2, dIg2_dVg2 };
}

inline Tube6V6Currents compute6V6Currents(double Vg1k, double Vpk, double Vg2k, const Tube6V6Params& p = Tube6V6Params{}) noexcept {
    Vpk = std::max(Vpk, 0.0);
    const double v_norm = Vpk / p.V_knee;
    const double f_knee = v_norm / std::sqrt(1.0 + v_norm * v_norm);
    return compute6V6CurrentsFast(Vg1k, Vpk, Vg2k, f_knee, p);
}

struct ScreenGridResult {
    double Vg2 = 0.0;
    double Ig2 = 0.0;
    double Ia = 0.0;
    double Ik = 0.0;
    double dIk_dVg2 = 0.0;
    double dIg2_dVg2 = 0.0;
    double drop_470 = 0.0;
    double kcl_res = 0.0;
    double Vg1 = 0.0;
    bool converged = false;
};

inline ScreenGridResult solveScreenGridOperatingPoint(double Vg1k, double Vpk, double Vsupply, double Rg2 = 470.0, const Tube6V6Params& p = Tube6V6Params{}, double Vg2_guess = 0.0, double prev_Ik = 0.0, double prev_dIk = 0.0, double prev_Vg1 = -999.0) noexcept {
    const double vpk_clamped = std::max(Vpk, 0.0);
    const double v_norm = vpk_clamped / p.V_knee;
    const double f_knee = v_norm / std::sqrt(1.0 + v_norm * v_norm);

    double Vg2 = (Vg2_guess > 0.0) ? Vg2_guess : (Vsupply - 0.88);
    Tube6V6Currents cur{};
    bool conv = false;

    // Fast-path: if Vg1 and Vg2 are unchanged from previous evaluation, reuse Ik and dIk_dVg2 directly
    if (prev_Ik > 0.0 && Vg2_guess > 0.0 && std::abs(Vg1k - prev_Vg1) < 1e-12) {
        const double factor_k = (1.0 - p.alpha0) * f_knee;
        const double Ia_g = factor_k * prev_Ik;
        const double Ig2_g = prev_Ik - Ia_g;
        const double F_g = (Vsupply - Vg2) / Rg2 - Ig2_g;
        if (std::abs(F_g) < 1e-12) {
            const double drop = Vsupply - Vg2;
            return { Vg2, Ig2_g, Ia_g, prev_Ik, prev_dIk, prev_dIk * (1.0 - factor_k), drop, F_g, Vg1k, true };
        }
        const double dIg2_g = prev_dIk * (1.0 - factor_k);
        const double dF_g = -1.0 / Rg2 - dIg2_g;
        const double delta = F_g / dF_g;
        Vg2 -= delta;
        cur = compute6V6CurrentsFast(Vg1k, vpk_clamped, Vg2, f_knee, p);
        const double F_new = (Vsupply - Vg2) / Rg2 - cur.Ig2;
        if (std::abs(F_new) < 1e-12 || std::abs(delta) < 1e-12) {
            const double drop = Vsupply - Vg2;
            return { Vg2, cur.Ig2, cur.Ia, cur.Ik, cur.dIk_dVg2, cur.dIg2_dVg2, drop, F_new, Vg1k, true };
        }
    } else {
        cur = compute6V6CurrentsFast(Vg1k, vpk_clamped, Vg2, f_knee, p);
    }

    for (int iter = 0; iter < 10; ++iter) {
        const double F = (Vsupply - Vg2) / Rg2 - cur.Ig2;
        if (std::abs(F) < 1e-12) {
            conv = true;
            break;
        }
        const double dF = -1.0 / Rg2 - cur.dIg2_dVg2;
        const double delta = F / dF;
        Vg2 -= delta;
        cur = compute6V6CurrentsFast(Vg1k, vpk_clamped, Vg2, f_knee, p);
        if (std::abs(delta) < 1e-12) {
            conv = true;
            break;
        }
    }
    const double drop = Vsupply - Vg2;
    const double res = drop / Rg2 - cur.Ig2;
    return { Vg2, cur.Ig2, cur.Ia, cur.Ik, cur.dIk_dVg2, cur.dIg2_dVg2, drop, res, Vg1k, conv };
}

// 7-Node PI State Index
enum PINodeIdx {
    PI_Z = 0,
    PI_G2 = 1,
    PI_K = 2,
    PI_T = 3,
    PI_F = 4,
    PI_P1 = 5,
    PI_P2 = 6,
    PI_NUM_NODES = 7
};

using Vector7 = std::array<double, PI_NUM_NODES>;
using Matrix7x7 = std::array<std::array<double, PI_NUM_NODES>, PI_NUM_NODES>;

inline bool solveLinear7x7(Matrix7x7 A, Vector7 b, Vector7& x) {
    for (int col = 0; col < PI_NUM_NODES; ++col) {
        int maxRow = col;
        double maxVal = std::abs(A[col][col]);
        for (int r = col + 1; r < PI_NUM_NODES; ++r) {
            if (std::abs(A[r][col]) > maxVal) {
                maxVal = std::abs(A[r][col]);
                maxRow = r;
            }
        }
        if (maxVal < 1e-18 || !std::isfinite(maxVal)) return false;

        if (maxRow != col) {
            std::swap(A[col], A[maxRow]);
            std::swap(b[col], b[maxRow]);
        }

        const double pivot = A[col][col];
        for (int r = col + 1; r < PI_NUM_NODES; ++r) {
            const double factor = A[r][col] / pivot;
            for (int c = col; c < PI_NUM_NODES; ++c) {
                A[r][c] -= factor * A[col][c];
            }
            b[r] -= factor * b[col];
        }
    }

    for (int col = PI_NUM_NODES - 1; col >= 0; --col) {
        double sum = b[col];
        for (int c = col + 1; c < PI_NUM_NODES; ++c) {
            sum -= A[col][c] * x[c];
        }
        x[col] = sum / A[col][col];
        if (!std::isfinite(x[col])) return false;
    }
    return true;
}

/**
 * @brief Candidate Coupled Preamp + PI System with non-linear 6V6 control grid conduction.
 * 
 * Separates algebraic solve (with frozen histories) from single state commit.
 * Cpi (1 nF) is tracked exactly once.
 * Rpi (1 MOhm) connects Node Z to PI Tail Node T.
 * 
 * 6V6 input network:
 * Cc1, Cc2 = 100 nF from PI plates P1, P2 to bias nodes B1, B2.
 * Rbias = 220 kOhm to -35 V bias rail.
 * Rg = 1.5 kOhm grid stoppers to control grid pins G1, G2.
 * Non-linear grid conduction Ig(Vg) active when Vg > 0.
 */
class AB763PreampPICoupledCandidate {
public:
    static inline double computeGridCurrentD(double vgk, double Rg0 = 1000.0) noexcept {
        if (vgk <= 0.0) return 0.0;
        return (vgk * vgk) / std::max(Rg0, 10.0);
    }
    static inline double computeGridConductanceD(double vgk, double Rg0 = 1000.0) noexcept {
        if (vgk <= 0.0) return 0.0;
        return (2.0 * vgk) / std::max(Rg0, 10.0);
    }

    inline void lookupTriodeDouble(double vgk, double vpk, double& Ia, double& dIa_dVgk, double& dIa_dVpk) const noexcept {
        if (vpk <= 0.0) {
            Ia = 0.0; dIa_dVgk = 0.0; dIa_dVpk = 0.0;
            return;
        }
        constexpr double MIN_VGK = -30.0;
        constexpr double MAX_VGK = 6.0;
        constexpr double MIN_VPK = 0.0;
        constexpr double MAX_VPK = 500.0;
        constexpr double invDVgk = 255.0 / (MAX_VGK - MIN_VGK);
        constexpr double invDVpk = 255.0 / (MAX_VPK - MIN_VPK);

        if (vgk < MIN_VGK || vgk > MAX_VGK || vpk > MAX_VPK) {
            constexpr double hG = 0.05;
            constexpr double hP = 0.5;
            const auto p = wdf::make12AX7Params();
            Ia = computeAnalyticalIa(vgk, vpk, p);
            dIa_dVgk = (computeAnalyticalIa(vgk + hG, vpk, p) - Ia) / hG;
            dIa_dVpk = (computeAnalyticalIa(vgk, vpk + hP, p) - Ia) / hP;
            return;
        }

        const double u = (vgk - MIN_VGK) * invDVgk;
        const double v = (vpk - MIN_VPK) * invDVpk;

        const auto i = static_cast<size_t>(std::clamp(std::floor(u), 0.0, 254.0));
        const auto j = static_cast<size_t>(std::clamp(std::floor(v), 0.0, 254.0));

        const double fx = u - static_cast<double>(i);
        const double fy = v - static_cast<double>(j);

        const auto& table = wdf::Triode2DLUT::getSharedTable12AX7().table;
        const double p00 = table[i][j];
        const double p10 = table[i + 1][j];
        const double p01 = table[i][j + 1];
        const double p11 = table[i + 1][j + 1];

        const double w00 = (1.0 - fx) * (1.0 - fy);
        const double w10 = fx * (1.0 - fy);
        const double w01 = (1.0 - fx) * fy;
        const double w11 = fx * fy;
        Ia = w00 * p00 + w10 * p10 + w01 * p01 + w11 * p11;

        dIa_dVgk = invDVgk * ((1.0 - fy) * (p10 - p00) + fy * (p11 - p01));
        dIa_dVpk = invDVpk * ((1.0 - fx) * (p01 - p00) + fx * (p11 - p10));
    }

    explicit AB763PreampPICoupledCandidate(bool enable6V6Load = false,
                                           bool enable6V6GridCurrent = true,
                                           bool enableOT = false,
                                           bool enableNFB = false) noexcept
        : enable6V6Load_(enable6V6Load),
          enable6V6GridCurrent_(enable6V6GridCurrent),
          enableOT_(enableOT),
          enableNFB_(enableNFB) {}

    void setEnable6V6Load(bool enable) noexcept { enable6V6Load_ = enable; }
    [[nodiscard]] bool is6V6LoadEnabled() const noexcept { return enable6V6Load_; }

    void setEnable6V6GridCurrent(bool enable) noexcept { enable6V6GridCurrent_ = enable; }
    [[nodiscard]] bool is6V6GridCurrentEnabled() const noexcept { return enable6V6GridCurrent_; }

    void setEnableOT(bool enable) noexcept { enableOT_ = enable; }
    [[nodiscard]] bool isOTEnabled() const noexcept { return enableOT_; }

    void setEnableNFB(bool enable) noexcept { enableNFB_ = enable; }
    [[nodiscard]] bool isNFBEnabled() const noexcept { return enableNFB_; }

    struct StepResult {
        bool converged = false;
        int iterations = 0;
        // Preamp nodes
        double Vp1 = 0, VkA = 0, Vp2 = 0, Vpa = 0, Vt = 0, Vg = 0, VkE = 0, Vpb = 0, Vs = 0;
        double Vx = 0, Vy = 0, VN1 = 0;
        // PI nodes
        double Vz = 0, Vg2 = 0, Vk = 0, Vt_pi = 0, Vf = 0, Vp1_pi = 0, Vp2_pi = 0;
        // 6V6 passive & grid network nodes
        double Vb1 = -35.0, Vb2 = -35.0;           // Bias nodes behind coupling caps (Volts)
        double Vg1_6v6 = -35.0, Vg2_6v6 = -35.0;   // 6V6 control grid pin voltages (Volts)
        double i_Cc1 = 0.0, i_Cc2 = 0.0;           // Currents from PI plates into 100nF caps (Amperes)
        double Ig1_6v6 = 0.0, Ig2_6v6 = 0.0;       // 6V6 control grid conduction currents (Amperes)
        // 6V6 Push-Pull Power Stage Currents & Screen Voltages (Deluxe AB763)
        double Vg2_6v6_1 = 415.0, Vg2_6v6_2 = 415.0; // Screen grid pin voltages (Volts)
        double Ia_6v6_1  = 0.0,   Ia_6v6_2  = 0.0;   // Anode currents (Amperes)
        double Ig2_6v6_1 = 0.0,   Ig2_6v6_2 = 0.0;   // Screen grid currents (Amperes)
        double drop_Rg2_1 = 0.0,  drop_Rg2_2 = 0.0;  // 470 Ohm screen resistor drops (Volts)
        double screen_res_1 = 0.0, screen_res_2 = 0.0; // Screen KCL residuals (Amperes)
        // 6V6 Push-Pull Output Transformer Port (Deluxe AB763: Center-Tapped with resistive load & NFB)
        double Va1_6v6 = 420.0, Va2_6v6 = 420.0;     // Anode voltages (Volts)
        double v_ot = 0.0;                           // Differential primary signal voltage v (Volts)
        double Vsek_ot = 0.0;                        // Secondary output voltage across Rload (Volts)
        double Psek_ot = 0.0;                        // Total secondary power delivered Pload + Pfb (Watts)
        double Pprim_ot = 0.0;                       // Primary AC power v*(Ia1 - Ia2) (Watts)
        double Pload_ot = 0.0;                       // Power delivered to 8 Ohm speaker load (Watts)
        double Pfb_ot = 0.0;                         // Power delivered to feedback loop (Watts)
        double Ifb_ot = 0.0;                         // Feedback current (Vsek - Vf) / Rfb (Amperes)
        double Isek_ot = 0.0;                        // Total secondary current Iload + Ifb (Amperes)
        double ot_power_res = 0.0;                   // Energy balance residual |Psek - Pprim| (Watts)
        double ot_kcl_res = 0.0;                     // Port KCL residual (Volts)
        // Currents & residuals
        double delta_bZ = 0;
        double i_port = 0;
        double i_Cpi = 0;
        double i_Cg2 = 0;
        double Ia1_pi = 0, Ia2_pi = 0, Ig1_pi = 0, Ig2_pi = 0;
        double IkA_tot = 0;
        double IkE_tot = 0;
        double rY = 0;
        double max_preamp_res = 0;
        double max_pi_res = 0;
        double interface_res = 0;
        double max_bias_res = 0;
        double max_grid_res = 0;
        double max_electrical_kcl_A = 0;
        double max_overall_res = 0;
    };

    void prepare(double sampleRate) {
        sampleRate_ = sampleRate;
        dt_ = 1.0 / sampleRate;

        // Preamp component values
        constexpr double Rk = 820.0;
        constexpr double Ck = 25.0e-6;
        g_Rk_ = 1.0 / Rk;
        g_Ck_ = 2.0 * Ck / dt_;
        G_k_  = g_Rk_ + g_Ck_;

        constexpr double C20n  = 20.0e-9;
        constexpr double Csend = 500.0e-12;
        constexpr double Rsend = 1.0e6;
        constexpr double Cdry  = 10.0e-12;
        constexpr double Rdry  = 3.3e6;
        g_C20n_     = 2.0 * C20n / dt_;
        g_Csend_    = 2.0 * Csend / dt_;
        g_Rsend_    = 1.0 / Rsend;
        g_Cdry_     = 2.0 * Cdry / dt_;
        g_Rdry_     = 1.0 / Rdry;
        g_dry_tot_  = g_Cdry_ + g_Rdry_;
        G_D2_       = g_C20n_ + g_Csend_ + g_dry_tot_;
        a_D2_p2_    = g_C20n_ / G_D2_;
        a_D2_s_     = g_Csend_ / G_D2_;
        a_D2_g_     = g_dry_tot_ / G_D2_;

        // Authentic AB763: 3 nF reverb recovery coupling cap
        constexpr double Crev  = 3.0e-9;
        g_Crev_  = 2.0 * Crev / dt_;
        constexpr double Rleak = 220.0e3;
        g_Rleak_ = 1.0 / Rleak;

        constexpr double C100n = 100.0e-9;
        constexpr double Rtrem = 50.0e3;
        constexpr double Rmix  = 220.0e3;
        constexpr double C47n  = 47.0e-9;
        constexpr double Cpi   = 1.0e-9;
        constexpr double Rpi   = 1.0e6;

        g_C100n_ = 2.0 * C100n / dt_;
        g_trem_  = 1.0 / Rtrem;
        g_mix_   = 1.0 / Rmix;
        g_C47n_  = 2.0 * C47n / dt_;
        g_Cpi_   = 2.0 * Cpi / dt_;
        g_pi_    = 1.0 / Rpi;

        // Linear 4x4 matrix for Preamp output network [X, Y, N1, Z]
        double A[4][4] = {
            { g_C100n_ + g_trem_ + g_mix_, -g_mix_, 0.0, 0.0 },
            { -g_mix_, 2.0 * g_mix_ + g_Cpi_, -g_mix_, -g_Cpi_ },
            { 0.0, -g_mix_, g_mix_ + g_C47n_, 0.0 },
            { 0.0, -g_Cpi_, 0.0, g_Cpi_ + g_pi_ }
        };

        for (int i = 0; i < 4; ++i) {
            for (int j = 0; j < 4; ++j) H_out_[i][j] = (i == j) ? 1.0 : 0.0;
        }
        for (int i = 0; i < 4; ++i) {
            double pivot = A[i][i];
            for (int j = 0; j < 4; ++j) {
                A[i][j] /= pivot;
                H_out_[i][j] /= pivot;
            }
            for (int k = 0; k < 4; ++k) {
                if (k != i) {
                    double factor = A[k][i];
                    for (int j = 0; j < 4; ++j) {
                        A[k][j] -= factor * A[i][j];
                        H_out_[k][j] -= factor * H_out_[i][j];
                    }
                }
            }
        }

        // V3 Reverb Driver & TR4 Transformer
        constexpr double Lm = 25.0;
        default_R_dc_ = 1500.0;
        default_R_ref_ = 53.385 * 53.385 * 8.0;
        default_gm_ = dt_ / (2.0 * Lm);
        default_G_ac_ = (1.0 / default_R_ref_) + default_gm_;
        default_R_ac_ = 1.0 / default_G_ac_;
        default_R_th_ = default_R_dc_ + default_R_ac_;
        default_Vb_ = 410.0;
        defaultDriverStage_.prepare(sampleRate);

        // PI component parameters
        pi_Vc_     = 325.0;
        pi_Ra1_    = 82000.0;
        pi_Ra2_    = 100000.0;
        pi_Rk_     = 470.0;
        pi_Rtail_  = 22000.0;
        pi_Rshunt_ = 47.0;
        pi_Rfb_    = 820.0;
        pi_Rpi_    = 1.0e6;
        pi_Rg2_    = 1.0e6;
        pi_Cg2_    = 0.1e-6;
        g_Cg2_     = 2.0 * pi_Cg2_ / dt_;
        pi_tube_   = make12AT7SingleParams();

        // 6V6 grid network parameters
        constexpr double Cc_val = 100.0e-9;
        constexpr double Rbias_val = 220.0e3;
        Vbias_  = -35.0;
        g_Cc_   = 2.0 * Cc_val / dt_;
        g_bias_ = 1.0 / Rbias_val;
        Rg_6v6_ = 1500.0;
        K_6v6_  = 0.0001; // Leitwertkoeffizient K = 1.0e-4 A/V^2, kalibriert auf GE ET-T914 Plateau (+5 V / 2.5 mA)

        setReverbPot(0.0f);
        findDCEquilibrium();
        reset();
    }

    void set6V6Va(double Va) noexcept { Va_6v6_ = Va; }
    [[nodiscard]] double get6V6Va() const noexcept { return Va_6v6_; }
    void set6V6GridConductionK(double K) noexcept {
        K_6v6_ = K;
        useLegacyK_ = (K > 0.0 && K < 0.05);
    }
    [[nodiscard]] double get6V6GridConductionK() const noexcept { return K_6v6_; }
    void set6V6Params(const Tube6V6Params& p) noexcept { p6v6_ = p; }
    [[nodiscard]] const Tube6V6Params& get6V6Params() const noexcept { return p6v6_; }

    [[nodiscard]] GridConductionResult solveGrid(double Vb) const noexcept {
        if (useLegacyK_) {
            return solve6V6GridConductionQuadratic(Vb, Rg_6v6_, K_6v6_);
        }
        return solve6V6GridConduction(Vb, Rg_6v6_, Va_6v6_, p6v6_.V_knee);
    }

    void setOTParameters(double Vct, double Raa, double Rload, double Vscreen = 415.0, double Rg2 = 470.0) noexcept {
        Vct_ = Vct;
        Raa_ = Raa;
        Rload_ = Rload;
        Vscreen_supply_ = Vscreen;
        Rg2_6v6_ = Rg2;
        n_ot_ = std::sqrt(Raa_ / Rload_);
    }
    [[nodiscard]] double getVct() const noexcept { return Vct_; }
    [[nodiscard]] double getRaa() const noexcept { return Raa_; }
    [[nodiscard]] double getRload() const noexcept { return Rload_; }
    [[nodiscard]] double getTurnsRatio() const noexcept { return n_ot_; }

    void setReverbPot(float pos) noexcept {
        reverbPot_ = std::clamp(pos, 0.0f, 1.0f);
        constexpr double R_pot = 100.0e3;
        constexpr double R_wet = 470.0e3;
        if (reverbPot_ <= 1.0e-5f) {
            Y_TT_ = 1.0 / R_pot; Y_TG_ = 0.0; Y_GT_ = 0.0; Y_GG_ = 1.0 / R_wet;
        } else if (reverbPot_ >= 0.99999f) {
            Y_TT_ = (1.0 / R_pot) + (1.0 / R_wet); Y_TG_ = -1.0 / R_wet; Y_GT_ = -1.0 / R_wet; Y_GG_ = 1.0 / R_wet;
        } else {
            const double w = reverbPot_;
            const double R_top = (1.0 - w) * R_pot;
            const double R_bot = w * R_pot;
            const double G_w = (1.0 / R_top) + (1.0 / R_bot) + (1.0 / R_wet);
            Y_TT_ = (1.0 / R_top) - (1.0 / (R_top * R_top * G_w));
            Y_TG_ = -1.0 / (R_top * R_wet * G_w);
            Y_GT_ = Y_TG_;
            Y_GG_ = (1.0 / R_wet) - (1.0 / (R_wet * R_wet * G_w));
        }
    }

    void reset() noexcept {
        // Preamp states
        Vp1_ = vp0_; VkA_ = vk0_; Vp2_ = vp0_; Vpa_ = vp0_;
        Vt_ = 0.0; Vg_ = 0.0; VkE_ = vk0_; Vpb_ = vp0_; Vs_ = 0.0;
        ikA_prev_ = 2.0 * ia0_; vkA_prev_ = vk0_;
        ikE_prev_ = 2.0 * ia0_; vkE_prev_ = vk0_;
        Ihist_C20n_  = 0.0;
        Ihist_Csend_ = 0.0;
        Ihist_Cdry_  = 0.0;
        Ihist_Crev_  = 0.0;
        Ihist_C100n_ = 0.0;
        Ihist_C47n_  = 0.0;

        defaultDriverStage_.reset();
        const float ia0_drv = defaultDriverStage_.getDCAnodeCurrent();
        default_im_ = ia0_drv;
        default_Ihist_m_ = ia0_drv;

        // PI states (exact solved DC equilibrium)
        Vz_pi_  = pi_dc_Vt_;
        Vg2_pi_ = pi_dc_Vt_;
        Vk_pi_  = pi_dc_Vk_;
        Vt_pi_  = pi_dc_Vt_;
        Vf_pi_  = pi_dc_Vf_;
        Vp1_pi_ = pi_dc_Vp1_;
        Vp2_pi_ = pi_dc_Vp2_;

        // Exact DC equilibrium companion histories
        Ihist_Cpi_ = g_Cpi_ * (0.0 - Vz_pi_);
        Ihist_Cg2_ = g_Cg2_ * (Vg2_pi_ - Vf_pi_);

        // 6V6 coupling cap companion histories (zero DC transient: Vb1 = Vb2 = Vbias)
        if (enable6V6Load_) {
            Ihist_Cc1_ = g_Cc_ * (pi_dc_Vp1_ - Vbias_);
            Ihist_Cc2_ = g_Cc_ * (pi_dc_Vp2_ - Vbias_);
        } else {
            Ihist_Cc1_ = 0.0;
            Ihist_Cc2_ = 0.0;
        }

        v_ot_prev_ = 0.0;
        v_ot_prev2_ = 0.0;
        vg2_6v6_prev_1_ = Vscreen_supply_ - 0.88;
        vg2_6v6_prev_2_ = Vscreen_supply_ - 0.88;
        lastResult_ = StepResult{};
    }

    /**
     * @brief Helper to solve the 6V6 Bias node Vb and load current i_Cc for a candidate PI plate voltage.
     */
    struct BiasNodeSolution {
        double Vb = -35.0;
        double Vg = -35.0;
        double Ig = 0.0;
        double i_Cc = 0.0;
    };

    [[nodiscard]] BiasNodeSolution solveBiasBranch(double Vp, double Ihist_Cc, double Va = -1.0) const noexcept {
        if (!enable6V6Load_) {
            return { Vbias_, Vbias_, 0.0, 0.0 };
        }
        const double va_active = (Va >= 0.0) ? Va : Va_6v6_;
        const double S = g_Cc_ * Vp - Ihist_Cc + g_bias_ * Vbias_;

        double Vb = S / (g_Cc_ + g_bias_);
        // If grid conduction is enabled and Vb drives positive, solve non-linear KCL:
        // (g_Cc + g_bias) * Vb + Ig(Vb) - S = 0
        if (enable6V6GridCurrent_ && S > 0.0) {
            for (int iter = 0; iter < 8; ++iter) {
                const auto gc = useLegacyK_ ? solve6V6GridConductionQuadratic(Vb, Rg_6v6_, K_6v6_)
                                            : solve6V6GridConduction(Vb, Rg_6v6_, va_active, p6v6_.V_knee);
                const double F = (g_Cc_ + g_bias_) * Vb + gc.Ig - S;
                if (std::abs(F) < 1e-13) break;
                const double dF = (g_Cc_ + g_bias_) + gc.dIg_dVb;
                Vb -= F / dF;
            }
        }

        const auto gc_final = enable6V6GridCurrent_
            ? (useLegacyK_ ? solve6V6GridConductionQuadratic(Vb, Rg_6v6_, K_6v6_)
                           : solve6V6GridConduction(Vb, Rg_6v6_, va_active, p6v6_.V_knee))
            : GridConductionResult{ Vb, 0.0, 0.0 };
        const double i_Cc = g_Cc_ * (Vp - Vb) - Ihist_Cc;
        return { Vb, gc_final.Vg, gc_final.Ig, i_Cc };
    }

    /**
     * @brief Solve coupled Preamp + PI system for a single sample WITHOUT committing histories.
     */
    [[nodiscard]] StepResult solveCoupledStep(float vNormIn, float vVibIn, float vTankIn, float vFeedbackIn) noexcept {
        lastResult_ = StepResult{}; // Invalidate pending result immediately
        StepResult res{};
        if (!std::isfinite(vNormIn) || !std::isfinite(vVibIn) || !std::isfinite(vTankIn) || !std::isfinite(vFeedbackIn)) {
            res.converged = false;
            return res;
        }

        constexpr double Ga = 1.0 / 100.0e3;

        // Frozen histories
        const double Ihist_kA = (g_Ck_ - g_Rk_) * vkA_prev_ + ikA_prev_;
        const double Ihist_kE = (g_Ck_ - g_Rk_) * vkE_prev_ + ikE_prev_;
        const double b_hist[4] = { -Ihist_C100n_, Ihist_Cpi_, -Ihist_C47n_, -Ihist_Cpi_ };
        double v_hist[4] = { 0, 0, 0, 0 };
        for (int i = 0; i < 4; ++i) {
            for (int j = 0; j < 4; ++j) v_hist[i] += H_out_[i][j] * b_hist[j];
        }

        const double w_pb_X  = H_out_[0][0] * g_C100n_;
        const double w_p1_X  = H_out_[0][2] * g_C47n_;
        const double w_pb_N1 = H_out_[2][0] * g_C100n_;
        const double w_p1_N1 = H_out_[2][2] * g_C47n_;

        const double g_pb_pb = g_C100n_ * (1.0 - w_pb_X);
        const double g_pb_p1 = -g_C100n_ * w_p1_X;
        const double I_eq_pb_base = g_C100n_ * v_hist[0] + Ihist_C100n_;

        const double g_p1_p1 = g_C47n_ * (1.0 - w_p1_N1);
        const double g_p1_pb = -g_C47n_ * w_pb_N1;
        const double I_eq_p1_base = g_C47n_ * v_hist[2] + Ihist_C47n_;

        const double I_D2_hist = -Ihist_C20n_ + Ihist_Csend_ + Ihist_Cdry_;
        const double v_D2_hist = I_D2_hist / G_D2_;

        // Dynamic plate load for V3 Reverb Driver from TR4 state
        defaultDriverStage_.setDynamicPlateLoad(static_cast<float>(default_Vb_ + default_R_ac_ * default_Ihist_m_),
                                                static_cast<float>(default_R_th_));

        // Starting candidate state
        double Vp1 = Vp1_;
        double VkA = VkA_;
        double Vp2 = Vp2_;
        double Vpa = Vpa_;
        double Vt  = Vt_;
        double Vg  = Vg_;
        double VkE = VkE_;
        double Vpb = Vpb_;
        double Vs  = Vs_;

        Vector7 V_pi = { Vz_pi_, Vg2_pi_, Vk_pi_, Vt_pi_, Vf_pi_, Vp1_pi_, Vp2_pi_ };

        // Starting excitation at Node Z: delta_bZ = g_pi * Vt - Ig1
        double delta_bZ = g_pi_ * V_pi[PI_T] - computeGridCurrent(V_pi[PI_Z] - V_pi[PI_K], pi_tube_.Rg0);

        constexpr int MAX_COUPLED_ITER = 60;
        constexpr double TOL = 1e-8; // Tight internal convergence tolerance

        bool converged = false;
        int totalIter = 0;
        double final_Vx = 0.0, final_Vy = 0.0, final_VN1 = 0.0;
        double delta_bZ_prev = 0.0, err_prev = 0.0;
        const double pol_ot = (enableOT_ && enableNFB_) ? -1.0 : 1.0;
        const double G_load = 1.0 / Rload_;
        const double G_fb = (enableOT_ && enableNFB_) ? (1.0 / pi_Rfb_) : 0.0;
        const double G_tot = G_load + G_fb;
        const double factor_Ia = (n_ot_ * n_ot_) / (4.0 * G_tot);
        const double factor_Vf = (enableOT_ && enableNFB_) ? (pol_ot * n_ot_ / (2.0 * G_tot * pi_Rfb_)) : 0.0;

        double v_ot_curr = std::clamp(2.0 * v_ot_prev_ - v_ot_prev2_, -0.99 * Vct_, 0.99 * Vct_);
        double vg2_guess_1 = vg2_6v6_prev_1_;
        double vg2_guess_2 = vg2_6v6_prev_2_;
        double Vsek_curr = enableOT_ ? (pol_ot * 2.0 * v_ot_curr / n_ot_) : 0.0;
        ScreenGridResult final_sg1{}, final_sg2{};
        BiasNodeSolution final_b1{}, final_b2{};
        double final_ot_kcl_res = 0.0;

        for (int iter = 0; iter < MAX_COUPLED_ITER; ++iter) {
            totalIter = iter + 1;

            // 1. Preamp output network with port excitation delta_bZ:
            const double I_eq_pb = I_eq_pb_base + g_C100n_ * H_out_[0][3] * delta_bZ;
            const double I_eq_p1 = I_eq_p1_base + g_C47n_ * H_out_[2][3] * delta_bZ;

            // 2. Preamp 9-node Newton solve:
            double maxF_pre = 0.0;
            for (int pre_iter = 0; pre_iter < 8; ++pre_iter) {
                const double dVp1 = Vp1 - vp0_;
                const double dVp2 = Vp2 - vp0_;
                const double dVpa = Vpa - vp0_;
                const double dVpb = Vpb - vp0_;

                const double VD2 = a_D2_p2_ * dVp2 + a_D2_s_ * Vs + a_D2_g_ * Vg + v_D2_hist;

                const double Vgk1 = vNormIn - VkA;
                const double Vpk1 = std::max(Vp1 - VkA, 0.0);
                double Ia1 = 0.0, dIa_dVgk1 = 0.0, dIa_dVpk1 = 0.0;
                lookupTriodeDouble(Vgk1, Vpk1, Ia1, dIa_dVgk1, dIa_dVpk1);
                const double Ig1 = computeGridCurrentD(Vgk1, 1000.0);
                const double dIg1 = computeGridConductanceD(Vgk1, 1000.0);

                const double Vgk2 = vVibIn - VkA;
                const double Vpk2 = std::max(Vp2 - VkA, 0.0);
                double Ia2 = 0.0, dIa_dVgk2 = 0.0, dIa_dVpk2 = 0.0;
                lookupTriodeDouble(Vgk2, Vpk2, Ia2, dIa_dVgk2, dIa_dVpk2);
                const double Ig2 = computeGridCurrentD(Vgk2, 1000.0);
                const double dIg2 = computeGridConductanceD(Vgk2, 1000.0);

                const double Vgka = vTankIn - VkE;
                const double Vpka = std::max(Vpa - VkE, 0.0);
                double Iaa = 0.0, dIa_dVgka = 0.0, dIa_dVpka = 0.0;
                lookupTriodeDouble(Vgka, Vpka, Iaa, dIa_dVgka, dIa_dVpka);
                const double Iga = computeGridCurrentD(Vgka, 1000.0);
                const double dIga = computeGridConductanceD(Vgka, 1000.0);

                const double Vgkb = Vg - VkE;
                const double Vpkb = std::max(Vpb - VkE, 0.0);
                double Iab = 0.0, dIa_dVgkb = 0.0, dIa_dVpkb = 0.0;
                lookupTriodeDouble(Vgkb, Vpkb, Iab, dIa_dVgkb, dIa_dVpkb);
                const double Igb = computeGridCurrentD(Vgkb, 1000.0);
                const double dIgb = computeGridConductanceD(Vgkb, 1000.0);

                // Reverb driver stage non-linear operating point (grid conducts only when Vs > 0)
                double Ig3 = 0.0;
                double dIg3 = 0.0;
                if (Vs > 0.0) {
                    const auto op3 = defaultDriverStage_.solveOperatingPointForGridVoltage(static_cast<float>(Vs), 0.0f);
                    Ig3 = op3.Ig;
                    dIg3 = op3.dIg_dVs;
                }

                const double IkA_tot = Ia1 + Ig1 + Ia2 + Ig2;
                const double IkE_tot = Iaa + Iga + Iab + Igb;

                const double F0 = Ga * (Vp1 - Vd_) + Ia1 + (g_p1_p1 * dVp1 + g_p1_pb * dVpb - I_eq_p1);
                const double F1 = G_k_ * VkA - IkA_tot - Ihist_kA;
                const double iC20n = g_C20n_ * (dVp2 - VD2) - Ihist_C20n_;
                const double F2 = Ga * (Vp2 - Vd_) + Ia2 + iC20n;
                const double iCrev = g_Crev_ * (dVpa - Vt) - Ihist_Crev_;
                const double F3 = Ga * (Vpa - Vd_) + Iaa + iCrev;
                const double F4 = g_Crev_ * (Vt - dVpa) + Ihist_Crev_ + Y_TT_ * Vt + Y_TG_ * Vg;
                const double iDry = g_dry_tot_ * (Vg - VD2) + Ihist_Cdry_;
                const double F5 = iDry + g_Rleak_ * Vg + Y_GT_ * Vt + Y_GG_ * Vg + Igb;
                const double F6 = G_k_ * VkE - IkE_tot - Ihist_kE;
                const double F7 = Ga * (Vpb - Vd_) + Iab + (g_pb_pb * dVpb + g_pb_p1 * dVp1 - I_eq_pb);
                const double F8 = g_Csend_ * (Vs - VD2) + Ihist_Csend_ + g_Rsend_ * Vs + Ig3;

                maxF_pre = 0.0;
                const double F[9] = { F0, F1, F2, F3, F4, F5, F6, F7, F8 };
                for (int i = 0; i < 9; ++i) {
                    if (!std::isfinite(F[i])) return res;
                    maxF_pre = std::max(maxF_pre, std::abs(F[i]));
                }
                if (maxF_pre < 1e-11) break;

                // Preamp 9x9 Jacobian
                double J[9][9]{};
                J[0][0] = Ga + dIa_dVpk1 + g_p1_p1; J[0][1] = -(dIa_dVgk1 + dIa_dVpk1); J[0][7] = g_p1_pb;
                J[1][0] = -dIa_dVpk1; J[1][1] = G_k_ + (dIa_dVgk1 + dIa_dVpk1 + dIg1) + (dIa_dVgk2 + dIa_dVpk2 + dIg2); J[1][2] = -dIa_dVpk2;
                J[2][1] = -(dIa_dVgk2 + dIa_dVpk2); J[2][2] = Ga + dIa_dVpk2 + g_C20n_ * (1.0 - a_D2_p2_); J[2][5] = -g_C20n_ * a_D2_g_; J[2][8] = -g_C20n_ * a_D2_s_;
                J[3][3] = Ga + dIa_dVpka + g_Crev_; J[3][4] = -g_Crev_; J[3][6] = -(dIa_dVgka + dIa_dVpka);
                J[4][3] = -g_Crev_; J[4][4] = g_Crev_ + Y_TT_; J[4][5] = Y_TG_;
                J[5][2] = -g_dry_tot_ * a_D2_p2_; J[5][4] = Y_GT_; J[5][5] = g_dry_tot_ * (1.0 - a_D2_g_) + g_Rleak_ + Y_GG_ + dIgb; J[5][6] = -dIgb; J[5][8] = -g_dry_tot_ * a_D2_s_;
                J[6][3] = -dIa_dVpka; J[6][5] = -(dIa_dVgkb + dIgb); J[6][6] = G_k_ + (dIa_dVgka + dIa_dVpka + dIga) + (dIa_dVgkb + dIa_dVpkb + dIgb); J[6][7] = -dIa_dVpkb;
                J[7][0] = g_pb_p1; J[7][5] = dIa_dVgkb; J[7][6] = -(dIa_dVgkb + dIa_dVpkb); J[7][7] = Ga + dIa_dVpkb + g_pb_pb;
                J[8][2] = -g_Csend_ * a_D2_p2_; J[8][5] = -g_Csend_ * a_D2_g_; J[8][8] = g_Csend_ * (1.0 - a_D2_s_) + g_Rsend_ + dIg3;

                double dV[9];
                for (int i = 0; i < 9; ++i) dV[i] = F[i];
                for (int col = 0; col < 9; ++col) {
                    int maxRow = col; double maxVal = std::abs(J[col][col]);
                    for (int r = col + 1; r < 9; ++r) {
                        if (std::abs(J[r][col]) > maxVal) { maxVal = std::abs(J[r][col]); maxRow = r; }
                    }
                    if (maxVal < 1e-18 || !std::isfinite(maxVal)) return res;
                    if (maxRow != col) {
                        for (int c = col; c < 9; ++c) std::swap(J[col][c], J[maxRow][c]);
                        std::swap(dV[col], dV[maxRow]);
                    }
                    const double pivot = J[col][col];
                    for (int r = col + 1; r < 9; ++r) {
                        const double factor = J[r][col] / pivot;
                        for (int c = col; c < 9; ++c) J[r][c] -= factor * J[col][c];
                        dV[r] -= factor * dV[col];
                    }
                }
                for (int col = 8; col >= 0; --col) {
                    double sum = dV[col];
                    for (int c = col + 1; c < 9; ++c) sum -= J[col][c] * dV[c];
                    dV[col] = sum / J[col][col];
                    if (!std::isfinite(dV[col])) return res;
                }

                Vp1 -= dV[0]; VkA -= dV[1]; Vp2 -= dV[2];
                Vpa -= dV[3]; Vt  -= dV[4]; Vg  -= dV[5];
                VkE -= dV[6]; Vpb -= dV[7]; Vs  -= dV[8];
            }

            // 3. Output network node voltages:
            const double curr_dVpb = Vpb - vp0_;
            const double curr_dVp1 = Vp1 - vp0_;
            final_Vx  = w_pb_X  * curr_dVpb + w_p1_X  * curr_dVp1 + (v_hist[0] + H_out_[0][3] * delta_bZ);
            final_VN1 = w_pb_N1 * curr_dVpb + w_p1_N1 * curr_dVp1 + (v_hist[2] + H_out_[2][3] * delta_bZ);
            final_Vy  = H_out_[1][0] * g_C100n_ * curr_dVpb + H_out_[1][2] * g_C47n_ * curr_dVp1 + (v_hist[1] + H_out_[1][3] * delta_bZ);

            // 4. Solve PI 7-node step with input Vy and non-linear 6V6 plate loading:
            const double v_fb_k = (enableOT_ && enableNFB_) ? Vsek_curr : vFeedbackIn;
            double max_pi_res = 0.0;
            for (int pi_iter = 0; pi_iter < 14; ++pi_iter) {
                const double Vz_k  = V_pi[PI_Z];
                const double Vg2_k = V_pi[PI_G2];
                const double Vk_k  = V_pi[PI_K];
                const double Vt_k  = V_pi[PI_T];
                const double Vf_k  = V_pi[PI_F];
                const double Vp1_k = V_pi[PI_P1];
                const double Vp2_k = V_pi[PI_P2];

                const double iCpi_k = g_Cpi_ * (final_Vy - Vz_k) - Ihist_Cpi_;
                const double iCg2_k = g_Cg2_ * (Vg2_k - Vf_k) - Ihist_Cg2_;

                double Ia1_k = 0.0, dIa1_dgk = 0.0, dIa1_dpk = 0.0;
                computeAnalyticalIaWithDerivatives(Vz_k - Vk_k, Vp1_k - Vk_k, pi_tube_, Ia1_k, dIa1_dgk, dIa1_dpk);
                const double Ig1_k = computeGridCurrent(Vz_k - Vk_k, pi_tube_.Rg0);
                const double dIg1_dgk = ((Vz_k - Vk_k) > 0.0) ? (2.0 * (Vz_k - Vk_k) / std::max<double>(pi_tube_.Rg0, 10.0)) : 0.0;

                double Ia2_k = 0.0, dIa2_dgk = 0.0, dIa2_dpk = 0.0;
                computeAnalyticalIaWithDerivatives(Vg2_k - Vk_k, Vp2_k - Vk_k, pi_tube_, Ia2_k, dIa2_dgk, dIa2_dpk);
                const double Ig2_k = computeGridCurrent(Vg2_k - Vk_k, pi_tube_.Rg0);
                const double dIg2_dgk = ((Vg2_k - Vk_k) > 0.0) ? (2.0 * (Vg2_k - Vk_k) / std::max<double>(pi_tube_.Rg0, 10.0)) : 0.0;

                const double Va1_k = enableOT_ ? (Vct_ - v_ot_curr) : Va_6v6_;
                const double Va2_k = enableOT_ ? (Vct_ + v_ot_curr) : Va_6v6_;
                const auto load1_k = solveBiasBranch(Vp1_k, Ihist_Cc1_, Va1_k);
                const auto load2_k = solveBiasBranch(Vp2_k, Ihist_Cc2_, Va2_k);

                Vector7 r_pi{};
                r_pi[PI_Z]  = (Vt_k - Vz_k) / pi_Rpi_ + iCpi_k - Ig1_k;
                r_pi[PI_G2] = (Vt_k - Vg2_k) / pi_Rg2_ - iCg2_k - Ig2_k;
                r_pi[PI_F]  = (Vt_k - Vf_k) / pi_Rtail_ + (v_fb_k - Vf_k) / pi_Rfb_ - Vf_k / pi_Rshunt_ + iCg2_k;
                r_pi[PI_K]  = (Ia1_k + Ig1_k + Ia2_k + Ig2_k) - (Vk_k - Vt_k) / pi_Rk_;
                r_pi[PI_T]  = (Vk_k - Vt_k) / pi_Rk_ + (Vz_k - Vt_k) / pi_Rpi_ + (Vg2_k - Vt_k) / pi_Rg2_ - (Vt_k - Vf_k) / pi_Rtail_;
                r_pi[PI_P1] = (pi_Vc_ - Vp1_k) / pi_Ra1_ - Ia1_k - load1_k.i_Cc;
                r_pi[PI_P2] = (pi_Vc_ - Vp2_k) / pi_Ra2_ - Ia2_k - load2_k.i_Cc;

                max_pi_res = 0.0;
                for (int i = 0; i < PI_NUM_NODES; ++i) {
                    if (!std::isfinite(r_pi[i])) { res.converged = false; return res; }
                    max_pi_res = std::max(max_pi_res, std::abs(r_pi[i]));
                }
                if (max_pi_res < 1e-11) break;

                // Analytical 7x7 Jacobian directly from evaluated derivatives
                constexpr double dV_pi = 1e-7;
                const double dLoad1 = (solveBiasBranch(Vp1_k + dV_pi, Ihist_Cc1_, Va1_k).i_Cc - load1_k.i_Cc) / dV_pi;
                const double dLoad2 = (solveBiasBranch(Vp2_k + dV_pi, Ihist_Cc2_, Va2_k).i_Cc - load2_k.i_Cc) / dV_pi;

                const double g_Rpi = 1.0 / pi_Rpi_;
                const double g_Rg2 = 1.0 / pi_Rg2_;
                const double g_Rtail = 1.0 / pi_Rtail_;
                const double g_Rk = 1.0 / pi_Rk_;
                const double g_Ra1 = 1.0 / pi_Ra1_;
                const double g_Ra2 = 1.0 / pi_Ra2_;
                const double g_Rfb = 1.0 / pi_Rfb_;
                const double g_Rshunt = 1.0 / pi_Rshunt_;

                Matrix7x7 J_pi{};
                // Row PI_Z
                J_pi[PI_Z][PI_Z] = -g_Rpi - g_Cpi_ - dIg1_dgk;
                J_pi[PI_Z][PI_K] = dIg1_dgk;
                J_pi[PI_Z][PI_T] = g_Rpi;

                // Row PI_G2
                J_pi[PI_G2][PI_G2] = -g_Rg2 - g_Cg2_ - dIg2_dgk;
                J_pi[PI_G2][PI_K]  = dIg2_dgk;
                J_pi[PI_G2][PI_T]  = g_Rg2;
                J_pi[PI_G2][PI_F]  = g_Cg2_;

                // Row PI_F
                J_pi[PI_F][PI_G2] = g_Cg2_;
                J_pi[PI_F][PI_T]  = g_Rtail;
                J_pi[PI_F][PI_F]  = -g_Rtail - g_Rfb - g_Rshunt - g_Cg2_;

                // Row PI_K
                J_pi[PI_K][PI_Z]  = dIa1_dgk + dIg1_dgk;
                J_pi[PI_K][PI_G2] = dIa2_dgk + dIg2_dgk;
                J_pi[PI_K][PI_K]  = -(dIa1_dgk + dIa1_dpk + dIg1_dgk + dIa2_dgk + dIa2_dpk + dIg2_dgk + g_Rk);
                J_pi[PI_K][PI_T]  = g_Rk;
                J_pi[PI_K][PI_P1] = dIa1_dpk;
                J_pi[PI_K][PI_P2] = dIa2_dpk;

                // Row PI_T
                J_pi[PI_T][PI_Z]  = g_Rpi;
                J_pi[PI_T][PI_G2] = g_Rg2;
                J_pi[PI_T][PI_K]  = g_Rk;
                J_pi[PI_T][PI_T]  = -(g_Rk + g_Rpi + g_Rg2 + g_Rtail);
                J_pi[PI_T][PI_F]  = g_Rtail;

                // Row PI_P1
                J_pi[PI_P1][PI_Z]  = -dIa1_dgk;
                J_pi[PI_P1][PI_K]  = dIa1_dgk + dIa1_dpk;
                J_pi[PI_P1][PI_P1] = -g_Ra1 - dIa1_dpk - dLoad1;

                // Row PI_P2
                J_pi[PI_P2][PI_G2] = -dIa2_dgk;
                J_pi[PI_P2][PI_K]  = dIa2_dgk + dIa2_dpk;
                J_pi[PI_P2][PI_P2] = -g_Ra2 - dIa2_dpk - dLoad2;

                Vector7 dV_sol{};
                if (!solveLinear7x7(J_pi, r_pi, dV_sol)) { res.converged = false; return res; }
                for (int c = 0; c < PI_NUM_NODES; ++c) V_pi[c] -= dV_sol[c];

                // Re-evaluate residual directly on updated candidate V_pi
                const auto re_load1 = solveBiasBranch(V_pi[PI_P1], Ihist_Cc1_, Va1_k);
                const auto re_load2 = solveBiasBranch(V_pi[PI_P2], Ihist_Cc2_, Va2_k);
                const double re_iCpi = g_Cpi_ * (final_Vy - V_pi[PI_Z]) - Ihist_Cpi_;
                const double re_iCg2 = g_Cg2_ * (V_pi[PI_G2] - V_pi[PI_F]) - Ihist_Cg2_;
                const double re_Ia1 = computeAnalyticalIa(V_pi[PI_Z] - V_pi[PI_K], V_pi[PI_P1] - V_pi[PI_K], pi_tube_);
                const double re_Ig1 = computeGridCurrent(V_pi[PI_Z] - V_pi[PI_K], pi_tube_.Rg0);
                const double re_Ia2 = computeAnalyticalIa(V_pi[PI_G2] - V_pi[PI_K], V_pi[PI_P2] - V_pi[PI_K], pi_tube_);
                const double re_Ig2 = computeGridCurrent(V_pi[PI_G2] - V_pi[PI_K], pi_tube_.Rg0);

                r_pi[PI_Z]  = (V_pi[PI_T] - V_pi[PI_Z]) / pi_Rpi_ + re_iCpi - re_Ig1;
                r_pi[PI_G2] = (V_pi[PI_T] - V_pi[PI_G2]) / pi_Rg2_ - re_iCg2 - re_Ig2;
                r_pi[PI_F]  = (V_pi[PI_T] - V_pi[PI_F]) / pi_Rtail_ + (v_fb_k - V_pi[PI_F]) / pi_Rfb_ - V_pi[PI_F] / pi_Rshunt_ + re_iCg2;
                r_pi[PI_K]  = (re_Ia1 + re_Ig1 + re_Ia2 + re_Ig2) - (V_pi[PI_K] - V_pi[PI_T]) / pi_Rk_;
                r_pi[PI_T]  = (V_pi[PI_K] - V_pi[PI_T]) / pi_Rk_ + (V_pi[PI_Z] - V_pi[PI_T]) / pi_Rpi_ + (V_pi[PI_G2] - V_pi[PI_T]) / pi_Rg2_ - (V_pi[PI_T] - V_pi[PI_F]) / pi_Rtail_;
                r_pi[PI_P1] = (pi_Vc_ - V_pi[PI_P1]) / pi_Ra1_ - re_Ia1 - re_load1.i_Cc;
                r_pi[PI_P2] = (pi_Vc_ - V_pi[PI_P2]) / pi_Ra2_ - re_Ia2 - re_load2.i_Cc;

                max_pi_res = 0.0;
                for (int i = 0; i < PI_NUM_NODES; ++i) max_pi_res = std::max(max_pi_res, std::abs(r_pi[i]));
                if (iter > 50 && max_pi_res > 1e-7) {
                    std::cout << "r_pi elements: ";
                    for (int i = 0; i < 7; ++i) std::cout << "r[" << i << "]=" << r_pi[i] << " ";
                    std::cout << "\n";
                }
                if (max_pi_res < 1e-11) break;
            }

            // Update coupled OT primary voltage given freshly updated PI plate & tail voltages
            double ot_nfb_mismatch = 0.0;
            if (enableOT_) {
                const double S1_check = g_Cc_ * V_pi[PI_P1] - Ihist_Cc1_ + g_bias_ * Vbias_;
                const double S2_check = g_Cc_ * V_pi[PI_P2] - Ihist_Cc2_ + g_bias_ * Vbias_;
                auto b1 = solveBiasBranch(V_pi[PI_P1], Ihist_Cc1_, Vct_ - v_ot_curr);
                auto b2 = solveBiasBranch(V_pi[PI_P2], Ihist_Cc2_, Vct_ + v_ot_curr);
                ScreenGridResult sg1{}, sg2{};

                for (int ot_iter = 0; ot_iter < 15; ++ot_iter) {
                    const double curr_Va1 = Vct_ - v_ot_curr;
                    const double curr_Va2 = Vct_ + v_ot_curr;
                    if (enable6V6GridCurrent_ && (S1_check > 0.0 || S2_check > 0.0)) {
                        if (S1_check > 0.0) b1 = solveBiasBranch(V_pi[PI_P1], Ihist_Cc1_, curr_Va1);
                        if (S2_check > 0.0) b2 = solveBiasBranch(V_pi[PI_P2], Ihist_Cc2_, curr_Va2);
                    }
                    sg1 = solveScreenGridOperatingPoint(b1.Vg, curr_Va1, Vscreen_supply_, Rg2_6v6_, p6v6_, vg2_guess_1, sg1.Ik, sg1.dIk_dVg2, sg1.Vg1);
                    sg2 = solveScreenGridOperatingPoint(b2.Vg, curr_Va2, Vscreen_supply_, Rg2_6v6_, p6v6_, vg2_guess_2, sg2.Ik, sg2.dIk_dVg2, sg2.Vg1);
                    vg2_guess_1 = sg1.Vg2;
                    vg2_guess_2 = sg2.Vg2;

                    const double F = v_ot_curr - factor_Ia * (sg1.Ia - sg2.Ia) - factor_Vf * V_pi[PI_F];
                    if (std::abs(F) < 1e-12) break;

                    const double u1 = std::max(curr_Va1, 0.0) / p6v6_.V_knee;
                    const double s1 = 1.0 + u1 * u1;
                    const double df1 = 1.0 / (p6v6_.V_knee * s1 * std::sqrt(s1));
                    const double dIa1_part = (1.0 - p6v6_.alpha0) * sg1.Ik * df1;
                    const double fk1 = u1 / std::sqrt(s1);
                    const double factor_k1 = (1.0 - p6v6_.alpha0) * fk1;
                    const double dIa1_dVg2 = sg1.dIg2_dVg2 * factor_k1 / (1.0 - factor_k1);
                    const double dIa1 = (S1_check <= 0.0)
                        ? (dIa1_part * (1.0 + dIa1_dVg2 / ((1.0 / Rg2_6v6_) + sg1.dIg2_dVg2)))
                        : dIa1_part;

                    const double u2 = std::max(curr_Va2, 0.0) / p6v6_.V_knee;
                    const double s2 = 1.0 + u2 * u2;
                    const double df2 = 1.0 / (p6v6_.V_knee * s2 * std::sqrt(s2));
                    const double dIa2_part = (1.0 - p6v6_.alpha0) * sg2.Ik * df2;
                    const double fk2 = u2 / std::sqrt(s2);
                    const double factor_k2 = (1.0 - p6v6_.alpha0) * fk2;
                    const double dIa2_dVg2 = sg2.dIg2_dVg2 * factor_k2 / (1.0 - factor_k2);
                    const double dIa2 = (S2_check <= 0.0)
                        ? (dIa2_part * (1.0 + dIa2_dVg2 / ((1.0 / Rg2_6v6_) + sg2.dIg2_dVg2)))
                        : dIa2_part;

                    const double dF = 1.0 + factor_Ia * (dIa1 + dIa2);

                    const double step = -F / dF;
                    double next_v = v_ot_curr + step;
                    const double v_max = 0.99 * Vct_;
                    const double v_min = -0.99 * Vct_;
                    if (next_v > v_max) next_v = 0.5 * (v_ot_curr + v_max);
                    if (next_v < v_min) next_v = 0.5 * (v_ot_curr + v_min);
                    v_ot_curr = next_v;
                }
                const double Vsek_solved = pol_ot * (2.0 * v_ot_curr) / n_ot_;
                ot_nfb_mismatch = (enableOT_ && enableNFB_) ? std::abs(Vsek_solved - v_fb_k) : 0.0;
                Vsek_curr = (enableOT_ && enableNFB_) ? 0.5 * (v_fb_k + Vsek_solved) : Vsek_solved;
                final_sg1 = sg1;
                final_sg2 = sg2;
                final_b1 = b1;
                final_b2 = b2;
                final_ot_kcl_res = v_ot_curr - factor_Ia * (sg1.Ia - sg2.Ia) - factor_Vf * V_pi[PI_F];
            }

            // 5. Target excitation at Node Z from newly solved PI state:
            const double target_delta_bZ = g_pi_ * V_pi[PI_T] - computeGridCurrent(V_pi[PI_Z] - V_pi[PI_K], pi_tube_.Rg0);
            const double err = target_delta_bZ - delta_bZ;
            const double mismatch = std::abs(err);

            if (maxF_pre < TOL && max_pi_res < TOL && mismatch < TOL && ot_nfb_mismatch < 5e-4) {
                converged = true;
                break;
            }

            // Superlinear Secant step on coupled scalar variable delta_bZ
            if (iter == 0) {
                delta_bZ_prev = delta_bZ;
                err_prev = err;
                delta_bZ += 0.15 * err;
            } else {
                const double dx = delta_bZ - delta_bZ_prev;
                const double dErr = err - err_prev;
                delta_bZ_prev = delta_bZ;
                err_prev = err;
                if (std::abs(dErr) > 1e-15) {
                    double d_sec = -err * (dx / dErr);
                    d_sec = std::clamp(d_sec, -1.0e-3, 1.0e-3);
                    delta_bZ += d_sec;
                } else {
                    delta_bZ += 0.15 * err;
                }
            }
        }

        // Fill step result voltages
        res.iterations = totalIter;
        res.Vp1 = Vp1; res.VkA = VkA; res.Vp2 = Vp2; res.Vpa = Vpa; res.Vt = Vt;
        res.Vg = Vg; res.VkE = VkE; res.Vpb = Vpb; res.Vs = Vs;
        
        res.Vx  = final_Vx;
        res.VN1 = final_VN1;
        res.Vy  = final_Vy;

        res.Vz = V_pi[PI_Z];
        res.Vg2 = V_pi[PI_G2];
        res.Vk = V_pi[PI_K];
        res.Vt_pi = V_pi[PI_T];
        res.Vf = V_pi[PI_F];
        res.Vp1_pi = V_pi[PI_P1];
        res.Vp2_pi = V_pi[PI_P2];

        res.delta_bZ = delta_bZ;

        // 6V6 Push-Pull Power Stage Operating Points & Output Transformer Port
        if (enableOT_) {
            double v = v_ot_curr;
            double Va1 = Vct_ - v;
            double Va2 = Vct_ + v;

            BiasNodeSolution b1 = final_b1;
            BiasNodeSolution b2 = final_b2;
            ScreenGridResult sg1 = final_sg1;
            ScreenGridResult sg2 = final_sg2;
            res.ot_kcl_res = final_ot_kcl_res;

            // Only run the iterative solver if the in-loop OT solution wasn't already converged to < 1e-12
            if (!converged || std::abs(final_ot_kcl_res) >= 1e-12) {
                b1 = solveBiasBranch(res.Vp1_pi, Ihist_Cc1_, Va1);
                b2 = solveBiasBranch(res.Vp2_pi, Ihist_Cc2_, Va2);
                for (int ot_outer = 0; ot_outer < 10; ++ot_outer) {
                    for (int iter = 0; iter < 15; ++iter) {
                        const double curr_Va1 = Vct_ - v;
                        const double curr_Va2 = Vct_ + v;
                        sg1 = solveScreenGridOperatingPoint(b1.Vg, curr_Va1, Vscreen_supply_, Rg2_6v6_, p6v6_, vg2_guess_1);
                        sg2 = solveScreenGridOperatingPoint(b2.Vg, curr_Va2, Vscreen_supply_, Rg2_6v6_, p6v6_, vg2_guess_2);
                        vg2_guess_1 = sg1.Vg2;
                        vg2_guess_2 = sg2.Vg2;

                        const double F = v - factor_Ia * (sg1.Ia - sg2.Ia) - factor_Vf * res.Vf;
                        res.ot_kcl_res = F;
                        if (std::abs(F) < 1e-12) break;

                        const double u1 = std::max(curr_Va1, 0.0) / p6v6_.V_knee;
                        const double s1 = 1.0 + u1 * u1;
                        const double df1 = 1.0 / (p6v6_.V_knee * s1 * std::sqrt(s1));
                        const double dIa1_part = (1.0 - p6v6_.alpha0) * sg1.Ik * df1;
                        const double fk1 = u1 / std::sqrt(s1);
                        const double factor_k1 = (1.0 - p6v6_.alpha0) * fk1;
                        const double dIa1_dVg2 = sg1.dIg2_dVg2 * factor_k1 / (1.0 - factor_k1);
                        const double dIa1 = (b1.Vg <= 0.0)
                            ? (dIa1_part * (1.0 + dIa1_dVg2 / ((1.0 / Rg2_6v6_) + sg1.dIg2_dVg2)))
                            : dIa1_part;

                        const double u2 = std::max(curr_Va2, 0.0) / p6v6_.V_knee;
                        const double s2 = 1.0 + u2 * u2;
                        const double df2 = 1.0 / (p6v6_.V_knee * s2 * std::sqrt(s2));
                        const double dIa2_part = (1.0 - p6v6_.alpha0) * sg2.Ik * df2;
                        const double fk2 = u2 / std::sqrt(s2);
                        const double factor_k2 = (1.0 - p6v6_.alpha0) * fk2;
                        const double dIa2_dVg2 = sg2.dIg2_dVg2 * factor_k2 / (1.0 - factor_k2);
                        const double dIa2 = (b2.Vg <= 0.0)
                            ? (dIa2_part * (1.0 + dIa2_dVg2 / ((1.0 / Rg2_6v6_) + sg2.dIg2_dVg2)))
                            : dIa2_part;

                        const double dF = 1.0 + factor_Ia * (dIa1 + dIa2);

                        const double step = -F / dF;
                        double next_v = v + step;
                        const double v_max = 0.99 * Vct_;
                        const double v_min = -0.99 * Vct_;
                        if (next_v > v_max) next_v = 0.5 * (v + v_max);
                        if (next_v < v_min) next_v = 0.5 * (v + v_min);
                        v = next_v;
                    }

                    Va1 = Vct_ - v;
                    Va2 = Vct_ + v;

                    const auto b1_new = solveBiasBranch(res.Vp1_pi, Ihist_Cc1_, Va1);
                    const auto b2_new = solveBiasBranch(res.Vp2_pi, Ihist_Cc2_, Va2);
                    const double dVg = std::max(std::abs(b1_new.Vg - b1.Vg), std::abs(b2_new.Vg - b2.Vg));
                    b1 = b1_new;
                    b2 = b2_new;
                    if (dVg < 1e-12) break;
                }
            }

            res.Vb1 = b1.Vb; res.Vg1_6v6 = b1.Vg; res.Ig1_6v6 = b1.Ig; res.i_Cc1 = b1.i_Cc;
            res.Vb2 = b2.Vb; res.Vg2_6v6 = b2.Vg; res.Ig2_6v6 = b2.Ig; res.i_Cc2 = b2.i_Cc;

            res.v_ot = v;
            res.Va1_6v6 = Va1;
            res.Va2_6v6 = Va2;
            res.Vg2_6v6_1 = sg1.Vg2;
            res.Ia_6v6_1  = sg1.Ia;
            res.Ig2_6v6_1 = sg1.Ig2;
            res.drop_Rg2_1 = sg1.drop_470;
            res.screen_res_1 = sg1.kcl_res;

            res.Vg2_6v6_2 = sg2.Vg2;
            res.Ia_6v6_2  = sg2.Ia;
            res.Ig2_6v6_2 = sg2.Ig2;
            res.drop_Rg2_2 = sg2.drop_470;
            res.screen_res_2 = sg2.kcl_res;

            res.Vsek_ot = pol_ot * (2.0 * v) / n_ot_;
            res.Pprim_ot = v * (sg1.Ia - sg2.Ia);
            res.Pload_ot = (res.Vsek_ot * res.Vsek_ot) / Rload_;
            if (enableNFB_) {
                res.Ifb_ot = (res.Vsek_ot - res.Vf) / pi_Rfb_;
                res.Pfb_ot = res.Vsek_ot * res.Ifb_ot;
            } else {
                res.Ifb_ot = 0.0;
                res.Pfb_ot = 0.0;
            }
            res.Isek_ot = (res.Vsek_ot / Rload_) + res.Ifb_ot;
            res.Psek_ot = res.Pload_ot + res.Pfb_ot;
            res.ot_power_res = std::abs(res.Psek_ot - res.Pprim_ot);
        } else {
            const double Va_ext = Va_6v6_;
            constexpr double Vscreen_supply = 415.0;
            constexpr double Rg2_val = 470.0;

            const auto final_b1 = solveBiasBranch(res.Vp1_pi, Ihist_Cc1_);
            const auto final_b2 = solveBiasBranch(res.Vp2_pi, Ihist_Cc2_);
            res.Vb1 = final_b1.Vb;
            res.Vg1_6v6 = final_b1.Vg;
            res.Ig1_6v6 = final_b1.Ig;
            res.i_Cc1 = final_b1.i_Cc;

            res.Vb2 = final_b2.Vb;
            res.Vg2_6v6 = final_b2.Vg;
            res.Ig2_6v6 = final_b2.Ig;
            res.i_Cc2 = final_b2.i_Cc;

            const auto sg1 = solveScreenGridOperatingPoint(res.Vg1_6v6, Va_ext, Vscreen_supply, Rg2_val, p6v6_);
            res.Vg2_6v6_1 = sg1.Vg2;
            res.Ia_6v6_1  = sg1.Ia;
            res.Ig2_6v6_1 = sg1.Ig2;
            res.drop_Rg2_1 = sg1.drop_470;
            res.screen_res_1 = sg1.kcl_res;

            const auto sg2 = solveScreenGridOperatingPoint(res.Vg2_6v6, Va_ext, Vscreen_supply, Rg2_val, p6v6_);
            res.Vg2_6v6_2 = sg2.Vg2;
            res.Ia_6v6_2  = sg2.Ia;
            res.Ig2_6v6_2 = sg2.Ig2;
            res.drop_Rg2_2 = sg2.drop_470;
            res.screen_res_2 = sg2.kcl_res;

            res.Va1_6v6 = Va_ext;
            res.Va2_6v6 = Va_ext;
            res.v_ot = 0.0;
            res.Vsek_ot = 0.0;
            res.Pprim_ot = 0.0;
            res.Pload_ot = 0.0;
            res.Pfb_ot = 0.0;
            res.Ifb_ot = 0.0;
            res.Isek_ot = 0.0;
            res.Psek_ot = 0.0;
            res.ot_power_res = 0.0;
            res.ot_kcl_res = 0.0;
        }

        // =========================================================================
        // STRICT EVALUATION OF ALL CONSTITUTIVE & KCL EQUATIONS ON THE FINAL STATE
        // =========================================================================

        // Fresh Preamp Tube Currents
        const double f_Vgk1 = vNormIn - res.VkA;
        const double f_Vpk1 = std::max(res.Vp1 - res.VkA, 0.0);
        double f_Ia1 = 0.0, dummyG = 0.0, dummyP = 0.0;
        lookupTriodeDouble(f_Vgk1, f_Vpk1, f_Ia1, dummyG, dummyP);
        const double f_Ig1 = computeGridCurrentD(f_Vgk1, 1000.0);

        const double f_Vgk2 = vVibIn - res.VkA;
        const double f_Vpk2 = std::max(res.Vp2 - res.VkA, 0.0);
        double f_Ia2 = 0.0;
        lookupTriodeDouble(f_Vgk2, f_Vpk2, f_Ia2, dummyG, dummyP);
        const double f_Ig2 = computeGridCurrentD(f_Vgk2, 1000.0);

        const double f_Vgka = vTankIn - res.VkE;
        const double f_Vpka = std::max(res.Vpa - res.VkE, 0.0);
        double f_Iaa = 0.0;
        lookupTriodeDouble(f_Vgka, f_Vpka, f_Iaa, dummyG, dummyP);
        const double f_Iga = computeGridCurrentD(f_Vgka, 1000.0);

        const double f_Vgkb = res.Vg - res.VkE;
        const double f_Vpkb = std::max(res.Vpb - res.VkE, 0.0);
        double f_Iab = 0.0;
        lookupTriodeDouble(f_Vgkb, f_Vpkb, f_Iab, dummyG, dummyP);
        const double f_Igb = computeGridCurrentD(f_Vgkb, 1000.0);

        const auto op3_final = defaultDriverStage_.solveOperatingPointForGridVoltage(static_cast<float>(res.Vs), 0.0f);
        last_op3_ = op3_final;
        const double f_Ig3 = op3_final.Ig;

        res.IkA_tot = f_Ia1 + f_Ig1 + f_Ia2 + f_Ig2;
        res.IkE_tot = f_Iaa + f_Iga + f_Iab + f_Igb;

        // Fresh Preamp KCLs F0..F8
        const double dVp1_f = res.Vp1 - vp0_;
        const double dVp2_f = res.Vp2 - vp0_;
        const double dVpa_f = res.Vpa - vp0_;
        const double dVpb_f = res.Vpb - vp0_;
        const double VD2_f = a_D2_p2_ * dVp2_f + a_D2_s_ * res.Vs + a_D2_g_ * res.Vg + v_D2_hist;

        const double I_eq_pb_f = I_eq_pb_base + g_C100n_ * H_out_[0][3] * res.delta_bZ;
        const double I_eq_p1_f = I_eq_p1_base + g_C47n_ * H_out_[2][3] * res.delta_bZ;

        const double F0 = Ga * (res.Vp1 - Vd_) + f_Ia1 + (g_p1_p1 * dVp1_f + g_p1_pb * dVpb_f - I_eq_p1_f);
        const double F1 = G_k_ * res.VkA - res.IkA_tot - Ihist_kA;
        const double iC20n_f = g_C20n_ * (dVp2_f - VD2_f) - Ihist_C20n_;
        const double F2 = Ga * (res.Vp2 - Vd_) + f_Ia2 + iC20n_f;
        const double iCrev_f = g_Crev_ * (dVpa_f - res.Vt) - Ihist_Crev_;
        const double F3 = Ga * (res.Vpa - Vd_) + f_Iaa + iCrev_f;
        const double F4 = g_Crev_ * (res.Vt - dVpa_f) + Ihist_Crev_ + Y_TT_ * res.Vt + Y_TG_ * res.Vg;
        const double iDry_f = g_dry_tot_ * (res.Vg - VD2_f) + Ihist_Cdry_;
        const double F5 = iDry_f + g_Rleak_ * res.Vg + Y_GT_ * res.Vt + Y_GG_ * res.Vg + f_Igb;
        const double F6 = G_k_ * res.VkE - res.IkE_tot - Ihist_kE;
        const double F7 = Ga * (res.Vpb - Vd_) + f_Iab + (g_pb_pb * dVpb_f + g_pb_p1 * dVp1_f - I_eq_pb_f);
        const double F8 = g_Csend_ * (res.Vs - VD2_f) + Ihist_Csend_ + g_Rsend_ * res.Vs + f_Ig3;

        const double F_eval[9] = { F0, F1, F2, F3, F4, F5, F6, F7, F8 };
        res.max_preamp_res = 0.0;
        for (double f_val : F_eval) {
            if (!std::isfinite(f_val)) { res.converged = false; return res; }
            res.max_preamp_res = std::max(res.max_preamp_res, std::abs(f_val));
        }

        // Fresh PI Currents & KCLs
        res.i_Cpi = g_Cpi_ * (res.Vy - res.Vz) - Ihist_Cpi_;
        res.i_Cg2 = g_Cg2_ * (res.Vg2 - res.Vf) - Ihist_Cg2_;
        res.i_port = (res.Vz - res.Vt_pi) * g_pi_ + computeGridCurrent(res.Vz - res.Vk, pi_tube_.Rg0);

        res.Ia1_pi = computeAnalyticalIa(res.Vz - res.Vk, res.Vp1_pi - res.Vk, pi_tube_);
        res.Ig1_pi = computeGridCurrent(res.Vz - res.Vk, pi_tube_.Rg0);
        res.Ia2_pi = computeAnalyticalIa(res.Vg2 - res.Vk, res.Vp2_pi - res.Vk, pi_tube_);
        res.Ig2_pi = computeGridCurrent(res.Vg2 - res.Vk, pi_tube_.Rg0);

        const double v_fb_eval = (enableOT_ && enableNFB_) ? res.Vsek_ot : vFeedbackIn;

        Vector7 r_pi_eval{};
        r_pi_eval[PI_Z]  = (res.Vt_pi - res.Vz) / pi_Rpi_ + res.i_Cpi - res.Ig1_pi;
        r_pi_eval[PI_G2] = (res.Vt_pi - res.Vg2) / pi_Rg2_ - res.i_Cg2 - res.Ig2_pi;
        r_pi_eval[PI_F]  = (res.Vt_pi - res.Vf) / pi_Rtail_ + (v_fb_eval - res.Vf) / pi_Rfb_ - res.Vf / pi_Rshunt_ + res.i_Cg2;
        r_pi_eval[PI_K]  = (res.Ia1_pi + res.Ig1_pi + res.Ia2_pi + res.Ig2_pi) - (res.Vk - res.Vt_pi) / pi_Rk_;
        r_pi_eval[PI_T]  = (res.Vk - res.Vt_pi) / pi_Rk_ + (res.Vz - res.Vt_pi) / pi_Rpi_ + (res.Vg2 - res.Vt_pi) / pi_Rg2_ - (res.Vt_pi - res.Vf) / pi_Rtail_;
        r_pi_eval[PI_P1] = (pi_Vc_ - res.Vp1_pi) / pi_Ra1_ - res.Ia1_pi - res.i_Cc1;
        r_pi_eval[PI_P2] = (pi_Vc_ - res.Vp2_pi) / pi_Ra2_ - res.Ia2_pi - res.i_Cc2;

        res.max_pi_res = 0.0;
        for (double val : r_pi_eval) {
            if (!std::isfinite(val)) { res.converged = false; return res; }
            res.max_pi_res = std::max(res.max_pi_res, std::abs(val));
        }

        // Mixer Node Y KCL
        res.rY = (res.Vy - res.Vx) / 220.0e3 + (res.Vy - res.VN1) / 220.0e3 + res.i_Cpi;
        if (!std::isfinite(res.rY)) { res.converged = false; return res; }

        // Interface Node Z KCL
        res.interface_res = std::abs(r_pi_eval[PI_Z]);

        // 6V6 Bias & Grid Nodes KCL
        double rB1 = 0.0, rB2 = 0.0, rG1 = 0.0, rG2 = 0.0;
        if (enable6V6Load_) {
            rB1 = res.i_Cc1 - (res.Vb1 - Vbias_) * g_bias_ - res.Ig1_6v6;
            rB2 = res.i_Cc2 - (res.Vb2 - Vbias_) * g_bias_ - res.Ig2_6v6;
            rG1 = (res.Vb1 - res.Vg1_6v6) / Rg_6v6_ - res.Ig1_6v6;
            rG2 = (res.Vb2 - res.Vg2_6v6) / Rg_6v6_ - res.Ig2_6v6;
        }
        res.max_bias_res = std::max(std::abs(rB1), std::abs(rB2));
        res.max_grid_res = std::max(std::abs(rG1), std::abs(rG2));

        const double max_screen_res = std::max(std::abs(res.screen_res_1), std::abs(res.screen_res_2));
        res.max_electrical_kcl_A = std::max({ res.max_preamp_res, std::abs(res.rY), res.interface_res,
                                              res.max_pi_res, res.max_bias_res, res.max_grid_res, max_screen_res });
        const double max_ot_res = enableOT_ ? std::max(std::abs(res.ot_kcl_res), res.ot_power_res) : 0.0;

        res.max_overall_res = std::max(res.max_electrical_kcl_A, max_ot_res);

        // Overall convergence decision evaluated directly from final state
        res.converged = converged && (res.max_electrical_kcl_A < 1e-5);
        if (enableOT_) {
            res.converged = res.converged && (std::abs(res.ot_kcl_res) < 1e-5) && (res.ot_power_res < 1e-5);
        }

        lastResult_ = res;
        return res;
    }

    /**
     * @brief Commit state histories exactly once after successful solve.
     */
    void commitCoupledStep() noexcept {
        if (!lastResult_.converged) return;

        const auto r = lastResult_;
        lastResult_ = StepResult{}; // Consumed! Repeat commit does nothing.

        if (enableOT_) {
            v_ot_prev2_ = v_ot_prev_;
            v_ot_prev_ = r.v_ot;
            vg2_6v6_prev_1_ = r.Vg2_6v6_1;
            vg2_6v6_prev_2_ = r.Vg2_6v6_2;
        }

        const double dVp1 = r.Vp1 - vp0_;
        const double dVp2 = r.Vp2 - vp0_;
        const double dVpa = r.Vpa - vp0_;
        const double dVpb = r.Vpb - vp0_;
        const double VD2 = a_D2_p2_ * dVp2 + a_D2_s_ * r.Vs + a_D2_g_ * r.Vg + ((-Ihist_C20n_ + Ihist_Csend_ + Ihist_Cdry_) / G_D2_);

        // Preamp capacitor histories
        const double iC20n = g_C20n_ * (dVp2 - VD2) - Ihist_C20n_;
        Ihist_C20n_ = g_C20n_ * (dVp2 - VD2) + iC20n;

        const double iCdry = g_Cdry_ * (VD2 - r.Vg) - Ihist_Cdry_;
        Ihist_Cdry_ = g_Cdry_ * (VD2 - r.Vg) + iCdry;

        const double iCsend = g_Csend_ * (VD2 - r.Vs) - Ihist_Csend_;
        Ihist_Csend_ = g_Csend_ * (VD2 - r.Vs) + iCsend;

        const double iCrev = g_Crev_ * (dVpa - r.Vt) - Ihist_Crev_;
        Ihist_Crev_ = g_Crev_ * (dVpa - r.Vt) + iCrev;

        const double iC100n = g_C100n_ * (dVpb - r.Vx) - Ihist_C100n_;
        Ihist_C100n_ = g_C100n_ * (dVpb - r.Vx) + iC100n;

        const double iC47n = g_C47n_ * (dVp1 - r.VN1) - Ihist_C47n_;
        Ihist_C47n_ = g_C47n_ * (dVp1 - r.VN1) + iC47n;

        // Tube cathode histories (strictly use exact total currents from converged solve!)
        ikA_prev_ = r.IkA_tot;
        vkA_prev_ = r.VkA;
        ikE_prev_ = r.IkE_tot;
        vkE_prev_ = r.VkE;

        // Advance TR4 magnetizing inductor history & commit driverStage
        defaultDriverStage_.commitOperatingPoint(last_op3_, static_cast<float>(r.Vs), 0.0f);
        const float vp_drv = defaultDriverStage_.getPlateVoltage();
        const float ia_drv = defaultDriverStage_.getAnodeCurrent();
        const double vL = (default_Vb_ - default_R_dc_ * ia_drv) - vp_drv;
        default_im_ = default_gm_ * vL + default_Ihist_m_;
        default_Ihist_m_ = default_im_ + default_gm_ * vL;

        // Interface Capacitor Cpi history (advanced ONCE)
        Ihist_Cpi_ = g_Cpi_ * (r.Vy - r.Vz) + r.i_Cpi;

        // PI Capacitor Cg2 history (advanced ONCE)
        Ihist_Cg2_ = g_Cg2_ * (r.Vg2 - r.Vf) + r.i_Cg2;

        // 6V6 coupling capacitor histories (advanced ONCE)
        if (enable6V6Load_) {
            Ihist_Cc1_ = g_Cc_ * (r.Vp1_pi - r.Vb1) + r.i_Cc1;
            Ihist_Cc2_ = g_Cc_ * (r.Vp2_pi - r.Vb2) + r.i_Cc2;
        }

        // Advance state registers
        Vp1_ = r.Vp1; VkA_ = r.VkA; Vp2_ = r.Vp2; Vpa_ = r.Vpa;
        Vt_ = r.Vt; Vg_ = r.Vg; VkE_ = r.VkE; Vpb_ = r.Vpb; Vs_ = r.Vs;

        Vz_pi_ = r.Vz; Vg2_pi_ = r.Vg2; Vk_pi_ = r.Vk; Vt_pi_ = r.Vt_pi;
        Vf_pi_ = r.Vf; Vp1_pi_ = r.Vp1_pi; Vp2_pi_ = r.Vp2_pi;
    }

private:
    void findDCEquilibrium() noexcept {
        constexpr double Vd = 270.0;
        Vd_ = Vd;
        constexpr double Ga = 1.0 / 100.0e3;
        constexpr double Rk = 820.0;
        double vp = 180.0, vk = 1.8;
        for (int iter = 0; iter < 100; ++iter) {
            const double vgk = -vk;
            const double vpk = std::max(vp - vk, 0.0);
            double ia = 0.0, dIa_dVgk = 0.0, dIa_dVpk = 0.0;
            lookupTriodeDouble(vgk, vpk, ia, dIa_dVgk, dIa_dVpk);
            const double F0 = Ga * (vp - Vd) + ia;
            const double F1 = (vk / Rk) - 2.0 * ia;
            if (std::abs(F0) < 1e-10 && std::abs(F1) < 1e-10) break;
            const double J00 = Ga + dIa_dVpk;
            const double J01 = -dIa_dVgk - dIa_dVpk;
            const double J10 = -2.0 * dIa_dVpk;
            const double J11 = (1.0 / Rk) + 2.0 * (dIa_dVgk + dIa_dVpk);
            const double det = J00 * J11 - J01 * J10;
            vp -= (J11 * F0 - J01 * F1) / det;
            vk -= (-J10 * F0 + J00 * F1) / det;
        }
        vp0_ = vp; vk0_ = vk;
        double dummyG = 0.0, dummyP = 0.0;
        lookupTriodeDouble(-vk0_, vp0_ - vk0_, ia0_, dummyG, dummyP);

        // Solve PI DC point (from previous verified step)
        const double Rf_eff = (pi_Rshunt_ * pi_Rfb_) / (pi_Rshunt_ + pi_Rfb_);
        double ia1 = 0.0015, ia2 = 0.0015;
        for (int iter = 0; iter < 100; ++iter) {
            const double itot = ia1 + ia2;
            const double vf = itot * Rf_eff;
            const double vt = vf + itot * pi_Rtail_;
            const double vk_pi = vt + itot * pi_Rk_;
            const double vgk = vt - vk_pi;
            const double vp1 = pi_Vc_ - ia1 * pi_Ra1_;
            const double vp2 = pi_Vc_ - ia2 * pi_Ra2_;
            const double r1 = ia1 - computeAnalyticalIa(vgk, vp1 - vk_pi, pi_tube_);
            const double r2 = ia2 - computeAnalyticalIa(vgk, vp2 - vk_pi, pi_tube_);
            if (std::abs(r1) < 1e-14 && std::abs(r2) < 1e-14) break;
            constexpr double dI = 1e-8;
            const double r1_d1 = (ia1 + dI) - computeAnalyticalIa(vt - (vt + (itot + dI)*pi_Rk_), (pi_Vc_ - (ia1 + dI)*pi_Ra1_) - (vt + (itot + dI)*pi_Rk_), pi_tube_);
            const double r2_d2 = (ia2 + dI) - computeAnalyticalIa(vt - (vt + (itot + dI)*pi_Rk_), (pi_Vc_ - (ia2 + dI)*pi_Ra2_) - (vt + (itot + dI)*pi_Rk_), pi_tube_);
            const double J11 = (r1_d1 - r1) / dI;
            const double J22 = (r2_d2 - r2) / dI;
            ia1 -= r1 / J11;
            ia2 -= r2 / J22;
        }
        pi_dc_Ia1_ = ia1; pi_dc_Ia2_ = ia2;
        const double itot = ia1 + ia2;
        pi_dc_Vf_ = itot * Rf_eff;
        pi_dc_Vt_ = pi_dc_Vf_ + itot * pi_Rtail_;
        pi_dc_Vk_ = pi_dc_Vt_ + itot * pi_Rk_;
        pi_dc_Vp1_ = pi_Vc_ - ia1 * pi_Ra1_;
        pi_dc_Vp2_ = pi_Vc_ - ia2 * pi_Ra2_;
    }

    bool enable6V6Load_ = false;
    bool enable6V6GridCurrent_ = true;
    double sampleRate_ = 44100.0;
    double dt_ = 1.0 / 44100.0;
    wdf::Triode2DLUT lut_;

    double Vd_ = 270.0;
    double vp0_ = 180.0, vk0_ = 1.8, ia0_ = 0.001;
    double g_Rk_ = 0, g_Ck_ = 0, G_k_ = 0;
    double g_C20n_ = 0, g_Csend_ = 0, g_Rsend_ = 0, g_Cdry_ = 0, g_Rdry_ = 0, g_dry_tot_ = 0, G_D2_ = 0;
    double a_D2_p2_ = 0, a_D2_s_ = 0, a_D2_g_ = 0;
    double g_Crev_ = 0, g_Rleak_ = 0;
    double g_C100n_ = 0, g_trem_ = 0, g_mix_ = 0, g_C47n_ = 0, g_Cpi_ = 0, g_pi_ = 0;
    double H_out_[4][4]{};
    double Y_TT_ = 0, Y_TG_ = 0, Y_GT_ = 0, Y_GG_ = 0;
    float reverbPot_ = 0.0f;

    // V3 Reverb Driver & TR4 Transformer
    wdf::TriodeStage defaultDriverStage_{22800.0f, 2200.0f, 25.0e-6f, 1000000.0f, 410.0f, 100.0e-9f, 22800.0f,
                                         wdf::make12AT7ParallelParams(), 1500.0f};
    double default_Vb_ = 410.0;
    double default_R_dc_ = 1500.0;
    double default_R_ref_ = 53.385 * 53.385 * 8.0;
    double default_R_th_ = 24200.0;
    double default_R_ac_ = 22700.0;
    double default_G_ac_ = 0.0;
    double default_gm_ = 0.0;
    double default_im_ = 0.003002448;
    double default_Ihist_m_ = 0.003002448;

    // Preamp internal registers
    double Vp1_ = 0, VkA_ = 0, Vp2_ = 0, Vpa_ = 0, Vt_ = 0, Vg_ = 0, VkE_ = 0, Vpb_ = 0, Vs_ = 0;
    double ikA_prev_ = 0, vkA_prev_ = 0, ikE_prev_ = 0, vkE_prev_ = 0;
    double Ihist_C20n_ = 0, Ihist_Csend_ = 0, Ihist_Cdry_ = 0, Ihist_Crev_ = 0, Ihist_C100n_ = 0, Ihist_C47n_ = 0;
    double Ihist_Cpi_ = 0;

    // PI internal registers & components
    double pi_Vc_ = 325.0, pi_Ra1_ = 82000.0, pi_Ra2_ = 100000.0, pi_Rk_ = 470.0, pi_Rtail_ = 22000.0;
    double pi_Rshunt_ = 47.0, pi_Rfb_ = 820.0, pi_Rpi_ = 1.0e6, pi_Rg2_ = 1.0e6, pi_Cg2_ = 0.1e-6, g_Cg2_ = 0;
    wdf::TriodeKorenParameters pi_tube_;
    double pi_dc_Ia1_ = 0, pi_dc_Ia2_ = 0, pi_dc_Vp1_ = 0, pi_dc_Vp2_ = 0, pi_dc_Vk_ = 0, pi_dc_Vt_ = 0, pi_dc_Vf_ = 0;
    double Vz_pi_ = 0, Vg2_pi_ = 0, Vk_pi_ = 0, Vt_pi_ = 0, Vf_pi_ = 0, Vp1_pi_ = 0, Vp2_pi_ = 0;
    double Ihist_Cg2_ = 0;

    // 6V6 passive & grid network
    double Vbias_ = -35.0;
    double g_Cc_ = 0.0;
    double g_bias_ = 0.0;
    double Rg_6v6_ = 1500.0;
    double K_6v6_ = 0.0001;
    bool useLegacyK_ = false;
    double Va_6v6_ = 410.0;
    double Ihist_Cc1_ = 0.0, Ihist_Cc2_ = 0.0;
    Tube6V6Params p6v6_{};

    // 6V6 Push-Pull Output Transformer Port (Deluxe AB763)
    bool enableOT_ = false;
    bool enableNFB_ = false;
    double Vct_ = 420.0;
    double Vscreen_supply_ = 415.0;
    double Rg2_6v6_ = 470.0;
    double Raa_ = 6600.0;
    double Rload_ = 8.0;
    double n_ot_ = std::sqrt(6600.0 / 8.0);
    double v_ot_prev_ = 0.0;
    double v_ot_prev2_ = 0.0;
    wdf::TriodeStage::OperatingPoint last_op3_{};
    double vg2_6v6_prev_1_ = 414.122624;
    double vg2_6v6_prev_2_ = 414.122624;

    StepResult lastResult_{};
};

} // namespace dsp::circuits::coupled_candidate

int main() {
    std::cout << "=================================================================================\n";
    std::cout << "  AB763 Preamp + PI + 6V6 Control Grid Conduction Candidate Verification\n";
    std::cout << "=================================================================================\n\n";

    using namespace dsp::circuits::coupled_candidate;
    using Candidate = AB763PreampPICoupledCandidate;

    // -------------------------------------------------------------------------
    // 1. TEST CASE 1: DC Equilibrium & Zero-Transient Baseline
    // -------------------------------------------------------------------------
    std::cout << "--- 1. Test Case 1: DC Equilibrium & Zero-Transient Baseline ---\n";
    Candidate c_unloaded(false);                c_unloaded.prepare(44100.0);
    Candidate c_loaded_nogrid(true, false);     c_loaded_nogrid.prepare(44100.0);
    Candidate c_loaded_grid(true, true);        c_loaded_grid.prepare(44100.0);

    for (int i = 0; i < 10; ++i) {
        auto r_un = c_unloaded.solveCoupledStep(0, 0, 0, 0);
        auto r_ld = c_loaded_grid.solveCoupledStep(0, 0, 0, 0);
        if (!r_un.converged || !r_ld.converged) {
            std::cerr << "FAIL: DC null-signal solve failed to converge!\n";
            return 1;
        }
        c_unloaded.commitCoupledStep();
        c_loaded_grid.commitCoupledStep();
    }

    auto r_dc = c_loaded_grid.solveCoupledStep(0, 0, 0, 0);
    std::cout << std::fixed << std::setprecision(6);
    std::cout << "PI Anode Vp1 (DC)                : " << r_dc.Vp1_pi << " V (Ref: 193.409 V)\n";
    std::cout << "PI Anode Vp2 (DC)                : " << r_dc.Vp2_pi << " V (Ref: 188.062 V)\n";
    std::cout << "6V6 Bias Node Vb1 (DC)           : " << r_dc.Vb1 << " V (Ref: -35.0 V)\n";
    std::cout << "6V6 Grid Pin Vg1 (DC)            : " << r_dc.Vg1_6v6 << " V (Ref: -35.0 V)\n";
    std::cout << std::scientific << std::setprecision(3);
    std::cout << "6V6 Grid Current Ig1 (DC)        : " << r_dc.Ig1_6v6 << " A\n";
    std::cout << "Capacitor Current i_Cc1 (DC)     : " << r_dc.i_Cc1 << " A\n";
    std::cout << "Max Overall KCL (Unloaded)       : " << c_unloaded.solveCoupledStep(0, 0, 0, 0).max_overall_res << " A\n";
    std::cout << "Max Overall KCL (Loaded + Grid)  : " << r_dc.max_overall_res << " A\n";

    const bool dc_ok = std::abs(r_dc.Vg1_6v6 - (-35.0)) < 1e-3 &&
                       std::abs(r_dc.Vg2_6v6 - (-35.0)) < 1e-3 &&
                       std::abs(r_dc.i_Cc1) < 1e-6 &&
                       std::abs(r_dc.i_Cc2) < 1e-6 &&
                       std::abs(r_dc.Ig1_6v6) < 1e-15 &&
                       r_dc.max_overall_res < 1e-5;
    if (!dc_ok) {
        std::cerr << "FAIL: Test Case 1 DC equilibrium verification failed!\n";
        return 1;
    }
    std::cout << "-> Test Case 1: PASSED (Numerisch nahe -35 V bias, zero Ig, zero capacitor charging transient)\n\n";

    // -------------------------------------------------------------------------
    // 2. TEST CASE 2: Sub-threshold Signal (Below 6V6 Grid Conduction, vVibIn = 0.001 V = 1 mV)
    // -------------------------------------------------------------------------
    std::cout << "--- 2. Test Case 2: Sub-threshold Signal (Below Conduction, vVibIn = 1 mV) ---\n";
    c_loaded_grid.reset();
    auto r_sub = c_loaded_grid.solveCoupledStep(0.0f, 0.001f, 0.0f, 0.0f);

    std::cout << std::fixed << std::setprecision(4);
    std::cout << "6V6 Grid Pin Vg1                 : " << r_sub.Vg1_6v6 << " V (Negative: no conduction)\n";
    std::cout << "6V6 Grid Pin Vg2                 : " << r_sub.Vg2_6v6 << " V (Negative: no conduction)\n";
    std::cout << std::scientific << std::setprecision(3);
    std::cout << "6V6 Grid Current Ig1             : " << r_sub.Ig1_6v6 << " A\n";
    std::cout << "6V6 Grid Current Ig2             : " << r_sub.Ig2_6v6 << " A\n";
    std::cout << "Grid Stopper Drop (Vb1 - Vg1)    : " << (r_sub.Vb1 - r_sub.Vg1_6v6) << " V\n";
    std::cout << "Max Overall KCL Residual         : " << r_sub.max_overall_res << " A\n";

    const bool sub_ok = r_sub.converged && r_sub.Vg1_6v6 < 0.0 && r_sub.Vg2_6v6 < 0.0 &&
                        r_sub.Ig1_6v6 == 0.0 && r_sub.Ig2_6v6 == 0.0 &&
                        std::abs(r_sub.Vb1 - r_sub.Vg1_6v6) < 1e-12 &&
                        r_sub.max_overall_res < 1e-5;
    if (!sub_ok) {
        std::cerr << "FAIL: Test Case 2 sub-threshold test failed!\n";
        return 1;
    }
    std::cout << "-> Test Case 2: PASSED (Zero grid current below threshold, Vb == Vg confirmed)\n\n";

    // -------------------------------------------------------------------------
    // 3. TEST CASE 3: Active Grid Conduction & 1.5k Grid Stopper Drop (vVibIn = 0.1 V)
    // -------------------------------------------------------------------------
    std::cout << "--- 3. Test Case 3: Active Grid Conduction & 1.5k Stopper Drop (vVibIn = 0.1 V) ---\n";
    c_unloaded.reset();
    c_loaded_nogrid.reset();
    c_loaded_grid.reset();

    auto r_un_01 = c_unloaded.solveCoupledStep(0.0f, 0.1f, 0.0f, 0.0f);
    auto r_ng_01 = c_loaded_nogrid.solveCoupledStep(0.0f, 0.1f, 0.0f, 0.0f);
    auto r_g_01  = c_loaded_grid.solveCoupledStep(0.0f, 0.1f, 0.0f, 0.0f);

    std::cout << std::fixed << std::setprecision(4);
    std::cout << "Unloaded PI Vp2 Anode Swing      : " << (r_un_01.Vp2_pi - 188.062) << " V\n";
    std::cout << "Passive Loaded PI Vp2 Swing      : " << (r_ng_01.Vp2_pi - 188.062) << " V\n";
    std::cout << "Grid-Conduction PI Vp2 Swing     : " << (r_g_01.Vp2_pi - 188.062) << " V (Attenuated by Ig load)\n";
    std::cout << "6V6 Side 2 Bias Node Vb2         : " << r_g_01.Vb2 << " V\n";
    std::cout << "6V6 Side 2 Grid Pin Vg2          : " << r_g_01.Vg2_6v6 << " V\n";
    const double vdrop_15k = r_g_01.Vb2 - r_g_01.Vg2_6v6;
    std::cout << "Grid Stopper Drop (Vb2 - Vg2)    : " << vdrop_15k << " V (Positive drop across 1.5k)\n";
    std::cout << std::scientific << std::setprecision(3);
    std::cout << "6V6 Grid Current Ig2             : " << r_g_01.Ig2_6v6 * 1e3 << " mA\n";
    std::cout << "KCL Ohm's Law Check (Rg * Ig)    : " << (1500.0 * r_g_01.Ig2_6v6) << " V vs Drop: " << vdrop_15k << " V\n";
    std::cout << "Max Overall KCL Residual         : " << r_g_01.max_overall_res << " A\n";

    const bool ohms_law_ok = std::abs(vdrop_15k - 1500.0 * r_g_01.Ig2_6v6) < 1e-12;
    const bool grid_active = r_g_01.Ig2_6v6 > 1e-4; // Active grid current (> 0.1 mA)
    const bool plate_clamped = (r_g_01.Vp2_pi - 188.062) < (r_ng_01.Vp2_pi - 188.062);

    if (!r_g_01.converged || !ohms_law_ok || !grid_active || !plate_clamped || r_g_01.max_overall_res > 1e-5) {
        std::cerr << "FAIL: Test Case 3 active grid conduction checks failed!\n";
        return 1;
    }
    std::cout << "-> Test Case 3: PASSED (Grid current Ig active, exact 1.5k drop, PI plate loaded)\n\n";

    // -------------------------------------------------------------------------
    // 4. TEST CASE 4: Dynamic Overdrive, Bias Shift & Blocking Recovery
    // -------------------------------------------------------------------------
    std::cout << "--- 4. Test Case 4: Dynamic Overdrive, Bias Shift & Blocking Recovery ---\n";
    std::cout << "Sequence: 20 overdrive steps (vVibIn = 0.15 V) -> Return to 0 V -> 100 recovery steps\n";
    c_loaded_nogrid.reset();
    c_loaded_grid.reset();

    // A. 20 steps of large signal overdrive (vVibIn = 0.15 V)
    double peak_Ig = 0.0;
    Candidate::StepResult last_od_ng{}, last_od_g{};
    bool all_od_converged = true;

    for (int step = 0; step < 20; ++step) {
        auto res_ng = c_loaded_nogrid.solveCoupledStep(0.0f, 0.15f, 0.0f, 0.0f);
        auto res_g  = c_loaded_grid.solveCoupledStep(0.0f, 0.15f, 0.0f, 0.0f);
        if (!res_ng.converged || !res_g.converged) {
            std::cerr << "FAIL: Overdrive pulse step " << step << " did not converge!\n";
            all_od_converged = false;
            return 1;
        }
        peak_Ig = std::max(peak_Ig, std::max(res_g.Ig1_6v6, res_g.Ig2_6v6));
        last_od_ng = res_ng;
        last_od_g  = res_g;
        c_loaded_nogrid.commitCoupledStep();
        c_loaded_grid.commitCoupledStep();
    }

    // Capture capacitor voltage VCc2 = Vp2 - Vb2 at the end of overdrive
    const double VCc2_last_od_ng = last_od_ng.Vp2_pi - last_od_ng.Vb2;
    const double VCc2_last_od_g  = last_od_g.Vp2_pi - last_od_g.Vb2;
    const double delta_VCc2_od   = VCc2_last_od_g - VCc2_last_od_ng;
    const double delta_Q_od_nC   = 100.0e-9 * delta_VCc2_od * 1e9; // nC

    // B. First sample immediately after signal returns to 0 V
    auto r_rec0_ng = c_loaded_nogrid.solveCoupledStep(0.0f, 0.0f, 0.0f, 0.0f);
    auto r_rec0_g  = c_loaded_grid.solveCoupledStep(0.0f, 0.0f, 0.0f, 0.0f);
    c_loaded_nogrid.commitCoupledStep();
    c_loaded_grid.commitCoupledStep();

    // C. 100 steps of zero-signal recovery with per-step convergence and residual tracking
    double max_res_recovery_ng = r_rec0_ng.max_overall_res;
    double max_res_recovery_g  = r_rec0_g.max_overall_res;
    bool all_recovery_converged = r_rec0_ng.converged && r_rec0_g.converged;
    Candidate::StepResult final_rec_ng{}, final_rec_g{};

    for (int step = 0; step < 100; ++step) {
        auto res_ng = c_loaded_nogrid.solveCoupledStep(0.0f, 0.0f, 0.0f, 0.0f);
        auto res_g  = c_loaded_grid.solveCoupledStep(0.0f, 0.0f, 0.0f, 0.0f);
        if (!res_ng.converged || !res_g.converged) {
            all_recovery_converged = false;
            std::cerr << "FAIL: Recovery step " << step << " did not converge!\n";
            return 1;
        }
        max_res_recovery_ng = std::max(max_res_recovery_ng, res_ng.max_overall_res);
        max_res_recovery_g  = std::max(max_res_recovery_g, res_g.max_overall_res);
        final_rec_ng = res_ng;
        final_rec_g  = res_g;
        c_loaded_nogrid.commitCoupledStep();
        c_loaded_grid.commitCoupledStep();
    }

    // Baseline comparison with uncalibrated K = 1.0e-3 (Codex #2222 reference: 61.73 nC)
    Candidate c_base_g(true, true);
    c_base_g.prepare(44100.0);
    c_base_g.set6V6GridConductionK(0.001);
    Candidate::StepResult last_base_g{};
    for (int step = 0; step < 20; ++step) {
        last_base_g = c_base_g.solveCoupledStep(0.0f, 0.15f, 0.0f, 0.0f);
        c_base_g.commitCoupledStep();
    }
    const double delta_VCc2_base = (last_base_g.Vp2_pi - last_base_g.Vb2) - VCc2_last_od_ng;
    const double delta_Q_base_nC = 100.0e-9 * delta_VCc2_base * 1e9;

    std::cout << std::fixed << std::setprecision(4);
    std::cout << "Peak Overdrive Grid Current (Ig an) : " << (peak_Ig * 1e3) << " mA\n\n";

    std::cout << "--- Vergleich Ig aus (passiv) vs. Ig an (mit Gitterstrom) ---\n";
    std::cout << "Stelle                         | Ig aus: P2 / B2 (VCc2)           | Ig an: P2 / B2 (VCc2)\n";
    std::cout << "-------------------------------|----------------------------------|----------------------------------\n";
    std::cout << "Letzter Uebersteuerungsschritt | "
              << std::setw(8) << last_od_ng.Vp2_pi << " / " << std::setw(8) << last_od_ng.Vb2 << " (" << std::setw(10) << std::setprecision(6) << VCc2_last_od_ng << " V) | "
              << std::fixed << std::setprecision(4)
              << std::setw(8) << last_od_g.Vp2_pi  << " / " << std::setw(8) << last_od_g.Vb2  << " (" << std::setw(10) << std::setprecision(6) << VCc2_last_od_g  << " V)\n";

    std::cout << std::fixed << std::setprecision(4);
    std::cout << "Erste Rueckkehr auf 0 V         | "
              << std::setw(8) << r_rec0_ng.Vp2_pi << " / " << std::setw(8) << r_rec0_ng.Vb2 << "              | "
              << std::setw(8) << r_rec0_g.Vp2_pi  << " / " << std::setw(8) << r_rec0_g.Vb2  << "\n";

    std::cout << "Nach 100 Folgeschritten        | "
              << std::setw(8) << final_rec_ng.Vp2_pi << " / " << std::setw(8) << final_rec_ng.Vb2 << "              | "
              << std::setw(8) << final_rec_g.Vp2_pi  << " / " << std::setw(8) << final_rec_g.Vb2  << "\n\n";

    std::cout << std::fixed << std::setprecision(6);
    std::cout << "Koppler-Spannungsdifferenz Delta VCc2 : " << delta_VCc2_od << " V\n";
    std::cout << "Ig-induzierte Ladung Delta Q (PWL)    : " << delta_Q_od_nC << " nC (Calibrated piecewise model)\n";
    std::cout << "Ig-induzierte Ladung Delta Q (K=1e-3) : " << delta_Q_base_nC << " nC (Ref Codex: 61.73 nC)\n";
    std::cout << std::scientific << std::setprecision(3);
    std::cout << "Max KCL waehrend Erholung (Ig aus)    : " << max_res_recovery_ng << " A\n";
    std::cout << "Max KCL waehrend Erholung (Ig an)     : " << max_res_recovery_g  << " A\n";

    // Physical verification checks:
    // With calibrated piecewise monotonic model, Delta Q is ~ 61.79 nC (KCL strictly converged < 1e-8 A)
    const bool delta_q_ok = delta_Q_od_nC > 50.0 && delta_Q_od_nC < 75.0 && std::isfinite(delta_Q_od_nC);
    const bool delta_q_base_ok = std::abs(delta_Q_base_nC - 61.73) < 1.0;
    const bool kcl_ok = max_res_recovery_ng < 1e-5 && max_res_recovery_g < 1e-5;

    if (!all_od_converged || !all_recovery_converged || !delta_q_ok || !delta_q_base_ok || !kcl_ok) {
        std::cerr << "FAIL: Test Case 4 blocking recovery checks failed!\n";
        return 1;
    }
    std::cout << "-> Test Case 4: PASSED (Delta Q: " << delta_Q_od_nC << " nC [PWL calibrated] & " << delta_Q_base_nC << " nC [K=1e-3], KCL aller 100 Schritte verifiziert)\n\n";

    // -------------------------------------------------------------------------
    // 5. TEST CASE 5: Folgeschritt Continuous KCL Verification (Solve -> Commit -> Solve)
    // -------------------------------------------------------------------------
    std::cout << "--- 5. Test Case 5: Folgeschritt Continuous KCL Verification ---\n";
    c_loaded_grid.reset();
    auto s1 = c_loaded_grid.solveCoupledStep(0.0f, 0.1f, 0.0f, 0.0f);
    c_loaded_grid.commitCoupledStep();
    auto s2 = c_loaded_grid.solveCoupledStep(0.0f, 0.1f, 0.0f, 0.0f);

    constexpr double g_Ck = 2.0 * 44100.0 * 25.0e-6;
    constexpr double g_Rk = 1.0 / 820.0;
    const double hist_kA = (g_Ck - g_Rk) * s1.VkA + s1.IkA_tot;
    const double rK = (g_Ck + g_Rk) * s2.VkA - s2.IkA_tot - hist_kA;

    std::cout << std::scientific << std::setprecision(3);
    std::cout << "Step 1 Max Overall KCL           : " << s1.max_overall_res << " A\n";
    std::cout << "Step 2 Max Overall KCL           : " << s2.max_overall_res << " A\n";
    std::cout << "Step 2 Cathode KCL rK            : " << rK << " A\n";

    if (!s1.converged || !s2.converged || s1.max_overall_res > 1e-5 || s2.max_overall_res > 1e-5 || std::abs(rK) > 1e-5) {
        std::cerr << "FAIL: Test Case 5 Folgeschritt check failed!\n";
        return 1;
    }
    std::cout << "-> Test Case 5: PASSED (Continuous state advance & Cathode KCL verified)\n\n";

    // -------------------------------------------------------------------------
    // 6. TEST CASE 6: Negative Guards & Commit Idempotency
    // -------------------------------------------------------------------------
    std::cout << "--- 6. Test Case 6: Negative Guards & Commit Idempotency ---\n";
    constexpr double qnan = std::numeric_limits<double>::quiet_NaN();
    auto res_nan = c_loaded_grid.solveCoupledStep(0.0f, static_cast<float>(qnan), 0.0f, 0.0f);
    std::cout << "NaN input solve returned         : " << (res_nan.converged ? "TRUE (BAD)" : "FALSE (EXPECTED)") << "\n";

    Candidate a(true, true), b(true, true);
    a.prepare(44100.0); b.prepare(44100.0);
    auto ar1 = a.solveCoupledStep(0.0f, 0.1f, 0.0f, 0.0f); a.commitCoupledStep();
    auto br1 = b.solveCoupledStep(0.0f, 0.1f, 0.0f, 0.0f); b.commitCoupledStep();

    auto ar_inv = a.solveCoupledStep(0.0f, static_cast<float>(qnan), 0.0f, 0.0f);
    a.commitCoupledStep(); // MUST BE NO-OP

    auto after_a = a.solveCoupledStep(0.0f, 0.0f, 0.0f, 0.0f);
    auto control_b = b.solveCoupledStep(0.0f, 0.0f, 0.0f, 0.0f);
    const double delta_Y = after_a.Vy - control_b.Vy;
    std::cout << "Commit-after-failure delta Y     : " << delta_Y << " V\n";

    if (res_nan.converged || std::abs(delta_Y) > 1e-10) {
        std::cerr << "FAIL: Test Case 6 negative guards or idempotency failed!\n";
        return 1;
    }
    std::cout << "-> Test Case 6: PASSED (NaN rejected, commit idempotency verified)\n\n";

    // -------------------------------------------------------------------------
    // 7. TEST CASE 7: 6V6 Beam Power Tetrode Datasheet Reference Points & Positive Grid Evaluation
    // -------------------------------------------------------------------------
    std::cout << "--- 7. Test Case 7: 6V6 Datasheet Reference Point & Grid Conduction Evaluation ---\n";
    std::cout << std::fixed << std::setprecision(4);
    Tube6V6Params p_test;

    // Part 7A: Fit Points (Manufacturer Tables & Knee Curve)
    struct RefPt {
        const char* name;
        const char* source;
        double vg1; double vp; double vg2;
        double ia_ref; double ig2_ref;
        double tol_ia; double tol_ig2;
        const char* notes;
    };
    RefPt fit_pts[] = {
        { "RCA Class A1 (250V/250V/-12.5V)", "RCA-HB3 6V6GTA p. 2",
          -12.5, 250.0, 250.0, 0.0450, 0.0045, 15.0, 30.0, "Single tube, published table" },
        { "RCA Class A1 (180V/180V/-8.5V) ", "RCA-HB3 6V6GTA p. 2",
          -8.5, 180.0, 180.0, 0.0290, 0.0030, 15.0, 30.0, "Single tube, published table" },
        { "RCA Class AB1 (285V/285V/-19V) ", "RCA-HB3 6V6GTA p. 3",
          -19.0, 285.0, 285.0, 0.0350, 0.0020, 15.0, 30.0, "Values are for two tubes (70mA/4mA) -> 35mA/2.0mA per tube" },
        { "GE Knee 40V (40V/250V/0V)     ", "GE ET-T914 p. 3 (top)",
          0.0, 40.0, 250.0, 0.0960, 0.0210, 15.0, 30.0, "Single tube, manual curve reading: Ia=96+/-3mA, Ig2=21+/-2mA" }
    };

    // Part 7B: Independent Validation Points (Not used in parameter fit)
    RefPt val_pts[] = {
        { "RCA Class A1 (315V/225V/-13V)  ", "RCA-HB3 6V6GTA p. 2",
          -13.0, 315.0, 225.0, 0.0340, 0.0022, 15.0, 30.0, "Single tube, independent published table point" },
        { "GE Plateau (250V/250V/0V)      ", "GE ET-T914 p. 3 (top)",
          0.0, 250.0, 250.0, 0.1120, 0.0110, 15.0, 30.0, "Single tube, independent manual curve reading: Ia=112+/-2mA, Ig2=11+/-1mA" }
    };

    bool fit_ok = true;
    std::cout << "7A. Model Parameter Fit Set:\n";
    for (const auto& pt : fit_pts) {
        const auto cur = compute6V6Currents(pt.vg1, pt.vp, pt.vg2, p_test);
        const double err_ia = (cur.Ia - pt.ia_ref) / pt.ia_ref * 100.0;
        const double err_ig2 = (cur.Ig2 - pt.ig2_ref) / pt.ig2_ref * 100.0;
        std::cout << "  " << pt.name << " [" << pt.source << "]:\n";
        std::cout << "    Notes: " << pt.notes << "\n";
        std::cout << "    Ia  = " << std::setw(8) << (cur.Ia * 1e3) << " mA (Ref: " << std::setw(6) << (pt.ia_ref * 1e3) << " mA, diff: " << std::showpos << std::setw(6) << err_ia << " %)\n" << std::noshowpos;
        std::cout << "    Ig2 = " << std::setw(8) << (cur.Ig2 * 1e3) << " mA (Ref: " << std::setw(6) << (pt.ig2_ref * 1e3) << " mA, diff: " << std::showpos << std::setw(6) << err_ig2 << " %)\n" << std::noshowpos;
        if (std::abs(err_ia) > pt.tol_ia || std::abs(err_ig2) > pt.tol_ig2) {
            fit_ok = false;
        }
    }

    bool val_ok = true;
    std::cout << "\n7B. Independent Validation Set (Not fitted):\n";
    for (const auto& pt : val_pts) {
        const auto cur = compute6V6Currents(pt.vg1, pt.vp, pt.vg2, p_test);
        const double err_ia = (cur.Ia - pt.ia_ref) / pt.ia_ref * 100.0;
        const double err_ig2 = (cur.Ig2 - pt.ig2_ref) / pt.ig2_ref * 100.0;
        std::cout << "  " << pt.name << " [" << pt.source << "]:\n";
        std::cout << "    Notes: " << pt.notes << "\n";
        std::cout << "    Ia  = " << std::setw(8) << (cur.Ia * 1e3) << " mA (Ref: " << std::setw(6) << (pt.ia_ref * 1e3) << " mA, diff: " << std::showpos << std::setw(6) << err_ia << " %)\n" << std::noshowpos;
        std::cout << "    Ig2 = " << std::setw(8) << (cur.Ig2 * 1e3) << " mA (Ref: " << std::setw(6) << (pt.ig2_ref * 1e3) << " mA, diff: " << std::showpos << std::setw(6) << err_ig2 << " %)\n" << std::noshowpos;
        if (std::abs(err_ia) > pt.tol_ia || std::abs(err_ig2) > pt.tol_ig2) {
            val_ok = false;
        }
    }

    std::cout << "\n7C. Positive Grid Conduction: GE ET-T914 (p. 3 bottom) vs Calibrated Monotonic Model:\n";
    std::cout << "  Verified Coordinates from enlarged datasheet (Ec2 = 250 V, right axis for Ig1):\n";
    std::cout << "    - Va = 250 V (Plateau): +5 V -> 2.5+/-0.5 mA, +10 V -> 7.5+/-1.0 mA, +15 V -> 10.5+/-1.0 mA\n";
    std::cout << "    - Va =   0 V (Cutoff, left axis intercept): +5 V -> 11.5+/-1.0 mA, +10 V -> 23.5+/-1.5 mA, +15 V -> 31.0+/-2.0 mA\n\n";

    struct GEGridReading {
        double vg1;
        double va;
        double ig_ref;
        double tol;
        const char* regime;
    };
    GEGridReading ge_readings[] = {
        {  5.0, 250.0, 0.0025, 0.0005, "Plateau Va=250V" },
        { 10.0, 250.0, 0.0075, 0.0010, "Plateau Va=250V" },
        { 15.0, 250.0, 0.0105, 0.0010, "Plateau Va=250V" },
        {  5.0,   0.0, 0.0115, 0.0010, "Cutoff  Va=0V  " },
        { 10.0,   0.0, 0.0235, 0.0015, "Cutoff  Va=0V  " },
        { 15.0,   0.0, 0.0310, 0.0020, "Cutoff  Va=0V  " }
    };

    std::cout << "  Comparison Table (Calibrated Monotonic Model vs Legacy Quadratic Models):\n";
    std::cout << "  Vg1 (V) | Va (V) | Regime         | GE Ref (mA) | Model (mA) | Model Diff (%) | Leg K=1e-4 (%) | Old K=1e-3 (%)\n";
    std::cout << "  --------|--------|----------------|-------------|------------|----------------|----------------|---------------\n";

    bool grid_comp_ok = true;
    for (const auto& pt : ge_readings) {
        const double ig_model = evaluate6V6GridCurrent(pt.vg1, pt.va, p_test.V_knee);
        const double diff_pct = (ig_model - pt.ig_ref) / pt.ig_ref * 100.0;
        const double ig_k1e4 = 0.0001 * pt.vg1 * pt.vg1;
        const double diff_k1e4 = (ig_k1e4 - pt.ig_ref) / pt.ig_ref * 100.0;
        const double ig_k1e3 = 0.0010 * pt.vg1 * pt.vg1;
        const double diff_k1e3 = (ig_k1e3 - pt.ig_ref) / pt.ig_ref * 100.0;

        std::cout << "   +" << std::setw(2) << static_cast<int>(pt.vg1) << " V  | "
                  << std::setw(6) << pt.va << " | "
                  << pt.regime << " | "
                  << std::setw(10) << (pt.ig_ref * 1e3) << "  | "
                  << std::setw(9) << (ig_model * 1e3) << "  | "
                  << std::showpos << std::setw(13) << diff_pct << " % | "
                  << std::setw(13) << diff_k1e4 << " % | "
                  << std::setw(12) << diff_k1e3 << " %\n"
                  << std::noshowpos;

        if (std::abs(ig_model - pt.ig_ref) > pt.tol) {
            grid_comp_ok = false;
        }
    }

    // Independent validation points (monotonicity & sub-grid interpolation):
    std::cout << "\n  Independent Intermediate Monotonicity Checks (Between Nodes):\n";
    double test_vgs[] = { 2.5, 7.5, 12.5 };
    bool monotonicity_ok = true;
    for (double vg : test_vgs) {
        const double ig_plat = evaluate6V6GridCurrent(vg, 250.0, p_test.V_knee);
        const double ig_knee = evaluate6V6GridCurrent(vg,  40.0, p_test.V_knee);
        const double ig_zero = evaluate6V6GridCurrent(vg,   0.0, p_test.V_knee);
        std::cout << "    Vg1 = +" << std::setw(4) << vg << " V: Ig(250V)=" << std::setw(6) << (ig_plat * 1e3)
                  << " mA, Ig(40V)=" << std::setw(6) << (ig_knee * 1e3)
                  << " mA, Ig(0V)=" << std::setw(6) << (ig_zero * 1e3) << " mA";
        if (ig_plat < ig_knee && ig_knee < ig_zero && ig_plat > 0.0) {
            std::cout << " [MONOTONIC PASS]\n";
        } else {
            std::cout << " [FAIL]\n";
            monotonicity_ok = false;
        }
    }

    // Exact closed-form solver check with Rg = 1500 Ohm:
    std::cout << "\n  Closed-Form Root Solver Check (solve6V6GridConduction with Rg = 1500 Ohm):\n";
    double test_vbs[] = { 1.0, 5.0, 10.0, 20.0 };
    bool solver_ok = true;
    for (double vb : test_vbs) {
        const auto sol_plat = solve6V6GridConduction(vb, 1500.0, 250.0, p_test.V_knee);
        const double ig_eval = evaluate6V6GridCurrent(sol_plat.Vg, 250.0, p_test.V_knee);
        const double kcl_err = (vb - sol_plat.Vg) / 1500.0 - sol_plat.Ig;
        const double eval_err = sol_plat.Ig - ig_eval;
        std::cout << "    Vb = " << std::setw(4) << vb << " V: Vg = " << std::setw(7) << sol_plat.Vg
                  << " V, Ig = " << std::setw(7) << (sol_plat.Ig * 1e3) << " mA, dIg/dVb = "
                  << std::scientific << std::setprecision(2) << sol_plat.dIg_dVb
                  << ", KCL err = " << kcl_err << " A\n" << std::fixed << std::setprecision(4);
        if (std::abs(kcl_err) > 1e-12 || std::abs(eval_err) > 1e-12 || sol_plat.dIg_dVb <= 0.0) {
            solver_ok = false;
        }
    }

    if (!fit_ok || !val_ok || !grid_comp_ok || !monotonicity_ok || !solver_ok) {
        std::cerr << "FAIL: Test Case 7 reference points exceeded error tolerance!\n";
        return 1;
    }
    std::cout << "-> Test Case 7: PASSED (6V6 fit set, independent validation points, monotonic positive grid model & closed-form solver verified)\n\n";

    // -------------------------------------------------------------------------
    // 8. TEST CASE 8: Push-Pull 6V6 Operating Point & Screen Grid KCL (Deluxe AB763)
    // -------------------------------------------------------------------------
    std::cout << "--- 8. Test Case 8: Push-Pull 6V6 Operating Point & Screen Grid KCL (Deluxe AB763) ---\n";
    c_loaded_grid.reset();
    auto r_pp_dc = c_loaded_grid.solveCoupledStep(0.0f, 0.0f, 0.0f, 0.0f);

    std::cout << "A. Quiescent DC Operating Point (vVibIn = 0 V, Va = 410 V, Vscreen = 415 V):\n";
    std::cout << "  Tube 1: Vg1 = " << r_pp_dc.Vg1_6v6 << " V, Vg2 = " << r_pp_dc.Vg2_6v6_1 << " V (Drop: " << r_pp_dc.drop_Rg2_1 << " V)\n";
    std::cout << "          Ia1 = " << (r_pp_dc.Ia_6v6_1 * 1e3) << " mA, Ig2_1 = " << (r_pp_dc.Ig2_6v6_1 * 1e3) << " mA\n";
    std::cout << "  Tube 2: Vg1 = " << r_pp_dc.Vg2_6v6 << " V, Vg2 = " << r_pp_dc.Vg2_6v6_2 << " V (Drop: " << r_pp_dc.drop_Rg2_2 << " V)\n";
    std::cout << "          Ia2 = " << (r_pp_dc.Ia_6v6_2 * 1e3) << " mA, Ig2_2 = " << (r_pp_dc.Ig2_6v6_2 * 1e3) << " mA\n";
    std::cout << std::scientific << std::setprecision(3);
    std::cout << "  Screen KCL Residuals: Tube 1 = " << r_pp_dc.screen_res_1 << " A, Tube 2 = " << r_pp_dc.screen_res_2 << " A\n";
    std::cout << std::fixed << std::setprecision(4);

    c_loaded_grid.reset();
    auto r_pp_sig = c_loaded_grid.solveCoupledStep(0.0f, 0.1f, 0.0f, 0.0f);
    std::cout << "\nB. Driven Signal Step (vVibIn = 0.1 V):\n";
    std::cout << "  Tube 1 (Cutoff side): Vg1 = " << r_pp_sig.Vg1_6v6 << " V, Vg2 = " << r_pp_sig.Vg2_6v6_1 << " V\n";
    std::cout << "          Ia1 = " << (r_pp_sig.Ia_6v6_1 * 1e3) << " mA, Ig2_1 = " << (r_pp_sig.Ig2_6v6_1 * 1e3) << " mA (Cutoff confirmed)\n";
    std::cout << "  Tube 2 (Conduction) : Vg1 = " << r_pp_sig.Vg2_6v6 << " V, Vg2 = " << r_pp_sig.Vg2_6v6_2 << " V (Drop: " << r_pp_sig.drop_Rg2_2 << " V)\n";
    std::cout << "          Ia2 = " << (r_pp_sig.Ia_6v6_2 * 1e3) << " mA, Ig2_2 = " << (r_pp_sig.Ig2_6v6_2 * 1e3) << " mA\n";
    std::cout << std::scientific << std::setprecision(3);
    std::cout << "  Screen KCL Residuals: Tube 1 = " << r_pp_sig.screen_res_1 << " A, Tube 2 = " << r_pp_sig.screen_res_2 << " A\n";
    std::cout << std::fixed << std::setprecision(4);

    const bool pp_dc_ok = r_pp_dc.converged &&
                          std::abs(r_pp_dc.screen_res_1) < 1e-10 && std::abs(r_pp_dc.screen_res_2) < 1e-10 &&
                          r_pp_dc.Ia_6v6_1 > 0.015 && r_pp_dc.Ia_6v6_1 < 0.035;
    const bool pp_sig_ok = r_pp_sig.converged &&
                           std::abs(r_pp_sig.screen_res_1) < 1e-10 && std::abs(r_pp_sig.screen_res_2) < 1e-10 &&
                           r_pp_sig.Ia_6v6_1 < 1e-6 && r_pp_sig.Ia_6v6_2 > 0.100;

    if (!pp_dc_ok || !pp_sig_ok) {
        std::cerr << "FAIL: Test Case 8 push-pull operating point check failed!\n";
        return 1;
    }
    std::cout << "-> Test Case 8: PASSED (Quiescent and driven push-pull operating points and screen KCL verified)\n\n";

    // -------------------------------------------------------------------------
    // 9. TEST CASE 9: Reduced Anode Voltage & Knee Current Partition Sweep
    // -------------------------------------------------------------------------
    std::cout << "--- 9. Test Case 9: Reduced Anode Voltage & Knee Current Partition Sweep ---\n";
    std::cout << "Sweep at Vg1 = -10 V, Vscreen_supply = 415 V across Va = 410 V -> 150 V -> 40 V -> 10 V -> 0 V:\n";
    double va_sweep[] = { 410.0, 150.0, 40.0, 10.0, 0.0 };
    bool t9_all_ok = true;
    for (double va : va_sweep) {
        const auto sg = solveScreenGridOperatingPoint(-10.0, va, 415.0, 470.0, p_test);
        std::cout << "  Va = " << std::setw(6) << va << " V: Ia = " << std::setw(8) << (sg.Ia * 1e3)
                  << " mA, Ig2 = " << std::setw(8) << (sg.Ig2 * 1e3)
                  << " mA, Vg2 = " << std::setw(8) << sg.Vg2
                  << " V, res = " << std::scientific << std::setprecision(2) << sg.kcl_res
                  << std::fixed << std::setprecision(4)
                  << " (" << (sg.converged ? "CONV" : "FAIL") << ")\n";
        if (!sg.converged || !std::isfinite(sg.Ia) || !std::isfinite(sg.Ig2) || !std::isfinite(sg.Vg2) || std::abs(sg.kcl_res) >= 1e-10) {
            t9_all_ok = false;
        }
    }
    const auto sg_plat = solveScreenGridOperatingPoint(-10.0, 410.0, 415.0, 470.0, p_test);
    const auto sg_zero = solveScreenGridOperatingPoint(-10.0, 0.0, 415.0, 470.0, p_test);
    const bool knee_ok = t9_all_ok && sg_zero.Ia == 0.0 && sg_zero.Ig2 > sg_plat.Ig2;

    if (!knee_ok) {
        std::cerr << "FAIL: Test Case 9 knee current partition check failed!\n";
        return 1;
    }
    std::cout << "-> Test Case 9: PASSED (All sweep points verified: converged, finite, |kcl_res| < 1e-10, screen current takeoff confirmed)\n\n";

    // -------------------------------------------------------------------------
    // 10. TEST CASE 10: Coupled 6V6 / Output Transformer (OT) Power Stage
    // -------------------------------------------------------------------------
    std::cout << "--- 10. Test Case 10: Coupled 6V6 / Output Transformer (OT) Power Stage ---\n";
    std::cout << "Idealized Linear Center-Tapped Transformer:\n";
    std::cout << "  Vct = 420.0 V, Vscreen_supply = 415.0 V, Rg2 = 470 Ohm\n";
    std::cout << "  Raa = 6600.0 Ohm, Rload = 8.0 Ohm, turns ratio n = sqrt(825) = "
              << std::sqrt(6600.0 / 8.0) << "\n";
    std::cout << "  Port relations: v = (Raa/4)*(Ia1 - Ia2), Va1 = Vct - v, Va2 = Vct + v\n";
    std::cout << "                  Vsek = 2*v/n, Psek = Vsek^2/Rload = v*(Ia1 - Ia2) = Pprim\n\n";

    Candidate c_ot(true, true, true);
    c_ot.prepare(44100.0);
    c_ot.setOTParameters(420.0, 6600.0, 8.0, 415.0, 470.0);

    // 10A. Quiescent DC Operating Point
    std::cout << "10A. Quiescent DC Operating Point (vVibIn = 0 V):\n";
    auto r_ot_dc = c_ot.solveCoupledStep(0.0f, 0.0f, 0.0f, 0.0f);
    std::cout << "  Tube 1: Va1 = " << r_ot_dc.Va1_6v6 << " V, Ia1 = " << (r_ot_dc.Ia_6v6_1 * 1e3) << " mA, Vg1 = " << r_ot_dc.Vg1_6v6 << " V\n";
    std::cout << "  Tube 2: Va2 = " << r_ot_dc.Va2_6v6 << " V, Ia2 = " << (r_ot_dc.Ia_6v6_2 * 1e3) << " mA, Vg1 = " << r_ot_dc.Vg2_6v6 << " V\n";
    std::cout << "  OT Port: v = " << r_ot_dc.v_ot << " V, Vsek = " << r_ot_dc.Vsek_ot << " V\n";
    std::cout << "  Powers : Pprim = " << r_ot_dc.Pprim_ot << " W, Psek = " << r_ot_dc.Psek_ot << " W, balance err = " << r_ot_dc.ot_power_res << " W\n";
    std::cout << "  Residuals: port KCL = " << r_ot_dc.ot_kcl_res << " V, max elec KCL = " << r_ot_dc.max_electrical_kcl_A << " A\n";

    const bool t10a_ok = r_ot_dc.converged &&
                         std::abs(r_ot_dc.Va1_6v6 - 420.0) < 0.01 &&
                         std::abs(r_ot_dc.Va2_6v6 - 420.0) < 0.01 &&
                         std::abs(r_ot_dc.v_ot) < 0.01 &&
                         std::abs(r_ot_dc.Vsek_ot) < 0.001 &&
                         std::abs(r_ot_dc.Psek_ot) < 1e-6 &&
                         std::abs(r_ot_dc.ot_power_res) < 1e-12 &&
                         std::abs(r_ot_dc.ot_kcl_res) < 1e-11 &&
                         std::abs(r_ot_dc.Ia_6v6_1 - r_ot_dc.Ia_6v6_2) < 1e-5;

    if (!t10a_ok) {
        std::cerr << "FAIL: Test Case 10A quiescent DC check failed!\n";
        return 1;
    }
    std::cout << "  -> 10A: PASSED (Quiescent anode Va=420.0 V, v=0 V, Vsek=0 V, Psek=0 W, exact balance)\n\n";

    // 10B. Small-Signal Push-Pull Linear Hub
    std::cout << "10B. Small-Signal Push-Pull Hub (vVibIn = 0.001 V):\n";
    c_ot.reset();
    auto r_ot_sig = c_ot.solveCoupledStep(0.0f, 0.001f, 0.0f, 0.0f);
    std::cout << "  Tube 1: Va1 = " << r_ot_sig.Va1_6v6 << " V, Ia1 = " << (r_ot_sig.Ia_6v6_1 * 1e3) << " mA\n";
    std::cout << "  Tube 2: Va2 = " << r_ot_sig.Va2_6v6 << " V, Ia2 = " << (r_ot_sig.Ia_6v6_2 * 1e3) << " mA\n";
    std::cout << "  OT Port: v = " << r_ot_sig.v_ot << " V, Vsek = " << r_ot_sig.Vsek_ot << " V\n";
    std::cout << "  Powers : Pprim = " << r_ot_sig.Pprim_ot << " W, Psek = " << r_ot_sig.Psek_ot << " W, balance err = " << r_ot_sig.ot_power_res << " W\n";
    std::cout << "  Residuals: port KCL = " << r_ot_sig.ot_kcl_res << " V, max elec KCL = " << r_ot_sig.max_electrical_kcl_A << " A\n";

    const double expected_vsek_sig = (2.0 * r_ot_sig.v_ot) / c_ot.getTurnsRatio();
    const double expected_P_sig = (expected_vsek_sig * expected_vsek_sig) / 8.0;
    const bool t10b_ok = r_ot_sig.converged &&
                         std::abs(r_ot_sig.Vsek_ot - expected_vsek_sig) < 1e-12 &&
                         std::abs(r_ot_sig.Psek_ot - expected_P_sig) < 1e-12 &&
                         std::abs(r_ot_sig.ot_power_res) < 1e-12 &&
                         std::abs(r_ot_sig.ot_kcl_res) < 1e-11 &&
                         r_ot_sig.Psek_ot > 0.01 && r_ot_sig.Psek_ot < 5.0 &&
                         (r_ot_sig.Va1_6v6 > 420.0) && (r_ot_sig.Va2_6v6 < 420.0) &&
                         (r_ot_sig.Ia_6v6_1 > 0.005) && (r_ot_sig.Ia_6v6_2 > 0.005); // Both tubes conducting in push-pull

    if (!t10b_ok) {
        std::cerr << "FAIL: Test Case 10B small-signal push-pull check failed!\n";
        return 1;
    }
    std::cout << "  -> 10B: PASSED (Turns ratio translation verified, energy conservation |Psek - Pprim| < 1e-12 W)\n\n";

    // 10C. Large-Signal Overdrive & Knee Pull-Down
    std::cout << "10C. Large-Signal Overdrive & Knee Pull-Down (vVibIn = 0.15 V):\n";
    c_ot.reset();
    auto r_ot_ov = c_ot.solveCoupledStep(0.0f, 0.15f, 0.0f, 0.0f);
    std::cout << "  Tube 1 (Cutoff/Flyback)  : Va1 = " << r_ot_ov.Va1_6v6 << " V, Ia1 = " << (r_ot_ov.Ia_6v6_1 * 1e3)
              << " mA, Vg1 = " << r_ot_ov.Vg1_6v6 << " V\n";
    std::cout << "  Tube 2 (Knee conduction) : Va2 = " << r_ot_ov.Va2_6v6 << " V, Ia2 = " << (r_ot_ov.Ia_6v6_2 * 1e3)
              << " mA, Vg2 = " << r_ot_ov.Vg2_6v6 << " V, Ig2 = " << (r_ot_ov.Ig2_6v6 * 1e3) << " mA\n";
    std::cout << "  OT Port: v = " << r_ot_ov.v_ot << " V, Vsek = " << r_ot_ov.Vsek_ot << " V\n";
    std::cout << "  Powers : Pprim = " << r_ot_ov.Pprim_ot << " W, Psek = " << r_ot_ov.Psek_ot << " W, balance err = " << r_ot_ov.ot_power_res << " W\n";
    std::cout << "  Residuals: port KCL = " << r_ot_ov.ot_kcl_res << " V, max elec KCL = " << r_ot_ov.max_electrical_kcl_A << " A\n";

    const double expected_vsek_ov = (2.0 * r_ot_ov.v_ot) / c_ot.getTurnsRatio();
    const bool t10c_ok = r_ot_ov.converged &&
                         std::abs(r_ot_ov.Vsek_ot - expected_vsek_ov) < 1e-12 &&
                         std::abs(r_ot_ov.ot_power_res) < 1e-12 &&
                         std::abs(r_ot_ov.ot_kcl_res) < 1e-11 &&
                         r_ot_ov.Va1_6v6 > 700.0 && // High flyback voltage on cutoff side
                         r_ot_ov.Va2_6v6 < 120.0 && // Knee pull-down on conduction side
                         r_ot_ov.Psek_ot > 30.0;    // Peak push-pull output power

    if (!t10c_ok) {
        std::cerr << "FAIL: Test Case 10C large overdrive check failed!\n";
        return 1;
    }
    std::cout << "  -> 10C: PASSED (Knee pull-down Va2 < 120 V, flyback Va1 > 700 V, exact power balance < 1e-12 W)\n\n";

    // 10D. Multi-Step Dynamic Advance & State Commit (20 Overdrive + 100 Recovery Steps)
    std::cout << "10D. Multi-Step Dynamic Advance & State Commit (20 overdrive + 100 recovery steps):\n";
    c_ot.reset();
    bool all_steps_conv = true;
    double max_res_seq = 0.0;
    double max_power_err_seq = 0.0;

    for (int step = 0; step < 20; ++step) {
        auto r = c_ot.solveCoupledStep(0.0f, 0.15f, 0.0f, 0.0f);
        if (!r.converged) all_steps_conv = false;
        max_res_seq = std::max(max_res_seq, r.max_electrical_kcl_A);
        max_power_err_seq = std::max(max_power_err_seq, r.ot_power_res);
        c_ot.commitCoupledStep();
    }
    for (int step = 0; step < 100; ++step) {
        auto r = c_ot.solveCoupledStep(0.0f, 0.0f, 0.0f, 0.0f);
        if (!r.converged) all_steps_conv = false;
        max_res_seq = std::max(max_res_seq, r.max_electrical_kcl_A);
        max_power_err_seq = std::max(max_power_err_seq, r.ot_power_res);
        c_ot.commitCoupledStep();
    }

    auto r_end = c_ot.solveCoupledStep(0.0f, 0.0f, 0.0f, 0.0f);
    std::cout << "  Sequence result: all 120 steps converged = " << (all_steps_conv ? "YES" : "NO") << "\n";
    std::cout << "  Max electrical KCL residual across sequence = " << max_res_seq << " A\n";
    std::cout << "  Max power balance error across sequence = " << max_power_err_seq << " W\n";
    std::cout << "  Post-recovery state: v = " << r_end.v_ot << " V, Vsek = " << r_end.Vsek_ot
              << " V, Va1 = " << r_end.Va1_6v6 << " V, Va2 = " << r_end.Va2_6v6 << " V\n";

    const bool t10d_ok = all_steps_conv && max_res_seq < 1e-5 && max_power_err_seq < 1e-12;
    if (!t10d_ok) {
        std::cerr << "FAIL: Test Case 10D multi-step sequence check failed!\n";
        return 1;
    }
    std::cout << "  -> 10D: PASSED (All 120 steps converged, max res < 1e-5 A, exact energy conservation maintained)\n\n";

    std::cout << "-> Test Case 10: PASSED (Coupled 6V6/OT stage: DC, small-signal, overdrive and state commit verified)\n\n";

    // -------------------------------------------------------------------------
    // 11. TEST CASE 11: Closed Negative Feedback (NFB) Loop Verification
    // -------------------------------------------------------------------------
    std::cout << "--- 11. Test Case 11: Closed Negative Feedback (NFB) Loop Verification ---\n";
    std::cout << "Fender AB763 Degenerative Feedback Topology:\n";
    std::cout << "  Secondary to PI Node F via Rfb = 820 Ohm, shunt Rshunt = 47 Ohm\n";
    std::cout << "  Secondary total load: G_tot = 1/Rload + 1/Rfb, Isek = Vsek/Rload + Ifb\n";
    std::cout << "  Coupled port equation: v = (n^2 / (4*G_tot))*(Ia1 - Ia2) - (n / (2*G_tot*Rfb))*Vf\n";
    std::cout << "  Energy conservation: Pprim = v*(Ia1 - Ia2) = Psek = Pload + Pfb\n\n";

    Candidate c_nfb(true, true, true, true);
    c_nfb.prepare(44100.0);
    c_nfb.setOTParameters(420.0, 6600.0, 8.0, 415.0, 470.0);

    // 11A. Quiescent DC Operating Point (Zero Signal)
    std::cout << "11A. Quiescent DC Operating Point (vVibIn = 0 V):\n";
    auto r_nfb_dc = c_nfb.solveCoupledStep(0.0f, 0.0f, 0.0f, 0.0f);
    std::cout << "  Tube 1: Va1 = " << r_nfb_dc.Va1_6v6 << " V, Ia1 = " << (r_nfb_dc.Ia_6v6_1 * 1e3) << " mA\n";
    std::cout << "  Tube 2: Va2 = " << r_nfb_dc.Va2_6v6 << " V, Ia2 = " << (r_nfb_dc.Ia_6v6_2 * 1e3) << " mA\n";
    std::cout << "  OT Port: v = " << r_nfb_dc.v_ot << " V, Vsek = " << r_nfb_dc.Vsek_ot << " V\n";
    std::cout << "  PI Node F: Vf = " << r_nfb_dc.Vf << " V, Ifb = " << std::scientific << r_nfb_dc.Ifb_ot << " A\n";
    std::cout << std::fixed << std::setprecision(4);
    std::cout << "  Powers : Pprim = " << r_nfb_dc.Pprim_ot << " W, Psek = " << r_nfb_dc.Psek_ot
              << " W (Pload = " << r_nfb_dc.Pload_ot << " W, Pfb = " << r_nfb_dc.Pfb_ot << " W)\n";
    std::cout << std::scientific << std::setprecision(3);
    std::cout << "  Residuals (Units Separated):\n";
    std::cout << "    Max electrical KCL = " << r_nfb_dc.max_electrical_kcl_A << " A (< 1e-5 A limit)\n";
    std::cout << "    OT port KCL residual = " << r_nfb_dc.ot_kcl_res << " V\n";
    std::cout << "    Energy balance residual = " << r_nfb_dc.ot_power_res << " W\n";
    std::cout << std::fixed << std::setprecision(4);


    const bool t11a_ok = r_nfb_dc.converged &&
                         std::abs(r_nfb_dc.Va1_6v6 - 420.0) < 0.05 &&
                         std::abs(r_nfb_dc.Va2_6v6 - 420.0) < 0.05 &&
                         std::abs(r_nfb_dc.v_ot) < 0.05 &&
                         std::abs(r_nfb_dc.Vsek_ot) < 0.005 &&
                         r_nfb_dc.ot_power_res < 1e-12 &&
                         std::abs(r_nfb_dc.ot_kcl_res) < 1e-11 &&
                         r_nfb_dc.max_electrical_kcl_A < 1e-5;

    if (!t11a_ok) {
        std::cerr << "FAIL: Test Case 11A quiescent DC check failed!\n";
        return 1;
    }
    std::cout << "  -> 11A: PASSED (Quiescent DC equilibrium preserved with NFB active)\n\n";

    // 11B. Small-Signal Comparison: NFB OFF vs NFB ON (vVibIn = 1.0 mV)
    std::cout << "11B. Small-Signal Comparison (NFB OFF vs NFB ON, vVibIn = 0.001 V):\n";
    Candidate c_open(true, true, true, false); // NFB OFF
    c_open.prepare(44100.0);
    c_open.setOTParameters(420.0, 6600.0, 8.0, 415.0, 470.0);
    auto r_open_sig = c_open.solveCoupledStep(0.0f, 0.001f, 0.0f, 0.0f);

    c_nfb.reset();
    auto r_nfb_sig = c_nfb.solveCoupledStep(0.0f, 0.001f, 0.0f, 0.0f);

    std::cout << "  NFB OFF: v = " << r_open_sig.v_ot << " V, |Vsek| = " << std::abs(r_open_sig.Vsek_ot)
              << " V, Pload = " << r_open_sig.Psek_ot << " W\n";
    std::cout << "  NFB ON : v = " << r_nfb_sig.v_ot << " V, |Vsek| = " << std::abs(r_nfb_sig.Vsek_ot)
              << " V, Pload = " << r_nfb_sig.Pload_ot << " W, Pfb = " << r_nfb_sig.Pfb_ot
              << " W, Psek = " << r_nfb_sig.Psek_ot << " W\n";
    std::cout << "  Gain ratio (|Vsek_nfb| / |Vsek_open|) = " << (std::abs(r_nfb_sig.Vsek_ot) / std::abs(r_open_sig.Vsek_ot)) << "\n";
    std::cout << std::scientific << std::setprecision(3);
    std::cout << "  Energy balance residual = " << r_nfb_sig.ot_power_res << " W\n";
    std::cout << "  Max electrical KCL = " << r_nfb_sig.max_electrical_kcl_A << " A\n";
    std::cout << std::fixed << std::setprecision(4);

    const bool gain_reduced = std::abs(r_nfb_sig.Vsek_ot) < std::abs(r_open_sig.Vsek_ot);
    const bool power_reduced = r_nfb_sig.Pload_ot < r_open_sig.Psek_ot;
    const bool t11b_ok = r_nfb_sig.converged && gain_reduced && power_reduced &&
                         r_nfb_sig.ot_power_res < 1e-12 &&
                         std::abs(r_nfb_sig.ot_kcl_res) < 1e-11 &&
                         r_nfb_sig.max_electrical_kcl_A < 1e-5;

    if (!t11b_ok) {
        std::cerr << "FAIL: Test Case 11B small-signal gain reduction check failed!\n";
        return 1;
    }
    std::cout << "  -> 11B: PASSED (Degenerative gain reduction verified: |Vsek| " << std::abs(r_open_sig.Vsek_ot)
              << " V -> " << std::abs(r_nfb_sig.Vsek_ot) << " V, energy balance < 1e-12 W)\n\n";

    // 11C. Large-Signal Overdrive in Both Polarities (+150 mV and -150 mV)
    std::cout << "11C. Large-Signal Overdrive in Both Polarities (+150 mV and -150 mV):\n";
    c_nfb.reset();
    auto r_pos = c_nfb.solveCoupledStep(0.0f, 0.15f, 0.0f, 0.0f);
    c_nfb.reset();
    auto r_neg = c_nfb.solveCoupledStep(0.0f, -0.15f, 0.0f, 0.0f);

    std::cout << "  Positive Overdrive (+150 mV):\n";
    std::cout << "    Va1 = " << r_pos.Va1_6v6 << " V, Va2 = " << r_pos.Va2_6v6 << " V, v = " << r_pos.v_ot << " V, Vsek = " << r_pos.Vsek_ot << " V\n";
    std::cout << "    Ia1 = " << (r_pos.Ia_6v6_1*1e3) << " mA, Ia2 = " << (r_pos.Ia_6v6_2*1e3) << " mA\n";
    std::cout << "    Pload = " << r_pos.Pload_ot << " W, Pfb = " << r_pos.Pfb_ot << " W, Pprim = " << r_pos.Pprim_ot << " W\n";
    std::cout << std::scientific << std::setprecision(3);
    std::cout << "    Max electrical KCL = " << r_pos.max_electrical_kcl_A << " A, power balance err = " << r_pos.ot_power_res << " W\n";
    std::cout << std::fixed << std::setprecision(4);

    std::cout << "  Negative Overdrive (-150 mV):\n";
    std::cout << "    Va1 = " << r_neg.Va1_6v6 << " V, Va2 = " << r_neg.Va2_6v6 << " V, v = " << r_neg.v_ot << " V, Vsek = " << r_neg.Vsek_ot << " V\n";
    std::cout << "    Ia1 = " << (r_neg.Ia_6v6_1*1e3) << " mA, Ia2 = " << (r_neg.Ia_6v6_2*1e3) << " mA\n";
    std::cout << "    Pload = " << r_neg.Pload_ot << " W, Pfb = " << r_neg.Pfb_ot << " W, Pprim = " << r_neg.Pprim_ot << " W\n";
    std::cout << std::scientific << std::setprecision(3);
    std::cout << "    Max electrical KCL = " << r_neg.max_electrical_kcl_A << " A, power balance err = " << r_neg.ot_power_res << " W\n";
    std::cout << std::fixed << std::setprecision(4);

    const bool t11c_ok = r_pos.converged && r_neg.converged &&
                         r_pos.ot_power_res < 1e-12 && r_neg.ot_power_res < 1e-12 &&
                         std::abs(r_pos.ot_kcl_res) < 1e-11 && std::abs(r_neg.ot_kcl_res) < 1e-11 &&
                         r_pos.max_electrical_kcl_A < 1e-5 && r_neg.max_electrical_kcl_A < 1e-5 &&
                         r_pos.Va1_6v6 > 700.0 && r_pos.Va2_6v6 < 120.0 &&
                         r_neg.Va2_6v6 > 700.0 && r_neg.Va1_6v6 < 120.0;

    if (!t11c_ok) {
        std::cerr << "FAIL: Test Case 11C large-signal overdrive check failed!\n";
        return 1;
    }
    std::cout << "  -> 11C: PASSED (Bilateral overdrive converged, knee & flyback verified, exact power balance < 1e-12 W)\n\n";

    // 11D. Multi-Step Dynamic Advance & State Commit (20 Overdrive + 100 Recovery Steps)
    std::cout << "11D. Multi-Step Dynamic Advance & State Commit with NFB (20 overdrive + 100 recovery steps):\n";
    c_nfb.reset();
    bool all_nfb_conv = true;
    double max_elec_kcl_seq = 0.0;
    double max_power_err_nfb_seq = 0.0;

    for (int step = 0; step < 20; ++step) {
        const float in_sig = (step % 2 == 0) ? 0.15f : -0.15f; // Alternating large overdrive
        auto r = c_nfb.solveCoupledStep(0.0f, in_sig, 0.0f, 0.0f);
        if (!r.converged) all_nfb_conv = false;
        max_elec_kcl_seq = std::max(max_elec_kcl_seq, r.max_electrical_kcl_A);
        max_power_err_nfb_seq = std::max(max_power_err_nfb_seq, r.ot_power_res);
        c_nfb.commitCoupledStep();
    }
    for (int step = 0; step < 100; ++step) {
        auto r = c_nfb.solveCoupledStep(0.0f, 0.0f, 0.0f, 0.0f);
        if (!r.converged) all_nfb_conv = false;
        max_elec_kcl_seq = std::max(max_elec_kcl_seq, r.max_electrical_kcl_A);
        max_power_err_nfb_seq = std::max(max_power_err_nfb_seq, r.ot_power_res);
        c_nfb.commitCoupledStep();
    }

    auto r_nfb_end = c_nfb.solveCoupledStep(0.0f, 0.0f, 0.0f, 0.0f);
    std::cout << "  Sequence result: all 120 steps converged = " << (all_nfb_conv ? "YES" : "NO") << "\n";
    std::cout << std::scientific << std::setprecision(3);
    std::cout << "  Max electrical KCL across sequence = " << max_elec_kcl_seq << " A (< 1e-5 A limit)\n";
    std::cout << "  Max power balance error across sequence = " << max_power_err_nfb_seq << " W\n";
    std::cout << std::fixed << std::setprecision(4);
    std::cout << "  Post-recovery state: v = " << r_nfb_end.v_ot << " V, Vsek = " << r_nfb_end.Vsek_ot
              << " V, Va1 = " << r_nfb_end.Va1_6v6 << " V, Va2 = " << r_nfb_end.Va2_6v6 << " V\n";

    const bool t11d_ok = all_nfb_conv && max_elec_kcl_seq < 1e-5 && max_power_err_nfb_seq < 1e-12;
    if (!t11d_ok) {
        std::cerr << "FAIL: Test Case 11D multi-step sequence check failed!\n";
        return 1;
    }
    std::cout << "  -> 11D: PASSED (All 120 dynamic steps converged, single commit verified, exact power balance)\n\n";

    std::cout << "-> Test Case 11: PASSED (Closed AB763 NFB loop: DC, gain reduction, bilateral overdrive, sequence)\n\n";

    std::cout << "=================================================================================\n";
    std::cout << "  OVERALL VERIFICATION RESULT: ALL 11 TEST CASES PASSED\n";
    std::cout << "=================================================================================\n";

    return 0;
}
