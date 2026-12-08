# Package B1 consolidation candidate

Status: implementation candidate, not accepted. Exact-commit CI and lead qualification pending.

| Finding | Candidate disposition | Qualification |
| --- | --- | --- |
| B-01 / related B-03 | One canonical panel; retired legacy cost/icon/vendor renderer. Description, collection and set retained as non-offer references. | Source review; in-game deferred |
| B-06 | Artwork admission decoupled. Fuzzy metadata search, set vendor parser and automatic legacy currency icon work removed. Selected description gap only, exact skin ID and existing scope claim. Shared currency artwork and compatibility rows retained. | Portable description fixture; CI pending |
| B-07 | Tier/slot generation retained for measured gaps; shared unverified estimate suppressed by qualified fresh canonical coin vendor evidence. Estimates excluded from current comparisons/totals. | Read-only comparison and portable ranking fixture; CI pending |
| B-09 | Exact relationship vendor/location actions; three narrowly qualified eponymous legacy location waypoint fallbacks. No unrelated skin-level waypoint. | Existing public seed evidence and portable ambiguity / association fixture; CI pending |
| B2 | Not started. | No TP consolidation or resource-color changes |

## Existing seed coverage, read-only

Wiki v2 public-download artifact 16065782533 (run 47831460359; SHA-256 cb3a03753478cc55183aa337b5d283c6a5e1ff4e753c5f2332588f659c96f417), ArenaNet Standard/Full public-download artifact 16021735226 (run 47728864593; SHA-256 1f5b67cde8a314ecd803a06d030bb44e06c38e192bdb62d2b6962ba4ebe2a468). Artifact checksums matched GitHub; SQLite integrity passed.

| Profile | Legacy skin prices | Associated default-skin item identities | Direct numeric vendor matches | Equivalent qualified structured current coin offers | Estimate gaps retained |
| --- | ---: | ---: | ---: | ---: | ---: |
| Standard | 279 | 323 | 0 | 0 | 279 |
| Full | 279 | 323 | 0 | 0 | 279 |

Read-only SQL/Python reproduction of deterministic links, exact-name catalogue groups and retained Wiki page corroboration (not compiled native reader execution). 41 preliminary skin name matches (130 vendor rows); 314 candidate exact-name groups from legacy-priced skins pass catalogue-side deterministic-link filter, 3 pass retained page corroboration, none yields a visible page-only vendor offer. Wiki seed contains no legacy skin metadata rows. Existing local legacy rows remain compatible.

Hardcoded derivation and stored mappings remain for uncovered identities and seed compatibility. Estimates lack verified availability and eligibility; current qualified coin vendor evidence supersedes them. Stock precedence, ranking, TP tie policy, bundle arithmetic and local-only Shopping unchanged. No new acquisition or publication.

## Outstanding qualification

- Exact Windows CI, DLL/notice verification and live UI acceptance.
- Live-test exact vendor/location menus, including the independently qualified location waypoint fallback. Other legacy nearest-waypoint guesses stay suppressed.
- Confirm descriptions, selected gap admission, restart, artwork/manual preview, list/hover/Shopping isolation, cancellation and unload.
- Finish equivalent-consumer review and record remaining gaps before independent acceptance.

### Equivalent-consumer review (source-level)

Selected Inventory item and Wallet currency details already use `Acquisition::Panel`; the vendor/location action is shared with their exact forward/reverse relationships. `CompareView.cpp`, `ItemPresentation.cpp` and `TooltipCore.cpp` have no calls to legacy Wiki acquisition, cultural pricing or the selected acquisition runtime. The two cultural runtime reads are the selected detail and Shopping estimate; `CommerceMappingCore`, `CommerceCache`, and `Commerce` retain the seed-compatible stored mapping. Legacy preview links, artwork workers and shared currency paths remain independent. The source location printkey is `Has vendor.Located in`; it proves relationship location pages, not teleportable destinations. No published location page contains `Waypoint`; two exact geography waypoint-name overlaps (Alliance Staging Ground and Thaumanova Reactor) are also location names and do not prove that the vendor source identifies the waypoint. Copy location name / Wiki reference actions are available on the actual offer. No new endpoint or source work was introduced for locations.

Supplemental metadata only admits after the canonical Wiki projection finishes, not during the early local-only snapshot; all live work still obeys public policy and cancellation.

### Narrow retained location waypoint fallback

Both published ArenaNet profiles independently corroborate the exact typed eponymous waypoint names, map IDs and chat links: Trade Commons / Trade Commons Waypoint (map 326, POI 902), Ligacus Aquilo / Ligacus Aquilo Waypoint (map 218, POI 937), Fort Marriner / Fort Marriner Waypoint (map 50, POI 1072). These are the only exact-location curated legacy mappings retained. Runtime reuses `Geography::ResolveLocation` against local public evidence, rejects ambiguity, wrong type/name/map and unknown observations, and attaches a labeled location fallback only to the exact matching location of the visible relationship. No substring, distance, nearest-POI or arbitrary first-vendor matching. Other legacy waypoints are unqualified and remain suppressed. Shopping remains local-only. The selected worker reads the three local candidates once per projection snapshot; Shopping reuses its existing public owner read.
