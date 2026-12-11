# GW2 Live host integration — Package C (open)

Reference: reviewed Live release contract at 66939e848af4d50dfaa48f062262ab212148478f.
Owner authorizes benign host integration only. No production root, endpoint,
installation, game-memory capability or publication is authorized.

## First independently testable layer

- LiveReleasePolicy.h implements bounded canonical wire parsing, exact-byte
  digests using SeedChecksum, policy revision/epoch checks, release admission
  and explicit install/rollback/activation state transitions. No I/O.
- LiveReleaseCng.h verifies raw P-256 signatures with Windows CNG. The root
  must be supplied by independently provisioned trusted host configuration.
  No production root or synthetic root is built into Alter Ego.
- tests/live_release_policy.cpp contains independent OpenSSL-backend P-256
  signatures and public keys over synthetic data. Portable fixture-oracle
  tests are not signature qualification. Windows standalone tests use CNG.
- The public runtime does not yet consume this layer. No actual companion
  management or activation is implemented in this checkpoint.

## Dedicated release transport

The existing HttpClient unkeyed request and HttpSafety paths now admit a separate, explicitly requested Live asset policy. General external origin classification does not authorize release URLs. Fixed security-policy and immutable release paths have per-asset size caps; discovery latest is an untrusted hint only. Redirects may enter a narrowly scoped GitHub release-asset HTTPS origin; no further CDN redirect, account headers, automatic origin auth or cookies. All inputs remain subject to exact signature and digest verification before use. No production request is scheduled. Actual CDN compatibility requires controlled qualification; no production endpoint exists.

**Lead coordination:** propose a reserved, mutable binary discovery tag (e.g. `binary-channel`) containing only the signed manifest/signature pair, independently of `security-policy` and immutable binary tags. Do not publish or assume this endpoint exists; reconcile with Live's release contract before wiring discovery. Latest must not be relied on to distinguish policy-only releases. An inconsistent pair fails closed; re-fetch exact immutable manifest/signature and compare before staging.

## Initial qualification

At 86b94804, [Windows lifecycle run 48804409492](https://github.com/abeachco-git/alter_ego/actions/runs/48804409492) compiled the production GCC/UCRT fixture and passed native CNG signature/state tests and the existing UCRT lifecycle job. Independent MSVC compilation rejected an implicit narrowing in the existing SHA-256 padding helper (C4244). Correct the zero-padding literals to uint8_t without suppressing warnings or changing digest semantics; repeat actual Windows qualification. No complete delivery gate is asserted.

## Outstanding implementation

Qualify the dedicated transport and agree explicit binary release discovery
with the lead; authenticate immutable metadata before download promotion.
Reuse StoragePaths, AtomicFile and existing transactional storage, but require
an independent crash-consistent install/state design, cross-process lock,
process identity leases and handle-protected verification through mapping.
Persist policy bytes, signatures, watermarks and epoch transitions together.
The pure state types are internal adapter inputs, not independent proof of
persistent-state authenticity or of a valid process lease. Authenticate
current policy and selected bytes again on startup. Reuse CallbackLifetime,
RuntimeLifetime, BackgroundWorkers and LifecycleLog for lifecycle, and the
existing Settings controls. Ensure no production trust until separately
authorized. No hot swap, game capability, private source transfer or change
to ordinary host functionality.

Engineering and lead acceptance remain open: portable/Windows regression,
installation and recovery, reparse/TOCTOU qualification, restart-only
activation, revocation, resource measurements, Settings, and exact artifact
delivery. Owner-operated Nexus/game acceptance and production provisioning
remain separate. Do not begin Package D.
