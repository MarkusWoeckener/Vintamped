# Fuzz Face Circuit Alignment & Load Specification

## Reference
Dallas-Arbiter Fuzz Face (1966) Germanium PNP (NKT275 / AC128)
Historical Analysis: R.G. Keen "The Technology of the Fuzz Face" (GeoFex, 1998)

## Circuit Topology
- Power Supply: Positive Ground (0V GND), Negative rail Vee = -9.0V.
- Input Coupling: Cin = 2.2 uF. Internal DAW generator source impedance Rin = 8.2k (modeling passive guitar pickup source resistance).
- Shunt Feedback: Rf = 100k connected from Q2 emitter to Q1 base.
- Q1 Stage: Emitter to GND (0V), Base connected to Cin and Rf, Collector load Rc1 = 33k (to -9V), DC-coupled to Q2 base.
- Q2 Stage: Emitter degeneration with 1k linear Fuzz pot and Cfuzz = 20 uF.
- Collector Output Network:
  - Total collector load: Rc2_bot = 8.2k (connected to Q2 collector) and Rc2_top = 470 Ohm (connected to -9V rail / AC ground).
  - Tapped at junction between 470 Ohm and 8.2k: tap ratio = 470 / (8200 + 470) = 470 / 8670.
  - Output AC coupling: Cout = 0.01 uF (10 nF) feeds 500k volume potentiometer.
- Wiper Output Impedance:
  - Thévenin source impedance at the volume pot top lug: Rs = Rc2_top || (Rc2_bot + ro,Q2) ~ 470 Ohm (active region) / 444.5 Ohm (saturated).
  - Poti wiper fraction r = volume * (0.574 + 0.426 * volume).
  - Zout(r) = (r * Rvol * ((1 - r) * Rvol + Rs)) / (Rvol + Rs).
  - At volume = 1 (r = 1): Zout = (Rvol * Rs) / (Rvol + Rs) ~ Rs ~ 469.6 Ohm (resolves the 0 Ohm bug).
  - At volume = 0 (r = 0): Zout = 0 Ohm.
- 15 kHz Post-Filter:
  - Lumped model of AC128 transit frequency / parasitic collector-base capacitance (Cbc) smoothing ultrasonic clipping edges.

## Verification Requirements
- DC bias / quiescent operating point analytical check.
- Small-signal matrix across Fuzz and Volume.
- Overdriven large-signal clipping check.
- Output impedance verification across Volume range, strictly rejecting the 0 Ohm at volume=1 bug.
- Mutation counter-test failing on corrupted component.
- Real-time callback in acceptance contract with active Fuzz Face and parameter automation.
