# ADR 0004: Pedal-to-Amp Impedance Coupling & Modular Routing Architecture

* **Status:** Accepted; decisions 1 and 4 superseded (see note)
* **Date:** 2026-09-06

## Context
The original architecture (ADR 0002 and ADR 0003) had five hard-wired amp rigs in which
pedals fed the tube preamps as ideal zero-ohm voltage sources. In reality the output
impedance of a pedal ($R_{out}$) interacts with the amp's input network (grid leak
$R_{leak} = 1.0\,\text{M}\Omega$, grid stopper $R_{stopper} \in [34\,\text{k}\Omega, 68\,\text{k}\Omega]$
and Miller plus cable capacitance $C_{in} \approx 160 - 210\,\text{pF}$). Unbuffered vintage
pedals with a high-impedance volume pot lose about 1 dB of level into $1\,\text{M}\Omega$ and
are dynamically treble-damped, while low-impedance transistor buffers pass through almost
without loss.

## Decisions
1. **Modular signal-flow architecture (RigManager):** every stage (pedal, preamp, power amp,
   cabinet) selectable on its own, next to the five factory rigs.
2. **Physical output impedance of the pedals:** each pedal exposes its circuit output
   impedance through `getOutputImpedance()`:
   - Green OD 9 (after the TS9 schematic): 470 ohm series output resistor
   - Yellow Asym OD (after the SD-1 schematic): 1 k series output resistor
   - Brit Blues OD (after the BB-1 schematic): from the volume pot position and output network
   - Round Fuzz Ge (after the Fuzz Face schematic): from the 500 k volume pot position and the
     470 ohm collector tap
   - Treble Booster (after the Rangemaster schematic): from the 10 k BOOST pot position
3. **Real-time impedance and Miller coupling:** inside the oversampled block, RigManager
   computes before the first tube stage
   $$H_{div} = \frac{R_{leak}}{R_{out} + R_{leak}}, \qquad
     \tau = (R_{stopper} + R_{out} \parallel R_{leak}) \cdot C_{in}$$
   and applies them as a latency-free one-pole low-pass filter.
4. **Physical master volume:** a master control between phase inverter and output tube grids.

## Consequences
* **Pros:**
  * Realistic treble roll-off and level loss with vintage pedals versus modern buffers.
  * No heuristics or artificial EQ compensation; plain component interaction.
* **Cons:**
  * One extra one-pole filter per oversampled sample (negligible CPU).

## Notes (current state)
* Decision 1 is superseded by #39 / PR #40: every amp is one original circuit with a fixed
  preamp and power-amp path. There are no free preamp/power-amp combinations and no
  "Custom" rig. Pedal and cabinet stay freely selectable.
* Decision 4 is superseded by the rule to model original controls only: amps without a
  master in the original (Tweed 4x10, Blackface '65, Class-A 30, Brit KT66) have none.
* Pedal output loads, pots and tapers follow the original schematics since #60/#61.
