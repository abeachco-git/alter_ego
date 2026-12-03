# Development status

A rolling checkpoint, not a development log. Replace superseded entries; keep unresolved acceptance and the current verified evidence. The [roadmap](roadmap.md) lists implementation work; [live acceptance](live-acceptance.md) owns the detailed pending scenarios.

## Current baseline — 2026-12-03

- Active development: `experiment/composable-loadouts`; main contains the full integrated code at the reviewed checkpoint. Owner approves merges and explicit publication, not automatic releases.
- Storage Rev 1 is finalized: six independent owner schemas at revision 1; no new schema change or reset. See [storage](storage.md).
- The first independent DLL release is not published. The existing Full and Standard seed archives from #81 are available under [public-seed-v1](https://github.com/abeachco-git/alter_ego/releases/tag/public-seed-v1); fresh generation and automatic authenticated bootstrap remain outstanding. Current manual startup import is implemented and verified offline.

| Checkpoint | Verification | Status |
| --- | --- | --- |
| Public reference initialization B1 `15fab800` | [Windows #1257](https://github.com/abeachco-git/alter_ego/actions/runs/47146729655), [seed #272](https://github.com/abeachco-git/alter_ego/actions/runs/47146729543), [dependency #1110](https://github.com/abeachco-git/alter_ego/actions/runs/47146729510) | Implementation and CI passed: 41/41 native tests, Full/Standard reference parity, ASan/UBSan, SQLite benchmark, UCRT/binary/notices and native seed build/synthetic validation. Independent DLL retrieval/delivery and live acceptance pending. |
| Main integration `d532d4c` | [Windows #1238](https://github.com/abeachco-git/alter_ego/actions/runs/47107052669), [seed #250](https://github.com/abeachco-git/alter_ego/actions/runs/47107052758), [dependency #1088](https://github.com/abeachco-git/alter_ego/actions/runs/47107052633) | Passed; stock container at that checkpoint |
| Experimental prepared-toolchain restoration `4c2f80f` | [Windows #1241](https://github.com/abeachco-git/alter_ego/actions/runs/47110155656), [seed #253](https://github.com/abeachco-git/alter_ego/actions/runs/47110155657), [dependency #1091](https://github.com/abeachco-git/alter_ego/actions/runs/47110155549) | Passed; GHCR initialization, obsolete Node guard and UCRT compile passed; stock fallback skipped |
| Collection rendering efficiency `841b873` | [Windows #1251](https://github.com/abeachco-git/alter_ego/actions/runs/47132010147), [seed #265](https://github.com/abeachco-git/alter_ego/actions/runs/47132010269), [dependency #1103](https://github.com/abeachco-git/alter_ego/actions/runs/47132010239) | Implementation concluded; CI passed, exact DLL independently retrieved and verified; live acceptance pending. Seed compilation and live generation skipped. |
| Shared filter footer `94ee882` | [Windows #1236](https://github.com/abeachco-git/alter_ego/actions/runs/46800349669), [seed #248](https://github.com/abeachco-git/alter_ego/actions/runs/46800349627) | Passed; independent artifact retrieval and live acceptance not confirmed |
| Weapon skills final `360ee78` | [Windows #1231](https://github.com/abeachco-git/alter_ego/actions/runs/46784268899) | Owner accepted implementation; live scenario matrix remains |
| Seed import and geography `1967d5b` | [Windows #1167](https://github.com/abeachco-git/alter_ego/actions/runs/46554800333) | Compatible offline import implemented; old published seeds lack geography |

The recent Windows runs include native regression, sanitizer, SQLite benchmark, UCRT/binary checks and artifact upload. For #1251 the original archive digest matched GitHub (`dd5da64f7153d9124ff16771ef8e0b7fa8a47044f08ed2f6f5d301b523905fdd`); extracted `AlterEgo.dll` is PE32+ x64, imports UCRT, exports `GetAddonDef`, embeds `1.1.2.1251` and commit `841b8732ef906d3bf2910a4354c6895f3c76272b`, and has SHA-256 `4ac8730f0000d8c3065a4ef87876b8718fa6593eb31d783b939f7b46c8c614f0`. The binary and notices are supplied for owner testing, not published as a release. No measured in-game CPU/RAM/FPS improvement is claimed. No independently retrieved DLL or live Nexus acceptance is claimed for #1236/#1238/#1241. The stock fallback needs a separate explicit test after job separation; the main prepared image was previously built/smoke-tested and published, but the restored main path is not yet integrated.

### Current reference initialization evidence

The latest B1 production paths are eager typed projections for items, Fashion skins, skills, traits, specializations, itemstats and dyes; professions already used typed records. The portable readers remain shared with compatibility JSON consumers. [Windows #1257](https://github.com/abeachco-git/alter_ego/actions/runs/47146729655) measured both pinned published #81 profiles using isolated native Debug processes (three alternating runs per method, medians). Full item projection 7,240.43 → 4,122.35 ms, peak RSS 524,736 → 241,428 KiB, post-projection RSS 521,620 → 241,424 KiB. Standard 7,271.41 → 4,145.26 ms, peak 524,508 → 241,348 KiB, post-projection 521,460 → 241,344 KiB. Both preserve 74,527 complete item records and 51,789 distinct nonblank names; the roughly 43% time / 54% peak RSS reduction is an item-only host measurement, not whole-DLL or long-session Windows evidence. Other reference parity passed; Fashion is exercised by synthetic fixtures because published seeds exclude local Fashion membership. The compatibility baseline now shares the canonical decoder. Earlier prototype comparison is retained in [#1255](https://github.com/abeachco-git/alter_ego/actions/runs/47144304537). Native seed #272 passed synthetic verification; its opt-in full published import test was skipped (prior offline import evidence below still applies to its own checkpoint). No new live seed generation or publication.

The #1257 DLL archive is uploaded ([artifact 15746787791](https://github.com/abeachco-git/alter_ego/actions/runs/47146729655/artifacts/15746787791)); GitHub reports 5,634,665 bytes and SHA-256 `6674baec9e963e48e0c5f8d49e9c13da2235b3b4620e433a26b2692d3be50cd4`. These are reported archive metadata, not independent verification or delivery. B2–B4 remain open in the roadmap.

## Current seed evidence

Published #81 archives contain only public.db; Full and Standard share the schema. [Offline #243](https://github.com/abeachco-git/alter_ego/actions/runs/46785843751) verified first/repeat/mixed import of both published profiles, original timestamps and zero network syscalls. The mixed fixture retained 1,000 newer local items, updated 100 older, inserted 73,427 missing and preserved one local-only item. No fresh live acquisition/publication in the above CI.

## Outstanding acceptance and limitations

- See [live acceptance](live-acceptance.md) for core, UI and conditional scenarios, including manual seed adoption, storage/recovery, multi-account refresh, Fast Load, Library, Inventory and shutdown.
- The Alt+F4 shutdown fix passed automated gates; intermittent live hang resolution remains unconfirmed.
- Exceptional Revenant palette aliases, Harbinger underwater ambiguity and unsupported weapon parent relationships remain unknown by design; require positive evidence, not guesses.
- Live authenticated 20-character batch coverage, real host callback/unload guarantees, optional full TSan and in-game seed latency remain unverified.
- User-confirmed prior observations and exact intermediate build measurements remain historical evidence, not proof of current acceptance.

## Historical evidence

[Complete prior status ledger (immutable checkpoint)](https://github.com/abeachco-git/alter_ego/blob/b29a710d41e261c2881688005fcdce04eebb90c2/docs/development-status.md) preserves all package reports, artifact hashes, accepted A–D build optimization measurements, earlier seed scans, import benchmark tables, and owner decisions. Git history and Actions retain individual changes. Do not copy completed ledgers back into this file.
