#include "dsp/wdf/Triode12AX7.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <iomanip>
#include <iostream>

namespace {
struct Point { double vg, vp, current; };
// GE12AX7 ET-T509B (June1953), page3. Exact independent holdout coordinates
// from docs/reference-data/ge12ax7/ge12ax7-points.json (21) and -extra.json (10).
// Current is amperes. These points must remain excluded from table generation.
constexpr Point reference[] = {
    {0, 26.747225037881464, 0.00076369257950530036},
    {-0.5, 72.837129519818987, 0.00076369257950530036},
    {-1, 122.18463696788511, 0.00076369257950530036},
    {-1.5, 171.61427010008038, 0.00076369257950530036},
    {-2, 220.46363649035189, 0.00076369257950530036},
    {-2.5, 271.37943141407618, 0.00076369257950530036},
    {-3, 320.92143595297711, 0.00076369257950530036},
    {-3.5, 367.65947043154546, 0.00076369257950530036},
    {-4, 413.93584674192709, 0.00076369257950530036},
    {0, 55.420361111085008, 0.00125839222614841},
    {-0.5, 103.24973016950436, 0.00125839222614841},
    {-1, 153.56595646338425, 0.00125839222614841},
    {-1.5, 203.90907676035448, 0.00125839222614841},
    {-2, 252.64332230052668, 0.00125839222614841},
    {-2.5, 304.06291045803073, 0.00125839222614841},
    {-3, 357.02284148451508, 0.00125839222614841},
    {0, 105.95602727528694, 0.0022477915194346288},
    {-0.5, 154.50928503172022, 0.0022477915194346288},
    {-1, 205.98869740498736, 0.0022477915194346288},
    {-1.5, 258.08884224256235, 0.0022477915194346288},
    {-2, 307.62329289433148, 0.0022477915194346288},
    {-0.5, 16.524260111029953, 0.00012058303886925794},
    {-1, 60.596265076889665, 0.00012058303886925794},
    {-1.5, 107.15119989998091, 0.00012058303886925794},
    {-2, 156.18906458030369, 0.00012058303886925794},
    {-2.5, 202.74399940339495, 0.00012058303886925794},
    {-3, 247.43673683356255, 0.00012058303886925794},
    {-3.5, 297.0953339781932, 0.00012058303886925794},
    {-4, 336.82221169389771, 0.00012058303886925794},
    {-4.5, 378.41128680252586, 0.00012058303886925794},
    {-5, 422.48329176838558, 0.00012058303886925794}
};
static_assert(std::size(reference) == 31);
bool valid(double current, double gm, double gp) {
    return std::isfinite(current) && std::isfinite(gm) && std::isfinite(gp)
        && current >= 0 && gm >= -1e-9 && gp >= -1e-9;
}
}

int main() {
    dsp::wdf::Triode2DLUT tube(dsp::wdf::makeDataSheet12AX7Params());
    int failures = 0;
    double worstRelative = 0, worstAbsolute = 0, lowCurrentWorst = 0;
    std::cout << std::setprecision(12);
    for (const auto& p : reference) {
        double current, gm, gp;
        tube.lookupIaAndDerivativesDouble(p.vg, p.vp, current, gm, gp);
        const double error = std::abs(current - p.current);
        // Fixed before integration:10% or20uA scan-reading allowance.
        const bool pass = valid(current, gm, gp)
            && error <= std::max(.1 * p.current, 20e-6);
        failures += !pass;
        worstRelative = std::max(worstRelative, error / p.current);
        worstAbsolute = std::max(worstAbsolute, error);
        if (p.current < .2e-3) lowCurrentWorst = std::max(lowCurrentWorst, error);
        std::cout << "curve vg=" << p.vg << " vp=" << p.vp
                  << " reference_A=" << p.current << " actual_A=" << current
                  << " pass=" << pass << std::endl;
    }
    // Independent GE page1 nominal points: Vg,Vp,Ia(A),gm(S),rp(Ohm).
    for (const auto& p : {std::array<double,5>{-1,100,.0005,.00125,80000},
                         std::array<double,5>{-2,250,.0012,.0016,62500}}) {
        double current, gm, gp;
        tube.lookupIaAndDerivativesDouble(p[0],p[1],current,gm,gp);
        const bool pass = valid(current,gm,gp) && gp > 0
            && std::abs(current/p[2]-1) <= .05
            && std::abs(gm/p[3]-1) <= .1
            && std::abs((1/gp)/p[4]-1) <= .1;
        failures += !pass;
        std::cout << "nominal vg=" << p[0] << " vp=" << p[1]
                  << " Ia_mA=" << current*1000 << " gm_mS=" << gm*1000
                  << " rp=" << 1/gp << " pass=" << pass << std::endl;
    }
    int badGrid = 0;
    const auto& grid = dsp::wdf::Triode2DLUT::getSharedTableDataSheet12AX7().table;
    for (int g = 0; g < 256; ++g) for (int a = 0; a < 256; ++a) {
        double current, gm, gp;
        tube.lookupIaAndDerivativesDouble(-30.+36.*g/255.,500.*a/255.,current,gm,gp);
        const double cell = grid[g][a];
        // Compare stored currents exactly. Summed double interpolation of a
        // flat plateau can differ by rounding (observed <=8.5e-22A).
        badGrid += !valid(current,gm,gp) || (a == 0 && current != 0)
            || !std::isfinite(cell) || cell < 0 || (a == 0 && cell != 0)
            || (g > 0 && cell < grid[g-1][a])
            || (a > 0 && cell < grid[g][a-1]);
    }
    int badBoundary = 0;
    for (double g : {-100.,-31.,-30.,-20.,-10.,-5.,-2.,-1.,0.,6.,10.,100.})
        for (double a : {-100.,0.,.1,100.,250.,499.,500.,501.,1000.,2000.}) {
            double current, gm, gp;
            tube.lookupIaAndDerivativesDouble(g,a,current,gm,gp);
            badBoundary += !valid(current,gm,gp)
                || ((a <= 0 || g < -30) && current != 0);
        }
    failures += (badGrid != 0) + (badBoundary != 0);
    std::cout << "full_grid_points=65536 bad_grid=" << badGrid
              << " boundary_points=120 bad_boundary=" << badBoundary << std::endl;
    std::cout << "holdout_points=31 max_relative=" << worstRelative
              << " max_abs_A=" << worstAbsolute
              << " lowcurrent_max_abs_A=" << lowCurrentWorst
              << " failures=" << failures << std::endl;
    return failures ? 1 : 0;
}
