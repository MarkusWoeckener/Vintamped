> Statuskorrektur31.10.2026: Historische Übersicht, keine aktuelle Gesamtfreigabe. Die Aussage unten „alle100%fertig“ ist nicht durch vollständige Abnahme belegt. Aktuelle offene Arbeit und Codex-Zuständigkeit: [playability-codex/map.md](../playability-codex/map.md).

# Map: DSP Physical Circuit Calibration, Dynamic Drive Staging & Impedance Coupling

## Destination
A 100% physically authentic analog and tube simulation engine adhering strictly to primary factory schematics, eliminating all heuristics, with calibrated component interaction across all five pedals, preamps, poweramps, and speakers.

## Notes
- **Domain:** WDF physical modeling, circuit simulation, tube dynamics.
- **Skills to consult:** ponytail (minimal diff, zero bloat), writing-for-agents, issue-tracker.
- **Standing preferences:** Caveman-lite communication, authentic schematics only, no artificial digital boost heuristics.

## Decisions so far
- [Issue 01: Conservative Output Gain Staging & Headroom](issues/01-conservative-output-gain-staging-headroom.md): Calibrated digital output gain staging with 18 dB headroom preventing DAC intersample clipping.
- [Issue 02: Default Clean Blackface & Distinct Voicings](issues/02-default-clean-blackface-and-distinct-voicings.md): Established '65 Blackface as default clean benchmark with authentic bright-cap sparkle.
- [Issue 03: 12 O'Clock Uniform Benchmark Preset Defaults](issues/03-12-oclock-uniform-benchmark-preset-defaults.md): Standardized 12 o'clock neutral baseline across all tone stacks.
- [Issue 04: Cabinet IR Acoustic Debloat & Presence Calibration](issues/04-cabinet-ir-acoustic-debloat-and-presence-calibration.md): Aligned reference IR acoustic responses and presence EQ curves.
- [Issue 05: Triode LUT Range Expansion & Input Headroom](issues/05-triode-lut-range-expansion-and-input-headroom.md): Expanded 12AX7 2D-LUT plate voltage range to 450V for extreme transient stability.
- [Issue 06: Pedal Level Boost & Gain Staging](issues/06-pedal-level-boost-and-gain-staging.md): Calibrated pedal volume controls for authentic +14 dB boost into preamps.
- [Issue 07: AC30 Bright Cap Voicing & EL84 Poweramp](issues/07-ac30-bright-cap-voicing-and-el84-poweramp.md): Implemented authentic 120pF bright-cap, top-boost tone stack, and EL84 Class-A cathode bias shift.
- [Issue 08: Calibrate Authentic Pedal Output Voltages](issues/08-calibrate-authentic-pedal-output-voltages.md): Enforced 9V stompbox clipping ceilings (1.15V to 1.6V peak).
- [Issue 09: Calibrate Authentic Pedal Gain Potentiometers](issues/09-calibrate-authentic-pedal-gain-potentiometers.md): Matched gain potentiometer tapers to original pedal schematics.
- [Issue 10: Calibrate Bluesbreaker Volume Sweep](issues/10-calibrate-bluesbreaker-volume-sweep.md): Calibrated 100k audio taper volume pot on Marshall BB-1.
- [Issue 11: Calibrate Bluesbreaker Drive Taper](issues/11-calibrate-bluesbreaker-drive-taper.md): Mapped linear 100k dual drive pot curve.
- [Issue 12: Pure Physical Bluesbreaker WDF](issues/12-pure-physical-bluesbreaker-wdf.md): Removed all heuristic saturation functions in favor of physical op-amp diode clipping.
- [Issue 13: Fix Bluesbreaker Physical Gain Staging](issues/13-fix-bluesbreaker-physical-gain-staging.md): Calibrated IC1A ground leg RC values (27k/10nF || 33k/10nF).
- [Issue 14: Physical Poweramp Master & Circuit Audit](issues/14-physical-poweramp-master-and-circuit-audit.md): Implemented physical post-PI master volume pot and audited all schematics.
- [Issue 15: Fix Bluesbreaker Dual-Stage Drive Wiring](issues/15-fix-bluesbreaker-dual-stage-drive-wiring.md): Modeled exact dual-stage drive pot wiring (wiper to IC1A out, 0-100k Rfb1, 100k-0 Rseries2).
- [Issue 16: Pedal-to-Amp Input Impedance Coupling](issues/16-pedal-to-amp-input-impedance-coupling.md): Modeled real-time bilinear coupling filter between pedal Rout and amp Rin/Cin.
- [Issue 17: Workflow Documentation, ADR 0004 & .scratch Governance](issues/17-workflow-docs-and-adr-consolidation.md): Restored spec.md, map.md, ADR 0004, and standardized issue triage.
- [Issue 20: Stompbox Pedal Bypass / On-Off Footswitch](issues/20-pedal-bypass-footswitch.md): Seamless clickless DSP bypass and interactive 3PDT stomp switch with jewel LED.
- [Issue 21: Research: Physical Spring Reverb Modeling](issues/21-research-spring-reverb-physical-model.md): Evaluated physical waveguide vs. partitioned convolution, verified AB763 12AT7 drive circuit, drafted ADR 0005.
- [Issue 22: GUI Contextual Chassis Styling & Labels](issues/22-gui-contextual-chassis-styling-and-labels.md): Dynamic chassis accents, vintage typography, and contextual pot labels.
- [Issue 23-27: Physical Spring Reverb Implementation & Calibration](issues/23-implement-physical-spring-reverb.md): Modeled 12AT7 tube driver stage, transformer saturation, 2-spring/3-spring Accutronics tanks, Dwell/Mix pots, and 1x decimation.
- [UI Issues 28-36: Photorealistic Analog Headunit & Pedal Enclosures](../ui/issues/36-fix-text-overlap-routing-and-pedal-headers.md):
  - Authentic tolex/tweed materials (Levant black, tweed diamond lacquered, heavy elephant grain).
  - Model-specific knob caps (Fender silver skirt, Tweed pointer, Marshall gold cap, Vox chicken-head, Boss/Ibanez dials).
  - 100% vector-rendered physical pedal enclosures with authentic lacquer coats, faceted jewel LED, and mechanical stomp plates (Boss ribbed treadle, TS9 stainless pedal, 3PDT chrome button).
  - Removed digital knob textboxes in favor of calibrated analog faceplate scales.
  - Eliminated all header text collisions and overlap.
- [Issue 18: Research: Passive Guitar Pickup & Volume Pot Interaction](issues/18-research-pickup-and-volume-loading.md): Derived Thévenin equivalent circuit, DI de-embedding biquad, Fuzz Face cleanup mechanics, and drafted ADR 0006. Evaluation completed, implementation deferred with minimal priority.
- [Issue 19: Grilling: Ibanez TS-9 Minimum-Drive "Clean Mod" Option](issues/19-grilling-ts9-clean-mod-option.md): Selected Option B (Switchable Mod Toggle; R3 = 4.7k Ohm Clean Mod vs 51k Ohm Stock) via grilling.
- [Issue 28: Implement TS-9 Clean Mod Toggle](issues/28-implement-ts9-clean-mod-toggle.md): Implemented switchable TS-9 clean mod (4.7k R3 vs 51k stock), APVTS parameter `pedal_ts9_mod`, vector mini bat-handle toggle switch, and 0.025% clean THD verification.
- [Issue 29: Audit Amp-Speaker Coupling, Damping Factor & Back-EMF](issues/29-audit-amp-speaker-coupling-and-damping-factor.md): Executed C++20 software audit; discovered AC30 EL84 disconnection and inverted NFB Back-EMF sign in PowerampBase; documented in AUDIT_REPORT.md.
- [Issue 30: Calibrate Amp-Speaker Impedance Coupling & Damping Factor](issues/30-calibrate-amp-speaker-impedance-coupling-and-damping-factor.md): Calibrated physical Thévenin terminal voltage across all 5 poweramps; AC30 EL84 +6.95 dB bloom, Marshall +2.36 dB, Fender +1.24 dB at 75 Hz.
- [Issue 31: Eliminate Block-Rate Discontinuity and Parasitic Noise Spikes in Amp-Speaker Coupling](issues/31-fix-poweramp-speaker-block-discontinuity-and-parasitic-noise.md): Moved terminal coupling to continuous 1x sample rate; eliminated 3.0 kHz & 6.0 kHz sideband carrier modulation; 100% green clean spectrum.
- [Issue 32: Physical TS9 Tube Screamer Circuit Simulation](issues/32-physical-ts9-circuit-simulation.md): Refactored TS9 into authentic physical circuit simulation (Cc = 51 pF companion feedback, coupled Cz/R2 ground leg, analytical active tone network H(s), op-amp rail saturation).
- [Issue 33: Bump Version to v0.6.0](issues/33-bump-version-0-6-0-physical-ts9.md): Bumped plugin version to v0.6.0 (Physical TS9 & Speaker Dynamics) across CMakeLists.txt and PluginEditor.cpp.
- [Issue 34: Physical Circuit Simulation of Boss SD-1 Super Overdrive](issues/34-physical-circuit-simulation-boss-sd1.md): Refactored Boss SD-1 into authentic physical circuit simulation (IC1A companion model with Cc = 100 pF, asymmetric 2+1 silicon diode clipper, IC1B active tilt shelving tone filter, C6 active 1.59 kHz lowpass filter, 10k log level pot, BJT buffer). Bumped version to v0.6.1.
- [Issue 35: Physical Circuit Simulation of Marshall Bluesbreaker](issues/35-physical-circuit-simulation-marshall-bluesbreaker.md): Refactored Marshall Bluesbreaker BB-1 (1991/1992) into component-level physical circuit simulation: Stage 1 parallel companion models (R2+C2 || R3+C3) with dual-gang linear feedback pot; Stage 2 AC-coupled (C6) inverting soft-clipper with feedback R9 (220k), Miller cap C7 (100pF), series diode branch (R10 = 6.8k + 4x 1N4148), coupled Norton/Thevenin KCL Newton-Raphson solver, and op-amp rail saturation; Stage 3 analytical 4-component passive tone ladder (25k pot, R12 = 6.8k, C8 = 10nF, C9 = 10nF) via Bilinear Transform; Stage 4 10A commercial audio logarithmic volume pot.
- [Issue 36: Physical Circuit Simulation of Dallas Rangemaster Treble Booster](issues/36-physical-circuit-simulation-rangemaster-treble-booster.md): Refactored Dallas Rangemaster into physical Germanium PNP Mullard OC44 Ebers-Moll BJT model, dynamic emitter bypass capacitor Ce = 47 uF self-biasing / bias sag, steep Cin = 5 nF bass rolloff with +27.6 dB treble boost, and 10k collector load pot.
- [Issue 37: Physical Circuit Simulation of Dallas-Arbiter Fuzz Face](issues/37-physical-circuit-simulation-fuzz-face.md): Refactored Dallas-Arbiter Fuzz Face into coupled 2-transistor shunt-feedback physical model (Germanium NKT275/AC128), dynamic Cfuzz = 20 uF emitter capacitor bias shift / organische rectification, and dynamic guitar volume clean-up (THD 0.29% @ 10 mV to 41.77% @ 0.5V).
- [Version Bump v0.7.0]: Bumped plugin version to v0.7.0 (100% Physical Analog Pedals Suite: TS9, SD-1, Bluesbreaker, Treble Booster, Fuzz Face) across CMakeLists.txt and PluginEditor.cpp.

- [Issue 38: Physical Circuit Simulation of '65 Blackface Deluxe Reverb (AB763)](issues/38-physical-circuit-simulation-blackface-ab763.md): Refactored AB763 into physical circuit simulation: coupled V1a plate impedance to tone stack and 1M volume pot bright-cap loading, physical 12AT7 LTP phase inverter, Koren 6V6GT beam power tetrode equations with 45V knee and screen grid compression, Schumacher output transformer core saturation, and 5U4GB tube rectifier sag.
- [Issue 39: Physical Circuit Simulation of '59 Tweed Bassman (5F6-A)](issues/39-physical-circuit-simulation-tweed-bassman-5f6a.md): Refactored 5F6-A into physical circuit simulation: direct-coupled V2b cathode follower with physical grid conduction loading on V2a plate creating organic Tweed compression (>4x transient ratio reduction), 6L6GC beam tetrode transfer model with 50V knee and screen compression, GZ34 tube rectifier sag, and 27k presence feedback network.
- [Issue 40: Physical Circuit Simulation of '62 Marshall Bluesbreaker (JTM45)](issues/40-physical-circuit-simulation-bluesbreaker-jtm45.md): Refactored JTM45 into physical circuit simulation: Bright (0.68uF) vs Normal (250uF) channel cathode networks (+9.36 dB treble emphasis), direct-coupled V2b cathode follower grid loading, Genalex KT66 kinkless beam tetrode model (Vknee = 60V, wide harmonic bandwidth), Drake 784-103 transformer core saturation, and GZ34 tube rectifier sag.
- [Issue 41: Physical Circuit Simulation of '81 Marshall JCM800 (Model 2203)](issues/41-physical-circuit-simulation-jcm800-2203.md): Refactored JCM800 2203 into physical circuit simulation: frequency-selective interstage bilinear treble-peaker network (470k || 470pF / 470k, +6 dB shelf ab 720 Hz), V1b 10k unbypassed Cold-Clipper stage (k2/k1 = 12.17%), direct-coupled V2b cathode follower grid loading, stiff silicon diode rectifier supply, physical EL34 pentode transfer model (Vknee = 40V, gm = 11 mA/V, k3 dominance), and Dagnall transformer.
- [Issue 42: Physical Circuit Simulation of '63 Vox AC30 Top Boost](issues/42-physical-circuit-simulation-ac30-top-boost.md): Refactored Vox AC30 Top Boost into physical circuit simulation: relocated Cut control to physical differential plate-to-plate shunt filter (250k reverse-audio pot + 4.7nF) across anti-phase drive lines in PowerampEL84, authentic Top Boost tone stack (47pF treble cap), direct-coupled V2b cathode follower grid loading, 4x EL84 Class-A push-pull dynamic cathode bias shift (+2.25V bias rise under drive across 50 Ohm || 50 uF), and open-loop Zero-NFB back-EMF bloom (+7.03 dB at 75 Hz).
- [Issue 44: Vox AC30 Top Boost ToneStack Bass Voicing Calibration](issues/44-vox-top-boost-tonestack-bass-voicing.md): Implemented authentic 2-knob Vox Top Boost matrix transfer function $H(s)$ in `ToneStack.h` (Duncan TSC Maxima solution with $B_0 = 0$). Fixed -45.6 dB midrange dip to authentic -20.3 dB, eliminating artificial +25 dB bass hump and restoring legendary Vox treble chime.
- [Issue 45: AC30 Poweramp Cathode Dynamics & Bass Voicing Calibration](issues/45-ac30-poweramp-cathode-dynamics-and-bass-voicing.md): Upgraded EL84 cathode bypass capacitor from $50\,\mu\text{F}$ to authentic $250\,\mu\text{F}$ ($\tau_k = 12.5\,\text{ms}$), eliminating severe $5.5\,\text{V}$ audio-frequency cathode ripple and suppressing $41.1\,\text{Hz}$ sub-harmonic ghost notes and intermodulation beating. Calibrated `kLoadImpedance` to 0.70 and adjusted AC30Chime factory preset default Bass to 0.32 (vintage 9 o'clock sweet-spot).

## Frontier / Open Child Tickets
- None (All 5 pedals and all 5 amplifier rigs 100% physically simulated, voiced & calibrated).

## Potential Future Epics
- Virtual Guitar Pickup & Cable Loading Block (Deferred, lowest priority; documented in ADR 0006).
- Additional authentic vintage amp/pedal models or custom IR loader UI file-browser.

## Out of Scope
- Black-box neural network modeling (pure white-box WDF only).
- Multi-channel switching amplifiers with digital effects loops.
