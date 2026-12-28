# Regression testing

Native regression suites link the production portable Data Core. Use existing cases for the behavior you change, then satisfy the required exact-commit workflow gates. Do not read unrelated scenario files. Source tests and CMake registration define actual coverage.

## Find tests for your task

| Change | Focused reference | Start with |
| --- | --- | --- |
| Button, search, filter, menu, layout, editor | [UI and Library regression](regression-ui-library.md) | `presentation.selector_context`, `native_editing` |
| SQLite, cache, public seed, portable import | [Storage regression](regression-storage.md) | `persistence.database_core`, `native_library`, `native_portable`, `public_seed_items` |
| Character, inventory, transport, callbacks | [Runtime regression](regression-runtime.md) | `character_request`, `native_inventory`, `background_workers`, `callback_lifetime` |
| Freshness, objectives, batching, companions | [Refresh regression](regression-refresh.md) | `section_refresh`, `clears_rotation`, `skill_edit_core` |
| CI, compiler dependency isolation or GitHub Actions | [CI maintenance](ci.md) | `tools/test_*.py`, workflow and CMake |
| Live Windows/Nexus acceptance | [Live acceptance](live-acceptance.md) | relevant checklist only |

Run the platform-independent suites using the native compiler:

```sh
cmake -S tests -B build-tests -DCMAKE_BUILD_TYPE=Debug
cmake --build build-tests --parallel 2
ctest --test-dir build-tests --output-on-failure
```

Run a single domain with `ctest --test-dir build-tests -L comparison --output-on-failure`.
Run a single case with `ctest --test-dir build-tests -R 'comparison.infusion_totals' --output-on-failure`.

The native domain executables register independently runnable CTest regression cases; use `ctest --test-dir build-tests -N` for the current count.
Each CTest case is a separate process. Keep assertions enabled even in Release.
Add related coverage to existing cases; add a new case only for distinct behavior,
and register it in the existing domain in cmake/RuntimeTests.cmake. No new standalone
test executable per bug. Use invariant checks for presentation rather than fixed
pixel values or exact cosmetic wording. Preserve semantic, data integrity,
original library compatibility and import checks. Obsolete experimental fixtures may be
removed after demonstrating that the behavior is no longer supported; Git history
is the archive. Do not remove tests solely because they fail.

The Windows workflow gates DLL packaging on all offline cases and binary checks.

MetaBattle is excluded from automated regression testing by explicit user request:
neither the offline parser case nor the live website workflow runs. The runtime
importer is retained. Snow Crows and all other offline cases remain enabled.
Skill icon research is manual-only; it builds a baseline DLL for accurate size
comparisons and uploads the report.

The native Wiki seed regression covers rejection of a mismatched portable scope age by both standalone verification and transactional import, including rollback after destination writes. Preserve this coverage when optimizing startup validation or statement reuse.

The existing background-worker regression executes the production startup coordinator with blocked preparation, repeated nonblocking activation attempts, release/acquire publication, cancellation, failures, stop-before-activation and repeated sessions. The independent shortcut-publication path is exercised with disabled saved preferences, blocked ArenaNet work, once-only early activation, continued global readiness fencing, stop-before-shortcut-activation and reset across sessions. The native repository test rejects a reserved owner's pre-registration command without creating a database, then verifies normal worker ownership. Core/optional readiness tests additionally cover Wiki installation publication and cancellation while the preparation worker is blocked, partial core admission, independent unavailable/ready domains, repeated activation, retained core admission through cancellation, cancelled pending domains, reset and stage-boundary visible-demand priority with Wiki prerequisites and a changed request. This does not replace actual Windows/Nexus startup and unload measurements.

The reference initialization regression executes the shared portable Skinventory category fill, staging, coherent publication and live bucket-reusing rebuild, including normalized weapon categories, duplicate/blank names and cancellation. Commerce malformed-SQL fixtures distinguish legacy LLP64 narrowing from the canonical persisted integer domain and exercise the shared publication and candidate-price contract. Repository timing fixtures check lazy worker registration, actual connection construction, validation, first command and reopen after retirement. Production category-only opt-in uses the previously pinned archives and reports five paired samples; vector capacities and bucket counts are allocation proxies, not heap-allocation counts. See [startup efficiency](startup-efficiency.md).

## Vault event reminders

