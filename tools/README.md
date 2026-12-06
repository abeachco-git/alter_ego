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
| `gen_qa_alert.py` | Regenerate the embedded primary shortcut alert variants from the existing original normal/hover arrays; manual Pillow tool, not a build step |
| `fetch_item_ids.py`, `scrape_wiki_ids.py`, `wiki_item_ids.json` | Manual item-ID research/reference; not authoritative runtime data or CI dependencies |

Old banner and Janus icon generators and their generated artifacts have been retired. Git history retains them if needed.

## Public seed generation and distribution

Build the portable native tool and run the synthetic regression without network access:

```sh
cmake -S tests -B build-tests -DCMAKE_BUILD_TYPE=Release -DAE_SEED_LIVE_HTTP=ON
cmake --build build-tests --target ae_public_seed_items ae_public_seed_regression --parallel 2
ctest --test-dir build-tests -R '^persistence.public_seed_items$' --output-on-failure
```

For an explicitly owner-approved unscheduled live scan, run the credential-free host generator:

```sh
build-tests/ae_public_seed_items --live-pair /new/candidate-directory
# Full-only development option: --live /new/candidate-directory
```

The paired command creates `full/` and `standard/` from one acquisition. Standard retains all 15 current base catalogs (including geography) and intentionally excludes the 20 additional datasets; both use the exact same Rev 1 schema and native verifier. Both are compacted, independently verified and report raw bytes; authorized CI measures compressed SQLite-only package bytes. Either profile is supplied as a single SQLite file; manifest JSON is diagnostic only. The destination parent must exist; existing output is never replaced. The native executable acquires and projects directly into its private candidate database, using shared runtime additional-catalog acquisition, bulk limits, schema pins and writers. The optional host-only libcurl transport requires pkg-config and libcurl development headers; ordinary offline builds need neither. The independent synthetic fixture/verification driver is a separate native executable (`ae_public_seed_regression`, `tests/public_seed_regression.cpp`, `tests/public_seed_regression.h`, `tests/fixtures/public_seed.json`) linked to the same seed command implementation and Data Core; configure with `-DAE_SEED_ONLY=ON` for a Python-free seed-only build. Only transient transport failures are retried (at most three attempts per request); invalid individual records are isolated and independent valid observations survive; invalid structural evidence cannot establish readiness. Each candidate is a standalone public database; its separate development-only SHA-256 manifest records exact coverage and source timestamps across the 15 current base and 20 additional catalog groups, including authoritative blank names and independently verified legend invocation evidence. It is marked non-release-eligible. The generator and in-game runtime use the same canonical C++ codecs, classification, validation, schema and writers for equivalent game-data behavior. The native verifier checks exact schema, typed rows, exclusions, timestamps, integrity and digest before admission. The shared workflow classifies every main and experimental push against native compiler dependency evidence for the Data Core and both seed targets, using the before and after commits and offline/HTTP-enabled configurations. Ordinary runtime-only source/test changes, explicit runtime build modules, and exact known quick-access artwork/manual tool paths (`assets/quick-access/README.md`, `split-mask.png`, `split-mask.svg`, `tools/gen_qa_alert.py`, `tools/README.md`) outside both compiler/configure-input closures skip generator compilation. New or unrecognized artwork/script paths remain conservative; the runtime gate is unchanged. Known root documents (AGENTS.md, CHANGELOG.md, CLAUDE.md, CONTRIBUTING.md, PRIVACY.md, README.md, SECURITY.md, LICENSE and THIRD_PARTY_NOTICES.txt) and docs Markdown qualify for early seed preflight; license and notice changes remain subject to runtime distribution checks. Unknown, shared or ambiguous non-compiler inputs conservatively require verification. When verification is required the independent workflow normally runs only synthetic fixtures; its explicit manual live-scan input or authorized `[public-seed-live]` commit marker on a watched branch change runs a controlled scan and retains two SQLite-only development artifacts plus separate diagnostic JSON for 14 days on the public repository; these are not official releases. Main additionally runs a weekly Sunday 10:37 UTC paired scan and verified publication; a manual main dispatch with both live_scan and publish enabled may publish. Experimental runs never publish. No ordinary push acquires live data unless explicitly authorized.

