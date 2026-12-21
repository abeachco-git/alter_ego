# Independent release checklist

This is a release gate, not an implementation plan. Track feature work in the [roadmap](roadmap.md) and runtime validation in [regression testing](regression-testing.md). Check items only after confirming them.

## Identity and distribution

- [ ] Confirm the final available addon name, Nexus registration and independent addon signature with Raidcore. Alter Ego remains the approved working name; no rename is approved by this checklist.
- [ ] Choose final DLL/display names, versioning, repository and update URLs; replace original branding and audit remaining source identifiers.
- [ ] Test original Pie or Cake v2 import/migration, clean Storage Rev 1 installation, supported portable interchange, explicit rejection of incompatible experimental files, paths, credential targets, backups and rollback; prevent simultaneous conflicting addon instances. Intermediate experimental database migration is explicitly waived for the one-time owner-performed reset; future durable Rev 1 upgrades must preserve data.
- [ ] Review existing external dependencies: replace original-project dataset URLs with maintained independent sources; keep the legacy relay disabled via `BuildRelay::Enabled` unless explicitly approved and its privacy implications reviewed. Keep clipboard/portable sharing available.
- [ ] Audit obsolete integration headers and unused resources without removing required compatibility or license notices.

## Policy, privacy and documentation

- [ ] Discuss Fast Load and memory access with Raidcore before catalog submission; confirm applicable disclosure labels, including AI-assisted development.
- [ ] Provide About & Licenses access in the addon, including embedded or otherwise accessible complete license notices for standalone DLL distribution.
- [ ] Review final icon, artwork and dataset provenance under applicable rights and terms, including Wiki source pages/revisions where available, factual versus expressive material, compilation rights, and any required permissions or GFDL obligations. Verify Wiki source attribution in the packaged third-party notices and standalone DLL license access; do not treat attribution as permission.
- [ ] Re-audit outbound network destinations after any rename; update [privacy](../PRIVACY.md) to match actual behavior. Public data releases are `public-seed-v1` (ArenaNet Standard/Full) and `wiki-reference-v1` (shared Wiki Reference), independently of DLL distribution. Both recurring seed cycles have separate maintainer authorization; first publication alone was not their authorization. Before activating automatic downloads or an independent public release, review redistribution rights/notices, exact allowlist-only generation, diagnostic coverage/checksum, standalone schema/integrity, absence of private data/credentials, validated HTTPS/fixed delivery hosts, matching archive checksum and live first-install adoption/API fallback. Hybrid bootstrap implementation and fresh paired generation are owner-approved; distribution and live acceptance remain distinct gates. Publish only from main, weekly or explicitly authorized dispatch/push marker; no routine-push acquisition or publication. Verify Rev 1 WAL lifecycle (FULL durable repositories and recovery/staging; NORMAL rebuildable caches), backup/checkpoint and recovery on Windows.
- [ ] Enable repository Issues and private vulnerability reporting on the public release repository; verify [security policy](../SECURITY.md) and both issue forms are reachable on its default branch.
- [ ] Verify README screenshots and first-user install instructions, update download availability after publication, confirm release name and update the [changelog](../CHANGELOG.md).

## Build and validation

Routine development stays on experimental; main is the reviewed integration branch. The first independent Alter Ego DLL publication is still pending. GW2 Live v0.1.0 has been published independently; companion and public seed publication do not count as application releases. See [development status](development-status.md).

- [ ] Pass offline regression, Windows x64 UCRT compilation, resource and binary verification for the exact release commit; package complete license notices.
- [ ] Explicitly qualify both native seed generators at the release commit (offline dispatch or `[seed-verify]`) and verify runtime compatibility with the currently published ArenaNet Standard/Full and Wiki archives without acquisition or publication. Record exact archive digests and verification evidence; a routine admission skip alone is not release qualification.
- [ ] Complete authenticated single/multi-account, library migration, cache recovery, clipboard/import/export, Fast Load, unload and core UI smoke tests; record known limitations.
- [ ] Verify dependency inventory workflow, GitHub dependency graph submission and OSV coverage gaps; review advisories and include the exact-commit SBOM in release packaging. See [dependency maintenance](dependencies.md).
- [ ] Establish manual promotion of the already verified main CI DLL artifact into a versioned GitHub prerelease/release, with matching license files and SHA-256 checksum; retain exact-commit debugging map/symbol artifacts. No rebuild during promotion; verify artifact provenance, version, exact commit and integrity. Do not mark the seed release as the latest application release.
- [ ] Test Nexus installation and update behavior from a clean environment. Verify the distributed DLL and its version/signature/update metadata.
- [ ] Publish only after the maintainer approves the tested release and outstanding risks.

No item in this checklist implies Nexus approval or successful live testing.
