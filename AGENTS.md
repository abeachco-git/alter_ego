# Agent instructions — Alter Ego

## Repository access

- **Discover and use the authenticated GitHub connector first.** Local Git access, cloning, network access and compilation are expected to be unavailable in many agent environments. This is normal and is not a blocker. Follow the [repository workflow](docs/repository-workflow.md) for source, commits, CI and artifact retrieval. Use local tooling when readily available and useful.
- Pin reads to the authorized branch's exact HEAD; preserve concurrent changes. Review the complete candidate diff, reconcile intervening changes and advance only with expected-HEAD/fast-forward protection. Verify the remote result.
- Use established exact-commit CI when local compilation is unavailable. Attempt applicable authenticated alternatives before reporting a blocker; continue all feasible authorized work.

## Engineering contracts

- **Search for and reuse existing helper functions before introducing new logic or UI components.** Inspect owning modules and equivalent consumers across relevant pages and workflows. Extend canonical logic, UI controls and actions where appropriate; express legitimate differences through explicit policy rather than copied logic. Follow UI reference conventions, including host clipboard and chat links.
- Keep domain logic portable, testable C++; separate platform, transport, storage and UI adapters. Preserve architecture, user data, supported compatibility and Nexus ImGui ABI; respect established schema, ownership, lifecycle and freshness contracts.
- Respect thread affinity, lock ordering, cancellation, callback ownership and unload lifetimes. Keep I/O off ordinary render paths. Treat external inputs as untrusted; preserve exact identities, source evidence and prior valid data. Never invent missing data or silently overwrite incompatible databases.
- Extend existing regression coverage for affected and equivalent consumers. Existing tests represent established contracts; do not redefine them without owner approval, weaken assertions, bypass verification or suppress unknown security findings to pass a build.

- Previously qualified ArenaNet source contracts must not be tightened, reinterpreted or replaced as a side effect of supplementary-source integration. Any proposed behavioral change requires demonstrated source evidence, regression coverage and explicit authorization when it alters an accepted contract.

## Independent source authority (owner directive, 2026-12-14)

- Preserve successfully observed game facts: explicit empty, zero (where permitted), false, and empty equipment components are valid. Missing public metadata is not grounds to discard an independently qualified identity, position, quantity, binding or selection.
- InGame (GW2 Live) and ArenaNetApi (HTTP) independently observe facts. Preserve original source timestamps, including unchanged observations. Follow [freshness](docs/freshness.md) in every consumer, repair and worker. Ten minutes governs ordinary polling, twenty minutes between equivalent observations governs selection. No additional reconciliation clock. Historical browsing grants neither perpetual freshness nor operational stock.
- Give eligible InGame work first opportunity. Defer only overlapping automatic demand. Preserve manual retrieval, account settings, API-only information, reset guards and cancellation ownership. Review the [acquisition matrix](docs/d16-acquisition.md) when changing a boundary.
- Every new rejection condition must have an identifiable, evidence-backed reason. Preserve actual structural integrity, qualified namespace/identity, account and relevant template/item boundaries, lifecycle and user authorization. Do not invent confidence thresholds, expected values, timestamp tolerances, plausibility or cross-source agreement checks.
- Initialization, routine expiry, missing observation, pending metadata and disagreement are not structural failure. Never manufacture empty/zero/false from unobserved fields. Metadata-dependent interpretation may remain unavailable without suppressing observed facts.
- Preserve established API-only contracts (including pre-Live Vault rollover safeguards), approved polling intervals (Vault: 15 seconds), refresh behavior and unrelated UI. Reuse existing production helpers; consolidate conflicting rules rather than adding parallel ones. Exercise realistic independent source disagreement and actual owner captures where available.

## Scope and authorization

- Discussion and suggestions are not implementation approval. Complete approved work autonomously; do not repeatedly seek approval for routine engineering decisions.
- Changes to established user interactions, workflows, visual conventions or functional behavior require explicit owner approval. Do not change technical contracts beyond approved scope. Implementation convenience, consistency, refactoring and passing tests do not authorize such changes.
- Develop on `experiment/composable-loadouts` by default. `main` is the tested integration/release branch; merge reviewed checkpoints or synchronize branches only with owner authorization. Main alone publishes scheduled public seeds. DLL publication and new experimental live scans require explicit owner approval.
- Check HEAD, the roadmap and existing implementations; coordinate with concurrent agents. Do not expand scope or perform unrelated refactors.