For an ordinary refresh, first obtain the independently verified Full baseline directory containing the SQLite payload and its generation-specific `manifest.json`. Use `--refresh-live-pair BASELINE OUTPUT` only for approved live acquisition, or `--refresh-from-observations-pair BASELINE OBSERVATIONS OUTPUT` offline. `--seed-contract` reports the native owner, filename, schema and profile scopes. `seed_publication_verify.py baseline` qualifies a downloaded archive and its separate manifest before staging it for the next run. Verify a known compatible baseline with `--verify DB MANIFEST`. Exit code 3 leaves the existing pair in service and produces no output directory. Initial generation uses the explicit existing `--live-pair` or `--from-observations-pair` entry point when authorized. [Refresh and Wiki handoff](../docs/public-seed.md#bulk-refresh-and-last-verified-baseline)

**Maintainer difference report.** Paired initial/refresh commands also write optional `OUTPUT.diagnostics/report.json`, independent of the qualified database/manifest directories (including exit 3 or generation failure). It lists only added, modified and removed typed record IDs, names where available and changed field names, aggregate counts, source coverage and merge outcomes; no field-value or per-record verification history. First generation has no comparison. Details are bounded; exact dataset totals and omitted-detail counts remain. One Full comparison covers both profiles, with explicit Standard exclusions and profile digests. CI keeps attempted reports for 14 days; the optional publisher retains only the latest verified generation-named report beside each owner's archives when available. Report failure does not affect candidate or client admission. See [report contract](../docs/public-seed.md#maintainer-refresh-and-difference-diagnostics).

**Interpreting diagnostics.** The Actions job log records acquisition stages, transport/response failures, record-level qualification issues where the caller forwards them, and verified per-catalog and aggregate coverage. The shared `PublicSource::Normalize` reports conflicting duplicate definitions, unexpected IDs, invalid fields/identities and incomplete coverage; identical source duplicates are intentionally deduplicated without a warning. It caps issue messages at 32 per normalization, and additional-catalog acquisition caps collected issues at 32 per dataset. Item and reference batches (including achievements) forward these messages; the small base-catalog and group paths do not consistently print every per-record reason. The diagnostic manifest has expected/observed identities and original timestamps, not a complete rejection ledger. Successful verification can still mean partial source coverage. Review both the logs and coverage, and do not infer that a missing warning proves every record succeeded. Any improvement to issue reporting must reuse the shared qualification results and remain development-only; never tighten accepted data merely to obtain diagnostics. To verify the runtime input alone, use `ae_public_seed_items --verify-db <database>`; the development `--verify <database> <manifest>` checks external coverage/checksum evidence.

For local acceptance, use a generated AE1N Standard or Full candidate. With the addon unloaded, place its database at `public-seed/public_anet.db` beneath the addon data directory. The in-game seed picker also stages a compatible ZIP or SQLite file for the next startup. The importer preserves original observation timestamps and fresher local rows when it merges into `cache/public_anet.db`. A successful startup import consumes the unchanged staged file. An incompatible destination is preserved. Manual inputs rejected during startup can be moved aside with their checksums.

The published [#81 Standard and Full ZIPs](https://github.com/abeachco-git/alter_ego/releases/tag/public-seed-v1) contain `public.db` with the retired AE1P identity. The experimental client rejects those ZIP entries and the extracted databases, including files renamed to `public_anet.db`. Ordinary ArenaNet retrieval is available while Package E qualifies and publishes replacements. For legacy files already staged on disk, follow the [unloaded reset and rollback procedure](../docs/storage.md#clean-public-cache-reset-and-rollback). Repeat local acceptance with a fresh copy of each current profile against both clean and existing caches.

## SQLite benchmark

Run `python3 tools/benchmark_sqlite.py --scale 1 --repeats 15 --output sqlite-benchmark.json`. Creates disposable synthetic cache and library databases using direct Rev 1 account/public/market/Library schemas, then measures warm startup projections, independent account/public inventory enrichment, market reads, account reads, incremental character and library writes, short vs persistent connections, a writer competing with a held reader, and active/closed file sizes. DELETE/FULL is the baseline; WAL/FULL isolates journal behavior and WAL/NORMAL is a separate durability tradeoff; WAL/HYBRID uses the approved runtime policy (NORMAL for cache/market, FULL for Library). Public and market 100-row batch commits are measured separately. No user paths are accepted. The Windows workflow runs the benchmark on its Linux build host and includes the JSON report with the DLL artifact. Python's SQLite version, host and fixture scale are recorded; this is not actual DLL startup, vendored SQLite, Windows storage, or real-game workload. Repeat on a target Windows host and measure native code before further policy changes.


Wiki resource generation is separate from the existing manual item-ID research scripts. See [Wiki resource freshness policy](../docs/freshness.md#wiki-resource-freshness-policy) and [provenance and rights](../docs/freshness.md#wiki-data-provenance-and-rights). Ordinary builds generate includes offline from the reviewed checked-in normalized snapshot. Explicit legacy maintenance can still refresh a staged snapshot using its own bounded source policy. Do not introduce a blanket Wiki scrape. Record source provenance and update [third-party notices](../THIRD_PARTY_NOTICES.txt) before enabling a new dataset.

`wiki_resources.py --state <snapshot> --refresh` refreshes enabled daily-eligible rotation resources; `--generate <directory>` is offline. `--force` bypasses age explicitly and `--probe` performs only bounded exploratory requests. The checked-in snapshot is the offline baseline. CI restores/saves a separate state and publishes its snapshot with the build. Promote only reviewed qualified snapshots into Git; structural validation alone does not qualify changed fractal rotations. With the index/dependency gate unresolved, the generator retains the checked-in coherent fractal fallback and its original age rather than promoting or restamping restored/live state. Independent classified event destinations may advance without schedule coverage; retain old timers and schedule ages.

The primary rotation parser reads the actual MediaWiki template arrays/switches; event timers parse nested JSON and use explicit phase identities. Seed refreshed from Debian 2026-11-25. Ordinary builds depend only on the reviewed normalized state.

The generator emits WikiEventMetadata.inc from the manifest and verified snapshot, sharing exact phase identities and runtime age with the native parser. Runtime SQLite event schedule refresh is seven days; the Wiki seed generator has its own 30-day cadence.

Fixed raid modifier IDs 9300001/9300002 are 32x32 RGBA PNGs retained during manual asset staging. Normal resource generation and verification remain offline.

`stage_companion_icons.py` is retained for manual companion artwork research only; its read-only workflow uploads a review artifact. Companion icons are runtime-cached and must not be added to the fixed artwork manifest or generator. Normal builds do not fetch them.


The seed-only graph compiles the public/shared Data Core only. The runtime-only companion archive contains settings, registry, saved library, account cache, the Wiki connection owner, artwork and market persistence. The independent Wiki seed target links the portable Wiki data core. The ArenaNet seed configures neither archive. `python3 tools/classify_seed_dependencies.py --verify-seed-graph` checks actual offline and HTTP-enabled compiler closures for accidental private-owner inputs.

The native selector is `cmake/SeedTargets.cmake`, with ArenaNet acquisition targets in `cmake/ArenaNetSeedTargets.cmake`; DLL source registration belongs in `cmake/RuntimeTargets.cmake`, runtime regression registration in `cmake/RuntimeTests.cmake`. CMake file-API configure inputs are included in both revisions' dependency closures, so an accidentally consumed opposite-consumer module cannot be skipped.

### Build measurements

`tools/build_metrics.py snapshot WORKLOAD` saves numeric CCache counters and prints the human-readable summary. Its optional `compile ccache COMPILER ...` launcher records elapsed time, peak child RSS and available counter names under `build-metrics/translation-units/`. Normal builds use direct CCache; see the regression guide for disposable-cache commands. Do not commit generated measurements.

`tools/build_metrics.py dependencies WORKLOAD BUILD_DIR` captures actual per-object compiler dependencies and observed direct GCC include edges, using canonical compiler argument handling. Optional `[build-profile]` pushes require both normal offline verification gates and never request live acquisition.

`python3 tools/build_scenarios.py native|ucrt|seed` runs disposable bounded compiler scenarios with canonical configuration, selected real compilation commands and isolated caches. See regression-testing.md for limitations. `build_metrics.py cache-identity WORKLOAD BUILD_DIR` is a read-only cache probe; reset workload counters before the actual build.

Cache snapshot save decisions use measured misses, local writes, cleanups and capacity; all-hit snapshots with headroom are not redundantly uploaded. Seed uses a 128M ceiling; native/sanitizer and UCRT retain 2G and 1G trial ceilings. Actual optional launcher records include command digests and sanitized CCache keys for diagnosis without raw compiler logs.

The opt-in paired UCRT decomposition probe (`python3 tools/build_decomposition_metrics.py --baseline FULL_SHA`) reuses the disposable build-scenario configuration, actual compiler dependency parser and per-invocation profiler. An approved experimental push with `[build-profile] [build-decomposition:FULL_SHA]` runs the probe after ordinary Windows verification. Both revisions use isolated diagnostic caches and the same runner; results record selected object cold/warm costs, equivalent localized mutations, affected objects, peak child RSS and actual header fan-out. These are not full-build or link timings. No live acquisition or production cache changes.

Seed workflow provisioning is stage-specific: unforced docs-only pushes skip all setup; other pushes refresh signed distro indexes without translation downloads and install the actual libcurl development and pkg-config dependencies without optional recommended packages before scanning both modes at both revisions. Ccache is installed only when compilation is required, and strace only for explicitly requested published-seed compatibility verification. These later installs reuse the same invocation's refreshed indexes. No static code/artwork/private-owner skip, persisted graph evidence, package cache or extra prepared image is introduced; failed setup cannot establish a skip. The retained prepared UCRT image lacks HTTP/compatibility dependencies and its measured initialization overlaps ordinary host installation times, so no image change is justified yet.

To reproduce admission locally without building, use an exact ancestor and a clean checkout of the requested HEAD:

```sh
base=REPLACE_WITH_ANCESTOR_SHA
head=$(git rev-parse HEAD)
python3 tools/classify_seed_dependencies.py --preflight --base "$base" --head "$head"
# Only if required=true, provision the real HTTP development dependencies:
python3 tools/classify_seed_dependencies.py --jobs 2 --verify-required-seed-graph --base "$base" --head "$head"
```

Substitute the actual 40-character ancestor SHA for the placeholder. The initial command needs only Git and Python. The second requires the native compiler, CMake, libcurl development headers and pkg-config; it needs neither ccache nor strace. If combined classification fails, the independent `--verify-seed-graph` gate must succeed before building. Explicit verification still forces the required stages; these commands neither compile nor acquire live data.

Package D CI: the classifier accepts `--jobs 1|2` for independent base/head scans (default 1). Experimental CI selects at most two; both actual compiler and CMake closures are still required. Seed CI uses `--verify-required-seed-graph` to reuse its complete HEAD closure only inside that same invocation; explicit or failed admission without HEAD evidence runs a fresh closure and any failed combined step falls back to the mandatory independent verifier. No persisted evidence or successful-test caching is introduced.


### Wiki Reference host seed

Configure `cmake -S tests -B build-wiki -DAE_SEED_ONLY=ON -DAE_SEED_SOURCE=wiki`, build, then run CTest in that directory. The offline binary accepts `--replay REPLAY OUTPUT`, `--refresh-replay VERIFIED_BASELINE REPLAY OUTPUT`, and `--verify DATABASE MANIFEST`. Replay is a JSON array of bounded source observations with `scope`, `observed_at`, `response` and the SMW `offset`. The allowed scopes are vendor, container, collection and revisions. The response can be null for an unavailable scope. Use `--difference-report` for host diagnostics. Add `-DAE_SEED_LIVE_HTTP=ON` only for approved host acquisition; `--approved-pilot` runs the fixed limited C3 plan. Use `--measure-import DATABASE NEW_TARGET` to measure creation and typed import.

`seed_archive.py pack DB wiki-reference.zip --database-name public_wiki.db` builds the two-member archive. Verify the shipped bytes independently with the archive verifier, unpacked checksum and native manifest verification. Use `wiki_resources.py --qualified-seed DB MANIFEST VERIFIER --generate DIR` for an offline projection into the existing embedded interfaces; use `--write-state FILE` to stage a normalized state for review. The projection keeps gated rotations, existing weekly modifiers and authored assistance. It embeds no acquisition relationships. Ordinary builds read the normalized #1319 state pinned in the resource manifest. The static event approaches carry their own original timestamps and links. A reviewed state update may advance independently qualified schedule or Vault evidence.


The Wiki schedule verifies owner-selected artifact runs and uses their checked generation manifest and approved replay checksum. Its offline integration suite is `python3 tools/test_wiki_seed_schedule.py BUILD/ae_wiki_seed`. Use `-DAE_WIKI_STARTUP_REGRESSION=ON` in the Wiki seed test build to exercise the production startup adapter without adding it to the ordinary seed dependency closure. Use `--reissue BASELINE OUTPUT` to move an already verified C3 seed to the current layout without inventing classifications or a generation age. Fallback projection uses the native merge for independent event fields, including partial snapshots; the ordinary build still uses only the reviewed embedded resources.
