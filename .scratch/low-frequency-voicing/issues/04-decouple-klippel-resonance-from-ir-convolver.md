# 04: Decouple Klippel Speaker Mechanical Resonance from Internal IR Convolver

**What to build / fix:**
1. **Analyze Acoustic Signal Chain in `RigManager.h`:**
   - Previously: `speaker_.processSample(vPoweramp)` returned membrane acceleration $a(t)$, which had a mechanical resonance peak at $75\text{ Hz}$ ($+10\text{ dB}$).
   - Convolving $a(t)$ with the embedded cabinet IR (which also contains the acoustic speaker/cab response) created a duplicated bass resonance ($+15$ to $+20\text{ dB}$ boomy mud).
2. **Implementation:**
   - Decoupled linear speaker resonance from the IR drive signal:
     - `speaker_` continues to calculate non-linear ODEs, voice coil displacement, and Back-EMF $e_{back} = Bl(x) \cdot v(t)$ fed back to the tube poweramp for authentic reactive load interaction.
     - `coneBreakup_` processes the scaled poweramp voltage with dynamic upper-mid paper bite and harmonics.
     - `cabConvolver_` provides authentic acoustic frequency response directly without duplicated 75 Hz resonance.
   - Set 4th-order subsonic filter $f_c = 50.0\text{ Hz}$ for $49.2\text{ dB}$ suppression at $15\text{ Hz}$ while keeping standard guitar fundamentals ($82.4\text{ Hz}$ Low E) completely intact.
3. **Verification:**
   - All 16 tests in `rigs_tests.exe` pass (100% green).
   - Test 8 confirms $49.2\text{ dB}$ subsonic attenuation and zero idle motorboating.

**Blocked by:** none

**Status:** done
