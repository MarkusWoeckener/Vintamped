#include <iostream>
#include <iomanip>
#include <fstream>
#include <vector>
#include <string>
#include <sstream>
#include <cmath>
#include <algorithm>
#include "dsp/circuits/poweramps/PowerampEL34.h"

struct AuditRow {
    std::string sheet;           // e.g. "Sheet 256-1 p. 1"
    std::string curveOrDesc;     // e.g. "Characteristics (Anchor)"
    float Vak;                   // V (anode to cathode)
    float Vsk;                   // V (screen grid to cathode)
    float Vgk;                   // V (control grid to cathode)
    std::string tubeRef;         // "Single" or "Push-Pull Pair"
    
    // Anode current
    float srcIa;                 // mA (nominal or center reading)
    float tolIa;                 // ± mA uncertainty
    float modIa;                 // mA model prediction
    float diffIa;                // mA (modIa - srcIa)
    float pctIa;                 // % ((modIa - srcIa) / srcIa * 100)
    
    // Screen current
    bool hasSrcIg2;              // true if source data exists, false if open/gap
    float srcIg2;                // mA
    float tolIg2;                // ± mA uncertainty
    float modIg2;                // mA model prediction
    float diffIg2;               // mA
    float pctIg2;                // %
    
    std::string notes;           // Status notes
};

