# Development tools

These utilities are retained for active build use, dataset maintenance, or useful manual reference.

| Tool | Purpose |
| --- | --- |
| `dependency_inventory.py` | Validate vendored dependency inventory, generate CycloneDX and GitHub snapshots, optionally query OSV |
| `generate_embedded_icons.py` | Offline fixed icon resource generation from checked-in assets |
| `update_embedded_icons.py` | Manual acquisition into a new staging directory; review before updating Git assets |
| `verify_embedded_icons.py` | Verify linked DLL resources against the checked-in assets |
| `report_dll_size.py` | Optional manual report of actual PE32+ file and section sizes for investigations |
| `audit_skill_icons.py` | Manual skill-icon size research workflow |
| `probe_snowcrows.py` | Opt-in real guide structure/native parser diagnostic; requires built native `ae_imports`; no retained source |
| `gen_ae_icon.py` | Regenerate Quick Access icon arrays from the source `ae.png`; manual tool, not a build step |
| `fetch_item_ids.py`, `scrape_wiki_ids.py`, `wiki_item_ids.json` | Manual item-ID research/reference; not authoritative runtime data or CI dependencies |

Old banner and Janus icon generators and their generated artifacts have been retired. Git history retains them if needed.

## Public seed candidate (development only)

Build the native host tool with `cmake -S tests -B build-tests && cmake --build build-tests --target ae_public_seed_items`. `python3 tools/public_seed.py --tool build-tests/ae_public_seed_items --output /new/candidate-directory` explicitly scans public item and market-ID endpoints without credentials. The destination parent must exist; an existing output is never replaced. The result is a standalone SQLite candidate covering items, companions, professions, currencies, Vault objectives, full reference scans (skills, traits, specializations, stats, dyes), skins, achievements, mount types/skins, gliders, minis, outfits, titles, novelties, jade bots, skiffs, finishers, mail carriers, emotes, home nodes/cats, homestead glyphs, daily crafting definitions, homestead decorations, material categories, masteries and recipes, with a SHA-256 manifest, explicitly not release eligible. Normal DLL builds use only synthetic fixtures, not the live scan. The manifest includes exact ID coverage, complete blank-name coverage, independently acquired legend invocation IDs and scan timestamps; no live catalog data is published by the independent `public-seed-candidate.yml` workflow. Its manual live-scan input runs the complete generator, validates the candidate, and reports aggregate metrics only. On the experimental branch an explicit `[public-seed-live]` marker on a push that changes a watched workflow/source path provides the same one-shot opt-in without requiring the new workflow on main; ordinary pushes stay offline. The native verifier checks the SHA-256 file digest itself before and after read-only validation; an optional independently trusted manifest digest can qualify remote admission, which otherwise fails closed. No distribution trust root is configured. The portable verifier reopens the standalone candidate read-only, compares exact canonical schema objects, checks integrity, local-only rows, exact manifest coverage and timestamp/key linkage before publication; Python checks file size and SHA-256 before invoking it. Remaining native hash/authentication, typed field validation, runtime bootstrap and publication gates are tracked in Part 17.

## SQLite benchmark

Run `python3 tools/benchmark_sqlite.py --scale 1 --repeats 15 --output sqlite-benchmark.json`. Creates disposable synthetic cache and library databases using direct Rev 1 account/public/market/Library schemas, then measures warm startup projections, independent account/public inventory enrichment, market reads, account reads, incremental character and library writes, short vs persistent connections, a writer competing with a held reader, and active/closed file sizes. DELETE/FULL is the baseline; WAL/FULL isolates journal behavior and WAL/NORMAL is a separate durability tradeoff; WAL/HYBRID uses the approved runtime policy (NORMAL for cache/market, FULL for Library). Public and market 100-row batch commits are measured separately. No user paths are accepted. The Windows workflow runs the benchmark on its Linux build host and includes the JSON report with the DLL artifact. Python's SQLite version, host and fixture scale are recorded; this is not actual DLL startup, vendored SQLite, Windows storage, or real-game workload. Repeat on a target Windows host and measure native code before further policy changes.


Wiki resource generation is separate from the existing manual item-ID research scripts. See [Wiki resource freshness policy](../docs/architecture.md#wiki-resource-freshness-policy) and [provenance and rights](../docs/architecture.md#wiki-data-provenance-and-rights). The enabled generator uses validated normalized snapshots, per-dataset 24-hour build eligibility and a structured primary retrieval path with rendered-table or raw-JSON fallback on failure. Do not introduce a blanket Wiki scrape. Record source provenance and update [third-party notices](../THIRD_PARTY_NOTICES.txt) before enabling a new dataset.

`wiki_resources.py --state <snapshot> --refresh` refreshes enabled daily-eligible rotation resources; `--generate <directory>` is offline. `--force` bypasses age explicitly and `--probe` performs only bounded exploratory requests. The checked-in snapshot is the offline baseline. CI restores/saves a separate state and publishes its snapshot with the build. Promote reviewed successful snapshots into Git; do not replace valid data with failed requests.

The primary rotation parser reads the actual MediaWiki template arrays/switches; event timers parse nested JSON and use explicit phase identities. Seed refreshed from Debian 2026-11-25. For a normal build, no Wiki requests until the per-resource 24-hour attempt age expires.

The generator emits WikiEventMetadata.inc from the manifest and verified snapshot, sharing exact phase identities and runtime age with the native parser. Build-time eligibility is 24 hours; runtime SQLite event refresh is 30 days.

Fixed raid modifier IDs 9300001/9300002 are 32x32 RGBA PNGs retained during manual asset staging. Normal resource generation and verification remain offline.

`stage_companion_icons.py` is retained for manual companion artwork research only; its read-only workflow uploads a review artifact. Companion icons are runtime-cached and must not be added to the fixed artwork manifest or generator. Normal builds do not fetch them.
