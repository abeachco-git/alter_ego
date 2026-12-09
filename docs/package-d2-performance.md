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

## Outstanding

Full production-helper baselines, allocation and retention measurements, concurrent publication regressions and remaining equivalent-consumer audit/implementation and qualification remain open. Identity invalidation still performs a large copy under the reader lock; further reduction must preserve immediate fencing and unaffected account data. Verify exact Windows/native/sanitizer/companion gates and actual DLL; do not treat this checkpoint as D2 completion or start D3.
