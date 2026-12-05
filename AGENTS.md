# Agent instructions — Alter Ego

## Scope and collaboration

- Discussion and suggestions are not implementation approval. Implement approved work without repeatedly asking about routine decisions.
- Implementation autonomy applies to engineering decisions within approved scope. Changes to established user interactions, workflows, visual conventions or functional behavior require explicit owner approval.
- Develop on `experiment/composable-loadouts` by default. `main` is the tested integration/release branch; merge reviewed checkpoints into main or synchronize main back into experimental only with owner authorization. Main alone publishes scheduled public seeds. Do not publish a DLL or initiate a new experimental live scan without explicit owner approval.
- Check HEAD, existing implementations and the roadmap before starting. Coordinate with concurrent agents; close the approved scope without speculative expansion or unrelated refactors.

## Repository access and commits

- A local checkout is preferred when available, not mandatory. Use the authenticated GitHub connector to inspect, edit, commit, verify and retrieve artifacts when local Git or direct network access is unavailable. Follow [repository workflow](docs/repository-workflow.md) for the supported procedures and concrete tool examples.
- Pin reads to the authorized branch's exact HEAD, preserve concurrent changes, review the complete candidate diff and advance the branch only with expected-HEAD/fast-forward protection. Reconcile intervening changes before retrying.
- Lack of a local checkout or compiler alone is not a blocker. Discover and attempt the available authenticated repository operations and use established CI for required verification. Report the exact failed or unavailable capability and continue feasible authorized work; do not weaken delivery gates.

## Read the relevant references

Start with [Roadmap](docs/roadmap.md) for scope and [Development status](docs/development-status.md) for current checkpoints. Use the task index to read relevant sections only. Search source and existing callers before adding a helper.

| Task | Reference |
| --- | --- |
| UI and presentation | [UI helper index](docs/ui-components.md): choose the canonical control and owning source |
| Architecture, APIs, storage, lifecycle and freshness | [Architecture task index](docs/architecture.md) |
| Testing and delivery | [Regression task index](docs/regression-testing.md) |
| Repository access, commits and artifact delivery | [Repository workflow](docs/repository-workflow.md) |
| AE2 build links and interchange | [Shared build specification](docs/shared-build-spec.md) |
| Dataset and asset generation | [Tool inventory](tools/README.md) |

## Engineering rules

- One source of truth: audit equivalent consumers, reuse canonical helpers and owners, and express legitimate differences through explicit policy rather than copied logic. Keep domain logic portable, testable C++; separate platform, transport, storage and UI adapters.
- Preserve established architecture, user data, supported compatibility and the Nexus ImGui ABI. Do not change schema, ownership, lifecycle, refresh policy or other established contracts beyond approved scope.
- Respect thread affinity, lock ordering, cancellation, callback ownership and unload lifetimes. Keep I/O off ordinary render paths. Treat external inputs as untrusted; preserve exact identities, source evidence, and prior valid data. Never invent missing data or silently overwrite incompatible databases.
- Reuse canonical UI controls and actions; follow the UI reference, including host clipboard and chat-link conventions.
- Extend existing regression coverage, including equivalent consumers. Never weaken assertions, bypass verification or suppress unknown security findings to obtain a passing build. Existing regression tests represent established contracts. Do not redefine those contracts to accommodate an implementation without owner approval.

## Completion and delivery

1. Before committing, review the actual diff against the approved scope. Identify unintended behavioral changes, removed functionality and departures from established conventions. Correct unauthorized changes before committing and explicitly disclose any approved deviations in the completion report. Commit the approved change on the designated branch, reconcile the roadmap and affected references, and report the canonical implementation and reviewed consumers.
2. For runtime changes, verify exact-commit CI, including required regressions, sanitizers, SQLite benchmark, Windows x64 UCRT compilation, binary and distribution checks. Follow the regression guide for additional task-specific gates. Diagnose and correct failures within scope.
3. Retrieve the matching artifact, extract and independently verify the DLL, then deliver a working link to the actual binary with notices. Report remaining limitations and unperformed live testing. A queued build or artifact page alone is not delivery.
4. Documentation-only, publication-only and discussion-only work needs no DLL unless requested. For seed-only changes verify the independent native seed workflow and any actually affected runtime dependencies; the host generator is not a distributed DLL. Other waivers require owner approval. If a genuine blocker prevents completion, report it accurately; never fabricate delivery or promise unsupported background work.

## Repository hygiene

- Keep this file limited to rules relevant across assignments. Put current approvals, suspensions, priorities and open tasks in the roadmap; permanent technical contracts in their owning references; verified checkpoints and live acceptance in development status. Use Git history instead of historical task ledgers.
- Close completed items after required verification and delivery. Replace superseded status entries; link historical evidence in Git. Preserve unresolved requirements and distinguish proposals from approvals.
- Maintain accurate user-facing documentation, privacy, security, dependency inventory, licenses and notices. Remove obsolete temporary artifacts without removing useful compatibility or diagnostics. Do not auto-merge dependency updates.
