# Potential defects — production contract audit

Read-only audit of runtime source at `2a46b04a7c15337f17d386c74ffd884c6dd75f91`, 2026-12-17. This is an investigation ledger, not the roadmap or implementation authorization. Preserve accepted behavior; confirm actual production reachability and provider semantics before proposing corrections. No runtime changes or compiled tests performed. Contracts: [AGENTS](../AGENTS.md), [freshness](freshness.md), [storage](storage.md).

## D15.3 disposition (supersedes the audit notes below)

- F2 confirmed. Wallet display selected displaced API rows on expiration. Enabled display keeps the currency winner. Disabled fallback and independent spending cases remain in native_inventory.
- F10 partial replacement confirmed. The roster now updates qualified IDs independently with original receipts. Negative persistence across disable or restart remains an owner decision.
- F11 confirmed. Durable conflicts flowed through the API view even after disable. The effective API publication clears all conflict forms while keeping independent stock checks. Tests cover the four storage scopes and stale API rejection.
- F12 confirmed. Same-ID replacement lost optional fields. The independent Vault owner merges compatible fields and retains period history separately from alarm eligibility. section_refresh covers omission, expiry, closure, empty membership, account, credentials and deadline.
- F1 remains unestablished. F8 final physical reconciliation and F13 manual rollover retry are unchanged. These dispositions describe code and regression cases. In-game verification remains outstanding.

## F1 — Qualified empty storage extent

**Status:** candidate; provider evidence required. **Priority:** high.

- `src/LiveStoragePolicy.h`, QualifyReply rejects rows.empty(); Qualify sets extentKnown=false when expected is zero.
- Production caller: `src/NativeAccounts.cpp:987–994`, QualifyBoundReply and subsequent Capture; empty reply is reported NoFacts when qualification fails. Capture receipt with no fields also returns false.
- Contract: independently established empty extent is authoritative, not missing evidence. Do not infer empty extent from an unqualified zero-row response.
- Verify actual provider zero-position representations and ABI status contract, host capture/receipt persistence, and older positive membership retirement. Do not remove geometry validation or assume every empty reply is complete.

## F2 — Wallet fallback and current receipt expiry

**Status:** production caller traced; policy applicability still to verify. **Priority:** high.

- `src/LiveWalletPolicy.h`, DisplayRow and SelectBalance prefer independently stamped API fallback when liveCurrent is false.
- `src/NativeAccounts.cpp:2834–2854`, CurrentLiveWalletStamp requires current gameplay and unexpired CurrentStamp; IsWalletFresh compares that stamp to row.observedUs; balance selection passes IsWalletFresh into SelectBalance.
- This establishes a production path from receipt expiry to API fallback or unknown balance, even if a retained Live observation exists. Verify wallet-specific D15.2 scope and whether the consumer requires current-action evidence versus retained browsing; do not equate those contracts.
- Trace Wallet UI, Shopping affordability, API demand and disable-Live behavior; test expiry, zoning, account switch, zero balances and both source arrival orders.

## F3 — Optional binding failure isolation

**Status:** candidate; ABI validation and reachability required. **Priority:** investigate.

- `src/LiveStoragePolicy.h`, QualifyBoundReply rejects entire reply on invalid row, unadvertised binding, or failed DecodeBinding. Production caller is NativeAccounts.cpp:987–994.
- Contract: malformed structural/identity evidence may be rejected; independently unusable optional fields must not invalidate qualified position or quantity.
- Trace provider wire validator, DecodeBinding, extension negotiation and actual malformed/unknown cases. Distinguish impossible wire contract from legitimate omitted optional binding. Preserve actual structural safeguards; no blanket relaxation.

## Audit continuation

Next: wallet UI and dispatch callers, provider storage extent and binding contracts, combined/narrow API remainder, session retention, dependent installed stock, full manual sync and disable-Live paths. Record evidence and disposition even when a candidate is disproved.

## Request arbitration — inspected safeguards retained