## Instruction continuity

- Read this file and applicable references at assignment start. Recheck engineering rules, scope and outstanding requirements after context compression, resumption and work-package transitions.
- Maintain a task-specific checklist of original approved requirements, scope limits, established contracts, outstanding work and delivery gates. Carry it across context transitions and handoffs; reconcile it against the original request and subsequent owner decisions, not just the latest plan or summary.
- A partial implementation, commit or passing build does not close outstanding requirements. Continue feasible approved work through delivery without requiring owner reminders.

## Canonical documentation ownership

Keep one current policy per contract. AGENTS owns fundamental engineering and independent source authority; freshness.md owns source selection, observation validity, scheduling, API remainder, manual sync and reset policy; live-companion-integration.md owns provider interface, domain interpretation, installation and lifecycle; storage.md owns persistence and physical stock; live-companion-distribution.md is the user-facing installation guide; ui-components.md owns presentation. Reference the owning contract instead of copying policy. When changing a contract, reconcile affected references and archive superseded instructions in Git history; historical checkpoints are evidence, not active guidance.

## Startup reading and task references

Read this file, [Roadmap](docs/roadmap.md) and [Development status](docs/development-status.md) at assignment start. Consult the repository workflow when establishing access or performing delivery. Retrieve only relevant sections of other references and historical evidence; inspect source and actual callers.

| Task | Reference |
| --- | --- |
| UI and presentation | [UI helper index](docs/ui-components.md) |
| Architecture, APIs, storage, lifecycle and freshness | [Architecture task index](docs/architecture.md) |
| Testing and delivery | [Regression task index](docs/regression-testing.md) |
| Repository access, commits and artifact delivery | [Repository workflow](docs/repository-workflow.md) |
| AE2 build links and interchange | [Shared build specification](docs/shared-build-spec.md) |
| Dataset and asset generation | [Tool inventory](tools/README.md) |

## Completion and delivery

1. Before committing, reconcile every approved requirement with the actual diff. Check helper reuse, removed functionality, unintended behavior and departures from conventions; correct unauthorized changes. Commit on the designated branch and update affected references.
2. For runtime changes, satisfy applicable exact-commit CI and task-specific gates in the [regression guide](docs/regression-testing.md). Diagnose and correct failures within scope; do not weaken or waive gates without owner approval.
3. Retrieve the matching artifact, extract and independently verify the actual DLL per the [repository workflow](docs/repository-workflow.md), and deliver a working binary link with notices. A queued build, CI pass or artifact page alone is not delivery.
4. Documentation-only, publication-only and discussion-only work needs no DLL unless requested. Seed-only changes require applicable independent native seed verification and checks of affected runtime dependencies; the host generator is not a distributed DLL. An evidence-backed seed admission skip is valid for unrelated changes, not a waiver of any affected, previously failed, or explicitly required gate. Changes to seed import or compatibility require targeted checks against existing published archives; release qualification is explicit. Other waivers require owner approval.
5. Before declaring completion, reconcile the original requirements and applicable references. Remove verified and delivered engineering work from the roadmap; record checkpoints in development status. Track any genuinely pending owner live acceptance separately in live acceptance, not as unfinished engineering. Owner acceptance or deferral of live testing does not waive CI, delivery or release gates. Report implementation, verification evidence, approved deviations, limitations and unperformed live tests. For genuine blockers, report the exact failed capability or check, alternatives attempted and outstanding work; never claim unverified results.

## Repository hygiene

- Keep cross-assignment rules here; current approvals, suspensions, priorities and open work in the roadmap; permanent technical contracts in their owning references; verified checkpoints in development status, and host acceptance in live acceptance. Replace superseded entries and use Git history for historical evidence. Preserve unresolved requirements and distinguish proposals from approvals.
- Maintain accurate user-facing documentation, privacy, security, dependency inventory, licenses and notices. Remove obsolete temporary artifacts without removing useful compatibility or diagnostics. Do not auto-merge dependency updates.
