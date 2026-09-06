Status: resolved
Type: task
Blocked by: 16

# Issue 17: Workflow Documentation, ADR 0004 & .scratch Governance Consolidation

## Problem
Governance and workflow tracking drifted during recent DSP fixes:
1. .scratch/dsp/ lacks a canonical spec.md and wayfinder map.md.
2. Tickets 01–16 in .scratch/dsp/issues/ lack canonical status headers (Status: resolved), dependency markers (Blocked by:), and resolution records.
3. Architecture Decision Records (docs/adr/) end at ADR 0003 (2026-08-28), omitting major architectural additions:
   - Modular routing topology alongside sweet-spot presets.
   - Dual-stage drive potentiometer physical model (Marshall BB-1).
   - Real-time bilinear pedal-to-amp impedance coupling filter (R_out -> R_leak || C_in, R_stopper).
   - Bidirectional Klippel back-EMF poweramp feedback coupling.
4. CONTEXT.md does not define these newly introduced domain concepts.
5. Stray external directory learn_indian_clubs/ was accidentally tracked in git.

## Tasks
1. Author .scratch/dsp/spec.md establishing the physical circuit & impedance coupling specification.
2. Author .scratch/dsp/map.md establishing the wayfinding index of all closed decisions.
3. Update .scratch/dsp/issues/01 through 16 with canonical triage headers, blocking edges, and resolution blocks.
4. Author docs/adr/0004-pedal-to-amp-impedance-coupling-and-modular-routing.md.
5. Update CONTEXT.md with definitions for impedance coupling, dual-stage potentiometer topology, and modular routing.
6. Untrack and remove accidental external folder learn_indian_clubs/ from git.
7. Run all 5 test suites to confirm zero regressions.

## Acceptance Criteria
- [x] Every issue 01–17 in .scratch/dsp/issues/ has canonical Status: and Type: lines.
- [x] .scratch/dsp/spec.md and .scratch/dsp/map.md exist and match the issue tracker format.
- [x] ADR 0004 is published in docs/adr/.
- [x] CONTEXT.md includes the new domain terms.
- [x] learn_indian_clubs/ is removed from git tracking.
- [x] All 5 test suites pass cleanly.

## Resolution
Consolidated the entire governance and workflow documentation per Matt Pocock's skills and /writing-for-agents standards. Published spec.md, map.md, ADR 0004, updated CONTEXT.md and AUDIT_REPORT.md, standardized all 17 DSP issues, and cleaned git tracking.
