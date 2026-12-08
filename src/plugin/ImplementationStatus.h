#pragma once
#include <array>
namespace implementation {
struct ModelStatus {
    const char* name;
    std::array<bool,8> done;
    const char* notes;
    constexpr int completed() const { int n=0; for(bool b:done) n+=b?1:0; return n; }
    constexpr int percent() const { return (100*completed()+4)/8; }
};
inline constexpr std::array<const char*,8> criteria = {"Referenz und Variante festgelegt","Eingangsnetz implementiert","Nichtlinearer Kern implementiert","Klang-/Ausgangsnetz implementiert","Originalbedienelemente vollstaendig","Alle Bauteile einzeln zugeordnet","Produktiver Echtzeitpfad48k/128 geprueft","Gesamtmodell gegen Referenz und gehoert abgenommen"};
// Evidence and scope: docs/implementation-status.md. These are work packages, not fidelity percentages.
inline constexpr std::array<ModelStatus,10> models = {{
    {"Blackface Deluxe AB763", {true,true,true,true,true,true,true,false}, "AB763 Deluxe Reverb, beide Kanaele: Normal (V1a, eigene Klangregelung) und Vibrato im gekoppelten Vorstufennetz, Original-Federhall (V3/TR4 auf Accutronics 4AB3C1B, Ruecklauf V4a, Reverb-Poti), Tremolo V5 als Schaltung (Oszillator, Treiber, Neon/LDR, Speed/Intensity, Fussschalter), 12AT7-PI mit 820R/47R-Gegenkopplung und AB763-Netzteil. Alle Originalregler und beide Pedale; kein Master (Original hat keinen). Tank und Roach ohne Messung eines Originalteils (Datenblattwerte, Annahmen in docs/ab763-component-map.md); 6V6, Ausgangstrafo und Lautsprecher generisch. ASIO-Abnahme 48k/128 in Reaper am 2026-12-08 bestanden (vor Normal-Kanal/Tremolo/Hall)."},
    {"Tweed Bassman 5F6-A", {true,true,true,true,true,true,false,false}, "Entwicklungskandidat, noch nicht live freigegeben: 85 Schaltplanpositionen zugeordnet; beide Eingangskanaele und Originalregler sowie Power/Standby/Ground implementiert. Gekoppelter 5881-/GZ34-/Netzteil-/Trafo-/Vierfach-Lautsprecherpfad. Nominale Herstellerkennlinien und dokumentierte Trafo/Lautsprecher-Proxys. Numerische Pruefungen bestanden; Echtzeitgrenze48k/128 noch verfehlt. Kein 100%- oder Originalgeraetabgleich."},
    {"Bluesbreaker 1962 Tremolo", {true,true,true,true,true,false,true,false}, "jtm45tr.gif: beide Eingangskanaele/Loudness, gemeinsame Kathode und Mixer gekoppelt; High/Low/Bruecke. Kein Zusatz-Master. Tremolo auf Normal-Kanal mit Speed, Intensity und Fussschalter vorhanden. Nominale Ge-Kennlinie; Audio-Rueckwirkung auf Oszillator angenaehert. 680k-Tremolotreiber nach Originalscan korrigiert. Offene Alnico2x12-Box mit Celestion-Blue-Kurvenproxy, keine gemessene Original-IR. Restlesarten und Originalgeraetabgleich offen. PI-Versorgung0.975*B+ und Roehren/Trafo angenaehert; Mixer-C-Wert im Scan schlecht lesbar."},
    {"AC30 Top Boost", {false,true,true,true,false,false,true,false}, "OS/010 wird genannt; Revision und alle Werte noch nicht abschliessend abgeglichen. Brilliant/Top-Boost-Pfad und Cut vorhanden. Weitere Kanaele/Vibrato fehlen; generischer PI, vereinfachtes Bias-/Netzteilmodell; Zusatz-Master."},
    {"JCM800 2204", {true,true,true,true,false,false,false,false}, "Referenz seit 2026-12-08: 2204 (50 W, 2x EL34, 3,2k-Uebertrager, 40 mA Ruhestrom, 50-W-Netzteil mit ~60 V Sag). PI, NFB/Presence und Vorstufe aus der gemeinsamen 1981-Zeichnung 50W/100W. Bauteile gegen Marshall-Zeichnung 2204 STD (18-6-89) abgeglichen; Spannungen/OT-Impedanz aus Sekundaerquellen. ASIO-Gate 48k/128 und Hoerabnahme offen. 2203 (4x EL34) bleibt waehlbar."},
    {"Bluesbreaker BB-1", {false,true,true,true,true,false,true,false}, "Zwei verknuepfte Gain-Stufen, Dioden, Tone/Lastnetz modelliert;162 Teilnetzpruefungen. Op-Amp als idealer Verstaerker mit begrenzter Aussteuerung, vereinfachte Ausgangsimpedanz. Vollstaendige Referenzrevision/Bauteilzuordnung offen."},
    {"Tube Screamer TS9", {false,true,true,true,false,false,true,false}, "288 passive Stock/Clean-Teilnetzfaelle geprueft.22nF im Modell gegen27nF in Orman-Trace noch abzugleichen. Ideale Buffer/vereinfachter Op-Amp, Clean-Mod zusaetzlich zum Original. Keine Gesamtgenauigkeitsquote."},
    {"BOSS SD-1", {true,true,true,true,true,false,true,false}, "Roland Service Notes03.03.1981 Blatt2. Kopplung, asymmetrische Dioden, Tone und Lastnetz vorhanden.144 passive Referenzfaelle; Buffer/Op-Amp idealisiert, Bias-/Schaltstufen nicht vollstaendig bauteilweise nachgewiesen."},
    {"Fuzz Face Ge", {false,true,true,true,true,false,true,false}, "Gekoppelte Q1/Q2-KCL, Fuzz, Volume und belasteter Ausgang vorhanden.54 passive Faelle und18 lokale KCL-Punkte. Feste8.2k-Quellimpedanz statt vollstaendig dynamischem Pickup; Germaniumparameter ohne Exemplar-/Temperaturstreuung."},
    {"Rangemaster", {true,true,true,true,true,true,true,false}, "GGG/JD Sleep 19.04.2003: alle 9 R/C/Q-Positionen zugeordnet. Gekoppelter Ebers-Moll-/Poti-/Lastsolver, C3 an idealer Batterie. Ein BOOST-Regler. Nominale Germaniumparameter und Potikennlinie angenaehert; keine gemessene Originalgeraet-/Hoerabnahme."}
}};
}
