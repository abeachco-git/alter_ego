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

## Outstanding

Final contention and source-retirement regression results, allocation and peak-memory measurements beyond the row-payload estimate, remaining equivalent-consumer reconciliation, and exact final binary qualification remain open. Identity invalidation still performs a large copy under the reader lock; further reduction must preserve immediate fencing and unaffected account data. Verify exact Windows/native/sanitizer/companion gates and actual DLL; do not treat this checkpoint as D2 completion or start D3.
