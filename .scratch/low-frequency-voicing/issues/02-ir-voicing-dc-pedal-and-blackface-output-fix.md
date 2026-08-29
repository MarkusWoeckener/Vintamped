# 02: Fix Embedded IR Sub-Bass DC Pedestal, Calibrate Passband Gain & Restore Blackface Audio Output

**What to build / fix:**
1. **Cabinet IR Synthesis & Conditioning:**
   - Remove destructive mean subtraction in `EmbeddedCabinetIRs::normalizeAndRemoveDC` that caused a $-dc$ constant pedestal tail acting as a sub-bass / DC integrator.
   - Introduce 2nd-order acoustic high-pass roll-off ($f_c \approx 70\text{ Hz}$, $12\text{ dB/oct}$) matching real sealed/vented guitar speaker cabinets.
   - Calibrate IR passband energy normalization ($0\text{ dB}$ at $1\text{ kHz}$) to eliminate excessive volume jump and boomy low-end resonance.
2. **Blackface Preamp AC-Coupling & Recovery Stage Latching:**
   - Add DC-blocking interstage coupling between V1a plate output, Tone Stack, and V1b recovery stage in `BlackfacePreamp.h`.
   - Prevent startup DC plate charge from driving V1b grid deep into cutoff latching.
3. **Verification:**
   - Ensure all 5 factory rigs, custom modular routing, and all test suites pass with authentic frequency response, clean headroom, and balanced studio output levels.

**Blocked by:** none

**Status:** done
