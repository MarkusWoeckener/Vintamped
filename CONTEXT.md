# Domain glossary: Vintamped

## Core concepts & DSP terms

### Wave digital filters (WDF)
* **Wave variables ($a, b$):** $a$ is the incident voltage wave ($v + iR$), $b$ the reflected
  voltage wave ($v - iR$).
* **Port resistance ($R_0$) / port conductance ($G_0$):** impedance at a WDF port, set by
  component values and sample rate.
* **Scattering:** computing reflected waves at series and parallel adaptors from the port
  impedances.
* **Nonlinear solver:** root finding (Newton-Raphson, table lookups with SIMD) at root nodes to
  couple tubes, diodes and transistors.
* **Coupled network:** stages that load each other (e.g. preamp, phase inverter, output stage
  and supply) solved together in one Newton step instead of as independent blocks.
* **C1-continuous tube law:** tube currents evaluated so that current and its derivatives have
  no kinks (`TriodeKorenSmooth`, `TriodeTableC1`); avoids supply-dependent distortion from
  table grids.

### Signal chain & oversampling
* **Amp chain:** input network, preamp stages, tone stack, phase inverter, output stage with
  output transformer, power supply, speaker.
* **Original circuit:** every amp model is one original circuit with a fixed preamp and
  power-amp path (`src/plugin/AmpModels.h`). Factory variants are chosen in the amp's own
  panel (Brit Lead '81: MODEL 2204/2203). There are no free preamp/power-amp combinations.
* **Original controls:** a model has exactly the controls of its original (no added master,
  presence or similar). Agreed exception: the CLEAN MOD switch of the Green OD 9.
* **Pedal-to-amp impedance coupling:** the voltage divider $H_{div} = \frac{R_{leak}}{R_{out} + R_{leak}}$
  and low-pass time constant $\tau = (R_{stopper} + R_{out} \parallel R_{leak}) \cdot C_{in}$
  between the pedal's output impedance and the amp's first grid (`docs/models.md`).
* **Pedal chain:** four slots (`PedalChain.h`), each with its own pedal, controls, footswitch and
  model memory. A pedal is loaded by the next active pedal's input; Round Fuzz, Brit Fuzz MkII
  and Treble Booster are solved with the output network of the pedal before them. Pedals that
  are off or empty cost nothing.
* **Green OD 9 CLEAN MOD:** switchable mode (`pedal_ts9_mod`). Stock: $R_3 = 51\,\text{k}\Omega$
  in series with the drive pot ($A_{v,\text{min}} \approx 11.85 / +21.5\,\text{dB}$). Clean mode:
  $R_3 = 4.7\,\text{k}\Omega$ ($A_{v,\text{min}} = 2.0 / +6\,\text{dB}$), so at drive 0 transients
  stay below the 1N4148 diode threshold ($0.6\,\text{V}$); $C_z = 47\,\text{nF}$ (720 Hz mid hump)
  unchanged.
* **Dual-stage pot topology:** one pot that sets the feedback of one stage (pin 1) and the
  input resistance of the next (pin 3) in opposite directions through the wiper (pin 2), as in
  the Brit Blues OD.
* **Brit Blues OD version:** `pedal_bb_version` switches between the production values
  (4k7/3k3, 47 pF) and the first-run values (27k/33k, 10 pF).
* **Round Fuzz version:** `pedal_fuzz_version` switches between the germanium factory version
  (default) and the silicon one (BC108C NPN, 330 ohm in the Q2 collector).
* **Sustain Fuzz version:** `pedal_sustain_version` switches between the '77 values (default)
  and the '73 values of the same four-transistor circuit.
* **Orange Phase version:** `pedal_phase_version` switches between the '74 circuit (default)
  and the '77 circuit with a feedback resistor from the last to the second phase stage.
* **Bucket-brigade delay:** a chain of capacitors that hands its charge on with every clock
  period (`src/dsp/circuits/pedals/BucketBrigade.h`). Delay = stages / (2 x clock frequency); the
  clock runs independently of the sample rate.
* **OTA (transconductance amplifier):** amplifier whose output current is its control current times
  the hyperbolic tangent of the input voltage; the control current sets the gain (Red Comp).
* **Photocell (LDR):** resistor whose value falls with light. It turns bright faster than dark
  (`PhotoCell` in `src/dsp/circuits/pedals/LampModulator.h`, Photo Vibe).
* **CANCEL:** footswitch of the Photo Vibe. It turns the lamp off; the signal still runs through the circuit.
* **Oversampling:** the nonlinear amp chain runs at 176.4/192 kHz (4x at 44.1/48 kHz, 2x at
  88.2/96 kHz) with minimum-phase IIR half-band filters.
* **Sub-sampled parameter smoothing:** control values are smoothed; WDF port resistances and
  scattering matrices are updated every 16 samples (`docs/architecture.md`).
* **Channel routing:** mono in (guitar; left, or L+R if they differ) -> mono amp DSP -> output
  on both channels.

### Plugin architecture & UI
* **Single-view rack UI:** pedal chain, amp front panel with the original controls, cabinet and
  reverb; the plugin's own neutral look, drawn as vectors (no bitmaps, no manufacturer logos).
* **Amp switch:** choosing an amp sets its controls, its original cabinet and the reverb; the
  pedals are never changed by an amp switch. Defaults are applied on the message thread; the
  audio thread uses the target values lock-free until then.
* **Model memory:** the last settings of each amp and of each pedal per slot are kept in the plugin state
  (`ModelMemory.h`); RESET returns only the active amp or pedal to its factory settings.
* **Flat APVTS parameter scheme:** flat parameter IDs for DAW compatibility: `rig_preset`,
  `pedal_type`, `jcm800_model`, `cab_type`, `pedal_drive`, `pedal_tone`, `pedal_level`,
  `pedal_bass`, `pedal_middle` (pedals with a tone stack; `pedal_tone` is their TREBLE),
  `pedal_bypass`, `pedal_ts9_mod`, `pedal_bb_version`, `pedal_fuzz_version`, `pedal_sustain_version`, `pedal_phase_version`, `gain`, `bass`, `middle`, `treble`,
  `presence`, `sag_amount`, `master`, `cab_bypass`, `oversampling_enabled`, `reverb_mix`,
  `reverb_dwell`, `reverb_type`, `output_db`, `volume_normal`, `amp_input`, `tremolo_speed`,
  `tremolo_intensity`, `tremolo_enabled`, `bassman_power`, `bassman_standby_play`,
  `bassman_ground`, `treble_normal`, `bass_normal`, `reverb_footswitch`, `brit_lead_input`.
  Pedal slots 2 to 4 repeat the pedal IDs with the slot number (`pedal2_type` to
  `pedal4_sustain_version`); `pedal_order` holds the signal order of the slots.
  `reverb_dwell`, `reverb_type`, `bassman_power`, `bassman_standby_play` and
  `bassman_ground` have no effect; they stay registered so that saved projects load and the
  host parameter list keeps its order.
  IDs are stored by hosts and are never renamed, even where they carry old working names
  (`jcm800_model`, `pedal_ts9_mod`, `bassman_*`); `tools/check_trademarks.py` allows exactly
  these.

### Model variants
* **Brit Lead '81, 2204 / 2203:** the reference is the **2204** variant (50 W, two EL34,
  `PowerampType::EL34_50W`, `PowerampEL34_2204`), the default of the MODEL switch. The **2203**
  (100 W, four EL34, `PowerampType::EL34_100W`, `PowerampEL34`, supply after the manufacturer
  drawing) is the other position. Preamp, phase inverter and NFB/presence are the same for
  both, as in the original drawings (preamp 1981 "50W & 100W", output stages "2203 STD" and
  "2204 STD"). The panel's INPUT box selects the original High or Low jack
  (`brit_lead_input`, High default). Sources: `docs/brit-lead-preamp.md`, `docs/brit-lead-2204-output-stage.md`,
  `docs/brit-lead-2203-power-supply.md`.

