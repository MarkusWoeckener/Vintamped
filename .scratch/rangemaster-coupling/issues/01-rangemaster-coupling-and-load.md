# Issue 01: Rangemaster Output Impedance, Cout Coupling and Preamp Load Interaction

Status: completed
Type: task

## Goal
Implement and verify circuit-accurate Rangemaster output impedance and coupling:
1. Fix wiper impedance in `TrebleBooster.h`: derive $Z_{\text{out}}(r)$ directly from collector pot and BJT output impedance, eliminating the artificial $R_{\text{coll}} = 10\,\text{k}\Omega$ bug that capped full boost impedance to $5\,\text{k}\Omega$.
2. Connect $C_{\text{out}} = 10\,\text{nF}$ and load impedance with unified network equations.
3. Clean up artificial duplicate 16 kHz lowpass filter, aligning with physical source/load Miller and cable interaction in `RigManager`.
4. Create independent small-signal validation comparing wiper at 0.0, 0.5, and 1.0 against circuit equations.
5. Verify realtime callbacks and deploy to 4 target locations.
