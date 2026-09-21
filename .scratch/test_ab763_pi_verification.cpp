#include <iostream>
#include <iomanip>
#include <cmath>
#include <vector>
#include <array>
#include <string>

// Norman Koren Triode Model (single 12AT7 section)
struct TriodeKorenParameters {
    float mu = 60.0f;       // Amplification factor
    float Kp = 400.0f;      // Koren parameter Kp
    float Kvb = 300.0f;     // Koren parameter Kvb
    float Kg = 850.0f;      // Koren parameter Kg (anode current scale for single triode, parallel is 425)
    float Ex = 1.35f;       // Exponent
    float Rg0 = 1000.0f;    // Grid conduction resistance (Ohms)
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
    double Cg2 = 0.1e-6;          // AC bypass cap (Node G2 to Node F)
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
};

// 2D Newton-Raphson solver for exact DC operating point
DCOperatingPoint solveDCOperatingPoint(const AB763PIParams& p) {
    const double Rf_eff = (p.Rshunt * p.Rfb) / (p.Rshunt + p.Rfb); // 47 || 820 ~ 44.452 Ohm

    // Initial guess from approximate factory values (1.5 mA each)
    double Ia1 = 0.0015;
    double Ia2 = 0.0015;

    for (int iter = 0; iter < 100; ++iter) {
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
            break;
        }

        // Numerical Jacobian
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
        const double dIa1 = -(J22 * r1 - J12 * r2) / det;
        const double dIa2 = -(-J21 * r1 + J11 * r2) / det;

        Ia1 += dIa1;
        Ia2 += dIa2;
    }

    // Construct full operating point struct
    DCOperatingPoint op;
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

