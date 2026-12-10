# Domain Docs

How the engineering skills should consume this repo's domain documentation when exploring the codebase.

## Before exploring, read these

- **`CONTEXT.md`** at the repo root: domain vocabulary
- **`docs/architecture.md`**: signal chain, processing rates, parameters, UI
- **`docs/models.md`** and the model documents it links: what each model contains

If any of these files don't exist, proceed silently.

## What the docs contain

The documentation describes the plugin as it is now. It holds no development or bug
history, no lists of what is missing or planned, and no status scores. Open work belongs
in GitHub issues (`docs/agents/issue-tracker.md`). When a change alters the design or a
model, update the affected document so it again describes the current state; there is no
separate decision log.

## Use the glossary's vocabulary

When your output names a domain concept (in an issue title, a refactor proposal, a hypothesis, a test name), use the term as defined in `CONTEXT.md`. Don't drift to synonyms the glossary explicitly avoids.

## Flag design conflicts

If your output contradicts `docs/architecture.md` or a model document, surface it explicitly rather than silently overriding.