- GW2API.cpp:829–852, 999–1008: combined-field repair retires the prior reservation and calls CharacterBatch::AdmitScopeRequest on each narrow iteration; newly covered work cancels the unsent ticket and sets neutralMask. This is positive static evidence for the earlier D14.4.1 correction, not a compiled regression result.
- NativeAccounts.cpp:1153–1163: account storage calls CancelCoveredUnsent after opening an activity ticket and before fetchAccount; the cancellation callback and neutral EndScope remain present.
- GW2API.cpp:1029–1043: bags repair checks CharacterBagsApiDue and calls RequestCharacterBags with manual flag. The latter's final dispatch still needs inspection.

## F4 — Potential neutral completion accounting mismatch

**Status:** candidate; reachability and UI/receipt semantics required. **Priority:** medium.

GW2API.cpp:1024–1027 exits when verified is empty, marking partial only for outstanding non-neutral requests or changed credentials. Lines 1078–1087 increment s_chars_fetched only after saving verified scopes, and ordinary completion reports Success when neither partial nor deferred, with updated based on s_chars_fetched>0. A fully neutral automatic job may therefore report zero refreshed and no update despite successful retirement of all demand. Verify consumers of receiptEnd.updated, progress counters and ordinary completion; neutral retirement is not a failed request or new observation. Manual full sync uses separate accounting and is not demonstrated affected. This may be intentional presentation, not a defect.

## Physical storage persistence audit

F1 additional evidence: LiveStorageStore.h:92–107 requires submitted>0 for Receipt::Complete and rejects empty fields in Store; Capture at 234–239 independently rejects empty fields. Complete extent retirement at 214–224 is therefore unreachable for a zero-position observation. AppendBagExtents at 314–324 accepts count zero from durable coverage. If provider semantics establish a legitimate zero extent, qualification, persistence, receipt publication and downstream admission all need coordinated review. Do not infer extent from an unqualified empty reply.

Positive evidence: NativeInventoryCore.h:287–302, 336–337, 360–364 retains parent dependency retirement for installed storage components; LiveStorageStore.h:170–180 and 210–224 retains transactional parent-first pruning and complete extent retirement. No compiled reproduction or all-consumer verification yet.

## F5 — Quantity-only contradiction may mark installed parent as affected

**Status:** candidate; downstream use requires verification. **Priority:** medium.

LiveStorageStore.h:371–395 sets conflict for either occupant identity difference or known quantity difference (including prior comparable quantity evidence), then inserts the coordinate into affectedParents for any item-position conflict. NativeInventoryCore.h:268 and 336–337 explicitly distinguish parent identity replacement from quantity disagreement. Inspect the downstream affectedParents consumers and whether quantity-only changes incorrectly suppress historical installed components after receipt expiry. Do not preserve a component when its parent is actually empty or replaced; do not infer same physical instance solely from matching item ID. Verify applicable stackable/socket-bearing representations and original protective fallback contract before changing anything.

## Retained configuration audit

Positive static evidence: LiveRuntime.cpp:1118–1167, LiveRuntime.h:264–288 and CharacterActivity.h:89–97 retain exact binding, credential and session eligibility without an API watermark veto. LiveConfigurationPersistence.h ApplyCoverage checks actual receipt completeness and outstanding template metadata. BrowsingHistory::Observe preserves independent fields and retires changed dependencies. LiveRuntime.cpp:710–738 retains admitted receipts separately from gameplay. No compiled tests or full caller audit.

## F6 — Retained browsing session eligibility asymmetry

**Status:** candidate; session transition reachability required. **Priority:** medium.

LiveRuntime.cpp:962–1000 clears history/bodies on a sessionLogin mismatch but separately admits body, selection and instances using second-resolution StampEligible. For active characters with no login it returns the retained result before those checks. LiveRuntime.h:264–288 rejects mismatched sessionLogin for retrieval coverage. Publication at LiveRuntime.cpp:710–738 resets retained owner when both session login values are positive and differ. Verify whether active/no-login can occur after a new gameplay identity or unresolved login, and whether an earlier session's retained equipment or marker can then be presented before new capture. Also test same-second transitions; do not add a timer or invalidate a suspended identity as logout. This is a possible browsing/retrieval asymmetry, not a demonstrated stale display.

