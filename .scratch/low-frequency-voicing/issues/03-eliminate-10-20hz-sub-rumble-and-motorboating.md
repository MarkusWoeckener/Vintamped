# 03: Eliminate 10 - 20 Hz Sub-Bass Continuous Rumble and Poweramp / Feedback Motorboating

**What to build / fix:**
1. **Analyze 10 - 20 Hz Rumble Source:**
   - Investigate self-oscillation / motorboating in:
     - NFB Network low-frequency phase margin (PhaseInverter + Poweramp + Back-EMF loop).
     - Power supply sag envelope time constants ($10\text{ ms} - 90\text{ ms}$).
     - Interstage high-pass filter accumulation ($C_k$ and $C_{out}$ time constants).
     - Global subsonic high-pass filter in `RigManager` ($f_c \approx 30-40\text{ Hz}$).
2. **Implement Subsonic High-Pass Filter & Loop Stability:**
   - Add steep Butterworth highpass filter ($f_c = 35\text{ Hz}$, $24\text{ dB/octave}$ or $18\text{ dB/octave}$) at the output and input stages of `RigManager` to block all sub-audible mechanical rumblings ($< 35\text{ Hz}$) regardless of IR bypass.
   - Verify NFB loop phase stability below $30\text{ Hz}$.
3. **Verification:**
   - Spectrum analysis of idle output: strictly zero energy in 0 - 30 Hz region.
   - All tests passing and verified in Reaper.

**Blocked by:** none

**Status:** done
