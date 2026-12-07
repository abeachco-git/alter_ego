# Contributing

Contributions are welcome. Keep changes focused, explain the user-facing benefit and use the existing architecture and UI conventions.

## Before making changes

- Discuss substantial feature, persistence, network or UI changes before implementing them.
- Develop against `experiment/composable-loadouts`. Main holds reviewed integration checkpoints; merge or synchronize branches only with maintainer authorization. Rev 1 is the shared frozen storage baseline, with independent forward revisions per database owner. Do not assume older pre-freeze experimental databases are compatible.
- Read [AGENTS.md](AGENTS.md) and use its task index to locate the relevant source helpers and technical sections; avoid unrelated historical documentation. Preserve original library import compatibility, local data, existing refresh semantics and the Nexus ImGui 1.80 ABI.
- Do not include API keys, account data, private logs, local databases or generated DLLs in source contributions.

## Validate changes

Run the existing offline regression suite:

```sh
cmake -S tests -B build-tests -DCMAKE_BUILD_TYPE=Debug
cmake --build build-tests --parallel 2
ctest --test-dir build-tests --output-on-failure
```

Extend the relevant regression cases. For runtime changes, verify the exact-commit Windows x64 UCRT workflow and perform relevant in-game checks. Deliver the matching verified DLL and notices as specified in [AGENTS.md](AGENTS.md); documentation-only changes do not require a new DLL. State clearly which checks were performed and which remain outstanding. Follow [Regression testing](docs/regression-testing.md) for details.

## Distribution

Development CI artifacts are not public releases. DLL publication is separately maintainer-approved from a tested main checkpoint; see the [release checklist](docs/release-checklist.md). Public seed publication is independent and main-only: weekly ArenaNet Standard/Full and an independently gated 30-day Wiki Reference cycle. Recurring Wiki acquisition requires separate maintainer activation. Do not run a live scan just to verify ordinary code or documentation changes. See the [tool inventory](tools/README.md) for seed generation and manual adoption.

## Submit changes

Keep README focused on first-time players: installation, setup, current capabilities, practical workflows, limitations, data/backup guidance and credits. Put release changes in CHANGELOG.md, not per-patch README bullets; update screenshots only with current images. Follow the release checklist and provenance/rights guidance before distributing new third-party material. Maintain dependency inventory, notices and evidence-backed vulnerability assessments; retain useful compatibility and diagnostic code.

Keep commits reviewable and document behavior changes where appropriate. Include a concise description, test evidence and screenshots for visual changes. Preserve the existing [MIT license](LICENSE) and [third-party notices](THIRD_PARTY_NOTICES.txt); contributions are submitted under the project license unless explicitly agreed otherwise.

For security-sensitive reports, follow [SECURITY.md](SECURITY.md), not a public issue.
