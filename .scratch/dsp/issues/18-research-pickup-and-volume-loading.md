Status: needs-info
Type: research
Priority: low
Blocked by: none

# Issue 18: Research: Passive Guitar Pickup & Volume Pot Interaction with Low-Z Vintage Pedals

## Question
How can the physical interaction between a passive guitar pickup (RLC network), the guitar's onboard volume potentiometer, and the low input impedance of vintage unbuffered pedals (e.g. Fuzz Face ~8-10k, Treble Booster ~2.4k) be modeled accurately when the incoming DAW signal is an ideal, already-buffered DI voltage from an audio interface?

## Background & Problem
1. **The Physical Reality:**
   - In the real world, plugging a guitar directly into a high-impedance input (Audio Interface Hi-Z = 1M Ohm) yields the open-circuit pickup frequency response (pronounced resonance peak at 3-5 kHz).
   - Plugging directly into a vintage Dallas-Arbiter Fuzz Face (R_in ≈ 8k to 10k Ohm) severely loads the passive pickup, damping the Q of the resonance peak and lowering overall high-end brightness.
   - When the guitarist rolls the guitar volume knob back from 10 to 7, the upper portion of the volume pot introduces series resistance (up to ~125k Ohm for a 500k pot), increasing negative shunt-feedback in the Fuzz Face and creating the famous sparkling clean up.
2. **The DAW Dilemma:**
   - The user's audio interface already buffered the guitar signal into a low-impedance digital stream.
   - The DAW stream contains neither information about the physical pickup inductance (L_pu ≈ 2.5H - 5.0H), nor can turning the physical guitar knob retroactively alter the analog input impedance of the interface.

## Investigation Areas
1. **De-Embedding / Virtual Pickup Model:**
   - Can we provide a virtual Guitar Rig Input Conditioner block with controls for:
     - Virtual Guitar Volume (0.0 .. 10.0, linear/audio taper)
     - Pickup Voice (Vintage Single Coil vs. Modern Humbucker RLC network)
   - Evaluate whether de-convolution or parametric inverse filtering of the interface transfer function is required or whether virtual passive loading is sufficient.
2. **Equivalent Thevenin / Norton Representation:**
   - Derive the Norton/Thevenin equivalent circuit of:
     [V_gen] -> [L_pu, R_pu] -> [C_cable] -> [R_vol_pot] -> [R_in_pedal].
   - Calculate how turning the virtual volume pot dynamically shifts the effective drive voltage and source impedance into FuzzFace::processSample() and TrebleBooster::processSample().
3. **UX & Workflow Integration:**
   - Should virtual guitar volume/tone live on the plugin front panel, or remain an optional advanced feature to keep the UI clean and minimalist?

## Acceptance Criteria
- [ ] Technical research memo documenting the electrical equivalent circuit for passive pickup + volume pot + low-Z pedal loading.
- [ ] Mathematical formulation for calculating effective source impedance and frequency-dependent loading from a normalized DI signal.
- [ ] Recommendation for UI presentation (virtual guitar knob vs. automated impedance compensation).
