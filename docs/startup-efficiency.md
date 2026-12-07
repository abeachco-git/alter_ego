# Startup efficiency — Package A evidence and B/C handoff

## Accepted baseline

Lead disposition: accept all three native projection optimizations at [4e41bc3d](https://github.com/abeachco-git/alter_ego/commit/4e41bc3d7d732043cbab34714aaa3fb09c5e63ee), [Windows #1409](https://github.com/abeachco-git/alter_ego/actions/runs/47846351633), [artifact 16072248444](https://github.com/abeachco-git/alter_ego/actions/runs/47846351633/artifacts/16072248444), original baseline 1ddee87b7808551eec0273caf5e724f4f9651fc1. 46/46 native tests and exact runtime gates passed. No need to repeat the extensive initial investigation.

| Profile | Aliases median ms old/new | Skin rows median ms old/new | Commerce median ms old/new | Combined median ms old/new | Peak KiB old/new |
| --- | ---: | ---: | ---: | ---: | ---: |
| Standard | 139.119 / 66.1233 | 259.867 / 44.5963 | 110.461 / 47.9762 | 507.481 / 158.750 | 36676 / 24132 |
| Full | 139.479 / 66.5713 | 260.477 / 44.4356 | 111.911 / 48.0615 | 509.201 / 159.068 | 36688 / 24144 |

Five independent native Debug processes per mode, alternating order after parity and warm filesystem cache. No total startup, index or host timing claim. Original combined projection time improved about 69%, peak memory about 34%. Accepted measurements remain evidence for #1409, not a new whole-runtime benchmark.

| Verified generation | Archive SHA-256 | Database SHA-256 |
| --- | --- | --- |
| ArenaNet Standard 47728864593-1 | 73ef6a542261bda81ed2830fd7ed582922e82280f13c8395b3f50d21f64f26ad | de0789eb1a65c414b4fb4a824419bc5e9b22c285c423b907e29abc8f50342bb2 |
| ArenaNet Full 47728864593-1 | ebf0e2c43459bf60910f581464722808577984e4d55107d4c5d84a3db40ad195 | 1c5d876a2de988cfb7ba6fd958ee40cde883139107bb0274cc26e4ca81aee6bf |
| Wiki reader-contract-2 47831460359-1 | 4e09780ed65624f003bfa7a9dfe2a42cea1edca2e28f05f0d17e8c9d015c5a5d | 74374ac18c83597937ea9239cfc81b44b467564c42ff32c1245d87647dcddabc |

Retained downloads: [ArenaNet](https://github.com/abeachco-git/alter_ego/actions/runs/47728864593/artifacts/16021735226), [Wiki](https://github.com/abeachco-git/alter_ego/actions/runs/47831460359/artifacts/16065782533). All DBs Rev 1, integrity and FK checks qualified previously. Both AE1N profiles contain 74,534 reference items, 51,796 projected names (no explicit alias rows), 10,689 catalog skins, 20,145 skin-to-item rows. No new ArenaNet/Wiki acquisition. For A1 category-only benchmark use the existing opt-in workflow marker [category-index-benchmark] or run the existing tool with --category-only and retained archive directory. Existing full reference-init mode remains available. The five paired category samples measure construction on already-read native rows, fresh index versus bucket-reusing live rebuild; vector capacity and bucket counts are allocation proxies, not heap profiling. Equal-name order was always unspecified; do not introduce a new sort policy.

## A1 contracts and instrumentation

The shared RepositoryWorker records establishment and inclusive first/deferred/post-retirement command execution. An actual post-retirement SQLite open is separately labelled reopening; a close command with no resource cannot be mistaken for an open. Connection records the actual SQLite handle construction, schema/application-ID/version/layout/integrity compatibility validation, connection configuration and schema creation/migration separately. ConnectionOwner additionally records the command body excluding construction for initial/reopen calls. Nested spans are inclusive and must not be added together; schema validation may include constructing the canonical in-memory schema, not another runtime connection. Library migration can contain multiple staged SQLite connections; its first repository command includes the staged archive/publication sequence. Market can intentionally return an empty projection without opening a missing file. First command completion is not proof of a database having opened. Existing StartupTimed phase logs include remaining projection work and repository waits; measure actual post-open projection separately by the command body and operation timing, not by subtracting unrelated phase aggregates.

Timing events are bounded, contain only fixed owner/phase names, elapsed time and success/failure, and are drained outside repository commands to the existing Nexus log. The render-side drain uses try-lock only and never waits on a producer. No SQL, paths, account names, secrets or callback invocation under the repository transaction. Steady-state calls with an existing resource do not produce per-command timing logs. Retired generic connections revalidate lazily on next demand. No eager open, change to validation, thread ownership, callback fences, readiness, source policy or SQLite revision. A missing owner/read can still mean absent, failed or partial data; do not manufacture fresh/empty verified state.

| Owner | Worker mechanism | Actual opening/readiness and dependencies |
| --- | --- | --- |
| Settings AE1S | ConnectionOwner::Start | First settings read/write opens or creates and validates; startup preference reading is currently late. Shortcut preference values do not require account identity, but session/account-specific preferences and portable adoption do. |
| Accounts AE1A | ConnectionOwner::Start | First registry command opens/creates; identity proof, order, activity and portable registry adoption depend on registry readiness. |
| Library AE1L | NativeLibrary::Store::Open, dedicated RepositoryWorker | Opens/migrates immediately on first worker command, reads and validates snapshot; legacy staged create/reopen/archive/publish must be retained. Saved library independent of linked account, display enrichment and repair can depend on public metadata. |
| ArenaNet AE1N | ConnectionOwner::Start | Seed maintenance precedes runtime open; actual first admitted command (aliases or another earlier reader) opens/validates, then typed domain projections. Do not label registration as readiness. |
| Wiki AE1K | ConnectionOwner::Start | Seed import precedes runtime open; independent first command qualifies canonical layout, may perform additive compatibility migration; event/consumer reads follow. |
| Private AE1C | ConnectionOwner::Start | First admitted private read/write opens/creates; account-scoped publication requires exact registry proof, epoch and binding. Missing cache does not imply no account data. |
| Market AE1M | Market::Store::Open, dedicated RepositoryWorker | Existing file opened/validated and prices read on first command; absent file deliberately deferred until first valid observation write. Independent of public candidate mapping, joined only in memory. |
| Artwork AE1W | ConnectionOwner::Start | First admitted legacy import or artwork command opens/creates; legacy artwork migration precedes replacement of source public data, queue workers have separate lifetimes. |

**Malformed Commerce:** historical Windows LLP64 stoul accepted negative decimal keys by unsigned wrapping (e.g. -1 -> UINT32_MAX) while Linux unsigned long is wider. Old JSON number conversion could narrow negative or oversized child IDs/copper. The canonical writer stores uint32 IDs and signed int copper; raw negative/oversized key or item integers and out-of-int32 copper cannot be emitted as those raw values by that writer. A1 rejects a malformed staged mapping rather than reviving a fabricated association; keep prior mapping, readiness and generation. Preserve representable zero IDs and signed int32 copper as prior persisted compatibility (not proof of a positive offer), ordered candidate vectors and partial/absent names. Do not infer identity, silently normalize malformed SQL, introduce constraints, alter acquisition eligibility or change price winner policy. Typed SQLite rejects nonnumeric text where STRICT integer columns apply.

## Dependency graph and progressive startup handoff

Current execution remains serial in PrepareStartup, with one global Prepared -> Activating -> Ready release/acquire fence. The arrows below denote necessary prerequisites, not a proposal to parallelize every current call:

- Host AddonLoad: host context, theme/embedded textures, callback/keybind registration -> joined preparation launch. Before global Ready, existing render/options show initialization status and retain intents; host cannot wait on the worker. Only host callbacks may register Quick Access, announce readiness or manipulate ImGui.
- Startup maintenance -> any runtime owner access that touches affected paths. Legacy artwork import -> replacement of its public-data source. Each seed's qualification/import -> corresponding runtime owner opening -> that owner's typed projections. AE1N and AE1K need no mutual ordering purely for seed/owner readiness.
- Settings worker -> actual settings read -> immutable shortcut preferences -> host Quick Access registration. The current LoadSettings occurs after account restoration and public projection because of serial preparation, not because shortcut flags inherently need those domains. Split preferences from account session selection and durable portable registry adoption; do not expose mutable settings prematurely.
- Durable Library open/migration and verified snapshot -> Library view; reference metadata -> enrichment/name repair, not underlying user-authored graph ownership. Library and Fashion ownership must survive reference outages.
- Registry identity/credential proof -> private scope binding/adoption -> selected account and account-specific projections. Registry and private reads can require distinct snapshots; no synchronous cross-owner re-entry. Character restoration, library repair and account selection have actual consumers of public metadata; qualify these separately rather than assuming all public data is required.
- AE1N definitions -> native reference and catalog projections, skin catalog/index, Commerce map. Wiki consumer facts -> relevant helpers. Wiki failure must not invalidate qualified ArenaNet or private evidence. Market data and private stock -> independently qualified Shopping price/eligibility projection; missing market/Wiki never implies free or verified absence.
- Host-only activation currently follows every phase and calls UpdateMainShortcut/UpdateInventoryShortcut and ready events; basic UI availability, feature readiness and global integration/event readiness are different concepts. B must keep event and feature fences explicit, preserve early keybind intent, and keep current shutdown/callback ownership.
- Owner registration failure is not proof of global failure: existing code logs several owner failures and continues; an uncaught preparation exception fails the coordinator. B needs explicit domain readiness/failure states without exposing uninitialized state or blocking unrelated UI. No global Ready announcement until its contract is satisfied.
- Current post-activation TickAutomaticPublicCatalogs invokes due checks for stats, dyes, skins, Commerce catalog, Vault and Wiki events together. C measures admission, actual transport and contention under existing freshness, idle and demand contracts; no new live campaign.

## Explicitly transferred qualification

This is scope transfer by lead disposition, not evidence of successful tests. Neither package is implemented in A1.

| Outstanding requirement | Destination |
| --- | --- |
| Mature private-account startup measurements | B |
| Complete Windows/Nexus startup timings | B |
| Quick Access and feature readiness timings | B |
| Whole-runtime peak and retained memory | B |
| Mixed missing-database startup scenarios | B/C |
| Complete production seed installation benchmarks | C |
| Validated clean-install database adoption | C |
| Post-activation refresh contention and transport measurements | C |
| Full startup cancellation and live shutdown qualification | B/C |

B focuses on progressive startup and early Quick Access, with dependency-safe feature readiness. C focuses on seed installation and scheduling. Prior native import evidence (not whole-runtime): Standard 11.08 s, Full 21.38 s, Wiki 21.87 s; independent repeat Standard 10.54 s and Full median 20.63 s. Retain seed merge, newer-local preservation, compatibility and fail-closed validation. No schema changes, new dependency, acquisition, publication, main merge or public DLL release authorized.

## A1 checklist

- Correct eight-owner instrumentation and preserve lazy and dedicated worker semantics.
- Exercise actual shared category build, staged publication, cancellation and live rebuild; qualify actual production-sized indices.
- Exercise malformed Commerce mapping, Windows LLP64 comparison and canonical persisted integer contract, prior valid publication and price consumer behavior.
- Preserve accepted #1409 evidence and transfer outstanding B/C requirements.
- Reconcile roadmap, development status and technical references.
- Exact-commit CI, independent matching DLL archive/binary verification, notices and SHA-256; record result after delivery. Final lead acceptance remains separate.
