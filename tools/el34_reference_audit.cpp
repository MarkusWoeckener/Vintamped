#include <iostream>
#include <iomanip>
#include <fstream>
#include <vector>
#include <string>
#include <sstream>
#include <cmath>
#include <algorithm>
#include <filesystem>
#include "dsp/circuits/poweramps/PowerampEL34.h"

struct AuditRow {
    std::string sheet;           // e.g. "Sheet 256-1 p. 1"
    int pdfPage;                 // 1, 2, 6, 7, 8
    std::string curveOrDesc;     // e.g. "Characteristics (Anchor)"
    std::string plottedDomain;   // Plotted curve range or table specification
    std::string pixelCoords;     // Pixel coordinates and uncertainty derivation in calibrated image
    float Vak;                   // V (anode to cathode)
    float Vsk;                   // V (screen grid to cathode)
    float Vgk;                   // V (control grid to cathode)
    std::string tubeRef;         // "Single" or "Single (in Pair)"

    // Anode current
    float srcIa;                 // mA (nominal or center reading)
    float tolIa;                 // ± mA reading uncertainty (or 0.0 for nominal table anchor)
    float modIa;                 // mA model prediction (evaluatePinCurrents)
    float branchIa;              // mA model prediction (solveBranch)
    float diffIa;                // mA (modIa - srcIa)
    float pctIa;                 // % ((modIa - srcIa) / srcIa * 100)

    // Screen current
    bool hasSrcIg2;              // true if source data exists, false if open/gap
    float srcIg2;                // mA
    float tolIg2;                // ± mA reading uncertainty (or 0.0 for nominal table anchor)
    float modIg2;                // mA model prediction (evaluatePinCurrents)
    float branchIg2;             // mA model prediction (solveBranch)
    float diffIg2;               // mA
    float pctIg2;                // %

    std::string notes;           // Status / provenance notes
};

