# ADR 0003: Channel Routing, Smart Presets & Pure Vector GUI

* **Status:** Accepted; decision 2 refined (see note)
* **Date:** 2026-08-28

## Context
Guitar signals arrive as mono inputs but need a stereo output. Switching amps should sound
right immediately, and the UI should be light and scalable without image files.

## Decisions
1. **Mono in -> stereo out routing:**
   * Mono WDF amp processing (half the CPU of true stereo).
   * Stereo output after the speaker/IR section.
2. **Smart default preset load:**
   * When the amp changes, its controls and its original cabinet are set to sensible
     defaults for that amp.
3. **Pure vector rendering (JUCE Graphics):**
   * All knobs, scales and front panels are drawn as vectors (`juce::Path`, gradients).
   * No bitmap dependencies; sharp at every display scaling (HiDPI).

## Consequences
* **Pros:**
  * Low CPU load.
  * A playable sound right after switching amps.
  * Small binary without image files, fully scalable.

## Notes (current state)
* On stereo tracks one rig runs for the guitar input (left, or L+R if they differ) and its
  output goes to both channels (PR #27).
* Decision 2 refined by #67/#68: the amp menu changes the amp controls, its original cabinet
  and reverb, never the pedal. The plugin remembers the last settings per amp and per pedal;
  RESET buttons return the active amp or pedal to its factory settings. Defaults are applied
  on the message thread only; until then the DSP uses the target values lock-free.
* The front panels use the plugin's own neutral look (no manufacturer logos, #76).
