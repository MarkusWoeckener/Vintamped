#include <iostream>
#include <iomanip>
#include <cmath>
#include <vector>
#include <array>
#include <string>
#include <algorithm>
#include <limits>

// Norman Koren Triode Model (single 12AT7 section)
struct TriodeKorenParameters {
    double mu = 60.0;       // Amplification factor
    double Kp = 400.0;      // Koren parameter Kp
    double Kvb = 300.0;     // Koren parameter Kvb
    double Kg = 850.0;      // Koren parameter Kg (single section: 2 * 425 from make12AT7ParallelParams())
    double Ex = 1.35;       // Exponent
    double Rg0 = 1000.0;    // Grid conduction resistance (Ohms)
};

inline double computeAnalyticalIa(double vgk, double vpk, const TriodeKorenParameters& p) noexcept {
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

inline double computeGridCurrent(double vgk, double Rg0) noexcept {
    if (vgk <= 0.0) return 0.0;
    return (vgk * vgk) / std::max(Rg0, 10.0);
}

// Circuit parameters for Fender Deluxe Reverb AB763 (C-FD) Phase Inverter
struct AB763PIParams {
    double Vc = 325.0;            // Supply C (+325V DC)
    double Ra1 = 82000.0;         // Anode V6A (Pin 1)
    double Ra2 = 100000.0;        // Anode V6B (Pin 6)
    double Rk = 470.0;            // Bias resistor (Cathode K to Tail T)
    double Rtail = 22000.0;       // Tail resistor (Tail T to Feedback F)
    double Rshunt = 47.0;         // Feedback shunt (Node F to Ground)
    double Rfb = 820.0;           // NFB resistor (Speaker 8-Ohm tap to Node F)
    double Rpi = 1.0e6;           // Grid leak V6A (Node Z to Tail T)
    double Rg2 = 1.0e6;           // Grid leak V6B (Node G2 to Tail T)
    double Cpi = 1.0e-9;          // Input coupling cap (Node Y to Node Z)
    double Cg2 = 0.1e-6;          // AC bypass cap (Node G2 to Node F [CORRECTED])
    TriodeKorenParameters tube;   // 12AT7 single section parameters
};

struct DCOperatingPoint {
    double Ia1 = 0.0;
    double Ia2 = 0.0;
    double Itail = 0.0;
    double Vc = 0.0;
    double Vp1 = 0.0;
    double Vp2 = 0.0;
    double Vk = 0.0;
    double Vt = 0.0;
    double Vf = 0.0;
    double Vz = 0.0;
    double Vg2 = 0.0;
    double Vgk1 = 0.0;
    double Vgk2 = 0.0;
    double Vpk1 = 0.0;
    double Vpk2 = 0.0;
    double Ig1 = 0.0;
    double Ig2 = 0.0;
    bool converged = false;
};

// 7-Node State vector: [Vz, Vg2, Vk, Vt, Vf, Vp1, Vp2]
enum NodeIndex {
    IDX_Z = 0,
    IDX_G2 = 1,
    IDX_K = 2,
    IDX_T = 3,
    IDX_F = 4,
    IDX_P1 = 5,
    IDX_P2 = 6,
    NUM_NODES = 7
};

using Vector7 = std::array<double, NUM_NODES>;
using Matrix7x7 = std::array<std::array<double, NUM_NODES>, NUM_NODES>;

// Linear solver for 7x7 system (Gaussian elimination with partial pivoting)
bool solveLinear7x7(Matrix7x7 A, Vector7 b, Vector7& x) {
    for (int col = 0; col < NUM_NODES; ++col) {
        int maxRow = col;
        double maxVal = std::abs(A[col][col]);
        for (int r = col + 1; r < NUM_NODES; ++r) {
            if (std::abs(A[r][col]) > maxVal) {
                maxVal = std::abs(A[r][col]);
                maxRow = r;
            }
        }
        if (maxVal < 1e-18) return false; // Singular

        if (maxRow != col) {
            std::swap(A[col], A[maxRow]);
            std::swap(b[col], b[maxRow]);
        }

        const double pivot = A[col][col];
        for (int r = col + 1; r < NUM_NODES; ++r) {
            const double factor = A[r][col] / pivot;
            for (int c = col; c < NUM_NODES; ++c) {
                A[r][c] -= factor * A[col][c];
            }
            b[r] -= factor * b[col];
        }
    }

    for (int col = NUM_NODES - 1; col >= 0; --col) {
        double sum = b[col];
        for (int c = col + 1; c < NUM_NODES; ++c) {
            sum -= A[col][c] * x[c];
        }
        x[col] = sum / A[col][col];
    }
    return true;
}

// 2D Newton-Raphson solver for exact DC operating point
DCOperatingPoint solveDCOperatingPoint(const AB763PIParams& p, int maxIter = 100) {
    const double Rf_eff = (p.Rshunt * p.Rfb) / (p.Rshunt + p.Rfb); // 47 || 820 ~ 44.452 Ohm

    double Ia1 = 0.0015;
    double Ia2 = 0.0015;
    bool converged = false;

    for (int iter = 0; iter < maxIter; ++iter) {
        auto evalResiduals = [&](double ia1, double ia2, double& r1, double& r2) {
            const double itot = ia1 + ia2;
            const double vf = itot * Rf_eff;
            const double vt = vf + itot * p.Rtail;
            const double vk = vt + itot * p.Rk;
            const double vgk = vt - vk; // = -itot * p.Rk

            const double vp1 = p.Vc - ia1 * p.Ra1;
            const double vp2 = p.Vc - ia2 * p.Ra2;
            const double vpk1 = vp1 - vk;
            const double vpk2 = vp2 - vk;

            const double ia1_tube = computeAnalyticalIa(vgk, vpk1, p.tube);
            const double ia2_tube = computeAnalyticalIa(vgk, vpk2, p.tube);

            r1 = ia1 - ia1_tube;
            r2 = ia2 - ia2_tube;
        };

        double r1 = 0.0, r2 = 0.0;
        evalResiduals(Ia1, Ia2, r1, r2);

        if (std::abs(r1) < 1e-14 && std::abs(r2) < 1e-14) {
            converged = true;
            break;
        }

        constexpr double dI = 1e-8;
        double r1_d1 = 0.0, r2_d1 = 0.0;
        evalResiduals(Ia1 + dI, Ia2, r1_d1, r2_d1);
        double r1_d2 = 0.0, r2_d2 = 0.0;
        evalResiduals(Ia1, Ia2 + dI, r1_d2, r2_d2);

        const double J11 = (r1_d1 - r1) / dI;
        const double J12 = (r1_d2 - r1) / dI;
        const double J21 = (r2_d1 - r2) / dI;
        const double J22 = (r2_d2 - r2) / dI;

        const double det = J11 * J22 - J12 * J21;
        if (std::abs(det) < 1e-20) break;

        const double dIa1 = -(J22 * r1 - J12 * r2) / det;
        const double dIa2 = -(-J21 * r1 + J11 * r2) / det;

        Ia1 += dIa1;
        Ia2 += dIa2;
    }

    DCOperatingPoint op;
    op.converged = converged;
    op.Ia1 = Ia1;
    op.Ia2 = Ia2;
    op.Itail = Ia1 + Ia2;
    op.Vc = p.Vc;
    op.Vf = op.Itail * Rf_eff;
    op.Vt = op.Vf + op.Itail * p.Rtail;
    op.Vk = op.Vt + op.Itail * p.Rk;
    op.Vz = op.Vt;
    op.Vg2 = op.Vt;
    op.Vp1 = p.Vc - Ia1 * p.Ra1;
    op.Vp2 = p.Vc - Ia2 * p.Ra2;
    op.Vgk1 = op.Vz - op.Vk;
    op.Vgk2 = op.Vg2 - op.Vk;
    op.Vpk1 = op.Vp1 - op.Vk;
    op.Vpk2 = op.Vp2 - op.Vk;
    op.Ig1 = computeGridCurrent(op.Vgk1, p.tube.Rg0);
    op.Ig2 = computeGridCurrent(op.Vgk2, p.tube.Rg0);

    return op;
}

// Full 7-Node KCL residual function
Vector7 evaluatePIResiduals(const Vector7& V,
                           double Vy, double Vspk,
                           double g_Cpi, double h_pi,
                           double g_Cg2, double h_g2,
                           const AB763PIParams& p,
                           double& out_Ia1, double& out_Ia2,
                           double& out_Ig1, double& out_Ig2,
                           double& out_iCpi, double& out_iCg2) {
    const double Vz  = V[IDX_Z];
    const double Vg2 = V[IDX_G2];
    const double Vk  = V[IDX_K];
    const double Vt  = V[IDX_T];
    const double Vf  = V[IDX_F];
    const double Vp1 = V[IDX_P1];
    const double Vp2 = V[IDX_P2];

    // Capacitor branch currents
    out_iCpi = g_Cpi * (Vy - Vz) - h_pi;
    out_iCg2 = g_Cg2 * (Vg2 - Vf) - h_g2;

    // Tube currents
    const double Vgk1 = Vz - Vk;
    const double Vpk1 = Vp1 - Vk;
    out_Ia1 = computeAnalyticalIa(Vgk1, Vpk1, p.tube);
    out_Ig1 = computeGridCurrent(Vgk1, p.tube.Rg0);

    const double Vgk2 = Vg2 - Vk;
    const double Vpk2 = Vp2 - Vk;
    out_Ia2 = computeAnalyticalIa(Vgk2, Vpk2, p.tube);
    out_Ig2 = computeGridCurrent(Vgk2, p.tube.Rg0);

    // KCL at all 7 nodes (Codex / physics formulation):
    Vector7 r{};
    // rZ  = (Vt - Vz)/Rpi + iCpi - Ig1
    r[IDX_Z]  = (Vt - Vz) / p.Rpi + out_iCpi - out_Ig1;
    // rG2 = (Vt - Vg2)/Rg2 - iCg2 - Ig2
    r[IDX_G2] = (Vt - Vg2) / p.Rg2 - out_iCg2 - out_Ig2;
    // rF  = (Vt - Vf)/Rtail + (Vspk - Vf)/Rfb - Vf/Rshunt + iCg2
    r[IDX_F]  = (Vt - Vf) / p.Rtail + (Vspk - Vf) / p.Rfb - Vf / p.Rshunt + out_iCg2;
    // rK  = Ia1 + Ig1 + Ia2 + Ig2 - (Vk - Vt)/Rk
    r[IDX_K]  = (out_Ia1 + out_Ig1 + out_Ia2 + out_Ig2) - (Vk - Vt) / p.Rk;
    // rT  = (Vk - Vt)/Rk + (Vz - Vt)/Rpi + (Vg2 - Vt)/Rg2 - (Vt - Vf)/Rtail
    r[IDX_T]  = (Vk - Vt) / p.Rk + (Vz - Vt) / p.Rpi + (Vg2 - Vt) / p.Rg2 - (Vt - Vf) / p.Rtail;
    // rP1 = (Vc - Vp1)/Ra1 - Ia1
    r[IDX_P1] = (p.Vc - Vp1) / p.Ra1 - out_Ia1;
    // rP2 = (Vc - Vp2)/Ra2 - Ia2
    r[IDX_P2] = (p.Vc - Vp2) / p.Ra2 - out_Ia2;

    return r;
}

// 7-Node Non-linear Newton-Raphson time-step solver
bool solveDynamicStep(Vector7& V,
                      double Vy, double Vspk,
                      double g_Cpi, double h_pi,
                      double g_Cg2, double h_g2,
                      const AB763PIParams& p,
                      int maxIter = 25,
                      double tol = 1e-12) {
    if (maxIter <= 0) return false; // Explicit disabled-solver guard

    // Strict finiteness check for all inputs and initial state
    if (!std::isfinite(Vy) || !std::isfinite(Vspk) ||
        !std::isfinite(g_Cpi) || !std::isfinite(h_pi) ||
        !std::isfinite(g_Cg2) || !std::isfinite(h_g2)) {
        return false;
    }
    for (int i = 0; i < NUM_NODES; ++i) {
        if (!std::isfinite(V[i])) return false;
    }

    double dummy_Ia1 = 0, dummy_Ia2 = 0, dummy_Ig1 = 0, dummy_Ig2 = 0, dummy_iCpi = 0, dummy_iCg2 = 0;

    for (int iter = 0; iter < maxIter; ++iter) {
        Vector7 r = evaluatePIResiduals(V, Vy, Vspk, g_Cpi, h_pi, g_Cg2, h_g2, p,
                                       dummy_Ia1, dummy_Ia2, dummy_Ig1, dummy_Ig2, dummy_iCpi, dummy_iCg2);

        double maxR = 0.0;
        for (int i = 0; i < NUM_NODES; ++i) {
            if (!std::isfinite(r[i])) return false;
            maxR = std::max(maxR, std::abs(r[i]));
        }
        if (maxR < tol) {
            for (int i = 0; i < NUM_NODES; ++i) {
                if (!std::isfinite(V[i])) return false;
            }
            return true; // Converged
        }

        // Numerical Jacobian matrix 7x7
        Matrix7x7 J{};
        constexpr double dV = 1e-7;
        for (int col = 0; col < NUM_NODES; ++col) {
            Vector7 V_pert = V;
            V_pert[col] += dV;
            Vector7 r_pert = evaluatePIResiduals(V_pert, Vy, Vspk, g_Cpi, h_pi, g_Cg2, h_g2, p,
                                                dummy_Ia1, dummy_Ia2, dummy_Ig1, dummy_Ig2, dummy_iCpi, dummy_iCg2);
            for (int row = 0; row < NUM_NODES; ++row) {
                const double deriv = (r_pert[row] - r[row]) / dV;
                if (!std::isfinite(deriv)) return false;
                J[row][col] = deriv;
            }
        }

        Vector7 deltaV{};
        if (!solveLinear7x7(J, r, deltaV)) {
            return false; // Singular matrix
        }

        for (int i = 0; i < NUM_NODES; ++i) {
            if (!std::isfinite(deltaV[i])) return false;
            V[i] -= deltaV[i];
            if (!std::isfinite(V[i])) return false;
        }
    }

    // Final residual check after maxIter
    Vector7 r = evaluatePIResiduals(V, Vy, Vspk, g_Cpi, h_pi, g_Cg2, h_g2, p,
                                   dummy_Ia1, dummy_Ia2, dummy_Ig1, dummy_Ig2, dummy_iCpi, dummy_iCg2);
    double maxR = 0.0;
    for (int i = 0; i < NUM_NODES; ++i) {
        if (!std::isfinite(r[i]) || !std::isfinite(V[i])) return false;
        maxR = std::max(maxR, std::abs(r[i]));
    }
    return (maxR < tol);
}

int main() {
    std::cout << "=================================================================\n";
    std::cout << "  AB763 Phase Inverter (LTP) Physical Verification Program\n";
    std::cout << "=================================================================\n\n";

    AB763PIParams params;

    std::cout << "--- 1. Parameters & Explicit Constitutive Equations ---\n";
    std::cout << "Model: Single 12AT7 section (ECC81)\n";
    std::cout << "mu=" << params.tube.mu << ", Kp=" << params.tube.Kp << ", Kvb=" << params.tube.Kvb
              << ", Kg=" << params.tube.Kg << ", Ex=" << params.tube.Ex << ", Rg0=" << params.tube.Rg0 << "\n";
    std::cout << "Circuit: Ra1=82k, Ra2=100k, Rk=470, Rtail=22k, Rshunt=47, Rfb=820\n";
    std::cout << "Connections: Cpi=1nF (Y->Z), Rg1=1M (Z->T), Rg2=1M (G2->T), Cg2=0.1uF (G2->F [CORRECTED])\n\n";

    // Step A: DC Operating point
    std::cout << "--- 2. Exact DC Operating Point Solution ---\n";
    const auto op = solveDCOperatingPoint(params, 100);
    if (!op.converged) {
        std::cerr << "FATAL: DC solver failed to converge!\n";
        return 1;
    }

    std::cout << std::fixed << std::setprecision(6);
    std::cout << "Vc  = " << std::setw(10) << op.Vc << " V\n";
    std::cout << "Vp1 = " << std::setw(10) << op.Vp1 << " V   (Werksplan mess: 170 V)\n";
    std::cout << "Vp2 = " << std::setw(10) << op.Vp2 << " V   (Werksplan mess: 180 V)\n";
    std::cout << "Vk  = " << std::setw(10) << op.Vk << " V   (Werksplan mess: 77.0 V)\n";
    std::cout << "Vt  = " << std::setw(10) << op.Vt << " V   (Werksplan mess: 75.5 V)\n";
    std::cout << "Vf  = " << std::setw(10) << op.Vf << " V\n";
    std::cout << "Vz  = " << std::setw(10) << op.Vz << " V\n";
    std::cout << "Vg2 = " << std::setw(10) << op.Vg2 << " V\n";
    std::cout << "Vgk1= " << std::setw(10) << op.Vgk1 << " V, Vgk2 = " << op.Vgk2 << " V\n";
    std::cout << "Ia1 = " << std::setw(10) << op.Ia1 * 1000.0 << " mA, Ia2 = " << op.Ia2 * 1000.0 << " mA\n";
    std::cout << "Itot= " << std::setw(10) << op.Itail * 1000.0 << " mA\n\n";

    // Constitutive verification at DC
    const double f_tube1_dc = computeAnalyticalIa(op.Vgk1, op.Vpk1, params.tube);
    const double f_tube2_dc = computeAnalyticalIa(op.Vgk2, op.Vpk2, params.tube);
    const double const_err1_dc = std::abs(op.Ia1 - f_tube1_dc);
    const double const_err2_dc = std::abs(op.Ia2 - f_tube2_dc);

    std::cout << std::scientific << std::setprecision(3);
    std::cout << "Constitutive Error V6A |Ia1 - f_tube1|: " << const_err1_dc << " A\n";
    std::cout << "Constitutive Error V6B |Ia2 - f_tube2|: " << const_err2_dc << " A\n";
    if (const_err1_dc > 1e-12 || const_err2_dc > 1e-12) {
        std::cerr << "FAIL: Constitutive tube equations violated at DC operating point!\n";
        return 1;
    }

    // Step B: Setup dynamic simulation
    constexpr double dt = 1.0 / 44100.0;
    const double g_Cpi = 2.0 * params.Cpi / dt;
    const double g_Cg2 = 2.0 * params.Cg2 / dt;
    constexpr double Vy_dc = 200.0;
    constexpr double Vspk_dc = 0.0;

    // Initial equilibrium companion histories
    double h_pi = g_Cpi * (Vy_dc - op.Vz);
    double h_g2 = g_Cg2 * (op.Vg2 - op.Vf);

    Vector7 V_state = { op.Vz, op.Vg2, op.Vk, op.Vt, op.Vf, op.Vp1, op.Vp2 };

    // TEST CASE 1: 10 Null-Signal Steps (must preserve DC point exactly)
    std::cout << "\n--- 3. Test Case 1: Null-Signal Dynamic Stepping (10 steps) ---\n";
    double max_null_dV = 0.0;
    double max_null_res = 0.0;
    double max_null_icap = 0.0;
    double max_null_const_err = 0.0;

    for (int step = 0; step < 10; ++step) {
        bool ok = solveDynamicStep(V_state, Vy_dc, Vspk_dc, g_Cpi, h_pi, g_Cg2, h_g2, params, 25, 1e-12);
        if (!ok) {
            std::cerr << "FAIL: Dynamic solver failed at null-signal step " << step << "\n";
            return 1;
        }

        double ia1 = 0, ia2 = 0, ig1 = 0, ig2 = 0, icpi = 0, icg2 = 0;
        Vector7 r = evaluatePIResiduals(V_state, Vy_dc, Vspk_dc, g_Cpi, h_pi, g_Cg2, h_g2, params,
                                       ia1, ia2, ig1, ig2, icpi, icg2);

        // Constitutive check
        double err1 = std::abs(ia1 - computeAnalyticalIa(V_state[IDX_Z] - V_state[IDX_K], V_state[IDX_P1] - V_state[IDX_K], params.tube));
        double err2 = std::abs(ia2 - computeAnalyticalIa(V_state[IDX_G2] - V_state[IDX_K], V_state[IDX_P2] - V_state[IDX_K], params.tube));
        max_null_const_err = std::max(max_null_const_err, std::max(err1, err2));

        for (int i = 0; i < NUM_NODES; ++i) {
            max_null_res = std::max(max_null_res, std::abs(r[i]));
        }
        max_null_icap = std::max(max_null_icap, std::max(std::abs(icpi), std::abs(icg2)));

        // Deviation from DC point
        double dV = 0.0;
        Vector7 V_dc = { op.Vz, op.Vg2, op.Vk, op.Vt, op.Vf, op.Vp1, op.Vp2 };
        for (int i = 0; i < NUM_NODES; ++i) {
            dV = std::max(dV, std::abs(V_state[i] - V_dc[i]));
        }
        max_null_dV = std::max(max_null_dV, dV);

        // Advance companion histories (Trapezoidal rule)
        h_pi = g_Cpi * (Vy_dc - V_state[IDX_Z]) + icpi;
        h_g2 = g_Cg2 * (V_state[IDX_G2] - V_state[IDX_F]) + icg2;
    }

    std::cout << "Null-Signal Max Node Voltage Deviation : " << max_null_dV << " V\n";
    std::cout << "Null-Signal Max KCL Residual (7 nodes) : " << max_null_res << " A\n";
    std::cout << "Null-Signal Max Constitutive Error     : " << max_null_const_err << " A\n";
    std::cout << "Null-Signal Max Capacitor Dynamic Current: " << max_null_icap << " A\n";

    if (max_null_dV > 1e-10 || max_null_res > 1e-10 || max_null_const_err > 1e-10 || max_null_icap > 1e-10) {
        std::cerr << "FAIL: Null-signal step failed to maintain DC equilibrium!\n";
        return 1;
    }
    std::cout << "-> Test Case 1: PASSED\n";

    // TEST CASE 2: Dynamic Perturbation Step (Vy = Vy_dc + 1.0 V)
    std::cout << "\n--- 4. Test Case 2: Dynamic Step Response (Vy = Vy_dc + 1.0V) ---\n";
    const double Vy_pert = Vy_dc + 1.0;
    bool ok_pert = solveDynamicStep(V_state, Vy_pert, Vspk_dc, g_Cpi, h_pi, g_Cg2, h_g2, params, 25, 1e-12);
    if (!ok_pert) {
        std::cerr << "FAIL: Dynamic solver failed on perturbation step!\n";
        return 1;
    }

    double ia1_p = 0, ia2_p = 0, ig1_p = 0, ig2_p = 0, icpi_p = 0, icg2_p = 0;
    Vector7 r_pert = evaluatePIResiduals(V_state, Vy_pert, Vspk_dc, g_Cpi, h_pi, g_Cg2, h_g2, params,
                                         ia1_p, ia2_p, ig1_p, ig2_p, icpi_p, icg2_p);

    double max_pert_res = 0.0;
    for (int i = 0; i < NUM_NODES; ++i) {
        max_pert_res = std::max(max_pert_res, std::abs(r_pert[i]));
    }
    double const_err1_p = std::abs(ia1_p - computeAnalyticalIa(V_state[IDX_Z] - V_state[IDX_K], V_state[IDX_P1] - V_state[IDX_K], params.tube));
    double const_err2_p = std::abs(ia2_p - computeAnalyticalIa(V_state[IDX_G2] - V_state[IDX_K], V_state[IDX_P2] - V_state[IDX_K], params.tube));

    std::cout << std::fixed << std::setprecision(6);
    std::cout << "Input Perturbation: deltaVy = +1.000000 V\n";
    std::cout << "Delta Vz  (Grid V6A input swing)  : " << std::setw(10) << (V_state[IDX_Z] - op.Vz) << " V\n";
    std::cout << "Delta Vk  (Common cathode swing)  : " << std::setw(10) << (V_state[IDX_K] - op.Vk) << " V\n";
    std::cout << "Delta Vt  (Tail tap swing)        : " << std::setw(10) << (V_state[IDX_T] - op.Vt) << " V\n";
    std::cout << "Delta Vf  (NFB node swing)        : " << std::setw(10) << (V_state[IDX_F] - op.Vf) << " V\n";
    std::cout << "Delta Vg2 (Grid V6B swing via Cg2): " << std::setw(10) << (V_state[IDX_G2] - op.Vg2) << " V\n";
    std::cout << "Delta Vp1 (Anode V6A, INVERTING)  : " << std::setw(10) << (V_state[IDX_P1] - op.Vp1) << " V\n";
    std::cout << "Delta Vp2 (Anode V6B, NON-INVERT) : " << std::setw(10) << (V_state[IDX_P2] - op.Vp2) << " V\n";
    std::cout << "Delta Ia1 (V6A current swing)     : " << std::setw(10) << (ia1_p - op.Ia1) * 1000.0 << " mA\n";
    std::cout << "Delta Ia2 (V6B current swing)     : " << std::setw(10) << (ia2_p - op.Ia2) * 1000.0 << " mA\n";
    std::cout << "Capacitor current iCpi            : " << std::setw(10) << icpi_p * 1000.0 << " mA\n";
    std::cout << "Capacitor current iCg2            : " << std::setw(10) << icg2_p * 1000.0 << " mA\n";

    std::cout << std::scientific << std::setprecision(3);
    std::cout << "Perturbation Max KCL Residual (7 nodes): " << max_pert_res << " A\n";
    std::cout << "Perturbation Constitutive Error V6A    : " << const_err1_p << " A\n";
    std::cout << "Perturbation Constitutive Error V6B    : " << const_err2_p << " A\n";

    // Verify dynamic response criteria:
    // 1. Vz must move positively (input drive)
    const bool vz_moves = (V_state[IDX_Z] - op.Vz) > 0.05;
    // 2. Vp1 must move negatively (inverting gain)
    const bool vp1_inverts = (V_state[IDX_P1] - op.Vp1) < -0.05;
    // 3. Vp2 must move positively (non-inverting gain of cathode-coupled triode)
    const bool vp2_noninverts = (V_state[IDX_P2] - op.Vp2) > 0.05;
    // 4. Residuals must be near machine precision
    const bool res_ok = (max_pert_res < 1e-10) && (const_err1_p < 1e-10) && (const_err2_p < 1e-10);

    if (!vz_moves || !vp1_inverts || !vp2_noninverts || !res_ok) {
        std::cerr << "FAIL: Dynamic perturbation step produced unphysical or non-converged response!\n";
        return 1;
    }
    std::cout << "-> Test Case 2: PASSED (Authentic LTP phase-splitting demonstrated)\n";

    // TEST CASE 3: Negative checks (disabled solver, NaN, +Inf guards)
    std::cout << "\n--- 5. Test Case 3: Negative Checks (Disabled solver, NaN, +Inf guards) ---\n";
    Vector7 V_bogus = V_state;
    bool ok_neg_disabled = solveDynamicStep(V_bogus, Vy_pert, Vspk_dc, g_Cpi, h_pi, g_Cg2, h_g2, params, 0 /* disabled */);
    std::cout << "Disabled solver (maxIter=0) returned : " << (ok_neg_disabled ? "TRUE (BAD)" : "FALSE (EXPECTED)") << "\n";

    constexpr double qnan = std::numeric_limits<double>::quiet_NaN();
    bool ok_neg_nan = solveDynamicStep(V_bogus, qnan, Vspk_dc, g_Cpi, h_pi, g_Cg2, h_g2, params, 25);
    std::cout << "NaN input solver (Vy=NaN) returned   : " << (ok_neg_nan ? "TRUE (BAD)" : "FALSE (EXPECTED)") << "\n";

    constexpr double pos_inf = std::numeric_limits<double>::infinity();
    bool ok_neg_inf = solveDynamicStep(V_bogus, pos_inf, Vspk_dc, g_Cpi, h_pi, g_Cg2, h_g2, params, 25);
    std::cout << "Inf input solver (Vy=+Inf) returned  : " << (ok_neg_inf ? "TRUE (BAD)" : "FALSE (EXPECTED)") << "\n";

    if (ok_neg_disabled || ok_neg_nan || ok_neg_inf) {
        std::cerr << "FAIL: Negative checks failed to reject invalid/disabled inputs!\n";
        return 1;
    }
    std::cout << "-> Test Case 3: PASSED (Disabled, NaN, and +Inf correctly rejected)\n";

    std::cout << "\n=================================================================\n";
    std::cout << "  OVERALL VERIFICATION RESULT: ALL 3 TEST CASES PASSED\n";
    std::cout << "=================================================================\n";
    return 0;
}