## Retained bags and final dispatch audit

Positive static evidence: NativeAccounts.cpp:752–773 separates retained bag browsing/capacity admission from usable stock, checks Live enabled, and delegates to shared coverage. RequestCharacterStorage at 2080–2116 rechecks coverage after broker acquisition and again after identity verification; covered unsent activity is cancelled. RequestCharacterSummaries at 2162–2185 rechecks original demand and cancels incidental bag reservations before transport. Manual requests bypass automatic coverage suppression. No compiled tests.

## F7 — Manual storage refresh may reuse an already-running request

**Status:** candidate; manual full-sync contract and broker timing need verification. **Priority:** medium.

NativeAccounts.cpp:2084–2098 records queued before acquiring physicalMutex. A successful committed cache result with matching credential generation and binding is reused if finished>=queued, even for manual requests. Manual bypasses only the 15-second reuse branch. A transport started before manual invocation but completed after it may therefore satisfy manual refresh. Verify whether full manual sync promises a new request-start observation or permits coalescing overlapping in-flight work, and whether the sync epoch independently verifies this. Do not remove normal concurrent coalescing without establishing a contract violation.

## Equipment instance projection audit

Positive static evidence: InventoryPublicationCore.h:284–289, 368–416 groups equipment by receipt-local instance identity and installed components by (group, socket kind, index, item ID). Template references are not physical ownership rows. ProjectEquipmentReferences at 235–241 and 266–277 uses original field observation stamps when available. Preserve these distinctions.

## F8 — Newer complete socket multiset may not retire excess repeated components

**Status:** candidate with concrete helper-level scenario; provider applicability and count consumers need verification. **Priority:** high.

InventoryPublicationCore.h:320–332 contradictedSocket checks a newer exact socket observation, then tests only whether the old component ID occurs anywhere in a newer complete aggregate. Lines 394–416 count old distinct socket keys. Example: older instance group has two infusions of ID X in different sockets; newer complete aggregate contains one X, without independently observed exact socket positions. Both older socket keys pass the membership test, so the old instance count projection can still report two X. A complete aggregate establishes multiplicity but not which socket remains. Verify whether production BrowsingHistory retains this aggregate and older instance rows concurrently, how equipmentInstanceCounts is consumed, and whether another projection corrects the count. Test repeated IDs, empty aggregate, exact position overrides, shared groups across templates and distinct groups. Do not invent positional identity or merge group numbers across receipts; do not equate reference counts with physical ownership.

## Full manual API sync audit

Positive static evidence: SettingsView.cpp:516–560 owns four sequential stages (characters, storage, collections, progress), independent of options visibility, with credential generation cancellation and incomplete stage reporting. RefreshStatusCore.h FullSync advances only after a terminal receipt. GW2API.cpp:261–263 requests all character scopes with manual authority; NativeAccounts.cpp:1415–1420 passes all linked accounts into fullSync storage, bypassing automatic coverage and ordinary local acquisition (1026). Storage skips unpermitted scopes and records blocked credentials, missing keys and failed stash requests as incomplete. Remaining character/progress/collection completion paths need tracing.

## F9 — Full sync guild metadata failure not reflected in stage completion

**Status:** candidate; scope of promised metadata refresh needs verification. **Priority:** low.

NativeAccounts.cpp:1264–1271 fetches guild metadata and calls CaptureGuild with discarded return value; non-cancellation exceptions are swallowed. Stash retrieval at 1272–1277 can succeed independently and leave complete=true. Full sync completion at 1392 can therefore report success despite failed guild metadata retrieval or persistence. Determine whether guild metadata is within the promised full-sync scope or intentionally best-effort public enrichment. Preserve independently qualified stash data regardless; do not turn optional enrichment into a stock failure.

Pet policy preliminary inspection: LivePetPolicy.h QualifiedRoster returns explicit false for qualified negative roster rows, unlike its outdated introductory positive-only comment. PetOwnership.h has separate durable positive/manual ownership and live overlay. Trace actual overlay persistence and disable path before drawing conclusions; do not assume positive-only comment describes current behavior.

