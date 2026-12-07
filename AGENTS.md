# Agent instructions — Alter Ego

## Scope and authorization

- Discussion and suggestions are not implementation approval. Complete approved work autonomously; do not repeatedly seek approval for routine engineering decisions.
- Changes to established user interactions, workflows, visual conventions or functional behavior require explicit owner approval. Do not change technical contracts beyond approved scope. Implementation convenience, consistency, refactoring and passing tests do not authorize such changes.
- Develop on `experiment/composable-loadouts` by default. `main` is the tested integration/release branch; merge reviewed checkpoints or synchronize branches only with owner authorization. Main alone publishes scheduled public seeds. DLL publication and new experimental live scans require explicit owner approval.
- Check HEAD, the roadmap and existing implementations; coordinate with concurrent agents. Do not expand scope or perform unrelated refactors.

## Instruction continuity and compliance

- This file is a binding execution contract for the entire assignment. Read it and applicable references at the start, before implementation, between work packages, after context compression or resumption, before committing and before final delivery.
- Maintain a task-specific checklist of original approved requirements, scope limits, established contracts, outstanding work and delivery gates. Carry it across context transitions and handoffs; reconcile it against the original request and subsequent owner decisions, not just the latest plan or summary.
- At each checkpoint, verify compliance and correct deficiencies within scope. A partial implementation, commit or passing build does not close outstanding requirements. Continue feasible approved work through delivery without requiring owner reminders.

## Repository access and collaboration

- Prefer a local checkout; use the authenticated GitHub connector for source, commits, verification and artifact retrieval when local Git or network access is unavailable. Follow the [repository workflow](docs/repository-workflow.md) for exact procedures and tool examples.
- Pin reads to the authorized branch's exact HEAD; preserve concurrent changes. Review the complete candidate diff, reconcile intervening changes and advance only with expected-HEAD/fast-forward protection. Verify the remote result.
- A missing checkout or compiler alone is not a blocker. Discover and attempt applicable authenticated operations and established CI before reporting a blocker.

## Required references

Start with [Roadmap](docs/roadmap.md) for scope and [Development status](docs/development-status.md) for checkpoints. Read only relevant task-index sections; inspect source and actual callers.

| Task | Reference |
| --- | --- |
| UI and presentation | [UI helper index](docs/ui-components.md) |
| Architecture, APIs, storage, lifecycle and freshness | [Architecture task index](docs/architecture.md) |
| Testing and delivery | [Regression task index](docs/regression-testing.md) |
| Repository access, commits and artifact delivery | [Repository workflow](docs/repository-workflow.md) |
| AE2 build links and interchange | [Shared build specification](docs/shared-build-spec.md) |
| Dataset and asset generation | [Tool inventory](tools/README.md) |

## Engineering contracts

- Before designing changes, inspect existing helpers, owning modules and equivalent consumers across relevant pages and workflows. Reuse canonical logic, UI controls and actions; express legitimate differences through explicit policy rather than copied logic. Follow UI reference conventions, including host clipboard and chat links.
- Clears and Wizard’s Vault are owner-protected reset-sensitive exceptions. Preserve their existing rollover, reset invalidation and retry behavior during ordinary freshness corrections; follow the explicit policy in [Freshness](docs/freshness.md#reset-sensitive-exceptions-owner-directive-2026-12-07).
- Keep domain logic portable, testable C++; separate platform, transport, storage and UI adapters. Preserve architecture, user data, supported compatibility and Nexus ImGui ABI; respect established schema, ownership, lifecycle and freshness contracts.
- Respect thread affinity, lock ordering, cancellation, callback ownership and unload lifetimes. Keep I/O off ordinary render paths. Treat external inputs as untrusted; preserve exact identities, source evidence and prior valid data. Never invent missing data or silently overwrite incompatible databases.
- Extend existing regression coverage for affected and equivalent consumers. Existing tests represent established contracts; do not redefine them without owner approval, weaken assertions, bypass verification or suppress unknown security findings to pass a build.

## Completion and delivery

1. Before committing, reconcile every approved requirement with the actual diff. Check removed functionality, unintended behavior and departures from conventions; correct unauthorized changes. Commit on the designated branch and update affected references.
2. For runtime changes, satisfy all exact-commit CI and task-specific gates in the [regression guide](docs/regression-testing.md). Diagnose and correct failures within scope; do not weaken or waive gates without owner approval.
3. Retrieve the matching artifact, extract and independently verify the actual DLL per the [repository workflow](docs/repository-workflow.md), and deliver a working binary link with notices. A queued build, CI pass or artifact page alone is not delivery.
4. Documentation-only, publication-only and discussion-only work needs no DLL unless requested. Seed-only changes require independent native seed workflow verification and checks of affected runtime dependencies; the host generator is not a distributed DLL. Other waivers require owner approval.
5. Before declaring completion, recheck this file, applicable references and the original requirements checklist. Close verified and delivered work; reconcile the roadmap and development status. Report canonical implementation, reviewed consumers, verification evidence, approved deviations, limitations and unperformed live tests. For genuine blockers, report the exact failed capability or check, alternatives attempted and outstanding work; never claim unverified results.

## Repository hygiene

- Keep cross-assignment rules here; current approvals, suspensions, priorities and open work in the roadmap; permanent technical contracts in their owning references; verified checkpoints and live acceptance in development status and its linked references. Replace superseded entries and use Git history for historical evidence. Preserve unresolved requirements and distinguish proposals from approvals.
- Maintain accurate user-facing documentation, privacy, security, dependency inventory, licenses and notices. Remove obsolete temporary artifacts without removing useful compatibility or diagnostics. Do not auto-merge dependency updates.
