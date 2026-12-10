# Statistics collections

The Collections card reports each linked account separately, including in All Accounts. It uses credential-fenced, timestamped observations from the account cache. A successful empty response is zero. Missing account evidence is Unknown. A newer failure leaves the earlier observation and its timestamp intact.

The card shows aligned Owned and Total columns, with unknown totals left blank and qualified totals muted. Completion percentages appear only on hover alongside the retrieval age and existing evidence. Finishers counts permanent entries, Decorations counts distinct placed types, and Recipes counts account recipe IDs. A percentage uses the exact intersection of the account's distinct reported IDs and the qualified cached public catalogue. The tooltip preserves the total account count and identifies the number outside the catalogue when these differ. The catalogue represents ArenaNet's published definitions and does not establish individual expansion, availability, or acquisition eligibility. A missing or incomplete catalogue leaves the owned count visible.

Wardrobe uses authenticated /account/skins IDs and catalogued skins marked ShowInWardrobe. Optimistic local skin unlock marks never enter this calculation. Dyes use positive typed colour IDs from a complete public dye catalogue. Both require their existing complete public-catalogue watermark. Additional catalogues require a complete snapshot with consistent source watermarks on all stored definitions. Public mount-skin index duplicates count as one identity. Numeric IDs and case-sensitive text IDs follow the existing typed storage contracts.

## Authenticated API qualification

The read-only check on 2026-12-10 returned HTTP 200 from /v2/tokeninfo with account, unlocks, and progression permissions present. All account paths and corresponding public indexes below returned HTTP 200. The table records which account shapes were observed and the documented scopes enforced by the addon. The test used a key holding all three scopes, so it did not independently prove minimal permissions by removing scopes. The authenticated results demonstrate successful retrieval from one account at one point in time. They do not prove complete game-wide ownership, alternative response shapes, or exception paths.

| Account path under /v2/account | Scopes | Observed account shape | Public index under /v2 | Presentation |
| --- | --- | --- | --- | --- |
| skins | account, unlocks | Positive integer IDs | skins | Wardrobe-flagged definitions |
| dyes | account, unlocks | Positive integer IDs | colors | Typed positive colour definitions |
| mounts/types | account, unlocks | String IDs | mounts/types | Mount type IDs |
| mounts/skins | account, unlocks | Positive integer IDs | mounts/skins | Mount skin IDs, independent of mount types |
| gliders | account, unlocks | Positive integer IDs | gliders | Count. The account endpoint can omit the Basic Glider. |
| minis | account, unlocks | Positive integer IDs | minis | Miniature IDs |
| outfits | account, unlocks | Positive integer IDs | outfits | Outfit IDs |
| titles | account, unlocks | Positive integer IDs | titles | Count. Definitions include conditional and unavailable titles. |
| novelties | account, unlocks | Positive integer IDs | novelties | Novelty IDs |
| jadebots | account, unlocks | Empty array | jadebots | Jade Bot skin IDs. Nonempty shape follows the integer contract. |
| skiffs | account, unlocks | Positive integer IDs | skiffs | Skiff skin IDs |
| mailcarriers | account, unlocks | Positive integer IDs | mailcarriers | Mail carrier IDs |
| emotes | account | String IDs | emotes | API-reported unlockable emote IDs |
| home/nodes | account, unlocks, progression | String IDs | home/nodes | Home instance node IDs |
| home/cats, schema 2019-03-22 | account, unlocks, progression | Empty array | home/cats | Home instance cat IDs. Nonempty shape follows the integer contract. |
| recipes | account, unlocks | Positive integer IDs | recipes | Count. Some reported IDs were absent from the public index. Automatically learned and character-specific recipes also make a public completion denominator unsuitable. |
| homestead/glyphs | account, unlocks | Empty array | homestead/glyphs | Count of glyph identities in collection boxes. Nonempty shape follows the string contract. |
| finishers | account, unlocks | Objects with positive integer ID and boolean permanent, with optional integer quantity | finishers | Count of permanent entries. Temporary uses do not contribute. |
| homestead/decorations | account, unlocks | Objects with positive integer ID and nonnegative integer count | homestead/decorations | Count of placed decoration types with positive quantities. |

No authenticated response contained a duplicate ID. The observed shapes are compatible with the existing simple and rich decoder contracts. The other comparable nonempty account responses had no IDs outside the contemporaneous public indexes. Installed seed coverage can differ from those live indexes. The unversioned public mount-skin index contained duplicate IDs, which the existing public catalogue normalizer deduplicates. The public dye index contained no ID zero. The probe recorded shapes and outcomes without retaining account IDs, unlock identities, response bodies, or the test key.

See the [documented API catalogue](https://wiki.guildwars2.com/wiki/API), [wardrobe flags](https://wiki.guildwars2.com/wiki/API%3A2/skins), [glider omission](https://wiki.guildwars2.com/wiki/API%3A2/account/gliders), [finisher lifetime](https://wiki.guildwars2.com/wiki/API%3A2/account/finishers), [decoration usage](https://wiki.guildwars2.com/wiki/API%3A2/account/homestead/decorations) and [collection-box glyphs](https://wiki.guildwars2.com/wiki/API%3A2/account/homestead/glyphs).

## Seed and refresh qualification

Both published seed archives passed ZIP integrity, embedded database SHA-256, and SQLite integrity checks. Each had 10,689 catalogued skin definitions, of which 10,531 were Wardrobe-flagged, and 643 positive dye definitions. Standard included no additional catalogue snapshots. Full included 20 complete snapshots and 17,501 additional definitions. Standard can show Wardrobe and Dyes totals and hover completion percentages and report owned counts for the remaining categories unless a complete additional catalogue is already present locally. Full can supply all the matching catalogue rows in the table. The existing visible public acquisition adapter still requires explicit per-dataset live qualification and does not initiate additional catalogue downloads here. See the [production seed run](https://github.com/abeachco-git/alter_ego/actions/runs/47728864593).

The expanded, visible card and the existing Statistics Refresh action use the shared managed account worker. Ordinary automatic eligibility remains 24 hours with the existing staggering and failure cooldowns. Local worker contention leaves visit demand pending. A neutral transport deferral can resume ordinary work once within the same visible visit. Closing, hiding or collapsing the card retires demand. Dispatched account responses pass the credential fence before storage and publication. Partial successes become visible on immutable publication while earlier verified data survives failed requests.

Identity matching happens between the existing separately locked private and public projection stages. Each needed public ID set is read once per publication and shared across accounts for matching. The published model retains compact counts, matches and totals. Ordinary render frames perform no catalogue scans, HTTP or SQL.