## Live disable and Ranger ownership audit

Positive static evidence: LiveRuntime.cpp:125–129,154–159 increments management revision, clears retained configuration and invalidates gameplay when disabling or changing companion management. NativeAccounts.cpp:1580–1589 separates durable pet ownership from current overlay. Remaining API-backed domain consumers still need verification.

## F10 — Qualified negative Ranger ownership is not retained when Live is disabled

**Status:** source-level evidence of loss of negative observations; provider reachability and owner exception scope to verify. **Priority:** high.

NativeAccounts.cpp:2679–2698 obtains qualified roster booleans, persists only PositiveOwnership(pets) via RecordCommittedPets, then replaces the transient livePetRows map. OverlayCurrentPetOwnership at 1584–1589 requires current capability, matching gameplay and current cadence stamp. PetOwnership.h Read/Observe stores positive observed and manual state only. Thus a qualified false is not durably represented and disappears from the overlay when Live is disabled, gameplay changes or the receipt expires. Older durable positive/manual evidence can reappear, or an otherwise unknown pet becomes unknown again. Owner exception preserves Ranger ownership because no equivalent API roster exists; explicit false is evidence. Verify native unlock monotonicity, identity and actual negative roster qualification; distinguish manual intent from observed facts. Preserve positive ownership and portable backup semantics, and do not infer negative from omitted rows. Also inspect partial roster replacement (livePetRows=pets) for loss of independently observed neighbors. No runtime reproduction yet.

## Disabled Live source selection audit

Positive static evidence: NativeAccounts.cpp:2720–2722 clears derived equipment display cache when disabled; 2814–2825 does not admit retained equipment/bags when disabled. InventoryView.cpp:411–419 passes enabled into LiveWallet::DisplayRow and rebuilds on toggle; WalletBalance uses capability-qualified current receipt and independent API fallback. Preserve these paths.

## F11 — Persisted Live conflict markers may still veto API stock after disabling Live

**Status:** source-level ungated consumer identified; publication/toggle reachability requires verification. **Priority:** high.

InventorySource.h:44–56 HasStorageConflict checks persisted material and positional conflicts and scope flags without an enabled-state parameter. StoredScopeReady at 64–69 rejects unscoped Live conflict. NativeAccounts.cpp:845–849 Fresh requires no conflict; RetainedWarning at 2862–2871 also consumes these flags. ReadDisplay at 2720–2722 returns base unchanged when disabled, rather than removing conflict markers. Verify whether management toggle independently rebuilds or clears the base conflict projection; if not, disabling Live can leave API stock suppressed or labelled stale by historical Live evidence. Distinguish independently valid API fallback from genuinely stale API data; preserve original API freshness/permission guards. Test both toggle directions, materials, bank, bags, installed dependencies, Shopping and API refresh following toggle. Do not delete durable evidence merely to switch source policy.

## Wizard's Vault independent evidence audit

Positive static evidence: LiveVaultPolicy.h:193–196 retires older membership on complete observation, including empty; 245–251 consumes optional zero and false; 265–315 projects independent membership without API agreement, matching API only for fallback. Deadline-only evidence does not renew objective receipts (186–192). Original API reset transport guards still require separate inspection.

## F12 — Partial Vault objective observations replace independently qualified fields

**Status:** concrete source-level replacement behavior; provider field omission reachability and receipt policy require verification. **Priority:** high.

LiveVaultPolicy.h:167–200 stores a single RowReceipt per objective. Accept clears rows for complete membership and assigns next.rows_[row.objective_id]={row,receipt} for every returned row, including partial membership. A newer same-period row with known progress but omitted claim or required value replaces the older entire row, losing those independent fields even while their original receipt remains current. ReconcileIndependent at 294–310 then uses API fallback or unknown for omitted values. Example: current qualified claim=false, followed by same-objective progress=0 with claim omitted, may restore older API claim=true or lose known false (depending on target and progress reconciliation). Verify provider optional-field combinations and actual callers. Complete membership is not complete field coverage; retire removed IDs and changed period/identity, retain independently current fields with original timestamps, never renew omitted facts. Test both arrival orders, explicit false/zero, complete/partial membership, changed required target, expiry and reset. No new API agreement or timing safeguards.

