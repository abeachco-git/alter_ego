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

## A1 exact qualification and delivery — engineering complete, lead acceptance pending

Runtime commit [26d7690a](https://github.com/abeachco-git/alter_ego/commit/26d7690aa32f64af16c0d9d5f8a6bf7a317f3890), [Windows #1412](https://github.com/abeachco-git/alter_ego/actions/runs/47853431092), attempt 1; [artifact 16074798358](https://github.com/abeachco-git/alter_ego/actions/runs/47853431092/artifacts/16074798358). Exact CI: 47/47 native regressions; sanitizer ASan/UBSan, SQLite benchmark, category-only production benchmark, UCRT build, resources, embedded version, binary and distribution-notice verification all passed. Matching public-seed [#524](https://github.com/abeachco-git/alter_ego/actions/runs/47853431067), Wiki [#134](https://github.com/abeachco-git/alter_ego/actions/runs/47853431032) and dependency [workflow](https://github.com/abeachco-git/alter_ego/actions/runs/47853430958) passed. No acquisition, seed publication or DLL release was authorized or initiated by A1. Initial correction 0e54f4c4 had 46/46 and passed category CI (#1410); final refinement supersedes it. Concurrent Statistics grid work at 62e579cb was preserved without overlap; its independent acceptance is not claimed here.

Independently downloaded ZIP 6,187,974 bytes, SHA-256 `29795de6ccce3383f3505763126c48439dd08da30e3b618d7b6ef93555c88f0a` matches GitHub; ZIP CRCs passed. DLL 9,427,968 bytes, SHA-256 `4b39834531d08d80d0ed705903afb3b5443a58050ec43425570133a6471e827b`, PE32+ x86-64, ucrtbase.dll and GetAddonDef independently confirmed. Embedded version 1.1.2.1412, attempt 1, run 47853431092, exact runtime commit verified from binary. LICENSE and THIRD_PARTY_NOTICES.txt match the commit's exact Git blobs; SHA-256 respectively `f0d956be582da460d417a38963ddb71350cf084f51fa8daf65de978133582bd5` and `057ab91d0c1c2e51fcff51b7f9b4cc487b37762b3f1abfb665913a624ba45c87`. Delivery includes DLL, notices and checksums. This is a development delivery, not publication.

### Category index production benchmark

Five paired native Debug CI samples on the exact pinned Standard and Full input databases; index only, not entire startup. Both have 10,689 catalog skins, 50 categories, 10,582 indexed memberships (107 Gathering excluded), vector capacity 14,808 and 59 buckets for both paths. Shared production category helper gives exact parity for the same ordered native rows. Independent read-only checks found 141 blank skin names and 32 duplicate-name groups per profile (raw category keys); fixtures also cover independent Fashion membership, normalized weapon names, blank/duplicate names, cancellation and coherent generation/status publication.

| Profile | Fresh median ms (range) | Live reuse median ms (range) |
| --- | ---: | ---: |
| Standard | 10.8696 (10.8325–11.3740) | 10.9914 (10.7122–11.3115) |
| Full | 10.8729 (10.6415–11.6396) | 11.0485 (11.0053–11.3226) |

No meaningful additional live rebuild time is demonstrated; reused bucket storage avoids the replacement-table allocation. Additional isolated GCC 14.2 C++17 -O2 host probe: exact shared category header blob be6fa2f8712198f93dbfc69fd70b3ffd81cbe18f, declaration-only adapters with exact normalization, old #1409 non-cancellable loop as baseline, 31 alternating paired iterations per profile after warm-up, exact index equality on every pair. Ordinary C++ operator-new calls per rebuild 473 -> 470, cumulative requested bytes 125872 -> 125064 in both profiles. Standard medians 2.05746 -> 2.06002 ms (old range 1.97864–2.31005, new 1.97750–2.29678), Full 2.09781 -> 2.06681 ms (old 1.98070–3.66454, new 1.96179–4.26506). Input reads excluded. This allocation count is not allocator metadata, process peak or retained memory; the standalone adapters are not a complete runtime build. CI uses the real production headers and regression paths. Do not compare CI absolute times across machines or rerun the accepted #1409 projection benchmarks without material change.

### Malformed Commerce and timing qualification

Read-only scans of both exact production AE1N databases found zero out-of-domain mapping integers, 20,145 association rows, 20,139 names and 279 vendor prices. Existing real Shopping/price selection regressions pass; synthetic malformed fixtures exercise actual typed preparation/publication, preserved ready/generation and prior mapping, LLP64 conversion differences and canonical representable boundaries. Full live consumer and host timing scenarios are not claimed. Independent exact-header worker/diagnostic smoke verified registration, deferred construction, steady-state quietness, failure/retirement, actual reopen distinction, bounded buffer overflow and nonblocking drain under contention. Local full checkout was unavailable; connector reads and exact CI were used rather than claiming a local full runtime build.

### Original A scenario reconciliation

Healthy Standard/Full native projections are accepted at #1409 and index construction qualified at #1412; normal end-to-end warm/cold-process Windows startup, mature private/account/Library restoration, host and feature readiness, CPU/retained memory are B. Clean Standard/Full installation and complete import timing are C. Missing either public owner is B/C. Pending seed with newer-local data and verified adoption remain C; retained native import checks are evidence, not completed production startup timing. Offline startup (unwanted transport, independent availability) and full cancellation/shutdown are B/C; transport contention is C. Original startup goals (under 100 ms host callback and under 5 s healthy initialization where practical) are not independently qualified. Do not infer host SQL/transport absence or healthy seed download suppression solely from native projection tests. The accepted architecture is unchanged and the scope transfer table above remains controlling.

### A1 checklist

- [x] Correct all eight ownership timings; preserve lazy and dedicated worker semantics.
- [x] Shared category build, publication, live rebuild, cancellation and production-sized qualification.
- [x] Malformed Commerce/LLP64 regression, canonical persisted integer contract, prior state and price consumer behavior.
- [x] Retain accepted #1409 measurements/input provenance; explicitly transfer remaining B/C requirements.
- [x] Reconcile roadmap, development status and technical handoff.
- [x] Exact-commit CI, independent matching DLL verification, notices and checksum.
- [ ] Final lead acceptance (separate decision).


## Package B — early shortcut checkpoint (engineering candidate)

This first independently scoped increment changes only the bootstrap shortcut boundary. Storage maintenance and durable settings owner registration precede a qualified typed settings read. The coordinator publishes the two visibility flags independently of the global phase. The existing host registration helpers apply the snapshot once, including during blocked seed initialization, with idempotent Inventory registration and unchanged keybind intent. No user action may consume domain state based on this snapshot. An unavailable settings read is retried at the original boundary; unknown visibility is not exposed and ordinary settings saves remain fenced until qualified restoration. The original full readiness event contract, domain and refresh gates, seed order and joined-worker shutdown are retained. Both Quick Access preference application and final readiness log elapsed time from the addon-load origin. No timing target has yet been measured in Nexus.

Remaining Package B scope: independently qualify/publish account, Library, Inventory and optional domains; audit the actual render and event call graph (the main render currently touches achievements, owned skins, artwork, Wiki demand, account normalization, completion and refresh together); safe destination navigation and demand priority, failure isolation, partial availability, options, identity fencing, startup/unload and full production fixture benchmarks. This checkpoint is not Package B completion. Keep Package B open on the roadmap and do not transfer these outstanding requirements to C.


### Package B — core and optional catalog readiness increment

Core publication now follows the original account/Library/reference and session restoration, completion and tracker preferences, artwork and independent item-price cache ownership. Achievement definitions and Skinventory catalog/mapping prepare after this publication. The coordinator exposes distinct core, achievement and Skinventory startup outcomes (not started, initializing, ready, partial, unavailable, cancelled); these govern safe admission, not dataset freshness or later refresh results. Core UI, settings and ordinary account pages may operate while optional domains continue; achievement rendering/demand, Clears/Vault (which share the achievement definition owner), and skin catalog operations are fenced, exact linked navigation is retained within its account/credential scope, and the legacy complete integration event and automatic catalog batch retain their existing gate. Unload stops both artwork lanes when core is admitted, drains callbacks and joins preparation before persistence; already admitted core state is not discarded just because optional preparation was cancelled. Library backup operations are held until global preparation settles (including failure) so restoration cannot race optional work. A loading tab is not counted as a qualified demand visit; first entry actions run when its dependencies become usable. No seed or schema changes.

Remaining: remove avoidable Wiki and ArenaNet installation dependencies from the early core boundary, independent Library access earlier than public enrichment, feature-demand priority, full failure and live/production benchmark scenarios. Neither core elapsed-time target nor whole-runtime memory is claimed by this increment. Keep Package B open.

**Verified delivery — partial B checkpoint.** Exact runtime commit `7dfb29b577666ec2abcca523a8bb77bfdfb17d4f`, [Windows #1416](https://github.com/abeachco-git/alter_ego/actions/runs/47864718401), 47/47 native regressions, required ASan/UBSan, SQLite benchmark, resource/version/UCRT/notices checks passed. [ArenaNet #530](https://github.com/abeachco-git/alter_ego/actions/runs/47864718423), [Wiki #140](https://github.com/abeachco-git/alter_ego/actions/runs/47864718240) and [dependency #1366](https://github.com/abeachco-git/alter_ego/actions/runs/47864718499) passed. [Artifact 16081185039](https://github.com/abeachco-git/alter_ego/actions/runs/47864718401/artifacts/16081185039) independently retrieved and verified: ZIP 6,194,659 bytes, SHA-256 `1e6f77f83921a2fd82c8250ae8fc07e1144dc90e94e976fead9b44d3c7515817`; DLL 9,436,672 bytes, SHA-256 `d05d3a6e2ac0f6d373dfe26828af30e94917187646c28a8d6f282ce8e6e7d1f5`; PE32+ x64/UCRT, GetAddonDef, version 1.1.2.1416 and exact commit/run identity verified. License and notices match Git blobs. This confirms the exact #1416 source and offline regressions, not live Nexus timing or full feature admission/failure qualification. No new source acquisition, public seed publication, DLL release or main merge authorized or performed. Wiki decoupling requires gating selected acquisition while preserving local results, separating Wiki image initialization and consumers, fencing Clears/Vault on shared prerequisites, and isolating manual seed controls from the existing installation operation; do not merely move the Wiki step past core publication. Subsequent dashboard changes are independent and are not qualified by #1416.