### Speaker & acoustics
* **Nonlinear speaker:** physical simulation of excursion $x$, cone nonlinearity $K_{ms}(x)$
  and back-EMF into the amp.
* **Cabinet responses:** all eleven factory cabinets are physical simulations of their drivers
  in their enclosures (motor, cone, suspension, enclosure and air; `docs/simulated-cabinets.md`),
  not measured or licensed IRs. Mono, 48 kHz, resampled to the host rate in `prepare`; three
  microphone positions (MIC POSITION: Close, Close Axis, Room 1 m).
* **Speaker load:** the output stage sees the same simulated drivers as wired, with Bl(x),
  Kms(x), Le(x) and voice-coil heating (`SimSpeakerNonlinear.h`).
* **Level match:** LEVEL MATCH (on by default) adds a fixed trim per amp after the speaker so
  that every amp at its factory settings is about as loud as the Brit Lead '81.
* **Output level:** the line output follows radiated power (speaker sensitivity, number of
  drivers, rated load), so amps compare at realistic relative loudness.
* **Custom IR loading:** `RigManager::loadWavIR` loads an external WAV impulse response; the
  plugin UI does not offer it.

### Plugin integration
* **APVTS (AudioProcessorValueTreeState):** JUCE's central object for thread-safe parameter
  handling, host automation and preset storage.
