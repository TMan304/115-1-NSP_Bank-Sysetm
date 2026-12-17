# Domain Docs

How the engineering skills should consume this repo's domain documentation when exploring the codebase.

## Before exploring, read these

- **`docs-en/GLOSSARY.md`**: project terminology. If `docs-en/GLOSSARY-MAP.md` exists, it points at one `GLOSSARY.md` per context; read each one relevant to the topic.
- **`docs-en/adr/`**: read ADRs that touch the area you're about to work in. In multi-context repos, also check `docs-en/<context>/adr/` for context-scoped decisions.
- **`docs-en/REQUIREMENTS.md`**: the assignment requirements (what was asked for).
- **`docs-en/SPEC.md`**: the actual specification (what is being built).
- **`docs-en/PROJECT_STRUCTURE.md`**: directory, target, and ownership map.

If any of these files don't exist, **proceed silently**. Don't flag their absence; don't suggest creating them upfront. The `/domain-modeling` skill (reached via `/grill-with-docs` and `/improve-codebase-architecture`) creates them lazily when terms or decisions actually get resolved.

## File structure

This repo is single-context:

```
/
├── docs-en/
│   ├── GLOSSARY.md
│   └── adr/
├── libs/
└── apps/
```

If the repo later becomes multi-context, add `docs-en/GLOSSARY-MAP.md` pointing to one `GLOSSARY.md` per context.

## Use the glossary's vocabulary

When your output names a domain concept (in an issue title, a refactor proposal, a hypothesis, a test name), use the term as defined in `docs-en/GLOSSARY.md`. Don't drift to synonyms the glossary explicitly avoids.

If the concept you need isn't in the glossary yet, that's a signal: either you're inventing language the project doesn't use (reconsider) or there's a real gap (note it for `/domain-modeling`).

## Flag ADR conflicts

If your output contradicts an existing ADR, surface it explicitly rather than silently overriding:

> _Contradicts ADR-0007 (event-sourced orders), but worth reopening because…_
