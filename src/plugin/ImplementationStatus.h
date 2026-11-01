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
    {"Blackface Deluxe AB763", {true,true,true,true,false,false,true,false}, "AB763 Deluxe: Referenz im bisherigen Audit. Ein Kanal; Tremolo und Normal-Kanal fehlen. AKG BX20 statt Originaltank. Produktpfad mit einzelnen Vorstufen und generischem PI; vorhandenes gekoppeltes AB763-Netz noch nicht integriert."},
    {"Tweed Bassman 5F6-A", {true,true,true,true,false,false,true,false}, "5F6-A: beide V1-Haelften, gemeinsame Kathode, beide Volumes und Mixer gekoppelt; High/Low/Bruecke mit originalem Jacknetz und endlicher Quellimpedanz; dokumentierte Jensen-P10Q-Box ohne zusaetzlichen 3.4kHz-Resonator. Sechs Originalregler vorhanden; Power/Standby/Ground noch nicht in dieser Version. Kein Zusatz-Master. 12AY7/12AX7-Herstellerkennlinien kalibriert; V1, V2, originale Klangregelung und PI/Presence mit gegenseitigen Laststroemen gekoppelt. 5881/Schirmgitter, Trafo, Netzteil und Vierfach-Lautsprecherlast bleiben offen."},
    {"Bluesbreaker 1962 Tremolo", {true,true,true,true,true,false,true,false}, "jtm45tr.gif: beide Eingangskanaele/Loudness, gemeinsame Kathode und Mixer gekoppelt; High/Low/Bruecke. Kein Zusatz-Master. Tremolo auf Normal-Kanal mit Speed, Intensity und Fussschalter vorhanden. Nominale Ge-Kennlinie; Audio-Rueckwirkung auf Oszillator angenaehert. 680k-Tremolotreiber nach Originalscan korrigiert. Offene Alnico2x12-Box mit Celestion-Blue-Kurvenproxy, keine gemessene Original-IR. Restlesarten und Originalgeraetabgleich offen. PI-Versorgung0.975*B+ und Roehren/Trafo angenaehert; Mixer-C-Wert im Scan schlecht lesbar."},
    {"AC30 Top Boost", {false,true,true,true,false,false,true,false}, "OS/010 wird genannt; Revision und alle Werte noch nicht abschliessend abgeglichen. Brilliant/Top-Boost-Pfad und Cut vorhanden. Weitere Kanaele/Vibrato fehlen; generischer PI, vereinfachtes Bias-/Netzteilmodell; Zusatz-Master."},
    {"JCM800 2203", {true,true,true,true,false,false,true,false}, "1981-2203-Referenz, vier EL34 (100W-Schaltung). PI, C18, Gitterstroeme, NFB/Presence bearbeitet. Generische/fittierte Roehrenkennlinien; drei alte Modelltests rot. Low-Input-Umschaltung und vollstaendige Originalbedienung offen."},
    {"Bluesbreaker BB-1", {false,true,true,true,true,false,true,false}, "Zwei verknuepfte Gain-Stufen, Dioden, Tone/Lastnetz modelliert;162 Teilnetzpruefungen. Op-Amp als idealer Verstaerker mit begrenzter Aussteuerung, vereinfachte Ausgangsimpedanz. Vollstaendige Referenzrevision/Bauteilzuordnung offen."},
    {"Tube Screamer TS9", {false,true,true,true,false,false,true,false}, "288 passive Stock/Clean-Teilnetzfaelle geprueft.22nF im Modell gegen27nF in Orman-Trace noch abzugleichen. Ideale Buffer/vereinfachter Op-Amp, Clean-Mod zusaetzlich zum Original. Keine Gesamtgenauigkeitsquote."},
    {"BOSS SD-1", {true,true,true,true,true,false,true,false}, "Roland Service Notes03.03.1981 Blatt2. Kopplung, asymmetrische Dioden, Tone und Lastnetz vorhanden.144 passive Referenzfaelle; Buffer/Op-Amp idealisiert, Bias-/Schaltstufen nicht vollstaendig bauteilweise nachgewiesen."},
    {"Fuzz Face Ge", {false,true,true,true,true,false,true,false}, "Gekoppelte Q1/Q2-KCL, Fuzz, Volume und belasteter Ausgang vorhanden.54 passive Faelle und18 lokale KCL-Punkte. Feste8.2k-Quellimpedanz statt vollstaendig dynamischem Pickup; Germaniumparameter ohne Exemplar-/Temperaturstreuung."},
    {"Rangemaster", {true,true,true,true,true,true,true,false}, "GGG/JD Sleep 19.04.2003: alle 9 R/C/Q-Positionen zugeordnet. Gekoppelter Ebers-Moll-/Poti-/Lastsolver, C3 an idealer Batterie. Ein BOOST-Regler. Nominale Germaniumparameter und Potikennlinie angenaehert; keine gemessene Originalgeraet-/Hoerabnahme."}
}};
}
