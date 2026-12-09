# D1 — Idle runtime and hidden-window efficiency

## Scope and disposition

Owner-approved D1-01 through D1-07. Lead baseline: 609c199fd12e71278da74e290c132431877d324d. Source implementation reconciled with concurrent C3.1 checkpoint d0eea382ab43976a70fe6c3d64f4ae37bc7f3549; retain its dead-code removals and disabled-tab helper. No main promotion, public retrieval, seed rebuild, schema migration or new worker. Exact-commit qualification and DLL delivery remain open. Live Nexus testing remains a separate gate.

| Finding | Implementation and evidence |
|---|---|
| D1-01 | Lazy VisualFrameScope for actual main or independent surface demand. Preserve nonvisual command/retirement/poll processing, same-frame notification appearance and font/theme restoration. Memoize Windows font key and identifier, never callback-owned font pointer. Portable key benchmark and ImGui regression. |
| D1-02 | Queue pending-state hint prevents empty inbox construction/locking; drain still atomically consumes under mutex; preserve bounded ordering, producer publication and cleanup. 200,000-entry concurrent stress per helper. |
| D1-03 | EffectiveSelection under existing account view mutex, with readiness and credential/publication revisions; conservative before/after credential fence. Statistics VisitKeyMemo uses weak immutable source identity, exact visit and authorization, and no strong retention of old publication. |
| D1-04 | Statistics and completion measurement cleanup only on actual departure; explicitly retire on shutdown. Rename-notice empty drain skips mutex; producer and consumer synchronize pending flag under existing lock. |
| D1-05 | Three ready artwork queues retain FIFO/bounded render-thread publication and owner lifetime, skip locks when empty. Portable concurrency and populated/empty benchmarks. |
| D1-06 | Reconcile reminders on Wiki publication or changed reminder set, not each frame; keep tick delivery on UTC/monotonic changes or mutations, including snooze, expiry, immediate notifications and clock rollback. Session restart fenced. |
| D1-07 | Attribute dirty achievement saves, account switches/restores, legacy completion presence checks, Clears/Vault restore, private cache lock wait/hold, caller roundtrip and repository execution through existing opt-in timing. Ordinary repository commands do not acquire extra tracing. Preserve durability, generation and ordering. No asynchronous redesign in D1. |

## Portable measurements

GCC 14.2 Linux, optimized C++17 fixtures, 9 samples, 10,000 warmup iterations; account/font 500,000 iterations and Statistics/reminder 200,000 iterations per sample. Earlier queue fixture uses separate paired component benchmark. Numbers are median nanoseconds per tested operation, not real game CPU/frame time. Exact candidate helper blobs and extracted helper fragments were checked against repository source; the fixtures use mock publications/adapters, synthetic workloads and a simplified in-memory SQLite table. Allocation counts are per measured operation on calling thread.

| Operation | Baseline ns | Candidate ns | Allocations before → after |
|---|---:|---:|---|
| Empty chat/Pie pair | 85.05 | 2.16 | 4 → 0 |
| Populated chat/Pie pair | 136.23 | 122.91 | — |
| Empty artwork publication | 22.72 | 1.84 | lock acquisitions 1 → 0 |
| Populated artwork publication | 48.47 | 24.19 | — |
| Effective account, 1 | 27.83 | 30.41 | 1 → 1 |
| Effective account, 2 | 35.75 | 31.36 | 1 → 1 |
| Effective account, 8 | 68.79 | 31.70 | 1 → 1 |
| Effective account, 32 | 215.90 | 31.39 | 1 → 1 |
| Statistics key, 1 | 38.23 | 15.35 | 2 → 0 |
| Statistics key, 2 | 75.39 | 16.03 | 4 → 0 |
| Statistics key, 8 | 286.41 | 15.92 | 12 → 0 |
| Statistics key, 32 | 1448.61 | 15.64 | 38 → 0 |
| Font key generation | 269.69 | 8.26 | 5 → 0 |
| Stable reminder, 1 pending | 18.23 | 4.59 | — |
| Stable reminders, 16 pending | 356.62 | 8.72 | — |

Single-account lookup increased ~2.6 ns in this fixture; retain conservative credential checks. Returned GUID string remains owned and can allocate. Statistics source publication changes still require recomputing the key. Reminder fixture simulates stable publication and 120 frames/s with whole-second clock; 200,000 stable frames reconcile 200,000/3,200,000 baseline records for 1/16 pending reminders versus zero after initial reconciliation. Excludes actual Wiki publication locking and UI cost. Page cleanup source behavior removes repeated reset calls after departure; no whole-frame timing claimed.

### Persistence attribution fixture

Nine samples after two warmups; microseconds below; simplified SQLite in-memory fixture (not actual private cache and not a Windows render trace).

| Work | Rows | Total median | Capture hold | Caller roundtrip | Worker execution |
|---|---:|---:|---:|---:|---:|
| Save | 1,000 | 520 | 20 | 467 | 427 |
| Load | 1,000 | 244 | — | 217 | 167 |
| Save | 10,000 | 5595 | 270 | 5128 | 4963 |
| Load | 10,000 | 2366 | — | 2144 | 1996 |

Uncontended wait medians rounded to zero microseconds; real contention, actual SQLite disk I/O, account-change frequency and in-game frame stalls need live measurements. No savings asserted for persistence itself. Record trace only on admitted operations; distinguish capture hold, caller gate wait/hold, worker execution and caller roundtrip (which includes scheduling and wakeup, not an exact isolated queue-delay metric). No per-frame disk telemetry. Consider substantial async work only in D3 using evidence.

## Qualification and handoff

Portable helper tests: ordered concurrent delivery, stable/invalidated account and authorization keys, font selection invalidation, reminder deadline/snooze/clock/revision/session handling, timing isolation/exception path and SQLite roundtrip passed in focused harnesses. Added or extended native regressions in artwork_pipeline, callback_lifetime, character_request, database_core, font_resolve_test, navigation_history and vault_assistance. They still require exact-commit CI; isolated fixture results do not replace production regression execution.

Required: exact Windows compilation, native suite, sanitizer, SQLite/identity/distribution checks and applicable companion verification; independently verify matching DLL and notices. No DLL accepted before those gates. Live Nexus scenarios: hidden and collapsed main window; independent dialogs, Options, chat/Pie notifications and reminders; same-frame visibility change; font/style restoration; scope/account switching, blocked/unlinked credentials and manual refresh; artwork/currency/preview publication while hidden; reminder expiry and snooze, clock changes; startup/unload/reload and active-loadout shortcut. Capture actual dirty-save and restore stall samples with D1 tracing. Report any remaining functional or performance issue to lead; do not start D2 or D3 here.
