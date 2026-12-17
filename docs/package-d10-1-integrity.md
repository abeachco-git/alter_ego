# D10.1 — application-wide evidence integrity (historical checkpoint)

**Historical engineering checkpoint — Package D owner-closed 2026-12-17.** Original qualification and pending-status statements record the checkpoint only; they do not reopen assignments or override current contracts. See [development status](development-status.md), [AGENTS](../AGENTS.md), [freshness](freshness.md) and [storage](storage.md). Preserve subsequent corrections, independent Live authority and valid empty/zero/false/null observations. Use current regression requirements for new defects.

## Initial implementation checkpoint

**2026-12-13 correction:** F4 and the F12 null-material rejection are superseded. See the ArenaNet contract recovery ledger; the historical qualification below does not establish correctness of these restrictions.

Baseline host 8929938334d5be690edde9bd076e4cab3302bc88. Accepted D1–D9.1 coverage is not reopened. D10.2 concurrent commits are retained. No new acquisition, ABI, polling, production publication, or owner-operated game testing.

### F1 — retrieved equipment socket evidence lost on cache restoration (high)

API equipment parsing records `upgrades_observed` and `infusions_observed`, including empty arrays. The previous save codec serialized only nonempty lists; the typed row had no observation fields and restore defaulted both flags to false. The production EquipmentDifferences, CompareAdmittedComponents and ConfigurationComparisonCore collection-fallback checks therefore lose comparable evidence after restoration, even when positive IDs survive. The correction at [8989e07b](https://github.com/abeachco-git/alter_ego/commit/8989e07b931a876d3360ccb6364d2280e02493ec) adds two nullable flags in revision 13, preserves legacy unknown and ordered IDs, and extends the shared cache regression and SQLite benchmark migration. Windows [49065523337](https://github.com/abeachco-git/alter_ego/actions/runs/49065523337), lifecycle [49065523359](https://github.com/abeachco-git/alter_ego/actions/runs/49065523359) pending at checkpoint.

### F2 — retrieved capture manufactures empty infusion snapshot (medium)

Library Save and Share share CaptureRetrievedBuildSnapshot. It previously set infusion_snapshot=true for all equipment rows, independent of observed collection completeness. An absent infusion list then becomes an explicitly empty saved slot and contributes to slot-vs-total presence/conflict decisions. The candidate uses the shared infusion owner to retain reported IDs and set the completeness marker only for an observed collection. Existing positive ID representation remains unchanged; broader incomplete saved-component eligibility and exact-row consistency still require investigation. The native database regression exercises capture after full and incremental restoration using the production helper and presence predicate.

## Coverage ledger — not acceptance

| Domain | Initial disposition |
|---|---|
| Identity / binding / account changes | Remaining end-to-end audit |
| Build / skills / specializations / traits | Existing build cache codec and explicit-empty migration inspected; fresh contradiction and downstream audit remains |
| Revenant / Ranger / aquatic | Existing codec and fallback boundaries inspected; no expansion; remaining consumer audit |
| Equipment occupancy / selected attributes | Comparison and receipt helpers inspected; broader audit remains |
| Upgrades / infusions | F1 and F2 source corrections; exact CI pending |
| Skins / dyes | Existing cache and appearance reconciliation inspected; broader export audit remains |
| Character bags / shared / bank | Admission, typed storage and API parser inspected; complete projection and contradiction tests remain |
| Materials / Wallet | Known-zero vs unknown admission inspected; full persistence and consumers remain |
| Wizard's Vault | Period-qualified overlay inspected; full lifecycle/presentation audit remains |
| Saved components / Loadouts / export | F2; exact-template row selection, component recognition and other export consumers remain |
| Inventory list / groups / physical / Find / crafting / Have / sale | Remaining audit |

No completed application-wide audit claim. No independently verified changed artifact or exact paired interoperability result at this checkpoint. Preserve prior accepted fallback and deferred acquisition limitations.

## Qualification checkpoint

Initial F1 Windows run 49065523337 passed 52/52 native regressions and reached the SQLite benchmark, which stopped at its outdated revision-12 guard. The lifecycle run 49065523359 and auxiliary workflows passed. F2 commit 19ec6cc0702b95e4558989eb5adce326b587ec6f was followed by benchmark-only correction 1ca71be63d55309d129ec8e7f8770289e9e3865e (recognize revision 13, retaining the strict schema extraction check). Final candidate [Windows run 49065928522](https://github.com/abeachco-git/alter_ego/actions/runs/49065928522) pending; no final qualification claim. Revision 13 is a forward-only cache migration: older host versions refuse the newer cache schema rather than reinterpret it. Broader capture review must examine the separate exact/shared relic resolution and duplicate-row behavior before closure.

### F3 — capture / comparison selected conflicting semantic equipment rows (high)

The capture gear map used the last row while its relic component used the first matching row. A tab-zero shared relic and a different exact-template relic could disagree regardless of row order. Physical supplements and duplicate aliases could also enter capture despite source admission excluding supplements. The shared exact resolver distinguishes duplicates and physical-only observations, preserves exact-template precedence and the established shared-relic fallback. Save/Share use one resolved row list for all capture passes; ambiguous gear capture is rejected without blocking independent build-only capture or changing Fashion admission. Comparison reports ambiguous rows as unverified; recognition, sigil and infusion completeness are fenced. Native regression covers exact/shared order, duplicates, aliases and physical supplements. Provider, ABI and cadence unchanged.

F1/F2 candidate 1ca71be63d55309d129ec8e7f8770289e9e3865e passed Windows run 49065928522; lifecycle 49065842035 passed on runtime-identical 19ec6cc. F3 qualification and binary verification remain pending.

### F4 — superseded: incorrect API material uniqueness requirement

**Superseded by the owner-directed ArenaNet contract recovery:** this premise was incorrect. ArenaNet legitimately returns repeated IDs; the earlier positional row retention and stock aggregation must be preserved. The following records the historical implementation, not an accepted contract.

The former implementation assumed the account material endpoint was item-keyed semantic quantity evidence, unlike positional bank/bag stacks. ParseArray and the durable writer previously accepted multiple rows for one material ID, including zero/positive contradictions. The canonical projection then added positive duplicates as stock and could authorize incorrect Have/sale estimates. Wallet and Armory already reject semantic duplicate IDs. Material parsing and the transactional writer now reject duplicate IDs, including explicit zero. Legacy ambiguous material IDs are excluded from the canonical projection (raw SQLite evidence remains intact), and affected API material coverage is marked unverified without inventing an attempt, receipt or Live contradiction. A later valid API snapshot restores normal coverage. Tests exercise parsing, rollback, actual legacy SQLite reads, stock and recovery; repeated physical stack IDs remain permitted.

F3 Windows run [49067895856](https://github.com/abeachco-git/alter_ego/actions/runs/49067895856) and lifecycle run [49067895830](https://github.com/abeachco-git/alter_ego/actions/runs/49067895830) passed. F4 qualification pending.

### F5 — retained scope readiness bypassed current permissions (high)

Inventory transfer filtering and instant-sale estimates call IsFresh/IsStoredScopeUsable. Their shared StoredScopeReady previously accepted a cached Ready state without checking current account registration or permission for that scope; acquisition stock had a separate permission check. A permission change can therefore leave previously retrieved stock incorrectly eligible before a new retrieval records Missing permissions. The canonical readiness helper now checks the current immutable account registration and established scope permission policy. Retained display, timestamps and retry cadence remain unchanged. Regression exercises the real transfer search and sale accumulator with identical cached rows before and after a permission change.

### F6 — wallet rows with unknown provenance borrowed API freshness (medium)

Wallet SelectBalance and IsWalletFresh treated every non-Live source, including Unknown, as API evidence. A row without provenance could therefore be used for affordability or marked fresh by an unrelated scope clock. Both paths now require explicit API/legacy-API provenance and a positive observation stamp. Valid known zero, current Live and established complete API absence semantics remain unchanged; retained or unprovenanced rows remain displayable but cannot authorize stock. Regression covers each source and missing stamps.

F4 Windows [49068733084](https://github.com/abeachco-git/alter_ego/actions/runs/49068733084) and lifecycle [49068733216](https://github.com/abeachco-git/alter_ego/actions/runs/49068733216) passed. F5/F6 qualification pending.

### F7 — Vault cache validation diverged from authenticated retrieval (high)

The SQL writer accepted omitted objective reward/progress and meta fields as zero, while the authenticated API decoder required those fields. The cache reader coerced arbitrary claim integers to bool and the restore path independently narrowed numeric fields without range or semantic-ID validation. This could promote invalid cached objective/reward evidence into a current-period display, completion and refresh decisions. Store and restore now reuse the authenticated Vault decoder, and the SQL projection validates claim flags and section stamps before publication. An invalid cached period is omitted independently; the raw SQLite rows remain until replaced by a later normal cache transaction. Valid zero values and empty Special sections retain existing semantics. Tests exercise missing rewards, duplicate objective identity, malformed persisted flags, out-of-range reward, independent period retention and recovery. No reset cadence or provider acquisition changes.

F5/F6 lifecycle run 49069437505 passed; Windows run 49069437522 remained in progress at review. F7 qualification pending.

### F8 — shared rune capture manufactured missing placements (high)

Capture saved the first positive armor rune as a global default even if other armor pieces had a different rune, no rune, or unavailable socket evidence. The legacy comparison fallback consumes that default for every missing slot; names and IDs could also originate from different rows. Save/Share now derive the global rune only from six present, identical positive land-armor IDs. Per-slot evidence remains independent; incomplete or mixed captures do not synthesize placements. Conflicting names never override a known ID. The same capture classification now recognizes the already-supported aquatic breather and weapon aliases, preserving their retrieved upgrades without contributing them to the land shared default. Existing manually entered/legacy shared-rune interpretation and unsupported native acquisition remain unchanged. The existing saved schema has no explicit empty-rune marker; absent captured placements are not promoted to verified emptiness.

F5/F6 Windows and lifecycle runs both passed. F7 initial fixture reused an existing local variable name; corrected at dda8fed10509d21a7e69288ae65cfbb574a6c33a before qualification. F7/F8 final qualification pending.

### F9 — cached build identity could be ambiguous despite verified scope (high)

The authenticated Builds owner rejects duplicate tab IDs, multiple active rows and missing active selection, but the durable character projection previously accepted these contradictions under a verified stamp. Restore now removes only the invalid Builds projection and its freshness stamp, preserving other scopes and the raw cache until replacement. The writer rejects contradictory verified tab identity atomically. Historical unstamped records retain their existing partial-display behavior, but semantic capture and comparison selection now reject ambiguous tab IDs rather than choosing a first row; late Share link resolution also uses exact identity. Regression covers real SQLite duplicate IDs, invalid active flags, mismatched active selection, out-of-range IDs, rollback, other-scope preservation, recovery and manual/retrieved/Live selection.

F7/F8 Windows run [49069907995](https://github.com/abeachco-git/alter_ego/actions/runs/49069907995) and lifecycle run [49069907988](https://github.com/abeachco-git/alter_ego/actions/runs/49069907988) passed. F9 qualification pending.

### F10 — numeric cache narrowing could manufacture different IDs (high)

The build codec and socket arrays previously used unchecked JSON conversion to 32-bit values; a stored 4294967303 could become item ID 7. Shared checked integral conversion now rejects wrong types, negative unsigned IDs and unrepresentable values. Build write/restore exercises the typed decoder; malformed build bodies cannot publish verified freshness, and invalid socket collections independently lose their projected values/completeness without deleting the base item or other socket collection. The raw persisted evidence remains intact on read. Regression injects overflow into actual SQLite rows, checks transactional rejection of malformed writes, unaffected evidence and recovery. This correction covers build numeric coordinates, weapon IDs and equipment upgrade/infusion IDs; no acquisition or saved format change.

### F11 — installed infusion total coverage was not carried into presentation (high)

The character totals projection summed known positive IDs but presented the result without marking incomplete socket observations; an empty unqualified list could appear as no totals, and the separate aggregate comparison treated any positive legacy list as complete. The shared configuration collector now produces both known IDs and observation coverage, rejecting ambiguous/physical-only rows and requiring a verified tab plus explicit socket completeness (or independently verified no-socket definition). Metadata and observation completeness remain separate. Known amounts are shown as lower bounds when coverage is incomplete and can still satisfy positive minimum requirements; shortages require complete observations. Explicitly empty positions and verified empty arrays remain valid zero. Manual saved requirements and aggregate targets retain their existing interpretation; no saved format or acquisition changes. Regression covers partial positive arrays, explicit empty, unknown empty, verified no-socket item, partial tab, ambiguity and conversion guard.

F9 Windows and lifecycle passed (49070791700, 49070791705). F10 lifecycle passed (49071079421); Windows qualification pending at checkpoint. F11 pending.

### F12 — unidentified material rows silently accepted as complete (high)

The material endpoint is semantic, not positional. A null row does not identify a balance and cannot prove absence or zero; silently skipping it allowed an incomplete response to acquire complete scope readiness. Reject null material rows at the shared parser boundary, preserving the previous successful observation through the existing refresh failure path. Positional bank/bag/shared null semantics are unchanged. The F4 fixture now exercises both paths. This is a small final follow-up to the semantic material owner; no schema or provider changes.

## Final reconciliation and qualification checkpoint

F1–F11 exact host candidate d117ee0ef16e36d399eafde6a09e89016ffb0af1 passed Windows run 49071355602, lifecycle 49071355506, and private paired interoperability 49071391609 with provider f4fbd99e8b5551b23f2d22e244eb368b16baef7b. Independent ZIP CRC, archive SHA-256, PE32+ x64 DLL header and binary hash verified. Host artifact 16657919394, archive SHA-256 528405438db73b97431cb2a6cc36316104b18dcf1eb1dec8c5f25e0c9cc885e7; DLL 10579968 bytes, SHA-256 b94000ee0a9862ca725d935660b8a85fa1d1ec515e134b1a51a90269b2c32b7b. Provider artifact 16652872887, archive SHA-256 edf8356266d8bd40dc8b68614d1d6c41bfb60e7dc2397e29b8e8be642518f2dd; DLL 287744 bytes, SHA-256 d00db900fd211b9ed8541a5f1e21caa42e419e4912840f1d65f76510deba2b0c, matching build-info. F12 supersedes the host candidate and requires final exact CI and artifact verification again.

Residual boundaries: saved manual/legacy infusion slot requirements do not encode a distinct partial-positive capture provenance; the F2 empty marker and F11 installed totals are corrected, but extending durable saved-component coverage semantics would require separate compatibility work. No claim of exhaustive absence of defects. Legacy cache data whose original omission was already collapsed cannot be reconstructed; valid new retrieval is required. Native aquatic build, Revenant skills, template-specific pets, dye coverage and secondary collections retain prior accepted limitations. D10.2 remains separately owned; no production publishing, game restarts or owner captures performed.

## D10.1.1 — focused independent lead correction (F13, open)

Recovered exact F12 #1759 qualification: Windows 49072220600, lifecycle 49072220608, paired 49072239823 and foundation 49072239829 all passed. Independently retrieved [artifact 16658332946](https://github.com/abeachco-git/alter_ego/actions/runs/49072220600/artifacts/16658332946), archive 6901664 bytes, SHA-256 394144d0fdae1aa4e331756282bd4b80cc8b8a707316f4f4ab1f0bfc486c56d2; six members CRC-clean, DLL 10580480 bytes SHA-256 7c23b63a2933de82dbc0557b94b0b3f78dd2f68ccab9cbedd4fa28718ecd070d, PE32+ x64, GetAddonDef, system/UCRT imports and embedded version 1.1.2.1759, commit 05f72bd14d4e7e7c35bfb64008b36b7ab851afc3 and run verified. Unchanged provider artifact 16652872887 verified independently against build-info and exact pinned hash above.

Lead reproduced identical partial positive infusion ID [9] against one or two requirements receiving Match/Different on retrieved path. F13 introduces one source-neutral coverage owner for upgrades and infusions. Explicit empty and independently verified empty zero-capacity collections remain comparable; positive IDs alone do not qualify completeness. Runic previews retain IDs, but incomplete rune counts, land sigil sets and aquatic upgrade comparisons are unverified regardless of source. Recognition consumes those same rows. Aggregate installed totals use the same coverage helper. Revision-13 persistence fixtures exercise actual restore and recognition, including legacy arrays and partial positives. Capture/reuse/export fencing and combined qualification remain open. No ABI, provider runtime, acquisition or schema changes.

### F13 capture/reuse/export fence

Captured positive IDs without completeness could become exact authored rune/sigil/infusion requirements, and a partial captured infusion list could be converted to an apparently complete total. The existing saved schema intentionally cannot distinguish these from manually entered requirements. Rather than changing durable component meaning or dropping the retained source observations, exact capture now refuses affected categories until the selected equipment's socket evidence is qualified. Full Loadouts and matching-set reuse require all included socket categories; independent equipment component and selected Equipment Set captures validate only their chosen owners. The Aquatic component includes its own sockets. Complete empty arrays and independently verified zero infusion capacity are admitted. The same immutable source gate protects both Share entry points and disables full-equipment/relay export, leaving build-only and Fashion actions available. Unselected partial values are not converted into exact requirements in the temporary snapshot. Saved library/manual exports and old saved requirements remain unchanged. No new persistence schema; historical saved partial positives are not retrospectively inferable. Regression exercises the actual revision-13 character cache, comparison/recognition, category-specific capture and zero-capacity contradiction handling.

### D10.1.1 final engineering qualification — ready for independent lead audit

Exact host 6c1aad5e998af2bee4763b3eb241844da16d5a28 passed [Windows #1762](https://github.com/abeachco-git/alter_ego/actions/runs/49119509132), native regressions, ASan/UBSan, SQLite benchmark, auxiliary workflows, [lifecycle](https://github.com/abeachco-git/alter_ego/actions/runs/49119509118), [exact paired interoperability](https://github.com/abeachco-git/live/actions/runs/49119615265) and [foundation](https://github.com/abeachco-git/live/actions/runs/49119615278). Independently retrieved [archive 16678682346](https://github.com/abeachco-git/alter_ego/actions/runs/49119509132/artifacts/16678682346), 6904558 bytes SHA-256 035d30765eeb795f277fb57f32f3a8cafc78c6ed17e91985a34dba39dc2eaf7f; all six CRCs clean. AlterEgo.dll 10583552 bytes SHA-256 764040295aeec3efe1fdb0d3ec179db7e8af00c54803964840e3c9067fd71490; PE32+ x64, GetAddonDef, system/UCRT imports, embedded version 1.1.2.1762, exact commit/run verified. LICENSE, THIRD_PARTY_NOTICES and rotations match source Git blobs after newline normalization. Exact private workflow commit 249100e7c555b7e02a292da6f41e4dd16c8c2fa4 pins unchanged provider f4fbd99e8b5551b23f2d22e244eb368b16baef7b / artifact 16652872887; independently rechecked CRCs, archive hash, x64/UCRT, GW2Live_GetInterface, binary hash and build-info. Prior F12 #1759 evidence recovered above.

All thirteen integrity findings are implemented and qualified at the exact candidate. Native library persistence fixture uses actual PutEquipmentSet, SQLite repository commit/reopen, exact-set lookup and shared infusion verdict; legacy manual positive requirements remain supported. Partial positives are retained in retrieved source and comparison previews, but exact capture of affected owners is fenced until coverage qualifies. No retroactive inference for historical saved requirements. Explicit empty/verified no-socket data remains admissible. Automatic recognition consumes the same unverified comparison rows. No provider source, ABI, cache schema, Fast Load or location changes by D10.1.1. D10.3 has subsequently advanced both branches; this record is for the exact qualified pair, not a claim of qualification for those newer runtime changes. Leave the newer shared workflow pin intact. Independent lead acceptance, integrated D10.3 qualification and final owner game acceptance remain separately owned; no publication or Package E work.