Five-minute sound escalation runs through the existing nonvisual delivery callback before main-window visibility/selected-tab admission. Portable tests cover threshold crossing, late and skipped-frame admission, coalesced snooze expiry, muted/failed playback, dismissal, clock rollback and durable exactly-once escalation. Verify audible Windows playback with Vault closed and the entire main window closed; native tests do not establish physical audio output.

Auto alarm portable fixtures cover exact named schedule selection, repeated scheduling deduplication, persistent suppression across recurrences and reload, manual independence, account and reset separation, disabling, completion/absence, suspended and re-admitted saved notifications, and settings backup/restore. Verify in-game automatic admission while hidden, reset handling, bell-off, dismissal, snooze and preference restoration.

The existing `vault_assistance` native suite covers qualification, duplicate occurrence identity, independent occurrences, lead-time admission, exactly-once delivery, event-relative snooze timing before/after start, cancellation, retention of admitted reminders and missed pending expiration, rollback, missed delivery, newer schedule evidence and shutdown. Its persistent settings codec regression additionally covers independent process clocks, restored visible and pending occurrences, elapsed snooze, expiration, dismissal and malformed data preservation. Pending/visible/snoozed and occurrence-local dismissed records are stored in the bounded `event_reminders_v1` settings extension; only qualified restore permits replacement, mutations trigger settings saves and shutdown saves before clearing session state. The `library_backup` suite checks persisted reminder records and sound preference through shortcut edits and full restore. The production `presentation.selector_context` fixture exercises parent scheduling, helper cancellation and expanded child scheduling while preserving existing clipboard-action assertions. The same native fixture checks direct countdown/bell arm and disarm, direct Whisper Self for exact links in collapsed and expanded locations, and suppression of guidance-only disclosure, preserving independent copy counts and popup behavior; portable tests check explicit desired-state mutation and occurrence-boundary rejection. The portable attention pulse regression checks the 1.6-second duration, unchanged oscillation rate, bounded rotation, 35/20-second urgency cadence, hover deferral, new delivery, visible-only urgency and visibility reset; exact non-waypoint location links, legacy missing-link recovery, persistence and native inline copy/whisper icon actions are covered; the native ImGui fixture checks that the border appends geometry without changing existing vertices, cursor, window bounds or style. Verify the rotating border, non-modal stacked notification, sound, menu actions, bell, hidden-window behavior and real host unload in Nexus; native state tests are not a host input/focus or audio trace.

## Delivery gates

For runtime changes, the exact-commit Windows workflow must pass required native regressions, ASan/UBSan, synthetic SQLite benchmark, UCRT compilation, embedded asset/version and binary/distribution checks. Retrieve the exact artifact, verify its integrity and DLL identity, and deliver the binary and notices per [AGENTS](../AGENTS.md). A CI pass alone does not establish live acceptance. For seed changes, verify the affected independent native seed workflow; no live acquisition for routine verification. An unrelated seed workflow may report an evidence-backed admission skip instead of running full tests; record its exact-commit classification reason, and do not use a skip to clear prior unresolved failures. For importer or schema compatibility changes, exercise existing published archives using the relevant native import qualification (both Standard and Full where affected, and the shared Wiki archive where affected), preserving checksums and source timestamps. No new seed is necessary. Explicit full qualification is available through manual offline dispatch or `[seed-verify]`. Documentation-only changes require no DLL. Preserve failing evidence and diagnose within scope; do not weaken checks.

See [repository workflow](repository-workflow.md) for checkout-independent source access, atomic commits, exact-commit Actions inspection and independent artifact retrieval. See [CI maintenance](ci.md) for implementation and optimization details; see [release checklist](release-checklist.md) for publication gates.

Package D selected acquisition coverage extends `persistence.wiki_reference` (OR/AND graph, cycles, identity fencing, disclosure preservation, bounded expansion, existing vendor and container fixture evidence, exact bounded query construction) and `persistence.native_inventory` (local item/skin/recipe/reward queries, typed ingredient quantities and partial recipe evidence, query timing). Runtime integration must also be checked in the existing Windows/Nexus acceptance path, including selected-scope departure, manual/automatic refresh, cached and offline operation, account changes and unchanged interactions. A source-title fixture is not live Violet Antique Blade qualification.

