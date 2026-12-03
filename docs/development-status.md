# Development status

A rolling checkpoint, not a development log. Replace superseded entries; keep unresolved acceptance and the current verified evidence. The [roadmap](roadmap.md) lists implementation work; [live acceptance](live-acceptance.md) owns the detailed pending scenarios.

## Current baseline — 2026-12-03

- Active development: `experiment/composable-loadouts`; main contains the full integrated code at the reviewed checkpoint. Owner approves merges and explicit publication, not automatic releases.
- Storage Rev 1 is finalized: six independent owner schemas at revision 1; no new schema change or reset. See [storage](storage.md).
- The first independent DLL release is not published. The existing Full and Standard seed archives from #81 are available under [public-seed-v1](https://github.com/abeachco-git/alter_ego/releases/tag/public-seed-v1); fresh generation and automatic authenticated bootstrap remain outstanding. Current manual startup import is implemented and verified offline.

| Checkpoint | Verification | Status |
| --- | --- | --- |
| Main integration `d532d4c` | [Windows #1238](https://github.com/abeachco-git/alter_ego/actions/runs/47107052669), [seed #250](https://github.com/abeachco-git/alter_ego/actions/runs/47107052758), [dependency #1088](https://github.com/abeachco-git/alter_ego/actions/runs/47107052633) | Passed; stock container at that checkpoint |
| Experimental prepared-toolchain restoration `4c2f80f` | [Windows #1241](https://github.com/abeachco-git/alter_ego/actions/runs/47110155656), [seed #253](https://github.com/abeachco-git/alter_ego/actions/runs/47110155657), [dependency #1091](https://github.com/abeachco-git/alter_ego/actions/runs/47110155549) | Passed; GHCR initialization, obsolete Node guard and UCRT compile passed; stock fallback skipped |
| Collection rendering efficiency `841b873` | [Windows #1251](https://github.com/abeachco-git/alter_ego/actions/runs/47132010147), [seed #265](https://github.com/abeachco-git/alter_ego/actions/runs/47132010269), [dependency #1103](https://github.com/abeachco-git/alter_ego/actions/runs/47132010239) | Implementation concluded; CI passed, exact DLL independently retrieved and verified; live acceptance pending. Seed compilation and live generation skipped. |
| Shared filter footer `94ee882` | [Windows #1236](https://github.com/abeachco-git/alter_ego/actions/runs/46800349669), [seed #248](https://github.com/abeachco-git/alter_ego/actions/runs/46800349627) | Passed; independent artifact retrieval and live acceptance not confirmed |
| Weapon skills final `360ee78` | [Windows #1231](https://github.com/abeachco-git/alter_ego/actions/runs/46784268899) | Owner accepted implementation; live scenario matrix remains |
| Seed import and geography `1967d5b` | [Windows #1167](https://github.com/abeachco-git/alter_ego/actions/runs/46554800333) | Compatible offline import implemented; old published seeds lack geography |

The recent Windows runs include native regression, sanitizer, SQLite benchmark, UCRT/binary checks and artifact upload. For #1251 the original archive digest matched GitHub (`dd5da64f7153d9124ff16771ef8e0b7fa8a47044f08ed2f6f5d301b523905fdd`); extracted `AlterEgo.dll` is PE32+ x64, imports UCRT, exports `GetAddonDef`, embeds `1.1.2.1251` and commit `841b8732ef906d3bf2910a4354c6895f3c76272b`, and has SHA-256 `4ac8730f0000d8c3065a4ef87876b8718fa6593eb31d783b939f7b46c8c614f0`. The binary and notices are supplied for owner testing, not published as a release. No measured in-game CPU/RAM/FPS improvement is claimed. No independently retrieved DLL or live Nexus acceptance is claimed for #1236/#1238/#1241. The stock fallback needs a separate explicit test after job separation; the main prepared image was previously built/smoke-tested and published, but the restored main path is not yet integrated.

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
