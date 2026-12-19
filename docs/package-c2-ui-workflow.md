# Package C2 — UI workflow (lead accepted)

**Final disposition:** C2/C2.1 accepted at source level and qualified in the integrated Package C delivery, [Windows #1493](https://github.com/abeachco-git/alter_ego/actions/runs/48309284068) at `d0eea382ab43976a70fe6c3d64f4ae37bc7f3549`. Earlier pending CI notes below are historical; owner host interaction checks remain separate.

Source base: `4efb3c864aba4da0aaf965b03c4791de4823d429` (includes the concurrent C1-F6 Inventory grouping). C1/C1.1 presentation contracts remain in force. C3, seed work, main integration and live acceptance are excluded.

## Requirements and implementation

| Requirement | Implementation evidence | Qualification |
| --- | --- | --- |
| Editor replacement | Existing PendingNavigation and discard-confirmation lifecycle now accepts editor launch destinations. Same-identity edit/name requests focus their existing forms; conflicting launches retain stable target IDs and resolve them before discard. Pending saves/import submissions block replacement. Component automatic-name reversion restores baseline label. Nested parent-reference ownership remains protected. | Exact-commit build and tests required; host focus, nested gear and cancellation require live verification. |
| Automatic names | Same-stat weapons/aquatic weapons share one stat prefix. Full skill bars retain two utility names and elite name with omission count; differing aquatic bar gets a distinguishing qualifier. Other kinds keep existing semantic generation rules (armor, trinkets, runes, sigils, infusions, relic, base build, pets, legends). Existing automatic repair policy, manual names, IDs and references unchanged. | Expanded naming regression; exact CI pending. |
| Equipment Set Used-by | C1 ReferencePreviewRow, stable Loadout identity, common RequestLibraryRecord and existing Loadout selector context actions. Existing set commands remain. | Exact CI and host confirmation pending. |
| Achievement search | Cached projection ranks exact, prefix, phrase, token and fuzzy/definition matches before top-50 truncation. Stable normalized-name/ID tie break; existing filters and revision cache. No new data acquisition. | Regression includes synthetic 10,000-name corpus, duplicates, filters, truncation, description and fuzzy matching; no measured performance claim yet. |

Examples of generated display labels: repeated stat prefix removed from weapon lists; a five-skill bar with a heal, three utilities and elite displays two utility names, elite and +2. These are presentation labels, not matching keys. Existing records are not migrated.

## Correction and qualification checkpoint

Candidate #1488 at `4968f07a1d604e9c5e9224109b4b3d924084f60c` failed native compilation: GCC rejected a const-qualified cast result under -Werror=ignored-qualifiers. The cast was corrected without changing compiler policy. The other three exact-commit workflows succeeded.

Capture switching now requalifies the character and requested build tab by stable identity before discarding a draft; profession-specific creation uses the same admission path. Loadout gear customization supports same-slot focus and safe sibling switching without closing the parent; the child snapshot ignores only a truly empty provisional slot, and real recorded empty slots/explicit infusion observations remain intact. Component slot editing retains its established parent-input lock; a same-component launch focuses the child. Ordinary same-page browsing remains available for modeless editors; right-click launch does not change selection while a draft is open. The shared pending action now revalidates at consumption and clears its callback before execution; native navigation tests exercise rejection, cancellation, missing target and one-shot execution. Added synthetic search timing output; no performance claim before the regression completes.

Separate-set creation and Fashion reference editing now use the same launch guard; assign/apply reference launches requalify both the owner and the target before discard. Direct paste/delete/backup transactions retain their existing restrictions (they do not launch an editor). Used-by rows explicitly mark unavailable targets; native projection tests cover duplicate names, reorder and deletion. Added exact provisional gear-slot tests and automatic-name/manual-name/identity tests.

Representative naming changes:
- Weapons/aquatic: "Berserker Focus / Berserker Sword" becomes "Berserker Focus / Sword"; mixed stats stay distinct.
- Skills: "Heal / Utility One / Utility Two / Utility Three / Elite" becomes "Utility One / Utility Two / Elite +2"; a differing aquatic heal adds "| Aquatic: Water Heal +4". Actual skill and gear payloads are untouched.
- The existing rules for base builds, armor/trinkets, runes/sigils, infusions, relics and companions remain; no mass rename is performed.

Baseline #1489 at `3858b9713e3205259584f13d95d8ccdc210d69d9`: 49/49 native regressions, ASan/UBSan, SQLite, embedded identity, Windows x64 UCRT, distribution and three companion workflows passed. [Windows workflow](https://github.com/abeachco-git/alter_ego/actions/runs/48290738299), [archive](https://github.com/abeachco-git/alter_ego/actions/runs/48290738299/artifacts/16279230488). Independent lead accepts C1-F6 and the general C2 architecture; independent archive verification remains owner-waived. In-game acceptance remains deferred. Synthetic search timing was not visible in the CI log.

## C2.1 focused lead corrections

- **F1:** Reference launches retain typed owner/action/category/target identity separately from editable data. Ordinary same-owner reopening and identical qualified assignments focus without reinitialization; a different assignment, apply or detach uses the existing pending navigation and discard workflow. Validate both owner and actual assignment (including compatibility and inherited ownership) before discard. Same-parent nested reference replacement supplies child-only dirty/discard callbacks to the existing coordinator; parent work remains untouched. Separate-set same-owner shortcut also checks the source set identity. No new editor framework.
- **F2:** The launch and form share CaptureSource requirements, exact build lookup and exact equipment evidence. Build-only/equipment-only capture ignores nonapplicable tab requirements; full Loadout requires both. Shared relic evidence only qualifies a positively evidenced tab; no tab inferred from a count or unrelated equipment, no physical supplement as equipment-tab proof. Deferred callbacks re-resolve the stable character and applicable tabs; disappearance preserves the draft.
- Native navigation and build-compare regressions exercise typed intent, child-only discard, pending protection, missing targets, one-shot callback, exact-tab disappearance and capture requirements. Actual host interaction remains deferred.

C2.1 exact-commit qualification: `94d22cc3675c1991969a3263c78454d686ddb040`, Windows #1490 and all three companion workflows passed. The independent lead has accepted C2.1 with the final integrated Package C checkpoint; in-game testing remains outstanding. C3 is tracked in [its ledger](package-c3-ui-engineering.md).