Selected acquisition diagnostic corrections extend the native relationship parser/store and typed scope registry cases: coherent empty vendor/container pages, malformed empty envelopes, retained fact and coverage ages, neutral session cooldown/manual bypass, cancellation and explicit invalid/transport outcomes. Shared refresh presentation checks optional activity never adds a storage scope or masks a primary error. Live acceptance must check healthy Inventory and Wallet selection, Skins, Shopping local-only admission, missing/failed Wiki owner and actual ArenaNet failures; no live source campaign is authorized.

Acquisition presentation regression fixtures cover visible current/unknown versus historical offers, default and non-unit output, exact/sufficient/insufficient/zero/unknown and partial personal balances, and historical-only and mixed Shopping projections. Live Nexus acceptance remains necessary for narrow/wide wrapped resource bullets, denomination icons, muted availability, resource hover/context actions, optional deeper exploration, Inventory/Wallet and Skins equivalence, and Shopping hover.

The owner-approved Package D Shopping extension adds stock-consistency and exact reverse-association fixtures in `persistence.native_inventory`, and local qualified vendor queries, typed mixed costs, alternative filtering, shortages versus unknown, stock precedence and gold-only comparison in `persistence.wiki_reference`. Test live Shopping/Browser presentation, clipped mixed-cost hover, filters/navigation, account changes, resource freshness, and preservation of prior gold calculations through the existing Nexus acceptance path. The same native case exercises the selected-demand admission gate with instrumented queue/transport callbacks under missing and uniformly stale data, verifies one grouped skin row and compares synthetic 10,000-skin baseline/projection opening, filtering, cached totals and vector-storage estimates. This is portable projection evidence, not an in-game CPU or RSS measurement. Synthetic typed mappings are not authorization for new live source mappings. D2 extends the same native Shopping case for equal coin totals (TP wins in either order), strict savings, full bundle charges, stale/unavailable/restricted offers, non-coin and unresolved alternatives, absent TP, and unchanged owned-stock precedence. Actual Standard/Full seed benchmarks remain separate host evidence, not in-game acceptance.

Lead audit corrections exercise combined same-typed AND resources and output quantities, actual parsed vendor rows with explicit independently qualified token-proof fixtures through canonical merge and seed import, prepared reverse-key equivalence, one-level immediate resource evaluation, and the actual shared SelectedDemand orchestration (pending/manual/active transition into Shopping, repeated local interactions, closing and reopening). The portable lifecycle test is not a live transport trace; retain live Nexus acceptance and actual source qualification. Real cache measurements must identify the input profile/layout and distinguish native query/projection costs from in-game CPU/RAM.

D1 pragmatic fixtures cover the common literal wallet class and plural alias parser, exclusion of other storage classes, explicit grant-item corroboration versus genuinely ambiguous same-name inventory resources, mixed converted costs, unsupported restriction descriptors, independently aged partial fields, portable import and alias contradiction. Native seed replay and actual startup import exercise automatic class qualification without a per-offer reviewed record. Existing Shopping lifecycle regression continues to require zero requests and queued Wiki jobs. The fixture clocks and added restriction wire descriptors are synthetic; actual source qualification and historical evidence measurement are documented separately.


### Integrated production-sized public seed qualification

