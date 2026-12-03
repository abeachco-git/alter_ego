# Roadmap — outstanding work

Storage Rev 1 is owner-finalized as of 2026-12-03. All six current databases remain at their independent revision 1. Future schema changes require explicit per-owner forward revisions and qualified migration/recovery. The full experimental codebase has been integrated into main. Active development remains on `experiment/composable-loadouts`; main receives owner-approved tested checkpoints. Fresh paired seed generation and authenticated hybrid bootstrap are approved. DLL publication is a separate maintainer decision, not automatic CI delivery. Weekly publication remains independent of DLL releases. Manual seed import and ordinary ArenaNet acquisition remain available. Preserve the existing six-owner architecture, durability, compatibility and retrieval policies. [Architecture](architecture.md) owns technical contracts, [development status](development-status.md) owns current verification, [live acceptance](live-acceptance.md) owns pending host checks, and [release checklist](release-checklist.md) owns release gates.

## Remaining work

Priorities below are recommendations for owner review, not expanded implementation approval. Existing approved scope remains approved; proposed features require discussion. Verify current source before implementing, remove resolved items, and follow [AGENTS.md](../AGENTS.md) for exact-commit verification and DLL delivery. No new broad audits.

**Approved remaining implementation — presentation and compatibility**

- [ ] **Visible-page lifecycle and Statistics:** owner approved renewal of derived views and appropriate existing freshness demand when reopening the window on a retained page. Implementation includes shared page/collection entry, Statistics visit-scoped projection and qualified explicit-refresh completion; verify the exact-commit DLL and deliver for live acceptance. Preserve shared caches, controls and refresh policy.

Verified checkpoints are in [development status](development-status.md); [live acceptance](live-acceptance.md) is separate and does not authorize implementation.

- [ ] **Shared filter popup standardization:** owner approved canonical Reset filters/Close footer, existing categorical controls and Achievements Properties multi-select using the original AND mask and chips. Implementation and automated verification passed in Windows #1236; confirm delivery/live acceptance before closing; preserve local immediate-apply semantics, existing persistence and search/navigation state. No data or seed changes.

- [ ] **Editor forms and layout:** convert Import from Link/URL, New Fashion wardrobe-link entry and Save as/Create Separate Equipment Set to protected modeless forms. Preserve stable draft targets, shared close/dirty guards, submitted URL/name/palette-retry inputs, cancellation, late-result fencing and input on failed writes. Keep destructive/discard/review confirmations modal and selectors transient. Address concrete clipped warnings, variable owner/match lists, compact Pets sections and useful content-driven initial sizes in the same work; keep display-bounded defaults and resizing. Only the main Alter Ego window may collapse. Preserve current Revenant presentation and typed draft ownership.

**Approved — Storage Rev 1 and hybrid distribution**

- [ ] **DLL promotion (design pending):** establish manual promotion of a tested, exact-commit main CI artifact to a versioned GitHub prerelease/release without rebuilding; include matching notices, checksum and release notes. Do not publish without owner approval. Keep the seed release independent.

- [ ] **Independent database revisions:** the frozen six-owner revision 1 baseline is documented; implement future per-owner migration infrastructure where necessary; do not change current schema or reset existing data.
- [ ] **Fresh paired seed and hybrid bootstrap:** generate Full and Standard from one authorized live scan, review coverage, sizes and rights; use Full by default pending measurements. Implement authenticated, bounded, cancellable first-install/public-cache-reset bootstrap and explicit manual download/merge and local ZIP or SQLite import using the existing native importer; preserve original timestamps, newer local data, ordinary refresh and keyless admission, and API fallback. Do not enable remote bootstrap until trust root, distribution consistency and acceptance are verified. No automatic weekly client replacement or permanent duplicate seed. Manual in-session import requires safe owner/work coordination and projection invalidation; until implemented use documented startup import. Preserve previous published assets on failed generation/publication.

**Deferred — evidence or design approval required**

