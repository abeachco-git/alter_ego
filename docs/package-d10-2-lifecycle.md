# Package D10.2 — lifecycle evidence checkpoint

Status: open; diagnostic and inactive-equipment demand corrections. No ABI, distribution or Fast Load change.

## Recovered failure

Host [lifecycle #142](https://github.com/abeachco-git/alter_ego/actions/runs/49053831690/job/150888948084), initial MSVC job: `live.actual_typed_module` failed the before/after handle and thread equality assertion in `tests/windows-lifecycle/live_module.cpp` (then line 400). Other logged module cycles reported 60 -> 60 handles and 4 -> 4 threads; these are distinct processes/tests, not the failed sample. The log does not give either failed count. The exact retry passed as recorded in the qualification ledger. Lifecycle #141 has the same historical failure disposition. A successful retry does not identify its cause.

The fixture takes a process-wide handle count, memory reading and Toolhelp thread snapshot sequentially after two Manager preparation/activation/shutdown exercises; it repeats ten authenticated mapping/stop cycles and samples again. The success report was after the assertion. Process-wide sampling can include unrelated or deferred runtime activity; a genuine leak remains possible. The observed evidence does not distinguish these explanations.

The test now records the first mismatched pair, sequence, synthetic flag, elapsed time and sorted thread IDs before abort; three immediate diagnostic-only samples can show whether the delta persists. These samples never substitute for the first comparison. No waits, tolerance, skipped matrix, retry-to-pass rule or changed resource assertion. Thread IDs are diagnostic, not a new equality requirement. The diagnostics do not identify handle types or prove thread ownership; they are not a root-cause determination.

## Remaining engineering gates

- Exact lifecycle matrix and repeated qualification as warranted; investigate any new diagnostic evidence before acceptance.
- Lifecycle ownership, real caller demand/cadence, bounded queues and render-path audit, measured appearance/persistence overhead and Fast Load host readiness remain open.
- Preserve five-second active build/equipment watchers, on-demand policies, existing compatibility, D10.1 changes and legacy Fast Load.
- Runtime changes require applicable native, sanitizer, performance, Windows GCC, lifecycle, exact paired interoperability and independently verified artifacts. No owner-operated game acceptance, signing, publication or Package E.

## Inactive equipment demand lifecycle

Production trace: `dllmain.cpp` constructs the frame guard before main-window early returns and calls the existing background watcher independently of visible tabs. Character Equipment and Compare renew inactive equipment via `ResolveVisibleEquipmentEvidence` and `ResolveVisibleConfigurationEvidence` respectively. Unlike build demand, equipment had no frame-end retirement and its queued worker used the original demand scope without checking retirement. Closing/reopening within the two-second lease could reuse an obsolete interval; queued work could still request all templates after it retired.

Share the build frame-end policy across independent build/equipment domains and requalify both queued requests at dispatch. If inactive demand has retired, the already claimed active watcher continues with ACTIVE scope, not ALL. Keep final generation checks, retained contradiction ownership, ABI 1.3 appearance adaptation and five-second cadence unchanged. Extend the existing native section-refresh regression with independent retirement, hidden window, immediate close/reopen, context and revision changes, expiry and active-only dispatch. Actual in-game render timing remains deferred; exact CI pending.
