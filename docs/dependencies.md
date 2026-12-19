# Dependency maintenance

[dependencies.json](../dependencies.json) records bundled versions, upstream provenance, local Git blob/tree fingerprints, licenses and update policies. It covers DLL libraries, not every build tool, operating-system package, external artwork or optional source-only example.

- ImGui 1.80, its modified stb headers and Nexus API v6 are compatibility-locked. Never upgrade these automatically. The local opt-in combo placement extension shares the native 1.80 implementation; it does not alter existing public signatures, context layout, keyboard input, or ordinary native context menus.
- SQLite and nlohmann/json updates are manual, with upstream release/security review and existing regression and binary gates.
- The JavaScript AE2 library is first-party code with no runtime package dependencies. Dependabot is configured only for GitHub Actions (weekly grouped version PRs; default branch activation required). Do not auto-merge dependency PRs.

## Verification and reporting

Run from a clean committed checkout:

```sh
python3 tools/dependency_inventory.py
python3 tools/dependency_inventory.py --osv
```

The first command validates committed vendor fingerprints and checks ABI versions, then generates a CycloneDX 1.6 SBOM. The second also queries OSV for the verified upstream release/commit baselines. A baseline is not a claim that local bytes equal the upstream tree. Advisory matches remain visible in the CI summary and JSON report. Unassessed or actionable matches generate warnings; network/validation failure fails the audit. No match does not establish safety. Nexus API and the three modified stb headers have no verified upstream commit and require manual advisory review. The parent ImGui result does not establish independent stb coverage.

The dedicated GitHub Actions workflow runs on pushes to main and the experimental branch, manual dispatch and weekly on the default branch. Its read-only job generates reports and uploads them. A separate job with narrowly scoped contents write permission submits the exact branch commit snapshot through GitHub's official Dependency Submission API using the built-in token. No external credentials, paid scanner or automatic patching. The default branch graph is the authoritative repository view; experimental submissions do not imply default branch coverage. Generic/GitHub PURLs may not map to supported advisory ecosystems.

Artifacts: `sbom.cdx.json`, `github-snapshot.json`, `osv-report.json`, and `openvex.json`. Include the matching SBOM with releases. These are source inventory reports, not a complete toolchain or binary SBOM.

## Product vulnerability assessments

[The assessment register](../vulnerability-assessments.json) records advisory-specific decisions, evidence, source links, review dates, reviewed commit and the exact dependency/build fingerprints. The scanner preserves raw advisory IDs and annotates them; an unassessed finding is under investigation. The generated OpenVEX 0.2.0 document identifies the exact checked-out addon commit, not SQLite generally. Do not globally dismiss upstream advisories.

**CVE-2026-119586 — SQLite 3.54.1:** not affected for the reviewed experimental addon configuration (vulnerable code not present). [SQLite's advisory](https://www.sqlite.org/cves.html) and [NVD](https://nvd.nist.gov/vuln/detail/CVE-2026-119586) identify a command-line recovery issue outside the core library. Review on 2026-12-09 confirmed the static target and vendor source are unchanged, no CLI is tracked or distributed, and independently inspected the [native-thread research DLL and linker map](https://github.com/abeachco-git/alter_ego/actions/runs/48465098258). The only linked SQLite inputs were the core static archive and amalgamation object. The subsequent normal-build integration was source-reviewed at `6ec599eb5931dbed9c7aa0175e23fd7d95363852`; its #1576 artifact was not yet available at review time. The guard set also covers the CI toolchain installation and export definition. This is an advisory-specific product assessment, not an exemption for other SQLite products or vulnerabilities. Future guarded changes require renewed evidence.

Any change to the guarded vendor or build configuration (including dirty files), dependency version, or addition of a tracked SQLite shell/binary invalidates the assessment and changes the effective status to under investigation. Review new advisories and upstream revisions rather than renewing a decision mechanically. Keep the VEX and SBOM for the matching release commit. A GitHub alert, if any, is separate from this local assessment.

## Updating a dependency

Review upstream advisories, verify release provenance, update the vendored source and its license notices, then record the actual versions, upstream baseline (or null if unknown) and Git object fingerprints from the reviewed committed vendor contents. Use `git rev-parse HEAD:path/to/vendor` for each listed path. Do not merely update fingerprints to silence an unexplained mismatch. Run the audit and full relevant regression/build gates. Review uncovered dependencies manually using upstream advisories and NVD.

References: [GitHub dependency submission](https://docs.github.com/en/rest/dependency-graph/dependency-submission), [OSV API](https://google.github.io/osv.dev/post-v1-querybatch/), [CycloneDX](https://cyclonedx.org/).