- [ ] **Exact Revenant variant and unresolved import reconciliation:** ordinary live correction is accepted; Centaur healing conflict, Alliance/Razah alternate and aquatic aliases remain unknown by design. Investigate only with positive paired wire/source evidence, no inferred catalog order. For cold-cache imports consider qualified read-only reconciliation of exact stored palette evidence without changing shared identity or explicit retirement. Preserve raw evidence; no new general Stances redesign.
- [ ] **Acquisition aids (proposal):** semantic alternatives, complete Loadout eligibility, broader Shopping mappings, legendary materials/currencies and unused ascended gear/upgrades. Distinguish ownership from verified usability; reuse Inventory and Compare.
- [ ] **Achievement assistance (proposal):** verified contextual hints/chat links, no guessed matches or external-page dependency. Review scope and sources before implementation.
- [ ] **Reference and Wiki additions (proposal/research):** combine Ranger canonical article destinations, family, habitat and taming locations with other optional Wiki resources (weekly effects/festivals, specialization prose, bounded skin/currency/vendor facts and possible core-specialization icon embedding). Existing public pet payloads expose only ID, name, description, icon and skills; do not infer pet habitat from a skill or observed membership. Qualify revision-specific exact API identities and source rights before using a Wiki snapshot; preserve verified-name Search Wiki. Defer until practical need, reliable source access and rights review. Candidate sources: [pet API](https://wiki.guildwars2.com/wiki/API:2/pets), [pet attributes](https://wiki.guildwars2.com/wiki/Pet_attributes), [pet locations](https://wiki.guildwars2.com/wiki/List_of_pet_locations), [Wiki copyrights](https://wiki.guildwars2.com/wiki/Guild_Wars_2_Wiki:Copyrights).
- [ ] **Optional skill/trait presentation (proposal):** consider additional qualified conditional facts or relationships only for a concrete user-facing need beyond the completed weapon reference system. Do not infer live skills/effects from triggered records or introduce new endpoints.


## Gaps — future public reference qualification

### Public reference data qualification (deferred pending owner review)

Documented gaps for future qualification and owner review after Rev 1 finalization. Priorities are recommendations, not authorization to implement schema changes, activate endpoints or start live seed generation.

Preserve the six owners, canonical portable Data Core, source tolerance and fail-closed actual compiler/configure dependency qualification. See [architecture](architecture.md) and [development status](development-status.md) for implemented contracts and verified checkpoints.

- [ ] **Low — sectors and full map geometry:** assess concrete consumer value and storage cost before retaining sector boundaries, polygons or other large spatial payloads. Defer unnecessary geometry; no map-tile/artwork acquisition or new map UI as part of this review.
- [ ] **Supplemental GuildJen source qualification (proposal; owner review):** community corroboration only; supported machine-readable access and redistribution rights remain unestablished. Prefer attributed external guide URLs and independently verified compact facts. No copied guides, bulk scraping, access bypass, runtime dependency or scheduled retrieval. Preserve canonical typed identities and conflicting evidence; see [previous qualification notes](https://github.com/abeachco-git/alter_ego/blob/b29a710d41e261c2881688005fcdce04eebb90c2/docs/roadmap.md).
- [ ] **Remaining qualification and integration gate:** review only additional proposed public reference datasets for source identity, rights, actual coverage, optional/unknown fields, duplicates, partial failures, compacted storage cost, profile inclusion and runtime demand/freshness. Existing geography qualification is complete at bounded scope; catalogue-wide acquisition and actual Full/Standard growth remain unmeasured. The owner has approved a fresh paired scan of the existing qualified scope; new datasets still require separate approval. Preserve current source tolerance, canonical typed projection, six owners, original timestamps, compatible offline seed import and strict publisher verification. Geography is a prerequisite for separately proposed assistance features, not approval to implement them. Wiki access remains optional; no bulk GuildJen acquisition, new endpoints, geometry, or provider dependencies without separate approval.

Storage Rev 1 is frozen. Manual first-install/mixed-cache and live Nexus acceptance, distribution verification and remote bootstrap readiness remain separate. Do not add fields merely to finish unrelated presentation work.

