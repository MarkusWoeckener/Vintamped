# Issue tracker: GitHub Issues

Issues for this repo live as GitHub Issues in `MarkusWoeckener/WDFGuitarRig` (since 2026-12-07). Older specs and tickets in `.scratch/` stay as historical reference.

## Conventions

- One ticket per issue; use the `## What to build`, `## Acceptance criteria`, `## Blocked by` headings
- Triage state is a label (see `triage-labels.md`)
- Blocking edges use GitHub's native issue dependencies ("Blocked by"), and are also listed as `#NN` in the body
- Comments and conversation happen on the issue

## When a skill says "publish to the issue tracker"

Create a GitHub issue (REST: `POST /repos/MarkusWoeckener/WDFGuitarRig/issues`), in dependency order so blockers have numbers first, then add `blocked_by` dependencies.

## When a skill says "fetch the relevant ticket"

Read the issue including its comments. The user will normally pass the issue number.
