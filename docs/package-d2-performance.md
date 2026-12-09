# D2 — Large-account presentation and publication efficiency

## Owner authorization and scope

Owner approved the consolidated D2 implementation on 2026-12-09. Base: `955b5c8c069ed5e38f780440abe9116f53206766`. Preserve the existing storage, refresh, identity and user-interaction contracts; no new public acquisitions, schema or release changes.

## Implementation checkpoint (qualification pending)

- Inventory filtered aggregate, group tree and physical layout now share one explicitly page-owned immutable source. Page departure, hidden-window transition, unavailable account and joined unload retire the presentation. Source/mode replacement destroys all dependent projections before the backing owner.
- Selected-item location grouping, stack/binding summaries and ordering are prepared for the selected item, account and ordering revision. Retained-data warnings and interactions remain live. Physical matching and wallet sort depend on the existing aggregate revision and selected destination. Reuse C1 grouping and canonical sort helpers.
- Group-tree ordering is qualified by character, account/publication, custom order and login revisions, effective mode/direction and account ordering. Profession lookup uses a qualified per-page index.
- Compare section projection is reused until its comparison result changes. The separate retained JSON document is removed.
- Publication failure prepares retained replacement outside viewMutex; normal publication and invalidation retire outgoing large views outside the reader mutex. Identity invalidation retains the immediate reader fence; already qualified indices and scope maps are reused when their backing vectors are unchanged, avoiding needless sorting and rebuilding for roster-only changes. Actual row removal still uses the canonical reindexing path.
- Compare reads only the selected Loadout's component source labels from the existing typed authoritative graph, with exact revision qualification; Component editor match preparation reuses the existing parsed UI graph instead of retaining a second full document.
- Character ordering uses lightweight linked IDs rather than copying roster and binding maps; bounded subset reuse is qualified by account/credential, character, custom sort and login revisions. Roster display order now holds only weak source identity. Search matches use the exact roster publication and search-relevant specialization metadata revision, without retaining the roster.
- Selected location ordering is shared with Compare's availability renderer via a bounded weak-source index memo. Item totals, guild counts and currency details reuse the current selection projection.
- Native inventory regression covers prepared grouping and actual physical stack quantities, destination and wallet parity, search invalidation and weak roster lifetime.

## Qualification correction after #1495

