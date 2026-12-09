# Package C2 — UI workflow implementation ledger

Source base: `4efb3c864aba4da0aaf965b03c4791de4823d429` (includes the concurrent C1-F6 Inventory grouping). C1/C1.1 presentation contracts remain in force. C3, seed work, main integration and live acceptance are excluded.

## Requirements and implementation

| Requirement | Implementation evidence | Qualification |
| --- | --- | --- |
| Editor replacement | Existing PendingNavigation and discard-confirmation lifecycle now accepts editor launch destinations. Same-identity edit/name requests focus their existing forms; conflicting launches retain stable target IDs and resolve them before discard. Pending saves/import submissions block replacement. Component automatic-name reversion restores baseline label. Nested parent-reference ownership remains protected. | Exact-commit build and tests required; host focus, nested gear and cancellation require live verification. |
| Automatic names | Same-stat weapons/aquatic weapons share one stat prefix. Full skill bars retain two utility names and elite name with omission count; differing aquatic bar gets a distinguishing qualifier. Other kinds keep existing semantic generation rules (armor, trinkets, runes, sigils, infusions, relic, base build, pets, legends). Existing automatic repair policy, manual names, IDs and references unchanged. | Expanded naming regression; exact CI pending. |
| Equipment Set Used-by | C1 ReferencePreviewRow, stable Loadout identity, common RequestLibraryRecord and existing Loadout selector context actions. Existing set commands remain. | Exact CI and host confirmation pending. |
| Achievement search | Cached projection ranks exact, prefix, phrase, token and fuzzy/definition matches before top-50 truncation. Stable normalized-name/ID tie break; existing filters and revision cache. No new data acquisition. | Regression includes synthetic 10,000-name corpus, duplicates, filters, truncation, description and fuzzy matching; no measured performance claim yet. |

Examples of generated display labels: repeated stat prefix removed from weapon lists; a five-skill bar with a heal, three utilities and elite displays two utility names, elite and +2. These are presentation labels, not matching keys. Existing records are not migrated.

Remaining explicit limitations: not all specialized capture/creation and nested gear launch paths have been converted; these need focused follow-up before C2 lead closure. No Windows DLL or test result is claimed until the exact commit gates complete.
