Status: resolved
Type: task
Blocked by: 14

﻿# Issue 15: Fix Marshall Bluesbreaker Dual-Stage Drive Potentiometer & Stage 2 Gain

## Problem
In the Marshall Bluesbreaker (BB-1) pedal model, Stage 2 (IC1B inverting soft clipper) was implemented with a fixed gain of 22x (`vThev = -22.0f * vAc`), regardless of the `Drive` knob setting.
For a standard guitar input of 0.2V peak, this produced `vThev = -4.4V`, driving the clipping diodes (1.2V threshold) heavily into square-wave distortion even at `Drive = 0.00`.

## Circuit Analysis (Authentic BB-1 Schematic)
In the authentic vintage BB-1 circuit (1991/1992):
- The 100k linear Drive potentiometer is wired in a unique dual-stage configuration:
  - Wiper (Pin 2) connects to IC1A output (Pin 1).
  - Pin 1 connects to IC1A inverting feedback node (Pin 2).
  - Pin 3 connects to Stage 2 input coupling capacitor C5 (100nF) and R8 (10k).
- At min drive (`Drive = 0.00`):
  - Stage 1 feedback resistance is 0 Ohm -> Stage 1 voltage gain is 1.0 (0 dB).
  - Resistance in series with Stage 2 input is 100k Ohm -> total input resistance is `100k + 10k = 110k Ohm`.
  - Feedback resistor R9 is 220k Ohm -> Stage 2 gain is `-220k / 110k = -2.0` (6 dB).
  - For `vIn = 0.2V`, `vThev = -0.4V`, which is far below the 1.2V diode threshold -> 0% clipping / 100% clean sound!
- At max drive (`Drive = 1.00`):
  - Stage 1 feedback resistance is 100k Ohm -> Stage 1 voltage gain is ~8.0x.
  - Series resistance into Stage 2 is 0 Ohm -> total input resistance is 10k Ohm.
  - Stage 2 gain is `-220k / 10k = -22.0`.
  - Total gain into clipping diodes is ~176x -> full rich singing overdrive.

## Tasks
1. Implement the authentic dual-stage Drive potentiometer equations in `MarshallBluesbreaker.h`.
2. Update the interstage coupling filter cutoff dynamically with Drive pot series resistance.
3. Update `pedals_tests` to verify clean pass-through at `Drive = 0.00` and authentic clipping at higher drive.
4. Verify all test suites pass.
5. Deploy binaries and bump version to v0.5.7.

## Resolution
Resolved and verified via unit tests, release builds, and primary circuit schematics.
