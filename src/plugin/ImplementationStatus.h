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
    {"Blackface Deluxe AB763", {true,true,true,true,false,false,true,false}, "AB763 Deluxe: Referenz im bisherigen Audit. Ein Kanal; Tremolo und Normal-Kanal fehlen. AKG BX20 statt Originaltank. V4/PI gekoppelt; Roehrenkennlinien und Netzteil bleiben Modelle."},
    {"Tweed Bassman 5F6-A", {true,true,true,true,false,false,true,false}, "5F6-A Originalscan im Audit2317. Zweiter Kanal auf Null; statische Quellimpedanz im270k-Mischer. Generischer PI/6L6- und Uebertragermodell-Anteil. Zweite Lautstaerke fehlt; Zusatz-Master."},
    {"JTM45 / Bluesbreaker", {true,true,true,true,false,false,true,false}, "jtm45tr.gif im Audit2317. PI/KT66-Gitterkopplung implementiert. PI-Versorgung0.975*B+ ist Naeherung. Zweiter Eingangskanal und Tremolo des referenzierten Combo-Plans fehlen; Zusatz-Master."},
    {"AC30 Top Boost", {false,true,true,true,false,false,true,false}, "OS/010 wird genannt; Revision und alle Werte noch nicht abschliessend abgeglichen. Brilliant/Top-Boost-Pfad und Cut vorhanden. Weitere Kanaele/Vibrato fehlen; generischer PI, vereinfachtes Bias-/Netzteilmodell; Zusatz-Master."},
    {"JCM800 2203", {true,true,true,true,false,false,true,false}, "1981-2203-Referenz, vier EL34 (100W-Schaltung). PI, C18, Gitterstroeme, NFB/Presence bearbeitet. Generische/fittierte Roehrenkennlinien; drei alte Modelltests rot. Low-Input-Umschaltung und vollstaendige Originalbedienung offen."},
    {"Bluesbreaker BB-1", {false,true,true,true,true,false,true,false}, "Zwei verknuepfte Gain-Stufen, Dioden, Tone/Lastnetz modelliert;162 Teilnetzpruefungen. Op-Amp als idealer Verstaerker mit begrenzter Aussteuerung, vereinfachte Ausgangsimpedanz. Vollstaendige Referenzrevision/Bauteilzuordnung offen."},
    {"Tube Screamer TS9", {false,true,true,true,false,false,true,false}, "288 passive Stock/Clean-Teilnetzfaelle geprueft.22nF im Modell gegen27nF in Orman-Trace noch abzugleichen. Ideale Buffer/vereinfachter Op-Amp, Clean-Mod zusaetzlich zum Original. Keine Gesamtgenauigkeitsquote."},
    {"BOSS SD-1", {true,true,true,true,true,false,true,false}, "Roland Service Notes03.03.1981 Blatt2. Kopplung, asymmetrische Dioden, Tone und Lastnetz vorhanden.144 passive Referenzfaelle; Buffer/Op-Amp idealisiert, Bias-/Schaltstufen nicht vollstaendig bauteilweise nachgewiesen."},
    {"Fuzz Face Ge", {false,true,true,true,true,false,true,false}, "Gekoppelte Q1/Q2-KCL, Fuzz, Volume und belasteter Ausgang vorhanden.54 passive Faelle und18 lokale KCL-Punkte. Feste8.2k-Quellimpedanz statt vollstaendig dynamischem Pickup; Germaniumparameter ohne Exemplar-/Temperaturstreuung."},
    {"Rangemaster", {true,true,true,true,true,false,true,false}, "GGG/JD Sleep19.04.2003 als feste Modellreferenz (Nachzeichnung, kein Werksplan). Ein BOOST-Poti.8/9 R/C/Q vorhanden; C3 Versorgung47uF fehlt bei idealer9V-Quelle. Germanium-BJT, Cin/Ce/Cout und Lastmodell vorhanden; Ausgangsimpedanz im aktiven Kleinsignal angenaehert, keine vollstaendige Rueckwirkung im Grosssignal."}
}};
}