## API Vault rollover audit

Positive static evidence: Clears.cpp:822–847 ordinary refresh and 1223–1272 manual all-account path use ClearsReset::AdmitVaultResponse and HoldVault; ClearsReset.h:13,28 retains 60-second grace. Preserve these original API-only protections.

## F13 — Manual all-account Vault rollover cannot accumulate retry qualification

**Status:** concrete source-level asymmetry; verify account-switch and repeated manual sync reachability. **Priority:** medium.

Clears.cpp:1253–1262 initializes failures=0, reads the ordinary retry count only for the selected Vault account, and returns false on HoldVault without recording a rollover failure. ClearsReset.h:175–178 permits unchanged reset-shaped objectives only after elapsed>=900 and failures>=3. For an unselected linked account with a cached previous-period reset-shaped response, repeated manual syncs therefore cannot satisfy that existing retry qualification; selected accounts also depend on ordinary refresh to advance failures. Preserve the original 900-second/three-failure safeguard and stale claimed carryover rejection; investigate account/period-specific retry ownership rather than relaxing admission. No runtime reproduction.

## Shared configuration consumer audit

Positive static evidence: CharacterDetailView.cpp:851–900,1002–1066 uses DisplayConfiguration, visible equipment resolution and ConfigurationComparison projections. CompareView.cpp:597–615 resolves a single frame evidence snapshot for ranking and detailed comparison; CharacterLoadoutRuntime.cpp:33–38,62–64,121–140 uses the same projections and separates active recognition via CurrentConfiguration().ActiveRecognition(). CharacterCoordination.cpp:139–142,198–202 uses ConfigurationCoverage and Required before automatic eligibility. Inventory uses the retained owner through its separate physical projection (see F8/F11). No new defect established in these principal rendering paths. Capture/share actions in CharacterDetailView.cpp:737–747 intentionally request current evidence; verify action-specific requirements and consistency with browsing menu admission before treating the distinction as a defect. Next pass should validate existing candidates against provider contracts rather than add speculative findings.

## Provider contract verification

Read-only inspection of current ABI 1.7 provider. Private implementation details remain outside this public repository.

- F1: current provider does not admit zero total bank/shared positional extent or zero bag count. Host zero-extent rejection is not established as a defect for the current contract. Defer pending native evidence that a zero extent is structurally qualified; explicit empty positions remain valid.
- F10: provider contract permits explicit false roster observations and independently unknown roster entries. Host negative retention and wholesale partial replacement are therefore reachable at the contract level. Durable negative ownership policy still requires reconciliation with the explicit Ranger exception and monotonic unlock semantics.
- F12: provider contract permits independent optional objective fields, including omitted claim state. Whole-row replacement is a genuine contract-level field retention gap when successive same-period observations omit previously qualified fields. Runtime reproduction remains outstanding.
- Vault zero membership: host can represent complete empty membership, but current provider does not establish readiness of zero-count lists. Do not manufacture complete empty evidence from an unqualified list; consult existing research before proposing any change.

No private provider source copied, no runtime changes, no compiled tests. F3 and F8 provider applicability remain open.

## Binding and component verification follow-up

- F3: downgrade to unsubstantiated under current provider contract. Independent unavailable binding fields are encoded as unknown, including independent owner omission; known false remains known. Host rejects malformed wire/capability violations, not ordinary unknown fields. Preserve structural checks unless a legitimate rejected provider record is demonstrated.
- F8: provider supports repeated installed IDs and complete component collections. Host InventoryPublicationCore.h:320–329 tests only membership against newer complete aggregates, whereas 394–416 counts distinct older socket keys. LiveConfigurationPersistence.h:352–369 also handles aggregate-to-exact retirement; inspect multiplicity across both paths and actual instance retention before final disposition. Do not invent positional identity from aggregate evidence. Provider reachability of complete aggregate without independently usable exact coordinates remains to be established.