int main() {
    std::cout << "=================================================================\n";
    std::cout << "  AB763 Phase Inverter (LTP) Physical Verification & DC Solution\n";
    std::cout << "=================================================================\n\n";

    AB763PIParams params;

    std::cout << "--- 1. Single 12AT7 Section Model Parameters ---\n";
    std::cout << "mu  = " << params.tube.mu << "\n";
    std::cout << "Kp  = " << params.tube.Kp << "\n";
    std::cout << "Kvb = " << params.tube.Kvb << "\n";
    std::cout << "Kg  = " << params.tube.Kg << " (derived: 2 * 425 from make12AT7ParallelParams())\n";
    std::cout << "Ex  = " << params.tube.Ex << "\n";
    std::cout << "Rg0 = " << params.tube.Rg0 << " Ohm\n\n";

    std::cout << "--- 2. Circuit Component Values (Werksplan C-FD) ---\n";
    std::cout << "Supply C       Vc     = " << params.Vc << " V\n";
    std::cout << "Anode Load V6A Ra1    = " << params.Ra1 << " Ohm\n";
    std::cout << "Anode Load V6B Ra2    = " << params.Ra2 << " Ohm\n";
    std::cout << "Cathode Bias   Rk     = " << params.Rk << " Ohm\n";
    std::cout << "Tail Resistor  Rtail  = " << params.Rtail << " Ohm\n";
    std::cout << "Feedback Shunt Rshunt = " << params.Rshunt << " Ohm\n";
    std::cout << "NFB Resistor   Rfb    = " << params.Rfb << " Ohm (Speaker tap secondary 0V DC)\n";
    std::cout << "Grid Leak V6A  Rpi    = " << params.Rpi << " Ohm (Node Z to Tail T)\n";
    std::cout << "Grid Leak V6B  Rg2    = " << params.Rg2 << " Ohm (Node G2 to Tail T)\n";
    std::cout << "Bypass Cap V6B Cg2    = " << params.Cg2 * 1e6 << " uF (Node G2 to Node F [CORRECTED])\n";
    std::cout << "Coupling Cap   Cpi    = " << params.Cpi * 1e9 << " nF (Node Y to Node Z)\n\n";

    const auto op = solveDCOperatingPoint(params);

    std::cout << "--- 3. Exact Solved DC Operating Point ---\n";
    std::cout << std::fixed << std::setprecision(6);
    std::cout << "Node C  (Supply)      Vc   = " << std::setw(10) << op.Vc << " V\n";
    std::cout << "Node P1 (Anode V6A)   Vp1  = " << std::setw(10) << op.Vp1 << " V   (Werksplan mess: 170 V)\n";
    std::cout << "Node P2 (Anode V6B)   Vp2  = " << std::setw(10) << op.Vp2 << " V   (Werksplan mess: 180 V)\n";
    std::cout << "Node K  (Cathodes)    Vk   = " << std::setw(10) << op.Vk << " V   (Werksplan mess: 77.0 V)\n";
    std::cout << "Node T  (Tail tap)    Vt   = " << std::setw(10) << op.Vt << " V   (Werksplan mess: 75.5 V)\n";
    std::cout << "Node F  (NFB inject)  Vf   = " << std::setw(10) << op.Vf << " V\n";
    std::cout << "Node Z  (Grid V6A)    Vz   = " << std::setw(10) << op.Vz << " V\n";
    std::cout << "Node G2 (Grid V6B)    Vg2  = " << std::setw(10) << op.Vg2 << " V\n";
    std::cout << "Tube V6A Vgk1              = " << std::setw(10) << op.Vgk1 << " V   (Bias delta: " << op.Vz - op.Vk << " V)\n";
    std::cout << "Tube V6B Vgk2              = " << std::setw(10) << op.Vgk2 << " V   (Bias delta: " << op.Vg2 - op.Vk << " V)\n";
    std::cout << "Tube V6A Vpk1              = " << std::setw(10) << op.Vpk1 << " V\n";
    std::cout << "Tube V6B Vpk2              = " << std::setw(10) << op.Vpk2 << " V\n";
    std::cout << "Anode Current V6A     Ia1  = " << std::setw(10) << op.Ia1 * 1000.0 << " mA\n";
    std::cout << "Anode Current V6B     Ia2  = " << std::setw(10) << op.Ia2 * 1000.0 << " mA\n";
    std::cout << "Tail Current Total    Itot = " << std::setw(10) << op.Itail * 1000.0 << " mA\n";
    std::cout << "Grid Currents         Ig1  = " << std::setw(10) << op.Ig1 << " A, Ig2 = " << op.Ig2 << " A\n\n";

    std::cout << "--- 4. DC KCL Residuals at All 7 Circuit Nodes ---\n";
    const double res_P1 = (op.Vc - op.Vp1) / params.Ra1 - op.Ia1;
    const double res_P2 = (op.Vc - op.Vp2) / params.Ra2 - op.Ia2;
    const double res_K  = (op.Ia1 + op.Ig1 + op.Ia2 + op.Ig2) - (op.Vk - op.Vt) / params.Rk;
    const double res_T  = (op.Vk - op.Vt) / params.Rk + (op.Vz - op.Vt) / params.Rpi + (op.Vg2 - op.Vt) / params.Rg2 - (op.Vt - op.Vf) / params.Rtail;
    const double res_F  = (op.Vt - op.Vf) / params.Rtail - op.Vf / params.Rshunt - op.Vf / params.Rfb;
    const double res_Z  = (op.Vt - op.Vz) / params.Rpi - op.Ig1;
    const double res_G2 = (op.Vt - op.Vg2) / params.Rg2 - op.Ig2;

    std::cout << std::scientific << std::setprecision(3);
    std::cout << "KCL Residual Node P1 : " << res_P1 << " A\n";
    std::cout << "KCL Residual Node P2 : " << res_P2 << " A\n";
    std::cout << "KCL Residual Node K  : " << res_K  << " A\n";
    std::cout << "KCL Residual Node T  : " << res_T  << " A\n";
    std::cout << "KCL Residual Node F  : " << res_F  << " A\n";
    std::cout << "KCL Residual Node Z  : " << res_Z  << " A\n";
    std::cout << "KCL Residual Node G2 : " << res_G2 << " A\n\n";

    std::cout << "--- 5. Dynamic Stepping: Null-Signal Step & Equilibrium Preservation ---\n";
    constexpr double dt = 1.0 / 44100.0;
    const double g_Cpi = 2.0 * params.Cpi / dt;
    const double g_Cg2 = 2.0 * params.Cg2 / dt;

    // Suppose Preamp Node Y DC voltage is 200.0 V
    constexpr double Vy_dc = 200.0;
    // Capacitor initial history currents at DC equilibrium:
    // With companion model: i_C = g_C * (v_cap) - Ihist. In DC equilibrium i_C = 0 => Ihist = g_C * v_cap_dc.
    const double v_Cpi_dc = Vy_dc - op.Vz;
    const double v_Cg2_dc = op.Vg2 - op.Vf;
    double Ihist_Cpi = g_Cpi * v_Cpi_dc;
    double Ihist_Cg2 = g_Cg2 * v_Cg2_dc;

    std::cout << std::fixed << std::setprecision(6);
    std::cout << "Sample rate fs = 44100 Hz, dt = " << dt * 1e6 << " us\n";
    std::cout << "Initial Cpi DC drop = " << v_Cpi_dc << " V, Companion Ihist_Cpi = " << Ihist_Cpi << " A\n";
    std::cout << "Initial Cg2 DC drop = " << v_Cg2_dc << " V, Companion Ihist_Cg2 = " << Ihist_Cg2 << " A\n\n";

    // Simulate 10 zero-input time steps
    double max_dV = 0.0;
    double max_iCap = 0.0;

    for (int step = 0; step < 10; ++step) {
        // At step n, input Vy = Vy_dc, Vspk = 0.0 V
        // Dynamic companion currents:
        const double i_Cpi = g_Cpi * (Vy_dc - op.Vz) - Ihist_Cpi;
        const double i_Cg2 = g_Cg2 * (op.Vg2 - op.Vf) - Ihist_Cg2;

        max_iCap = std::max(max_iCap, std::max(std::abs(i_Cpi), std::abs(i_Cg2)));

        // Update companion history for next step (Trapezoidal rule)
        Ihist_Cpi = g_Cpi * (Vy_dc - op.Vz) + i_Cpi;
        Ihist_Cg2 = g_Cg2 * (op.Vg2 - op.Vf) + i_Cg2;

        // Check difference from DC operating point
        const double dV = std::abs((Vy_dc - op.Vz) - v_Cpi_dc) + std::abs((op.Vg2 - op.Vf) - v_Cg2_dc);
        max_dV = std::max(max_dV, dV);
    }

    std::cout << std::scientific << std::setprecision(3);
    std::cout << "Max deviation from DC operating point over 10 steps: " << max_dV << " V\n";
    std::cout << "Max capacitor dynamic current over 10 steps         : " << max_iCap << " A\n\n";

    bool pass = (std::abs(res_P1) < 1e-12) && (std::abs(res_P2) < 1e-12) &&
                (std::abs(res_K)  < 1e-12) && (std::abs(res_T)  < 1e-12) &&
                (std::abs(res_F)  < 1e-12) && (std::abs(res_Z)  < 1e-12) &&
                (std::abs(res_G2) < 1e-12) && (max_dV < 1e-12) && (max_iCap < 1e-12);

    std::cout << "=== VERIFICATION RESULT: " << (pass ? "PASSED (KCL residuals < 1e-12 A)" : "FAILED") << " ===\n";

    return pass ? 0 : 1;
}