int main(int argc, char** argv) {
    using Poweramp = dsp::circuits::poweramps::PowerampEL34;
    std::vector<AuditRow> rows;
    bool solverDivergence = false;

    auto verifyAndAddRow = [&](const std::string& sheet, int pdfPage,
                               const std::string& curve, const std::string& domain,
                               const std::string& coords,
                               float Vak, float Vsk, float Vgk,
                               const std::string& tubeRef,
                               float srcIa, float tolIa,
                               bool hasSrcIg2, float srcIg2, float tolIg2,
                               const std::string& notes)
    {
        float modIaA = 0.0f;
        float modIg2A = 0.0f;
        Poweramp::evaluatePinCurrents(Vak, Vsk, Vgk, modIaA, modIg2A);

        // Verify production solveBranch path at exact inverse rails
        const float vSupply = Vak + Poweramp::kRLTube * modIaA;
        const float vScreenRail = Vsk + 1000.0f * modIg2A;
        const float vDrive = Vgk - Poweramp::kVBias;
        const auto branchRes = Poweramp::solveBranch(vDrive, vSupply, vScreenRail, Vak, Vsk, false);

        const float modIa = modIaA * 1000.0f;
        const float modIg2 = modIg2A * 1000.0f;
        const float branchIa = branchRes.iAnodeSingle * 1000.0f;
        const float branchIg2 = branchRes.iScreenSingle * 1000.0f;

        if (!std::isfinite(modIa) || !std::isfinite(modIg2) ||
            !std::isfinite(branchIa) || !std::isfinite(branchIg2) ||
            std::abs(modIa - branchIa) > 1e-3f ||
            std::abs(modIg2 - branchIg2) > 1e-3f)
        {
            std::cerr << "ERROR: Production solver divergence at " << sheet << " / " << curve
                      << ": pin=(" << modIa << ", " << modIg2 << ") mA vs branch=("
                      << branchIa << ", " << branchIg2 << ") mA\n";
            solverDivergence = true;
        }

        const float diffIa = modIa - srcIa;
        const float pctIa = (srcIa != 0.0f) ? (diffIa / srcIa * 100.0f) : 0.0f;
        const float diffIg2 = hasSrcIg2 ? (modIg2 - srcIg2) : 0.0f;
        const float pctIg2 = (hasSrcIg2 && srcIg2 != 0.0f) ? (diffIg2 / srcIg2 * 100.0f) : 0.0f;

        rows.push_back({
            sheet, pdfPage, curve, domain, coords,
            Vak, Vsk, Vgk, tubeRef,
            srcIa, tolIa, modIa, branchIa, diffIa, pctIa,
            hasSrcIg2, srcIg2, tolIg2, modIg2, branchIg2, diffIg2, pctIg2,
            notes
        });
    };

    auto addPushPullCircuitRow = [&](const std::string& sheet, int pdfPage,
                                     const std::string& desc,
                                     float Vb, float Vgk, float Rg2Common,
                                     float srcIaSingle, float srcIg2Single,
                                     const std::string& notes)
    {
        // 1. Direct evaluation at datasheet nominal screen drop (2 * Ig2_nom * Rg2_common)
        const float expScreenDrop = 2.0f * (srcIg2Single / 1000.0f) * Rg2Common;
        const float Vsk_pin = Vb - expScreenDrop;
        const float Vak_pin = Vb;

        std::ostringstream ssPin;
        ssPin << std::fixed << std::setprecision(2) << Vsk_pin;

        verifyAndAddRow(
            sheet, pdfPage,
            desc + " (Pin-Condition: Vsk=" + ssPin.str() + "V)",
            "Tabular Push-Pull Operating Conditions (Two Valves)",
            "Table p. 2 (nominal center value)",
            Vak_pin, Vsk_pin, Vgk, "Single (in Pair)",
            srcIaSingle, 0.0f,
            true, srcIg2Single, 0.0f,
            notes + " [Tabellennennwert ohne Ableseunsicherheit]"
        );

        // 2. Self-consistent circuit solution: Vsk + 2 * Ig2(Vb, Vsk, Vgk) * Rg2Common = Vb
        float vsk_sc = Vsk_pin;
        for (int it = 0; it < 30; ++it) {
            float ia_test = 0.0f, ig2_test = 0.0f;
            Poweramp::evaluatePinCurrents(Vb, vsk_sc, Vgk, ia_test, ig2_test);
            const float f = vsk_sc + 2.0f * ig2_test * Rg2Common - Vb;
            vsk_sc -= f * 0.5f;
            if (std::abs(f) < 1e-4f) break;
        }

        std::ostringstream ssVsk;
        ssVsk << std::fixed << std::setprecision(2) << vsk_sc;

        verifyAndAddRow(
            sheet, pdfPage,
            desc + " (Self-Consistent: Vsk=" + ssVsk.str() + "V)",
            "Tabular Push-Pull Operating Conditions (Two Valves)",
            "Table p. 2 (self-consistent Rg2=" + std::to_string(static_cast<int>(Rg2Common)) + "R)",
            Vb, vsk_sc, Vgk, "Single (in Pair)",
            srcIaSingle, 0.0f,
            true, srcIg2Single, 0.0f,
            "Selbstkonsistente Loesung mit gemeinsamem Rg2=" + std::to_string(static_cast<int>(Rg2Common)) + " Ohm"
        );
    };

    // =========================================================================
    // SECTION 1: Sheet 256-1 p. 1 CHARACTERISTICS & CLASS A ANCHOR POINT
    // =========================================================================
    verifyAndAddRow("Sheet 256-1 p. 1", 1, "Characteristics (Anchor)",
                    "Tabular Characteristics (Va=Vg2=250V, Vg1=-13.5V)",
                    "Table p. 1 (nominal center value)",
                    250.0f, 250.0f, -13.5f, "Single",
                    100.0f, 0.0f,
                    true, 14.9f, 0.0f,
                    "Fester Referenzanker (Tabellennennwert ohne Ableseunsicherheit)");

    // =========================================================================
    // SECTION 2: Sheet 256-2 p. 2 PUSH-PULL OPERATING CONDITIONS (Fixed Bias)
    // =========================================================================
    addPushPullCircuitRow("Sheet 256-2 p. 2", 2, "Push-Pull Fixed Bias Vb=425V",
                          425.0f, -38.0f, 1000.0f,
                          30.0f, 4.4f,
                          "Rg2=1k comm, Vb=425V, Vgk=-38V (Io=2x30mA, Ig2(0)=2x4.4mA)");

    addPushPullCircuitRow("Sheet 256-2 p. 2", 2, "Push-Pull Fixed Bias Vb=375V",
                          375.0f, -32.0f, 470.0f,
                          35.0f, 4.7f,
                          "Rg2=470R comm, Vb=375V, Vgk=-32V (Io=2x35mA, Ig2(0)=2x4.7mA)");

    // =========================================================================
    // SECTION 3: Sheet 1056-6 p. 6 Va = Vg2 Kennlinien (Ia & Ig2 vs Vg1)
    // Calibrated on .scratch/annotated_p6.png (1400x2440):
    //   X grid lines (2V/div): 0V=1234.0, -8V=1105.0, -10V=1070.5, -15V=989.5, -20V=907.5, -24V=840.0, -30V=744.0, -38V=612.0 (~16.37 px/V)
    //   Y grid lines (5mA/div): 0mA=2022.0, 50mA=1696.5, 100mA=1372.5, 150mA=1044.5, 200mA=720.5 (~6.508 px/mA)
    //   Uncertainty formula: tol = round_0.5( sqrt((0.5*w_y)^2 + (slope*dx_pos)^2 + dy_grid^2) / 6.508 )
    // =========================================================================
    verifyAndAddRow("Sheet 1056-6 p. 6", 6, "Curve 1 (Va=Vg2=250V, Vg1=-8V)",
                    "Vg1 in [-32V, -6.5V] (oberster gesicherter 2V-Rasterpunkt -8V)",
                    "annotated_p6.png: x=1105, y_Ia=996 (w=30px, dx=1.5px), y_Ig2=1897 (w=6px)",
                    250.0f, 250.0f, -8.0f, "Single",
                    157.5f, 3.0f,
                    true, 19.2f, 1.0f,
                    "S. 6 Kurve 1 oberster gesicherter 2V-Rasterschnittpunkt (Kurve endet bei -6.5V/188mA)");

    verifyAndAddRow("Sheet 1056-6 p. 6", 6, "Curve 1 (Va=Vg2=250V, Vg1=-10V)",
                    "Vg1 in [-32V, -6.5V]",
                    "annotated_p6.png: x=1071, y_Ia=1215 (w=27px, dx=1.5px), y_Ig2=1925 (w=6px)",
                    250.0f, 250.0f, -10.0f, "Single",
                    124.1f, 2.5f,
                    true, 14.9f, 1.0f,
                    "S. 6 Kurve 1 (vgl. S. 7 Sheet 357-7 bei Va=250V: Ia=128.0mA)");

    verifyAndAddRow("Sheet 1056-6 p. 6", 6, "Curve 1 (Va=Vg2=250V, Vg1=-15V)",
                    "Vg1 in [-32V, -6.5V]",
                    "annotated_p6.png: x=990, y_Ia=1590 (w=18px, dx=2.0px Halbraster), y_Ig2=1973 (w=6px)",
                    250.0f, 250.0f, -15.0f, "Single",
                    66.4f, 2.0f,
                    true, 7.6f, 1.0f,
                    "S. 6 Kurve 1 (konsistent mit S. 7 Sheet 357-7 bei Va=250V: Ia=68.0mA)");

    verifyAndAddRow("Sheet 1056-6 p. 6", 6, "Curve 1 (Va=Vg2=250V, Vg1=-20V)",
                    "Vg1 in [-32V, -6.5V]",
                    "annotated_p6.png: x=908, y_Ia=1838 (w=9px, dx=1.5px), y_Ig2=2001 (w=6px)",
                    250.0f, 250.0f, -20.0f, "Single",
                    28.4f, 1.5f,
                    true, 3.2f, 1.0f,
                    "S. 6 Kurve 1 (konsistent mit S. 7 Sheet 357-7 bei Va=250V: Ia=29.0mA)");

    verifyAndAddRow("Sheet 1056-6 p. 6", 6, "Curve 2 (Va=Vg2=375V, Vg1=-20V)",
                    "Vg1 in [-46V, -16.5V]",
                    "annotated_p6.png: x=908, y_Ia=1136 (w=24px, dx=1.5px), y_Ig2=1913 (w=6px)",
                    375.0f, 375.0f, -20.0f, "Single",
                    136.0f, 2.5f,
                    true, 16.8f, 1.0f,
                    "S. 6 Kurve 2");

    verifyAndAddRow("Sheet 1056-6 p. 6", 6, "Curve 2 (Va=Vg2=375V, Vg1=-30V)",
                    "Vg1 in [-46V, -16.5V]",
                    "annotated_p6.png: x=744, y_Ia=1728 (w=12px, dx=1.5px), y_Ig2=1985 (w=6px)",
                    375.0f, 375.0f, -30.0f, "Single",
                    45.2f, 1.5f,
                    true, 5.7f, 1.0f,
                    "S. 6 Kurve 2");

    verifyAndAddRow("Sheet 1056-6 p. 6", 6, "Curve 3 (Va=Vg2=425V, Vg1=-24V)",
                    "Vg1 in [-53V, -21.5V] (Vg1=-20V nicht gezeichnet)",
                    "annotated_p6.png: x=840, y_Ia=1077 (w=24px, dx=1.5px), y_Ig2=1898 (w=6px)",
                    425.0f, 425.0f, -24.0f, "Single",
                    145.1f, 2.5f,
                    true, 19.1f, 1.0f,
                    "S. 6 Kurve 3 (oberer gezeichneter Rasterpunkt Vg1=-24V; Kurve endet bei -21.5V)");

    verifyAndAddRow("Sheet 1056-6 p. 6", 6, "Curve 3 (Va=Vg2=425V, Vg1=-30V)",
                    "Vg1 in [-53V, -21.5V]",
                    "annotated_p6.png: x=744, y_Ia=1478 (w=15px, dx=1.5px), y_Ig2=1956 (w=6px)",
                    425.0f, 425.0f, -30.0f, "Single",
                    83.8f, 2.0f,
                    true, 10.2f, 1.0f,
                    "S. 6 Kurve 3");

    verifyAndAddRow("Sheet 1056-6 p. 6", 6, "Curve 3 (Va=Vg2=425V, Vg1=-38V)",
                    "Vg1 in [-53V, -21.5V]",
                    "annotated_p6.png: x=612, y_Ia=1797 (w=12px, dx=1.5px), y_Ig2=1995 (w=6px)",
                    425.0f, 425.0f, -38.0f, "Single",
                    34.6f, 1.5f,
                    true, 4.2f, 1.0f,
                    "S. 6 Kurve 3 (direkt bei Vg2=425V ohne Rg2-Abfall)");

    // =========================================================================
    // SECTION 4: Sheet 357-7 p. 7 (Vg2 = 250V Kennlinien Ia vs Va)
    // Calibrated on .scratch/annotated_p7.png (1720x1224):
    //   x(0V)=84.5, x(100V)=410.5, x(200V)=736.5, x(250V)=899.5, x(500V)=1714.5 (3.26 px/V)
    //   y(0mA)=1165.5, y(100mA)=836.5, y(200mA)=504.0, y(300mA)=172.5 (~3.31 px/mA)
    // =========================================================================
    // Vg1 = 0V (drawn for Va in [10V, 250V]; dashed above Pa=25W)
    verifyAndAddRow("Sheet 357-7 p. 7", 7, "Vg2=250V, Vg1=0V (vor Knie)",
                    "Va in [10V, 250V] (nur Ia gezeichnet)",
                    "annotated_p7.png: x=150, y=723 (w=24px, steile Flanke)",
                    20.0f, 250.0f, 0.0f, "Single",
                    134.0f, 4.0f,
                    false, 0.0f, 0.0f,
                    "Vor Knie (Vak=20V). Ig2: [OFFEN / QUELLENLUECKE]");

    verifyAndAddRow("Sheet 357-7 p. 7", 7, "Vg2=250V, Vg1=0V (im Knie)",
                    "Va in [10V, 250V] (nur Ia gezeichnet)",
                    "annotated_p7.png: x=199, y=561 (w=18px, Halbraster 35V)",
                    35.0f, 250.0f, 0.0f, "Single",
                    183.0f, 4.0f,
                    false, 0.0f, 0.0f,
                    "Im Knie (Vak=35V). Ig2: [OFFEN / QUELLENLUECKE]");

    verifyAndAddRow("Sheet 357-7 p. 7", 7, "Vg2=250V, Vg1=0V (nach Knie)",
                    "Va in [10V, 250V] (Pa>25W gestrichelt)",
                    "annotated_p7.png: x=410, y=345 (w=19px)",
                    100.0f, 250.0f, 0.0f, "Single",
                    248.0f, 4.0f,
                    false, 0.0f, 0.0f,
                    "Nach Knie (Vak=100V). Ig2: [OFFEN / QUELLENLUECKE]");

    verifyAndAddRow("Sheet 357-7 p. 7", 7, "Vg2=250V, Vg1=0V (Pentodenbereich)",
                    "Va in [10V, 250V] (Pa>25W gestrichelt; S. 6 endet bei -6.5V)",
                    "annotated_p7.png: x=900, y=255 (w=9px)",
                    250.0f, 250.0f, 0.0f, "Single",
                    275.0f, 3.0f,
                    false, 0.0f, 0.0f,
                    "Pentodenbereich (Vak=250V). Ig2(0V,250V) weder auf S. 7 noch S. 6 gezeichnet: [OFFEN]");

    // Vg1 = -10V (drawn for Va in [10V, 500V])
    verifyAndAddRow("Sheet 357-7 p. 7", 7, "Vg2=250V, Vg1=-10V (vor Knie)",
                    "Va in [10V, 500V] (nur Ia gezeichnet)",
                    "annotated_p7.png: x=150, y=991 (w=11px)",
                    20.0f, 250.0f, -10.0f, "Single",
                    53.0f, 3.0f,
                    false, 0.0f, 0.0f,
                    "Vor Knie (Vak=20V). Ig2: [OFFEN / QUELLENLUECKE]");

    verifyAndAddRow("Sheet 357-7 p. 7", 7, "Vg2=250V, Vg1=-10V (im Knie)",
                    "Va in [10V, 500V] (nur Ia gezeichnet)",
                    "annotated_p7.png: x=199, y=937 (w=9px, Halbraster 35V)",
                    35.0f, 250.0f, -10.0f, "Single",
                    69.5f, 3.0f,
                    false, 0.0f, 0.0f,
                    "Im Knie (Vak=35V). Ig2: [OFFEN / QUELLENLUECKE]");

    verifyAndAddRow("Sheet 357-7 p. 7", 7, "Vg2=250V, Vg1=-10V (nach Knie)",
                    "Va in [10V, 500V] (nur Ia gezeichnet)",
                    "annotated_p7.png: x=410, y=810 (w=7px)",
                    100.0f, 250.0f, -10.0f, "Single",
                    108.0f, 2.5f,
                    false, 0.0f, 0.0f,
                    "Nach Knie (Vak=100V). Ig2: [OFFEN / QUELLENLUECKE]");

    verifyAndAddRow("Sheet 357-7 p. 7", 7, "Vg2=250V, Vg1=-10V (Pentodenbereich)",
                    "Va in [10V, 500V] (Pa>25W gestrichelt)",
                    "annotated_p7.png: x=900, y=743 (w=7px)",
                    250.0f, 250.0f, -10.0f, "Single",
                    128.0f, 2.5f,
                    false, 0.0f, 0.0f,
                    "Pentodenbereich S. 7 (128.0mA; vgl. S. 6 Kurve 1: Ia=124.1mA, Ig2=14.9mA)");

    // Vg1 = -15V (drawn for Va in [10V, 500V])
    verifyAndAddRow("Sheet 357-7 p. 7", 7, "Vg2=250V, Vg1=-15V (vor Knie)",
                    "Va in [10V, 500V] (nur Ia gezeichnet)",
                    "annotated_p7.png: x=150, y=1087 (w=8px)",
                    20.0f, 250.0f, -15.0f, "Single",
                    24.0f, 2.0f,
                    false, 0.0f, 0.0f,
                    "Vor Knie (Vak=20V). Ig2: [OFFEN / QUELLENLUECKE]");

    verifyAndAddRow("Sheet 357-7 p. 7", 7, "Vg2=250V, Vg1=-15V (im Knie)",
                    "Va in [10V, 500V] (nur Ia gezeichnet)",
                    "annotated_p7.png: x=199, y=1070 (w=7px, Halbraster 35V)",
                    35.0f, 250.0f, -15.0f, "Single",
                    29.0f, 2.0f,
                    false, 0.0f, 0.0f,
                    "Im Knie (Vak=35V). Ig2: [OFFEN / QUELLENLUECKE]");

    verifyAndAddRow("Sheet 357-7 p. 7", 7, "Vg2=250V, Vg1=-15V (nach Knie)",
                    "Va in [10V, 500V] (nur Ia gezeichnet)",
                    "annotated_p7.png: x=410, y=988 (w=8px)",
                    100.0f, 250.0f, -15.0f, "Single",
                    54.0f, 2.0f,
                    false, 0.0f, 0.0f,
                    "Nach Knie (Vak=100V). Ig2: [OFFEN / QUELLENLUECKE]");

    verifyAndAddRow("Sheet 357-7 p. 7", 7, "Vg2=250V, Vg1=-15V (Pentodenbereich)",
                    "Va in [10V, 500V] (nur Ia gezeichnet)",
                    "annotated_p7.png: x=900, y=942 (w=7px)",
                    250.0f, 250.0f, -15.0f, "Single",
                    68.0f, 2.0f,
                    false, 0.0f, 0.0f,
                    "Pentodenbereich S. 7 (68.0mA bei Va=250V; vgl. S. 6 Kurve 1: Ia=66.4mA, Ig2=7.6mA)");

    // Vg1 = -20V (drawn for Va in [10V, 500V])
    verifyAndAddRow("Sheet 357-7 p. 7", 7, "Vg2=250V, Vg1=-20V (vor Knie)",
                    "Va in [10V, 500V] (nur Ia gezeichnet)",
                    "annotated_p7.png: x=150, y=1126 (w=7px)",
                    20.0f, 250.0f, -20.0f, "Single",
                    12.0f, 1.5f,
                    false, 0.0f, 0.0f,
                    "Vor Knie (Vak=20V). Ig2: [OFFEN / QUELLENLUECKE]");

    verifyAndAddRow("Sheet 357-7 p. 7", 7, "Vg2=250V, Vg1=-20V (im Knie)",
                    "Va in [10V, 500V] (nur Ia gezeichnet)",
                    "annotated_p7.png: x=199, y=1124 (w=7px, Halbraster 35V)",
                    35.0f, 250.0f, -20.0f, "Single",
                    12.5f, 1.5f,
                    false, 0.0f, 0.0f,
                    "Im Knie (Vak=35V). Ig2: [OFFEN / QUELLENLUECKE]");

    verifyAndAddRow("Sheet 357-7 p. 7", 7, "Vg2=250V, Vg1=-20V (nach Knie)",
                    "Va in [10V, 500V] (nur Ia gezeichnet)",
                    "annotated_p7.png: x=410, y=1100 (w=7px)",
                    100.0f, 250.0f, -20.0f, "Single",
                    20.0f, 1.5f,
                    false, 0.0f, 0.0f,
                    "Nach Knie (Vak=100V). Ig2: [OFFEN / QUELLENLUECKE]");

    verifyAndAddRow("Sheet 357-7 p. 7", 7, "Vg2=250V, Vg1=-20V (Pentodenbereich)",
                    "Va in [10V, 500V] (nur Ia gezeichnet)",
                    "annotated_p7.png: x=900, y=1070 (w=8px)",
                    250.0f, 250.0f, -20.0f, "Single",
                    29.0f, 2.0f,
                    false, 0.0f, 0.0f,
                    "Pentodenbereich S. 7 (29.0mA bei Va=250V; vgl. S. 6 Kurve 1: Ia=28.4mA, Ig2=3.2mA)");

    // =========================================================================
    // SECTION 5: Sheet 357-8 p. 8 (Vg2 = 360V Kennlinien Ia vs Va)
    // Calibrated on .scratch/annotated_p8.png (2172x1218):
    //   x(0V)=271.5, x(100V)=490.5, x(200V)=710.5, x(300V)=931.0, x(400V)=1150.0, x(700V)=1809.5 (2.197 px/V)
    //   y(0mA)=1153.0, y(100mA)=934.0, y(200mA)=715.0, y(300mA)=493.0, y(400mA)=274.0 (2.195 px/mA)
    // =========================================================================
    // Vg1 = -12V (drawn for Va in [10V, 495V], dashed for Pa>25W)
    verifyAndAddRow("Sheet 357-8 p. 8", 8, "Vg2=360V, Vg1=-12V (vor Knie)",
                    "Va in [10V, 495V] (nur Ia gezeichnet)",
                    "annotated_p8.png: x=326, y=915 (w=12px, Halbraster 25V)",
                    25.0f, 360.0f, -12.0f, "Single",
                    108.9f, 3.5f,
                    false, 0.0f, 0.0f,
                    "Vor Knie (Vak=25V). Ig2: [OFFEN / QUELLENLUECKE]");

    verifyAndAddRow("Sheet 357-8 p. 8", 8, "Vg2=360V, Vg1=-12V (im Knie)",
                    "Va in [10V, 495V] (nur Ia gezeichnet)",
                    "annotated_p8.png: x=381, y=837 (w=9px)",
                    50.0f, 360.0f, -12.0f, "Single",
                    144.5f, 2.5f,
                    false, 0.0f, 0.0f,
                    "Im Knie (Vak=50V). Ig2: [OFFEN / QUELLENLUECKE]");

    verifyAndAddRow("Sheet 357-8 p. 8", 8, "Vg2=360V, Vg1=-12V (nach Knie)",
                    "Va in [10V, 495V] (Pa>25W gestrichelt)",
                    "annotated_p8.png: x=601, y=693 (w=6px)",
                    150.0f, 360.0f, -12.0f, "Single",
                    210.1f, 2.5f,
                    false, 0.0f, 0.0f,
                    "Nach Knie (Vak=150V). Ig2: [OFFEN / QUELLENLUECKE]");

    verifyAndAddRow("Sheet 357-8 p. 8", 8, "Vg2=360V, Vg1=-12V (Pentodenbereich)",
                    "Va in [10V, 495V] (Pa>25W gestrichelt)",
                    "annotated_p8.png: x=1062, y=622 (w=9px)",
                    360.0f, 360.0f, -12.0f, "Single",
                    241.9f, 2.5f,
                    false, 0.0f, 0.0f,
                    "Linearer Bereich (Vak=360V). Ig2: [OFFEN / QUELLENLUECKE]");

    // Vg1 = -20V (drawn for Va in [10V, 750V], dashed for Pa>25W)
    verifyAndAddRow("Sheet 357-8 p. 8", 8, "Vg2=360V, Vg1=-20V (vor Knie)",
                    "Va in [10V, 750V] (nur Ia gezeichnet)",
                    "annotated_p8.png: x=326, y=1045 (w=9px, Halbraster 25V)",
                    25.0f, 360.0f, -20.0f, "Single",
                    49.3f, 2.5f,
                    false, 0.0f, 0.0f,
                    "Vor Knie (Vak=25V, Beamdioden-Buckel). Ig2: [OFFEN / QUELLENLUECKE]");

    verifyAndAddRow("Sheet 357-8 p. 8", 8, "Vg2=360V, Vg1=-20V (im Knie)",
                    "Va in [10V, 750V] (nur Ia gezeichnet)",
                    "annotated_p8.png: x=381, y=1041 (w=6px)",
                    50.0f, 360.0f, -20.0f, "Single",
                    51.4f, 2.0f,
                    false, 0.0f, 0.0f,
                    "Im Knie (Vak=50V, lokale Einsattelung). Ig2: [OFFEN / QUELLENLUECKE]");

    verifyAndAddRow("Sheet 357-8 p. 8", 8, "Vg2=360V, Vg1=-20V (nach Knie)",
                    "Va in [10V, 750V] (nur Ia gezeichnet)",
                    "annotated_p8.png: x=601, y=930 (w=12px)",
                    150.0f, 360.0f, -20.0f, "Single",
                    102.1f, 3.0f,
                    false, 0.0f, 0.0f,
                    "Nach Knie (Vak=150V). Ig2: [OFFEN / QUELLENLUECKE]");

    verifyAndAddRow("Sheet 357-8 p. 8", 8, "Vg2=360V, Vg1=-20V (Pentodenbereich)",
                    "Va in [10V, 750V] (Pa>25W gestrichelt)",
                    "annotated_p8.png: x=1062, y=882 (w=6px)",
                    360.0f, 360.0f, -20.0f, "Single",
                    124.0f, 2.0f,
                    false, 0.0f, 0.0f,
                    "Linearer Bereich (Vak=360V). Ig2: [OFFEN / QUELLENLUECKE]");

    // Vg1 = -28V (drawn for Va in [10V, 750V])
    verifyAndAddRow("Sheet 357-8 p. 8", 8, "Vg2=360V, Vg1=-28V (vor Knie)",
                    "Va in [10V, 750V] (nur Ia gezeichnet)",
                    "annotated_p8.png: x=326, y=1104 (w=6px, Halbraster 25V)",
                    25.0f, 360.0f, -28.0f, "Single",
                    22.6f, 2.0f,
                    false, 0.0f, 0.0f,
                    "Vor Knie (Vak=25V, lokales Maximum). Ig2: [OFFEN / QUELLENLUECKE]");

    verifyAndAddRow("Sheet 357-8 p. 8", 8, "Vg2=360V, Vg1=-28V (im Knie)",
                    "Va in [10V, 750V] (nur Ia gezeichnet)",
                    "annotated_p8.png: x=381, y=1110 (w=6px)",
                    50.0f, 360.0f, -28.0f, "Single",
                    19.9f, 2.0f,
                    false, 0.0f, 0.0f,
                    "Im Knie (Vak=50V, lokale Einsattelung). Ig2: [OFFEN / QUELLENLUECKE]");

    verifyAndAddRow("Sheet 357-8 p. 8", 8, "Vg2=360V, Vg1=-28V (nach Knie)",
                    "Va in [10V, 750V] (nur Ia gezeichnet)",
                    "annotated_p8.png: x=601, y=1066 (w=9px)",
                    150.0f, 360.0f, -28.0f, "Single",
                    39.7f, 2.5f,
                    false, 0.0f, 0.0f,
                    "Nach Knie (Vak=150V). Ig2: [OFFEN / QUELLENLUECKE]");

    verifyAndAddRow("Sheet 357-8 p. 8", 8, "Vg2=360V, Vg1=-28V (Pentodenbereich)",
                    "Va in [10V, 750V] (nur Ia gezeichnet)",
                    "annotated_p8.png: x=1062, y=1047 (w=6px)",
                    360.0f, 360.0f, -28.0f, "Single",
                    48.6f, 2.0f,
                    false, 0.0f, 0.0f,
                    "Linearer Bereich (Vak=360V). Ig2: [OFFEN / QUELLENLUECKE]");

    if (solverDivergence) {
        return 1;
    }

    // =========================================================================
    // OUTPUT 1: CONSOLE MARKDOWN TABLE
    // =========================================================================
    std::cout << "# Mullard EL34 Issue 2: Primaerquellen-Referenztabelle vs. Modell-Iststand\n\n";
    std::cout << "| Nr | Quellenblatt | Kurve / Bedingung | Vak (V) | Vsk (V) | Vgk (V) | Bezug | Quelle Ia (mA) | Modell Ia (mA) | Delta Ia | Quelle Ig2 (mA) | Modell Ig2 (mA) | Delta Ig2 | Koordinaten / Anmerkung |\n";
    std::cout << "|---|---|---|---|---|---|---|---|---|---|---|---|---|---|\n";

    int idx = 1;
    for (const auto& r : rows) {
        std::cout << "| " << idx++
                  << " | " << r.sheet
                  << " | " << r.curveOrDesc
                  << " | " << std::fixed << std::setprecision(1) << r.Vak
                  << " | " << r.Vsk
                  << " | " << r.Vgk
                  << " | " << r.tubeRef
                  << " | " << r.srcIa << (r.tolIa > 0.0f ? (" ± " + std::to_string(r.tolIa).substr(0, 3)) : " (nom)")
                  << " | " << std::setprecision(2) << r.modIa
                  << " | " << std::showpos << r.diffIa << " mA (" << r.pctIa << "%)" << std::noshowpos
                  << " | ";
        if (r.hasSrcIg2) {
            std::cout << std::setprecision(1) << r.srcIg2 << (r.tolIg2 > 0.0f ? (" ± " + std::to_string(r.tolIg2).substr(0, 3)) : " (nom)")
                      << " | " << std::setprecision(2) << r.modIg2
                      << " | " << std::showpos << r.diffIg2 << " mA (" << r.pctIg2 << "%)" << std::noshowpos;
        } else {
            std::cout << "**[OFFEN / QUELLENLUECKE]**"
                      << " | " << std::setprecision(2) << r.modIg2
                      << " | **OFFEN**";
        }
        std::cout << " | " << r.pixelCoords << " — " << r.notes << " |\n";
    }

    // =========================================================================
    // OUTPUT 2: MACHINE-READABLE JSON FILE (.scratch/el34_reference_audit.json)
    // =========================================================================
    const std::filesystem::path outPath = (argc > 1) ? std::filesystem::path(argv[1])
                                                     : std::filesystem::path(".scratch/el34_reference_audit.json");
    std::error_code ec;
    if (outPath.has_parent_path()) {
        std::filesystem::create_directories(outPath.parent_path(), ec);
        if (ec) {
            std::cerr << "ERROR: Failed to create directory " << outPath.parent_path() << ": " << ec.message() << "\n";
            return 1;
        }
    }

    std::ofstream jsonFile(outPath, std::ios::out | std::ios::trunc);
    if (!jsonFile.is_open()) {
        std::cerr << "ERROR: Failed to open JSON output file for writing: " << outPath << "\n";
        return 1;
    }

    jsonFile << std::fixed << std::setprecision(4);
    jsonFile << "{\n";
    jsonFile << "  \"title\": \"Mullard EL34 Primary Source Benchmark vs Model Audit\",\n";
    jsonFile << "  \"primary_source\": {\n";
    jsonFile << "    \"document\": \"Mullard EL34 Issue 2 (May 1954 / Handbook Book 2)\",\n";
    jsonFile << "    \"file\": \"C:/Users/MW-Guitars/Downloads/EL34.pdf\",\n";
    jsonFile << "    \"sha256\": \"ab92fdf8061940289a3f0999a88a63d1f8c05562beeb6ea12bb4f04109ceb42b\"\n";
    jsonFile << "  },\n";
    jsonFile << "  \"uncertainty_derivation\": {\n";
    jsonFile << "    \"formula\": \"tol_mA = round_to_0.5( sqrt((0.5 * w_y)^2 + (dy_dx * dx_pos)^2 + dy_grid^2) / scale_px_per_mA )\",\n";
    jsonFile << "    \"page_6_scale_px_per_mA\": 6.508,\n";
    jsonFile << "    \"page_7_scale_px_per_mA\": 3.310,\n";
    jsonFile << "    \"page_8_scale_px_per_mA\": 2.195\n";
    jsonFile << "  },\n";
    jsonFile << "  \"model_parameters\": {\n";
    jsonFile << "    \"mu_g1g2\": " << Poweramp::kMuG1G2 << ",\n";
    jsonFile << "    \"V_knee\": " << Poweramp::kVKnee << ",\n";
    jsonFile << "    \"k_screen0\": " << Poweramp::kScreen0 << ",\n";
    jsonFile << "    \"k_divert\": " << Poweramp::kDivert << ",\n";
    jsonFile << "    \"Vt\": " << Poweramp::kVt << ",\n";
    jsonFile << "    \"beta\": " << Poweramp::kBeta << ",\n";
    jsonFile << "    \"Gk\": " << Poweramp::kGk << ",\n";
    jsonFile << "    \"R_L_tube\": " << Poweramp::kRLTube << ",\n";
    jsonFile << "    \"V_bias\": " << Poweramp::kVBias << "\n";
    jsonFile << "  },\n";
    jsonFile << "  \"rows\": [\n";
    for (size_t i = 0; i < rows.size(); ++i) {
        const auto& r = rows[i];
        jsonFile << "    {\n";
        jsonFile << "      \"id\": " << (i + 1) << ",\n";
        jsonFile << "      \"sheet\": \"" << r.sheet << "\",\n";
        jsonFile << "      \"pdf_page\": " << r.pdfPage << ",\n";
        jsonFile << "      \"description\": \"" << r.curveOrDesc << "\",\n";
        jsonFile << "      \"plotted_domain\": \"" << r.plottedDomain << "\",\n";
        jsonFile << "      \"pixel_coordinates\": \"" << r.pixelCoords << "\",\n";
        jsonFile << "      \"Vak\": " << r.Vak << ",\n";
        jsonFile << "      \"Vsk\": " << r.Vsk << ",\n";
        jsonFile << "      \"Vgk\": " << r.Vgk << ",\n";
        jsonFile << "      \"reference\": \"" << r.tubeRef << "\",\n";
        jsonFile << "      \"source_Ia_mA\": " << r.srcIa << ",\n";
        jsonFile << "      \"reading_uncertainty_Ia_mA\": " << r.tolIa << ",\n";
        jsonFile << "      \"reading_interval_Ia_mA\": [" << (r.srcIa - r.tolIa) << ", " << (r.srcIa + r.tolIa) << "],\n";
        jsonFile << "      \"model_pin_Ia_mA\": " << r.modIa << ",\n";
        jsonFile << "      \"model_branch_Ia_mA\": " << r.branchIa << ",\n";
        jsonFile << "      \"diff_Ia_mA\": " << r.diffIa << ",\n";
        jsonFile << "      \"diff_Ia_percent\": " << r.pctIa << ",\n";
        jsonFile << "      \"has_source_Ig2\": " << (r.hasSrcIg2 ? "true" : "false") << ",\n";
        if (r.hasSrcIg2) {
            jsonFile << "      \"source_Ig2_mA\": " << r.srcIg2 << ",\n";
            jsonFile << "      \"reading_uncertainty_Ig2_mA\": " << r.tolIg2 << ",\n";
            jsonFile << "      \"reading_interval_Ig2_mA\": [" << (r.srcIg2 - r.tolIg2) << ", " << (r.srcIg2 + r.tolIg2) << "],\n";
            jsonFile << "      \"model_pin_Ig2_mA\": " << r.modIg2 << ",\n";
            jsonFile << "      \"model_branch_Ig2_mA\": " << r.branchIg2 << ",\n";
            jsonFile << "      \"diff_Ig2_mA\": " << r.diffIg2 << ",\n";
            jsonFile << "      \"diff_Ig2_percent\": " << r.pctIg2 << ",\n";
        } else {
            jsonFile << "      \"source_Ig2_mA\": null,\n";
            jsonFile << "      \"reading_uncertainty_Ig2_mA\": null,\n";
            jsonFile << "      \"reading_interval_Ig2_mA\": null,\n";
            jsonFile << "      \"model_pin_Ig2_mA\": " << r.modIg2 << ",\n";
            jsonFile << "      \"model_branch_Ig2_mA\": " << r.branchIg2 << ",\n";
            jsonFile << "      \"diff_Ig2_mA\": null,\n";
            jsonFile << "      \"diff_Ig2_percent\": null,\n";
        }
        jsonFile << "      \"status\": \"" << r.notes << "\"\n";
        jsonFile << "    }" << (i + 1 < rows.size() ? "," : "") << "\n";
    }
    jsonFile << "  ]\n";
    jsonFile << "}\n";
    jsonFile.flush();

    if (!jsonFile.good()) {
        std::cerr << "ERROR: Stream error while writing JSON output file: " << outPath << "\n";
        return 1;
    }
    jsonFile.close();
    std::cout << "\nMachine-readable JSON successfully written to: " << outPath.string() << "\n";

    return 0;
}