No private source copied; no runtime changes or compiled tests. Existing Probe research review remains outstanding.

## F11 production publication verification

NativeInventoryStore.cpp:549–581 reconstructs position/material conflicts and scope liveConflict flags unconditionally from durable Live evidence in ReadPrivateProjection. InventorySource.h:44–69 consumes those flags without enabled-state gating. NativeAccounts.cpp:845–849 uses HasStorageConflict for stock freshness; 2720–2722 returns the base publication unchanged when Live is disabled; 2862–2871 uses conflict flags for retained warnings. Thus rebuilding the base alone cannot remove the flags. This establishes a production source-level path for historical Live conflict veto after disable, subject to an existing conflict and otherwise eligible API evidence. Prioritize correction via shared effective conflict admission, preserving durable evidence and original API safeguards. Verify disable/re-enable without API refresh, materials and physical positions, scoped and structural conflicts, stock and warnings. No runtime reproduction.

Existing Probe research review corroborated F1 deferral and unresolved Vault zero-list readiness; no new capture requested. Private research details not copied.

## F2 and F5 disposition refinement

- F2: narrow to retained wallet presentation. LiveWalletPolicy.h DisplayRow restores independently stamped API fallback on receipt expiry, even when older than the retained Live value; without fallback it displays retained Live. SelectBalance's current/independently usable API requirements are consistent with existing affordability policy. Do not relax transaction eligibility or disabled-Live fallback. Owner clarification of retained wallet precedence and regression reproduction outstanding.
- F5: LiveStorageStore.h:371–395 marks affectedParents for any item-position conflict, including quantity-only conflicts; 449–458 propagates these to installed component coordinates. NativeInventoryCore.h RetiresDependency separately tests parent identity/absence in current admission. Historical conflict propagation is therefore broader than current dependency retirement. Reachability requires a qualified quantity-only contradiction on a socket-bearing storage parent; verify actual representation and avoid assuming same ID establishes instance identity. No blanket removal of protective conflict handling.

No compiled tests or runtime changes.

## Remaining lifecycle and completion candidate dispositions

- F4: downgrade. GW2API.cpp:1024–1027 neutral scopes retire without counting committed API observations; 1083–1087 separates full-sync completion (all expected characters, no partial/deferred) from ordinary update receipts. No demonstrated correctness defect; possible presentation ambiguity only.
- F6: open conditional. LiveRuntime.cpp:962–1000 active/no-login bypass is real; establish actual lifecycle reachability with prior-session retained evidence before changing admission. Do not reject independently qualified current observations during initialization.
- F7: downgrade. NativeAccounts.cpp:2084–2098 manual requests bypass ordinary 15-second reuse, but coalesce a successful same-binding/credential request completed after queue entry. No demonstrated violation of full-sync contract; preserve legitimate in-flight coalescing.
- F9: downgrade to metadata completeness clarification. NativeAccounts.cpp:1264–1277 independently attempts guild metadata and stash; metadata failures are best-effort while stash failure marks full sync incomplete. Full sync promises accessible stashes and account data, not exhaustive public enrichment. Do not invalidate qualified stash because metadata failed. Whether private guild metadata capture is a separately required deliverable remains unestablished.

Static review only; no compiled tests or runtime changes.

## F13 verification — manual rollover retry ownership

Clears.cpp:1226–1262 derives prior-period evidence from the target account's saved cache, but initializes failures to zero and only reads the selected account's ordinary retry state. A held manual response returns false without recording retry evidence. Ordinary completion at 836–847 records held attempts through FailVault. ClearsReset.h:175–178 requires elapsed >=900 and failures >=3 for the reset-shaped unchanged-period exception. Therefore repeated full manual syncs for an unselected account cannot independently qualify that exception while the saved prior period remains unchanged. This is a production source-level defect in retry ownership, conditional on that response shape. Preserve all existing API reset safeguards, account/period isolation, cancellation and Live independence; share retry policy rather than reducing thresholds. Compiled two-account regression and runtime reproduction outstanding.