int main(int argc, char** argv) {
    std::vector<AuditRow> rows;

    // Helper lambda to evaluate single tube at pin voltages
    auto addPinRow = [&](const std::string& sheet, const std::string& curve,
                         float Vak, float Vsk, float Vgk,
                         float srcIa, float tolIa,
                         bool hasSrcIg2, float srcIg2, float tolIg2,
                         const std::string& notes)
    {
        float modIaA = 0.0f;
        float modIg2A = 0.0f;
        dsp::circuits::poweramps::PowerampEL34::evaluatePinCurrents(Vak, Vsk, Vgk, modIaA, modIg2A);
        
        float modIa = modIaA * 1000.0f;
        float modIg2 = modIg2A * 1000.0f;
        float diffIa = modIa - srcIa;
        float pctIa = (srcIa != 0.0f) ? (diffIa / srcIa * 100.0f) : 0.0f;
        
        float diffIg2 = hasSrcIg2 ? (modIg2 - srcIg2) : 0.0f;
        float pctIg2 = (hasSrcIg2 && srcIg2 != 0.0f) ? (diffIg2 / srcIg2 * 100.0f) : 0.0f;

        rows.push_back({
            sheet, curve, Vak, Vsk, Vgk, "Single",
            srcIa, tolIa, modIa, diffIa, pctIa,
            hasSrcIg2, srcIg2, tolIg2, modIg2, diffIg2, pctIg2,
            notes
        });
    };

    // Helper for push-pull fixed bias circuit operating points
    auto addPushPullCircuitRow = [&](const std::string& sheet, const std::string& desc,
                                     float Vb, float Vgk, float Rg2Common,
                                     float srcIaSingle, float tolIa,
                                     float srcIg2Single, float tolIg2,
                                     const std::string& notes)
    {
        // 1. Direct calculation at specified datasheet quiescent pin voltages:
        // Quiescent screen drop at datasheet nominal Ig2: 2 tubes * srcIg2Single * Rg2Common
        const float expScreenDrop = 2.0f * (srcIg2Single / 1000.0f) * Rg2Common;
        const float Vsk_pin = Vb - expScreenDrop;
        const float Vak_pin = Vb; // negligible DC drop in OT at idle

        float modIaA = 0.0f, modIg2A = 0.0f;
        dsp::circuits::poweramps::PowerampEL34::evaluatePinCurrents(Vak_pin, Vsk_pin, Vgk, modIaA, modIg2A);
        float modIa = modIaA * 1000.0f;
        float modIg2 = modIg2A * 1000.0f;

        rows.push_back({
            sheet, desc + " (Pin-Condition: Vsk=" + std::to_string(static_cast<int>(std::round(Vsk_pin))) + "V)",
            Vak_pin, Vsk_pin, Vgk, "Single (in Pair)",
            srcIaSingle, tolIa, modIa, modIa - srcIaSingle, ((modIa - srcIaSingle) / srcIaSingle) * 100.0f,
            true, srcIg2Single, tolIg2, modIg2, modIg2 - srcIg2Single, ((modIg2 - srcIg2Single) / srcIg2Single) * 100.0f,
            notes
        });

        // 2. Self-consistent circuit solution: Vsk + 2 * Ig2(Vak, Vsk, Vgk) * Rg2Common = Vb
        float vsk_sc = Vsk_pin;
        for (int it = 0; it < 30; ++it) {
            float ia_test = 0.0f, ig2_test = 0.0f;
            dsp::circuits::poweramps::PowerampEL34::evaluatePinCurrents(Vb, vsk_sc, Vgk, ia_test, ig2_test);
            float f = vsk_sc + 2.0f * ig2_test * Rg2Common - Vb;
            vsk_sc -= f * 0.5f;
            if (std::abs(f) < 1e-4f) break;
        }
        float modIaA_sc = 0.0f, modIg2A_sc = 0.0f;
        dsp::circuits::poweramps::PowerampEL34::evaluatePinCurrents(Vb, vsk_sc, Vgk, modIaA_sc, modIg2A_sc);
        float modIa_sc = modIaA_sc * 1000.0f;
        float modIg2_sc = modIg2A_sc * 1000.0f;

        std::ostringstream ssVsk;
        ssVsk << std::fixed << std::setprecision(1) << vsk_sc;

        rows.push_back({
            sheet, desc + " (Self-Consistent: Vsk=" + ssVsk.str() + "V)",
            Vb, vsk_sc, Vgk, "Single (in Pair)",
            srcIaSingle, tolIa, modIa_sc, modIa_sc - srcIaSingle, ((modIa_sc - srcIaSingle) / srcIaSingle) * 100.0f,
            true, srcIg2Single, tolIg2, modIg2_sc, modIg2_sc - srcIg2Single, ((modIg2_sc - srcIg2Single) / srcIg2Single) * 100.0f,
            "Self-consistent solution with common Rg2=" + std::to_string(static_cast<int>(Rg2Common)) + " Ohm"
        });
    };

    // =========================================================================
    // SECTION 1: Sheet 256-1 p. 1 CHARACTERISTICS & CLASS A ANCHOR POINT
    // =========================================================================
    addPinRow("Sheet 256-1 p. 1", "Characteristics (Anchor)",
              250.0f, 250.0f, -13.5f,
              100.0f, 0.5f,
              true, 14.9f, 0.1f,
              "Fester Referenzanker (Tabellennennwert)");

    // =========================================================================
    // SECTION 2: Sheet 256-2 p. 2 PUSH-PULL OPERATING CONDITIONS (Fixed Bias)
    // =========================================================================
    addPushPullCircuitRow("Sheet 256-2 p. 2", "Push-Pull Fixed Bias Vb=425V",
                          425.0f, -38.0f, 1000.0f,
                          30.0f, 0.5f,
                          4.4f, 0.1f,
                          "Rg2=1k comm, Vb=425V, Vgk=-38V (Tabellenwert)");

    addPushPullCircuitRow("Sheet 256-2 p. 2", "Push-Pull Fixed Bias Vb=375V",
                          375.0f, -32.0f, 470.0f,
                          35.0f, 0.5f,
                          4.7f, 0.1f,
                          "Rg2=470R comm, Vb=375V, Vgk=-32V (Tabellenwert)");

    // =========================================================================
    // SECTION 3: Sheet 1056-6 p. 6 Va = Vg2 Kennlinien (Ia & Ig2)
    // =========================================================================
    addPinRow("Sheet 1056-6 p. 6", "Curve 1 (Va=Vg2=250V, Vg1=0V)",
              250.0f, 250.0f, 0.0f,
              275.0f, 10.0f,
              true, 42.0f, 3.0f,
              "S. 6 Kurve 1: Saettigungsgrenze (Ia-Emission)");

    addPinRow("Sheet 1056-6 p. 6", "Curve 1 (Va=Vg2=250V, Vg1=-5V)",
              250.0f, 250.0f, -5.0f,
              200.0f, 6.0f,
              true, 30.0f, 2.0f,
              "S. 6 Kurve 1");

    addPinRow("Sheet 1056-6 p. 6", "Curve 1 (Va=Vg2=250V, Vg1=-10V)",
              250.0f, 250.0f, -10.0f,
              135.0f, 5.0f,
              true, 21.0f, 2.0f,
              "S. 6 Kurve 1");

    addPinRow("Sheet 1056-6 p. 6", "Curve 1 (Va=Vg2=250V, Vg1=-15V)",
              250.0f, 250.0f, -15.0f,
              82.0f, 4.0f,
              true, 12.0f, 1.5f,
              "S. 6 Kurve 1");

    addPinRow("Sheet 1056-6 p. 6", "Curve 1 (Va=Vg2=250V, Vg1=-20V)",
              250.0f, 250.0f, -20.0f,
              42.0f, 3.0f,
              true, 6.5f, 1.0f,
              "S. 6 Kurve 1");

    addPinRow("Sheet 1056-6 p. 6", "Curve 2 (Va=Vg2=375V, Vg1=-20V)",
              375.0f, 375.0f, -20.0f,
              142.0f, 5.0f,
              true, 21.0f, 2.0f,
              "S. 6 Kurve 2");

    addPinRow("Sheet 1056-6 p. 6", "Curve 2 (Va=Vg2=375V, Vg1=-30V)",
              375.0f, 375.0f, -30.0f,
              48.0f, 3.0f,
              true, 7.0f, 1.0f,
              "S. 6 Kurve 2");

    addPinRow("Sheet 1056-6 p. 6", "Curve 3 (Va=Vg2=425V, Vg1=-20V)",
              425.0f, 425.0f, -20.0f,
              215.0f, 8.0f,
              true, 31.0f, 3.0f,
              "S. 6 Kurve 3");

    addPinRow("Sheet 1056-6 p. 6", "Curve 3 (Va=Vg2=425V, Vg1=-30V)",
              425.0f, 425.0f, -30.0f,
              100.0f, 5.0f,
              true, 14.5f, 2.0f,
              "S. 6 Kurve 3");

    addPinRow("Sheet 1056-6 p. 6", "Curve 3 (Va=Vg2=425V, Vg1=-38V)",
              425.0f, 425.0f, -38.0f,
              38.0f, 3.0f,
              true, 5.5f, 1.0f,
              "S. 6 Kurve 3 (direkt bei Vg2=425V ohne Rg2-Abfall)");

    // =========================================================================
    // SECTION 4: Sheet 357-7 p. 7 (Vg2 = 250V Kennlinien vor/im/nach Knie)
    // =========================================================================
    // Vg1 = 0V
    addPinRow("Sheet 357-7 p. 7", "Vg2=250V, Vg1=0V (vor Knie)",
              20.0f, 250.0f, 0.0f,
              135.0f, 5.0f,
              false, 0.0f, 0.0f,
              "Vor Knie (Vak=20V). Ig2: [OFFEN / QUELLENLUECKE]");

    addPinRow("Sheet 357-7 p. 7", "Vg2=250V, Vg1=0V (im Knie)",
              35.0f, 250.0f, 0.0f,
              185.0f, 5.0f,
              false, 0.0f, 0.0f,
              "Im Knie (Vak=35V). Ig2: [OFFEN / QUELLENLUECKE]");

    addPinRow("Sheet 357-7 p. 7", "Vg2=250V, Vg1=0V (nach Knie)",
              100.0f, 250.0f, 0.0f,
              245.0f, 5.0f,
              false, 0.0f, 0.0f,
              "Nach Knie (Vak=100V). Ig2: [OFFEN / QUELLENLUECKE]");

    addPinRow("Sheet 357-7 p. 7", "Vg2=250V, Vg1=0V (Pentodenbereich)",
              250.0f, 250.0f, 0.0f,
              275.0f, 6.0f,
              true, 42.0f, 3.0f, // At Va=Vg2=250V, S. 6 provides Ig2
              "Linearer Bereich (Vak=250V). Ig2 von S. 6 belegt");

    // Vg1 = -10V
    addPinRow("Sheet 357-7 p. 7", "Vg2=250V, Vg1=-10V (vor Knie)",
              20.0f, 250.0f, -10.0f,
              50.0f, 3.0f,
              false, 0.0f, 0.0f,
              "Vor Knie (Vak=20V). Ig2: [OFFEN / QUELLENLUECKE]");

    addPinRow("Sheet 357-7 p. 7", "Vg2=250V, Vg1=-10V (im Knie)",
              35.0f, 250.0f, -10.0f,
              78.0f, 3.0f,
              false, 0.0f, 0.0f,
              "Im Knie (Vak=35V). Ig2: [OFFEN / QUELLENLUECKE]");

    addPinRow("Sheet 357-7 p. 7", "Vg2=250V, Vg1=-10V (nach Knie)",
              100.0f, 250.0f, -10.0f,
              110.0f, 3.0f,
              false, 0.0f, 0.0f,
              "Nach Knie (Vak=100V). Ig2: [OFFEN / QUELLENLUECKE]");

    addPinRow("Sheet 357-7 p. 7", "Vg2=250V, Vg1=-10V (Pentodenbereich)",
              250.0f, 250.0f, -10.0f,
              135.0f, 4.0f,
              true, 21.0f, 2.0f,
              "Linearer Bereich (Vak=250V). Ig2 von S. 6 belegt");

    // Vg1 = -15V
    addPinRow("Sheet 357-7 p. 7", "Vg2=250V, Vg1=-15V (vor Knie)",
              20.0f, 250.0f, -15.0f,
              22.0f, 2.0f,
              false, 0.0f, 0.0f,
              "Vor Knie (Vak=20V). Ig2: [OFFEN / QUELLENLUECKE]");

    addPinRow("Sheet 357-7 p. 7", "Vg2=250V, Vg1=-15V (im Knie)",
              35.0f, 250.0f, -15.0f,
              35.0f, 2.0f,
              false, 0.0f, 0.0f,
              "Im Knie (Vak=35V). Ig2: [OFFEN / QUELLENLUECKE]");

    addPinRow("Sheet 357-7 p. 7", "Vg2=250V, Vg1=-15V (nach Knie)",
              100.0f, 250.0f, -15.0f,
              62.0f, 2.0f,
              false, 0.0f, 0.0f,
              "Nach Knie (Vak=100V). Ig2: [OFFEN / QUELLENLUECKE]");

    addPinRow("Sheet 357-7 p. 7", "Vg2=250V, Vg1=-15V (Pentodenbereich)",
              250.0f, 250.0f, -15.0f,
              82.0f, 3.0f,
              true, 12.0f, 1.5f,
              "Linearer Bereich (Vak=250V). Ig2 von S. 6 belegt");

    // Vg1 = -20V
    addPinRow("Sheet 357-7 p. 7", "Vg2=250V, Vg1=-20V (vor Knie)",
              20.0f, 250.0f, -20.0f,
              7.0f, 1.0f,
              false, 0.0f, 0.0f,
              "Vor Knie (Vak=20V). Ig2: [OFFEN / QUELLENLUECKE]");

    addPinRow("Sheet 357-7 p. 7", "Vg2=250V, Vg1=-20V (im Knie)",
              35.0f, 250.0f, -20.0f,
              11.5f, 1.5f,
              false, 0.0f, 0.0f,
              "Im Knie (Vak=35V). Ig2: [OFFEN / QUELLENLUECKE]");

    addPinRow("Sheet 357-7 p. 7", "Vg2=250V, Vg1=-20V (nach Knie)",
              100.0f, 250.0f, -20.0f,
              25.0f, 2.0f,
              false, 0.0f, 0.0f,
              "Nach Knie (Vak=100V). Ig2: [OFFEN / QUELLENLUECKE]");

    addPinRow("Sheet 357-7 p. 7", "Vg2=250V, Vg1=-20V (Pentodenbereich)",
              250.0f, 250.0f, -20.0f,
              42.0f, 2.0f,
              true, 6.5f, 1.0f,
              "Linearer Bereich (Vak=250V). Ig2 von S. 6 belegt");

    // =========================================================================
    // SECTION 5: Sheet 357-8 p. 8 (Vg2 = 360V Kennlinien vor/im/nach Knie)
    // =========================================================================
    // Vg1 = -12V
    addPinRow("Sheet 357-8 p. 8", "Vg2=360V, Vg1=-12V (vor Knie)",
              25.0f, 360.0f, -12.0f,
              85.0f, 4.0f,
              false, 0.0f, 0.0f,
              "Vor Knie (Vak=25V). Ig2: [OFFEN / QUELLENLUECKE]");

    addPinRow("Sheet 357-8 p. 8", "Vg2=360V, Vg1=-12V (im Knie)",
              50.0f, 360.0f, -12.0f,
              150.0f, 4.0f,
              false, 0.0f, 0.0f,
              "Im Knie (Vak=50V). Ig2: [OFFEN / QUELLENLUECKE]");

    addPinRow("Sheet 357-8 p. 8", "Vg2=360V, Vg1=-12V (nach Knie)",
              150.0f, 360.0f, -12.0f,
              215.0f, 4.0f,
              false, 0.0f, 0.0f,
              "Nach Knie (Vak=150V). Ig2: [OFFEN / QUELLENLUECKE]");

    addPinRow("Sheet 357-8 p. 8", "Vg2=360V, Vg1=-12V (Pentodenbereich)",
              360.0f, 360.0f, -12.0f,
              238.0f, 4.0f,
              false, 0.0f, 0.0f,
              "Linearer Bereich (Vak=360V). Ig2: [OFFEN / QUELLENLUECKE]");

    // Vg1 = -20V
    addPinRow("Sheet 357-8 p. 8", "Vg2=360V, Vg1=-20V (vor Knie)",
              25.0f, 360.0f, -20.0f,
              32.0f, 2.0f,
              false, 0.0f, 0.0f,
              "Vor Knie (Vak=25V). Ig2: [OFFEN / QUELLENLUECKE]");

    addPinRow("Sheet 357-8 p. 8", "Vg2=360V, Vg1=-20V (im Knie)",
              50.0f, 360.0f, -20.0f,
              65.0f, 3.0f,
              false, 0.0f, 0.0f,
              "Im Knie (Vak=50V). Ig2: [OFFEN / QUELLENLUECKE]");

    addPinRow("Sheet 357-8 p. 8", "Vg2=360V, Vg1=-20V (nach Knie)",
              150.0f, 360.0f, -20.0f,
              110.0f, 3.0f,
              false, 0.0f, 0.0f,
              "Nach Knie (Vak=150V). Ig2: [OFFEN / QUELLENLUECKE]");

    addPinRow("Sheet 357-8 p. 8", "Vg2=360V, Vg1=-20V (Pentodenbereich)",
              360.0f, 360.0f, -20.0f,
              125.0f, 3.0f,
              false, 0.0f, 0.0f,
              "Linearer Bereich (Vak=360V). Ig2: [OFFEN / QUELLENLUECKE]");

    // Vg1 = -28V
    addPinRow("Sheet 357-8 p. 8", "Vg2=360V, Vg1=-28V (vor Knie)",
              25.0f, 360.0f, -28.0f,
              7.0f, 1.5f,
              false, 0.0f, 0.0f,
              "Vor Knie (Vak=25V). Ig2: [OFFEN / QUELLENLUECKE]");

    addPinRow("Sheet 357-8 p. 8", "Vg2=360V, Vg1=-28V (im Knie)",
              50.0f, 360.0f, -28.0f,
              15.0f, 2.0f,
              false, 0.0f, 0.0f,
              "Im Knie (Vak=50V). Ig2: [OFFEN / QUELLENLUECKE]");

    addPinRow("Sheet 357-8 p. 8", "Vg2=360V, Vg1=-28V (nach Knie)",
              150.0f, 360.0f, -28.0f,
              36.0f, 2.0f,
              false, 0.0f, 0.0f,
              "Nach Knie (Vak=150V). Ig2: [OFFEN / QUELLENLUECKE]");

    addPinRow("Sheet 357-8 p. 8", "Vg2=360V, Vg1=-28V (Pentodenbereich)",
              360.0f, 360.0f, -28.0f,
              45.0f, 2.0f,
              false, 0.0f, 0.0f,
              "Linearer Bereich (Vak=360V). Ig2: [OFFEN / QUELLENLUECKE]");

    // =========================================================================
    // OUTPUT 1: CONSOLE MARKDOWN TABLE
    // =========================================================================
    std::cout << "# Mullard EL34 Issue 2: Primaerquellen-Referenztabelle vs. Modell-Iststand\n\n";
    std::cout << "| Nr | Quellenblatt | Kurve / Bedingung | Vak (V) | Vsk (V) | Vgk (V) | Bezug | Quelle Ia (mA) | Modell Ia (mA) | Delta Ia | Quelle Ig2 (mA) | Modell Ig2 (mA) | Delta Ig2 | Status / Anmerkung |\n";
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
                  << " | " << r.srcIa << " ± " << r.tolIa
                  << " | " << std::setprecision(2) << r.modIa
                  << " | " << std::showpos << r.diffIa << " mA (" << r.pctIa << "%)" << std::noshowpos
                  << " | ";
        if (r.hasSrcIg2) {
            std::cout << r.srcIg2 << " ± " << r.tolIg2
                      << " | " << r.modIg2
                      << " | " << std::showpos << r.diffIg2 << " mA (" << r.pctIg2 << "%)" << std::noshowpos;
        } else {
            std::cout << "**[OFFEN / QUELLENLUECKE]**"
                      << " | " << r.modIg2
                      << " | **OFFEN**";
        }
        std::cout << " | " << r.notes << " |\n";
    }

    // =========================================================================
    // OUTPUT 2: MACHINE-READABLE JSON FILE (.scratch/el34_reference_audit.json)
    // =========================================================================
    std::ofstream jsonFile(".scratch/el34_reference_audit.json");
    if (jsonFile.is_open()) {
        jsonFile << "{\n";
        jsonFile << "  \"title\": \"Mullard EL34 Primary Source Benchmark vs Model Audit\",\n";
        jsonFile << "  \"primary_source\": \"Mullard EL34 Issue 2 (Handbook Book 2)\",\n";
        jsonFile << "  \"model_parameters\": {\n";
        jsonFile << "    \"mu_g1g2\": 11.0,\n";
        jsonFile << "    \"V_knee\": 38.0,\n";
        jsonFile << "    \"k_screen0\": 0.129678,\n";
        jsonFile << "    \"k_divert\": 0.95,\n";
        jsonFile << "    \"Vt\": 4.0138,\n";
        jsonFile << "    \"beta\": 0.1375,\n";
        jsonFile << "    \"Gk\": 0.008961\n";
        jsonFile << "  },\n";
        jsonFile << "  \"rows\": [\n";
        for (size_t i = 0; i < rows.size(); ++i) {
            const auto& r = rows[i];
            jsonFile << "    {\n";
            jsonFile << "      \"id\": " << (i + 1) << ",\n";
            jsonFile << "      \"sheet\": \"" << r.sheet << "\",\n";
            jsonFile << "      \"description\": \"" << r.curveOrDesc << "\",\n";
            jsonFile << "      \"Vak\": " << r.Vak << ",\n";
            jsonFile << "      \"Vsk\": " << r.Vsk << ",\n";
            jsonFile << "      \"Vgk\": " << r.Vgk << ",\n";
            jsonFile << "      \"reference\": \"" << r.tubeRef << "\",\n";
            jsonFile << "      \"source_Ia_mA\": " << r.srcIa << ",\n";
            jsonFile << "      \"uncertainty_Ia_mA\": " << r.tolIa << ",\n";
            jsonFile << "      \"model_Ia_mA\": " << r.modIa << ",\n";
            jsonFile << "      \"diff_Ia_mA\": " << r.diffIa << ",\n";
            jsonFile << "      \"diff_Ia_percent\": " << r.pctIa << ",\n";
            jsonFile << "      \"has_source_Ig2\": " << (r.hasSrcIg2 ? "true" : "false") << ",\n";
            if (r.hasSrcIg2) {
                jsonFile << "      \"source_Ig2_mA\": " << r.srcIg2 << ",\n";
                jsonFile << "      \"uncertainty_Ig2_mA\": " << r.tolIg2 << ",\n";
                jsonFile << "      \"model_Ig2_mA\": " << r.modIg2 << ",\n";
                jsonFile << "      \"diff_Ig2_mA\": " << r.diffIg2 << ",\n";
                jsonFile << "      \"diff_Ig2_percent\": " << r.pctIg2 << ",\n";
            } else {
                jsonFile << "      \"source_Ig2_mA\": null,\n";
                jsonFile << "      \"uncertainty_Ig2_mA\": null,\n";
                jsonFile << "      \"model_Ig2_mA\": " << r.modIg2 << ",\n";
                jsonFile << "      \"diff_Ig2_mA\": null,\n";
                jsonFile << "      \"diff_Ig2_percent\": null,\n";
            }
            jsonFile << "      \"status\": \"" << r.notes << "\"\n";
            jsonFile << "    }" << (i + 1 < rows.size() ? "," : "") << "\n";
        }
        jsonFile << "  ]\n";
        jsonFile << "}\n";
        jsonFile.close();
        std::cout << "\nMachine-readable JSON successfully written to: .scratch/el34_reference_audit.json\n";
    }

    return 0;
}