[Windows #1495](https://github.com/abeachco-git/alter_ego/actions/runs/48318143657) stopped at native compilation: the new Wallet fixture omitted icon fields under the warnings-as-errors contract. Correct all fixture initializers and restore the selected item location iterator needed by the unchanged live sellable-quantity calculation. No gates are waived.

Selected-item and physical destination projections now use the existing SampleCache key/rebuild helper. Native tests assert that 120 identical lookups cause zero repeated builds, exercise item/account/order/guild eligibility and destination/aggregate/sort/reset invalidation, and report isolated repeated-versus-reused production-helper timings for synthetic 25/250/1,000-location cases. These are preparation measurements, not full pre/post DLL measurements. The identity-invalidation copy remains exceptional and fenced; no temporary exposure of an unqualified identity or broad unavailable-account substitute is introduced.

## #1496 intermediate qualification

Exact commit `48ed4cd5b6c6e0bebfcd365eb7e397427091e538` passed all four workflows, including 49/49 native regression cases, sanitizer and Windows distribution checks. [Windows #1496](https://github.com/abeachco-git/alter_ego/actions/runs/48319895343), artifact 16294647021, archive SHA-256 `083d2589d20104bb800124f4923627d312155a39bef1ea11ba776bcc648bf5f1`, extracted x64 PE DLL SHA-256 `2d78349c2072d64a9182af01f720fb65ceef7d9ca0abf2c4eb7c25d18483362f`; independently verified archive CRCs, matching checksum, DLL commit string and notices presence.

Native Linux CI selected-item helper measurements (synthetic repeated execution of the same production preparation, not a full old DLL baseline):

| Locations | Repeated median | Cold cache | Reuse median |
| --- | ---: | ---: | ---: |
| 25 | 96.551 us | 98.675 us | 0.170 us |
| 250 | 754.627 us | 635.763 us | 0.180 us |
| 1,000 | 3,586.795 us | 2,530.711 us | 0.130 us |

Zero redundant builds across 120 unchanged lookups. No in-game FPS or whole-process RSS extrapolation.

## Subsequent lifecycle and publication qualification

- Move the existing Inventory page owner into the portable presentation core; use exact publication, account scope and presentation mode qualification. Account/guild selection preparation is reused until one of these changes. Retire selected detail on loss of selection/type change and physical detail on loss of destination. Test actual source lifetime and account/mode reset, including valid borrowed rows while the owner is alive.
- Move the canonical identity-filter and publication preparation/commit helpers into the portable Inventory publication core. A repeated invalidation with no matching published binding or roster avoids copying; roster-only invalidation retains existing qualified rows and indices. Preserve the generation notification, live-scope cleanup and immediate lock fence. Failed publication reuses the exact source/credential qualification at commit. No new storage owner or authoritative model.
- Global account and character headers use the existing account presentation API without copying admission proofs or character lists. The default API still returns roster names for callers requiring them.
- Native synthetic regression exercises removal of one account's binding while preserving another with the same character name, roster-only/repeated invalidation, old-source retirement and rejection of a prepared replacement after a newer source/epoch. Paired 1,500/15,000/60,000-row contention measurements use the same production copy and commit helpers, comparing copy-under-lock with copy-outside-lock; report median/p95 hold and wait, copy median and two-generation row payload lower bound. No claim of total allocation or actual process peak RAM.

## #1497 intermediate qualification and owner fence decision

Exact commit `fd90cc87810549c66a33e8b2a1ca337303c4f340` passed all four workflows, 49/49 native cases, sanitizer, SQLite, embedded identity and Windows distribution verification. [Windows #1497](https://github.com/abeachco-git/alter_ego/actions/runs/48327445529), artifact 16296423648. Independently downloaded and verified ZIP CRCs, archive SHA-256 `481d517fb99138599dd7237573f97681e8d951d756b4f156d895184d045b5810`, PE32+ x64 UCRT DLL 9,733,120 bytes, SHA-256 `28bb327b069ed21e4b8d274e2fe609c045f5cf25338c161bdf4d5d425e64741d`, GetAddonDef export, embedded 1.1.2.1497, commit and run 48327445529, LICENSE and THIRD_PARTY_NOTICES present.

Native Debug, Debian GCC 14.2, hosted Linux four CPU slots, 14,813 MiB available. Paired 12-iteration synthetic contention fixture using the same production retained-failure copy and commit functions. The old critical-section placement is modeled by holding the same reader mutex during preparation; this is not a full old DLL timing.

| Rows | Characters | Old hold median | New hold median | Old wait p95 | New wait p95 | New copy median |
| ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 1,500 | 10 | 317.098 us | 0.120 us | 600.927 us | 0.431 us | 314.465 us |
| 15,000 | 100 | 3,438.648 us | 0.631 us | 6,821.391 us | 0.431 us | 2,999.766 us |
| 60,000 | 300 | 11,385.066 us | 1.562 us | 27,906.949 us | 19.199 us | 12,624.157 us |

The copy is not eliminated; its duration is separated from reader contention. Two-generation row-vector payload alone is 1,488,000 / 14,880,000 / 59,520,000 bytes respectively; dynamic strings, maps and other allocations are excluded from that estimate. Native source replacement, page departure and epoch/source fences passed. No claim about exceptional identity-invalidation lock hold or live host frame timings.

Owner explicitly agreed to retain immediate identity fencing. The exceptional qualified copy and canonical filter under the reader fence are accepted, not an outstanding architecture redesign. Preserve no-op and roster-only fast paths and unaffected account data. Ordinary publication prepares before exchange, retains the outgoing source until outside the reader lock and limits intermediate publication cadence to the existing five-second refresh batching policy. Credential/identity changes and final publication remain immediate. Do not alter transport/admission cadence for D2.

## Equivalent consumers and further corrections

- Inventory selected location warnings: group exact account, scope, character and observation timestamp inputs into representative indices and multiplicities. Evaluate the existing live policy once per distinct input for each visible heading; retain counts, mixed evidence and per-location warnings. No cached warning verdict. Skip freshness callbacks in SearchInventory when neither freshness nor transfer uses them; preserve all actual eligibility checks.
- Components: the exact-duplicate panel had another function-static full reference graph. Reuse the same qualified session graph as editor matching. Keep consolidation's live metadata admission and commit revalidation. Prepare selected Used-by index rows (direct/inherited, equipment sets, document order) under session projection generation and selected component identity; avoid repeated linear membership search through the whole Loadout library. Do not cache mutable graph references or bypass existing actions.
- The isolated native memory fixture counts requested C++ allocation calls, cumulative bytes, live bytes and phase peak with replacement allocation operators confined to a separate single-threaded native executable. It runs actual Inventory preparation/cache/source replacement paths on 1,500/15,000/60,000 rows, 10/100/300 characters, 1/1/3 accounts, selected 25/250/1,000 locations and wallet balances; also 5,000 Loadouts and 500 sets/components. Measures page open, reopen, account transition, departure, two-generation replacement and stable lookups. No C malloc, allocator overhead, host or Windows process RSS measurement. Existing native and sanitizer suites remain independent and unchanged.
- Remaining broad review: Characters use qualified roster matches, weak order identity and bounded key reuse; Inventory and Wallet share the page owner; Loadout list and Equipment Sets already use revision-scoped ComponentBrowse preparation, now Used-by does too; Fashion BrowseProjection is index-only with weak publication identity (full graph read for explicit delete confirmation is demand-only); Compare reuses result/section projections, narrow component source names and location ordering; Skinventory Browser and Shopping already use catalog/ownership/reference/filter revisions, expiry-qualified purchase projections and clipping; Achievements reuse search/tree/membership/popout projections; Statistics retains D1's visit-scoped projection and live status; Clears and Vault are short fixed-period lists. Preserve existing clipping, drag/context hit targets, dynamic eligibility and bounded reusable value caches rather than universal caching. The shared location-order memo retains no source; its nominal 16,384-index budget permits one oversize selected item to avoid sorting that item each frame, still only index values. Existing session graph and JSON are a current, revision-qualified reusable Library presentation pair; the eliminated duplicate graphs provided no distinct ownership benefit. Artwork/fonts remain D3.

## Outstanding

Collect isolated allocation/retention/peak results and exact-commit final regression/CI/binary qualification, review the entire D2 diff and reconcile the original scope. Actual Windows/Nexus rendering, RSS, interactive drag/focus, and extended-session acceptance are live tests, not claims from these native benchmarks. The exceptional identity-invalidation fence is explicitly accepted. Verify exact Windows/native/sanitizer/companion gates and actual DLL; do not treat this checkpoint as D2 completion or start D3.
