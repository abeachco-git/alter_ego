# Agent instructions — Alter Ego

## Scope and collaboration

- Discussion and suggestions are not implementation approval. Implement approved work without repeatedly asking about routine decisions.
- Develop on `experiment/composable-loadouts` by default. `main` is the tested integration/release branch; merge reviewed checkpoints into main or synchronize main back into experimental only with owner authorization. Main alone publishes scheduled public seeds. Do not publish a DLL or initiate a new experimental live scan without explicit owner approval.
- Check HEAD, existing implementations and the roadmap before starting. Coordinate with concurrent agents; close the approved scope without speculative expansion or unrelated refactors.

## Read the relevant references

Read [Roadmap](docs/roadmap.md) for current approvals, priorities and restrictions, and [Development status](docs/development-status.md) for verified checkpoints and outstanding acceptance. Read only the technical references relevant to the assignment.

| Task | Reference |
| --- | --- |
| UI and presentation | [UI components](docs/ui-components.md) |
| Architecture, APIs, storage, lifecycle and freshness | [Architecture](docs/architecture.md) |
| Testing, CI and delivery | [Regression testing](docs/regression-testing.md) |
| Build links and interchange | [Shared build specification](docs/shared-build-spec.md) |
| Dataset and asset generation | [Tool inventory](tools/README.md) |

## Engineering rules

- One source of truth: audit equivalent consumers, reuse canonical helpers and owners, and express legitimate differences through explicit policy rather than copied logic. Keep domain logic portable, testable C++; separate platform, transport, storage and UI adapters.
- Preserve established architecture, user data, supported compatibility and the Nexus ImGui ABI. Do not change schema, ownership, lifecycle, refresh policy or other established contracts beyond approved scope.
- Respect thread affinity, lock ordering, cancellation, callback ownership and unload lifetimes. Keep I/O off ordinary render paths. Treat external inputs as untrusted; preserve exact identities, source evidence, and prior valid data. Never invent missing data or silently overwrite incompatible databases.
- Reuse canonical UI controls and actions; follow the UI reference, including host clipboard and chat-link conventions.
- Extend existing regression coverage, including equivalent consumers. Never weaken assertions, bypass verification or suppress unknown security findings to obtain a passing build. Keep GitHub Actions JavaScript runtimes current (Node.js 24 or later); run the action-runtime guard, qualify new action references against upstream manifests, and never re-enable an obsolete Node runtime.

## Completion and delivery

1. Commit the approved change on the designated branch, reconcile the roadmap and affected references, and report the canonical implementation and reviewed consumers.
2. For runtime changes, verify exact-commit CI, including required regressions, sanitizers, SQLite benchmark, Windows x64 UCRT compilation, binary and distribution checks. Follow the regression guide for additional task-specific gates. Diagnose and correct failures within scope.
3. Retrieve the matching artifact, extract and independently verify the DLL, then deliver a working link to the actual binary with notices. Report remaining limitations and unperformed live testing. A queued build or artifact page alone is not delivery.
4. Documentation-only, publication-only and discussion-only work needs no DLL unless requested. For seed-only changes verify the independent native seed workflow and any actually affected runtime dependencies; the host generator is not a distributed DLL. Other waivers require owner approval. If a genuine blocker prevents completion, report it accurately; never fabricate delivery or promise unsupported background work.

## Repository hygiene

- Keep this file limited to rules relevant across assignments. Put current approvals, suspensions, priorities and open tasks in the roadmap; permanent technical contracts in their owning references; verified checkpoints and live acceptance in development status. Use Git history instead of historical task ledgers.
- Close completed roadmap items only after required verification and delivery. Preserve unresolved requirements and distinguish proposals from approvals.
- Maintain accurate user-facing documentation, privacy, security, dependency inventory, licenses and notices. Remove obsolete temporary artifacts without removing useful compatibility or diagnostics. Do not auto-merge dependency updates.
