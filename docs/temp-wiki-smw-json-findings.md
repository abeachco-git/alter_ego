# Temporary handoff — Wiki SMW JSON exploration (Package C)

**Status:** exploratory evidence, not an approved bulk acquisition specification. Package C agent: read this once before source qualification, review the findings against the existing code and source contracts, promote useful verified findings and small regression fixtures into the owning references/tests, record unresolved questions in the appropriate roadmap/status entries, then delete this temporary file and remove its roadmap link in the same reviewed checkpoint. Do not make this a permanent architecture reference. No live bulk scan is authorized by this note.

## Evidence and provenance

The owner supplied live Semantic MediaWiki (SMW) action=ask JSON samples during the December 5, 2026 design discussion. The vendor samples below were re-parsed from the original supplied files, not estimated from screenshots. Original supplied filenames/hashes are for identification, not repository paths. The large payload need not be committed to the repository; use minimal representative fixtures.

| Supplied file | Bytes (including supplied formatting) | SHA-256 |
| --- | ---: | --- |
| Pasted text(10).txt | 12761 | c545314ff2c5a96d450aaa4449178d5ed2e741458cd1736884abe8eeb1b3fcb5 |
| Pasted markdown.md | 583868 | fb0e232d8fc639d2af534ef422811f1023c143f575fe119ba1c3b50713992bec |

The second file is a JSON response in a Markdown fence; the first is raw JSON. Both had a nonfatal main warning about unrecognized parameter utm_source. Do not send tracking parameters. Do not equate a nonfatal warning with a complete successful observation; qualify transport, structure, pagination and scope independently.

## Previously discussed targeted relationship cases

These are the design-discussion findings already recorded in the roadmap; the original targeted JSON bodies were not available for independent re-parsing in this handoff. Treat them as leads and reconstruct minimal fixtures only after checking the actual payload/source.

- Assaulter's Blade (85825): explicit container choice relation; preserve the exact item ID and choice/guarantee distinction.
- Chest of Raider's One-Handed Weapons (86151): five vendor offers were observed; retain separate offer identities and the 150000 copper + 250 Magnetite Shards cost components as jointly required costs.
- Glorious Raiders Cache: random containment; do not equate a possible drop with a deterministic unlock.
- Broad container response: earlier discussion established paginated container relationship output, but bulk coverage, exact parent-item identity, quantities, guaranteed versus choice versus chance, and deletion/completeness semantics still require source qualification. Do not invent a schema based on a single example.

## Vendor bulk query — verified response findings

The endpoint under investigation was https://wiki.guildwars2.com/api.php (action=ask, JSON). The 10-result response had continuation offset 10, query meta count 10, offset 0 and reported server query time 0.148579 seconds. The 500-result response had continuation offset 500, count 500, offset 0, reported query time 6.265515 seconds, and query hash 543a50b3717d34b988c4d15f45dca59b. These are server-reported query times, not end-to-end timings, sustained throughput or an estimate of full-catalog cost.

The following printout specification reconstructs the useful part of the larger query from its returned printrequests; the original full request URL and filter expression were not independently recovered. Verify exact query syntax/filters before using it. Use URL encoding rather than concatenating unsafe inputs.

```text
?Sells item
?Sells item.Has game id=Item ID
?Has vendor
?Has vendor.Located in=Location
?Has vendor.Has availability=Vendor availability
?Has availability=Offer availability
?Has item quantity
?Has item cost
?Has vendor section
limit=500
offset=0
```

SMW result objects are keyed by exact subobject identity, e.g. `"Assassin"#vendor1` through `#vendor3`. Each contains printouts (arrays), fulltext, fullurl, namespace, exists, displaytitle. In printrequests, page-valued fields are _wpg, IDs and quantities are _num, availability/section are _txt, costs are _rec. Chained properties use mode 4. In the first response both direct offer and chained vendor availability had the identical label "Has availability"; this obscured which value came from which relationship. Explicit distinct labels in the larger response resolved that collision.

| Observation in 500-result page | Count |
| --- | ---: |
| Offers (SMW subobjects) | 500 |
| Distinct vendor page references | 23 |
| Distinct sold-item page references | 430 |
| Distinct returned game IDs | 431 |
| Current vendor AND current offer | 441 |
| Current vendor BUT historical offer | 59 |
| Exactly one game ID (all offers) | 441 |
| Missing game ID (all offers) | 58 |
| Multiple game IDs (all offers) | 1 |
| Exactly one game ID (current offers only) | 412 |
| Missing game ID (current offers only) | 28 |
| Multiple game IDs (current offers only) | 1 |
| Distinct sold-item page references among current offers | 414 |
| Offers with multiple cost components (all / current) | 177 / 164 |
| Total cost components | 723 |
| Rows lacking quantity / cost | 0 / 0 |

