# P0 shutdown safety — historical failure and current qualification

## Current disposition (2026-12-19)

Owner closed P0 on 2026-12-10 with the reload-memory limitation below. The subsequent pinned GCC 16.2.1 native win32/UCRT main integration #1969 passed [lifecycle #366](https://github.com/abeachco-git/alter_ego/actions/runs/50498839818): 48 process handles across 32 complete cooperative unload cycles. This qualifies the measured handle gate for that fixture, not all Nexus/game conditions or private-memory behavior. The earlier POSIX/Winpthread failure below is historical; the stock compiler remains an explicit fallback, not a qualified reload-safe candidate. See [development status](development-status.md) and [CI](ci.md).

## Scope and original failure

DLL #1568, commit `e5f0df8ff1f294d1c9cc1b0f1ae0e3ae4c5129ed`, hung in the CRT exit table during host process termination. WikiCacheOwner's function-local ConnectionOwner invoked Close, submitted a checkpoint to a terminated repository worker and waited on its future under loader lock. Destruction of the nested worker would independently join. The precise reason Nexus cooperative unload was bypassed or incomplete is not established.

## Ownership corrections

Runtime checkpoint `9b82387628419cb1db5e9cab5311b4c3afc22e83` (#1569) introduces trivially destructible explicit runtime slots for the eight repository owners, general worker group and dedicated artwork thread/synchronization resources. Cooperative unload closes admission, drains callbacks, joins worker lanes, closes repositories and explicitly releases retired owners. Stack/local repository owners retain RAII. Windows callback admission uses address-stable native SRW and condition-variable primitives. The diagnostic logger owns no implicit cleanup and writes only sparse safe-context milestones. All five #1569 workflows passed, including the original MSVC negative control and process-exit fixture. This is intermediate, not final qualification.

Runtime follow-up `a4dd2b75b852e199b2910c21af8703e4ffcb77ea` (#1570) retires two transport admission gates and the metadata registry/item exchange. Inspection of the #1569 linker map found 946 nonempty CRT destructor wrapper sections, including duplicate compiler-emitted registrations for shared inline owners; direct disassembly found the remaining application condition-variable teardown paths and a libstdc++ TLS teardown calling pthread_key_delete. The latter takes runtime-internal locks; not evidence of the original hang, nor a proven absence of all third-party teardown risks. Earlier source review covered startup, repository, artwork, callback and network ownership; reminder state has no owned worker and font ownership follows the existing explicit host shutdown. Plain data/mutex destructors and scoped local WinINet/SQLite resources are not equivalent to a static owner joining active workers. This is a targeted lifecycle audit, not a proof of all indirect calls in every third-party destructor.

Qualified early Quick Access changes now commit a typed preference patch at the explicit edit and preserve the override when the old startup snapshot merges. No schema, journaling, refresh cadence, additional request, main-branch or release change. Existing activity persistence has periodic/explicit saves; uncommitted transient UI intent and work cannot be promised durable at abrupt exit. No new periodic writes.

## Exact Windows evidence

Test-only diagnostic checkpoint `47cf4d1346a6b3f6a14e2a74bb491b7f2e8f3568` uses identical runtime source to #1570. [Lifecycle run #3](https://github.com/abeachco-git/alter_ego/actions/runs/48459923974): MSVC job 148857414926 passes all 22 scenarios, 4.53 seconds. UCRT job 148857834861 fails the repeated actual DLL unmap resource gate, while negative control and every host exit/recovery scenario passes. No gate has been relaxed.

| 32 cycles | MSVC first / peak / last | Production UCRT first / peak / last |
| --- | --- | --- |
| DLL map/unmap only | 54 / 54 / 54 | 56 / 56 / 56 |
| Plain std::thread and join | 48 / 48 / 48 | 52 / 114 / 114 |
| Thread, mutex, condition and promise | 48 / 48 / 48 | 54 / 178 / 178 |
| Repository open/close | 48 / 48 / 48 | 54 / 178 / 178 |
| Background group open/join/release | 48 / 48 / 48 | 54 / 178 / 178 |
| Metadata and admission acquire/release | 48 / 48 / 48 | 52 / 114 / 114 |
| Complete lifecycle while DLL remains mapped | 48 / 48 / 48 | 54 / 54 / 54 |
| Complete lifecycle with actual unmap | 48 / 48 / 48 | 54 / 178 / 178 |

The plain thread control excludes application repository/slot ownership. The result implicates the existing statically linked GCC/POSIX thread runtime's repeated DLL unmap behavior; specific retained handle types and internal allocation sites are not yet established. A resident control proves no handle growth over those application lifecycle cycles, not absence of all memory or host callback leaks. The actual unmap gate failed for this historical POSIX candidate. Upstream reports include [Winpthread TLS retention on unload](https://github.com/mingw-w64/mingw-w64/issues/52) and [maintainer discussion of handle/TLS retention](https://www.mail-archive.com/mingw-w64-public@lists.sourceforge.net/msg27470.html); these are related evidence, not proof of the exact same bug.

The UCRT fixture reproduces the original negative-control hang and passes abrupt process exit with active/queued repository work, partial initialization, background workers and metadata waiters. A separate recovery process verifies previously committed WAL content and exclusion of interrupted writes. Migration recovery verifies the old version and committed row survive and successfully retries the migration. The loopback WinINet test interrupts a partial body written to a seed staging file; startup cleanup removes only the interrupted download and preserves an unrelated file. This is not a live production GitHub download, a full production seed import, or a full Nexus/game integration test.

<a id="open-gate-and-next-investigation"></a>

## Historical failed gate and subsequent investigation

The original investigation required a minimal independent runtime reproducer, retained handle types, native-thread or corrected Winpthread toolchain alternatives, and preservation of the UCRT/ABI/static-distribution contract before closure. A production compiler/runtime replacement is a substantive architectural decision; no replacement, pinning of the addon module, hot-reload prohibition, forced termination or detached worker workaround has been made. Any candidate must pass both actual FreeLibrary cycles and abrupt process-exit tests plus exact runtime/native/sanitizer/SQLite and binary delivery gates. Full addon Nexus/game acceptance remains owner-owned after independent lead review.

## Candidate threading-runtime experiments (2026-12-09)

[Winpthread-only replacement](https://github.com/abeachco-git/alter_ego/actions/runs/48461380023) built pinned upstream `f5bc54f79df72d33e01516088b43d24bbfe36648` with stock GCC 14.2, matched public synchronization type layouts, and verified replacement archive linkage and UCRT imports. Rejected: complete unload handle counts grew 70 to 597 (527 additional handles), plain-thread control 56 to 149. All abrupt-exit and recovery controls passed. Do not ship this candidate or maintain a local runtime fork solely to circumvent the failure.

[Paired GCC 16.2 native Windows / POSIX test](https://github.com/abeachco-git/alter_ego/actions/runs/48462128553) used digest-pinned x64 UCRT SEH toolchains from the same distribution/release, unchanged fixture and static linking. POSIX control complete unload 54 to 178 (+124). Native win32 complete unload 48 to 48 (+0); all 22 scenarios passed, including negative control. Every cooperative subsystem remained flat. Verified native fixture did not link Winpthread, retained UCRT imports and had no dynamic GCC runtime dependency. This is a strong controlled result, not full addon qualification.

The next research at that checkpoint used the digest-pinned Linux-hosted MinGW Lite native win32 distribution (current-16-20261031-r0), on disposable Ubuntu 24.04 runners only. It was required to reproduce the fixture result and compile the unchanged full addon. The research workflow did not alter production compiler, caches, source, release workflows, or published seeds. Research artifacts were not delivery candidates. The adoption requirements included validation of exact toolchain provenance/licensing, Nexus/ImGui ABI and binary contracts, extended reload handle/thread/private-memory behavior, full regression, baseline performance, and owner in-game acceptance. The existing compiler remained a fallback pending explicit integration decision.

[Linux-hosted full addon candidate](https://github.com/abeachco-git/alter_ego/actions/runs/48465098258), commit `f46893745c9ce6269616108a032cc622ec2038dc`, passed all four jobs: unchanged full addon compilation, actual export/resource/version/import verification, complete Windows loader smoke test, and all 22 Windows fixture scenarios. GCC 16.2.1 20261031 win32, 10,040,832-byte DLL. Owner screenshot confirmed exact research build 3 loaded with Ready/Up to date; owner reported successful game close during achievement refresh. Owner approved experimental normal-build integration concurrent with Whisper work. At that research checkpoint, final ordinary-workflow regression, extended resource qualification, independent review and exact artifact verification were open. No main merge or public release occurred at that checkpoint.

## Accepted GCC reload memory limitation (2026-12-11)

A standalone Windows DLL lifecycle experiment using the same GCC 16.2.1 native win32/UCRT toolchain observed approximately 89 KiB additional private memory per actual unload/reload (about 87 MiB per 1,000 reloads). The exact allocation lifetime and Alter Ego-specific magnitude have not been independently confirmed. Static C++ exception-runtime retention is a plausible cause; this is distinct from the historical POSIX/Winpthread handle-growth problem. The measurement does not establish a new shutdown hang or ordinary window-open/close leak. Windows reclaims process memory on full game exit.

Owner disposition: document the known reload-memory limitation publicly and close further investigation of this finding. Ordinary users are not expected to encounter meaningful impact. Do not reopen this specific investigation without concrete new evidence and owner authorization. No compiler change, runtime workaround, regression-test modification, or acceptance of unrelated lifecycle failures is implied. Existing release gates remain unchanged.
