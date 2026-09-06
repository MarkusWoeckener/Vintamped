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
- [Issue 21: Research: Physical Spring Reverb Modeling for Tube Amplifiers](issues/21-research-spring-reverb-physical-model.md): Evaluated physical waveguide vs. partitioned convolution, verified AB763 12AT7 drive circuit, drafted ADR 0005.
- [Issue 28: Realistic Poweramp Sag & Removal of Artificial Sag GUI Knob](issues/28-realistic-poweramp-sag-remove-knob.md): Eliminated unphysical SAG GUI knob and APVTS parameter; locked all 5 poweramps to 100% component-accurate physical power supply sag circuits.

## Frontier / Open Child Tickets
- [Issue 18: Research: Passive Guitar Pickup & Volume Pot Interaction with Low-Z Vintage Pedals](issues/18-research-pickup-and-volume-loading.md) (Status: needs-info, Type: research, Priority: low)
- [Issue 19: Grilling: Ibanez TS-9 Minimum-Drive "Clean Mod" Option](issues/19-grilling-ts9-clean-mod-option.md) (Status: ready-for-human, Type: grilling, Priority: low)
- [Issue 20: Stompbox Pedal Bypass / On-Off Footswitch with Status LED](issues/20-pedal-bypass-footswitch.md) (Status: ready-for-agent, Type: task, Priority: normal)
- [Issue 22: GUI Overhaul: Dynamic Chassis Styling, Authentic Colors, Materials & Contextual Potentiometer Labels](issues/22-gui-contextual-chassis-styling-and-labels.md) (Status: ready-for-agent, Type: task, Priority: normal)
- [Issue 23: Implement Physical Spring Reverb (WDF 12AT7 Driver + Accutronics Tank Convolver)](issues/23-implement-physical-spring-reverb.md) (Status: ready-for-agent, Type: task, Priority: normal)

## Not yet specified
<!-- All active requests charted in frontier tickets 18–23 -->

## Out of Scope
- Black-box neural network modeling (pure white-box WDF only).
- Multi-channel switching amplifiers with digital effects loops.