These counts cover only a single page, not the Wiki as a whole. No population extrapolation. The final key in this page was Adisa#vendor37. Pagination must use the returned continuation, detect repeated/nonprogressing offsets, and never treat this page as full coverage.

All 500 vendor availability values were Current, but 59 corresponding offers were Historical. Filtering or qualifying only the vendor would therefore admit obsolete offers. Do not silently treat missing availability as Current; preserve independent vendor and offer states. Multiple location references may exist, and a page/location is not by itself proof of a particular in-game vendor ID or coordinate.

## Representative field shapes (abbreviated projections of actual observations)

These deliberately omit unrelated fullurl/namespace/displaytitle fields and nested metadata on some examples; not full wire fixtures.

Historical offer example: `"Assassin"#vendor1`, sold item Child's Trick-or-Treat Bag, ID 67389, vendor Current, offer Historical, quantity 1, cost 10 Piece of Candy Corn, section General, two location refs (Trader's Forum and Village of Smokestead). Distinct subobjects on the same page must not be collapsed.

Current multi-component offer: `"Gravedigger" Fim#vendor1`, Petite Statue of Joko the Immortal, ID 85826, quantity 1, Pact Vanguard, both availability values Current. Its actual nested cost field is:

```json
[
  {
    "Has item value": {"label":"Has item value","key":"Has_item_value","typeid":"_txt","item":["50000"]},
    "Has item currency": {"label":"Has item currency","key":"Has_item_currency","typeid":"_txt","item":["Coin"]}
  },
  {
    "Has item value": {"label":"Has item value","key":"Has_item_value","typeid":"_txt","item":["625"]},
    "Has item currency": {"label":"Has item currency","key":"Has_item_currency","typeid":"_txt","item":["Volatile Magic"]}
  }
]
```

Interpret nested records without flattening or losing currency/value pairing. Values are text arrays here, unlike numeric game IDs/quantities. Validate exact bounded nonnegative quantities and currency/item identity, normalize Coin units only with qualified evidence, and preserve raw evidence for unresolved cost types. Treat the cost list for one offer as AND, subject to source qualification.

Missing ID: Abella#vendor2 offers Bell Pepper, Item ID [], quantity 1, cost 6 Karma, current vendor/offer. Abella#vendor10 refers to the same exact sold-item page and returns [12235]. Across this particular page, all 28 current offers missing an ID had a single candidate ID elsewhere for the same exact fulltext reference (including any observed candidates from the page). This is a promising identity reconciliation approach, not proof of correct resolution: verify exact canonical page identity/redirects, unambiguous qualified item mapping and ArenaNet evidence; do not join on guessed display names or propagate historical/ambiguous mappings. Never claim the 28 are already resolved.

Ambiguous ID: Acolyte of Balance Dexx#vendor3 offers Local Writ of Renown with Item ID [102833,105849], quantity 1, cost 1 Leyspring Hollows Renown Token; both availability values Current. Do not choose the first ID or duplicate the offer to both items without independent qualification. Retain unresolved evidence and both candidates.

## Implementation decisions and open qualification

- Use normalized independently reusable typed relationship facts, not whole acquisition paths or copied ArenaNet item definitions. Preserve exact Wiki article/subobject and qualified typed source/target IDs, quantity, cost components, independent offer/vendor availability, source provenance, and successful observation versus attempt timestamps. Use forward/reverse indexed reads and share portable parsers, validators and writers between runtime and seed.
- Verify the container, vendor, collection and other candidate source shapes, redirects, historical/current semantics, time-limited offers, confirmed negative results, scope completeness, pagination and incremental update behavior. Drop and Mystic Forge sources remain unqualified. Missing fields/IDs, conflicts and partial pages must not turn into confirmed absence, deletion or readiness.
- Establish rights/attribution, acceptable request budget, server load, end-to-end cost and bounded paging/retry/cancellation before any authorized broad retrieval. A single 500-result response does not establish the optimum page size or total acquisition time. No unnecessary repeat live scans; use captured/minimal synthetic fixtures and explicit approval for live qualification.
- Required fixtures include alias collision, multiple costs, numeric/text field distinctions, current vendor with historical offer, missing and ambiguous IDs, multiple locations, malformed/warning/empty responses, incomplete/repeated pagination, and stale last-known-good retention. Use the Package B shared seed failure/merge policy; do not reimplement it.
- Seed refresh should retain previously qualified observations through temporary unavailability; absence on a partial page is not a deletion. Preserve original observation timestamps on retained rows and expose degraded coverage rather than falsely reporting complete/current data. See roadmap Package B for the authoritative requirement.
