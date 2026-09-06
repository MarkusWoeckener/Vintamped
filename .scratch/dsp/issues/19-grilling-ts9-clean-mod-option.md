Status: ready-for-human
Type: grilling
Priority: low
Blocked by: none

# Issue 19: Grilling: Ibanez TS-9 Minimum-Drive Clean Mod Option

## Question
Should the Ibanez TS9 pedal simulation in WDF Guitar Rig offer a switchable True Clean Mod option (reducing the fixed series feedback resistor R3 from 51k to 4.7k or 10k), or should it remain strictly locked to the 1982 factory schematic?

## Background & Problem
1. **The Factory Reality:**
   - In the factory Ibanez TS9 / TS808 circuit, the variable Drive pot (500k) is placed in series with a fixed resistor R3 = 51k Ohm.
   - At Drive = 0.00, the minimum high-frequency gain is:
     Av_min = 1 + (51k / 4.7k) = 11.85 (+21.5 dB).
   - The antiparallel 1N4148 clipping diodes conduct at ~0.6V, meaning any pick attack or chord exceeding 50 mV peak will experience soft clipping and compression (~6.5% THD at 100 mV input).
   - This produces the authentic Tube Screamer grit that guitarists know from the physical pedal.
2. **The Player's Expectation:**
   - Many players expect a modern clean boost when setting Drive to 0.00 and Level to unity. Hearing audible crunch at Drive = 0 can feel like a bug if the player is unfamiliar with the unmodded 1982 circuit.
   - In the physical modding community (e.g. Robert Keeley, Analogman), replacing R3 with 4.7k or 10k is a classic modification that allows the pedal to clean up completely at Drive = 0.

## Decision Options
- **Option A (Strict Factory Fidelity):**
  Keep R3 strictly at 51k Ohm. No mods. The simulation remains an uncompromising 1:1 replica of the original vintage stompbox.
- **Option B (Switchable Mod Toggle):**
  Add a discrete APVTS parameter 	s9_mod (Stock / Clean Mod) toggleable via UI (e.g. a small toggle switch on the Stompbox card). Clean Mod switches R3 to 4.7k Ohm.
- **Option C (Smooth Continuous Extension):**
  Scale the bottom 15% of the Drive pot continuously down to 4.7k Ohm so Drive = 0.00 is clean, while 0.15 matches the stock 51k baseline.

## Acceptance Criteria
- [ ] Maintainer alignment on Option A, B, or C.
- [ ] Decision recorded in map.md and CONTEXT.md.
- [ ] If Option B or C chosen, create implementation ticket.