[Wiki #79](https://github.com/abeachco-git/alter_ego/actions/runs/47726027704) exercises the original #433 Standard and Full archives plus the exact qualified Wiki candidate. It measures independent startup merges, repeat and newer-local preservation, corrupted/cancelled staging, healthy-owner download suppression, Shopping projection and cached grouping. The seccomp-filtered syscall trace observes network operations only and includes a positive socket canary; both profiles produced zero network syscalls. The larger production input is not directly comparable to D2's smaller development fixture. This is native host evidence, not Windows/Nexus timing or D3 acceptance. See [development status](development-status.md) for measured results and production retrieval evidence.

Recurring Wiki lifecycle regressions cover unchanged/unavailable across multiple 30-day intervals, preserved publication clocks, uploaded empty restart ZIPs and loss after a new confirmed range. HTTP-enabled native tests exercise authentication response admission (transient timeout/503 and Retry-After, explicit denial and malformed response); the production cycle Python suite additionally runs actual native credential rejection, deferred same-cursor retry and a full 4,096-record journal, with no source requests. Capacity blockage is not a per-session retry. Keep ordinary push verification offline; only scheduled main runs can acquire after the due gate.

The startup coordinator regression also verifies independently published shell and Library readiness while ArenaNet preparation is blocked and core is not admitted. Live early-list interaction and full memory/latency remain host acceptance scenarios.

Startup private admission regression: the actual private reader runs without AE1N storage, the compact projection excludes blocked accounts, mismatched scope timestamps, installed rows and unverified character bindings, and the subsequent enrichment uses the retained raw projection. Numeric search and account filtering are local. No live acquisition or host timing is inferred from these fixtures.

The Library backup regression also checks the actual settings-store shortcut-only patch retains unrelated typed and unknown fields.

### Startup Package B1 (lead accepted at #1436)

The background worker regression exercises the shared host admission helper with preparation completing during finalization, reentrant admission, exception and cancellation. Mixed owner availability checks keep the ArenaNet, Skinventory and Wiki batch admission independent of unrelated optional failure. The library backup regression exercises real typed preference storage with failed reads, partial application, retry, absent documents and preservation of prior committed values. Lead confirmed the exact B1 49/49 native suites and all required workflows. Live acceptance and original Package B qualification gaps remain in [startup efficiency](startup-efficiency.md).

### Startup Package B2 (engineering qualified at #1439)

The `persistence.wiki_reference` fixture invokes the production fallback restoration and coordinator publication, using actual temporary SQLite owners. It checks absent/reserved paths, registration rejection, valid connection, incompatible identity and corrupt bytes, fallback raid/fractal/Vault/event content, independent ArenaNet and private domain admission, simulated artwork failure, cancellation and qualified recovery. The `persistence.seed_transport` fixture invokes the typed restore helpers and actual automatic-policy admission with counted decisions, exercises real Settings owner rejection/read/restoration and the real Wiki staged installer with injected download, and confirms pending/local and healthy-existing seed paths do not download without cause. No network calls are made. Both fixtures passed in [Windows #1439](https://github.com/abeachco-git/alter_ego/actions/runs/47904760003) at the exact B2 runtime commit, with 49/49 native suites and required sanitizer gates. Retain existing gates and reset-sensitive regression assertions. See [B2 evidence](startup-efficiency.md#package-b2--failure-isolation-corrections-qualified-1439).

### Public retrieval attempt accounting (A1)
The native database and skin-search suites exercise the shared item and achievement definition owners with injected HTTP dispositions and committed/partial rows, original joined request stamps, retained retry deadlines after neutral work, successful retry, independent discovery/upgrade attempt evidence, retained group coverage, aggregate price outcomes, and Wiki special-event persistence across corrected clocks. Ordinary push verification uses the established offline workflows; no new live acquisition or seed publication is part of this package.

**Runtime performance D2.** `persistence.native_inventory` exercises selected grouping/binding and live warning inputs, physical/guild/wallet parity, unchanged preparation counts and key invalidation, weak roster/source retirement, exact identity filtering and source/epoch rejection, and paired reader contention. `persistence.d2_memory` isolates test-only allocation operators in a fresh native executable (not the DLL or sanitizer) and measures actual preparation helpers, lifecycle, transient requested-byte peaks and large Library fixtures. Preserve existing regression and sanitizer gates; timing observations are not speed pass/fail thresholds. [Exact #1498 evidence](package-d2-performance.md#final-qualification--dll-1498-2026-12-09) and [live scenarios](live-acceptance.md#runtime-performance-d2--outstanding-host-qualification) distinguish native qualification from actual host performance.

### D13.4.1 shared host extension coverage

The portable Live release policy case exercises highest-mutual negotiation, malformed capability/pointer rejection without downgrade, selected extended versus legacy operation paths, partial child evidence, explicit zero and false, complete empty versus partial empty collections, socket applicability, shared binding, keyed pet roster uniqueness, independent Vault group summaries and deadline expiry, stale context/token and base/extension claim retirement. At that historical D13.4.1 checkpoint, experimental qualification used Linux GCC, the existing Linux cross-build fixture and portable/sanitizer gates; native Windows/MSVC and Windows execution jobs were deferred. Current Windows toolchain and lifecycle gates are specified in [CI](ci.md#native-windows-threading-main-and-experimental), with exact qualified runs in [development status](development-status.md). Actual game acceptance is separate.

Host diagnostics regression covers fixed-size history wrap, ordinary-success suppression/recovery, current-process log-tail parsing and rejection of arbitrary appended text. Owner verifies live log output/rotation and same-request correlation against the host report; no real provider error is manufactured by the fixture.
